// ============================================================================
// 12bit superwave: pitched MIDI voice with octave-down sub-oscillator,
// band-limited (polyBLEP) saw / square / PWM waveforms, decay/hold envelope,
// gate output on OUT 2, CV modulation of envelope decay, and 4-bar MIDI-clock
// motion recorder, behaviour only (no hardware access, so test/test_logic.cpp
// runs it on the host).
//
// Ported from modules/8bit/firmware/superwave with fixed 48 kHz synthesis:
//   - Full MIDI note range (0..127, exact 12-TET, no note > 65 frequency cap)
//   - 2-sample polyBLEP anti-aliasing on both main and sub oscillators
//   - RMS-matched pulse/PWM levels (zero DC offset, same loudness as saw down
//     to 25 % duty cycle, clamped at ceiling below 25 % as 8bit)
//
//   P1 DECAY   envelope decay time (5 ms .. 3 s exponential); top = hold
//   CV         added to P1 DECAY: 5 V = the whole knob travel, bipolar
//              (after the recorder, so it is never recorded)
//   P2 SUB     octave-down sub-oscillator level (0 .. 100 %)
//   P3 WAVE    CCW -> CW: saw -> square -> PWM (50 % -> 7.8 %, 0.5 .. 1.5 Hz)
//   OUT 1      audio mix shaped by the envelope (+-4.7 V full scale)
//   OUT 2      MIDI gate (0 V low, +4.7 V high; note-off drops gate when it
//              matches the current note, envelope ignores note-off as 8bit)
//
// Integer maths only in render() and makeParams() (Cortex-M0+: no FPU, no
// 64-bit multiply in render()); floats only fill the tables at boot.
// ============================================================================
#pragma once

#include <math.h>
#include <stdint.h>

namespace superwave {

static const uint32_t SAMPLE_RATE_HZ = 48000;   // TIM6 tick (64 MHz / 1333 = 48.012 kHz)
static const uint16_t KNOB_MAX = 4095;          // 12-bit ADC

// DAC: mid-scale = 0 V at the jack (VOFF), +-DAC_SWING codes = +-4.7 V after
// the output stage, inside the buffered DAC range.
static const int32_t DAC_MID = 2048;
static const int32_t DAC_SWING = 1700;
static const uint16_t DAC_GATE_LOW = DAC_MID;                  // 0 V
static const uint16_t DAC_GATE_HIGH = DAC_MID + DAC_SWING;     // ~+4.7 V

// ---- tuning constants --------------------------------------------------------

// Oscillator peak amplitude (each oscillator +-16384; main + full sub = +-32767).
static const int32_t OSC_AMP = 16384;

// Envelope (P1 + CV): Q24 (ENV_FULL = 1.0). Note-on restarts at linear
// velocity (127 = full), then decays exponentially. Effective P1 >= ENV_HOLD
// holds until the next note-on (or until P1/CV leaves the hold zone).
// Note-off is ignored by the envelope (as 8bit superwave).
static const uint32_t ENV_FULL = 1u << 24;
static const float ENV_TAU_MIN_MS = 5.0f;       // P1 at 0: short pulse
static const float ENV_TAU_MAX_MS = 3000.0f;    // P1 just below hold
static const uint16_t ENV_HOLD_KNOB = 4000;     // >= this: hold (97.7 % of travel, as 8bit 1000/1023)

// P3 wave select (linear 0..4095 pot, no pull-up skew):
//   0 .. ~33 %  sawtooth
//   ~33 .. 55 % 50 % square (with hysteresis across the saw/square edge)
//   55 .. 100 % PWM (depth 0 -> 256, full from 97 % as 8bit 990/1023)
static const uint16_t WAVE_SQUARE_EDGE = 1365;  // saw below, square / PWM above
static const uint16_t WAVE_HYST = 80;
static const uint16_t PWM_START = 2250;         // PWM depth 0 here ...
static const uint16_t PWM_FULL = 3975;          // ... and full from here

// PWM LFO: triangle wave narrowing the pulse from 50 % down to 20/256 (7.8 %)
// at 0.5 Hz (start of PWM zone) up to 1.5 Hz (full depth), as 8bit superwave.
static const float PULSE_DUTY_MAX = 0.50f;
static const float PULSE_DUTY_MIN = 20.0f / 256.0f;
static const float PWM_RATE_MIN_HZ = 0.5f;
static const float PWM_RATE_SPAN_HZ = 1.0f;     // + this at full depth -> 1.5 Hz
constexpr uint32_t lfoInc(float hz) { return (uint32_t)(hz * (4294967296.0f / (float)SAMPLE_RATE_HZ)); }
static const uint32_t PWM_INC_MIN = lfoInc(PWM_RATE_MIN_HZ);
static const uint32_t PWM_INC_SPAN = lfoInc(PWM_RATE_SPAN_HZ);

// CV in -> P1 DECAY. The input stage (S2: R5 56k / R6 120k on +3V3; S3:
// R5 51k / R6 100k on +3V0) maps the jack to ~2021 at 0 V, ~343 codes/V.
static const int32_t CV_ZERO = 2021;            // 0 V, and nothing patched (tip normalled to GND)
static const int32_t CV_DEAD = 24;              // +-0.07 V: part tolerances don't move P1
static const int32_t CV_FULL = 1714;            // 5 V = the whole knob travel

// ---- tables --------------------------------------------------------------------

static const uint32_t MIDI_NOTES = 128;
static const uint32_t DECAY_PTS = 65;           // exponential decay law across 0..ENV_HOLD_KNOB
static const uint32_t PULSE_PTS = 129;          // duty cycle 50 % -> 7.8 %

struct Tables {
    uint32_t noteInc[MIDI_NOTES];     // main phase increment per sample (exact 12-TET)
    uint32_t noteRinc[MIDI_NOTES];    // 2^31 / (noteInc >> 8), for main polyBLEP
    uint32_t subRinc[MIDI_NOTES];     // 2^31 / ((noteInc >> 1) >> 8), for sub polyBLEP
    uint32_t decayK[DECAY_PTS];       // per-sample Q24 decay fraction across 0..ENV_HOLD_KNOB
    uint32_t pulseWidth[PULSE_PTS];   // pulse high width in 32-bit phase units
    int16_t pulseLow[PULSE_PTS];      // zero-mean RMS-matched low level
    int16_t pulseHigh[PULSE_PTS];     // zero-mean RMS-matched high level
    int16_t pulseHalfH[PULSE_PTS];    // (high - low) / 2, for polyBLEP step scaling

