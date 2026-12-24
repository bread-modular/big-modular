#pragma once

// Pico-free split-output sampler routing, DSP chain, and MCC FX engine.
// Shared directly between SamplerApp (sampler_app.h) and host regression tests
// (tools/sim_sampler_routing.cpp).
//
// End-to-end routing:
//   - Group A (keys 0..5: C, C#, D, D#, E, F) -> Out 1 (OUT L / output->left) ONLY:
//       P1 KickDrive -> P3 Lowpass -> FX1 (MCC Bank A CC20..23) ->
//       FX2 (MCC Bank B CC27..30) -> P4/P2 DJ Highpass -> OutputGuard ->
//       OutputClip (when P1 drive is on) -> Out 1.
//   - Group B (keys 6..11: F#, G, G#, A, A#, B) -> Out 2 (OUT R / output->right) ONLY:
//       FX3 (MCC Bank C CC85..88) -> Out 2.
//       NO filters, NO drive, NO crossfeed with Group A / Out 1 even with FX.

#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "audio/mod/Biquad.h"
#include "audio/apps/sampler/sampler_dsp.h"
#include "audio/apps/motion_recorder.h"
#include "audio/apps/fx/delay_fx.h"
#include "audio/apps/fx/rumble_fx.h"
#include "audio/apps/fx/noop_fx.h"
#include "audio/apps/fx/metalverb_fx.h"
#include "audio/apps/fx/freqshift_fx.h"

#define CONFIG_FX1_INDEX 0
#define CONFIG_FX2_INDEX 1
#define CONFIG_FX3_INDEX 2
#define CONFIG_SPLIT_AUDIO_INDEX 3

#define CONFIG_FX_NOOP 0
#define CONFIG_FX_DELAY 1
#define CONFIG_FX_METALVERB 2
#define CONFIG_FX_RUMBLE 3
#define CONFIG_FX_FREQSHIFT 4

// P1 / P2 (this module, not BM): P1 = group A drive, P2 = resonance of the
// group A highpass (P4); see audio/apps/sampler/sampler_dsp.h. They arrive on
// ADC0 / ADC1 through the CV1 / CV2 jacks. Unpatched, a knob gives 0..+5 V,
// which the level shift puts at 1.63..3.01 V = ADC ~2020..3735 (patched, the
// knob scales the CV; negative CV clamps to off).
#define KNOB_P12_ADC_ZERO 2020
#define KNOB_P12_ADC_FULL 3735
#define KNOB_P12_ADC_DIFF_THRESHOLD 20
#define KNOB_P12_READ_INTERVAL_MS 2

class SamplerRouting {
public:
    Biquad lowpassFilter{Biquad::FilterType::LOWPASS};
    Biquad highpassFilter{Biquad::FilterType::HIGHPASS};
    DjHighpass djHighpass;
    KickDrive drive;
    OutputGuard outputGuard;
    volatile bool driveOn = false;
    volatile bool resonanceOn = false;

    AudioFX* fx1 = nullptr;
    AudioFX* fx2 = nullptr;
    AudioFX* fx3 = nullptr;

    SamplerRouting() = default;

    ~SamplerRouting() {
        delete fx1;
        delete fx2;
        delete fx3;
    }

    static uint8_t defaultFxForSlot(uint8_t fxIndex) {
        if (fxIndex == CONFIG_FX2_INDEX) {
            return CONFIG_FX_METALVERB;
        }
        return CONFIG_FX_NOOP;
    }

    static const char* fxName(uint8_t fxValue) {
        switch (fxValue) {
            case CONFIG_FX_NOOP: return "noop";
            case CONFIG_FX_DELAY: return "delay";
            case CONFIG_FX_METALVERB: return "metalverb";
            case CONFIG_FX_RUMBLE: return "rumble";
            case CONFIG_FX_FREQSHIFT: return "freqshift";
            default: return nullptr;
        }
    }

    static int8_t fxFromName(const char* name) {
        if (name == nullptr) {
            return -1;
        }
        size_t len = strlen(name);
        while (len > 0 && (name[len - 1] == ' ' || name[len - 1] == '\t' ||
                           name[len - 1] == '\r' || name[len - 1] == '\n')) {
            --len;
        }
        if (len == 4 && memcmp(name, "noop", 4) == 0) return CONFIG_FX_NOOP;
        if (len == 5 && memcmp(name, "delay", 5) == 0) return CONFIG_FX_DELAY;
        if (len == 9 && memcmp(name, "metalverb", 9) == 0) return CONFIG_FX_METALVERB;
        if (len == 6 && memcmp(name, "rumble", 6) == 0) return CONFIG_FX_RUMBLE;
        if (len == 9 && memcmp(name, "freqshift", 9) == 0) return CONFIG_FX_FREQSHIFT;
        return -1;
    }

    static float normalizeCV12(uint16_t value) {
        return value / 4095.0f;
    }

    // P1 / P2 knob range rescaled to 0..1 (fully down = 0 = off).
    static float knobNormalizeP12(uint16_t value) {
        float norm = (value - (float)KNOB_P12_ADC_ZERO) /
                     (float)(KNOB_P12_ADC_FULL - KNOB_P12_ADC_ZERO);
        return std::clamp(norm, 0.0f, 1.0f);
    }

