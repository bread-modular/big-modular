// Host tests for src/superwave_logic.h. With a directory argument it also
// writes preview WAVs there (the DAC codes of a few settings), see ../test.sh.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
#include "superwave_logic.h"

using namespace superwave;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static Tables tables;

static double rms(const std::vector<int32_t> &s, size_t from, size_t to) {
    double sum = 0;
    size_t n = 0;
    for (size_t i = from; i < s.size() && i < to; i++, n++) sum += (double)s[i] * s[i];
    return n ? sqrt(sum / n) : 0;
}

static double mean(const std::vector<int32_t> &s, size_t from, size_t to) {
    double sum = 0;
    size_t n = 0;
    for (size_t i = from; i < s.size() && i < to; i++, n++) sum += (double)s[i];
    return n ? sum / n : 0;
}

// Power at one frequency over a Hann-windowed span (Goertzel).
static double tonePower(const std::vector<int32_t> &s, size_t from, size_t to, double hz) {
    const size_t N = (to < s.size() ? to : s.size()) - from;
    if (N < 2) return 0;
    const double c = 2.0 * cos(6.283185307179586 * hz / SAMPLE_RATE_HZ);
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < N; i++) {
        const double w = 0.5 - 0.5 * cos(6.283185307179586 * (double)i / (double)(N - 1));
        const double s0 = (double)s[from + i] * w + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}

static void testTables() {
    // Exact 12-TET across all 128 MIDI notes (including well above 8bit's note 65 limit)
    for (uint32_t n = 0; n < MIDI_NOTES; n++) {
        const double expectHz = 440.0 * pow(2.0, ((int)n - 69) / 12.0);
        const double actualHz = (double)tables.noteInc[n] * SAMPLE_RATE_HZ / 4294967296.0;
        CHECK(fabs(actualHz - expectHz) / expectHz < 0.0005);
        CHECK(tables.noteRinc[n] > 0 && tables.subRinc[n] > 0);
        // 2 * inc must stay below 2^32 so polyBLEP wrap check never overflows
        CHECK((uint64_t)tables.noteInc[n] * 2ull < 0x100000000ull);
    }

    // Decay table: monotonically decreasing k (longer tau as knob goes up)
    const double tauLo = 16777216.0 / (tables.decayK[0] * 48.0);
    const double tauHi = 16777216.0 / (tables.decayK[DECAY_PTS - 1] * 48.0);
    CHECK(fabs(tauLo - ENV_TAU_MIN_MS) < 0.1);
    CHECK(fabs(tauHi - ENV_TAU_MAX_MS) < 20.0);
    for (uint32_t i = 1; i < DECAY_PTS; i++) CHECK(tables.decayK[i] < tables.decayK[i - 1]);

    // Pulse tables: zero mean everywhere, RMS matches saw down to 25 % duty,
    // high clamped to OSC_AMP below 25 %.
    const double sawRms = (double)OSC_AMP / sqrt(3.0);
    CHECK(tables.pulseWidth[0] == 0x80000000u);   // exact 50 % square
    CHECK(tables.pulseHigh[0] == -tables.pulseLow[0]);
    for (uint32_t i = 0; i < PULSE_PTS; i++) {
        const double duty = (double)tables.pulseWidth[i] / 4294967296.0;
        const double avg = duty * tables.pulseHigh[i] + (1.0 - duty) * tables.pulseLow[i];
        const double pRms = sqrt(duty * tables.pulseHigh[i] * tables.pulseHigh[i] +
                                 (1.0 - duty) * tables.pulseLow[i] * tables.pulseLow[i]);
        CHECK(fabs(avg) < 2.0);
        CHECK(tables.pulseHigh[i] <= OSC_AMP && tables.pulseLow[i] >= -OSC_AMP);
        CHECK(tables.pulseHalfH[i] <= OSC_AMP && tables.pulseHalfH[i] > 0);
        if (duty >= 0.251) CHECK(fabs(pRms - sawRms) / sawRms < 0.005);
        else CHECK(tables.pulseHigh[i] == OSC_AMP);
    }
}

