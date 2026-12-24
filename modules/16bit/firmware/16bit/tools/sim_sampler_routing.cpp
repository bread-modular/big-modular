// Host regression tests for the Eurorack 16bit sampler split-output routing,
// MCC FX control (Banks A / B / C), WAV parsing, legacy sample compatibility,
// and total memory budget. Pure functional numerical checks (no audio/WAV
// file generation). Run through ../test.sh.

#define BM_HOST_BUILD 1

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// Minimal host AudioManager / PSRAM shims so we test the ACTUAL firmware
// AudioFX, Delay, DelayFX, MetalVerbFX, RumbleFX, NoopFX, and SamplerRouting.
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

class PSRAM {
public:
    static constexpr uint32_t PSRAM_SIZE_BYTES = 8 * 1024 * 1024;
    static PSRAM* getInstance() {
        static PSRAM inst;
        return &inst;
    }
    volatile uint8_t* alloc(uint32_t size) {
        uint32_t aligned = (pos_ + 3u) & ~3u;
        if (size > PSRAM_SIZE_BYTES || aligned > PSRAM_SIZE_BYTES - size) {
            return nullptr;
        }
        volatile uint8_t* ptr = buf_.data() + aligned;
        pos_ = aligned + size;
        return ptr;
    }
    void freeall() { pos_ = 0; }
    uint32_t getUsageInBytes() const { return pos_; }
private:
    PSRAM() : buf_(PSRAM_SIZE_BYTES, 0) {}
    std::vector<uint8_t> buf_;
    uint32_t pos_ = 0;
};

#include "audio/apps/sampler/sampler_routing.h"
#include "audio/apps/sampler/sampler_wav.h"
#include "audio/apps/motion_recorder.h"
#include "utils/base64.h"
#include "utils/crc32.h"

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

static void writeU16LE(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back((uint8_t)(v & 0xFF));
    out.push_back((uint8_t)((v >> 8) & 0xFF));
}

static void writeU32LE(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((uint8_t)(v & 0xFF));
    out.push_back((uint8_t)((v >> 8) & 0xFF));
    out.push_back((uint8_t)((v >> 16) & 0xFF));
    out.push_back((uint8_t)((v >> 24) & 0xFF));
}

static void writeTag(std::vector<uint8_t>& out, const char tag[4]) {
    for (int i = 0; i < 4; ++i) out.push_back((uint8_t)tag[i]);
}

static std::vector<uint8_t> makeWav(const std::vector<int16_t>& pcm,
                                    uint16_t format = 1,
                                    uint16_t channels = 1,
                                    uint32_t sampleRate = 44100,
                                    uint16_t bitsPerSample = 16,
                                    bool addExtraChunks = false) {
    std::vector<uint8_t> body;
    if (addExtraChunks) {
        // Odd-sized JUNK chunk to verify RIFF 2-byte pad handling.
        writeTag(body, "JUNK");
        writeU32LE(body, 5);
        for (int i = 0; i < 5; ++i) body.push_back(0xAA);
        body.push_back(0x00); // pad byte
    }
    writeTag(body, "fmt ");
    writeU32LE(body, 16);
    writeU16LE(body, format);
    writeU16LE(body, channels);
    writeU32LE(body, sampleRate);
    uint32_t byteRate = sampleRate * channels * (bitsPerSample / 8);
    uint16_t blockAlign = channels * (bitsPerSample / 8);
    writeU32LE(body, byteRate);
    writeU16LE(body, blockAlign);
    writeU16LE(body, bitsPerSample);

    if (addExtraChunks) {
        writeTag(body, "LIST");
        writeU32LE(body, 8);
        for (int i = 0; i < 8; ++i) body.push_back((uint8_t)(i + 1));
    }

    writeTag(body, "data");
    writeU32LE(body, (uint32_t)(pcm.size() * sizeof(int16_t)));
    for (int16_t s : pcm) {
        writeU16LE(body, (uint16_t)s);
    }

    if (addExtraChunks) {
        writeTag(body, "INFO");
        writeU32LE(body, 4);
        writeTag(body, "TEST");
    }

    std::vector<uint8_t> wav;
    writeTag(wav, "RIFF");
    writeU32LE(wav, (uint32_t)(4 + body.size()));
    writeTag(wav, "WAVE");
    wav.insert(wav.end(), body.begin(), body.end());
    return wav;
}

