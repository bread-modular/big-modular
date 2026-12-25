// ============================================================================
// 12bit clapsnare: synthesized hand clap + snare (side) drum, behaviour only
// (no hardware access, so test/test_logic.cpp runs it on the host).
//
// Two engines, both from one free-running noise source, no samples:
//   CLAP   noise -> band-pass -> three short bursts 10.5 ms apart, then a
//          fourth hit with the long tail (TR-808 / 909 structure).
//   SNARE  two short sine partials (1 : 1.83) with a fast pitch drop + noise
//          through a resonant high-pass, a snappy and a long envelope.
// The noise is low-passed at ~9 kHz first (no digital fizz up to 24 kHz).
// The sum goes through a soft clipper, so hard hits and the layered middle
// of the MORPH knob saturate instead of clipping.
//
//   P1 MORPH   clap -> clap + snare layered -> snare
//   P2 TONE    clap band 650 Hz .. 2.4 kHz, snare tuning 135 .. 300 Hz and
//              noise high-pass 0.8 .. 3.2 kHz
//   CV         added to TONE: 5 V = the whole knob travel, bipolar
//   P3 FILTER  low-pass + volume reduction: fully left = off (bypassed, full
//              volume); sweeps 16 kHz -> 350 Hz with resonance (up to Q = 3.5)
//              before 12 o'clock, then flat Butterworth (Q = 0.707) fading
//              smoothly to silence at the top
//
// Note-on fires the drum (velocity = level, note ignored), note-off switches
// its sustain to the fast release (25 ms), so the MIDI gate length controls
// the decay/sustain of the sound.
//
// Integer maths only in render() and makeParams() (Cortex-M0+: no FPU, no
// 64-bit multiply in render()); floats only fill the tables at boot.
// ============================================================================
#pragma once

#include <math.h>
#include <stdint.h>

