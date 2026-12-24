#include "audio/bm_freq_shift.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Exact 6+6 equiripple elliptic Hilbert allpass coefficients for
// [20 Hz .. 22030 Hz] at 44.1 kHz (Ansari 1985 / Milic EMQF halfband):
//   Branch A (+ z^-1): phase lags Branch B by 90 deg (+/- 0.046 deg)
//   Branch B:          phase leads Branch A by 90 deg
static const float COEF_A[BM_FREQ_SHIFT_STAGES] = {
    0.272992641483f, 0.673854962634f, 0.883921953546f,
    0.962232723322f, 0.988594047091f, 0.998326154770f
};
static const float COEF_B[BM_FREQ_SHIFT_STAGES] = {
    0.079536029803f, 0.491666320042f, 0.802075602759f,
    0.933321691276f, 0.978922022648f, 0.994410910615f
};

static inline float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static inline float flush_denormal(float v) {
    return (fabsf(v) < 1.0e-20f) ? 0.0f : v;
}

// Fast C1-continuous tanh approximation (matches 16bit FreqShiftFX).
static inline float fast_tanh(float x) {
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f) return 1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// Bipolar unit mapping in [-1.0, +1.0] with exact 0.0 deadzone at center.
static inline float bipolar_unit(float norm) {
    float d = clamp01(norm) - BM_FREQ_SHIFT_CENTER;
    float ad = fabsf(d);
    if (ad <= BM_FREQ_SHIFT_CENTER_DEADZONE) {
        return 0.0f;
    }
    float u = (ad - BM_FREQ_SHIFT_CENTER_DEADZONE) /
              (BM_FREQ_SHIFT_CENTER - BM_FREQ_SHIFT_CENTER_DEADZONE);
    if (u > 1.0f) u = 1.0f;
    return (d < 0.0f) ? -u : u;
}

float bm_freq_shift_hz_from_norm(float norm) {
    float u = bipolar_unit(norm);
    return (u < 0.0f ? -1.0f : 1.0f) * BM_FREQ_SHIFT_MAX_HZ * u * u;
}

float bm_freq_shift_feedback_from_norm(float norm) {
    return BM_FREQ_SHIFT_MAX_FEEDBACK * clamp01(norm);
}

// Fast float32 sin(2*pi * phase / 2^32): folds all 4 quadrants into
// [-pi/2, +pi/2] and evaluates a degree-9 odd Taylor polynomial (< 3.7e-6 error).
float bm_freq_shift_fast_sin_u32(uint32_t phase) {
    uint32_t folded = ((phase ^ (phase << 1)) & 0x80000000u)
                          ? (0x80000000u - phase)
                          : phase;
    float x = (float)((int32_t)folded) * 1.4629180792671596e-9f;
    float x2 = x * x;
    return x * (1.0f + x2 * (-1.6666667e-1f +
               x2 * (8.3333338e-3f +
               x2 * (-1.9841270e-4f +
               x2 * 2.7557319e-6f))));
}

float bm_freq_shift_fast_cos_u32(uint32_t phase) {
    return bm_freq_shift_fast_sin_u32(phase + 0x40000000u);
}

static void reset_states(bm_freq_shift_t *fs) {
    for (int i = 0; i < BM_FREQ_SHIFT_STAGES; ++i) {
        fs->ax1[i] = fs->ax2[i] = fs->ay1[i] = fs->ay2[i] = 0.0f;
        fs->bx1[i] = fs->bx2[i] = fs->by1[i] = fs->by2[i] = 0.0f;
    }
    fs->a_delay = 0.0f;
    fs->last_wet = 0.0f;
    fs->dc_x = 0.0f;
    fs->dc_y = 0.0f;
    fs->phase = 0;
    fs->states_clean = true;
}

void bm_freq_shift_init(bm_freq_shift_t *fs, float sample_rate) {
    memset(fs, 0, sizeof(*fs));
    float sr = (sample_rate > 1000.0f) ? sample_rate : 44100.0f;
    fs->sample_rate = sr;
    fs->smooth_rate = 1.0f - expf(-1000.0f / (BM_FREQ_SHIFT_SMOOTH_MS * sr));
    fs->dc_pole = 1.0f - 2.0f * (float)M_PI * BM_FREQ_SHIFT_DC_BLOCK_HZ / sr;
    if (fs->dc_pole < 0.9f) fs->dc_pole = 0.9f;
    if (fs->dc_pole > 0.9999f) fs->dc_pole = 0.9999f;
    fs->phase_scale = 4294967296.0f / sr;
    fs->max_safe_hz = 0.45f * sr;

    // Neutral defaults: 0.0 Hz shift, 0% feedback (clean pass-through until CC arrives).
    fs->shift_hz_target = 0.0f;
    fs->feedback_target = 0.0f;
    fs->shift_hz = 0.0f;
    fs->feedback = 0.0f;
    fs->active = 0.0f;
    reset_states(fs);
}

