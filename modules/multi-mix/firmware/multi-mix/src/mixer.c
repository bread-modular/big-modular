#include "mixer.h"

// Largest r with r^3 <= x (x < 2^63), by bisection: 22 steps.
static uint32_t icbrt_floor(uint64_t x) {
  uint32_t lo = 0, hi = 1u << 21;   // (2^21)^3 = 2^63 > x
  while (hi - lo > 1) {
    uint32_t const mid = (lo + hi) / 2;
    if ((uint64_t) mid * mid * mid <= x) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return lo;
}

uint32_t knob_law_q30(uint32_t pos, int law) {
  if (pos >= KNOB_POS_ONE) return 1u << 30;
  uint64_t const p = pos;
  switch (law) {
    case KNOB_LAW_LOG:   // p^3: (pos / 2^16)^3 x 2^30 = pos^3 / 2^18, rounded
      return (uint32_t) ((p * p * p + (1u << 17)) >> 18);
    case KNOB_LAW_ILOG:  // cbrt(pos / 2^16) x 2^20 = cbrt(pos x 2^44), then x 2^10
      return icbrt_floor(p << 44) << 10;
    default:
      return (uint32_t) (p << 14);
  }
}

// f(a) x f(b) x trim, Q30
static int32_t gain2(uint32_t fa, uint32_t fb) {
  uint64_t const g = ((uint64_t) fa * fb) >> 30;
  return (int32_t) ((g * (uint64_t) MIX_TRIM_Q30) >> 30);
}

void mix_targets(uint32_t const pos[MIX_KNOBS], int law, int32_t tgt[MIX_GAINS]) {
  if (law != KNOB_LAW_LOG) law = KNOB_LAW_LIN;   // the mix has no inverse law
  uint32_t f[MIX_KNOBS];
  for (int k = 0; k < MIX_KNOBS; k++) f[k] = knob_law_q30(pos[k], law);
  uint32_t const main = f[KNOB_MAIN];
  for (int c = 0; c < MIX_CHANNELS; c++) {
    uint32_t const vol = f[3 * c];
    tgt[G_MAIN_CH1 + c] = gain2(vol, main);
    tgt[G_A_CH1 + c] = gain2(vol, f[3 * c + 1]);
    tgt[G_B_CH1 + c] = gain2(vol, f[3 * c + 2]);
  }
  tgt[G_MAIN_RTN_A] = gain2(f[KNOB_RTN_A], main);
  tgt[G_MAIN_RTN_B] = gain2(f[KNOB_RTN_B], main);
}

static inline __attribute__((always_inline)) int32_t out24(mix_t *m, int k, int64_t acc) {
  int64_t v = (acc + (1 << 29)) >> 30;
  if (v > 0x7FFFFF) {
    v = 0x7FFFFF;
    m->clips[k]++;
  } else if (v < -0x800000) {
    v = -0x800000;
    m->clips[k]++;
  }
  int32_t const a = v < 0 ? (int32_t) -v : (int32_t) v;
  if (a > m->peak[k]) m->peak[k] = a;
  return (int32_t) v;
}

void mix_run(mix_t *m, int32_t const tgt[MIX_GAINS], uint8_t const rtn_src[2], int32_t const adc[][MIX_ADC],
             int32_t const host_rtn[][2], int32_t out[][MIX_OUTS], int n) {
  int32_t g[MIX_GAINS];
  for (int k = 0; k < MIX_GAINS; k++) g[k] = m->g[k];
  // Return sources as masks: all ones = that source feeds the return.
  int32_t const jack_a = (rtn_src[0] & MIX_RTN_JACK) ? -1 : 0, usb_a = (rtn_src[0] & MIX_RTN_USB) ? -1 : 0;
  int32_t const jack_b = (rtn_src[1] & MIX_RTN_JACK) ? -1 : 0, usb_b = (rtn_src[1] & MIX_RTN_USB) ? -1 : 0;

  for (int f = 0; f < n; f++) {
    // One-pole toward the knob gains. The arithmetic shift rounds down, so a
    // falling gain reaches its target exactly (0 = silence).
    for (int k = 0; k < MIX_GAINS; k++) g[k] += (tgt[k] - g[k]) >> MIX_SMOOTH_SHIFT;

    int32_t const *const x = adc[f];
    int64_t send_a = 0, send_b = 0, main = 0;
    for (int c = 0; c < MIX_CHANNELS; c++) {
      main += (int64_t) x[c] * g[G_MAIN_CH1 + c];
      send_a += (int64_t) x[c] * g[G_A_CH1 + c];
      send_b += (int64_t) x[c] * g[G_B_CH1 + c];
    }
    main += (int64_t) ((x[4] & jack_a) + (host_rtn[f][0] & usb_a)) * g[G_MAIN_RTN_A];
    main += (int64_t) ((x[5] & jack_b) + (host_rtn[f][1] & usb_b)) * g[G_MAIN_RTN_B];

    out[f][MIX_SEND_A] = out24(m, MIX_SEND_A, send_a);
    out[f][MIX_SEND_B] = out24(m, MIX_SEND_B, send_b);
    out[f][MIX_MAIN] = out24(m, MIX_MAIN, main);
  }
  for (int k = 0; k < MIX_GAINS; k++) m->g[k] = g[k];
}

int32_t knob_hold(int32_t held, uint32_t raw) {
  if (held < 0) return (int32_t) raw;
  uint32_t const h = (uint32_t) held;
  if (raw > h + KNOB_HYST || raw + KNOB_HYST < h) return (int32_t) raw;
  // Settle onto the end stops, so the ends are reached despite the hysteresis.
  if (raw <= KNOB_RAW_LO || raw >= KNOB_RAW_HI) return (int32_t) raw;
  return held;
}

uint32_t knob_pos(uint32_t held) {
  if (held <= KNOB_RAW_LO) return 0;
  if (held >= KNOB_RAW_HI) return KNOB_POS_ONE;
  return (uint32_t) (((uint64_t) (held - KNOB_RAW_LO) * KNOB_POS_ONE + (KNOB_RAW_HI - KNOB_RAW_LO) / 2) /
                     (KNOB_RAW_HI - KNOB_RAW_LO));
}

// round(127 x f(p)), p = pos / 2^16, in integers (round half up).
uint8_t knob_cc(uint32_t pos, int law) {
  if (pos >= KNOB_POS_ONE) return 127;
  uint64_t const p = pos;
  switch (law) {
    case KNOB_LAW_LOG:   // 127 x pos^3 / 2^48
      return (uint8_t) ((127u * p * p * p + (1ull << 47)) >> 48);
    case KNOB_LAW_ILOG: {
      // n = round(127 x cbrt(t)), t = pos / 2^16: the smallest n with
      // 127 x cbrt(t) < n + 0.5, i.e. (2n + 1)^3 x 2^16 > 8 x 127^3 x pos.
      uint64_t const x = 8ull * 127 * 127 * 127 * p;
      uint8_t n = 0;
      while (n < 127) {
        uint64_t const k = 2u * n + 1u;
        if ((k * k * k << 16) > x) break;
        n++;
      }
      return n;
    }
    default:
      return (uint8_t) ((pos * 127u + KNOB_POS_ONE / 2) / KNOB_POS_ONE);
  }
}

uint8_t knob_cc_next(uint8_t last, uint32_t pos, int law) {
  if (pos == 0) return 0;
  if (pos >= KNOB_POS_ONE) return 127;
  if (last == KNOB_CC_NONE) return knob_cc(pos, law);
  int32_t const exact = (int32_t) (((uint64_t) knob_law_q30(pos, law) * 127u * 256u) >> 30);   // CC x 256
  int32_t const d = exact - (int32_t) last * 256;
  if (d > -192 && d < 192) return last;
  return knob_cc(pos, law);
}

bool knob_sync_moved(uint32_t *ref, uint32_t pos) {
  uint32_t const d = pos > *ref ? pos - *ref : *ref - pos;
  if (d < KNOB_SYNC_STEP) return false;
  *ref = pos;
  return true;
}