namespace clapsnare {

static const uint32_t SAMPLE_RATE_HZ = 48000;   // TIM6 tick (64 MHz / 1333 = 48.012 kHz)
static const uint16_t KNOB_MAX = 4095;          // 12-bit ADC

// DAC: mid-scale = 0 V at the jack (VOFF), +-DAC_SWING codes = +-4.7 V after
// the x3.4 stage, inside the buffered DAC range (0.2 .. 3.1 V).
static const int32_t DAC_MID = 2048;
static const int32_t DAC_SWING = 1700;

// ---- tuning constants --------------------------------------------------------

// Envelopes are Q24 (ENV_FULL = 1.0); a decay constant k is the fraction lost
// per sample in Q24: k = 2^24 / (tau x 48000).
static const uint32_t ENV_FULL = 1u << 24;
constexpr uint32_t decayK(float tauMs) { return (uint32_t)(16777216.0f / (tauMs * 48.0f)); }
static const uint32_t RELEASE_K = decayK(25.0f);  // after MIDI note-off: fast release

// P1 MORPH: a little dead travel at both ends, so the ends are the pure sounds.
static const uint16_t MORPH_DEAD = 120;
static const uint16_t LAYER_TRIM = 56;          // of 256: each engine -22 % when both are full

static const int32_t NOISE_LP_Q15 = 22680;      // one-pole low-pass ~9 kHz on the noise

// CV in -> TONE. The input stage (R4 100k, R5 56k to +3V3, R6 120k to GND)
// maps the jack to 1.628 V + 0.2763 x Vcv at PA0: 342.9 ADC codes per volt.
static const int32_t CV_ZERO = 2021;            // 0 V, and nothing patched (tip normalled to GND)
static const int32_t CV_DEAD = 24;              // +-0.07 V: part tolerances don't move TONE
static const int32_t CV_FULL = 1714;            // 5 V = the whole knob travel

// Clap
static const float CLAP_FC_LO_HZ = 650.0f;      // TONE fully down
static const uint32_t CLAP_FC_OCT_Q16 = 124518; // 1.9 octaves -> 2.43 kHz
static const int32_t CLAP_DAMP_Q15 = 18022;     // 1 / Q, Q = 1.82
static const uint32_t CLAP_SPACING = 504;       // 10.5 ms between the hits
static const uint32_t CLAP_BURST_K = decayK(4.5f);
static const uint32_t CLAP_TAIL_START = (ENV_FULL / 100) * 80;
static const uint32_t CLAP_TAIL_K = decayK(500.0f);   // gate held
static const int32_t CLAP_LEVEL = 5500;         // Q8, at TONE fully down

// Snare
static const float BODY_HZ_LO = 135.0f;         // TONE fully down
static const uint32_t BODY_OCT_Q16 = 75500;     // 1.152 octaves -> 300 Hz
static const uint32_t BODY_RATIO_Q8 = 469;      // second partial x1.83 (180 / 330 Hz)
static const uint32_t PITCH_DEPTH_Q8 = 154;     // starts 60 % sharp ...
static const uint32_t PITCH_K = decayK(10.0f);  // ... and drops in ~10 ms
static const uint32_t BODY_K = decayK(110.0f);  // gate held
static const float SNARE_FC_LO_HZ = 800.0f;     // noise high-pass, TONE fully down
static const uint32_t SNARE_FC_OCT_Q16 = 131072;    // 2 octaves -> 3.2 kHz
static const int32_t SNARE_DAMP_Q15 = 26214;    // 1 / Q, Q = 1.25
static const uint32_t SNAP_K = decayK(22.0f);   // snappy part of the noise
static const int32_t SNAP_PART_Q8 = 115;        // 45 % snap, 55 % tail
static const uint32_t NOISE_K = decayK(400.0f); // gate held
static const int32_t BODY_LEVEL_Q8 = 82;       // first partial
static const int32_t BODY2_LEVEL_Q8 = 38;       // second partial
static const int32_t NOISE_LEVEL = 1560;        // Q8

// P3 FILTER: 12 dB/oct low-pass (16 kHz -> 350 Hz) + late volume fade to
// silence at the top. Resonance rises smoothly in the first half (up to
// Q = 3.5 around 10:30) and returns to flat Butterworth (Q = 0.7071) at
// 12 o'clock and above. Small dead zones at both ends guarantee clean bypass
// fully left and clean silence fully right.
static const uint16_t FILTER_DEAD = 40;
static const float FILTER_HZ_HI = 16000.0f;     // just above bypass: flat in audio band
static const float FILTER_HZ_LO = 350.0f;       // fully closed
static const float FILTER_Q_LO = 0.70710678f;   // Butterworth: flat from 12 o'clock onward
static const float FILTER_Q_HI = 3.5f;          // resonant peak (+10.9 dB) before 12 o'clock
static const float FILTER_Q_END = 0.5f;         // resonance gone at 12 o'clock

// ---- tables --------------------------------------------------------------------

static const uint32_t SINE_BITS = 10;
static const uint32_t SINE_SIZE = 1u << SINE_BITS;
static const uint32_t POW2_SIZE = 256;
static const uint32_t FILT_PTS = 65;

// Corner, Q and gain of the FILTER at x = 0 .. 1 of its active travel.
inline float filterHzAt(float x) { return FILTER_HZ_HI * exp2f(-log2f(FILTER_HZ_HI / FILTER_HZ_LO) * x); }
inline float filterQAt(float x) {
    if (x <= 0.0f || x >= FILTER_Q_END) return FILTER_Q_LO;
    const float u = x / FILTER_Q_END;
    const float amt = 6.75f * u * u * (1.0f - u);   // smooth arch, peaks 1.0 at u = 2/3 (x = 1/3)
    return FILTER_Q_LO * exp2f(log2f(FILTER_Q_HI / FILTER_Q_LO) * amt);
}
inline float filterGainAt(float x) {
    if (x >= 1.0f) return 0.0f;
    return cosf(1.57079633f * x * x * x);           // stays full past 12 o'clock, fades at the end
}

struct Tables {
    int16_t sine[SINE_SIZE];
    uint32_t pow2[POW2_SIZE + 1];   // 2^(i / 256), Q16
    uint16_t filterG[FILT_PTS];     // tan(pi fc / fs), Q15 (fc <= 16 kHz -> < 57000)
    uint16_t filterA1[FILT_PTS];    // 1 / (1 + g (g + 1 / Q)), Q15
    uint16_t filterA2[FILT_PTS];    // g x that, Q15
    uint16_t filterGain[FILT_PTS];  // cos(pi/2 x^3), Q15: 32768 -> 0