    static AudioFX* createFx(uint8_t fxValue) {
        switch (fxValue) {
            case CONFIG_FX_NOOP: return new NoopFX;
            case CONFIG_FX_DELAY: return new DelayFX;
            case CONFIG_FX_METALVERB: return new MetalVerbFX;
            case CONFIG_FX_RUMBLE: return new RumbleFX;
            case CONFIG_FX_FREQSHIFT: return new FreqShiftFX;
            default: return new NoopFX;
        }
    }

    void init(AudioManager* audioManager, uint16_t bpm,
              uint8_t fx1Value, uint8_t fx2Value, uint8_t fx3Value) {
        float sr = (float)audioManager->getDac()->getSampleRate();
        lowpassFilter.init(sr);
        highpassFilter.init(sr);
        djHighpass.init(sr);
        drive.init(sr);
        outputGuard.init(sr);

        setFX(CONFIG_FX1_INDEX, fx1Value, audioManager, bpm);
        setFX(CONFIG_FX2_INDEX, fx2Value, audioManager, bpm);
        setFX(CONFIG_FX3_INDEX, fx3Value, audioManager, bpm);
    }

    void setFX(uint8_t index, uint8_t value, AudioManager* audioManager, uint16_t bpm) {
        AudioFX** targetFx = nullptr;
        switch (index) {
            case CONFIG_FX1_INDEX: targetFx = &fx1; break;
            case CONFIG_FX2_INDEX: targetFx = &fx2; break;
            case CONFIG_FX3_INDEX: targetFx = &fx3; break;
            default: return;
        }
        AudioFX* newFx = createFx(value);
        newFx->init(audioManager);
        newFx->setBPM(bpm);
        AudioFX* oldFx = *targetFx;
        *targetFx = newFx;
        delete oldFx;
    }

    void setBPM(uint16_t bpm) {
        if (fx1) fx1->setBPM(bpm);
        if (fx2) fx2->setBPM(bpm);
        if (fx3) fx3->setBPM(bpm);
    }

    void applyP1(uint16_t p1) {
        driveOn = drive.setDrive(knobNormalizeP12(p1));
    }

    void applyP2(uint16_t p2) {
        resonanceOn = djHighpass.setResonance(knobNormalizeP12(p2));
    }

    void applyP3(uint16_t cv1) {
        float cv1Norm = 1.0f - normalizeCV12(cv1);
        float cutoff = 50.0f * powf(20000.0f / 50.0f, cv1Norm * cv1Norm);
        lowpassFilter.setCutoff(cutoff);
    }

    void applyP4(uint16_t cv2) {
        float cv2Norm = normalizeCV12(cv2);
        float cutoff = SamplerDsp::p4Cutoff(cv2Norm);
        highpassFilter.setCutoff(cutoff);
        djHighpass.setCutoff(cutoff);
    }

    // MCC CC -> FX parameter:
    //   Bank A CC20..23 -> FX1 (Group A -> Out 1)
    //   Bank B CC27..30 -> FX2 (Group A -> Out 1)
    //   Bank C CC85..88 -> FX3 (Group B -> Out 2)
    // Returns false for any other CC.
    bool applyFxCc(uint8_t cc, uint8_t value) {
        int index = MotionRecorder::ccIndex(cc);
        if (index < 0) {
            return false;
        }
        AudioFX* bankFx[3] = {fx1, fx2, fx3};
        AudioFX* fx = bankFx[index / MotionRecorder::MCC_CCS_PER_BANK];
        if (fx == nullptr) {
            return false;
        }
        fx->setParameter(index % MotionRecorder::MCC_CCS_PER_BANK,
                         (value & 0x7F) / 127.0f);
        return true;
    }

    // Strict split-output audio step:
    //   Group A (keys 0..5) -> Out 1 (outLeft) ONLY, with drive, filters, FX1, FX2.
    //   Group B (keys 6..11) -> Out 2 (outRight) ONLY, with FX3 ONLY (no filters/drive).
    //   Onset gates are isolated per group so even RumbleFX never crossfeeds.
    __attribute__((always_inline)) inline void process(
        float sumGroupA, bool groupAOnset,
        float sumGroupB, bool groupBOnset,
        float& outLeft, float& outRight) {

        if (fx1) fx1->setGate(groupAOnset);
        if (fx2) fx2->setGate(groupAOnset);

        // Group A -> Out 1 (OUT L): P1 drive -> P3 lowpass -> FX1 -> FX2 -> P4/P2 DJ highpass -> guard -> clip
        float a = drive.process(sumGroupA);
        a = lowpassFilter.process(a);
        if (fx1) a = fx1->process(a);
        if (fx2) a = fx2->process(a);
        a = djHighpass.process(a, highpassFilter.process(a));
        a = outputGuard.process(a, resonanceOn);
        if (driveOn) {
            a = SamplerDsp::outputClip(a);
        }

        // Group B -> Out 2 (OUT R): FX3 only, no filtering/drive, zero crossfeed
        if (fx3) fx3->setGate(groupBOnset);
        float b = fx3 ? fx3->process(sumGroupB) : sumGroupB;

        outLeft = a;
        outRight = b;
    }
};
