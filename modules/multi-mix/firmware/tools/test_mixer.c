// PC test of the mixer and the knob law (multi-mix/src/mixer.c): the sums,
// sends post-fader, returns from the jack and the host, linear gain, exact
// silence at 0, clipping without wrap, gain smoothing, knob hysteresis / dead
// zones / CC values.
// From firmware/:
//   cc -std=c11 -O1 -Wall -Wextra -fsanitize=address,undefined -Imulti-mix/src tools/test_mixer.c
//      multi-mix/src/mixer.c -lm -o /tmp/test_mixer && /tmp/test_mixer
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mixer.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int failures;

static void check(const char *name, int ok, const char *fmt, double a, double b) {
  printf("%-58s %s", name, ok ? "PASS" : "FAIL");
  if (fmt) {
    printf("  (");
    printf(fmt, a, b);
    printf(")");
  }
  printf("\n");
  if (!ok) failures++;
}

#define N 48
static int32_t adc[N][MIX_ADC], host[N][2], out[N][MIX_OUTS];
static const double TRIM = 7070.0 / 7200.0;

// A knob position as the mixer gets it (1/65536 steps).
static double q(double v) {
  return lround(v * KNOB_POS_ONE) / (double) KNOB_POS_ONE;
}

static void knobs(uint32_t pos[MIX_KNOBS], double v1, double a1, double b1, double ra, double rb, double main) {
  memset(pos, 0, sizeof(uint32_t) * MIX_KNOBS);
  pos[KNOB_CH1_VOL] = (uint32_t) lround(v1 * KNOB_POS_ONE);
  pos[KNOB_CH1_SEND_A] = (uint32_t) lround(a1 * KNOB_POS_ONE);
  pos[KNOB_CH1_SEND_B] = (uint32_t) lround(b1 * KNOB_POS_ONE);
  pos[KNOB_RTN_A] = (uint32_t) lround(ra * KNOB_POS_ONE);
  pos[KNOB_RTN_B] = (uint32_t) lround(rb * KNOB_POS_ONE);
  pos[KNOB_MAIN] = (uint32_t) lround(main * KNOB_POS_ONE);
}

// Mixer already at its targets (no smoothing), one block.
static void run_settled(uint32_t const pos[MIX_KNOBS], mix_t *m) {
  int32_t tgt[MIX_GAINS];
  mix_targets(pos, tgt);
  memset(m, 0, sizeof(*m));
  memcpy(m->g, tgt, sizeof(tgt));
  mix_run(m, tgt, adc, host, out, N);
}

static void fill_sine(int ch, double amp) {
  for (int f = 0; f < N; f++) adc[f][ch] = (int32_t) lround(amp * 8388607.0 * sin(2 * M_PI * f / N));
}

// Largest |out - want * in| over the block, codes.
static double err_vs(int o, int ch, double want, int host_ch) {
  double e = 0;
  for (int f = 0; f < N; f++) {
    double const x = host_ch < 0 ? adc[f][ch] : adc[f][ch] + host[f][host_ch];
    double const d = fabs(out[f][o] - want * x);
    if (d > e) e = d;
  }
  return e;
}