    void fill() {
        for (uint32_t i = 0; i < SINE_SIZE; i++) {
            sine[i] = (int16_t)lrintf(32767.0f * sinf(6.2831853f * (float)i / (float)SINE_SIZE));
        }
        for (uint32_t i = 0; i <= POW2_SIZE; i++) {
            pow2[i] = (uint32_t)lrintf(65536.0f * exp2f((float)i / (float)POW2_SIZE));
        }
        for (uint32_t i = 0; i < FILT_PTS; i++) {
            const float x = (float)i / (float)(FILT_PTS - 1);
            const float g = tanf(3.14159265f * filterHzAt(x) / (float)SAMPLE_RATE_HZ);
            const float a1 = 1.0f / (1.0f + g * (g + 1.0f / filterQAt(x)));
            filterG[i] = (uint16_t)lrintf(32768.0f * g);
            filterA1[i] = (uint16_t)lrintf(32768.0f * a1);
            filterA2[i] = (uint16_t)lrintf(32768.0f * g * a1);
            filterGain[i] = (uint16_t)lrintf(32768.0f * filterGainAt(x));
        }
    }

    // 2^octaves in Q16, octaves in Q16 (0 .. 15.99).
    uint32_t ratio(uint32_t octQ16) const {
        const uint32_t idx = (octQ16 >> 8) & 0xFF;
        const uint32_t frac = octQ16 & 0xFF;
        const uint32_t r = pow2[idx] + (((pow2[idx + 1] - pow2[idx]) * frac) >> 8);
        return r << (octQ16 >> 16);
    }

