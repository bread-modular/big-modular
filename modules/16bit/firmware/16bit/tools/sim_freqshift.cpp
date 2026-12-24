// Pure numerical host regression tests for FreqShiftFX (true SSB frequency
// shifter). No audio/WAV files generated. Run via ../test.sh.

#define BM_HOST_BUILD 1

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// Minimal AudioManager shim matching firmware interface.
class HostDAC {
public:
    explicit HostDAC(uint32_t sr) : sr_(sr) {}
    uint32_t getSampleRate() const { return sr_; }
private:
    uint32_t sr_;
};

class AudioManager {
public:
    explicit AudioManager(uint32_t sr = 44100) : dac_(sr) {}
    HostDAC* getDac() { return &dac_; }
private:
    HostDAC dac_;
};

#include "audio/apps/fx/freqshift_fx.h"

static int checks = 0;
static int failures = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        checks++;                                           \
        if (!(cond)) {                                      \
            failures++;                                     \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);     \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

static constexpr uint32_t SR = 44100;

// Windowed single-frequency DFT amplitude (Hann window, exact coherent scaling).
static double toneAmplitude(const std::vector<float>& buf, size_t start, double freqHz, double sr) {
    size_t n = buf.size() - start;
    double re = 0.0, im = 0.0, wSum = 0.0;
    const double twoPi = 2.0 * M_PI;
    for (size_t i = 0; i < n; ++i) {
        double w = 0.5 * (1.0 - cos(twoPi * (double)i / (double)(n - 1)));
        double ang = twoPi * freqHz * (double)(start + i) / sr;
        double x = (double)buf[start + i] * w;
        re += x * cos(ang);
        im -= x * sin(ang);
        wSum += w;
    }
    return 2.0 * hypot(re, im) / wSum;
}

static double ampToDb(double amp, double ref) {
    if (ref <= 1e-15) return -200.0;
    double r = amp / ref;
    if (r < 1e-12) r = 1e-12;
    return 20.0 * log10(r);
}

// 1. Metadata, footprint size, defaults, bipolar deadzone & monotonicity.
static void testMetadataAndCurves() {
    printf("  [1] Metadata, defaults, memory footprint, and bipolar curves\n");
    AudioManager mgr(SR);
    FreqShiftFX fx;
    fx.init(&mgr);

    CHECK(strcmp(fx.getName(), "FreqShift") == 0, "name mismatch: %s", fx.getName());
    CHECK(fx.getParameterCount() == 4, "param count %u != 4", fx.getParameterCount());
    CHECK(strcmp(fx.getParameterName(0), "Shift") == 0, "param 0 name");
    CHECK(strcmp(fx.getParameterName(1), "Fine") == 0, "param 1 name");
    CHECK(strcmp(fx.getParameterName(2), "Wet/Dry") == 0, "param 2 name");
    CHECK(strcmp(fx.getParameterName(3), "Feedback") == 0, "param 3 name");
    CHECK(fabsf(fx.getParameter(0) - 0.5f) < 1e-6f, "default Shift != 0.5");
    CHECK(fabsf(fx.getParameter(1) - 0.5f) < 1e-6f, "default Fine != 0.5");
    CHECK(fabsf(fx.getParameter(2) - 1.0f) < 1e-6f, "default Wet/Dry != 1.0");
    CHECK(fabsf(fx.getParameter(3) - 0.0f) < 1e-6f, "default Feedback != 0.0");
    CHECK(sizeof(FreqShiftFX) < 512, "FreqShiftFX state too large: %zu B", sizeof(FreqShiftFX));

    // Neutral center deadzone: 7-bit CC 62, 63, 64, 65 all map to exact 0.0 Hz.
    for (int cc = 62; cc <= 65; ++cc) {
        float v = cc / 127.0f;
        CHECK(FreqShiftFX::coarseShiftHz(v) == 0.0f, "CC %d coarse shift %.6f != 0", cc, FreqShiftFX::coarseShiftHz(v));
        CHECK(FreqShiftFX::fineShiftHz(v) == 0.0f, "CC %d fine shift %.6f != 0", cc, FreqShiftFX::fineShiftHz(v));
    }
    CHECK(FreqShiftFX::coarseShiftHz(0.5f) == 0.0f, "exact 0.5 coarse != 0");
    CHECK(FreqShiftFX::fineShiftHz(0.5f) == 0.0f, "exact 0.5 fine != 0");

    // Endpoints and symmetry.
    CHECK(fabsf(FreqShiftFX::coarseShiftHz(0.0f) + 2000.0f) < 1e-3f, "coarse min != -2000 Hz");
    CHECK(fabsf(FreqShiftFX::coarseShiftHz(1.0f) - 2000.0f) < 1e-3f, "coarse max != +2000 Hz");
    CHECK(fabsf(FreqShiftFX::fineShiftHz(0.0f) + 20.0f) < 1e-3f, "fine min != -20 Hz");
    CHECK(fabsf(FreqShiftFX::fineShiftHz(1.0f) - 20.0f) < 1e-3f, "fine max != +20 Hz");
    CHECK(fabsf(FreqShiftFX::feedbackGain(0.0f)) < 1e-6f, "feedback min != 0");
    CHECK(fabsf(FreqShiftFX::feedbackGain(1.0f) - 0.85f) < 1e-6f, "feedback max != 0.85");

    for (int k = 1; k <= 50; ++k) {
        float d = k * 0.01f;
        float cp = FreqShiftFX::coarseShiftHz(0.5f + d);
        float cm = FreqShiftFX::coarseShiftHz(0.5f - d);
        float fp = FreqShiftFX::fineShiftHz(0.5f + d);
        float fm = FreqShiftFX::fineShiftHz(0.5f - d);
        CHECK(fabsf(cp + cm) < 1e-3f, "coarse asymmetry at d=%.2f: %+.4f vs %+.4f", d, cp, cm);
        CHECK(fabsf(fp + fm) < 1e-4f, "fine asymmetry at d=%.2f: %+.4f vs %+.4f", d, fp, fm);
    }

    // Monotonicity across all 128 MIDI CC values.
    float prevCoarse = -1e9f, prevFine = -1e9f;
    for (int cc = 0; cc <= 127; ++cc) {
        float v = cc / 127.0f;
        float c = FreqShiftFX::coarseShiftHz(v);
        float f = FreqShiftFX::fineShiftHz(v);
        CHECK(c >= prevCoarse, "coarse not monotonic at CC %d", cc);
        CHECK(f >= prevFine, "fine not monotonic at CC %d", cc);
        prevCoarse = c;
        prevFine = f;
    }
    CHECK(FreqShiftFX::coarseShiftHz(66.0f / 127.0f) > 0.0f, "CC 66 should be positive");
    CHECK(FreqShiftFX::coarseShiftHz(61.0f / 127.0f) < 0.0f, "CC 61 should be negative");
}