// 1. Key mapping (0..5 -> Out 1 ONLY, 6..11 -> Out 2 ONLY) across all MIDI notes.
static void testKeyMappingAndSplitOutputs() {
    printf("  [1] Key mapping & strict split Out 1 / Out 2 routing\n");
    AudioManager mgr(SR);
    PSRAM::getInstance()->freeall();
    SamplerRouting r;
    r.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_NOOP, CONFIG_FX_NOOP);
    r.applyP1(KNOB_P12_ADC_ZERO); // drive off
    r.applyP2(KNOB_P12_ADC_ZERO); // resonance off
    r.applyP3(0);                 // LP open (20 kHz)
    r.applyP4(0);                 // HP open (20 Hz)

    // Check every MIDI note 0..127 maps via note % 12 into Group A (0..5) or Group B (6..11).
    for (int note = 0; note < 128; ++note) {
        int slot = note % 12;
        bool isGroupA = (slot < SamplerWav::GROUP_A_COUNT);
        float aIn = isGroupA ? 0.5f : 0.0f;
        float bIn = isGroupA ? 0.0f : 0.5f;
        float outL = 0.0f, outR = 0.0f;
        r.process(aIn, isGroupA, bIn, !isGroupA, outL, outR);
        if (isGroupA) {
            CHECK(outR == 0.0f, "note %d (slot %d, Group A) leaked to Out 2: %.9f", note, slot, outR);
        } else {
            CHECK(outR == 0.5f, "note %d (slot %d, Group B) Out 2 mismatch: %.9f", note, slot, outR);
        }
    }

    // Isolated impulse on each slot 0..11 with fresh routing state.
    for (int slot = 0; slot < SamplerWav::TOTAL_SLOTS; ++slot) {
        PSRAM::getInstance()->freeall();
        SamplerRouting iso;
        iso.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_NOOP, CONFIG_FX_NOOP);
        iso.applyP1(KNOB_P12_ADC_ZERO);
        iso.applyP2(KNOB_P12_ADC_ZERO);
        iso.applyP3(0);
        iso.applyP4(0);

        bool isGroupA = (slot < SamplerWav::GROUP_A_COUNT);
        float maxL = 0.0f, maxR = 0.0f;
        for (int i = 0; i < 512; ++i) {
            float sig = (i < 64) ? 0.6f * sinf(2.0f * (float)M_PI * 220.0f * i / SR) : 0.0f;
            float outL = 0.0f, outR = 0.0f;
            iso.process(isGroupA ? sig : 0.0f, isGroupA && i == 0,
                        isGroupA ? 0.0f : sig, !isGroupA && i == 0,
                        outL, outR);
            maxL = fmaxf(maxL, fabsf(outL));
            maxR = fmaxf(maxR, fabsf(outR));
        }
        if (isGroupA) {
            CHECK(maxL > 0.1f, "slot %d (Group A) silent on Out 1 (maxL=%.6f)", slot, maxL);
            CHECK(maxR == 0.0f, "slot %d (Group A) bled into Out 2 (maxR=%.9f)", slot, maxR);
        } else {
            CHECK(maxR > 0.1f, "slot %d (Group B) silent on Out 2 (maxR=%.6f)", slot, maxR);
            CHECK(maxL == 0.0f, "slot %d (Group B) bled into Out 1 (maxL=%.9f)", slot, maxL);
        }
    }
}

// 2. Zero crossfeed across ALL FX combinations (including RumbleFX, DelayFX,
//    MetalVerbFX, FreqShiftFX) and full drive/filters/resonance.
static void testZeroCrossfeedWithAllFx() {
    printf("  [2] Zero crossfeed across all FX (Delay, MetalVerb, Rumble, FreqShift) + drive/filters\n");
    AudioManager mgr(SR);
    const uint8_t fxCombos[][3] = {
        {CONFIG_FX_RUMBLE, CONFIG_FX_METALVERB, CONFIG_FX_DELAY},
        {CONFIG_FX_DELAY, CONFIG_FX_RUMBLE, CONFIG_FX_RUMBLE},
        {CONFIG_FX_METALVERB, CONFIG_FX_DELAY, CONFIG_FX_METALVERB},
        {CONFIG_FX_RUMBLE, CONFIG_FX_RUMBLE, CONFIG_FX_RUMBLE},
        {CONFIG_FX_FREQSHIFT, CONFIG_FX_METALVERB, CONFIG_FX_FREQSHIFT},
        {CONFIG_FX_RUMBLE, CONFIG_FX_FREQSHIFT, CONFIG_FX_DELAY},
        {CONFIG_FX_FREQSHIFT, CONFIG_FX_FREQSHIFT, CONFIG_FX_FREQSHIFT},
    };

    for (size_t c = 0; c < sizeof(fxCombos) / sizeof(fxCombos[0]); ++c) {
        // Test A -> Out 1 ONLY (Group B silent)
        {
            PSRAM::getInstance()->freeall();
            SamplerRouting r;
            r.init(&mgr, 120, fxCombos[c][0], fxCombos[c][1], fxCombos[c][2]);
            r.applyP1(KNOB_P12_ADC_FULL); // max drive + FDN rumble
            r.applyP2(KNOB_P12_ADC_FULL); // max DJ resonance
            r.applyP3(600);               // ~7.8 kHz LP (above HP so kick + harmonics pass)
            r.applyP4(400);               // ~100 Hz HP
            // Crank ALL three MCC banks (FX1 Bank A, FX2 Bank B, FX3 Bank C)
            for (uint8_t i = 0; i < MotionRecorder::CC_COUNT; ++i) {
                CHECK(r.applyFxCc(MotionRecorder::ccNumber(i), 100), "MCC CC apply failed");
            }

            float maxL = 0.0f, maxR = 0.0f;
            for (int i = 0; i < 4000; ++i) {
                float aIn = (i < 400) ? 0.8f * sinf(2.0f * (float)M_PI * 100.0f * i / SR) : 0.0f;
                float outL = 0.0f, outR = 0.0f;
                r.process(aIn, i == 0, 0.0f, false, outL, outR);
                maxL = fmaxf(maxL, fabsf(outL));
                maxR = fmaxf(maxR, fabsf(outR));
            }
            CHECK(maxL > 0.05f, "combo %zu Group A silent on Out 1 (maxL=%.6f)", c, maxL);
            CHECK(maxR == 0.0f, "combo %zu Group A crossfed to Out 2 (maxR=%.9f)", c, maxR);
        }

        // Test B -> Out 2 ONLY (Group A silent)
        {
            PSRAM::getInstance()->freeall();
            SamplerRouting r;
            r.init(&mgr, 120, fxCombos[c][0], fxCombos[c][1], fxCombos[c][2]);
            r.applyP1(KNOB_P12_ADC_FULL);
            r.applyP2(KNOB_P12_ADC_FULL);
            r.applyP3(3500);
            r.applyP4(3500);
            for (uint8_t i = 0; i < MotionRecorder::CC_COUNT; ++i) {
                CHECK(r.applyFxCc(MotionRecorder::ccNumber(i), 100), "MCC CC apply failed");
            }

            float maxL = 0.0f, maxR = 0.0f;
            for (int i = 0; i < 4000; ++i) {
                float bIn = (i < 400) ? 0.7f * sinf(2.0f * (float)M_PI * 800.0f * i / SR) : 0.0f;
                float outL = 0.0f, outR = 0.0f;
                r.process(0.0f, false, bIn, i == 0, outL, outR);
                maxL = fmaxf(maxL, fabsf(outL));
                maxR = fmaxf(maxR, fabsf(outR));
            }
            CHECK(maxR > 0.05f, "combo %zu Group B silent on Out 2", c);
            CHECK(maxL == 0.0f, "combo %zu Group B crossfed to Out 1 (maxL=%.9f)", c, maxL);
        }
    }
}