    // Exponential knob law: 2^(octaves x knob / KNOB_MAX), Q16.
    uint32_t knobRatio(uint16_t knob, uint32_t octQ16) const {
        if (knob > KNOB_MAX) knob = KNOB_MAX;
        return ratio(octQ16 * knob / KNOB_MAX);   // octaves < 16: fits 32 bit
    }
};

// ---- knobs -> synthesis parameters -----------------------------------------------

struct Params {
    int32_t clapGain = 0;      // Q8, MORPH
    int32_t snareGain = 0;     // Q8, MORPH
    int32_t clapF = 0;         // band-pass coefficient, Q15
    int32_t clapLevel = 0;     // Q8, level-compensated for the band width
    uint32_t bodyInc = 0;      // first partial, phase increment per sample
    int32_t snareF = 0;        // noise high-pass coefficient, Q15
    bool filterOn = false;     // P3 above FILTER_DEAD
    uint32_t filterG = 0;      // low-pass tan(pi fc / fs), Q15
    uint32_t filterA1 = 0;     // low-pass 1 / (1 + g (g + 1 / Q)), Q15
    uint32_t filterA2 = 0;     // low-pass g x a1, Q15
    uint32_t filterGain = 32768;  // output level attenuation, Q15 (32768 .. 0)
};

// Filter coefficient of the state-variable filters for a corner in Hz:
// f = 2 sin(pi fc / fs), close enough to 2 pi fc / fs below 4 kHz.
constexpr int32_t svfCoeff(float hz) { return (int32_t)(hz * (6.2831853f * 32768.0f / 48000.0f)); }

inline uint32_t lerpU16(const uint16_t *tab, uint32_t idx, uint32_t frac) {
    return (uint32_t)((int32_t)tab[idx] + ((((int32_t)tab[idx + 1] - (int32_t)tab[idx]) * (int32_t)frac) >> 8));
}

inline Params makeParams(const Tables &t, uint16_t morph, uint16_t tone, uint16_t filter) {
    Params p;

    // MORPH: clap full over the first half and fading over the second, snare
    // the other way round; both trimmed where they overlap.
    int32_t m = (int32_t)morph - MORPH_DEAD;
    const int32_t span = KNOB_MAX - 2 * MORPH_DEAD;
    if (m < 0) m = 0;
    if (m > span) m = span;
    int32_t gs = (m * 512) / span;              // 0 .. 512
    int32_t gc = 512 - gs;
    if (gs > 256) gs = 256;
    if (gc > 256) gc = 256;
    const int32_t trim = 256 - (((gs < gc ? gs : gc) * LAYER_TRIM) >> 8);
    p.clapGain = (gc * trim) >> 8;
    p.snareGain = (gs * trim) >> 8;

    // TONE
    const uint32_t clapR = t.knobRatio(tone, CLAP_FC_OCT_Q16);
    p.clapF = (int32_t)(((uint32_t)svfCoeff(CLAP_FC_LO_HZ) * clapR) >> 16);
    // The band widens with its centre, so the noise power rises with it:
    // level / sqrt(ratio) keeps the loudness even over the knob.
    p.clapLevel = (int32_t)(((uint32_t)CLAP_LEVEL << 16) / t.knobRatio(tone, CLAP_FC_OCT_Q16 / 2));
    p.bodyInc = (uint32_t)(((uint64_t)(uint32_t)(BODY_HZ_LO * (4294967296.0f / 48000.0f)) *
                            t.knobRatio(tone, BODY_OCT_Q16)) >> 16);
    p.snareF = (int32_t)(((uint32_t)svfCoeff(SNARE_FC_LO_HZ) * t.knobRatio(tone, SNARE_FC_OCT_Q16)) >> 16);

    // FILTER: bypassed <= FILTER_DEAD, sweeps low-pass + volume down to
    // silence at >= KNOB_MAX - FILTER_DEAD.
    if (filter > FILTER_DEAD) {
        p.filterOn = true;
        const uint32_t fSpan = KNOB_MAX - 2 * FILTER_DEAD;
        uint32_t f = (uint32_t)(filter - FILTER_DEAD);
        if (f > fSpan) f = fSpan;
        const uint32_t pos = f * (FILT_PTS - 1) * 256 / fSpan;
        uint32_t idx = pos >> 8;
        uint32_t frac = pos & 0xFF;
        if (idx >= FILT_PTS - 1) {
            idx = FILT_PTS - 2;
            frac = 256;
        }
        p.filterG = lerpU16(t.filterG, idx, frac);
        p.filterA1 = lerpU16(t.filterA1, idx, frac);
        p.filterA2 = lerpU16(t.filterA2, idx, frac);
        p.filterGain = lerpU16(t.filterGain, idx, frac);
    }
    return p;
}

// TONE knob + CV: the knob sets the centre, the CV moves it both ways
// (+-5 V = +-the whole travel), clamped at the ends of the knob range.
inline uint16_t applyCv(uint16_t tone, uint16_t cvAdc) {
    int32_t d = (int32_t)cvAdc - CV_ZERO;
    if (d > CV_DEAD) d -= CV_DEAD;
    else if (d < -CV_DEAD) d += CV_DEAD;
    else d = 0;
    const int32_t v = (int32_t)tone + d * KNOB_MAX / (CV_FULL - CV_DEAD);
    return (uint16_t)(v < 0 ? 0 : (v > KNOB_MAX ? KNOB_MAX : v));
}

// ---- voice ---------------------------------------------------------------------

// One exponential decay step of a Q24 envelope; the constant term ends it.
inline uint32_t decayStep(uint32_t env, uint32_t k) {
    const uint32_t dec = (((env >> 12) * k) >> 12) + 16;
    return env > dec ? env - dec : 0;
}

// 1.5 x - 0.5 x^3 on +-1.0 (Q15), flat beyond: small signals x1.5.
inline int32_t softClip(int32_t x) {
    const bool neg = x < 0;
    if (neg) x = -x;
    if (x > 32767) x = 32767;
    const int32_t x2 = (x * x) >> 15;
    int32_t y = (x * (49152 - (x2 >> 1))) >> 15;
    if (y > 32767) y = 32767;
    return neg ? -y : y;
}

inline uint16_t toDac(int32_t sample) {       // Q15 -> 12-bit DAC code
    return (uint16_t)(DAC_MID + ((sample * DAC_SWING) >> 15));
}

// s x a / 2^15 without a 64-bit product: |s| < 2^29, a <= 65535.
inline int32_t mulQ15(int32_t s, uint32_t a) {
    return (s >> 15) * (int32_t)a + (int32_t)(((uint32_t)(s & 0x7FFF) * a) >> 15);
}

struct Voice {
    Params p;

    uint32_t noise = 0x2F6E2B1Du;   // free-running xorshift32
    int32_t white = 0;              // low-passed noise, +-4096
    bool active = false;
    bool gate = false;              // MIDI gate held: sustain; released: fast decay
    int32_t velGain = 0;            // Q8

