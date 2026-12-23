// Host tests of the tessera app: the whole audio path, driven through its MIDI / CV / button entries.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/bm_app_tessera.h"
#include "audio/bm_ladder.h"

#define FS 44100
#define PI 3.14159265358979

static int64_t now_us;
static int64_t block_cost_us;        // time the stub clock moves inside a block
static int timer_calls;
static bool in_block;
int64_t esp_timer_get_time(void) {
    return in_block && timer_calls++ > 0 ? now_us + block_cost_us : now_us;
}
static float led;
void bm_set_led_brightness(float level) { led = level; }

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static bm_app_t app;
static int64_t frames_done;
static double next_tick, bpm = 120;
static bool clock_on;

enum { SILENCE, SINE, NOISE };
static int src = SINE;
static double src_hz = 440, src_amp = 0.3;
static bool src_right = true;

static void start(void) {
    if (app.destroy) app.destroy();
    app = bm_load_app_tessera();
    now_us = 0;
    frames_done = 0;
    next_tick = 0;
    clock_on = true;
    block_cost_us = 0;
    src = SINE;
    src_hz = 440;
    src_amp = 0.3;
    src_right = true;
    app.init((bm_app_host_t){.sample_rate = FS});
    bm_app_tessera_on_midi_realtime(0xFA);
}

static void cc(int n, int v) { app.on_midi_cc(0, (uint8_t)n, (uint8_t)v); }
static void panel(int rate, int size, int tex, int cut, int res, float pitch, float space) {
    cc(20, rate); cc(21, size); cc(22, tex); cc(23, cut); cc(24, res); cc(25, 0);
    app.on_cv_change(0, pitch);
    app.on_cv_change(1, space);
}

// Renders `sec` seconds; keeps the output (stereo float) in buf if given.
static void run(double sec, float *buf) {
    const int blocks = (int)(sec * FS / 64);
    for (int b = 0; b < blocks; b++) {
        int16_t in[128], out[128];
        now_us = frames_done * 1000000 / FS;
        while (clock_on && (double)now_us >= next_tick) {
            bm_app_tessera_on_midi_realtime(0xF8);
            next_tick += 60e6 / bpm / 24.0;
        }
        for (int i = 0; i < 64; i++) {
            double x = 0;
            if (src == SINE) x = src_amp * sin(2 * PI * src_hz * (double)(frames_done + i) / FS);
            if (src == NOISE) x = src_amp * (2.0 * rand() / RAND_MAX - 1.0);
            in[2 * i] = (int16_t)(x * 32767);
            in[2 * i + 1] = src_right ? in[2 * i] : 0;
        }
        in_block = true;
        timer_calls = 0;
        app.process_audio(128, in, out);
        in_block = false;
        bm_app_tessera_update((uint32_t)(now_us / 1000));
        if (buf) for (int i = 0; i < 128; i++) buf[128 * b + i] = out[i] / 32768.0f;
        frames_done += 64;
    }
}

#define SEC 4
static float buf[SEC * FS * 2 + 256];
static const int N = SEC * FS / 64 * 64;

static double rms(int ch) {
    double s = 0;
    for (int i = 0; i < N; i++) s += buf[2 * i + ch] * buf[2 * i + ch];
    return sqrt(s / N);
}
// Amplitude at hz (Hann window).
static double at_hz(int ch, double hz) {
    double re = 0, im = 0;
    for (int i = 0; i < N; i++) {
        const double w = 0.5 - 0.5 * cos(2 * PI * i / N), a = 2 * PI * hz * i / FS;
        re += w * buf[2 * i + ch] * cos(a);
        im += w * buf[2 * i + ch] * sin(a);
    }
    return 4 * sqrt(re * re + im * im) / N;
}
// Part of the (Hann-windowed) energy within hz +- width.
static double share(int ch, double hz, double width) {
    double e = 0, t = 0;
    for (double f = hz - width; f <= hz + width; f += 0.25) {    // every bin of a 4 s window
        const double a = at_hz(ch, f);
        e += a * a / 2;
    }
    for (int i = 0; i < N; i++) {
        const double w = 0.5 - 0.5 * cos(2 * PI * i / N);
        t += w * w * buf[2 * i + ch] * buf[2 * i + ch];
    }
    return e * N / (4 * t);          // at_hz = 4 |X| / N
}