static void testParams() {
    // P1 DECAY: hold at >= ENV_HOLD_KNOB, monotonic below
    CHECK(makeParams(tables, ENV_HOLD_KNOB, 0, 0).decayK == 0);
    CHECK(makeParams(tables, KNOB_MAX, 0, 0).decayK == 0);
    CHECK(makeParams(tables, 0, 0, 0).decayK == tables.decayK[0]);
    for (uint16_t k = 1; k < ENV_HOLD_KNOB; k++) {
        CHECK(makeParams(tables, k, 0, 0).decayK <= makeParams(tables, k - 1, 0, 0).decayK);
    }

    // P2 SUB: linear 0 .. 256
    CHECK(makeParams(tables, 0, 0, 0).subGain == 0);
    CHECK(makeParams(tables, 0, KNOB_MAX, 0).subGain == 256);
    CHECK(std::abs(makeParams(tables, 0, KNOB_MAX / 2, 0).subGain - 128) <= 1);

    // P3 WAVE: saw -> square -> PWM with hysteresis at WAVE_SQUARE_EDGE
    CHECK(!makeParams(tables, 0, 0, 0, false).pulseWave);
    CHECK(!makeParams(tables, 0, 0, WAVE_SQUARE_EDGE + WAVE_HYST, false).pulseWave);
    CHECK(makeParams(tables, 0, 0, WAVE_SQUARE_EDGE + WAVE_HYST + 1, false).pulseWave);
    // Hysteresis holds pulse down to WAVE_SQUARE_EDGE - WAVE_HYST
    CHECK(makeParams(tables, 0, 0, WAVE_SQUARE_EDGE - WAVE_HYST, true).pulseWave);
    CHECK(!makeParams(tables, 0, 0, WAVE_SQUARE_EDGE - WAVE_HYST - 1, true).pulseWave);
    // Plain square between WAVE_SQUARE_EDGE + WAVE_HYST + 1 and PWM_START
    Params sq = makeParams(tables, 0, 0, PWM_START, true);
    CHECK(sq.pulseWave && sq.pwmDepth == 0 && sq.pwmInc == PWM_INC_MIN);
    // PWM depth grows linearly to 256 at PWM_FULL and stays 256 to KNOB_MAX
    Params midPwm = makeParams(tables, 0, 0, (PWM_START + PWM_FULL) / 2, true);
    Params fullPwm = makeParams(tables, 0, 0, PWM_FULL, true);
    Params maxPwm = makeParams(tables, 0, 0, KNOB_MAX, true);
    CHECK(midPwm.pulseWave && std::abs((int)midPwm.pwmDepth - 128) <= 2);
    CHECK(fullPwm.pulseWave && fullPwm.pwmDepth == 256);
    CHECK(maxPwm.pulseWave && maxPwm.pwmDepth == 256);
    const double rateMin = (double)sq.pwmInc * SAMPLE_RATE_HZ / 4294967296.0;
    const double rateMax = (double)fullPwm.pwmInc * SAMPLE_RATE_HZ / 4294967296.0;
    CHECK(fabs(rateMin - PWM_RATE_MIN_HZ) < 0.01);
    CHECK(fabs(rateMax - (PWM_RATE_MIN_HZ + PWM_RATE_SPAN_HZ)) < 0.02);
}