static void test_mix(void) {
  uint32_t pos[MIX_KNOBS];
  mix_t m;

  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  fill_sine(0, 0.5);
  knobs(pos, 1, 0, 0, 0, 0, 1);
  run_settled(pos, &m);
  double e = err_vs(MIX_MAIN, 0, TRIM, -1);
  check("IN 1, VOL + MAIN full: OUT = IN x 7.07/7.2", e <= 1.0, "max error %.2f codes%.0s", e, 0);
  check("  sends silent with SEND A / B at 0", err_vs(MIX_SEND_A, 0, 0, -1) == 0 && err_vs(MIX_SEND_B, 0, 0, -1) == 0,
        NULL, 0, 0);

  knobs(pos, 0.5, 0, 0, 0, 0, 1);
  run_settled(pos, &m);
  e = err_vs(MIX_MAIN, 0, 0.5 * TRIM, -1);
  check("linear law: VOL 50 % = gain 0.5 (-6.02 dB)", e <= 1.0, "max error %.2f codes%.0s", e, 0);

  knobs(pos, 0.8, 0.5, 1, 0, 0, 0);
  run_settled(pos, &m);
  double const ea = err_vs(MIX_SEND_A, 0, q(0.8) * 0.5 * TRIM, -1), eb = err_vs(MIX_SEND_B, 0, q(0.8) * TRIM, -1);
  check("sends post-fader: SEND A = IN x VOL x SEND A, MAIN 0", ea <= 1.0 && eb <= 1.0, "errors %.2f / %.2f codes", ea, eb);
  check("  OUT silent with MAIN at 0", err_vs(MIX_MAIN, 0, 0, -1) == 0, NULL, 0, 0);

  knobs(pos, 0, 1, 1, 0, 0, 1);
  run_settled(pos, &m);
  check("VOL 0: sends and OUT exactly silent", err_vs(MIX_SEND_A, 0, 0, -1) == 0 && err_vs(MIX_SEND_B, 0, 0, -1) == 0 &&
        err_vs(MIX_MAIN, 0, 0, -1) == 0, NULL, 0, 0);

  // Every channel has its own knobs.
  int ok = 1;
  for (int c = 0; c < MIX_CHANNELS; c++) {
    memset(adc, 0, sizeof(adc));
    fill_sine(c, 0.25);
    memset(pos, 0, sizeof(pos));
    pos[3 * c] = KNOB_POS_ONE;
    pos[3 * c + 1] = KNOB_POS_ONE / 2;
    pos[3 * c + 2] = KNOB_POS_ONE / 4;
    pos[KNOB_MAIN] = KNOB_POS_ONE;
    run_settled(pos, &m);
    ok &= err_vs(MIX_MAIN, c, TRIM, -1) <= 1 && err_vs(MIX_SEND_A, c, 0.5 * TRIM, -1) <= 1 &&
          err_vs(MIX_SEND_B, c, 0.25 * TRIM, -1) <= 1;
    // another channel's knobs do nothing for it
    pos[3 * c] = 0;
    for (int d = 0; d < MIX_CHANNELS; d++) {
      if (d != c) pos[3 * d] = pos[3 * d + 1] = pos[3 * d + 2] = KNOB_POS_ONE;
    }
    run_settled(pos, &m);
    ok &= err_vs(MIX_MAIN, c, 0, -1) == 0 && err_vs(MIX_SEND_A, c, 0, -1) == 0 && err_vs(MIX_SEND_B, c, 0, -1) == 0;
  }
  check("CH1-4 each on its own VOL / SEND A / SEND B", ok, NULL, 0, 0);

  // Returns: jack + host, x RETURN level x MAIN, not in the sends.
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  fill_sine(4, 0.2);
  for (int f = 0; f < N; f++) host[f][0] = (int32_t) lround(0.3 * 8388607.0 * cos(2 * M_PI * f / N));
  knobs(pos, 0, 1, 1, 0.75, 0, 0.5);
  run_settled(pos, &m);
  e = err_vs(MIX_MAIN, 4, 0.75 * 0.5 * TRIM, 0);
  check("RTN A: (jack + host RTN A) x RETURN A x MAIN", e <= 1.0, "max error %.2f codes%.0s", e, 0);
  check("  returns not in the sends",
        err_vs(MIX_SEND_A, 4, 0, -1) == 0 && err_vs(MIX_SEND_B, 4, 0, -1) == 0, NULL, 0, 0);
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  fill_sine(5, 0.4);
  for (int f = 0; f < N; f++) host[f][1] = -adc[f][5] / 2;
  knobs(pos, 0, 0, 0, 1, 0.6, 1);
  run_settled(pos, &m);
  e = err_vs(MIX_MAIN, 5, q(0.6) * TRIM, 1);
  check("RTN B: (jack + host RTN B) x RETURN B x MAIN", e <= 1.0, "max error %.2f codes%.0s", e, 0);

  // Clipping: four channels at full scale in phase.
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  for (int c = 0; c < MIX_CHANNELS; c++) fill_sine(c, 1.0);
  memset(pos, 0, sizeof(pos));
  for (int c = 0; c < MIX_CHANNELS; c++) pos[3 * c] = pos[3 * c + 1] = KNOB_POS_ONE;
  pos[KNOB_MAIN] = KNOB_POS_ONE;
  run_settled(pos, &m);
  int wrap = 0, top = 0, bottom = 0;
  for (int f = 0; f < N; f++) {
    double const want = 4 * TRIM * adc[f][0];
    for (int o = 0; o < 2; o++) {
      int32_t const v = out[f][o == 0 ? MIX_MAIN : MIX_SEND_A];
      if ((want > 0 && v < 0) || (want < 0 && v > 0)) wrap++;
      top += v == 0x7FFFFF;
      bottom += v == -0x800000;
    }
  }
  check("4 x full scale: clipped at 24-bit full scale, no wrap", !wrap && top && bottom &&
        m.clips[MIX_MAIN] == m.clips[MIX_SEND_A] && m.clips[MIX_MAIN] > 0 && m.clips[MIX_SEND_B] == 0,
        "%.0f clipped samples on OUT, %.0f wrapped", m.clips[MIX_MAIN], wrap);
  check("  peak = full scale", m.peak[MIX_MAIN] == 0x800000 && m.peak[MIX_SEND_B] == 0, NULL, 0, 0);
}

