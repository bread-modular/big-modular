#pragma once

// True Single-Sideband (SSB) Frequency Shifter for 16bit Sampler MCC FX slots.
// Pico-free header shared between firmware (SamplerRouting) and host tests.
//
// DSP architecture:
//   - 12-section (6 + 6) equiripple elliptic Hilbert phase-differencing network
//     built from 2nd-order allpass sections H_k(z) = (z^-2 - a_k) / (1 - a_k z^-2)
//     with a 1-sample delay (z^-1) on branch A:
//       * Branch B leads Branch A by 90 deg (+/- 0.046 deg across 20 Hz .. 20 kHz
//         at 44.1 kHz), yielding > 67 dB unwanted-sideband (image) rejection.
//       * Magnitude response is exact unity (0 dB) across all frequencies.
//       * Zero PSRAM allocation, ~160 B state, 12 multiplies per sample.
//   - Quadrature oscillator using a 32-bit unsigned phase accumulator and a
//     degree-9 folded polynomial sine/cosine (< -108 dB error, zero libm trig
//     calls in the audio callback -> no XIP flash cache stalls on RP2350).
//   - Single-sideband modulation:
//       wet = A * cos(phi) + B * sin(phi)
//     where positive shift frequency advances phi positively (shifting UP:
//     f0 -> f0 + f_shift) and negative shift frequency advances phi negatively
//     (shifting DOWN: f0 -> |f0 + f_shift|).
//   - Neutral center: both Shift (param 0) and Fine (param 1) have a symmetric
//     deadzone (|v - 0.5| <= 0.015, covering 7-bit MIDI CC 62..65) that maps to
//     exact 0.0 Hz. When total shift == 0 Hz and Feedback == 0, the shifter
//     smoothly crossfades to exact dry pass-through at any Wet/Dry setting
//     (zero phase smear and zero comb notches).
//   - Feedback (param 3): DC-blocked (~10 Hz) and fastTanh-bounded regeneration
//     (0 .. 0.85 internal loop gain) for cascading upward/downward spirals.
//
// MCC 4-knob parameter map (CC 0..127 -> norm 0.0..1.0):
//   0: Shift     — bipolar coarse shift, -2000 .. +2000 Hz (signed quadratic),
//                  default 0.5 (CC 64, 0.0 Hz neutral)
//   1: Fine      — bipolar fine shift, -20 .. +20 Hz (linear),
//                  default 0.5 (CC 64, 0.0 Hz neutral)
//   2: Wet/Dry   — dry/wet mix 0..100%, default 1.0 (CC 127, 100% wet)
//   3: Feedback  — shifter feedback 0..100% (0..0.85 internal), default 0.0 (CC 0)

#include <math.h>
#include <stdint.h>

