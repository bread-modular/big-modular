// Host tests for src/clapsnare_logic.h. With a directory argument it also
// writes preview WAVs there (the DAC codes of a few knob settings), see
// ../test.sh.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "clapsnare_logic.h"

using namespace clapsnare;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static Tables tables;

// One hit at the given knobs: the Q15 samples until the voice goes idle
// (gate held, or released after `gateSamples`).
static std::vector<int32_t> hit(uint16_t morph, uint16_t tone, uint16_t filter, uint8_t velocity,
                                uint32_t seed = 0x2F6E2B1Du, Voice *keep = nullptr,
                                uint32_t gateSamples = UINT32_MAX) {
    Voice v;
    v.noise = seed;
    v.p = makeParams(tables, morph, tone, filter);
    v.trigger(velocity);
    std::vector<int32_t> out;
    while (v.active && out.size() < 20 * SAMPLE_RATE_HZ) {
        if (out.size() == gateSamples) v.release();
        out.push_back(v.render(tables.sine));
    }
    if (keep) *keep = v;
    return out;
}

static int32_t peak(const std::vector<int32_t> &s, size_t from = 0, size_t to = SIZE_MAX) {
    int32_t m = 0;
    for (size_t i = from; i < s.size() && i < to; i++) m = std::abs(s[i]) > m ? std::abs(s[i]) : m;
    return m;
}

static double rms(const std::vector<int32_t> &s, size_t from, size_t to) {
    double sum = 0;
    size_t n = 0;
    for (size_t i = from; i < s.size() && i < to; i++, n++) sum += (double)s[i] * s[i];
    return n ? sqrt(sum / n) : 0;
}