static void test_maps(void) {
    CHECK(fabsf(bm_tessera_overlap(0) - 0.5f) < 1e-4f && fabsf(bm_tessera_overlap(127) - 10.0f) < 1e-3f, "ends");
    int r = 0;
    for (int v = 0; v < 128; v++) r = bm_tessera_rate_index((uint8_t)v, r);
    CHECK(r == BM_TESSERA_RATES - 1, "up %d", r);
    for (int v = 127; v >= 0; v--) r = bm_tessera_rate_index((uint8_t)v, r);
    CHECK(r == 0, "down %d", r);
    for (int v = 1; v < 128; v++) {       // one step of knob flicker never toggles the rate
        int a = bm_tessera_rate_index((uint8_t)v, 0), changes = 0;
        a = bm_tessera_rate_index((uint8_t)(v - 1), a);
        for (int i = 0; i < 6; i++) {
            const int b = bm_tessera_rate_index((uint8_t)(v - (i & 1)), a);
            changes += b != a;
            a = b;
        }
        CHECK(changes <= 1, "flicker at %d", v);
    }
    CHECK(bm_tessera_pitch(0, 0) == -24 && bm_tessera_pitch(0.5f, 7) == 0 && bm_tessera_pitch(1, 0) == 24, "pitch");
    float p = 0;
    for (float x = 0; x <= 1; x += 0.001f) {
        const float n = bm_tessera_pitch(x, p);
        CHECK(n >= p || x < 0.01f, "monotonic at %f", x);
        p = n;
    }
}

static void test_transparent(void) {
    start();
    panel(70, 110, 0, 0, 0, 0.5f, 0);
    run(3, NULL);
    run(SEC, buf);
    CHECK(fabs(20 * log10(rms(0) / rms(1))) < 0.01, "balance");
    CHECK(share(0, 440, 3) > 0.985, "clean tone %.4f", share(0, 440, 3));
    CHECK(at_hz(0, 440) > 0.35 && at_hz(0, 440) < 0.6, "level %.3f", at_hz(0, 440));
}

static void test_pitch(void) {
    const struct { float cv; double st; } P[] = {{0.0f, -24}, {0.28f, -12}, {0.61f, 7}, {0.72f, 12}, {1.0f, 24}};
    for (int i = 0; i < 5; i++) {
        start();
        src_hz = 1000;
        panel(70, 110, 0, 0, 0, P[i].cv, 0);
        run(3, NULL);
        run(SEC, buf);
        const double want = 1000 * pow(2, P[i].st / 12);
        CHECK(share(0, want, 25) > 0.9, "%+.0f st: %.3f of the energy at %.0f Hz", P[i].st, share(0, want, 25), want);
    }
    // 9 kHz up two octaves would be 36 kHz: it must vanish, not fold to 8.1 kHz.
    start();
    src_hz = 9000;
    panel(70, 110, 0, 0, 0, 1.0f, 0);
    run(3, NULL);
    run(SEC, buf);
    CHECK(rms(0) < 0.004, "alias %.4f", rms(0));
    // A held note transposes.
    start();
    panel(70, 110, 0, 0, 0, 0.5f, 0);
    app.on_midi_note_on(0, 72, 100);
    run(3, NULL);
    run(SEC, buf);
    CHECK(share(0, 880, 25) > 0.9, "note %.3f", share(0, 880, 25));
}