#include "audio/apps/interfaces/audio_fx.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class FreqShiftFX : public AudioFX {
public:
    static constexpr float CENTER = 0.5f;
    static constexpr float CENTER_DEADZONE = 0.015f; // covers 7-bit CC 62..65
    static constexpr float MAX_COARSE_HZ = 2000.0f;
    static constexpr float MAX_FINE_HZ = 20.0f;
    static constexpr float MAX_FEEDBACK = 0.85f;
    static constexpr float SMOOTH_MS = 6.0f;
    static constexpr float DC_BLOCK_HZ = 10.0f;
    static constexpr int STAGES_PER_BRANCH = 6;

    // Exact 6+6 equiripple elliptic Hilbert allpass coefficients for
    // [20 Hz .. 22030 Hz] at 44.1 kHz (Ansari 1985 / Milic EMQF halfband):
    //   Branch A (+ z^-1): phase lags Branch B by 90 deg (+/- 0.046 deg)
    //   Branch B:          phase leads Branch A by 90 deg
    static constexpr float COEF_A[STAGES_PER_BRANCH] = {
        0.272992641483f, 0.673854962634f, 0.883921953546f,
        0.962232723322f, 0.988594047091f, 0.998326154770f
    };
    static constexpr float COEF_B[STAGES_PER_BRANCH] = {
        0.079536029803f, 0.491666320042f, 0.802075602759f,
        0.933321691276f, 0.978922022648f, 0.994410910615f
    };

    static inline float clamp01(float v) {
        if (v < 0.0f) return 0.0f;
        if (v > 1.0f) return 1.0f;
        return v;
    }

    // Bipolar unit mapping in [-1.0, +1.0] with exact 0.0 deadzone at center.
    static inline float bipolarUnit(float norm) {
        float d = clamp01(norm) - CENTER;
        float ad = fabsf(d);
        if (ad <= CENTER_DEADZONE) {
            return 0.0f;
        }
        float u = (ad - CENTER_DEADZONE) / (CENTER - CENTER_DEADZONE);
        if (u > 1.0f) u = 1.0f;
        return (d < 0.0f) ? -u : u;
    }

    static inline float coarseShiftHz(float norm) {
        float u = bipolarUnit(norm);
        return (u < 0.0f ? -1.0f : 1.0f) * MAX_COARSE_HZ * u * u;
    }

    static inline float fineShiftHz(float norm) {
        return MAX_FINE_HZ * bipolarUnit(norm);
    }

    static inline float feedbackGain(float norm) {
        return MAX_FEEDBACK * clamp01(norm);
    }

    // Fast C1-continuous tanh approximation (matches SamplerDsp::fastTanh).
    static inline float fastTanh(float x) {
        if (x < -3.0f) return -1.0f;
        if (x > 3.0f) return 1.0f;
        float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // Fast float32 sin(2*pi * phase / 2^32): folds all 4 quadrants into
    // [-pi/2, +pi/2] with a single XOR bit check and evaluates degree-9 odd
    // Taylor polynomial (< 3.7e-6 max error, -108.7 dB, zero libm calls).
    static inline float fastSinU32(uint32_t phase) {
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

    static inline float fastCosU32(uint32_t phase) {
        return fastSinU32(phase + 0x40000000u);
    }

private:
    float parameterValues[4];

    float sampleRate = 44100.0f;
    float smoothRate = 0.0f;
    float dcPole = 0.9985f;
    float phaseScale = 4294967296.0f / 44100.0f;
    float maxSafeHz = 0.45f * 44100.0f;

    // Targets (updated from main loop / MIDI CC) and smoothed audio-core state
    float shiftHzTarget = 0.0f;
    float mixTarget = 1.0f;
    float feedbackTarget = 0.0f;
    float activeTarget = 0.0f;

    float shiftHz = 0.0f;
    float mix = 1.0f;
    float feedback = 0.0f;
    float active = 0.0f;

    // 6+6 Hilbert allpass state: y[n] = a*(y[n-2] - x[n]) + x[n-2]
    float ax1[STAGES_PER_BRANCH] = {};
    float ax2[STAGES_PER_BRANCH] = {};
    float ay1[STAGES_PER_BRANCH] = {};
    float ay2[STAGES_PER_BRANCH] = {};
    float bx1[STAGES_PER_BRANCH] = {};
    float bx2[STAGES_PER_BRANCH] = {};
    float by1[STAGES_PER_BRANCH] = {};
    float by2[STAGES_PER_BRANCH] = {};
    float aDelay = 0.0f;

    // Feedback & quadrature oscillator state
    float lastWet = 0.0f;
    float dcX = 0.0f;
    float dcY = 0.0f;
    uint32_t phase = 0;
    bool statesClean = true;

    static inline float flushDenormal(float v) {
        return (fabsf(v) < 1.0e-20f) ? 0.0f : v;
    }

    void resetStates() {
        for (int i = 0; i < STAGES_PER_BRANCH; ++i) {
            ax1[i] = ax2[i] = ay1[i] = ay2[i] = 0.0f;
            bx1[i] = bx2[i] = by1[i] = by2[i] = 0.0f;
        }
        aDelay = 0.0f;
        lastWet = 0.0f;
        dcX = 0.0f;
        dcY = 0.0f;
        phase = 0;
        statesClean = true;
    }

    void updateTargets() {
        shiftHzTarget = coarseShiftHz(parameterValues[0]) +
                        fineShiftHz(parameterValues[1]);
        mixTarget = clamp01(parameterValues[2]);
        feedbackTarget = feedbackGain(parameterValues[3]);
        activeTarget = (shiftHzTarget != 0.0f || feedbackTarget > 0.0f) ? 1.0f : 0.0f;
    }

public:
    FreqShiftFX() {
        parameterValues[0] = 0.5f; // Shift: 0.0 Hz neutral center
        parameterValues[1] = 0.5f; // Fine: 0.0 Hz neutral center
        parameterValues[2] = 1.0f; // Wet/Dry: 100% wet (neutral when Shift=Fine=Feedback=0)
        parameterValues[3] = 0.0f; // Feedback: 0% off
        updateTargets();
        init(44100.0f);
    }

    virtual const char* getName() override {
        return "FreqShift";
    }

    virtual uint8_t getParameterCount() override {
        return 4;
    }

    virtual const char* getParameterName(uint8_t parameter) override {
        switch (parameter) {
            case 0: return "Shift";
            case 1: return "Fine";
            case 2: return "Wet/Dry";
            case 3: return "Feedback";
            default: return "";
        }
    }

    void init(float sr) {
        sampleRate = (sr > 1000.0f) ? sr : 44100.0f;
        smoothRate = 1.0f - expf(-1000.0f / (SMOOTH_MS * sampleRate));
        dcPole = 1.0f - 2.0f * (float)M_PI * DC_BLOCK_HZ / sampleRate;
        if (dcPole < 0.9f) dcPole = 0.9f;
        if (dcPole > 0.9999f) dcPole = 0.9999f;
        phaseScale = 4294967296.0f / sampleRate;
        maxSafeHz = 0.45f * sampleRate;

        updateTargets();
        shiftHz = shiftHzTarget;
        mix = mixTarget;
        feedback = feedbackTarget;
        active = activeTarget;
        resetStates();
    }

    virtual void init(AudioManager* audioManager) override {
        float sr = audioManager ? (float)audioManager->getDac()->getSampleRate() : 44100.0f;
        init(sr);
    }

    float getTargetShiftHz() const {
        return shiftHzTarget;
    }

    __attribute__((always_inline)) virtual float process(float input) override {
        // Fast exact dry bypass when Wet/Dry is fully dry and settled.
        if (mixTarget == 0.0f && mix <= 1.0e-6f) {
            mix = 0.0f;
            shiftHz = shiftHzTarget;
            feedback = feedbackTarget;
            active = activeTarget;
            if (!statesClean) {
                resetStates();
            }
            return input;
        }

        // Smooth all control targets with exact endpoint snapping so steady-state
        // SSB rejection and neutral pass-through have zero residual error.
        shiftHz += (shiftHzTarget - shiftHz) * smoothRate;
        if (fabsf(shiftHzTarget - shiftHz) < 1.0e-4f) {
            shiftHz = shiftHzTarget;
        }

        mix += (mixTarget - mix) * smoothRate;
        if (fabsf(mixTarget - mix) < 1.0e-6f) {
            mix = mixTarget;
        }

        feedback += (feedbackTarget - feedback) * smoothRate;
        if (fabsf(feedbackTarget - feedback) < 1.0e-6f) {
            feedback = feedbackTarget;
        }

        active += (activeTarget - active) * smoothRate;
        if (fabsf(activeTarget - active) < 1.0e-6f) {
            active = activeTarget;
        }

        // Neutral center bypass: 0 Hz shift and 0% feedback -> exact dry audio
        // at any Wet/Dry position (no allpass phase smear or comb notches).
        if (activeTarget == 0.0f && active == 0.0f) {
            if (!statesClean) {
                resetStates();
            }
            return input;
        }

        statesClean = false;

        // Optional DC-blocked, soft-limited regeneration loop.
        float x = input;
        if (feedback > 0.0f) {
            float fbDc = lastWet - dcX + dcPole * dcY;
            dcX = lastWet;
            dcY = flushDenormal(fbDc);
            x += feedback * fastTanh(dcY);
        } else {
            dcX = 0.0f;
            dcY = 0.0f;
        }

        // Branch A: 6 allpass stages + 1-sample delay (phase = -90 deg re B).
        float va = x;
        for (int k = 0; k < STAGES_PER_BRANCH; ++k) {
            float y = COEF_A[k] * (ay2[k] - va) + ax2[k];
            y = flushDenormal(y);
            ax2[k] = ax1[k];
            ax1[k] = va;
            ay2[k] = ay1[k];
            ay1[k] = y;
            va = y;
        }
        float aOut = aDelay;
        aDelay = va;

        // Branch B: 6 allpass stages (phase = +90 deg re A).
        float vb = x;
        for (int k = 0; k < STAGES_PER_BRANCH; ++k) {
            float y = COEF_B[k] * (by2[k] - vb) + bx2[k];
            y = flushDenormal(y);
            bx2[k] = bx1[k];
            bx1[k] = vb;
            by2[k] = by1[k];
            by1[k] = y;
            vb = y;
        }

        // True single-sideband complex modulation:
        //   positive shiftHz -> phase increments positively -> f0 + shiftHz (UP)
        //   negative shiftHz -> phase increments negatively -> |f0 + shiftHz| (DOWN)
        float c = fastCosU32(phase);
        float s = fastSinU32(phase);
        float wet = aOut * c + vb * s;

        // When regeneration is active, soft-limit peaks above 0.90 (unity below,
        // smooth tanh knee toward 1.25) so high-feedback dispersion never hard-clips
        // the DAC (especially on unfiltered Group B / Out 2). With feedback == 0,
        // the SSB path stays strictly linear.
        if (feedback > 0.0f) {
            float aw = fabsf(wet);
            if (aw > 0.90f) {
                const float span = 0.35f; // 0.90 -> 1.25 ceiling
                float lim = 0.90f + span * fastTanh((aw - 0.90f) / span);
                wet = (wet < 0.0f) ? -lim : lim;
            }
        }
        lastWet = wet;

        float clampedHz = shiftHz;
        if (clampedHz > maxSafeHz) clampedHz = maxSafeHz;
        if (clampedHz < -maxSafeHz) clampedHz = -maxSafeHz;
        int32_t inc = (int32_t)(clampedHz * phaseScale);
        phase += (uint32_t)inc;

        float effectiveMix = mix * active;
        return input + (wet - input) * effectiveMix;
    }

    virtual void setGate(bool gate) override {
        (void)gate;
    }

    virtual void setBPM(uint16_t bpm) override {
        (void)bpm;
    }

    virtual void setParameter(uint8_t parameter, float value) override {
        if (parameter >= getParameterCount()) {
            return;
        }
        parameterValues[parameter] = clamp01(value);
        updateTargets();
    }

    virtual float getParameter(uint8_t parameter) override {
        if (parameter >= getParameterCount()) {
            return 0.0f;
        }
        return parameterValues[parameter];
    }
};