// Power at one frequency over a window (Goertzel).
static double tonePower(const std::vector<int32_t> &s, size_t from, size_t to, double hz) {
    const double c = 2 * cos(6.283185307 * hz / SAMPLE_RATE_HZ);
    double s1 = 0, s2 = 0;
    for (size_t i = from; i < s.size() && i < to; i++) {
        const double s0 = s[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}

// Zero crossings per second over a window: the pitch of a clean tone.
static double zeroCrossRate(const std::vector<int32_t> &s, size_t from, size_t to) {
    size_t n = 0;
    for (size_t i = from + 1; i < s.size() && i < to; i++) n += (s[i - 1] < 0) != (s[i] < 0);
    return (double)n * SAMPLE_RATE_HZ / (double)(to - from);
}

static void testTables() {
    CHECK(tables.sine[0] == 0 && tables.sine[SINE_SIZE / 4] == 32767 && tables.sine[3 * SINE_SIZE / 4] == -32767);
    CHECK(tables.ratio(0) == 65536);
    CHECK(tables.ratio(65536) == 131072);
    CHECK(std::abs((int32_t)tables.ratio(32768) - 92682) < 8);          // sqrt(2)
    CHECK(tables.knobRatio(0, 3 * 65536) == 65536);
    CHECK(std::abs((int32_t)tables.knobRatio(KNOB_MAX, 3 * 65536) - 8 * 65536) < 64);
    CHECK(tables.knobRatio(9999, 65536) == tables.knobRatio(KNOB_MAX, 65536));
    for (uint16_t k = 1; k <= KNOB_MAX; k++) CHECK(tables.knobRatio(k, 4 * 65536) >= tables.knobRatio(k - 1, 4 * 65536));
}

static void testParams() {
    // MORPH: pure clap at the bottom, pure snare at the top, both in the middle
    Params lo = makeParams(tables, 0, 2048, 2048);
    Params mid = makeParams(tables, 2048, 2048, 2048);
    Params hi = makeParams(tables, KNOB_MAX, 2048, 2048);
    CHECK(lo.clapGain == 256 && lo.snareGain == 0);
    CHECK(hi.clapGain == 0 && hi.snareGain == 256);
    CHECK(mid.clapGain > 180 && mid.clapGain < 256 && std::abs(mid.clapGain - mid.snareGain) <= 2);
    CHECK(makeParams(tables, MORPH_DEAD, 0, 0).snareGain == 0);
    CHECK(makeParams(tables, KNOB_MAX - MORPH_DEAD, 0, 0).clapGain == 0);
    for (uint16_t k = 1; k <= KNOB_MAX; k++) {
        Params a = makeParams(tables, k - 1, 0, 0), b = makeParams(tables, k, 0, 0);
        CHECK(b.clapGain <= a.clapGain + 1 && b.snareGain + 1 >= a.snareGain);   // no jumps back
        CHECK(std::abs(b.clapGain - a.clapGain) <= 2 && std::abs(b.snareGain - a.snareGain) <= 2);
    }

    // TONE: clap band 650 Hz .. 2.43 kHz, snare 135 .. 300 Hz
    const double fClapLo = makeParams(tables, 0, 0, 0).clapF / 32768.0 * 48000 / 6.2831853;
    const double fClapHi = makeParams(tables, 0, KNOB_MAX, 0).clapF / 32768.0 * 48000 / 6.2831853;
    CHECK(fabs(fClapLo - 650) < 2 && fabs(fClapHi - 2426) < 10);
    const double hzLo = makeParams(tables, 0, 0, 0).bodyInc * 48000.0 / 4294967296.0;
    const double hzHi = makeParams(tables, 0, KNOB_MAX, 0).bodyInc * 48000.0 / 4294967296.0;
    CHECK(fabs(hzLo - 135) < 0.5 && fabs(hzHi - 300) < 1.5);

    // FILTER: bypassed <= FILTER_DEAD, 16 kHz -> 350 Hz and gain 1 -> 0,
    // muted >= KNOB_MAX - FILTER_DEAD
    auto filterHz = [](const Params &p) { return atan(p.filterG / 32768.0) * SAMPLE_RATE_HZ / 3.14159265; };
    for (uint16_t f = 0; f <= FILTER_DEAD; f++) {
        Params pf = makeParams(tables, 0, 2048, f);
        CHECK(!pf.filterOn && pf.filterGain == 32768);
    }
    Params f1 = makeParams(tables, 0, 2048, FILTER_DEAD + 1);
    Params fMid = makeParams(tables, 0, 2048, KNOB_MAX / 2);
    Params fMax = makeParams(tables, 0, 2048, KNOB_MAX);
    CHECK(f1.filterOn && fabs(filterHz(f1) - 16000) < 60 && f1.filterGain >= 32700);
    CHECK(fabs(filterHz(fMid) - sqrt(16000.0 * 350.0)) < 40);
    CHECK(fabs(fMid.filterGain / 32768.0 - cos(1.57079633 * 0.125)) < 0.01);
    CHECK(fMax.filterOn && fabs(filterHz(fMax) - 350) < 3 && fMax.filterGain == 0);
    for (uint16_t f = KNOB_MAX - FILTER_DEAD; f <= KNOB_MAX; f++) {
        CHECK(makeParams(tables, 0, 2048, f).filterGain == 0);
    }
    for (uint16_t f = FILTER_DEAD + 2; f <= KNOB_MAX; f++) {
        Params a = makeParams(tables, 0, 2048, f - 1), b = makeParams(tables, 0, 2048, f);
        CHECK(b.filterG <= a.filterG && b.filterGain <= a.filterGain);
    }
}

static void testEnvelope() {
    // decayStep follows exp(-t / tau) and reaches zero
    uint32_t env = ENV_FULL;
    const uint32_t k = decayK(50.0f);
    for (int i = 0; i < 2400; i++) env = decayStep(env, k);                 // one tau
    CHECK(fabs((double)env / ENV_FULL - 0.3679) < 0.01);
    for (int i = 0; i < 48000 && env; i++) env = decayStep(env, k);
    CHECK(env == 0);

    // soft clipper: odd, monotonic, x1.5 for small signals, +-32767 at the rails
    CHECK(softClip(0) == 0 && softClip(32767) >= 32764 && softClip(1000000) == softClip(32767));
    CHECK(softClip(-12345) == -softClip(12345));
    CHECK(abs(softClip(1000) - 1500) <= 2);
    for (int32_t x = -40000; x < 40000; x += 7) CHECK(softClip(x + 7) >= softClip(x));
    CHECK(toDac(0) == DAC_MID && toDac(32767) <= DAC_MID + DAC_SWING && toDac(-32767) >= DAC_MID - DAC_SWING - 1);
}

static void testClap() {
    Voice v;
    std::vector<int32_t> s = hit(0, 2048, 0, 127, 0x2F6E2B1Du, &v);
    CHECK(!v.active && v.render(tables.sine) == 0);

    // Four hits: each one is louder than the gap before it (both held and tapped).
    const size_t SP = CLAP_SPACING;
    for (uint32_t gate : {UINT32_MAX, (uint32_t)0}) {
        std::vector<int32_t> g = hit(0, 2048, 0, 127, 0x2F6E2B1Du, nullptr, gate);
        for (int h = 1; h <= 3; h++) {
            const double before = rms(g, h * SP - 120, h * SP);
            const double after = rms(g, h * SP + 24, h * SP + 144);
            CHECK(after > 2.0 * before);
        }
    }
    // The tail outlasts the bursts and has decayed by 3 tau (gate held).
    const size_t tau = (size_t)(16777216.0 / CLAP_TAIL_K);
    CHECK(rms(s, 3 * SP + tau, 3 * SP + tau + 480) < 0.6 * rms(s, 3 * SP + 24, 3 * SP + 504));
    CHECK(rms(s, 3 * SP + 4 * tau, 3 * SP + 4 * tau + 480) < 0.05 * rms(s, 3 * SP + 24, 3 * SP + 504));

    // MIDI gate length controls sustain: tapped < medium gate < held
    const size_t tapped = hit(0, 2048, 0, 127, 0x2F6E2B1Du, nullptr, 0).size();
    const size_t med = hit(0, 2048, 0, 127, 0x2F6E2B1Du, nullptr, 9600).size();      // 200 ms gate
    const size_t held = s.size();
    CHECK(held > 5 * tapped);
    CHECK(med > tapped + 4800 && med < held - 24000);

    // TONE sets the brightness ...
    std::vector<int32_t> dark = hit(0, 0, 0, 127), bright = hit(0, KNOB_MAX, 0, 127);
    auto bandRatio = [&](const std::vector<int32_t> &x) {     // 2.4 kHz band over 650 Hz band
        double hi = 0, lo = 0;
        for (double d = -100; d <= 100; d += 20) {
            hi += tonePower(x, 3 * SP, 3 * SP + 9600, 2400 + d);
            lo += tonePower(x, 3 * SP, 3 * SP + 9600, 650 + d);
        }
        return hi / lo;
    };
    CHECK(bandRatio(dark) < 0.5 && bandRatio(bright) > 4.0);
    // ... at about the same loudness
    const double ld = rms(dark, 3 * SP, 3 * SP + 9600), lb = rms(bright, 3 * SP, 3 * SP + 9600);
    CHECK(lb / ld > 0.7 && lb / ld < 1.4);
}

static void testSnare() {
    Voice v;
    std::vector<int32_t> s = hit(KNOB_MAX, 2048, 0, 127, 0x2F6E2B1Du, &v);
    CHECK(!v.active);

    // TONE tunes the body: count the cycles of a noise-free voice
    for (uint16_t tone : {(uint16_t)0, (uint16_t)KNOB_MAX}) {
        Voice b;
        b.p = makeParams(tables, KNOB_MAX, tone, 0);
        b.trigger(127);
        b.noiseEnv = b.snapEnv = 0;            // body only
        b.body2Env = 0;
        std::vector<int32_t> o;
        for (int i = 0; i < 9600; i++) o.push_back(b.render(tables.sine));
        const double hz = zeroCrossRate(o, 4800, 9600) / 2;   // after the pitch drop
        CHECK(fabs(hz - (tone ? 300.0 : 135.0)) < 6.0);
        // pitch drop: over the first 10 ms the phase runs 1 + 0.6 (1 - 1/e) = 1.38 x ahead
        Voice d;
        d.p = b.p;
        d.trigger(127);
        uint64_t advance = 0;
        for (int i = 0; i < 480; i++) {
            const uint32_t before = d.phase1;
            d.render(tables.sine);
            advance += (uint32_t)(d.phase1 - before);
        }
        CHECK(fabs((double)advance / (480.0 * d.p.bodyInc) - 1.379) < 0.02);
    }
    // MIDI gate length controls snare sustain: tapped < medium gate < held
    const size_t tapped = hit(KNOB_MAX, 2048, 0, 127, 0x2F6E2B1Du, nullptr, 0).size();
    const size_t med = hit(KNOB_MAX, 2048, 0, 127, 0x2F6E2B1Du, nullptr, 9600).size();
    CHECK(s.size() > 5 * tapped);
    CHECK(med > tapped + 4800 && med < s.size() - 24000);
}

static void testFilter() {
    // Fully left (<= FILTER_DEAD) = bypassed, sample-for-sample identical
    for (uint16_t f : {(uint16_t)0, FILTER_DEAD}) {
        Voice a, b;
        a.p = makeParams(tables, 2048, 2048, f);
        b.p = makeParams(tables, 2048, 2048, 0);
        b.p.filterOn = false;
        a.trigger(127);
        b.trigger(127);
        bool same = true;
        while (a.active || b.active) same &= a.render(tables.sine) == b.render(tables.sine);
        CHECK(same);
    }

    // Sine-wave response (filterGain forced to unity):
    // - before 12 o'clock: resonant peak at fc (around x = 1/3 -> Q = 3.5)
    // - at/above 12 o'clock: flat Butterworth (Q = 0.7071, -3 dB at fc, 12 dB/oct above)
    auto sineGain = [](const Params &p, double hz) {
        Voice v;
        v.p = p;
        v.p.filterGain = 32768;
        double in = 0, out = 0;
        for (uint32_t n = 0; n < 24000; n++) {
            const int32_t x = (int32_t)lrint(4000 * sin(6.283185307 * hz * n / SAMPLE_RATE_HZ));
            const int32_t y = v.filterSample(x);
            if (n < 12000) continue;
            in += (double)x * x;
            out += (double)y * y;
        }
        return sqrt(out / in);
    };
    // Resonant peak in the first half (~10:30, x = 1/3)
    const uint16_t fRes = (uint16_t)(FILTER_DEAD + (KNOB_MAX - 2 * FILTER_DEAD) / 3);
    {
        const Params p = makeParams(tables, 0, 2048, fRes);
        const double fc = atan(p.filterG / 32768.0) * SAMPLE_RATE_HZ / 3.14159265;
        CHECK(fabs(sineGain(p, fc / 8) - 1.0) < 0.03);
        CHECK(fabs(sineGain(p, fc) - FILTER_Q_HI) < 0.15);
    }
    // Flat Butterworth at and above 12 o'clock (no resonance)
    for (uint16_t f : {(uint16_t)(KNOB_MAX / 2), (uint16_t)2600, (uint16_t)3400}) {
        const Params p = makeParams(tables, 0, 2048, f);
        const double fc = atan(p.filterG / 32768.0) * SAMPLE_RATE_HZ / 3.14159265;
        CHECK(fabs(sineGain(p, fc / 8) - 1.0) < 0.03);
        CHECK(fabs(sineGain(p, fc) - 0.7071) < 0.03);
        if (fc < 1500) CHECK(fabs(sineGain(p, 4 * fc) * 16.0 - 1.0) < 0.15);
    }

    // Past 12 o'clock: monotonically drops in level to silence at KNOB_MAX,
    // staying clearly audible past 1-2 o'clock and only getting quiet near the end
    const uint16_t steps[] = {2048, 2450, 2850, 3250, 3650, 3900, KNOB_MAX};
    for (uint16_t morph : {(uint16_t)0, (uint16_t)2048, KNOB_MAX}) {
        for (uint16_t tone : {(uint16_t)0, KNOB_MAX}) {
            const double dryRms = rms(hit(morph, tone, 0, 127), 0, 9600);
            double prevRms = 1e9;
            for (uint16_t f : steps) {
                std::vector<int32_t> s = hit(morph, tone, f, 127);
                const double r = rms(s, 0, 9600);
                CHECK(r < prevRms);
                prevRms = r;
            }
            // Still clearly audible at 2 o'clock (~70%), even on bright clap (> -18 dB)
            CHECK(rms(hit(morph, tone, 2850, 127), 0, 9600) > 0.12 * dryRms);
            CHECK(peak(hit(morph, tone, KNOB_MAX, 127)) == 0);
            CHECK(peak(hit(morph, tone, KNOB_MAX - FILTER_DEAD, 127)) == 0);
        }
    }

    // High-frequency share drops when filtering (clap bright: 2.4 kHz vs 400 Hz)
    auto hiRatio = [](const std::vector<int32_t> &x) {
        double hi = 0, lo = 0;
        for (double d = -100; d <= 100; d += 25) {
            hi += tonePower(x, 3 * CLAP_SPACING, 3 * CLAP_SPACING + 9600, 2400 + d);
            lo += tonePower(x, 3 * CLAP_SPACING, 3 * CLAP_SPACING + 9600, 400 + d);
        }
        return hi / (lo + 1.0);
    };
    CHECK(hiRatio(hit(0, KNOB_MAX, 3000, 127)) < 0.25 * hiRatio(hit(0, KNOB_MAX, 0, 127)));
}

static void testLevels() {
    // Every corner of the knobs: output inside Q15, filters far from their
    // 32-bit limits, the voice ends, and unfiltered full hits are loud enough.
    for (uint16_t morph : {(uint16_t)0, (uint16_t)1024, (uint16_t)2048, (uint16_t)3072, (uint16_t)KNOB_MAX}) {
        for (uint16_t tone : {(uint16_t)0, (uint16_t)2048, (uint16_t)KNOB_MAX}) {
            for (uint16_t filter : {(uint16_t)0, (uint16_t)1365, (uint16_t)2048, (uint16_t)KNOB_MAX}) {
                int32_t worst = 0, quietest = 32767, bandMax = 0, filtMax = 0;
                size_t longest = 0;
                for (uint32_t seed = 1; seed <= 24; seed++) {
                    Voice v;
                    v.noise = seed * 0x9E3779B9u;
                    v.p = makeParams(tables, morph, tone, filter);
                    v.trigger(127);
                    int32_t pk = 0;
                    size_t n = 0;
                    while (v.active && n < 20 * SAMPLE_RATE_HZ) {
                        int32_t s = v.render(tables.sine);
                        n++;
                        if (abs(s) > pk) pk = abs(s);
                        if (abs(v.cBand) > bandMax) bandMax = abs(v.cBand);
                        if (abs(v.sBand) > bandMax) bandMax = abs(v.sBand);
                        if (abs(v.cLow) > bandMax) bandMax = abs(v.cLow);
                        if (abs(v.sLow) > bandMax) bandMax = abs(v.sLow);
                        if (abs(v.fS1) > filtMax) filtMax = abs(v.fS1);
                        if (abs(v.fS2) > filtMax) filtMax = abs(v.fS2);
                    }
                    if (pk > worst) worst = pk;
                    if (pk < quietest) quietest = pk;
                    if (n > longest) longest = n;
                }
                CHECK(worst <= 32767);
                if (filter == 0) CHECK(quietest > 22000);       // > -3.5 dBFS at full velocity, unfiltered
                if (filter == KNOB_MAX) CHECK(worst == 0);      // fully right = silent
                CHECK(bandMax < 60000);                         // x coefficient stays inside int32
                CHECK(filtMax < (1 << 24));                     // far below 2^29 mulQ15 limit
                CHECK(longest < 6 * SAMPLE_RATE_HZ);
            }
        }
    }
    // Velocity scales the level; a soft hit is not driven into the clipper.
    CHECK(peak(hit(2048, 2048, 0, 32)) < peak(hit(2048, 2048, 0, 127)) / 2);
    CHECK(peak(hit(2048, 2048, 0, 1)) < 600);
    // Retrigger while sounding restarts the hit and re-opens the gate.
    Voice v;
    v.p = makeParams(tables, 0, 2048, 0);
    v.trigger(127);
    v.release();
    for (int i = 0; i < 3000; i++) v.render(tables.sine);
    v.trigger(100);
    CHECK(v.active && v.gate && v.clapCount == 0 && v.burstEnv == ENV_FULL && v.tailEnv == 0);
}

static void testCv() {
    // 0 V (and the tolerance band around it) leaves the knob alone
    for (uint16_t k : {(uint16_t)0, (uint16_t)1234, KNOB_MAX}) {
        CHECK(applyCv(k, CV_ZERO) == k);
        CHECK(applyCv(k, CV_ZERO + CV_DEAD) == k && applyCv(k, CV_ZERO - CV_DEAD) == k);
    }
    // 342.9 ADC codes per volt: +5 V from the bottom = the top, -5 V back down
    auto code = [](double volts) { return (uint16_t)lrint(CV_ZERO + 342.9 * volts); };
    CHECK(applyCv(0, code(5.0)) >= KNOB_MAX - 8);
    CHECK(applyCv(KNOB_MAX, code(-5.0)) <= 8);
    CHECK(abs((int)applyCv(2048, code(2.5)) - KNOB_MAX) < 80);
    CHECK(abs((int)applyCv(2048, code(1.0)) - (2048 + 819)) < 80);
    CHECK(abs((int)applyCv(2048, code(-1.0)) - (2048 - 819)) < 80);
    // Clamped at the ends, the whole ADC range
    CHECK(applyCv(3000, 4095) == KNOB_MAX && applyCv(1000, 0) == 0);
    // No jump at the dead band, never backwards
    for (uint16_t c = 1; c <= 4095; c++) {
        const int a = applyCv(2048, c - 1), b = applyCv(2048, c);
        CHECK(b >= a && b - a <= 3);
    }
    // The fast CV filter settles in a few scans, the knob one is slower
    KnobFilter fast, slow;
    fast.rate = 2;
    fast.update(0);
    slow.update(0);
    uint16_t f = 0, sl = 0;
    for (int i = 0; i < 12; i++) { f = fast.update(4000); sl = slow.update(4000); }
    CHECK(f > 3800 && sl < 2400);
    for (int i = 0; i < 200; i++) f = fast.update(4000);
    CHECK(f >= 3999);
    // set() jumps (the first read after the scan was off), then it glides again
    CHECK(slow.set(1000) == 1000);
    sl = slow.update(3000);
    CHECK(sl > 1000 && sl < 1300);
}

static void testRecorder() {
    static MotionRecorder r;
    uint16_t live[3] = {100, 2000, 4000}, out[3] = {9, 9, 9};
    CHECK(!r.onClock(live, out) && out[0] == 9);             // LIVE: nothing
    CHECK(!r.owns(0) && !r.owns(1) && !r.owns(2) && !r.settling());
    r.press(live);
    CHECK(r.state == MotionRecorder::RECORDING);
    // P1 moves (0..383), P2 has noise flicker <= MOVE_THRESHOLD, P3 is constant.
    for (uint16_t t = 0; t < MotionRecorder::LOOP_TICKS; t++) {
        live[0] = t;
        live[1] = (uint16_t)(2000 + (t & 1 ? MotionRecorder::MOVE_THRESHOLD : 0));
        live[2] = 4000;
        CHECK(r.onClock(live, out) && out[0] == t && out[2] == 4000);   // hears the knobs
    }
    // Only P1 actually moved: P1 is owned by the loop, P2 and P3 stay live immediately.
    CHECK(r.state == MotionRecorder::PLAYBACK && r.tick == 0 && r.settling());
    CHECK(r.owns(0) && !r.owns(1) && !r.owns(2));

    // 1-beat settle guard (24 clocks): recorded P1 ignores live moves, untouched P2/P3 stay live.
    live[0] = 3000; live[1] = 1234; live[2] = 567;
    for (uint16_t t = 0; t < MotionRecorder::GUARD_TICKS; t++) {
        CHECK(r.settling());
        CHECK(r.onClock(live, out) && out[0] == t && out[1] == 1234 && out[2] == 567);
    }
    CHECK(!r.settling());

    // Post-guard deadband: wobbles <= MOVE_THRESHOLD around ref (3000) keep offset at 0.
    live[0] = 3000 + MotionRecorder::MOVE_THRESHOLD;
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS);
    live[0] = 3000 - MotionRecorder::MOVE_THRESHOLD;
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS + 1);

    // Moving past the deadband latches offset mode and shifts the whole curve, clamped.
    live[0] = 3000 + MotionRecorder::MOVE_THRESHOLD + 1;
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS + 2 + MotionRecorder::MOVE_THRESHOLD + 1);
    live[0] = 3010;                                          // small offset now applies
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS + 3 + 10);
    live[0] = 0;                                             // clamps at 0
    CHECK(r.onClock(live, out) && out[0] == 0);
    live[0] = KNOB_MAX;                                      // delta +1095 on tick 29 -> 1124; check high clamp too
    CHECK(r.onClock(live, out) && out[0] == MotionRecorder::GUARD_TICKS + 5 + (KNOB_MAX - 3000));
    live[1] = 3333; live[2] = 1111;
    CHECK(r.onClock(live, out) && out[1] == 3333 && out[2] == 1111);

    r.onStart();
    CHECK(r.tick == 0);
    r.press(live);                                           // a click: LIVE on the release
    CHECK(r.state == MotionRecorder::PLAYBACK);
    r.release(live);
    CHECK(r.state == MotionRecorder::LIVE && !r.owns(0) && !r.onClock(live, out));

    // A press while recording discards the take.
    r.press(live);
    r.onClock(live, out);
    r.press(live);
    CHECK(r.state == MotionRecorder::LIVE && !r.owns(0));
    r.onStart();                                             // no effect in LIVE
    CHECK(!r.onClock(live, out));

    // A take where nothing moves still enters PLAYBACK with all lanes live (ready to overdub).
    live[0] = 500; live[1] = 1500; live[2] = 2500;
    r.press(live);
    for (uint16_t t = 0; t < MotionRecorder::LOOP_TICKS; t++) r.onClock(live, out);
    CHECK(r.state == MotionRecorder::PLAYBACK && !r.owns(0) && !r.owns(1) && !r.owns(2));
    r.press(live);
    r.release(live);
    CHECK(r.state == MotionRecorder::LIVE);
}

