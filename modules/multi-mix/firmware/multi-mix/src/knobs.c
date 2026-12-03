#include "knobs.h"

#include <string.h>

#include "board.h"
#include "midi.h"
#include "settings.h"
#include "usb_descriptors.h"

// ADC reads per knob, averaged (tools/test_mixer.c: with 32 the CC of a still
// knob holds at the read noise the bring-up saw on the grounded mux input).
#define READS 32

// The knobs with a CC: all but MAIN.
#define CC_KNOBS (((1u << MIX_KNOBS) - 1u) & ~(1u << KNOB_MAIN))

const char *const knob_name[MIX_KNOBS] = {
  "CH1 VOL", "CH1 SEND A", "CH1 SEND B", "CH2 VOL", "CH2 SEND A", "CH2 SEND B",
  "CH3 VOL", "CH3 SEND A", "CH3 SEND B", "CH4 VOL", "CH4 SEND A", "CH4 SEND B",
  "RETURN A", "RETURN B", "MAIN",
};

volatile uint32_t knob_positions[MIX_KNOBS];
uint32_t knobs_cc_sent, knobs_cc_merged, knobs_dumps;

static int32_t held[MIX_KNOBS];
static uint16_t raw_last[MIX_KNOBS], raw_lo[MIX_KNOBS], raw_hi[MIX_KNOBS];
static bool overridden[MIX_KNOBS];
static uint8_t cc_last[MIX_KNOBS];   // latest CC value of each knob (sent, or waiting in cc_pending)
static uint32_t cc_pending;          // knobs whose cc_last has not gone out yet (bit k)
static bool cc_live;   // after the first full scan: CCs go out on change
static volatile bool dump_req;       // every CC is to go out (midi.c, or MAIN moved)
static uint32_t main_ref;            // MAIN position at the last dump it made

// Scan state (main loop)
static int cur;
static bool converting;
static int nread;
static uint32_t sum, next_ms;
static uint16_t lo, hi;

static void mux_select(int n) {
  // MUX_S0-S3 = PC2, PC3, PA0, PA1 (BSHR: set in the low half, reset in the high half)
  GPIOC->BSHR = ((n & 1) ? GPIO_Pin_2 : (uint32_t) GPIO_Pin_2 << 16) | ((n & 2) ? GPIO_Pin_3 : (uint32_t) GPIO_Pin_3 << 16);
  GPIOA->BSHR = ((n & 4) ? GPIO_Pin_0 : (uint32_t) GPIO_Pin_0 << 16) | ((n & 8) ? GPIO_Pin_1 : (uint32_t) GPIO_Pin_1 << 16);
}

void knobs_init(void) {
  // ADC clock APB2 (HCLK / 2 = 72 MHz, board.c) / 6 = 12 MHz (<= 14 MHz).
  RCC_ADCCLKConfig(RCC_PCLK2_Div6);
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
  ADC_DeInit(ADC1);
  ADC_InitTypeDef a = {0};
  a.ADC_Mode = ADC_Mode_Independent;
  a.ADC_ScanConvMode = DISABLE;
  a.ADC_ContinuousConvMode = DISABLE;
  a.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
  a.ADC_DataAlign = ADC_DataAlign_Right;
  a.ADC_NbrOfChannel = 1;
  ADC_Init(ADC1, &a);
  // POT_ADC = PC1 = ADC_IN11. 71.5 + 12.5 cycles = 7 us per read; the source is
  // the 100n wiper cap behind the mux and R61 1k.
  ADC_RegularChannelConfig(ADC1, ADC_Channel_11, 1, ADC_SampleTime_71Cycles5);
  ADC_Cmd(ADC1, ENABLE);
  ADC_ResetCalibration(ADC1);
  while (ADC_GetResetCalibrationStatus(ADC1)) {
  }
  ADC_StartCalibration(ADC1);
  while (ADC_GetCalibrationStatus(ADC1)) {
  }

  for (int k = 0; k < MIX_KNOBS; k++) {
    held[k] = -1;
    raw_lo[k] = UINT16_MAX;
  }
  cur = 0;
  mux_select(0);
  next_ms = board_millis() + 1;
}

// MIDI channel (0-based) and CC number of a knob (not MAIN: it has none).
static void cc_of(int k, uint8_t *chan, uint8_t *num) {
  static const uint8_t cc_num[3] = {7, 91, 93};   // VOL, SEND A, SEND B
  if (k < 3 * MIX_CHANNELS) {
    *chan = (uint8_t) (k / 3);
    *num = cc_num[k % 3];
  } else {
    *chan = MIX_CHANNELS;   // MIDI channel 5
    *num = k == KNOB_RTN_A ? 91 : 93;
  }
}

// After each reading: a new CC value is marked to go out (cc_flush). MAIN has
// no CC: moving it sends all the others, so the host gets the knobs' state.
static void update_cc(int k) {
  if (k == KNOB_MAIN) {
    if (!cc_live) {
      main_ref = knob_positions[k];   // first scan: the start position
    } else if (knob_sync_moved(&main_ref, knob_positions[k])) {
      dump_req = true;
    }
    return;
  }
  uint8_t const v = knob_cc_next(cc_live ? cc_last[k] : KNOB_CC_NONE, knob_positions[k], settings.cc);
  if (!cc_live || v == cc_last[k]) {
    cc_last[k] = v;
    return;
  }
  cc_last[k] = v;
  if (cc_pending & (1u << k)) knobs_cc_merged++;   // an older value not sent yet: replaced
  cc_pending |= 1u << k;
}