// 2. Fast quadrature oscillator accuracy (all 4 quadrants, zero libm calls).
static void testQuadratureOscillator() {
    printf("  [2] Fast quadrature oscillator accuracy\n");
    double maxSinErr = 0.0, maxCosErr = 0.0, maxNormErr = 0.0;
    const uint32_t steps = 4096;
    for (uint32_t i = 0; i < steps; ++i) {
        uint32_t p = (uint32_t)(((uint64_t)i << 32) / steps);
        double ang = (double)p * (2.0 * M_PI / 4294967296.0);
        double es = sin(ang), ec = cos(ang);
        double fs = (double)FreqShiftFX::fastSinU32(p);
        double fc = (double)FreqShiftFX::fastCosU32(p);
        maxSinErr = fmax(maxSinErr, fabs(fs - es));
        maxCosErr = fmax(maxCosErr, fabs(fc - ec));
        maxNormErr = fmax(maxNormErr, fabs(fs * fs + fc * fc - 1.0));
    }
    CHECK(maxSinErr < 5.0e-6, "fastSinU32 max err %.3e", maxSinErr);
    CHECK(maxCosErr < 5.0e-6, "fastCosU32 max err %.3e", maxCosErr);
    CHECK(maxNormErr < 1.0e-5, "fastSin/Cos unit circle err %.3e", maxNormErr);
    printf("      oscillator max err: sin=%.2e cos=%.2e norm=%.2e\n", maxSinErr, maxCosErr, maxNormErr);
}

