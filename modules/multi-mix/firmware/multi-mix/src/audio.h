// USB audio <-> TDM data path: codec + TDM start / recovery, the UAC2 streams
// with their buffers and feedback, the mixer (mixer.h: SEND A / SEND B / OUT
// from the inputs, the returns and the host's RTN A / RTN B, with the knobs),
// the jack outputs (codec DAC per jack; USB 1 / USB 2 play host channels 1 / 2),
// test signals on the outputs and meters.
#ifndef AUDIO_H_
#define AUDIO_H_

#include <stdbool.h>
#include <stdint.h>

#include "audio_config.h"
#include "dcd_capture.h"
#include "tdm.h"

// Jack level at full scale, millivolts (docs/research.md section 2, nominal):
// IN +/-7.07 V (driver gain 0.2 into the ADC's +/-1.414 V), OUT +/-7.2 V
// (DAC 8 Vpp differential x 27k / 15k).
#define AUDIO_IN_FS_MV   7070
#define AUDIO_OUT_FS_MV  7200
#define AUDIO_FS_CODE    (1 << 23)   // 24-bit full scale

// Jack outputs in panel order, and the codec DAC behind each (D4a): SEND A =
// VOUT5, SEND B = VOUT3, OUT (MAIN) = VOUT4, USB 1 = VOUT1, USB 2 = VOUT2.
enum { JACK_SEND_A, JACK_SEND_B, JACK_MAIN, JACK_USB1, JACK_USB2, AUDIO_JACK_OUTS };
extern const char *const audio_jack_name[AUDIO_JACK_OUTS];

void audio_init(void);
// Main loop: (re)starts codec + TDM, finds the frame position, recovers from errors.
void audio_task(void);
// Restart codec + TDM from scratch, with the codec held in reset for `hold_ms` first.
void audio_restart(uint32_t hold_ms);
// The IN ring as scratch memory (console `blwrite`): with `len` set only its
// size; with NULL the audio stops for up to a minute (audio_restart(0) ends it)
// and the memory is returned.
void *audio_scratch(uint32_t *len);

typedef enum {
  AUDIO_STOPPED,     // codec not running (see last_error), retrying
  AUDIO_SETTLING,    // clocks running, waiting for the ADC to send data
  AUDIO_ALIGNING,    // measuring the frame position
  AUDIO_RUNNING,     // frame position known: audio passes
} audio_state_t;

const char *audio_state_name(audio_state_t s);

typedef struct {
  bool streaming;
  bool primed;                     // playing / sending audio (not filling)
  uint16_t level, target;          // buffer, frames
  uint16_t level_min, level_max;   // since the previous audio_get_status()
  uint32_t rate;                   // 16.16 samples per microframe: OUT feedback, IN packet size
  uint32_t underruns, overruns;
} audio_stream_t;

typedef struct {
  audio_state_t state;
  uint32_t restarts;
  const char *last_error;
  audio_stream_t out, in;
  uint8_t out_target_ms;           // AUDIO_TARGET_MS, more after OUT underruns
} audio_status_t;

// Stream levels min / max restart with every call.
void audio_get_status(audio_status_t *st);
audio_state_t audio_get_state(void);

// Output sources, per jack output (JACK_*): the normal signal (default), a DC
// level (24-bit code), or a 1 kHz sine at half scale.
typedef enum { GEN_OFF, GEN_DC, GEN_SINE } gen_mode_t;
void audio_gen_set(int ch, gen_mode_t mode, int32_t value);
gen_mode_t audio_gen_mode(int ch);
int32_t audio_gen_value(int ch);

// Meters since the previous call: inputs, ADC codes (ADC 1-6 = IN 1-4, RTN A,
// RTN B); the largest |code| sent to each jack output (JACK_*).
typedef struct {
  int32_t in_mean[AUDIO_IN_CHANNELS], in_min[AUDIO_IN_CHANNELS], in_max[AUDIO_IN_CHANNELS];
  int32_t out_peak[AUDIO_JACK_OUTS];
  uint32_t frames;
} audio_meter_t;

void audio_take_meter(audio_meter_t *m);

// Mixer counters since the reset: samples clipped per mixer output (SEND A,
// SEND B, OUT), TX blocks mixed without their ADC block (tdm.h pairing).
typedef struct {
  uint32_t clips[3];
  uint32_t no_input;
} audio_mix_status_t;

void audio_get_mix_status(audio_mix_status_t *st);

// Completed iso transactions per endpoint (OUT data, IN data, feedback) and
// the packets missing between them, counted from the microframe number, since
// the previous call; missed_total since the reset.
typedef struct {
  uint32_t packets[3], missed[3], missed_total[3];
} audio_iso_stats_t;

void audio_take_iso_stats(audio_iso_stats_t *s);
// Diagnostics (console `misses`): the captured USB events up to the first
// missed iso packet since the last call (AUDIO_MISS_TRACE entries, oldest
// first), its endpoint (0 OUT, 1 IN, 2 feedback) and the microframe step.
#define AUDIO_MISS_TRACE 16
bool audio_take_miss_trace(dcd_trace_t *t, int *ep, uint16_t *step);

// Code <-> millivolts at the jack (nominal full scales above).
int32_t audio_out_mv_to_code(int32_t mv);
int32_t audio_out_code_to_mv(int32_t code);
int32_t audio_in_code_to_mv(int32_t code);

#endif