// 3. Group B has NO filtering or drive (P1/P2/P3/P4 only affect Group A / Out 1).
static void testGroupBUnfiltered() {
    printf("  [3] Group B bypasses P1/P2/P3/P4 drive & filters bit-for-bit\n");
    AudioManager mgr(SR);
    PSRAM::getInstance()->freeall();
    SamplerRouting r;
    r.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_NOOP, CONFIG_FX_NOOP);

    // Extreme Group A settings: max drive, max resonance, closed LP (50 Hz), high HP (20 kHz).
    r.applyP1(KNOB_P12_ADC_FULL);
    r.applyP2(KNOB_P12_ADC_FULL);
    r.applyP3(4095);
    r.applyP4(4095);

    bool exactB = true;
    float aEnergy = 0.0f, bEnergy = 0.0f;
    for (int i = 0; i < 1024; ++i) {
        float tone = 0.5f * sinf(2.0f * (float)M_PI * 1000.0f * i / SR);
        float outL = 0.0f, outR = 0.0f;
        r.process(tone, i == 0, tone, i == 0, outL, outR);
        if (outR != tone) {
            exactB = false;
        }
        aEnergy += outL * outL;
        bEnergy += outR * outR;
    }
    CHECK(exactB, "Group B with FX3=noop was altered by P1/P2/P3/P4!");
    CHECK(bEnergy > 10.0f * aEnergy, "Group A filters did not attenuate 1 kHz tone (a=%.4f b=%.4f)", aEnergy, bEnergy);
}