    // clap
    uint32_t clapCount = 3 * CLAP_SPACING;
    uint32_t burstEnv = 0;
    uint32_t tailEnv = 0;
    int32_t cLow = 0;
    int32_t cBand = 0;

    // snare
    uint32_t phase1 = 0;
    uint32_t phase2 = 0;
    uint32_t pitchEnv = 0;
    uint32_t bodyEnv = 0;
    uint32_t body2Env = 0;
    uint32_t snapEnv = 0;
    uint32_t noiseEnv = 0;
    int32_t sLow = 0;
    int32_t sBand = 0;

    // P3 FILTER states, x64 (trapezoidal SVF)
    int32_t fS1 = 0;
    int32_t fS2 = 0;

    // MIDI note-on: velocity 1 .. 127 -> level (and how hard the clipper is
    // hit), halfway between linear and squared: 100 = -3 dB, 64 = -8 dB.
    void trigger(uint8_t velocity) {
        if (velocity > 127) velocity = 127;
        velGain = ((int32_t)velocity * (127 + velocity) * 256) / (2 * 127 * 127);
        clapCount = 0;
        burstEnv = ENV_FULL;
        tailEnv = 0;
        phase1 = 0;
        phase2 = 0;
        pitchEnv = ENV_FULL;
        bodyEnv = ENV_FULL;
        body2Env = ENV_FULL;
        snapEnv = ENV_FULL;
        noiseEnv = ENV_FULL;
        gate = true;
        active = true;
    }

    // MIDI note-off: sustain switches to fast release.
    void release() { gate = false; }

    // Trapezoidal 12 dB/oct low-pass (x64 internal precision) + volume reduction.
    int32_t filterWide(int32_t x) {
        const int32_t v3 = (x << 6) - fS2;
        const int32_t v1 = mulQ15(fS1, p.filterA1) + mulQ15(v3, p.filterA2);   // band
        const int32_t v2 = fS2 + mulQ15(v1, p.filterG);                        // low
        fS1 = 2 * v1 - fS1;
        fS2 = 2 * v2 - fS2;
        return v2;
    }

    int32_t filterSample(int32_t x) {
        return mulQ15(filterWide(x), p.filterGain) >> 6;
    }