static void testOverdub() {
    static MotionRecorder r;
    uint16_t live[3] = {1000, 2000, 3000}, out[3];
    // Record P1 and P3 moving; leave P2 untouched (unrecorded).
    r.press(live);
    for (uint16_t t = 0; t < MotionRecorder::LOOP_TICKS; t++) {
        live[0] = (uint16_t)(1000 + t);
        live[1] = 2000;
        live[2] = (uint16_t)(3000 - t);
        r.onClock(live, out);
    }
    CHECK(r.owns(0) && !r.owns(1) && r.owns(2));
    live[0] = 1000; live[1] = 2000; live[2] = 3000;
    for (uint16_t t = 0; t < MotionRecorder::GUARD_TICKS; t++) r.onClock(live, out);

    // Hold: wobble inside MOVE_THRESHOLD doesn't trigger overdub.
    r.press(live);
    live[0] = 1000 + MotionRecorder::MOVE_THRESHOLD;
    live[1] = 2000 + MotionRecorder::MOVE_THRESHOLD;
    r.onClock(live, out);                                    // tick 24
    CHECK(!r.overdubbing() && !r.owns(1) && out[0] == 1024 && out[1] == 2000 + MotionRecorder::MOVE_THRESHOLD);
    live[0] = 1000; live[1] = 2000;
    for (uint16_t t = 25; t < 34; t++) r.onClock(live, out);

    // Overdub previously UNRECORDED P2: ticks 34..133 written as 500, rest back-filled with pre-hold 2000.
    live[1] = 500;
    for (uint16_t t = 34; t < 134; t++) {
        r.onClock(live, out);
        CHECK(out[0] == 1000 + t && out[1] == 500 && out[2] == 3000 - t);
    }
    CHECK(r.overdubbing() && r.owns(1));
    r.release(live);
    CHECK(r.state == MotionRecorder::PLAYBACK && !r.overdubbing() && r.owns(1));

    // Released at 500 = new ref: outside overdubbed span replays pre-hold 2000, inside replays 500.
    for (uint16_t t = 134; t < MotionRecorder::LOOP_TICKS; t++) {
        r.onClock(live, out);
        CHECK(out[1] == 2000);
    }
    for (uint16_t t = 0; t < MotionRecorder::LOOP_TICKS; t++) {
        r.onClock(live, out);
        CHECK(out[0] == 1000 + t && out[1] == (t >= 34 && t < 134 ? 500 : 2000) && out[2] == 3000 - t);
    }

    // Post-overdub deadband holds for <= MOVE_THRESHOLD, then offset applies.
    live[1] = 500 + MotionRecorder::MOVE_THRESHOLD;
    r.onClock(live, out);                                    // tick 0
    CHECK(out[1] == 2000);
    live[1] = 600;                                           // +100 past deadband
    for (uint16_t t = 1; t < 40; t++) r.onClock(live, out);
    CHECK(out[1] == 600);                                    // tick 39: 500 + 100

    // Overdub already-recorded P1 on ticks 0..49 with 400.
    r.onStart();
    r.press(live);
    live[0] = 400;
    for (uint16_t t = 0; t < 50; t++) {
        r.onClock(live, out);
        CHECK(out[0] == 400);
    }
    CHECK(r.overdubbing());
    r.release(live);
    CHECK(r.state == MotionRecorder::PLAYBACK && !r.overdubbing());
    r.onClock(live, out);                                    // tick 50: untouched curve, 0 offset
    CHECK(out[0] == 1050);
    live[0] = 400 + MotionRecorder::MOVE_THRESHOLD;          // deadband holds after overdub release
    r.onClock(live, out);                                    // tick 51
    CHECK(out[0] == 1051);
    live[0] = 500;                                           // +100 offset
    r.onClock(live, out);                                    // tick 52
    CHECK(out[0] == 1152);

    // Click with wobble inside MOVE_THRESHOLD exits to LIVE cleanly.
    r.press(live);
    live[0] = 500 + MotionRecorder::MOVE_THRESHOLD;
    r.onClock(live, out);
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
    MidiParser::Event e = feed({0x99, 38, 100});
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 38 && e.data2 == 100);
    e = feed({40, 64});                                      // running status
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 40 && e.data2 == 64);
    e = feed({40, 0});                                       // velocity 0 = note-off
    CHECK(e.kind == MidiParser::NOTE_OFF);
    CHECK(m.feed(0x90).kind == MidiParser::NONE);
    CHECK(m.feed(60).kind == MidiParser::NONE);
    CHECK(m.feed(0xF8).kind == MidiParser::CLOCK);           // clock inside a message
    e = m.feed(127);
    CHECK(e.kind == MidiParser::NOTE_ON && e.data1 == 60 && e.data2 == 127);
    CHECK(m.feed(0xFA).kind == MidiParser::START);
    CHECK(feed({0x80, 60, 0}).kind == MidiParser::NOTE_OFF);
    CHECK(feed({0xF0, 1, 2, 3, 0xF7, 5, 6}).kind == MidiParser::NONE);   // SysEx cancels running status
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