// 4. MCC FX Bank A / B / C control & isolation + FX defaults + name parsing.
static void testMccFxControlAndIsolation() {
    printf("  [4] MCC Banks A/B/C control FX1/FX2/FX3 independently\n");
    CHECK(SamplerRouting::defaultFxForSlot(CONFIG_FX1_INDEX) == CONFIG_FX_NOOP, "FX1 default should be noop");
    CHECK(SamplerRouting::defaultFxForSlot(CONFIG_FX2_INDEX) == CONFIG_FX_METALVERB, "FX2 default should be metalverb");
    CHECK(SamplerRouting::defaultFxForSlot(CONFIG_FX3_INDEX) == CONFIG_FX_NOOP, "FX3 default should be noop");
    CHECK(CONFIG_FX_NOOP == 0 && CONFIG_FX_DELAY == 1 && CONFIG_FX_METALVERB == 2 &&
          CONFIG_FX_RUMBLE == 3 && CONFIG_FX_FREQSHIFT == 4,
          "FX config IDs changed (breaks existing /sampler_config.dat)");
    CHECK(SamplerRouting::fxFromName("noop") == CONFIG_FX_NOOP, "fxFromName noop");
    CHECK(SamplerRouting::fxFromName("delay") == CONFIG_FX_DELAY, "fxFromName delay");
    CHECK(SamplerRouting::fxFromName("metalverb") == CONFIG_FX_METALVERB, "fxFromName metalverb");
    CHECK(SamplerRouting::fxFromName("rumble\r\n") == CONFIG_FX_RUMBLE, "fxFromName rumble with CRLF");
    CHECK(SamplerRouting::fxFromName("freqshift") == CONFIG_FX_FREQSHIFT, "fxFromName freqshift");
    CHECK(SamplerRouting::fxFromName("freqshift\r\n") == CONFIG_FX_FREQSHIFT, "fxFromName freqshift with CRLF");
    CHECK(strcmp(SamplerRouting::fxName(CONFIG_FX_FREQSHIFT), "freqshift") == 0, "fxName freqshift");
    CHECK(SamplerRouting::fxFromName("freqshift2") < 0, "fxFromName rejects freqshift prefix garbage");
    CHECK(SamplerRouting::fxFromName("delay2") < 0, "fxFromName rejects prefix garbage");
    CHECK(SamplerRouting::fxFromName("") < 0, "fxFromName rejects empty");

    AudioManager mgr(SR);

    // 4a. Group B DelayFX controlled by Bank C (CC85..88) produces echoes on Out 2, 0 on Out 1.
    {
        PSRAM::getInstance()->freeall();
        SamplerRouting r;
        r.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_NOOP, CONFIG_FX_DELAY);
        CHECK(r.applyFxCc(85, 64), "CC85 Delay Beats");  // ~1/4 beat = 125 ms = ~5512 samples
        CHECK(r.applyFxCc(86, 90), "CC86 Feedback");
        CHECK(r.applyFxCc(87, 127), "CC87 Wet");
        CHECK(r.applyFxCc(88, 0), "CC88 Filter off");

        // Non-MCC CCs must return false.
        CHECK(!r.applyFxCc(71, 64) && !r.applyFxCc(74, 64) && !r.applyFxCc(24, 64),
              "Non-MCC CCs should return false from applyFxCc");

        // Let parameter smoothers settle, then send a short burst on Group B.
        float outL = 0.0f, outR = 0.0f;
        for (int i = 0; i < 4000; ++i) {
            r.process(0.0f, false, 0.0f, false, outL, outR);
        }
        float maxL = 0.0f, echoPeakR = 0.0f;
        for (int i = 0; i < 16000; ++i) {
            float bIn = (i < 64) ? 0.8f : 0.0f;
            r.process(0.0f, false, bIn, i == 0, outL, outR);
            maxL = fmaxf(maxL, fabsf(outL));
            if (i > 2000) {
                echoPeakR = fmaxf(echoPeakR, fabsf(outR));
            }
        }
        CHECK(echoPeakR > 0.15f, "Bank C DelayFX on Out 2 produced no echo (echoPeakR=%.5f)", echoPeakR);
        CHECK(maxL == 0.0f, "Bank C DelayFX bled to Out 1 (maxL=%.9f)", maxL);
    }

    // 4b. Group A RumbleFX (Bank A CC20..23) + MetalVerbFX (Bank B CC27..30) on Out 1 ONLY.
    {
        PSRAM::getInstance()->freeall();
        SamplerRouting r;
        r.init(&mgr, 120, CONFIG_FX_RUMBLE, CONFIG_FX_METALVERB, CONFIG_FX_NOOP);
        r.applyP1(KNOB_P12_ADC_ZERO);
        r.applyP2(KNOB_P12_ADC_ZERO);
        r.applyP3(0);
        r.applyP4(0);
        CHECK(r.applyFxCc(20, 64), "CC20 Rumble Cutoff");
        CHECK(r.applyFxCc(21, 32), "CC21 Rumble Decay");
        CHECK(r.applyFxCc(22, 127), "CC22 Rumble Vol");
        CHECK(r.applyFxCc(23, 64), "CC23 Rumble Saturate");
        CHECK(r.applyFxCc(27, 64), "CC27 MetalVerb Shakeness");
        CHECK(r.applyFxCc(28, 96), "CC28 MetalVerb Decay");
        CHECK(r.applyFxCc(29, 100), "CC29 MetalVerb Wet");
        CHECK(r.applyFxCc(30, 32), "CC30 MetalVerb LP");

        float maxL = 0.0f, maxR = 0.0f;
        for (int i = 0; i < 8000; ++i) {
            float outL = 0.0f, outR = 0.0f;
            // Pure onset trigger with zero dry sample -> RumbleFX generates burst on Out 1 ONLY!
            r.process(0.0f, i == 0, 0.0f, false, outL, outR);
            maxL = fmaxf(maxL, fabsf(outL));
            maxR = fmaxf(maxR, fabsf(outR));
        }
        CHECK(maxL > 0.05f, "Bank A RumbleFX did not fire on Group A onset (maxL=%.5f)", maxL);
        CHECK(maxR == 0.0f, "Bank A/B FX bled to Out 2 (maxR=%.9f)", maxR);
    }

    // 4c. Group B RumbleFX (Bank C CC85..88) fires on Group B onset ONLY, 0 on Out 1.
    {
        PSRAM::getInstance()->freeall();
        SamplerRouting r;
        r.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_NOOP, CONFIG_FX_RUMBLE);
        CHECK(r.applyFxCc(85, 64), "CC85 Rumble Cutoff");
        CHECK(r.applyFxCc(86, 32), "CC86 Rumble Decay");
        CHECK(r.applyFxCc(87, 127), "CC87 Rumble Vol");
        CHECK(r.applyFxCc(88, 40), "CC88 Rumble Saturate");

        float maxL = 0.0f, maxR = 0.0f;
        for (int i = 0; i < 8000; ++i) {
            float outL = 0.0f, outR = 0.0f;
            r.process(0.0f, false, 0.0f, i == 0, outL, outR);
            maxL = fmaxf(maxL, fabsf(outL));
            maxR = fmaxf(maxR, fabsf(outR));
        }
        CHECK(maxR > 0.05f, "Bank C RumbleFX did not fire on Group B onset (maxR=%.5f)", maxR);
        CHECK(maxL == 0.0f, "Bank C RumbleFX bled to Out 1 (maxL=%.9f)", maxL);
    }

    // 4d. Simultaneous opposite-direction FreqShiftFX on FX1 (Bank A -> Out 1 UP)
    //     and FX3 (Bank C -> Out 2 DOWN) with zero crossfeed and exact spectral isolation.
    {
        PSRAM::getInstance()->freeall();
        SamplerRouting r;
        r.init(&mgr, 120, CONFIG_FX_FREQSHIFT, CONFIG_FX_NOOP, CONFIG_FX_FREQSHIFT);
        r.applyP1(KNOB_P12_ADC_ZERO);
        r.applyP2(KNOB_P12_ADC_ZERO);
        r.applyP3(0);
        r.applyP4(0);

        // Bank A (FX1 -> Out 1): shift UP (~+470 Hz), 100% wet, 0% feedback
        CHECK(r.applyFxCc(20, 95), "CC20 FX1 Shift UP");
        CHECK(r.applyFxCc(21, 64), "CC21 FX1 Fine 0");
        CHECK(r.applyFxCc(22, 127), "CC22 FX1 Wet 100%%");
        CHECK(r.applyFxCc(23, 0), "CC23 FX1 Feedback 0%%");

        // Bank C (FX3 -> Out 2): shift DOWN (~-470 Hz), 100% wet, 0% feedback
        CHECK(r.applyFxCc(85, 32), "CC85 FX3 Shift DOWN");
        CHECK(r.applyFxCc(86, 64), "CC86 FX3 Fine 0");
        CHECK(r.applyFxCc(87, 127), "CC87 FX3 Wet 100%%");
        CHECK(r.applyFxCc(88, 0), "CC88 FX3 Feedback 0%%");

        double shiftA = (double)FreqShiftFX::coarseShiftHz(95.0f / 127.0f);
        double shiftB = (double)FreqShiftFX::coarseShiftHz(32.0f / 127.0f);
        CHECK(shiftA > 400.0 && shiftB < -400.0, "expected opposite shifts (%.1f, %.1f)", shiftA, shiftB);

        const int N = 20000;
        const int settle = 6000;
        std::vector<float> bufL(N), bufR(N);
        for (int i = 0; i < N; ++i) {
            float toneA = 0.6f * sinf(2.0f * (float)M_PI * 1000.0f * i / SR);
            float toneB = 0.6f * sinf(2.0f * (float)M_PI * 1200.0f * i / SR);
            r.process(toneA, i == 0, toneB, i == 0, bufL[i], bufR[i]);
        }

        auto measureTone = [&](const std::vector<float>& buf, double fHz) {
            double re = 0.0, im = 0.0, wSum = 0.0;
            int len = N - settle;
            for (int i = 0; i < len; ++i) {
                double w = 0.5 * (1.0 - cos(2.0 * M_PI * i / (len - 1)));
                double ang = 2.0 * M_PI * fHz * (settle + i) / SR;
                re += buf[settle + i] * w * cos(ang);
                im -= buf[settle + i] * w * sin(ang);
                wSum += w;
            }
            return 2.0 * hypot(re, im) / wSum;
        };

        // Out 1 has 1000 + shiftA (~1470 Hz), rejects image 1000 - shiftA, zero leak from Out 2 (1200 + shiftB).
        double out1Des = measureTone(bufL, 1000.0 + shiftA);
        double out1Img = measureTone(bufL, 1000.0 - shiftA);
        double out1LeakB = measureTone(bufL, 1200.0 + shiftB);
        CHECK(out1Des > 0.55, "Out 1 FX1 shifted-up tone missing (%.4f)", out1Des);
        CHECK(20.0 * log10(fmax(out1Img, 1e-12) / out1Des) < -60.0,
              "Out 1 FX1 image rejection too weak (%.2f dB)", 20.0 * log10(fmax(out1Img, 1e-12) / out1Des));
        CHECK(out1LeakB < 1.0e-5, "Out 2 FreqShift leaked into Out 1 (%.6e)", out1LeakB);

        // Out 2 has 1200 + shiftB (~730 Hz), rejects image 1200 - shiftB, zero leak from Out 1 (1000 + shiftA).
        double out2Des = measureTone(bufR, 1200.0 + shiftB);
        double out2Img = measureTone(bufR, 1200.0 - shiftB);
        double out2LeakA = measureTone(bufR, 1000.0 + shiftA);
        CHECK(out2Des > 0.58 && out2Des < 0.62, "Out 2 FX3 shifted-down tone amplitude mismatch (%.4f)", out2Des);
        CHECK(20.0 * log10(fmax(out2Img, 1e-12) / out2Des) < -60.0,
              "Out 2 FX3 image rejection too weak (%.2f dB)", 20.0 * log10(fmax(out2Img, 1e-12) / out2Des));
        CHECK(out2LeakA < 1.0e-5, "Out 1 FreqShift leaked into Out 2 (%.6e)", out2LeakA);
    }

    // 4e. FX2 (Bank B CC27..30) FreqShiftFX shifts Group A on Out 1 ONLY, zero bleed to Out 2.
    {
        PSRAM::getInstance()->freeall();
        SamplerRouting r;
        r.init(&mgr, 120, CONFIG_FX_NOOP, CONFIG_FX_FREQSHIFT, CONFIG_FX_NOOP);
        r.applyP1(KNOB_P12_ADC_ZERO);
        r.applyP2(KNOB_P12_ADC_ZERO);
        r.applyP3(0);
        r.applyP4(0);
        CHECK(r.applyFxCc(27, 96), "CC27 FX2 Shift UP");
        CHECK(r.applyFxCc(29, 127), "CC29 FX2 Wet 100%%");
        float maxL = 0.0f, maxR = 0.0f;
        for (int i = 0; i < 4096; ++i) {
            float sig = 0.5f * sinf(2.0f * (float)M_PI * 600.0f * i / SR);
            float outL = 0.0f, outR = 0.0f;
            r.process(sig, i == 0, 0.0f, false, outL, outR);
            maxL = fmaxf(maxL, fabsf(outL));
            maxR = fmaxf(maxR, fabsf(outR));
        }
        CHECK(maxL > 0.4f, "Bank B FX2 FreqShift silent on Out 1");
        CHECK(maxR == 0.0f, "Bank B FX2 FreqShift bled to Out 2 (%.9f)", maxR);
    }
}

