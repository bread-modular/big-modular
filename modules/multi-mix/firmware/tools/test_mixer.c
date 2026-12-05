// PC test of the mixer and the knob law (multi-mix/src/mixer.c): the sums,
// sends post-fader, returns from the jack and the host, linear gain, exact
// silence at 0, clipping without wrap, gain smoothing, knob hysteresis / dead
// zones / CC values; 0.4.0: lin / log mix law, lin / log / ilog CC law,
// return sources jack / usb / both.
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
static uint8_t const RTN_BOTH[2] = {MIX_RTN_BOTH, MIX_RTN_BOTH};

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

// Mixer already at its targets (no smoothing), one block, mix law `law`,
// return sources `src`.
static void run_settled_with(uint32_t const pos[MIX_KNOBS], mix_t *m, int law, uint8_t const src[2]) {
  int32_t tgt[MIX_GAINS];
  mix_targets(pos, law, tgt);
  memset(m, 0, sizeof(*m));
  memcpy(m->g, tgt, sizeof(tgt));
  mix_run(m, tgt, src, adc, host, out, N);
}

static void run_settled(uint32_t const pos[MIX_KNOBS], mix_t *m) {
  run_settled_with(pos, m, KNOB_LAW_LIN, RTN_BOTH);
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
  mix_targets(pos, KNOB_LAW_LIN, tgt);
  double const final = dc * TRIM;
  int32_t prev = 0;
  double max_step = 0;
  int mono = 1, at63 = -1, at99 = -1;
  for (int b = 0; b < 100; b++) {
    mix_run(&m, tgt, RTN_BOTH, adc, host, out, N);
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
  mix_targets(pos, KNOB_LAW_LIN, tgt);
  int zero_at = -1;
  for (int b = 0; b < 200 && zero_at < 0; b++) {
    mix_run(&m, tgt, RTN_BOTH, adc, host, out, N);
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
        knob_cc(0, KNOB_LAW_LIN) == 0 && knob_cc(KNOB_POS_ONE, KNOB_LAW_LIN) == 127 &&
        knob_cc(KNOB_POS_ONE / 2, KNOB_LAW_LIN) == 64, NULL, 0, 0);

  // Still knob: the CC sent must not change. Read noise: the bring-up read the
  // grounded mux input I15 as 0..27 counts (+/-14); +/-25 is the worst seen on
  // a floating wiper.
  for (int pass = 0; pass < 2; pass++) {
    int const noise = pass ? 25 : 14;
    srand(1);
    long changes = 0, gain_moves = 0, reads = 0;
    for (uint32_t v = 0; v <= 4095; v += 7) {
      int32_t held = knob_hold(-1, noisy(v, noise));
      uint8_t cc = knob_cc_next(KNOB_CC_NONE, knob_pos((uint32_t) held), KNOB_LAW_LIN);
      for (int i = 0; i < 400; i++) {
        int32_t const h2 = knob_hold(held, noisy(v, noise));
        gain_moves += knob_pos((uint32_t) h2) != knob_pos((uint32_t) held);
        held = h2;
        uint8_t const c2 = knob_cc_next(cc, knob_pos((uint32_t) held), KNOB_LAW_LIN);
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
      cc = knob_cc_next(cc, knob_pos((uint32_t) held), KNOB_LAW_LIN);
      seen[cc] = 1;
    }
    for (int i = 0; i < 128; i++) all &= seen[i];
    all &= cc == (dir ? 0 : 127);
  }
  check("slow sweep up and down: every CC value 0..127, ends reached", all, NULL, 0, 0);

  // 0.4.4: MAIN sends no CC, moving it sends the others (knob_sync_moved).
  long still = 0;
  srand(1);
  for (uint32_t v = 0; v <= 4095; v += 7) {
    held = knob_hold(-1, noisy(v, 25));
    uint32_t ref = knob_pos((uint32_t) held);
    for (int i = 0; i < 400; i++) {
      held = knob_hold(held, noisy(v, 25));
      still += knob_sync_moved(&ref, knob_pos((uint32_t) held));
    }
  }
  check("MAIN still, +/-25 counts read noise: never sends the knobs", still == 0, "%.0f sends%.0s", still, 0);
  long sends[2] = {0, 0};
  for (int dir = 0; dir < 2; dir++) {
    held = knob_hold(-1, dir ? KNOB_RAW_MAX : 0);
    uint32_t ref = knob_pos((uint32_t) held);
    for (int i = 0; i <= 4095; i++) {
      held = knob_hold(held, noisy((uint32_t) (dir ? 4095 - i : i), 14));
      sends[dir] += knob_sync_moved(&ref, knob_pos((uint32_t) held));
    }
  }
  check("MAIN slow full turn, up / down: 50..64 sends",
        sends[0] >= 50 && sends[0] <= 64 && sends[1] >= 50 && sends[1] <= 64, "%.0f / %.0f", sends[0], sends[1]);
}

static const char *const LAW[KNOB_LAWS] = {"lin", "log", "ilog"};

static double law_ref(double p, int law) {
  return law == KNOB_LAW_LOG ? p * p * p : law == KNOB_LAW_ILOG ? cbrt(p) : p;
}

// 0.4.0 setting `pot`: the mix gain law, on every path.
static void test_pot_law(void) {
  static const double at[5] = {0, 0.25, 0.5, 0.75, 1};
  static const double want[2][5] = {{0, 0.25, 0.5, 0.75, 1}, {0, 0.015625, 0.125, 0.421875, 1}};
  uint32_t pos[MIX_KNOBS];
  int32_t tgt[MIX_GAINS];
  for (int law = KNOB_LAW_LIN; law <= KNOB_LAW_LOG; law++) {
    double worst = 0;
    char gains[96] = "";
    for (int i = 0; i < 5; i++) {
      knobs(pos, at[i], 0, 0, 0, 0, 1);
      mix_targets(pos, law, tgt);
      double const g = tgt[G_MAIN_CH1] / (double) MIX_GAIN_ONE / TRIM;
      if (fabs(g - want[law][i]) > worst) worst = fabs(g - want[law][i]);
      snprintf(gains + strlen(gains), sizeof(gains) - strlen(gains), "%s%.6f", i ? " " : "", g);
    }
    char name[80];
    snprintf(name, sizeof(name), "pot %s: VOL 0/25/50/75/100 %% = gain %s", LAW[law],
             law ? "0, 1/64, 1/8, 27/64, 1" : "0, .25, .5, .75, 1");
    check(name, worst < 1e-8, "worst error %.1e%.0s", worst, 0);
    printf("    gains: %s\n", gains);
  }
  // pot log on every path: VOL, SEND A, SEND B, RETURN A, RETURN B, MAIN all at 50 %
  // -> each path 1/8 x 1/8 (VOL x SEND / MAIN, RETURN x MAIN).
  for (int k = 0; k < MIX_KNOBS; k++) pos[k] = KNOB_POS_ONE / 2;
  int ok = 1;
  for (int law = KNOB_LAW_LIN; law <= KNOB_LAW_LOG; law++) {
    mix_targets(pos, law, tgt);
    double const w = law ? 0.125 * 0.125 : 0.25;
    for (int g = 0; g < MIX_GAINS; g++) ok &= fabs(tgt[g] / (double) MIX_GAIN_ONE / TRIM - w) < 1e-8;
  }
  check("pot law on every path (VOL, SEND A/B, RETURN A/B, MAIN)", ok, NULL, 0, 0);
  // The audio: IN 1 at VOL 50 %, MAIN 100 %, log = x 0.125 (-18.06 dB).
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  fill_sine(0, 0.5);
  knobs(pos, 0.5, 0.5, 0, 0, 0, 1);
  mix_t m;
  run_settled_with(pos, &m, KNOB_LAW_LOG, RTN_BOTH);
  double const e = err_vs(MIX_MAIN, 0, 0.125 * TRIM, -1), ea = err_vs(MIX_SEND_A, 0, 0.125 * 0.125 * TRIM, -1);
  check("pot log audio: OUT = IN x 1/8, SEND A = IN x 1/64", e <= 1.0 && ea <= 1.0, "errors %.2f / %.2f codes", e,
        ea);
  // Unknown law codes fall back to linear (the mix has no ilog).
  knobs(pos, 0.5, 0, 0, 0, 0, 1);
  mix_targets(pos, KNOB_LAW_ILOG, tgt);
  check("pot ilog / unknown -> linear", fabs(tgt[G_MAIN_CH1] / (double) MIX_GAIN_ONE / TRIM - 0.5) < 1e-8, NULL, 0, 0);
  // Curves: ends exact, monotonic over every position.
  ok = 1;
  for (int law = 0; law < KNOB_LAWS; law++) {
    ok &= knob_law_q30(0, law) == 0 && knob_law_q30(KNOB_POS_ONE, law) == 1u << 30;
    for (uint32_t p = 1; p <= KNOB_POS_ONE; p++) ok &= knob_law_q30(p, law) >= knob_law_q30(p - 1, law);
  }
  check("curves lin / log / ilog: f(0) = 0, f(1) = 1, monotonic", ok, NULL, 0, 0);
}

// 0.4.0 setting `cc`: the CC values of the knob positions.
static void test_cc_law(void) {
  for (int law = 0; law < KNOB_LAWS; law++) {
    long bad = 0;
    for (uint32_t p = 0; p <= KNOB_POS_ONE; p++) {
      // round half up; a tie (cbrt(1/8) x 127 = 63.5) counts as one even when
      // libm's cbrt lands a hair below it
      double const x = 127.0 * law_ref(p / (double) KNOB_POS_ONE, law);
      long const ref = fabs(x - floor(x) - 0.5) < 1e-9 ? (long) floor(x) + 1 : lround(x);
      bad += knob_cc(p, law) != ref;
    }
    uint8_t const c25 = knob_cc(KNOB_POS_ONE / 4, law), c50 = knob_cc(KNOB_POS_ONE / 2, law),
                  c75 = knob_cc(3 * KNOB_POS_ONE / 4, law);
    char name[80];
    snprintf(name, sizeof(name), "cc %s: = round(127 x f(p)) at all 65537 positions", LAW[law]);
    check(name, bad == 0, "%.0f differ%.0s", bad, 0);
    snprintf(name, sizeof(name), "  ends exactly 0 / 127; 25/50/75 %% -> %u %u %u", c25, c50, c75);
    int ends = knob_cc(0, law) == 0 && knob_cc(KNOB_POS_ONE, law) == 127;
    for (int last = 0; last < 128; last++) {
      ends &= knob_cc_next((uint8_t) last, 0, law) == 0 && knob_cc_next((uint8_t) last, KNOB_POS_ONE, law) == 127;
    }
    ends &= knob_cc_next(KNOB_CC_NONE, 0, law) == 0 && knob_cc_next(KNOB_CC_NONE, KNOB_POS_ONE, law) == 127;
    static const uint8_t want[KNOB_LAWS][3] = {{32, 64, 95}, {2, 16, 54}, {80, 101, 115}};
    check(name, ends && c25 == want[law][0] && c50 == want[law][1] && c75 == want[law][2], NULL, 0, 0);
  }

  // Hysteresis (0.75 step, on the CC value) with each law: a still knob at
  // +/-14 counts never changes its CC unless the held knob reading moves (lin /
  // log: never at all; ilog expands the bottom of the travel, so a held-reading
  // step of 8 counts near the CCW end is more than a CC step: counted, info);
  // a slow sweep reaches both ends, monotonic.
  for (int law = 0; law < KNOB_LAWS; law++) {
    srand(1);
    long changes = 0, unmoved = 0, reads = 0;
    for (uint32_t v = 0; v <= 4095; v += 7) {
      int32_t held = knob_hold(-1, noisy(v, 14));
      uint8_t cc = knob_cc_next(KNOB_CC_NONE, knob_pos((uint32_t) held), law);
      for (int i = 0; i < 400; i++) {
        int32_t const h2 = knob_hold(held, noisy(v, 14));
        uint8_t const c2 = knob_cc_next(cc, knob_pos((uint32_t) h2), law);
        changes += c2 != cc;
        unmoved += c2 != cc && h2 == held;
        held = h2;
        cc = c2;
        reads++;
      }
    }
    int mono = 1, ends = 1, seen = 0;
    for (int dir = 0; dir < 2; dir++) {
      int32_t held = -1;
      uint8_t cc = KNOB_CC_NONE, prev = dir ? 127 : 0;
      int got[128] = {0};
      for (int i = 0; i <= 4095; i++) {
        int const v = dir ? 4095 - i : i;
        held = knob_hold(held, noisy((uint32_t) v, 14));
        cc = knob_cc_next(cc, knob_pos((uint32_t) held), law);
        if (i > 64) mono &= dir ? cc <= prev : cc >= prev;   // past the first reads' noise
        prev = cc;
        got[cc] = 1;
      }
      ends &= cc == (dir ? 0 : 127);
      if (!dir) {
        for (int k = 0; k < 128; k++) seen += got[k];
      }
    }
    char name[80];
    snprintf(name, sizeof(name), "cc %s: still knob +/-14 counts%s; sweep ends 0 / 127", LAW[law],
             law == KNOB_LAW_ILOG ? ": CC only with the reading" : " no CC");
    check(name, (law == KNOB_LAW_ILOG ? unmoved : changes) == 0 && mono && ends,
          "%.0f CC changes, %.0f of 128 values on the way up", changes, seen);
    if (law == KNOB_LAW_ILOG) {
      printf("    ilog still knob: %ld CC changes in %ld reads (one per %.0f s per knob), all with a held-reading step\n",
             changes, reads, changes ? reads * 0.019 / changes : 0.0);
    }
  }
}

// 0.4.0 settings `rtna` / `rtnb`: which source feeds each return.
static void test_return_sources(void) {
  static const char *const SRC[4] = {"", "jack", "usb", "both"};
  uint32_t pos[MIX_KNOBS];
  mix_t m;
  int ok_all = 1;
  for (int r = 0; r < 2; r++) {
    memset(adc, 0, sizeof(adc));
    memset(host, 0, sizeof(host));
    fill_sine(4 + r, 0.3);                                                                   // the RTN jack
    for (int f = 0; f < N; f++) host[f][r] = (int32_t) lround(0.2 * 8388607.0 * cos(2 * M_PI * 3 * f / N));   // host
    knobs(pos, 0, 1, 1, r == 0 ? 1 : 0, r == 1 ? 1 : 0, 1);
    for (int src = MIX_RTN_JACK; src <= MIX_RTN_BOTH; src++) {
      uint8_t s2[2] = {MIX_RTN_BOTH, MIX_RTN_BOTH};
      s2[r] = (uint8_t) src;
      run_settled_with(pos, &m, KNOB_LAW_LIN, s2);
      double e = 0;
      for (int f = 0; f < N; f++) {
        double const x = ((src & MIX_RTN_JACK) ? adc[f][4 + r] : 0) + ((src & MIX_RTN_USB) ? host[f][r] : 0);
        double const d = fabs(out[f][MIX_MAIN] - TRIM * x);
        if (d > e) e = d;
      }
      int const sends0 = err_vs(MIX_SEND_A, 0, 0, -1) == 0 && err_vs(MIX_SEND_B, 0, 0, -1) == 0;
      char name[80];
      snprintf(name, sizeof(name), "rtn%c %s: OUT = %s, sends silent", r ? 'b' : 'a', SRC[src],
               src == MIX_RTN_JACK ? "jack" : src == MIX_RTN_USB ? "host channel" : "jack + host channel");
      check(name, e <= 1.0 && sends0, "max error %.2f codes%.0s", e, 0);
      ok_all &= e <= 1.0;
    }
  }
  // One return's source does not change the other's: RTN A usb, RTN B jack together.
  memset(adc, 0, sizeof(adc));
  memset(host, 0, sizeof(host));
  fill_sine(4, 0.3);
  fill_sine(5, 0.2);
  for (int f = 0; f < N; f++) {
    host[f][0] = (int32_t) lround(0.1 * 8388607.0 * cos(2 * M_PI * f / N));
    host[f][1] = (int32_t) lround(0.25 * 8388607.0 * sin(2 * M_PI * 5 * f / N));
  }
  knobs(pos, 0, 0, 0, 1, 1, 1);
  uint8_t const s3[2] = {MIX_RTN_USB, MIX_RTN_JACK};
  run_settled_with(pos, &m, KNOB_LAW_LIN, s3);
  double e = 0;
  for (int f = 0; f < N; f++) {
    double const d = fabs(out[f][MIX_MAIN] - TRIM * (host[f][0] + adc[f][5]));
    if (d > e) e = d;
  }
  check("rtna usb + rtnb jack at once: OUT = host RTN A + RTN B jack", e <= 1.0 && ok_all, "max error %.2f codes%.0s",
        e, 0);
}

int main(void) {
  test_mix();
  test_smoothing();
  test_knobs();
  test_pot_law();
  test_cc_law();
  test_return_sources();
  printf("%s: %d failure(s)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
