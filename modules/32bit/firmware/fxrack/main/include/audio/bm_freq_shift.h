#pragma once

// True Single-Sideband (SSB) Frequency Shifter for 32bit fxrack right channel.
// Ported from modules/16bit/firmware/16bit/includes/audio/apps/fx/freqshift_fx.h
// (same 6+6 equiripple elliptic Hilbert allpass network and folded degree-9
// quadrature oscillator, fixed full wet, no fine-tune knob).
//
// Controls (MIDI CC 0..127 -> norm 0.0..1.0):
//   - Shift (CC 22):    bipolar -2000 .. +2000 Hz (signed quadratic),
//                       center deadzone |v - 0.5| <= 0.015 (CC 62..65) = 0.0 Hz,
//                       default 0.5 (0.0 Hz neutral)
//   - Feedback (CC 23): 0 .. 100% (0 .. 0.85 internal DC-blocked fastTanh loop),
//                       default 0.0 (off)
//   - Wet/Dry:          fixed 100% wet (at neutral 0 Hz + 0% feedback, smoothly
//                       crossfades to exact dry pass-through with zero phase smear)

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BM_FREQ_SHIFT_STAGES          6
#define BM_FREQ_SHIFT_CENTER          0.5f
#define BM_FREQ_SHIFT_CENTER_DEADZONE 0.015f  // covers 7-bit MIDI CC 62..65
#define BM_FREQ_SHIFT_MAX_HZ          2000.0f
#define BM_FREQ_SHIFT_MAX_FEEDBACK    0.85f
#define BM_FREQ_SHIFT_SMOOTH_MS       6.0f
#define BM_FREQ_SHIFT_DC_BLOCK_HZ     10.0f

typedef struct {
    float sample_rate;
    float smooth_rate;
    float dc_pole;
    float phase_scale;
    float max_safe_hz;

    // Targets updated from MIDI/control task; smoothed state owned by audio task.
    float shift_hz_target;
    float feedback_target;

    float shift_hz;
    float feedback;
    float active;

    // 6+6 Hilbert allpass state: y[n] = a * (y[n-2] - x[n]) + x[n-2]
    float ax1[BM_FREQ_SHIFT_STAGES];
    float ax2[BM_FREQ_SHIFT_STAGES];
    float ay1[BM_FREQ_SHIFT_STAGES];
    float ay2[BM_FREQ_SHIFT_STAGES];
    float bx1[BM_FREQ_SHIFT_STAGES];
    float bx2[BM_FREQ_SHIFT_STAGES];
    float by1[BM_FREQ_SHIFT_STAGES];
    float by2[BM_FREQ_SHIFT_STAGES];
    float a_delay;

    // Feedback & quadrature oscillator state
    float last_wet;
    float dc_x;
    float dc_y;
    uint32_t phase;
    bool states_clean;
} bm_freq_shift_t;

void bm_freq_shift_init(bm_freq_shift_t *fs, float sample_rate);
void bm_freq_shift_set_shift(bm_freq_shift_t *fs, float norm);
void bm_freq_shift_set_feedback(bm_freq_shift_t *fs, float norm);
float bm_freq_shift_process(bm_freq_shift_t *fs, float input);

// Curve and oscillator helpers (also used by host regression tests).
float bm_freq_shift_hz_from_norm(float norm);
float bm_freq_shift_feedback_from_norm(float norm);
float bm_freq_shift_fast_sin_u32(uint32_t phase);
float bm_freq_shift_fast_cos_u32(uint32_t phase);

#ifdef __cplusplus
}
#endif