// 5. WAV upload validation, transient/tail fidelity, short samples, legacy raw,
//    CRC32+base64 round-trip, and memory limits.
static void testWavParsingLegacyAndBudget() {
    printf("  [5] WAV validation, exact transient/tail, legacy .raw, and memory budget\n");

    // 5a. Canonical 44-byte WAV: sample 0 transient and sample N-1 tail preserved bit-for-bit.
    {
        std::vector<int16_t> pcm = {30000, -25000, 12000, 4000, -1000, 500, -12345};
        std::vector<uint8_t> wav = makeWav(pcm);
        SamplerWav::WavSlice slice;
        CHECK(SamplerWav::parseUploadWav(wav.data(), wav.size(), slice) == SamplerWav::Error::OK,
              "canonical short WAV (7 samples) rejected");
        CHECK(slice.dataOffset == 44, "canonical WAV dataOffset=%zu != 44", slice.dataOffset);
        CHECK(slice.sampleCount == pcm.size(), "canonical WAV sampleCount=%zu != %zu", slice.sampleCount, pcm.size());
        const int16_t* outPcm = (const int16_t*)(wav.data() + slice.dataOffset);
        CHECK(outPcm[0] == 30000 && outPcm[pcm.size() - 1] == -12345,
              "transient/tail mismatch: first=%d last=%d", outPcm[0], outPcm[pcm.size() - 1]);

        // Also verify stored raw PCM16 detection matches exact samples 0..N-1.
        SamplerWav::WavSlice stored;
        SamplerWav::StoredFormat fmt;
        CHECK(SamplerWav::detectStoredSample(wav.data() + slice.dataOffset, slice.dataBytes, stored, &fmt),
              "detectStoredSample raw failed");
        CHECK(fmt == SamplerWav::StoredFormat::RAW_PCM16 && stored.dataOffset == 0 &&
              stored.sampleCount == pcm.size(), "raw PCM16 detection mismatch");
    }

    // 5b. 1-sample WAV (2 bytes): no underflow, exact sample 0 preserved!
    {
        std::vector<int16_t> pcm = {24576};
        std::vector<uint8_t> wav = makeWav(pcm);
        SamplerWav::WavSlice slice;
        CHECK(SamplerWav::parseUploadWav(wav.data(), wav.size(), slice) == SamplerWav::Error::OK,
              "1-sample WAV rejected");
        CHECK(slice.sampleCount == 1 && slice.dataBytes == 2, "1-sample count=%zu", slice.sampleCount);
        const int16_t* outPcm = (const int16_t*)(wav.data() + slice.dataOffset);
        CHECK(outPcm[0] == 24576, "1-sample value=%d", outPcm[0]);
    }

    // 5c. WAV with extra RIFF chunks (odd JUNK + LIST + trailing INFO).
    {
        std::vector<int16_t> pcm(256);
        for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = (int16_t)(10000 - (int)i * 70);
        std::vector<uint8_t> wav = makeWav(pcm, 1, 1, 44100, 16, true);
        SamplerWav::WavSlice slice;
        CHECK(SamplerWav::parseUploadWav(wav.data(), wav.size(), slice) == SamplerWav::Error::OK,
              "WAV with extra metadata chunks rejected");
        CHECK(slice.sampleCount == pcm.size(), "metadata WAV sampleCount=%zu", slice.sampleCount);
        CHECK(memcmp(wav.data() + slice.dataOffset, pcm.data(), pcm.size() * 2) == 0,
              "metadata WAV PCM payload mismatch");
    }

    // 5d. Legacy shifted-WAV file on flash (old firmware wrote `data + 4` of length `size`,
    //     dropping "RIFF" and appending 4 garbage bytes at the end).
    {
        std::vector<int16_t> pcm(120);
        for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = (int16_t)((i == 0) ? 28000 : ((i == 119) ? -9999 : (int16_t)(i * 100)));
        std::vector<uint8_t> wav = makeWav(pcm);
        std::vector<uint8_t> legacyFile(wav.begin() + 4, wav.end());
        // Simulate old firmware's 4-byte overrun garbage at EOF.
        legacyFile.push_back(0xDE);
        legacyFile.push_back(0xAD);
        legacyFile.push_back(0xBE);
        legacyFile.push_back(0xEF);

        SamplerWav::WavSlice stored;
        SamplerWav::StoredFormat fmt;
        CHECK(SamplerWav::detectStoredSample(legacyFile.data(), legacyFile.size(), stored, &fmt),
              "legacy shifted-WAV detection failed");
        CHECK(fmt == SamplerWav::StoredFormat::LEGACY_SHIFTED_WAV, "expected LEGACY_SHIFTED_WAV");
        CHECK(stored.dataOffset == 40, "legacy shifted-WAV dataOffset=%zu != 40", stored.dataOffset);
        CHECK(stored.sampleCount == pcm.size(), "legacy sampleCount=%zu != %zu", stored.sampleCount, pcm.size());
        CHECK(memcmp(legacyFile.data() + stored.dataOffset, pcm.data(), pcm.size() * 2) == 0,
              "legacy shifted-WAV PCM mismatch (transient/tail/garbage!)");
    }

    // 5e. Standard RIFF WAV directly stored on flash is also detected cleanly.
    {
        std::vector<int16_t> pcm = {1111, 2222, 3333, -4444};
        std::vector<uint8_t> wav = makeWav(pcm);
        SamplerWav::WavSlice stored;
        SamplerWav::StoredFormat fmt;
        CHECK(SamplerWav::detectStoredSample(wav.data(), wav.size(), stored, &fmt),
              "RIFF stored detection failed");
        CHECK(fmt == SamplerWav::StoredFormat::RIFF_WAV && stored.sampleCount == 4,
              "RIFF stored mismatch");
        CHECK(memcmp(wav.data() + stored.dataOffset, pcm.data(), 8) == 0, "RIFF stored PCM mismatch");
    }

    // 5f. Invalid WAV rejections with exact error codes.
    {
        SamplerWav::WavSlice s;
        std::vector<int16_t> pcm = {100, 200, 300};
        auto badFmt = makeWav(pcm, 3, 1, 44100, 16);
        CHECK(SamplerWav::parseUploadWav(badFmt.data(), badFmt.size(), s) == SamplerWav::Error::UNSUPPORTED_FORMAT,
              "float WAV should fail UNSUPPORTED_FORMAT");
        auto badCh = makeWav(pcm, 1, 2, 44100, 16);
        CHECK(SamplerWav::parseUploadWav(badCh.data(), badCh.size(), s) == SamplerWav::Error::UNSUPPORTED_CHANNELS,
              "stereo WAV should fail UNSUPPORTED_CHANNELS");
        auto badSr = makeWav(pcm, 1, 1, 48000, 16);
        CHECK(SamplerWav::parseUploadWav(badSr.data(), badSr.size(), s) == SamplerWav::Error::UNSUPPORTED_SAMPLE_RATE,
              "48kHz WAV should fail UNSUPPORTED_SAMPLE_RATE");
        auto badBits = makeWav(pcm, 1, 1, 44100, 24);
        CHECK(SamplerWav::parseUploadWav(badBits.data(), badBits.size(), s) == SamplerWav::Error::UNSUPPORTED_BIT_DEPTH,
              "24-bit WAV should fail UNSUPPORTED_BIT_DEPTH");
        auto emptyWav = makeWav({});
        CHECK(SamplerWav::parseUploadWav(emptyWav.data(), emptyWav.size(), s) == SamplerWav::Error::EMPTY_SAMPLE,
              "empty WAV should fail EMPTY_SAMPLE");
        auto truncWav = makeWav(pcm);
        truncWav.resize(truncWav.size() - 2);
        CHECK(SamplerWav::parseUploadWav(truncWav.data(), truncWav.size(), s) == SamplerWav::Error::INVALID_WAV,
              "truncated WAV should fail INVALID_WAV");
        std::vector<uint8_t> junk(64, 0x42);
        CHECK(SamplerWav::parseUploadWav(junk.data(), junk.size(), s) == SamplerWav::Error::INVALID_WAV,
              "non-WAV bytes should fail INVALID_WAV");
        CHECK(SamplerWav::parseUploadWav(junk.data(), SamplerWav::MAX_UPLOAD_WAV_BYTES + 1, s) == SamplerWav::Error::WAV_TOO_LARGE,
              "oversized upload should fail WAV_TOO_LARGE");
    }

    // 5g. Total memory budget enforcement across slots 1..11 (including replacement).
    {
        size_t slots[SamplerWav::TOTAL_SLOTS] = {};
        // Fill slots 1..4 with 1,500,000 B each = 6,000,000 B (fits under 6,291,456 B).
        for (uint8_t i = 1; i <= 4; ++i) {
            CHECK(SamplerWav::checkTotalBudget(slots, i, 1500000) == SamplerWav::Error::OK,
                  "slot %u 1.5MB should fit", i);
            slots[i] = 1500000;
        }
        // Remaining budget is 291,456 B.
        size_t proj = 0;
        CHECK(SamplerWav::checkTotalBudget(slots, 5, 291456, &proj) == SamplerWav::Error::OK &&
              proj == SamplerWav::MAX_TOTAL_PCM_BYTES,
              "exact budget fill failed (proj=%zu)", proj);
        CHECK(SamplerWav::checkTotalBudget(slots, 5, 291458) == SamplerWav::Error::TOTAL_MEMORY_EXCEEDED,
              "2 bytes over total budget should fail");
        // Replacing slot 1 with another 1,500,000 B sample subtracts old slot 1 first -> OK!
        slots[5] = 291456;
        CHECK(SamplerWav::checkTotalBudget(slots, 1, 1500000, &proj) == SamplerWav::Error::OK &&
              proj == SamplerWav::MAX_TOTAL_PCM_BYTES,
              "replacing existing slot 1 at full budget failed (proj=%zu)", proj);
        // Exceeding per-slot cap rejected even when total has room.
        CHECK(SamplerWav::checkTotalBudget(slots, 1, SamplerWav::MAX_SLOT_PCM_BYTES + 2) == SamplerWav::Error::SLOT_TOO_LARGE,
              "slot over MAX_SLOT_PCM_BYTES should fail");
    }

    // 5h. Wire upload framing (CRC32 LE + base64 encode/decode round-trip) + PSRAM bounds.
    {
        std::vector<int16_t> pcm = {32000, -16000, 8000, -4000, 2000, -1000};
        std::vector<uint8_t> wav = makeWav(pcm);
        uint32_t crc = ~crc32(0xFFFFFFFFu, wav.data(), wav.size());
        std::vector<uint8_t> framed(4 + wav.size());
        framed[0] = (uint8_t)(crc & 0xFF);
        framed[1] = (uint8_t)((crc >> 8) & 0xFF);
        framed[2] = (uint8_t)((crc >> 16) & 0xFF);
        framed[3] = (uint8_t)((crc >> 24) & 0xFF);
        memcpy(framed.data() + 4, wav.data(), wav.size());

        std::vector<char> b64(framed.size() * 2 + 16, 0);
        size_t b64Len = base64_encode(framed.data(), framed.size(), b64.data(), b64.size());
        CHECK(b64Len > 0, "base64_encode failed");
        std::vector<uint8_t> decoded(framed.size() + 16, 0);
        size_t decLen = base64_decode(b64.data(), b64Len, decoded.data(), decoded.size());
        CHECK(decLen == framed.size(), "base64_decode len=%zu != %zu", decLen, framed.size());
        uint32_t rxCrc = SamplerWav::readU32LE(decoded.data());
        uint32_t calcCrc = ~crc32(0xFFFFFFFFu, decoded.data() + 4, wav.size());
        CHECK(rxCrc == calcCrc, "CRC32 round-trip mismatch");
        SamplerWav::WavSlice slice;
        CHECK(SamplerWav::parseUploadWav(decoded.data() + 4, wav.size(), slice) == SamplerWav::Error::OK &&
              slice.sampleCount == pcm.size() &&
              memcmp(decoded.data() + 4 + slice.dataOffset, pcm.data(), pcm.size() * 2) == 0,
              "framed upload WAV round-trip mismatch");

        // PSRAM allocator bounds & 4-byte alignment check.
        PSRAM::getInstance()->freeall();
        CHECK(PSRAM::getInstance()->alloc(PSRAM::PSRAM_SIZE_BYTES + 1) == nullptr,
              "PSRAM oversized alloc should return nullptr");
        volatile uint8_t* p1 = PSRAM::getInstance()->alloc(3);
        volatile uint8_t* p2 = PSRAM::getInstance()->alloc(4);
        CHECK(p1 != nullptr && p2 != nullptr && (((uintptr_t)p2 & 3u) == 0),
              "PSRAM second alloc not 4-byte aligned");
        CHECK(PSRAM::getInstance()->alloc(PSRAM::PSRAM_SIZE_BYTES) == nullptr,
              "PSRAM overflow alloc should return nullptr");
    }
}