static void test_input(void) {
    start();                              // nothing on IN R: both sides play IN L
    src_right = false;
    panel(70, 110, 0, 0, 0, 0.5f, 0);
    run(3, NULL);
    run(SEC, buf);
    CHECK(fabs(20 * log10(rms(0) / rms(1))) < 0.05, "mono in: L %.3f R %.3f", rms(0), rms(1));
}

static void test_rate(void) {
    // Separate plucks at 1/8, 120 BPM: 4 grains a second on the beat grid.
    start();
    panel(45, 0, 0, 0, 0, 0.5f, 0);
    run(2, NULL);
    bm_tessera_diag_t a, b;
    bm_app_tessera_diag(&a);
    run(SEC, buf);
    bm_app_tessera_diag(&b);
    CHECK(abs((int)(b.spawned - a.spawned) - 16) <= 1, "%d grains in 4 s", (int)(b.spawned - a.spawned));
    int first[20], n = 0, quiet = 1000;
    for (int i = 0; i < N && n < 20; i++) {
        if (fabsf(buf[2 * i]) > 0.02f) {
            if (quiet > 900) first[n++] = i;
            quiet = 0;
        } else quiet++;
    }
    for (int i = 2; i < n; i++) CHECK(abs(first[i] - first[i - 1] - FS / 4) < 110, "gap %d", first[i] - first[i - 1]);
    CHECK(n >= 15, "%d onsets", n);
}

static void test_texture(void) {
    start();
    src = NOISE;
    panel(70, 90, 80, 0, 0, 0.5f, 0);
    run(3, NULL);
    run(SEC, buf);
    double side = 0, mid = 0;
    for (int i = 0; i < N; i++) {
        side += pow(buf[2 * i] - buf[2 * i + 1], 2);
        mid += pow(buf[2 * i] + buf[2 * i + 1], 2);
    }
    CHECK(side / mid > 0.1, "width %.3f", side / mid);
    // No holes in a cloud: 20 ms windows stay within 9 dB of the average.
    double low = 1e9;
    for (int i = 0; i + 882 <= N; i += 441) {
        double e = 0;
        for (int k = 0; k < 882; k++) e += pow(buf[2 * (i + k)], 2) + pow(buf[2 * (i + k) + 1], 2);
        low = fmin(low, sqrt(e / 1764));
    }
    const double avg = sqrt((pow(rms(0), 2) + pow(rms(1), 2)) / 2);
    CHECK(20 * log10(low / avg) > -9, "hole %.1f dB", 20 * log10(low / avg));
}

static void test_filter(void) {
    double level[3];
    for (int i = 0; i < 3; i++) {         // CC 23 at 0 / 64 / 127, 3 kHz tone
        start();
        src_hz = 3000;
        panel(70, 110, 0, i == 0 ? 0 : (i == 1 ? 64 : 127), 0, 0.5f, 0);
        run(3, NULL);
        run(SEC, buf);
        level[i] = 20 * log10(at_hz(0, 3000) + 1e-9);
    }
    CHECK(level[0] > -9, "open %.1f", level[0]);
    CHECK(level[1] < level[0] - 20, "half %.1f", level[1]);
    CHECK(level[2] < level[0] - 60, "closed %.1f", level[2]);
    // Sing oscillates at the cutoff with nothing coming in; Off and Peak stay silent.
    for (int step = 0; step < 3; step++) {
        start();
        panel(70, 110, 0, 64, step * 63, 0.5f, 0);
        run(2, NULL);                     // the tone starts the oscillation
        src = SILENCE;
        run(4, NULL);
        run(SEC, buf);
        if (step < 2) CHECK(rms(0) < 1e-3, "step %d rings: %.4f", step, rms(0));
        else CHECK(rms(0) > 0.05 && share(0, 55 * pow(2, 8.32193 * (1 - 64 / 127.0)), 15) > 0.8, "sing %.3f", rms(0));
    }
}

