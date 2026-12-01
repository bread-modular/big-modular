#include "mixer.h"

// a x b x trim for two knob positions (0..2^16 each) -> Q30
static int32_t gain2(uint32_t a, uint32_t b) {
  return (int32_t) (((uint64_t) a * b * (uint64_t) MIX_TRIM_Q30) >> 32);
}

void mix_targets(uint32_t const pos[MIX_KNOBS], int32_t tgt[MIX_GAINS]) {
  uint32_t const main = pos[KNOB_MAIN];
  for (int c = 0; c < MIX_CHANNELS; c++) {
    uint32_t const vol = pos[3 * c];
    tgt[G_MAIN_CH1 + c] = gain2(vol, main);
    tgt[G_A_CH1 + c] = gain2(vol, pos[3 * c + 1]);
    tgt[G_B_CH1 + c] = gain2(vol, pos[3 * c + 2]);
  }
  tgt[G_MAIN_RTN_A] = gain2(pos[KNOB_RTN_A], main);
  tgt[G_MAIN_RTN_B] = gain2(pos[KNOB_RTN_B], main);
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

void mix_run(mix_t *m, int32_t const tgt[MIX_GAINS], int32_t const adc[][MIX_ADC], int32_t const host_rtn[][2],
             int32_t out[][MIX_OUTS], int n) {
  int32_t g[MIX_GAINS];
  for (int k = 0; k < MIX_GAINS; k++) g[k] = m->g[k];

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
    main += (int64_t) (x[4] + host_rtn[f][0]) * g[G_MAIN_RTN_A];
    main += (int64_t) (x[5] + host_rtn[f][1]) * g[G_MAIN_RTN_B];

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

uint8_t knob_cc(uint32_t pos) {
  return (uint8_t) ((pos * 127u + KNOB_POS_ONE / 2) / KNOB_POS_ONE);
}

uint8_t knob_cc_next(uint8_t last, uint32_t pos) {
  if (pos == 0) return 0;
  if (pos >= KNOB_POS_ONE) return 127;
  if (last == KNOB_CC_NONE) return knob_cc(pos);
  int32_t const exact = (int32_t) ((pos * 127u) >> 8);   // CC x 256
  int32_t const d = exact - (int32_t) last * 256;
  if (d > -192 && d < 192) return last;
  return knob_cc(pos);
}