static void testPolyBlepAntiAliasing() {
    // Compare folded aliasing power of blepSaw & blepPulse against naive waves
    // at high notes (well above 8bit's note 65 ceiling: C7 = 2093 Hz, C8 = 4186 Hz).
    for (uint8_t note : {(uint8_t)84, (uint8_t)96, (uint8_t)108}) {
        const uint32_t inc = tables.noteInc[note];
        const uint32_t rinc = tables.noteRinc[note];
        const double f0 = (double)inc * SAMPLE_RATE_HZ / 4294967296.0;
        const size_t N = 16384;

        // Saw: naive vs blepSaw
        std::vector<int32_t> naiveSaw(N), cleanSaw(N);
        uint32_t ph = 0;
        for (size_t i = 0; i < N; i++) {
            ph += inc;
            naiveSaw[i] = (int32_t)(ph >> 17) - OSC_AMP;
            cleanSaw[i] = blepSaw(ph, inc, rinc);
        }
        // Audible folded alias near fs (e.g. folding down into 100 Hz .. 6 kHz):
        // 2-sample polyBLEP (sinc^2) suppresses audible foldback by > 40 dB (> 10000x power).
        const int kFs = (int)lrint((double)SAMPLE_RATE_HZ / f0);
        const double fLow = fabs(kFs * f0 - (double)SAMPLE_RATE_HZ);
        const double fundNaive = tonePower(naiveSaw, 0, N, f0);
        const double fundClean = tonePower(cleanSaw, 0, N, f0);
        const double aliasNaive = tonePower(naiveSaw, 0, N, fLow);
        const double aliasClean = tonePower(cleanSaw, 0, N, fLow);
        CHECK(fabs(fundClean / fundNaive - 1.0) < 0.05);
        CHECK(aliasClean < aliasNaive / 10000.0);

        // Pulse (30 % duty, has both even & odd harmonics): naive vs blepPulse
        const uint32_t idx = 60;
        const uint32_t width = tables.pulseWidth[idx];
        const int32_t lo = tables.pulseLow[idx];
        const int32_t hi = tables.pulseHigh[idx];
        const int32_t halfH = tables.pulseHalfH[idx];
        std::vector<int32_t> naiveP(N), cleanP(N);
        ph = 0;
        for (size_t i = 0; i < N; i++) {
            ph += inc;
            naiveP[i] = (ph < width) ? hi : lo;
            cleanP[i] = blepPulse(ph, width, lo, hi, halfH, inc, rinc);
        }
        // Sum power of audible folded aliases (harmonics around fs folding below 10 kHz)
        double pAliasNaive = 0, pAliasClean = 0;
        for (int k = kFs - 1; k <= kFs + 1; k++) {
            double fa = fabs(k * f0 - (double)SAMPLE_RATE_HZ);
            if (fa < 50.0 || fa > 10000.0) continue;
            pAliasNaive += tonePower(naiveP, 0, N, fa);
            pAliasClean += tonePower(cleanP, 0, N, fa);
        }
        CHECK(pAliasNaive > 1e10);
        CHECK(pAliasClean < pAliasNaive / 1000.0);
    }
}