// 3. True SSB direction & unwanted-sideband (image) rejection across audio band.
static void testSsbDirectionAndImageRejection() {
    printf("  [3] True SSB direction (+/- Hz) and image rejection across 50 Hz .. 16 kHz\n");
    AudioManager mgr(SR);

    struct Case {
        double f0;
        float shiftParam;
        float fineParam;
    };
    const Case cases[] = {
        // Coarse positive & negative shifts across low, mid, high audio band
        {50.0,    0.70f, 0.50f},  // low bass shifted UP
        {100.0,   0.75f, 0.50f},  // bass shifted UP (~+500 Hz)
        {100.0,   0.40f, 0.50f},  // bass shifted DOWN
        {440.0,   0.70f, 0.50f},  // A4 shifted UP
        {440.0,   0.30f, 0.50f},  // A4 shifted DOWN
        {1000.0,  0.75f, 0.50f},  // 1 kHz shifted UP (~+500 Hz)
        {1000.0,  0.25f, 0.50f},  // 1 kHz shifted DOWN (~-500 Hz)
        {3000.0,  0.90f, 0.50f},  // 3 kHz shifted UP (~+1320 Hz)
        {3000.0,  0.10f, 0.50f},  // 3 kHz shifted DOWN (~-1320 Hz)
        {10000.0, 1.00f, 0.50f},  // 10 kHz shifted UP (+2000 Hz)
        {10000.0, 0.00f, 0.50f},  // 10 kHz shifted DOWN (-2000 Hz)
        {16000.0, 0.80f, 0.50f},  // 16 kHz shifted UP
        {16000.0, 0.20f, 0.50f},  // 16 kHz shifted DOWN
        // Fine-only shifts (+20 Hz, -20 Hz, +10 Hz, -10 Hz)
        {1000.0,  0.50f, 1.00f},  // +20.0 Hz
        {1000.0,  0.50f, 0.00f},  // -20.0 Hz
        {1000.0,  0.50f, 0.75f},  // ~+9.69 Hz
        {1000.0,  0.50f, 0.25f},  // ~-9.69 Hz
        // Combined coarse + fine (canceling & additive)
        {1000.0,  0.75f, 1.00f},  // coarse + fine UP
        {1000.0,  0.25f, 0.00f},  // coarse + fine DOWN
    };

    double worstRejDb = -200.0;
    double worstGainErrDb = 0.0;
    const size_t totalN = 24576;
    const size_t settleN = 8192;

    for (const auto& tc : cases) {
        FreqShiftFX fx;
        fx.setParameter(0, tc.shiftParam);
        fx.setParameter(1, tc.fineParam);
        fx.setParameter(2, 1.0f); // 100% wet
        fx.setParameter(3, 0.0f); // 0% feedback
        fx.init(&mgr);

        double fShift = (double)fx.getTargetShiftHz();
        double fDesired = fabs(tc.f0 + fShift);
        double fImage = fabs(tc.f0 - fShift);

        std::vector<float> out(totalN);
        for (size_t i = 0; i < totalN; ++i) {
            float x = sinf(2.0f * (float)M_PI * (float)tc.f0 * (float)i / (float)SR);
            out[i] = fx.process(x);
        }

        double aDes = toneAmplitude(out, settleN, fDesired, SR);
        double aImg = toneAmplitude(out, settleN, fImage, SR);
        double aOrig = toneAmplitude(out, settleN, tc.f0, SR);
        double rejDb = ampToDb(aImg, aDes);
        double origDb = ampToDb(aOrig, aDes);
        double gainErrDb = fabs(20.0 * log10(fmax(aDes, 1e-12)));

        worstRejDb = fmax(worstRejDb, rejDb);
        worstGainErrDb = fmax(worstGainErrDb, gainErrDb);

        CHECK(aDes > 0.985 && aDes < 1.015,
              "f0=%.0f shift=%+.1f: desired(%.1fHz) amp=%.5f out of unity",
              tc.f0, fShift, fDesired, aDes);
        CHECK(rejDb < -60.0,
              "f0=%.0f shift=%+.1f: image(%.1fHz) rejection %.2f dB worse than -60 dB",
              tc.f0, fShift, fImage, rejDb);
        // Only check original suppression when fShift is large enough to resolve cleanly from f0
        if (fabs(fShift) >= 15.0) {
            CHECK(origDb < -60.0,
                  "f0=%.0f shift=%+.1f: original bleed %.2f dB worse than -60 dB",
                  tc.f0, fShift, origDb);
        }
    }
    printf("      worst image rejection across 19 cases: %.2f dB (max gain err %.4f dB)\n",
           worstRejDb, worstGainErrDb);
}