    void fill() {
        for (uint32_t n = 0; n < MIDI_NOTES; n++) {
            const float hz = 440.0f * exp2f(((int32_t)n - 69) / 12.0f);
            const uint32_t inc = (uint32_t)(hz * (4294967296.0f / (float)SAMPLE_RATE_HZ) + 0.5f);
            noteInc[n] = inc;
            noteRinc[n] = 0x80000000u / (inc >> 8);
            subRinc[n] = 0x80000000u / ((inc >> 1) >> 8);
        }
        const float ratio = ENV_TAU_MAX_MS / ENV_TAU_MIN_MS;
        for (uint32_t i = 0; i < DECAY_PTS; i++) {
            const float x = (float)i / (float)(DECAY_PTS - 1);
            const float tauMs = ENV_TAU_MIN_MS * powf(ratio, x);
            const float k = 1.0f - expf(-1.0f / (tauMs * ((float)SAMPLE_RATE_HZ / 1000.0f)));
            decayK[i] = (uint32_t)lrintf(16777216.0f * k);
        }
        for (uint32_t i = 0; i < PULSE_PTS; i++) {
            const float x = (float)i / (float)(PULSE_PTS - 1);
            const float duty = PULSE_DUTY_MAX - x * (PULSE_DUTY_MAX - PULSE_DUTY_MIN);
            pulseWidth[i] = (uint32_t)(duty * 4294967296.0f);
            // Match the sawtooth's zero mean and RMS (OSC_AMP / sqrt(3)).
            // Below 25 % duty high would exceed OSC_AMP, so clamp high at
            // OSC_AMP and keep zero mean (exact 8bit superwave behaviour).
            float hi = (float)OSC_AMP * sqrtf((1.0f - duty) / (3.0f * duty));
            float lo;
            if (hi > (float)OSC_AMP) {
                hi = (float)OSC_AMP;
                lo = -hi * duty / (1.0f - duty);
            } else {
                lo = -(float)OSC_AMP * sqrtf(duty / (3.0f * (1.0f - duty)));
            }
            pulseHigh[i] = (int16_t)lrintf(hi);
            pulseLow[i] = (int16_t)lrintf(lo);
            pulseHalfH[i] = (int16_t)((pulseHigh[i] - pulseLow[i]) / 2);
        }
    }
};

// ---- knobs -> synthesis parameters -----------------------------------------------

struct Params {
    uint32_t decayK = 0;        // Q24 per-sample decay fraction; 0 = hold
    int32_t subGain = 0;        // 0 .. 256 (Q8)
    bool pulseWave = false;     // false = saw, true = square / PWM
    uint32_t pwmDepth = 0;      // 0 .. 256 (0 = plain 50 % square, 256 = full PWM)
    uint32_t pwmInc = PWM_INC_MIN;   // LFO phase increment per sample
};

inline Params makeParams(const Tables &t, uint16_t decay, uint16_t sub, uint16_t wave, bool prevPulse = false) {
    Params p;

    // P1 (+ CV): exponential decay 5 ms .. 3 s, hold at >= ENV_HOLD_KNOB
    if (decay >= ENV_HOLD_KNOB) {
        p.decayK = 0;
    } else {
        const uint32_t pos = (uint32_t)decay * (DECAY_PTS - 1) * 256u / ENV_HOLD_KNOB;
        uint32_t idx = pos >> 8;
        uint32_t frac = pos & 0xFFu;
        if (idx >= DECAY_PTS - 1) {
            idx = DECAY_PTS - 2;
            frac = 256;
        }
        const int32_t a = (int32_t)t.decayK[idx];
        const int32_t b = (int32_t)t.decayK[idx + 1];
        p.decayK = (uint32_t)(a + (((b - a) * (int32_t)frac) >> 8));
    }

    // P2: octave-down sub level (0 .. 256)
    if (sub > KNOB_MAX) sub = KNOB_MAX;
    p.subGain = ((int32_t)sub * 256 + (KNOB_MAX / 2)) / KNOB_MAX;

    // P3: saw -> square -> PWM with hysteresis at the saw/square boundary
    if (prevPulse) {
        p.pulseWave = !(wave + WAVE_HYST < WAVE_SQUARE_EDGE);
    } else {
        p.pulseWave = (wave > WAVE_SQUARE_EDGE + WAVE_HYST);
    }
    if (wave <= PWM_START) {
        p.pwmDepth = 0;
    } else if (wave >= PWM_FULL) {
        p.pwmDepth = 256;
    } else {
        p.pwmDepth = ((uint32_t)(wave - PWM_START) * 256u) / (PWM_FULL - PWM_START);
    }
    p.pwmInc = PWM_INC_MIN + ((PWM_INC_SPAN >> 8) * p.pwmDepth);
    return p;
}

// P1 DECAY knob + CV: the knob sets the centre, the CV moves it both ways
// (+-5 V = +-the whole travel), clamped at the ends of the knob range.
inline uint16_t applyCv(uint16_t knob, uint16_t cvAdc) {
    int32_t d = (int32_t)cvAdc - CV_ZERO;
    if (d > CV_DEAD) d -= CV_DEAD;
    else if (d < -CV_DEAD) d += CV_DEAD;
    else d = 0;
    const int32_t v = (int32_t)knob + d * KNOB_MAX / (CV_FULL - CV_DEAD);
    return (uint16_t)(v < 0 ? 0 : (v > KNOB_MAX ? KNOB_MAX : v));
}

// ---- oscillators & voice ---------------------------------------------------------

// 2-sample polyBLEP residual for a step of height 2 * halfH, when the sample
// is within one phase increment of the discontinuity. d = phase - edge + inc
// (mod 2^32), in [0, 2 * inc). Returns +c after the edge, -c before it.
inline int32_t blepStep(uint32_t d, uint32_t inc, uint32_t rinc, int32_t halfH) {
    const bool after = d >= inc;
    const uint32_t t = (((after ? d - inc : inc - d) >> 8) * rinc) >> 16;   // |t| in Q15 (0 .. 32768)
    const int32_t w = t >= 32768 ? 0 : 32768 - (int32_t)t;                 // 1 - |t| in Q15
    const int32_t u = (w * w) >> 15;                                       // (1 - |t|)^2 in Q15
    const int32_t c = (u * halfH) >> 15;                                   // 0 .. halfH
    return after ? c : -c;
}

// Band-limited upward sawtooth, -OSC_AMP .. +OSC_AMP (falling wrap at phase 0).
inline int32_t blepSaw(uint32_t phase, uint32_t inc, uint32_t rinc) {
    int32_t s = (int32_t)(phase >> 17) - OSC_AMP;
    const uint32_t d = phase + inc;
    if (d < 2u * inc) s += blepStep(d, inc, rinc, OSC_AMP);
    return s;
}

// Band-limited pulse: high over [0, width), low over [width, 2^32).
inline int32_t blepPulse(uint32_t phase, uint32_t width, int32_t low, int32_t high, int32_t halfH,
                         uint32_t inc, uint32_t rinc) {
    int32_t s = (phase < width) ? high : low;
    uint32_t d = phase + inc;                      // rising edge at phase 0
    if (d < 2u * inc) s -= blepStep(d, inc, rinc, halfH);
    d -= width;                                    // falling edge at phase = width
    if (d < 2u * inc) s += blepStep(d, inc, rinc, halfH);
    return s;
}

inline uint16_t toDac(int32_t sample) {            // Q15 (+-32767) -> 12-bit DAC code
    return (uint16_t)(DAC_MID + ((sample * DAC_SWING) >> 15));
}

inline uint16_t gateToDac(bool gate) {             // OUT 2: 0 V low, ~+4.7 V high
    return gate ? DAC_GATE_HIGH : DAC_GATE_LOW;
}

struct Voice {
    Params p;