static void test_lock(void) {
    start();
    panel(70, 90, 0, 0, 0, 0.5f, 0);
    run(6, NULL);
    cc(25, 127);
    src = SILENCE;
    run(6, NULL);
    CHECK(led == 0.0f, "lock leaves 32bit LED off: %.2f", led);
    run(SEC, buf);
    CHECK(rms(0) > 0.15, "locked buffer plays %.3f", rms(0));
    cc(25, 0);
    run(4, NULL);
    run(SEC, buf);
    CHECK(rms(0) < 1e-3, "live again: silent input %.4f", rms(0));
}

// Lock loops the last 4 bars, on the beat and at the original speed; 2 bars where 4 don't fit.
static void test_lock_length(void) {
    const struct { double bpm, before; int beats; } L[] = {
        {120, 40, 16}, {82, 40, 16}, {70, 40, 8}, {174, 40, 16}, {120, 13, 8}};
    for (int k = 0; k < 5; k++) {
        start();
        bpm = L[k].bpm;
        panel(70, 30, 0, 0, 0, 0.5f, 0);  // short grains: a beat doesn't ring into the next
        const double beat = 60 / bpm;
        // Every beat its own tone.
        for (int b = 0; b < (int)L[k].before; b++) {
            src_hz = 300 + 100 * (b % 32);
            run((b + 1) * beat - (double)frames_done / FS + 32.0 / FS, NULL);
        }
        cc(25, 127);
        src = SILENCE;
        const int first = (int)L[k].before - L[k].beats;
        for (int b = 0; b < 2 * L[k].beats; b++) {
            const double t0 = ((int)L[k].before + b) * beat;
            run(t0 + 0.4 * beat - (double)frames_done / FS, NULL);
            const int n = (int)(0.4 * beat * FS / 64) * 64;
            run((n + 32.0) / FS, buf);
            double best = 0;
            int tone = -1;
            for (int c = 0; c < 32; c++) {
                double re = 0, im = 0;
                for (int i = 0; i < n; i++) {
                    const double w = 0.5 - 0.5 * cos(2 * PI * i / n), a = 2 * PI * (300 + 100 * c) * i / FS;
                    re += w * buf[2 * i] * cos(a);
                    im += w * buf[2 * i] * sin(a);
                }
                if (re * re + im * im > best) { best = re * re + im * im; tone = c; }
            }
            const int want = (first + b % L[k].beats) % 32;
            CHECK(tone == want, "%.0f BPM, beat %d of the lock: tone %d, not %d", bpm, b, tone, want);
        }
    }
    bpm = 120;
}

static void test_space(void) {
    double tail[3];
    for (int i = 0; i < 3; i++) {
        start();
        src = NOISE;
        panel(70, 90, 0, 0, 0, 0.5f, i * 0.5f);
        run(4, NULL);
        src = SILENCE;
        run(1, NULL);
        run(SEC, buf);
        tail[i] = rms(0);
    }
    CHECK(tail[0] < 1e-3, "dry has no tail %.5f", tail[0]);
    CHECK(tail[1] > 3e-3 && tail[2] > tail[1], "tails %.4f %.4f", tail[1], tail[2]);
    // It decays: no runaway feedback at the top of the knob.
    run(30, NULL);
    run(SEC, buf);
    CHECK(rms(0) < 0.02 * tail[2], "after 35 s %.6f", rms(0));
}

// A controller with a toggle button: no CC 25, CC 24 flips 0 / 127 and repeats.
static void test_toggle_button(void) {
    start();
    bm_tessera_diag_t d;
    cc(24, 127); cc(24, 127);
    bm_app_tessera_diag(&d);
    CHECK(d.resonance == 0, "boot level is not a press: %d", d.resonance);
    const int want[4] = {1, 2, 0, 1};
    for (int i = 0; i < 4; i++) {
        cc(24, i & 1 ? 127 : 0); cc(24, i & 1 ? 127 : 0);
        bm_app_tessera_diag(&d);
        CHECK(d.resonance == want[i], "press %d -> %d", i, d.resonance);
    }
    cc(24, 64); cc(25, 0);                // the tessera MCC takes over
    bm_app_tessera_diag(&d);
    CHECK(d.resonance == 1, "absolute %d", d.resonance);
    cc(24, 127);
    bm_app_tessera_diag(&d);
    CHECK(d.resonance == 2, "absolute %d", d.resonance);
}