// 4. Neutral center pass-through & Wet/Dry mix accuracy.
static void testNeutralCenterAndMix() {
    printf("  [4] Neutral center pass-through & Wet/Dry mix (0%%, 50%%, 100%%)\n");
    AudioManager mgr(SR);

    // 4a. Default / neutral center (CC 62..65) passes dry bit-for-bit at any mix.
    const float mixLevels[] = {0.0f, 0.5f, 1.0f};
    for (float mixVal : mixLevels) {
        for (int cc = 62; cc <= 65; ++cc) {
            FreqShiftFX fx;
            fx.setParameter(0, cc / 127.0f);
            fx.setParameter(1, cc / 127.0f);
            fx.setParameter(2, mixVal);
            fx.setParameter(3, 0.0f);
            fx.init(&mgr);

            bool exact = true;
            for (int i = 0; i < 1024; ++i) {
                float x = 0.7f * sinf(2.0f * (float)M_PI * 440.0f * i / SR) +
                          0.2f * cosf(2.0f * (float)M_PI * 3300.0f * i / SR);
                if (fx.process(x) != x) {
                    exact = false;
                    break;
                }
            }
            CHECK(exact, "neutral center (CC %d, mix %.1f) altered dry signal", cc, mixVal);
        }
    }

    // 4b. Shift away, then return to neutral center -> smoothly settles back to exact dry.
    {
        FreqShiftFX fx;
        fx.init(&mgr);
        fx.setParameter(0, 0.8f); // engage shift
        fx.setParameter(2, 0.5f); // 50% mix
        for (int i = 0; i < 4000; ++i) {
            fx.process(0.5f * sinf(2.0f * (float)M_PI * 500.0f * i / SR));
        }
        fx.setParameter(0, 64.0f / 127.0f); // back to neutral center
        for (int i = 0; i < 6000; ++i) {
            fx.process(0.5f * sinf(2.0f * (float)M_PI * 500.0f * i / SR));
        }
        bool settledExact = true;
        for (int i = 0; i < 512; ++i) {
            float x = 0.5f * sinf(2.0f * (float)M_PI * 500.0f * i / SR);
            if (fx.process(x) != x) {
                settledExact = false;
                break;
            }
        }
        CHECK(settledExact, "returning to neutral center did not settle to exact dry");
    }

    // 4c. Wet/Dry = 0.0 -> exact dry bypass even with Shift & Feedback maxed.
    {
        FreqShiftFX fx;
        fx.setParameter(0, 1.0f); // +2000 Hz
        fx.setParameter(1, 1.0f); // +20 Hz
        fx.setParameter(2, 0.0f); // 0% wet
        fx.setParameter(3, 1.0f); // 100% feedback
        fx.init(&mgr);

        bool exact = true;
        for (int i = 0; i < 2048; ++i) {
            float x = 0.6f * sinf(2.0f * (float)M_PI * 1000.0f * i / SR);
            if (fx.process(x) != x) {
                exact = false;
                break;
            }
        }
        CHECK(exact, "Wet/Dry=0 was not exact dry bypass");
    }

    // 4d. Wet/Dry = 0.5 with +400 Hz shift -> both original (1000 Hz) and shifted (~1400 Hz) ~0.5, image < -60 dB.
    {
        FreqShiftFX fx;
        fx.setParameter(0, 0.72f);
        fx.setParameter(1, 0.50f);
        fx.setParameter(2, 0.50f); // 50% mix
        fx.setParameter(3, 0.00f);
        fx.init(&mgr);

        double fShift = (double)fx.getTargetShiftHz();
        const size_t N = 24576;
        std::vector<float> out(N);
        for (size_t i = 0; i < N; ++i) {
            out[i] = fx.process(sinf(2.0f * (float)M_PI * 1000.0f * (float)i / SR));
        }
        double aOrig = toneAmplitude(out, 8192, 1000.0, SR);
        double aDes = toneAmplitude(out, 8192, 1000.0 + fShift, SR);
        double aImg = toneAmplitude(out, 8192, 1000.0 - fShift, SR);
        CHECK(fabs(aOrig - 0.5) < 0.015, "50%% mix orig amp %.4f != 0.5", aOrig);
        CHECK(fabs(aDes - 0.5) < 0.015, "50%% mix shifted amp %.4f != 0.5", aDes);
        CHECK(ampToDb(aImg, aDes) < -60.0, "50%% mix image rej %.2f dB", ampToDb(aImg, aDes));
    }
}