    uint32_t mainPhase = 0;
    uint32_t subPhase = 0;
    uint32_t mainInc = 0;
    uint32_t subInc = 0;
    uint32_t mainRinc = 0;
    uint32_t subRinc = 0;
    uint32_t pwmPhase = 0;

    uint32_t env = 0;               // Q24 (0 .. ENV_FULL)
    bool active = false;
    bool gate = false;              // OUT 2 gate state
    uint8_t currentNote = 0;

    // MIDI note-on (velocity 1 .. 127): exact 12-TET pitch, octave-down sub,
    // linear velocity envelope restart, and OUT 2 gate HIGH.
    void noteOn(const Tables &t, uint8_t note, uint8_t velocity) {
        if (note > 127) note = 127;
        if (velocity > 127) velocity = 127;
        currentNote = note;
        gate = true;
        mainInc = t.noteInc[note];
        subInc = mainInc >> 1;
        mainRinc = t.noteRinc[note];
        subRinc = t.subRinc[note];
        if (!active) {
            mainPhase = 0;
            subPhase = 0;
        }
        env = (ENV_FULL * (uint32_t)velocity) / 127u;
        active = env > 0;
    }

    // MIDI note-off: drops OUT 2 gate if it matches the current note.
    // Envelope ignores note-off (same behaviour as 8bit superwave).
    void noteOff(uint8_t note) {
        if (gate && note == currentNote) gate = false;
    }