// 6. MotionRecorder integration: 4-bar P1..P4 + MCC Banks A/B/C playback
//    drives split Out 1 / Out 2 parameters without crossfeed.
static void testMotionRecorderIntegration() {
    printf("  [6] MotionRecorder 4-bar playback drives P1..P4 + MCC Banks A/B/C cleanly\n");
    AudioManager mgr(SR);
    PSRAM::getInstance()->freeall();
    SamplerRouting r;
    r.init(&mgr, 120, CONFIG_FX_RUMBLE, CONFIG_FX_METALVERB, CONFIG_FX_DELAY);

    MotionRecorder rec;
    rec.begin(0);
    rec.buttonChanged(true, 100);
    rec.buttonChanged(false, 101);
    CHECK(rec.isRecording(), "recorder entered RECORDING");

    for (uint16_t tick = 0; tick < MotionRecorder::LOOP_TICKS; ++tick) {
        rec.setCurrentCc(22, (uint8_t)((tick * 127) / MotionRecorder::LOOP_TICKS)); // FX1 Rumble Vol
        rec.setCurrentCc(29, 80);                                                    // FX2 MetalVerb Wet
        rec.setCurrentCc(85, 64);                                                    // FX3 Delay Beats
        rec.setCurrentCc(87, (uint8_t)(tick >= 192 ? 127 : 0));                      // FX3 Delay Wet step
        uint16_t knobs[MotionRecorder::KNOB_COUNT] = {
            KNOB_P12_ADC_ZERO, KNOB_P12_ADC_ZERO, 0, 0
        };
        rec.onClock(knobs, nullptr, nullptr);
    }
    CHECK(rec.isPlayingBack(), "recorder switched to PLAYBACK after 384 clocks");

    struct Ctx {
        SamplerRouting* routing;
        int frames = 0;
    } ctx{&r, 0};

    auto applyFrame = [](void* p, const MotionRecorder::Frame& f) {
        Ctx* c = static_cast<Ctx*>(p);
        c->frames++;
        c->routing->applyP1(f.knobs[MotionRecorder::KNOB_P1]);
        c->routing->applyP2(f.knobs[MotionRecorder::KNOB_P2]);
        c->routing->applyP3(f.knobs[MotionRecorder::KNOB_P3]);
        c->routing->applyP4(f.knobs[MotionRecorder::KNOB_P4]);
        for (uint8_t i = 0; i < MotionRecorder::CC_COUNT; ++i) {
            if (f.ccs[i] != MotionRecorder::CC_UNSET) {
                c->routing->applyFxCc(MotionRecorder::ccNumber(i), f.ccs[i]);
            }
        }
    };

    // Replay frame 0 (FX3 wet=0) and frame 200 (FX3 wet=127), verify MCC params applied.
    uint16_t liveKnobs[MotionRecorder::KNOB_COUNT] = {0, 0, 0, 0};
    for (int t = 0; t <= 200; ++t) {
        rec.onClock(liveKnobs, applyFrame, &ctx);
    }
    CHECK(ctx.frames == 201, "expected 201 playback frames, got %d", ctx.frames);
    CHECK(fabsf(r.fx3->getParameter(2) - 1.0f) < 1e-3f,
          "recorded Bank C CC87 not applied to FX3 (wet=%.3f)", r.fx3->getParameter(2));
    CHECK(fabsf(r.fx2->getParameter(2) - (80.0f / 127.0f)) < 1e-3f,
          "recorded Bank B CC29 not applied to FX2 (wet=%.3f)", r.fx2->getParameter(2));
}