// What the DAC plays (12-bit codes around mid-scale, scaled to 16 bit).
static void append(std::vector<int16_t> &pcm, Voice &v, uint32_t samples, uint32_t gate = UINT32_MAX) {
    for (uint32_t i = 0; i < samples; i++) {
        if (i == gate) v.release();
        const int32_t code = (int32_t)toDac(v.render(tables.sine)) - DAC_MID;
        pcm.push_back((int16_t)(code * 32767 / DAC_SWING));
    }
}

static void writePreviews(const std::string &dir) {
    struct Preset { const char *name; uint16_t morph, tone, filter; uint32_t gateMs; };
    const Preset presets[] = {
        {"clap-dark-short", 0, 600, 0, 30},      {"clap-mid", 0, 2048, 0, 150},
        {"clap-bright-long", 0, 3600, 0, 600},   {"clap-filtered", 0, 2048, 2200, 200},
        {"layer-mid", 2048, 2048, 0, 150},       {"snare-low-long", KNOB_MAX, 500, 0, 500},
        {"snare-mid", KNOB_MAX, 2048, 0, 150},   {"snare-high-tight", KNOB_MAX, 3600, 0, 20},
        {"snare-filtered", KNOB_MAX, 2048, 2400, 200},
    };
    const uint32_t beat = SAMPLE_RATE_HZ * 60 / 126;     // 126 BPM
    for (const Preset &p : presets) {
        Voice v;
        v.p = makeParams(tables, p.morph, p.tone, p.filter);
        std::vector<int16_t> pcm;
        for (uint8_t vel : {(uint8_t)127, (uint8_t)127, (uint8_t)90, (uint8_t)127}) {
            v.trigger(vel);
            append(pcm, v, 2 * beat, p.gateMs * (SAMPLE_RATE_HZ / 1000));   // on 2 and 4
        }
        writeWav(dir + "/" + p.name + ".wav", pcm);
    }
    // One long file: the three knobs swept one after the other, a hit per beat.
    std::vector<int16_t> pcm;
    Voice v;
    for (int knob = 0; knob < 3; knob++) {
        for (int step = 0; step <= 16; step++) {
            uint16_t k[3] = {(uint16_t)(knob == 0 ? 0 : 2048), 2048, 0};
            k[knob] = (uint16_t)(step * KNOB_MAX / 16);
            v.p = makeParams(tables, k[0], k[1], k[2]);
            v.trigger(127);
            append(pcm, v, beat, beat / 2);
        }
    }
    writeWav(dir + "/sweep-morph-tone-filter.wav", pcm);
    std::printf("preview WAVs in %s\n", dir.c_str());
}

int main(int argc, char **argv) {
    tables.fill();
    testTables();
    testParams();
    testEnvelope();
    testClap();
    testSnare();
    testFilter();
    testLevels();
    testCv();
    testRecorder();
    testOverdub();
    testMidi();
    if (argc > 1) writePreviews(argv[1]);
    std::printf(failures ? "%d failure(s)\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