    // One audio sample for OUT 1, Q15 (+-32767).
    int32_t render(const Tables &t) {
        if (!active) return 0;

        mainPhase += mainInc;
        subPhase += subInc;

        int32_t mainS;
        int32_t subS;
        if (!p.pulseWave) {
            mainS = blepSaw(mainPhase, mainInc, mainRinc);
            subS = blepSaw(subPhase, subInc, subRinc);
        } else {
            pwmPhase += p.pwmInc;
            uint32_t idx = 0;
            if (p.pwmDepth > 0) {
                const uint32_t tri = (pwmPhase & 0x80000000u) ? (~pwmPhase >> 15) : (pwmPhase >> 15);
                const uint32_t mod = (tri * p.pwmDepth + 32768u) >> 16;   // 0 .. 256
                idx = (mod * (PULSE_PTS - 1)) >> 8;                       // 0 .. PULSE_PTS - 1
            }
            const uint32_t width = t.pulseWidth[idx];
            const int32_t lo = t.pulseLow[idx];
            const int32_t hi = t.pulseHigh[idx];
            const int32_t halfH = t.pulseHalfH[idx];
            mainS = blepPulse(mainPhase, width, lo, hi, halfH, mainInc, mainRinc);
            subS = blepPulse(subPhase, width, lo, hi, halfH, subInc, subRinc);
        }

        int32_t mix = mainS + ((subS * p.subGain) >> 8);
        if (mix > 32767) mix = 32767;
        else if (mix < -32767) mix = -32767;

        const int32_t out = (mix * (int32_t)(env >> 9)) >> 15;

        if (p.decayK > 0) {
            const uint32_t dec = (((env >> 12) * p.decayK) >> 12) + 1u;
            env = (env > dec) ? (env - dec) : 0u;
            if (env == 0u) active = false;
        }
        return out;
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

// As ../clapsnare and ../crash: MIDI-clock-synced, RAM-only 4-bar recorder
// for the three 12-bit knobs (P1 DECAY, P2 SUB, P3 WAVE).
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

    bool owns(uint8_t lane) const {
        return state == PLAYBACK && lane < LANES && (recordedMask & (1u << lane)) != 0;
    }

    bool settling() const {
        return state == PLAYBACK && guardTicks < GUARD_TICKS;
    }

    void onStart() {
        if (state != LIVE) tick = 0;
    }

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

// Byte-stream MIDI parser (as ../clapsnare): running status, real-time bytes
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

    Event feed(uint8_t b) {
        Event ev = {NONE, 0, 0};
        if (b >= 0xF8) {
            if (b == 0xF8) ev.kind = CLOCK;
            else if (b == 0xFA) ev.kind = START;
            else if (b == 0xFB) ev.kind = CONTINUE;
            else if (b == 0xFC) ev.kind = STOP;
            return ev;
        }
        if (b & 0x80) {
            status = (b < 0xF0) ? b : 0;
            count = 0;
            return ev;
        }
        if (status == 0) return ev;
        data[count++] = b;
        if (count < dataLength(status)) return ev;
        count = 0;
        switch (status & 0xF0) {
            case 0x90: ev.kind = data[1] ? NOTE_ON : NOTE_OFF; break;
            case 0x80: ev.kind = NOTE_OFF; break;
            case 0xB0: ev.kind = CONTROL_CHANGE; break;
            default: return ev;
        }
        ev.data1 = data[0];
        ev.data2 = data[1];
        return ev;
    }
};

}  // namespace superwave