    // One sample, Q15 (+-32767).
    int32_t render(const int16_t *sine) {
        uint32_t n = noise;
        n ^= n << 13;
        n ^= n >> 17;
        n ^= n << 5;
        noise = n;
        white += ((((int32_t)(int16_t)(n >> 16) >> 3) - white) * NOISE_LP_Q15) >> 15;
        if (!active) {
            fS1 = 0;
            fS2 = 0;
            return 0;
        }

        // ---- clap: hits at 0, 1 and 2 spacings, the tail starts at 3
        if (clapCount < 3 * CLAP_SPACING) {
            clapCount++;
            if (clapCount == CLAP_SPACING || clapCount == 2 * CLAP_SPACING) burstEnv = ENV_FULL;
            else if (clapCount == 3 * CLAP_SPACING) tailEnv = CLAP_TAIL_START;
        }
        int32_t clap = 0;
        uint32_t clapEnv = burstEnv + tailEnv;
        if (clapEnv) {
            if (clapEnv > ENV_FULL) clapEnv = ENV_FULL;
            cLow += (p.clapF * cBand) >> 15;
            const int32_t high = white - cLow - ((CLAP_DAMP_Q15 * cBand) >> 15);
            cBand += (p.clapF * high) >> 15;
            clap = ((cBand + (high >> 3)) * (int32_t)(clapEnv >> 9)) >> 15;
            clap = (clap * p.clapLevel) >> 8;
            burstEnv = decayStep(burstEnv, CLAP_BURST_K);
            tailEnv = decayStep(tailEnv, gate ? CLAP_TAIL_K : RELEASE_K);
        }

        // ---- snare body: two partials, pitch dropping to the tuning
        int32_t snare = 0;
        if (bodyEnv) {
            const uint32_t bend = ((pitchEnv >> 9) * PITCH_DEPTH_Q8) >> 8;   // Q15
            const uint32_t inc = p.bodyInc + (p.bodyInc >> 15) * bend;
            phase1 += inc;
            phase2 += (inc >> 8) * BODY_RATIO_Q8;
            const int32_t s1 = (sine[phase1 >> (32 - SINE_BITS)] * (int32_t)(bodyEnv >> 9)) >> 15;
            const int32_t s2 = (sine[phase2 >> (32 - SINE_BITS)] * (int32_t)(body2Env >> 9)) >> 15;
            snare = (s1 * BODY_LEVEL_Q8 + s2 * BODY2_LEVEL_Q8) >> 8;
            pitchEnv = decayStep(pitchEnv, PITCH_K);
            bodyEnv = decayStep(bodyEnv, gate ? BODY_K : RELEASE_K);
            body2Env = decayStep(body2Env, gate ? 2 * BODY_K : 2 * RELEASE_K);
        }

        // ---- snare noise: resonant high-pass
        if (noiseEnv) {
            sLow += (p.snareF * sBand) >> 15;
            const int32_t high = white - sLow - ((SNARE_DAMP_Q15 * sBand) >> 15);
            sBand += (p.snareF * high) >> 15;
            const int32_t env = ((int32_t)(snapEnv >> 9) * SNAP_PART_Q8 +
                                 (int32_t)(noiseEnv >> 9) * (256 - SNAP_PART_Q8)) >> 8;   // Q15
            snare += ((((high + (sBand >> 1)) * env) >> 15) * NOISE_LEVEL) >> 8;
            snapEnv = decayStep(snapEnv, SNAP_K);
            noiseEnv = decayStep(noiseEnv, gate ? NOISE_K : RELEASE_K);
        }

        if (!(clapEnv | bodyEnv | noiseEnv) && clapCount >= 3 * CLAP_SPACING) active = false;

        const int32_t mix = (clap * p.clapGain + snare * p.snareGain) >> 8;
        int32_t drv = (mix * velGain) >> 8;
        if (p.filterOn) {
            drv = filterSample(drv);
        } else {
            fS1 = 0;           // no click when P3 leaves bypass
            fS2 = drv << 6;
        }
        return softClip(drv);
    }
};

// ---- knob smoothing ---------------------------------------------------------------

// One-pole smoothing in x16 fixed point (~16 ms at the 1 kHz scan): kills ADC
// jitter and turns the recorder's 24 PPQN steps into glides. rate 2 = ~4 ms,
// for the CV.
struct KnobFilter {
    uint32_t acc = 0;   // value << 4
    uint8_t rate = 4;
    bool primed = false;
    uint16_t update(uint16_t raw) {
        if (!primed) {
            acc = (uint32_t)raw << 4;
            primed = true;
        } else {
            acc += (int32_t)(((int32_t)raw << 4) - (int32_t)acc) >> rate;
        }
        return (uint16_t)(acc >> 4);
    }
    // Jumps to raw, no glide: the first reading after the scan was off.
    uint16_t set(uint16_t raw) {
        primed = false;
        return update(raw);
    }
};

// ---- MODE: 4-bar knob recorder on MIDI clock ----------------------------------------

// MIDI-clock-synced, RAM-only 4-bar recorder for the three 12-bit knobs
// (as modules/32bit tessera's bm_motion_recorder); button and LED are handled
// in main.cpp.
//
//   LIVE --press--> RECORDING --(384 clocks = 4 bars)--> PLAYBACK --click--> LIVE
//
// RECORDING stores the three knobs on every MIDI clock (a press discards the
// take); the live knobs keep driving the sound.
//
// PLAYBACK: only knobs that actually moved during the take (more than
// MOVE_THRESHOLD peak-to-peak) are owned by the loop; untouched knobs stay
// live with their actual values. After a brief settle guard (GUARD_TICKS,
// 1 beat) the live position of each recorded knob is latched as its reference,
// and once moved past MOVE_THRESHOLD (noise deadband) it shifts its whole
// recorded curve by (live - ref), clamped to 0..KNOB_MAX. MIDI Start rewinds
// an active take or loop to bar 1.
//
// OVERDUB: hold MODE in PLAYBACK and turn a knob. From its first move (more
// than MOVE_THRESHOLD from where it was at the press) until MODE is released,
// that knob's live value replaces the recording at the playhead while the
// others keep playing. A knob that wasn't in the take joins it, back-filling
// the rest of the loop with its pre-hold value. Releasing MODE keeps the loop
// with the new curve, re-referenced at the release position (no offset until
// moved past MOVE_THRESHOLD again). A click (press and release, nothing moved)
// returns to LIVE on the release.
struct MotionRecorder {
    static const uint16_t LOOP_TICKS = 24 * 4 * 4;
    static const uint16_t GUARD_TICKS = 24;         // 1 beat settle (~0.5 s at 120 BPM)
    static const uint8_t LANES = 3;
    static const int32_t MOVE_THRESHOLD = 48;       // ADC codes (~1.2 %, noise guard)
    enum State : uint8_t { LIVE, RECORDING, PLAYBACK };

