// The MULTI-MIX mix, as modules/4mix (unity gain at full CW, sends post-fader):
//
//   SEND A = sum(IN n x VOL n x SEND A n)            n = 1..4
//   SEND B = sum(IN n x VOL n x SEND B n)
//   OUT    = MAIN x (sum(IN n x VOL n) + RTN A x RETURN A + RTN B x RETURN B)
//   RTN A  = the RTN A jack and / or the host's RTN A channel (RTN B alike),
//            per return source setting (MIX_RTN_*, default the jack only since 0.4.1)
//
// Knob law (setting `pot`, 0.4.0): linear (the 50k B pots, user 2026-12-01):
// gain = knob position p, or log (audio taper): gain = p^3; 0 at fully CCW
// (exact silence), 1 at fully CW either way. Each path is also scaled by
// the nominal input / output full scales (7.07 V / 7.2 V, audio.h), so 1 V at
// a jack comes out as 1 V (not calibrated). The returns are not in the sends.
//
// Plain C without hardware access, so tools/test_mixer.c runs it on the PC.
#ifndef MIXER_H_
#define MIXER_H_

#include <stdbool.h>
#include <stdint.h>

// Knobs in mux order (docs/research.md section 3): the 74HC4067 input number.
enum {
  KNOB_CH1_VOL, KNOB_CH1_SEND_A, KNOB_CH1_SEND_B,
  KNOB_CH2_VOL, KNOB_CH2_SEND_A, KNOB_CH2_SEND_B,
  KNOB_CH3_VOL, KNOB_CH3_SEND_A, KNOB_CH3_SEND_B,
  KNOB_CH4_VOL, KNOB_CH4_SEND_A, KNOB_CH4_SEND_B,
  KNOB_RTN_A, KNOB_RTN_B, KNOB_MAIN,
  MIX_KNOBS
};
#define KNOB_POS_ONE 65536u   // knob position 1.0 (fully CW), 0 = fully CCW

// Knob laws: the mix gains (setting `pot`: LIN or LOG) and the outgoing CC
// values (setting `cc`: all three). f(0) = 0 and f(1) = 1 for each.
enum {
  KNOB_LAW_LIN,    // f(p) = p
  KNOB_LAW_LOG,    // f(p) = p^3 (audio taper: 0.125 = -18 dB at 50 %)
  KNOB_LAW_ILOG,   // f(p) = cbrt(p) (inverse log: 0.79 at 50 %; CC only)
  KNOB_LAWS
};
// f(position) for a position 0..KNOB_POS_ONE, Q30 (0..1 << 30).
uint32_t knob_law_q30(uint32_t pos, int law);

// Return sources (settings `rtna` / `rtnb`): bit 0 the RTN jack, bit 1 the
// host's RTN channel.
enum { MIX_RTN_JACK = 1, MIX_RTN_USB = 2, MIX_RTN_BOTH = 3 };

// Mixer inputs: ADC 1-6 (IN 1-4, RTN A, RTN B) and the host's RTN A / RTN B.
#define MIX_CHANNELS 4
#define MIX_ADC      6
// Outputs: SEND A, SEND B, OUT (MAIN).
enum { MIX_SEND_A, MIX_SEND_B, MIX_MAIN, MIX_OUTS };

// Path gains, Q30: per channel VOL x MAIN, VOL x SEND A, VOL x SEND B, then
// RETURN A x MAIN, RETURN B x MAIN (each with the full-scale trim).
enum {
  G_MAIN_CH1 = 0, G_A_CH1 = MIX_CHANNELS, G_B_CH1 = 2 * MIX_CHANNELS,
  G_MAIN_RTN_A = 3 * MIX_CHANNELS, G_MAIN_RTN_B, MIX_GAINS
};
#define MIX_GAIN_ONE (1 << 30)
// Input code -> output code at unity: 7070 / 7200 (audio.h full scales), Q30.
#define MIX_TRIM_Q30 1054354819   // round(2^30 * 7070 / 7200)
// Gain smoothing: one-pole per sample toward the knob gains, 256 samples
// (5.3 ms at 48 kHz), so knob steps make no zipper noise.
#define MIX_SMOOTH_SHIFT 8

typedef struct {
  int32_t g[MIX_GAINS];        // gains now, Q30
  uint32_t clips[MIX_OUTS];    // samples clipped to full scale, per output
  int32_t peak[MIX_OUTS];      // largest |sample| out since the caller cleared it
} mix_t;

// Gains at rest for the knob positions (0..KNOB_POS_ONE each) under knob law
// `law` (KNOB_LAW_LIN / KNOB_LAW_LOG).
void mix_targets(uint32_t const pos[MIX_KNOBS], int law, int32_t tgt[MIX_GAINS]);
// `n` frames: adc[f][0..5] 24-bit ADC codes, host_rtn[f][0..1] the host's RTN A /
// RTN B (24-bit), out[f][MIX_*] 24-bit DAC codes (clipped, counted). The gains
// move toward `tgt` sample by sample. rtn_src[0..1]: MIX_RTN_* of RTN A / RTN B
// (which of jack / host channel feed that return).
void mix_run(mix_t *m, int32_t const tgt[MIX_GAINS], uint8_t const rtn_src[2], int32_t const adc[][MIX_ADC],
             int32_t const host_rtn[][2], int32_t out[][MIX_OUTS], int n);

// Knob reading: averaged 12-bit ADC value (x 16) -> held value
// with hysteresis -> position with a dead zone at each end, so fully CCW is 0
// (silent) and fully CW is 1 despite the ADC noise and the pot end resistance.
#define KNOB_RAW_MAX   (4095u * 16u)
#define KNOB_HYST      (8u * 16u)      // 8 ADC counts
#define KNOB_RAW_LO    (48u * 16u)     // below: position 0
#define KNOB_RAW_HI    (4047u * 16u)   // above: position 1
// New held value for an averaged reading (`held` < 0: none yet).
int32_t knob_hold(int32_t held, uint32_t raw);
uint32_t knob_pos(uint32_t held);
// 7-bit MIDI CC value of a position under CC law `law` (KNOB_LAW_*):
// round(127 x f(p)), exact (integer), so the ends are 0 and 127.
uint8_t knob_cc(uint32_t pos, int law);
// CC value to send for a position after `last` (KNOB_CC_NONE: none yet): it
// moves on only when 127 x f(p) is 0.75 of a CC step away from `last`, so
// read noise at a step boundary does not toggle it; the ends (0 / 1) always
// give 0 / 127.
#define KNOB_CC_NONE 0xFF
uint8_t knob_cc_next(uint8_t last, uint32_t pos, int law);
// MAIN sends no CC; turning it sends every other knob's. True when `pos` is
// 1/64 of the travel (about 64 ADC counts, far above the read noise) or more
// away from `*ref`, which then becomes `pos`.
#define KNOB_SYNC_STEP (KNOB_POS_ONE / 64)
bool knob_sync_moved(uint32_t *ref, uint32_t pos);

#endif