static void testPitchSubAndWaveforms() {
    // Full MIDI pitch range: C2 (36), A4 (69), C7 (96), C8 (108), G9 (127)
    for (uint8_t note : {(uint8_t)36, (uint8_t)69, (uint8_t)96, (uint8_t)108, (uint8_t)127}) {
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, 0, 0);   // hold, no sub, saw
        v.noteOn(tables, note, 127);
        std::vector<int32_t> out(8192);
        for (size_t i = 0; i < out.size(); i++) out[i] = v.render(tables);
        const double f0 = 440.0 * pow(2.0, ((int)note - 69) / 12.0);
        const double pFund = tonePower(out, 0, out.size(), f0);
        const double pSub = tonePower(out, 0, out.size(), f0 / 2.0);
        CHECK(pFund > 1e10);
        CHECK(pSub < pFund / 500.0);   // sub is off at P2 = 0
        // True DC offset over an integer number of cycles is near zero
        const size_t cycles = (size_t)lrint(6000.0 * f0 / SAMPLE_RATE_HZ);
        const size_t span = (size_t)lrint((double)cycles * SAMPLE_RATE_HZ / f0);
        CHECK(fabs(mean(out, 0, span)) < 30.0);
    }

    // Sub-oscillator (P2 = max) adds strong octave-down component
    {
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, KNOB_MAX, 0);
        v.noteOn(tables, 69, 127);   // A4 = 440 Hz, sub = 220 Hz
        std::vector<int32_t> out(8192);
        for (size_t i = 0; i < out.size(); i++) out[i] = v.render(tables);
        const double p440 = tonePower(out, 0, out.size(), 440.0);
        const double p220 = tonePower(out, 0, out.size(), 220.0);
        // Sub 220 Hz saw adds its 2nd harmonic (+0.5x) onto main 440 Hz -> p220 / p440 ~ 1 / 2.25 = 0.44
        CHECK(p220 > 1e12 && p220 > 0.35 * p440 && p220 < 0.60 * p440);
    }

    // Loudness match: square wave has same RMS as sawtooth (within 2 %)
    {
        Voice vSaw, vSq;
        vSaw.p = makeParams(tables, KNOB_MAX, 0, 0, false);
        vSq.p = makeParams(tables, KNOB_MAX, 0, 1800, false);   // plain 50 % square
        CHECK(!vSaw.p.pulseWave && vSq.p.pulseWave && vSq.p.pwmDepth == 0);
        vSaw.noteOn(tables, 60, 127);
        vSq.noteOn(tables, 60, 127);
        std::vector<int32_t> sSaw(8192), sSq(8192);
        for (size_t i = 0; i < 8192; i++) {
            sSaw[i] = vSaw.render(tables);
            sSq[i] = vSq.render(tables);
        }
        const double rSaw = rms(sSaw, 0, 8192);
        const double rSq = rms(sSq, 0, 8192);
        CHECK(fabs(rSq / rSaw - 1.0) < 0.02);
        // 50 % square suppresses 2nd harmonic (even harmonic) relative to saw
        const double f0 = 440.0 * pow(2.0, (60 - 69) / 12.0);
        CHECK(tonePower(sSq, 0, 8192, 2 * f0) < tonePower(sSaw, 0, 8192, 2 * f0) / 100.0);
    }

    // PWM (P3 full): duty cycle modulates over a half-cycle of the 1.5 Hz LFO,
    // introducing even harmonics and varying the positive/negative ratio.
    {
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, 0, KNOB_MAX, false);
        CHECK(v.p.pulseWave && v.p.pwmDepth == 256);
        v.noteOn(tables, 69, 127);
        // At t = 0 (phase 0), duty is 50 % (symmetric).
        // After 1 / (2 * 1.5 Hz) = 1/3 s = 16000 samples, LFO is at peak (narrowest pulse ~7.8 %).
        std::vector<int32_t> start(2048), peakMod(2048);
        for (size_t i = 0; i < 2048; i++) start[i] = v.render(tables);
        for (size_t i = 0; i < 14000; i++) v.render(tables);
        for (size_t i = 0; i < 2048; i++) peakMod[i] = v.render(tables);
        // At narrowest pulse, max positive sample is near +OSC_AMP (16384), min negative near -1388
        int32_t maxPos = 0, maxNeg = 0;
        for (int32_t x : peakMod) {
            if (x > maxPos) maxPos = x;
            if (-x > maxNeg) maxNeg = -x;
        }
        CHECK(maxPos > 14000 && maxNeg < 4000);
        // Even harmonic (880 Hz) is strong when pulse is narrow, weak at start
        CHECK(tonePower(peakMod, 0, 2048, 880.0) > 10.0 * tonePower(start, 0, 2048, 880.0));
    }

    // Safety sweep: every note 0..127 with full sub & full PWM stays within Q15 and DAC bounds
    for (uint8_t note = 0; note < 128; note++) {
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, KNOB_MAX, KNOB_MAX, false);
        v.noteOn(tables, note, 127);
        for (int i = 0; i < 1000; i++) {
            const int32_t s = v.render(tables);
            CHECK(s >= -32767 && s <= 32767);
            const uint16_t d = toDac(s);
            CHECK(d >= DAC_MID - DAC_SWING - 1 && d <= DAC_MID + DAC_SWING);
        }
    }
}