    State state = LIVE;
    uint16_t tick = 0;
    uint16_t guardTicks = 0;
    uint8_t recordedMask = 0;               // bit i: lane i recorded in the take
    uint8_t offsetMask = 0;                 // bit i: lane i left its post-guard deadband
    uint16_t ref[LANES] = {0, 0, 0};        // live values latched after the guard / overdub
    uint16_t buf[LANES][LOOP_TICKS];

    // Overdub hold (MODE held in PLAYBACK).
    bool holding = false;
    uint8_t overdubMask = 0;                // bit i: lane i overdubbed
    uint16_t holdKnob[LANES] = {0, 0, 0};   // live knobs at the press

    // MODE press edge: LIVE -> RECORDING, RECORDING -> LIVE (discard),
    // PLAYBACK: starts an overdub hold (or a click).
    void press(const uint16_t *live) {
        if (state == PLAYBACK) {
            holding = true;
            overdubMask = 0;
            for (uint8_t i = 0; i < LANES; i++) holdKnob[i] = live[i];
            return;
        }
        state = (state == LIVE) ? RECORDING : LIVE;
        tick = 0;
        recordedMask = 0;
    }

    // MODE release edge. Nothing moved during the hold: back to LIVE.
    // Otherwise keep looping; overdubbed lanes restart with no offset.
    void release(const uint16_t *live) {
        if (!holding) return;
        holding = false;
        if (overdubMask == 0) {
            state = LIVE;
            tick = 0;
            recordedMask = 0;
            return;
        }
        for (uint8_t i = 0; i < LANES; i++) {
            const uint8_t bit = (uint8_t)(1u << i);
            if (overdubMask & bit) {
                ref[i] = live[i];
                offsetMask &= (uint8_t)~bit;
            }
        }
        overdubMask = 0;
    }

    bool overdubbing() const { return holding && overdubMask != 0; }

    // True while PLAYBACK owns lane i (recorded or overdubbed into the loop).
    bool owns(uint8_t lane) const {
        return state == PLAYBACK && lane < LANES && (recordedMask & (1u << lane)) != 0;
    }

    // True during the post-take settle guard (ADC stays awake to latch ref).
    bool settling() const {
        return state == PLAYBACK && guardTicks < GUARD_TICKS;
    }

    void onStart() {
        if (state != LIVE) tick = 0;
    }

    // One MIDI clock. `out` gets the values to play (live knobs while
    // recording and for unrecorded lanes; replayed/shifted curves for recorded
    // lanes in PLAYBACK). Returns false in LIVE.
    bool onClock(const uint16_t *live, uint16_t *out) {
        if (state == LIVE) return false;
        if (state == RECORDING) {
            for (uint8_t i = 0; i < LANES; i++) out[i] = buf[i][tick] = live[i];
            if (++tick >= LOOP_TICKS) {
                tick = 0;
                finishTake(live);
            }
            return true;
        }
        if (holding) overdub(live);
        play(live, out);
        if (++tick >= LOOP_TICKS) tick = 0;
        return true;
    }

private:
    // Take complete: only lanes that moved beyond MOVE_THRESHOLD join the loop;
    // untouched lanes stay live.
    void finishTake(const uint16_t *live) {
        recordedMask = 0;
        for (uint8_t i = 0; i < LANES; i++) {
            uint16_t lo = buf[i][0];
            uint16_t hi = lo;
            for (uint16_t t = 1; t < LOOP_TICKS; t++) {
                const uint16_t v = buf[i][t];
                if (v < lo) lo = v;
                if (v > hi) hi = v;
            }
            if ((int32_t)hi - (int32_t)lo > MOVE_THRESHOLD) {
                recordedMask |= (uint8_t)(1u << i);
            }
        }
        state = PLAYBACK;
        guardTicks = 0;
        offsetMask = 0;
        for (uint8_t i = 0; i < LANES; i++) ref[i] = live[i];
    }