static void press(bool down) { app.on_button_event(down); run(0.1, NULL); }

static void test_motion(void) {
    start();
    panel(70, 90, 0, 0, 0, 0.5f, 0);
    run(2, NULL);
    press(true); press(false);            // record 4 bars = 8 s
    bm_tessera_diag_t d;
    bm_app_tessera_diag(&d);
    CHECK(d.recorder == 1, "recording");
    // Blinking LED during recording: check both high and low phases.
    bool saw_hi = false, saw_lo = false;
    for (int i = 0; i < 6; i++) {
        run(0.08, NULL);
        if (led > 0.5f) saw_hi = true;
        else saw_lo = true;
    }
    CHECK(saw_hi && saw_lo, "LED blinks while recording");
    // Tiny flicker on untouched controls (1 CC step on SIZE, <0.012 on CV2) must not record them.
    cc(21, 91);
    app.on_cv_change(1, 0.008f);
    run(3.32, NULL);
    cc(21, 90);
    app.on_cv_change(1, 0.0f);
    cc(22, 100);                          // texture moves half way through (0 -> 100)
    run(4.5, NULL);                       // finishes at 8 s, now 0.3 s into playback (inside 1-beat guard)
    bm_app_tessera_diag(&d);
    CHECK(d.recorder == 2, "playing");
    CHECK(d.texture < 0.01f, "first half replays 0: %.2f", d.texture);
    CHECK(led == 1.0f, "LED solid while playing");

    // Untouched controls (CUTOFF, SIZE, SPACE CV2) stay live IMMEDIATELY with actual values.
    cc(23, 64);
    app.on_cv_change(1, 0.5f);
    run(0.05, NULL);                      // still inside the 1-beat guard; lets ladder smoother settle
    bm_app_tessera_diag(&d);
    CHECK(d.cutoff_hz < 2000.0f && d.cutoff_hz > 500.0f, "unrecorded CC stays live immediately: %.0f", d.cutoff_hz);
    CHECK(fabsf(d.space - 0.5f) < 0.05f, "unrecorded CV stays live immediately: %.2f", d.space);

    // Wait past the 1-beat settle guard (0.5 s at 120 BPM): recorded TEXTURE replays 0, then 100/127.
    run(0.55, NULL);
    cc(22, 101);                          // 1-step MCC flicker ignored by deadband
    run(0.1, NULL);
    bm_app_tessera_diag(&d);
    CHECK(d.texture < 0.01f, "1-step flicker does not shift recorded curve: %.2f", d.texture);
    cc(22, 100);

    // Shifting a recorded knob moves the whole curve by (live - ref): ref=100, move to 120 (+20).
    cc(22, 120);
    run(0.1, NULL);
    bm_app_tessera_diag(&d);
    CHECK(fabsf(d.texture - 20 / 127.0f) < 0.02f, "first half shifted +20: %.2f", d.texture);
    run(4.0, NULL);                       // now in second half (stored 100 -> shifted to 120)
    bm_app_tessera_diag(&d);
    CHECK(fabsf(d.texture - 120 / 127.0f) < 0.02f, "second half shifted +20: %.2f", d.texture);

    // Overdub: hold MODE and move CV2 (previously unrecorded) -> blinks, joins loop, stays in playback on release.
    press(true);
    app.on_cv_change(1, 0.8f);            // moved from 0.5 -> 0.8 (> 0.012)
    saw_hi = saw_lo = false;
    for (int i = 0; i < 6; i++) {
        run(0.08, NULL);
        if (led > 0.5f) saw_hi = true;
        else saw_lo = true;
    }
    CHECK(saw_hi && saw_lo, "LED blinks while overdubbing");
    press(false);
    bm_app_tessera_diag(&d);
    CHECK(d.recorder == 2, "release after overdub stays in playback");
    CHECK(led == 1.0f, "LED solid again after overdub");
    // Outside the overdubbed span CV2 replays its pre-hold value (0.5) with 0 offset at release pos (0.8).
    run(0.5, NULL);
    bm_app_tessera_diag(&d);
    CHECK(fabsf(d.space - 0.5f) < 0.05f, "overdubbed CV replays pre-hold value outside span: %.2f", d.space);
    // Moving CV2 from release pos (0.8) down to 0.6 (-0.2) shifts that curve down to 0.3.
    app.on_cv_change(1, 0.6f);
    run(0.1, NULL);
    bm_app_tessera_diag(&d);
    CHECK(fabsf(d.space - 0.3f) < 0.05f, "overdubbed CV shifts relative to release position: %.2f", d.space);

    // LOCK stays live during playback, and LED stays off once playback stops.
    cc(25, 127);
    run(0.1, NULL);
    bm_app_tessera_diag(&d);
    CHECK(d.locked, "LOCK stays live during playback");

    // Clicking MODE even with a 1-step MCC flicker still exits playback cleanly.
    press(true);
    cc(22, 121);
    press(false);
    bm_app_tessera_diag(&d);
    CHECK(d.recorder == 0, "click with 1-step CC flicker leaves playback");
    CHECK(led == 0.0f, "LED off in live even when LOCK is on: %.2f", led);
}