// The waiting CCs, latest values, all in one USB transfer when the MIDI IN
// endpoint has none waiting (midi.h): while no program reads the port they
// stay here, one value per knob, instead of piling up in the USB FIFO.
static void cc_flush(void) {
  if (!cc_live) return;
  if (dump_req) {
    dump_req = false;
    cc_pending = CC_KNOBS;
    knobs_dumps++;
  }
  if (!cc_pending || !midi_knobs_ready()) return;
  uint8_t pk[MIX_KNOBS][4];
  int idx[MIX_KNOBS];
  uint32_t n = 0;
  for (int k = 0; k < MIX_KNOBS; k++) {
    if (!(cc_pending & (1u << k))) continue;
    uint8_t chan, num;
    cc_of(k, &chan, &num);
    pk[n][0] = (uint8_t) ((MIDI_CABLE_KNOBS << 4) | 0x0B);
    pk[n][1] = (uint8_t) (0xB0 | chan);
    pk[n][2] = num;
    pk[n][3] = cc_last[k];
    idx[n++] = k;
  }
  uint32_t const sent = midi_knobs_write(pk, n);
  for (uint32_t i = 0; i < sent; i++) cc_pending &= ~(1u << idx[i]);
  knobs_cc_sent += sent;
}

void knobs_request_dump(void) {
  dump_req = true;
}

static void knob_done(int k, uint32_t sum) {
  raw_last[k] = (uint16_t) ((sum + READS / 2) / READS);
  if (lo < raw_lo[k]) raw_lo[k] = lo;
  if (hi > raw_hi[k]) raw_hi[k] = hi;
  held[k] = knob_hold(held[k], (sum * 16u + READS / 2) / READS);   // 12 bits x 16
  if (!overridden[k]) knob_positions[k] = knob_pos((uint32_t) held[k]);
  update_cc(k);
}

void knobs_task(void) {
  cc_flush();
  if (!converting) {
    // The mux was switched after the previous knob: >= 1 ms to settle.
    if ((int32_t) (board_millis() - next_ms) < 0) return;
    converting = true;
    nread = 0;
    sum = 0;
    lo = UINT16_MAX;
    hi = 0;
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
    return;
  }
  if (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC)) return;
  uint16_t const v = ADC_GetConversionValue(ADC1);   // clears EOC
  sum += v;
  if (v < lo) lo = v;
  if (v > hi) hi = v;
  if (++nread < READS) {
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
    return;
  }
  converting = false;
  knob_done(cur, sum);
  if (++cur == MIX_KNOBS) {
    cur = 0;
    cc_live = true;
  }
  mux_select(cur);
  next_ms = board_millis() + 1;
}

void knobs_override(int k, int32_t pos) {
  if (k < 0 || k >= MIX_KNOBS) return;
  if (pos < 0) {
    overridden[k] = false;
    if (held[k] >= 0) knob_positions[k] = knob_pos((uint32_t) held[k]);
  } else {
    overridden[k] = true;
    knob_positions[k] = (uint32_t) pos > KNOB_POS_ONE ? KNOB_POS_ONE : (uint32_t) pos;
  }
}

int knobs_overridden(void) {
  int n = 0;
  for (int k = 0; k < MIX_KNOBS; k++) n += overridden[k];
  return n;
}

void knobs_get(knob_info_t info[MIX_KNOBS]) {
  for (int k = 0; k < MIX_KNOBS; k++) {
    info[k].raw = raw_last[k];
    info[k].lo = raw_lo[k] == UINT16_MAX ? raw_last[k] : raw_lo[k];
    info[k].hi = raw_lo[k] == UINT16_MAX ? raw_last[k] : raw_hi[k];
    info[k].pos = knob_positions[k];
    info[k].overridden = overridden[k];
    info[k].cc = k == KNOB_MAIN ? KNOB_CC_NONE : cc_last[k];
    raw_lo[k] = UINT16_MAX;
    raw_hi[k] = 0;
  }
}

int knobs_parse(const char *s) {
  char w[16];
  size_t n = 0;
  for (; *s && *s != ' '; s++) {
    if (*s == '-' || *s == '_') continue;
    if (n == sizeof(w) - 1) return -1;
    w[n++] = (char) (*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
  }
  w[n] = 0;
  if (!strcmp(w, "main") || !strcmp(w, "m")) return KNOB_MAIN;
  static const char *const rtn[] = {"rtn", "r", "return", "ret"};
  for (unsigned i = 0; i < sizeof(rtn) / sizeof(rtn[0]); i++) {
    size_t const l = strlen(rtn[i]);
    if (!strncmp(w, rtn[i], l) && w[l] && !w[l + 1]) {
      if (w[l] == 'a') return KNOB_RTN_A;
      if (w[l] == 'b') return KNOB_RTN_B;
    }
  }
  char const *p = w;
  if (!strncmp(p, "ch", 2)) p += 2;
  if (*p < '1' || *p > '0' + MIX_CHANNELS) return -1;
  int const c = *p++ - '1';
  if (!strcmp(p, "v") || !strcmp(p, "vol")) return 3 * c;
  if (!strcmp(p, "a") || !strcmp(p, "senda")) return 3 * c + 1;
  if (!strcmp(p, "b") || !strcmp(p, "sendb")) return 3 * c + 2;
  return -1;
}