static void testEnvelopeGateAndNoteOff() {
    // DAC gate levels: 0 V low, ~+4.7 V high
    CHECK(gateToDac(false) == DAC_MID);
    CHECK(gateToDac(true) == DAC_MID + DAC_SWING);

    // Exponential decay at P1 = 0 (5 ms) and P1 = 2000 (~122 ms) reaches 0
    for (uint16_t decayKnob : {(uint16_t)0, (uint16_t)2000}) {
        Voice v;
        v.p = makeParams(tables, decayKnob, 0, 0);
        v.noteOn(tables, 60, 127);
        const double tauSamples = 16777216.0 / (double)v.p.decayK;
        const size_t oneTau = (size_t)lrint(tauSamples);
        for (size_t i = 0; i < oneTau; i++) v.render(tables);
        const double frac = (double)v.env / (double)ENV_FULL;
        CHECK(fabs(frac - 0.3679) < 0.02);
        // Eventually reaches 0 and clears active
        for (size_t i = 0; i < 20 * SAMPLE_RATE_HZ && v.active; i++) v.render(tables);
        CHECK(!v.active && v.env == 0);
    }

    // Linear velocity scaling
    {
        Voice vFull, vHalf;
        vFull.p = makeParams(tables, KNOB_MAX, 0, 0);
        vHalf.p = makeParams(tables, KNOB_MAX, 0, 0);
        vFull.noteOn(tables, 60, 127);
        vHalf.noteOn(tables, 60, 64);
        CHECK(fabs((double)vHalf.env / (double)vFull.env - 64.0 / 127.0) < 0.002);
    }

    // HOLD mode + MIDI Note-Off behaviour (exact 8bit superwave):
    //   - Note-On sets gate HIGH and starts envelope
    //   - Note-Off for a DIFFERENT note does NOT drop gate
    //   - Note-Off for currentNote drops gate LOW, while envelope keeps holding!
    //   - Lowering P1 (or applying negative CV) out of hold starts decay to 0
    {
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, 0, 0);   // HOLD
        CHECK(!v.gate && !v.active);

        v.noteOn(tables, 60, 127);
        CHECK(v.gate && v.active && v.currentNote == 60);
        for (int i = 0; i < 48000; i++) v.render(tables);   // 1 second held
        CHECK(v.active && v.env == ENV_FULL && v.gate);

        // Wrong note-off: gate stays high, envelope holds
        v.noteOff(58);
        CHECK(v.gate && v.active && v.env == ENV_FULL);

        // Matching note-off: OUT 2 gate goes LOW, envelope STILL holds!
        v.noteOff(60);
        CHECK(!v.gate && v.active && v.env == ENV_FULL);
        for (int i = 0; i < 24000; i++) v.render(tables);
        CHECK(!v.gate && v.active && v.env == ENV_FULL);

        // New note while holding: gate goes HIGH again, pitch updates
        v.noteOn(tables, 72, 100);
        CHECK(v.gate && v.active && v.currentNote == 72);
        CHECK(v.mainInc == tables.noteInc[72]);

        // Leaving HOLD (e.g. turning P1 down or negative CV) lets it decay to 0
        v.p = makeParams(tables, 0, 0, 0);   // 5 ms decay
        for (int i = 0; i < 48000 && v.active; i++) v.render(tables);
        CHECK(!v.active && v.env == 0);
        // Gate stays HIGH until Note-Off for note 72!
        CHECK(v.gate);
        v.noteOff(72);
        CHECK(!v.gate);
    }

    // Note-Off during normal decay does NOT shorten the decay
    {
        Voice vA, vB;
        vA.p = makeParams(tables, 2000, 0, 0);
        vB.p = makeParams(tables, 2000, 0, 0);
        vA.noteOn(tables, 60, 127);
        vB.noteOn(tables, 60, 127);
        vB.noteOff(60);   // immediate note-off on vB only
        CHECK(vA.gate && !vB.gate);
        for (int i = 0; i < 10000; i++) {
            CHECK(vA.render(tables) == vB.render(tables));
        }
        CHECK(vA.env == vB.env);
    }
}