// Random controls, tempo changes, clock loss: nothing breaks, nothing clips.
static void test_storm(void) {
    start();
    src = NOISE;
    src_amp = 0.99;
    srand(7);
    for (int i = 0; i < 400; i++) {
        const int n = rand() % 9;
        if (n < 6) cc(20 + n, rand() % 128);
        else if (n < 8) app.on_cv_change((uint8_t)(n - 6), rand() / (float)RAND_MAX);
        else app.on_midi_note_on(0, (uint8_t)(rand() % 128), (uint8_t)(rand() % 2 * 100));
        if (i % 23 == 0) { bpm = 30 + rand() % 260; clock_on = rand() % 4 != 0; next_tick = (double)now_us; }
        run(0.3, buf);
        for (int k = 0; k < (int)(0.3 * FS / 64) * 128; k++) {
            if (!(fabsf(buf[k]) <= 0.971f)) { CHECK(false, "sample %f", buf[k]); return; }
        }
    }
    bpm = 120;
    bm_tessera_diag_t d;
    bm_app_tessera_diag(&d);
    CHECK(d.grains >= 0 && d.grains <= 24, "grains %d", d.grains);
    printf("  storm: %u grains, %u dropped\n", d.spawned, d.dropped);
}

static void test_time_guard(void) {
    start();
    panel(127, 127, 90, 0, 0, 0.5f, 0.5f);
    run(4, NULL);
    block_cost_us = 1400;
    run(1, NULL);
    bm_tessera_diag_t d;
    bm_app_tessera_diag(&d);
    CHECK(d.max_grains == 8, "slow blocks lower the limit: %d", d.max_grains);
    block_cost_us = 500;
    run(60, NULL);
    bm_app_tessera_diag(&d);
    CHECK(d.max_grains > 16, "and it comes back: %d", d.max_grains);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    test_maps();
    test_transparent();
    test_pitch();
    test_input();
    test_rate();
    test_texture();
    test_filter();
    test_lock();
    test_lock_length();
    test_space();
    test_toggle_button();
    test_motion();
    test_storm();
    test_time_guard();
    app.destroy();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