    // Write the moved knobs into the frame at the playhead. An unrecorded lane
    // joins the loop, keeping its pre-hold value outside the overdubbed span.
    void overdub(const uint16_t *live) {
        for (uint8_t i = 0; i < LANES; i++) {
            const uint8_t bit = (uint8_t)(1u << i);
            if (!(overdubMask & bit)) {
                const int32_t moved = (int32_t)live[i] - (int32_t)holdKnob[i];
                if (moved <= MOVE_THRESHOLD && moved >= -MOVE_THRESHOLD) continue;
                overdubMask |= bit;
                if (!(recordedMask & bit)) {
                    const uint16_t fill = holdKnob[i];
                    for (uint16_t t = 0; t < LOOP_TICKS; t++) buf[i][t] = fill;
                    recordedMask |= bit;
                }
            }
            buf[i][tick] = live[i];
        }
    }

    void play(const uint16_t *live, uint16_t *out) {
        if (guardTicks < GUARD_TICKS) {
            guardTicks++;
            for (uint8_t i = 0; i < LANES; i++) {
                ref[i] = live[i];
                out[i] = (recordedMask & (1u << i)) ? buf[i][tick] : live[i];
            }
        } else {
            for (uint8_t i = 0; i < LANES; i++) {
                const uint8_t bit = (uint8_t)(1u << i);
                if (!(recordedMask & bit)) {
                    out[i] = live[i];
                } else if (overdubMask & bit) {
                    out[i] = buf[i][tick];
                } else {
                    int32_t delta = (int32_t)live[i] - (int32_t)ref[i];
                    if (!(offsetMask & bit)) {
                        if (delta > MOVE_THRESHOLD || delta < -MOVE_THRESHOLD) {
                            offsetMask |= bit;
                        } else {
                            delta = 0;
                        }
                    }
                    int32_t v = (int32_t)buf[i][tick] + delta;
                    out[i] = (uint16_t)(v < 0 ? 0 : (v > KNOB_MAX ? KNOB_MAX : v));
                }
            }
        }
    }
};

// ---- MIDI ------------------------------------------------------------------------

// Byte-stream MIDI parser (as modules/hats): running status, real-time bytes
// anywhere, all channels.
struct MidiParser {
    enum Kind : uint8_t { NONE = 0, NOTE_ON, NOTE_OFF, CONTROL_CHANGE, CLOCK, START, CONTINUE, STOP };

    struct Event {
        Kind kind;
        uint8_t data1;
        uint8_t data2;
    };

    uint8_t status = 0;
    uint8_t data[2] = {0, 0};
    uint8_t count = 0;

    static uint8_t dataLength(uint8_t st) {
        switch (st & 0xF0) {
            case 0xC0: case 0xD0: return 1;
            case 0xF0:
                if (st == 0xF1 || st == 0xF3) return 1;
                if (st == 0xF2) return 2;
                return 0;
            default: return 2;
        }
    }

    // Feed one byte; returns the completed event (kind NONE if none).
    Event feed(uint8_t b) {
        Event ev = {NONE, 0, 0};
        if (b >= 0xF8) {                              // real-time: no state change
            if (b == 0xF8) ev.kind = CLOCK;
            else if (b == 0xFA) ev.kind = START;
            else if (b == 0xFB) ev.kind = CONTINUE;
            else if (b == 0xFC) ev.kind = STOP;
            return ev;
        }
        if (b & 0x80) {
            // Channel messages set the running status; system common and
            // SysEx cancel it (their data is skipped).
            status = (b < 0xF0) ? b : 0;
            count = 0;
            return ev;
        }
        if (status == 0) return ev;
        data[count++] = b;
        if (count < dataLength(status)) return ev;
        count = 0;
        switch (status & 0xF0) {
            case 0x90: ev.kind = data[1] ? NOTE_ON : NOTE_OFF; break;   // velocity 0 = note-off
            case 0x80: ev.kind = NOTE_OFF; break;
            case 0xB0: ev.kind = CONTROL_CHANGE; break;
            default: return ev;
        }
        ev.data1 = data[0];
        ev.data2 = data[1];
        return ev;
    }
};

}  // namespace clapsnare