static void test_smoothing(void) {
  // DC on IN 1, VOL 0 -> 1 in one step (MAIN 1): the gain moves one-pole,
  // 256 samples, no jump; then back to 0: exact silence.
  uint32_t pos[MIX_KNOBS];
  mix_t m;
  memset(&m, 0, sizeof(m));
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  int32_t const dc = 4000000;
  for (int f = 0; f < N; f++) adc[f][0] = dc;
  knobs(pos, 1, 0, 0, 0, 0, 1);
  int32_t tgt[MIX_GAINS];
  mix_targets(pos, tgt);
  double const final = dc * TRIM;
  int32_t prev = 0;
  double max_step = 0;
  int mono = 1, at63 = -1, at99 = -1;
  for (int b = 0; b < 100; b++) {
    mix_run(&m, tgt, adc, host, out, N);
    for (int f = 0; f < N; f++) {
      int32_t const v = out[f][MIX_MAIN];
      if (v < prev) mono = 0;
      if (v - prev > max_step) max_step = v - prev;
      int const t = b * N + f + 1;
      if (at63 < 0 && v >= 0.632 * final) at63 = t;
      if (at99 < 0 && v >= 0.99 * final) at99 = t;
      prev = v;
    }
  }
  check("knob step 0 -> 1: output rises without a jump", mono && max_step <= final / 256 + 2,
        "largest step %.0f codes = 1/%.0f of the change", max_step, final / max_step);
  check("  time constant ~256 samples (5.3 ms)", at63 >= 250 && at63 <= 262, "63 %% at sample %.0f, 99 %% at %.0f",
        at63, at99);
  check("  settles on the target", fabs(prev - final) <= 2, "%.0f vs %.0f codes", prev, final);

  knobs(pos, 0, 0, 0, 0, 0, 1);
  mix_targets(pos, tgt);
  int zero_at = -1;
  for (int b = 0; b < 200 && zero_at < 0; b++) {
    mix_run(&m, tgt, adc, host, out, N);
    for (int f = 0; f < N; f++) {
      if (out[f][MIX_MAIN] == 0 && m.g[G_MAIN_CH1] == 0 && zero_at < 0) zero_at = b * N + f;
    }
  }
  check("knob back to 0: gain reaches exactly 0 (silence)", zero_at > 0 && m.g[G_MAIN_CH1] == 0,
        "silent after %.0f samples (%.1f ms)", zero_at, zero_at / 48.0);
}

// A knob reading as knobs.c makes it: 32 ADC reads averaged, 12 bits x 16,
// each read with up to +/-noise counts.
static uint32_t noisy(uint32_t v12, int noise) {
  uint32_t s = 0;
  for (int i = 0; i < 32; i++) {
    int r = (int) v12 + (rand() % (2 * noise + 1)) - noise;
    if (r < 0) r = 0;
    if (r > 4095) r = 4095;
    s += (uint32_t) r;
  }
  return (s * 16u + 16u) / 32u;
}