// 5. Feedback cascading shift, silence invariance, click-free sweeps & 60s stability.
static void testFeedbackSilenceAndStability() {
    printf("  [5] Feedback cascading harmonics, silence invariance, click-free sweeps, 60s stability\n");
    AudioManager mgr(SR);

    // 5a. Feedback creates second-order shifted partial at f0 + 2*fShift.
    {
        FreqShiftFX fx;
        fx.setParameter(0, 0.70f); // ~+340 Hz
        fx.setParameter(1, 0.50f);
        fx.setParameter(2, 1.00f);
        fx.setParameter(3, 0.65f); // strong feedback
        fx.init(&mgr);

        double fShift = (double)fx.getTargetShiftHz();
        const size_t N = 24576;
        std::vector<float> out(N);
        for (size_t i = 0; i < N; ++i) {
            out[i] = fx.process(0.3f * sinf(2.0f * (float)M_PI * 500.0f * (float)i / SR));
        }
        double a1 = toneAmplitude(out, 8192, 500.0 + fShift, SR);
        double a2 = toneAmplitude(out, 8192, 500.0 + 2.0 * fShift, SR);
        CHECK(a1 > 0.15, "feedback primary shifted partial too weak: %.4f", a1);
        CHECK(a2 > 0.05, "feedback cascading partial (f0 + 2*fShift) missing: %.4f", a2);
    }

    // 5b. Silence invariance: zero input -> exact zero output across extreme settings.
    {
        FreqShiftFX fx;
        fx.setParameter(0, 1.0f);
        fx.setParameter(1, 0.0f);
        fx.setParameter(2, 1.0f);
        fx.setParameter(3, 1.0f);
        fx.init(&mgr);

        bool allZero = true;
        for (int i = 0; i < 8192; ++i) {
            if (fx.process(0.0f) != 0.0f) {
                allZero = false;
                break;
            }
        }
        CHECK(allZero, "silence input produced non-zero output");
    }

    // 5c. Click-free step transition when engaging shift & sweeping controls.
    {
        FreqShiftFX fx;
        fx.init(&mgr);
        float prev = 0.0f;
        float maxStep = 0.0f;
        for (int i = 0; i < 8000; ++i) {
            if (i == 1000) fx.setParameter(0, 0.85f); // sudden CC jump
            if (i == 3000) fx.setParameter(0, 0.15f); // sudden reversal across 0 Hz
            if (i == 5000) fx.setParameter(2, 0.0f);  // sudden wet->dry
            if (i == 6500) fx.setParameter(2, 1.0f);  // sudden dry->wet
            float x = 0.5f * sinf(2.0f * (float)M_PI * 220.0f * i / SR);
            float y = fx.process(x);
            if (i > 0) {
                maxStep = fmaxf(maxStep, fabsf(y - prev));
            }
            prev = y;
        }
        CHECK(maxStep < 0.25f, "harsh click on parameter jump: maxStep=%.4f", maxStep);
    }

    // 5d. Long-run stability: 60 seconds at full feedback, rapid shifts, bursts & decay to 0.
    {
        FreqShiftFX fx;
        fx.init(&mgr);
        fx.setParameter(2, 1.0f);
        fx.setParameter(3, 1.0f); // max feedback (0.85 internal)

        uint32_t rng = 0x12345678u;
        bool allFinite = true;
        float peak = 0.0f;
        const int totalSamples = 60 * (int)SR;
        for (int i = 0; i < totalSamples; ++i) {
            if ((i % 4410) == 0) {
                float s = ((i / 4410) % 2 == 0) ? 1.0f : 0.0f;
                fx.setParameter(0, s);
                fx.setParameter(1, 1.0f - s);
            }
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            float noise = ((int32_t)rng) / 2147483648.0f;
            float y = fx.process(noise);
            if (!std::isfinite(y)) {
                allFinite = false;
                break;
            }
            peak = fmaxf(peak, fabsf(y));
        }
        CHECK(allFinite, "non-finite output during 60s max-feedback stress test");
        CHECK(peak <= 1.26f, "runaway amplitude during 60s stress test: peak=%.4f", peak);
        printf("      60s max-feedback stress: finite, peak=%.4f\n", peak);

        // Tail must decay cleanly toward silence once input stops.
        float tailPeak = 0.0f;
        for (int i = 0; i < 44100; ++i) {
            float y = fx.process(0.0f);
            if (i > 30000) tailPeak = fmaxf(tailPeak, fabsf(y));
        }
        CHECK(tailPeak < 1.0e-3f, "feedback tail failed to decay: tailPeak=%.6f", tailPeak);
    }
}

int main() {
    printf("sim_freqshift:\n");
    testMetadataAndCurves();
    testQuadratureOscillator();
    testSsbDirectionAndImageRejection();
    testNeutralCenterAndMix();
    testFeedbackSilenceAndStability();

    printf("=== %d checks, %d failures ===\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