void bm_freq_shift_set_shift(bm_freq_shift_t *fs, float norm) {
    fs->shift_hz_target = bm_freq_shift_hz_from_norm(norm);
}

void bm_freq_shift_set_feedback(bm_freq_shift_t *fs, float norm) {
    fs->feedback_target = bm_freq_shift_feedback_from_norm(norm);
}

float bm_freq_shift_process(bm_freq_shift_t *fs, float input) {
    float shift_tgt = fs->shift_hz_target;
    float fb_tgt = fs->feedback_target;
    float act_tgt = (shift_tgt != 0.0f || fb_tgt > 0.0f) ? 1.0f : 0.0f;

    // Smooth control targets with exact endpoint snapping.
    fs->shift_hz += (shift_tgt - fs->shift_hz) * fs->smooth_rate;
    if (fabsf(shift_tgt - fs->shift_hz) < 1.0e-4f) {
        fs->shift_hz = shift_tgt;
    }

    fs->feedback += (fb_tgt - fs->feedback) * fs->smooth_rate;
    if (fabsf(fb_tgt - fs->feedback) < 1.0e-6f) {
        fs->feedback = fb_tgt;
    }

    fs->active += (act_tgt - fs->active) * fs->smooth_rate;
    if (fabsf(act_tgt - fs->active) < 1.0e-6f) {
        fs->active = act_tgt;
    }

    // Neutral center bypass: 0 Hz shift and 0% feedback -> exact dry audio
    // (zero allpass phase smear and zero comb notches).
    if (act_tgt == 0.0f && fs->active == 0.0f) {
        if (!fs->states_clean) {
            reset_states(fs);
        }
        return input;
    }

    fs->states_clean = false;

    // Optional DC-blocked, soft-limited regeneration loop.
    float x = input;
    if (fs->feedback > 0.0f) {
        float fb_dc = fs->last_wet - fs->dc_x + fs->dc_pole * fs->dc_y;
        fs->dc_x = fs->last_wet;
        fs->dc_y = flush_denormal(fb_dc);
        x += fs->feedback * fast_tanh(fs->dc_y);
    } else {
        fs->dc_x = 0.0f;
        fs->dc_y = 0.0f;
    }

    // Branch A: 6 allpass stages + 1-sample delay (phase = -90 deg re B).
    float va = x;
    for (int k = 0; k < BM_FREQ_SHIFT_STAGES; ++k) {
        float y = COEF_A[k] * (fs->ay2[k] - va) + fs->ax2[k];
        y = flush_denormal(y);
        fs->ax2[k] = fs->ax1[k];
        fs->ax1[k] = va;
        fs->ay2[k] = fs->ay1[k];
        fs->ay1[k] = y;
        va = y;
    }
    float a_out = fs->a_delay;
    fs->a_delay = va;

    // Branch B: 6 allpass stages (phase = +90 deg re A).
    float vb = x;
    for (int k = 0; k < BM_FREQ_SHIFT_STAGES; ++k) {
        float y = COEF_B[k] * (fs->by2[k] - vb) + fs->bx2[k];
        y = flush_denormal(y);
        fs->bx2[k] = fs->bx1[k];
        fs->bx1[k] = vb;
        fs->by2[k] = fs->by1[k];
        fs->by1[k] = y;
        vb = y;
    }

    // True single-sideband complex modulation:
    //   positive shift_hz -> phase advances positively -> f0 + shift_hz (UP)
    //   negative shift_hz -> phase advances negatively -> |f0 + shift_hz| (DOWN)
    float c = bm_freq_shift_fast_cos_u32(fs->phase);
    float s = bm_freq_shift_fast_sin_u32(fs->phase);
    float wet = a_out * c + vb * s;

    // Soft peak limit above 0.90 when regeneration is active (unity below,
    // smooth tanh knee toward 1.25). Linear when feedback == 0.
    if (fs->feedback > 0.0f) {
        float aw = fabsf(wet);
        if (aw > 0.90f) {
            const float span = 0.35f;
            float lim = 0.90f + span * fast_tanh((aw - 0.90f) / span);
            wet = (wet < 0.0f) ? -lim : lim;
        }
    }
    fs->last_wet = wet;

    float clamped_hz = fs->shift_hz;
    if (clamped_hz > fs->max_safe_hz) clamped_hz = fs->max_safe_hz;
    if (clamped_hz < -fs->max_safe_hz) clamped_hz = -fs->max_safe_hz;
    int32_t inc = (int32_t)(clamped_hz * fs->phase_scale);
    fs->phase += (uint32_t)inc;

    // Fixed 100% wet (active smoothly fades 0 <-> 1 at the neutral boundary).
    return input + (wet - input) * fs->active;
}