static void testCvOnEnv() {
    // 0 V (and tolerance band) leaves P1 alone
    for (uint16_t k : {(uint16_t)0, (uint16_t)1234, KNOB_MAX}) {
        CHECK(applyCv(k, CV_ZERO) == k);
        CHECK(applyCv(k, CV_ZERO + CV_DEAD) == k && applyCv(k, CV_ZERO - CV_DEAD) == k);
    }
    auto code = [](double volts) { return (uint16_t)lrint(CV_ZERO + 342.9 * volts); };
    // +5 V pushes P1=0 all the way up into HOLD; -5 V pulls P1=KNOB_MAX down to 5 ms
    CHECK(applyCv(0, code(5.0)) >= ENV_HOLD_KNOB);
    CHECK(makeParams(tables, applyCv(0, code(5.0)), 0, 0).decayK == 0);
    CHECK(applyCv(KNOB_MAX, code(-5.0)) <= 8);
    CHECK(makeParams(tables, applyCv(KNOB_MAX, code(-5.0)), 0, 0).decayK > 60000);
    // Bipolar around noon: +1 V lengthens decay, -1 V shortens decay
    const uint32_t kZero = makeParams(tables, applyCv(2048, code(0.0)), 0, 0).decayK;
    const uint32_t kPos = makeParams(tables, applyCv(2048, code(1.0)), 0, 0).decayK;
    const uint32_t kNeg = makeParams(tables, applyCv(2048, code(-1.0)), 0, 0).decayK;
    CHECK(kPos < kZero && kNeg > kZero);
    // Monotonic, clamped, no jump at deadband
    for (uint16_t c = 1; c <= 4095; c++) {
        const int a = applyCv(2048, c - 1), b = applyCv(2048, c);
        CHECK(b >= a && b - a <= 3);
    }
    // KnobFilter fast (CV) vs slow (knobs) and set()
    KnobFilter fast, slow;
    fast.rate = 2;
    fast.update(0);
    slow.update(0);
    uint16_t f = 0, sl = 0;
    for (int i = 0; i < 12; i++) { f = fast.update(4000); sl = slow.update(4000); }
    CHECK(f > 3800 && sl < 2400);
    CHECK(slow.set(1000) == 1000);
}

static void testRecorder() {
    static MotionRecorder r;
    uint16_t live[3] = {100, 2000, 4000}, out[3] = {9, 9, 9};
    CHECK(!r.onClock(live, out) && out[0] == 9);
    CHECK(!r.owns(0) && !r.owns(1) && !r.owns(2) && !r.settling());
    r.press(live);
    CHECK(r.state == MotionRecorder::RECORDING);
    // Record P1 (decay) and P3 (wave/PWM) moving; P2 has <= MOVE_THRESHOLD flicker.
    for (uint16_t t = 0; t < MotionRecorder::LOOP_TICKS; t++) {
        live[0] = t;
        live[1] = (uint16_t)(2000 + (t & 1 ? MotionRecorder::MOVE_THRESHOLD : 0));
        live[2] = (uint16_t)(4000 - t);
        CHECK(r.onClock(live, out) && out[0] == t && out[2] == 4000 - t);
    }
    // P1 and P3 joined the loop; P2 stays live immediately.
    CHECK(r.state == MotionRecorder::PLAYBACK && r.tick == 0 && r.settling());
    CHECK(r.owns(0) && !r.owns(1) && r.owns(2));

    // 1-beat settle guard (24 clocks)
    live[0] = 3000; live[1] = 1234; live[2] = 500;
    for (uint16_t t = 0; t < MotionRecorder::GUARD_TICKS; t++) {
        CHECK(r.settling());
        CHECK(r.onClock(live, out) && out[0] == t && out[1] == 1234 && out[2] == 4000 - t);
    }
    CHECK(!r.settling());

    // Deadband around ref, then offset shift
    live[0] = 3000 + MotionRecorder::MOVE_THRESHOLD;
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS);
    live[0] = 3000 + MotionRecorder::MOVE_THRESHOLD + 1;
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS + 1 + MotionRecorder::MOVE_THRESHOLD + 1);

    // Overdub previously unrecorded P2 while holding MODE
    r.onStart();
    CHECK(r.tick == 0);
    r.press(live);
    live[1] = 3500;
    for (uint16_t t = 0; t < 40; t++) {
        r.onClock(live, out);
        CHECK(out[1] == 3500);
    }
    CHECK(r.overdubbing() && r.owns(1));
    r.release(live);
    CHECK(r.state == MotionRecorder::PLAYBACK && !r.overdubbing() && r.owns(1));
    // Outside overdubbed span P2 replays pre-hold 1234
    r.onClock(live, out);   // tick 40
    CHECK(out[1] == 1234);

    // Click returns to LIVE
    r.press(live);
    r.release(live);
    CHECK(r.state == MotionRecorder::LIVE && !r.owns(0) && !r.owns(1) && !r.owns(2));
}