static void test_knobs(void) {
  check("dead zone low: 0..48 counts = position 0", knob_pos(0) == 0 && knob_pos(48 * 16) == 0, NULL, 0, 0);
  check("dead zone high: 4047..4095 counts = position 1",
        knob_pos(4047 * 16) == KNOB_POS_ONE && knob_pos(4095 * 16) == KNOB_POS_ONE, NULL, 0, 0);
  int mono = 1;
  for (uint32_t r = 1; r <= KNOB_RAW_MAX; r++) mono &= knob_pos(r) >= knob_pos(r - 1);
  double const mid = knob_pos((48 + 4047) * 8) / (double) KNOB_POS_ONE;
  check("position monotonic, mid-travel = 0.5", mono && fabs(mid - 0.5) < 0.001, "mid %.4f%.0s", mid, 0);
  check("CC: 0 -> 0, 1 -> 127, 0.5 -> 64",
        knob_cc(0) == 0 && knob_cc(KNOB_POS_ONE) == 127 && knob_cc(KNOB_POS_ONE / 2) == 64, NULL, 0, 0);

  // Still knob: the CC sent must not change. Read noise: the bring-up read the
  // grounded mux input I15 as 0..27 counts (+/-14); +/-25 is the worst seen on
  // a floating wiper.
  for (int pass = 0; pass < 2; pass++) {
    int const noise = pass ? 25 : 14;
    srand(1);
    long changes = 0, gain_moves = 0, reads = 0;
    for (uint32_t v = 0; v <= 4095; v += 7) {
      int32_t held = knob_hold(-1, noisy(v, noise));
      uint8_t cc = knob_cc_next(KNOB_CC_NONE, knob_pos((uint32_t) held));
      for (int i = 0; i < 400; i++) {
        int32_t const h2 = knob_hold(held, noisy(v, noise));
        gain_moves += knob_pos((uint32_t) h2) != knob_pos((uint32_t) held);
        held = h2;
        uint8_t const c2 = knob_cc_next(cc, knob_pos((uint32_t) held));
        changes += c2 != cc;
        cc = c2;
        reads++;
      }
    }
    char name[80];
    snprintf(name, sizeof(name), "still knob, +/-%d counts read noise: CC never changes", noise);
    if (pass == 0) {
      check(name, changes == 0, "%.0f CC changes, gain moved %.0f times", changes, gain_moves);
    } else {
      printf("%-58s info  (%ld CC changes in %ld reads = one per %.0f s per knob; gain moved %ld times)\n", name,
             changes, reads, changes ? reads * 0.019 / changes : 0.0, gain_moves);
    }
  }

  // Ends: noise around fully CCW stays exactly 0, around fully CW exactly 1.
  int ok = 1;
  int32_t held = -1;
  for (int i = 0; i < 1000; i++) {
    held = knob_hold(held, noisy(25, 25));
    ok &= knob_pos((uint32_t) held) == 0;
  }
  int32_t held2 = -1;
  for (int i = 0; i < 1000; i++) {
    held2 = knob_hold(held2, noisy(4080, 15));
    ok &= knob_pos((uint32_t) held2) == KNOB_POS_ONE;
  }
  check("noisy end stops read exactly 0 / exactly 1", ok, NULL, 0, 0);

  // A slow sweep from one end to the other reaches both ends and every CC value.
  int all = 1;
  for (int dir = 0; dir < 2; dir++) {
    held = -1;
    uint8_t cc = KNOB_CC_NONE;
    int seen[128] = {0};
    for (int i = 0; i <= 4095; i++) {
      int const v = dir ? 4095 - i : i;
      held = knob_hold(held, noisy((uint32_t) v, 14));
      cc = knob_cc_next(cc, knob_pos((uint32_t) held));
      seen[cc] = 1;
    }
    for (int i = 0; i < 128; i++) all &= seen[i];
    all &= cc == (dir ? 0 : 127);
  }
  check("slow sweep up and down: every CC value 0..127, ends reached", all, NULL, 0, 0);
}

int main(void) {
  test_mix();
  test_smoothing();
  test_knobs();
  printf("%s: %d failure(s)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