// 7. Turning the kick highpass (P4), its resonance (P2) or P1 / P3 while FX3
//    shifts group B must leave Out 2 bit-identical to the run with the knobs
//    still: the pops heard on the board while turning P4 (v1.7.0) were a late
//    audio core, not DSP (see ../../audio-ram-check.sh for that half).
static void testKnobSweepLeavesShiftedGroupBUntouched() {
    printf("  [7] P1..P4 sweeps vs static with FreqShift on FX3: Out 2 bit-identical\n");
    const int N = (int)SR * 2;
    AudioManager am(SR);
    const uint8_t shiftCcs[4] = {20, 60, 68, 110};  // down / slightly down / up / far up

    for (int which = 0; which < 4; ++which) {
        for (uint8_t shift : shiftCcs) {
            PSRAM::getInstance()->freeall();
            SamplerRouting still, swept;
            for (SamplerRouting* r : {&still, &swept}) {
                r->init(&am, 120, CONFIG_FX_NOOP, CONFIG_FX_METALVERB, CONFIG_FX_FREQSHIFT);
                r->applyP1(which == 0 ? KNOB_P12_ADC_FULL : KNOB_P12_ADC_ZERO);
                r->applyP2(which == 1 ? KNOB_P12_ADC_FULL : KNOB_P12_ADC_ZERO);
                r->applyP3(0);
                r->applyP4(600);
                r->applyFxCc(85, shift);
                r->applyFxCc(88, which == 3 ? 100 : 0);  // feedback in one pass
            }
            bool same = true;
            float peakB = 0.0f, diffA = 0.0f;
            for (int i = 0; i < N; ++i) {
                if (i % 220 == 0) {  // a knob update every 5 ms, 0..4095..0
                    int k = (i / 220) * 53 % 8190;
                    uint16_t adc = (uint16_t)(k < 4095 ? k : 8190 - k);
                    uint16_t p12 = (uint16_t)(KNOB_P12_ADC_ZERO + adc * (KNOB_P12_ADC_FULL - KNOB_P12_ADC_ZERO) / 4095);
                    swept.applyP4(adc);
                    if (which == 1) swept.applyP2(p12);
                    if (which == 2) swept.applyP3((uint16_t)(adc / 2));
                    if (which == 0) swept.applyP1(p12);
                }
                float a = 0.7f * sinf(2.0f * (float)M_PI * 55.0f * i / SR);
                float b = 0.4f * sinf(2.0f * (float)M_PI * 233.08f * i / SR) +
                          0.4f * sinf(2.0f * (float)M_PI * 246.94f * i / SR);
                float l0, r0, l1, r1;
                still.process(a, i == 0, b, i == 0, l0, r0);
                swept.process(a, i == 0, b, i == 0, l1, r1);
                same = same && memcmp(&r0, &r1, sizeof r0) == 0;
                peakB = std::max(peakB, fabsf(r1));
                diffA = std::max(diffA, fabsf(l1 - l0));
            }
            CHECK(same, "knob sweep %d changed shifted Out 2 (shift CC %d)", which, shift);
            CHECK(peakB > 0.4f, "shifted Out 2 silent (sweep %d, CC %d)", which, shift);
            CHECK(diffA > 0.1f, "knob sweep %d did not reach Out 1", which);
        }
    }
}

int main() {
    printf("sim_sampler_routing:\n");
    testKeyMappingAndSplitOutputs();
    testZeroCrossfeedWithAllFx();
    testGroupBUnfiltered();
    testMccFxControlAndIsolation();
    testWavParsingLegacyAndBudget();
    testMotionRecorderIntegration();
    testKnobSweepLeavesShiftedGroupBUntouched();

    printf("=== %d checks, %d failures ===\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