static void testMidi() {
    MidiParser m;
    auto feed = [&](std::initializer_list<uint8_t> bytes) {
        MidiParser::Event last = {MidiParser::NONE, 0, 0};
        for (uint8_t b : bytes) last = m.feed(b);
        return last;
    };
    MidiParser::Event e = feed({0x90, 72, 100});
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 72 && e.data2 == 100);
    e = feed({84, 64});                                      // running status, high note
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 84 && e.data2 == 64);
    e = feed({84, 0});                                       // velocity 0 = note-off
    CHECK(e.kind == MidiParser::NOTE_OFF && e.data1 == 84);
    CHECK(m.feed(0x90).kind == MidiParser::NONE);
    CHECK(m.feed(60).kind == MidiParser::NONE);
    CHECK(m.feed(0xF8).kind == MidiParser::CLOCK);           // interleaved clock
    e = m.feed(127);
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 60 && e.data2 == 127);
    CHECK(m.feed(0xFA).kind == MidiParser::START);
    CHECK(feed({0x80, 60, 0}).kind == MidiParser::NOTE_OFF);
    CHECK(feed({0xF0, 1, 2, 3, 0xF7, 5, 6}).kind == MidiParser::NONE);
}

static void writeWav(const std::string &path, const std::vector<int16_t> &pcm) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { std::printf("cannot write %s\n", path.c_str()); failures++; return; }
    const uint32_t bytes = (uint32_t)pcm.size() * 2, rate = SAMPLE_RATE_HZ;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}

static void append(std::vector<int16_t> &pcm, Voice &v, uint32_t samples) {
    for (uint32_t i = 0; i < samples; i++) {
        const int32_t code = (int32_t)toDac(v.render(tables)) - DAC_MID;
        pcm.push_back((int16_t)(code * 32767 / DAC_SWING));
    }
}

static void writePreviews(const std::string &dir) {
    // 1) Saw + sub arpeggio climbing well past 8bit's note 65 limit (C2 .. C7)
    {
        std::vector<int16_t> pcm;
        Voice v;
        v.p = makeParams(tables, 2400, 2600, 0);
        for (uint8_t note : {(uint8_t)36, (uint8_t)48, (uint8_t)60, (uint8_t)67, (uint8_t)72,
                             (uint8_t)79, (uint8_t)84, (uint8_t)91, (uint8_t)96}) {
            v.noteOn(tables, note, 127);
            append(pcm, v, SAMPLE_RATE_HZ / 3);
        }
        writeWav(dir + "/saw-high-octaves.wav", pcm);
    }
    // 2) Square + PWM sweep held on A3 (note 57)
    {
        std::vector<int16_t> pcm;
        Voice v;
        v.p = makeParams(tables, KNOB_MAX, 2048, KNOB_MAX);
        v.noteOn(tables, 57, 127);
        append(pcm, v, 3 * SAMPLE_RATE_HZ);
        writeWav(dir + "/pwm-hold.wav", pcm);
    }
    // 3) P3 sweep: saw -> square -> PWM
    {
        std::vector<int16_t> pcm;
        Voice v;
        v.noteOn(tables, 48, 127);
        bool prevPulse = false;
        for (int step = 0; step <= 16; step++) {
            const uint16_t wave = (uint16_t)(step * KNOB_MAX / 16);
            v.p = makeParams(tables, KNOB_MAX, 2048, wave, prevPulse);
            prevPulse = v.p.pulseWave;
            append(pcm, v, SAMPLE_RATE_HZ / 4);
        }
        writeWav(dir + "/sweep-wave.wav", pcm);
    }
    std::printf("preview WAVs in %s\n", dir.c_str());
}

int main(int argc, char **argv) {
    tables.fill();
    testTables();
    testParams();
    testPolyBlepAntiAliasing();
    testPitchSubAndWaveforms();
    testEnvelopeGateAndNoteOff();
    testCvOnEnv();
    testRecorder();
    testMidi();
    if (argc > 1) writePreviews(argv[1]);
    std::printf(failures ? "%d failure(s)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
