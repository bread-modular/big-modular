// The 15 knobs: RV09 50k B pots through the 74HC4067 (MUX_S0-S3 = PC2, PC3,
// PA0, PA1; COM -> R61 1k -> PC1 = ADC_IN11), in mux order (mixer.h KNOB_*).
// Read in the main loop, one knob after the other with 1 ms for the mux to
// settle (each knob about every 19 ms), 32 ADC reads averaged, hysteresis, end
// dead zones and CC hysteresis (mixer.c); the positions go to
// the mixer (audio.c) and, on change, to the host as MIDI CCs on the Knobs port:
// mixer channel n on MIDI channel n with VOL = CC7 (channel volume), SEND A =
// CC91, SEND B = CC93; MIDI channel 5: RETURN A = CC91, RETURN B = CC93. MAIN has no
// CC: turning it sends the other 14, so the host learns where the knobs are.
// A changed knob waits as one value (its latest) until the host reads the
// port, so nothing old piles up; all 14 go out when a program opens the port
// (midi.c) or the host asks for them (knobs_request_dump).
// A knob can be set from the console instead of its pot (bench tests).
#ifndef KNOBS_H_
#define KNOBS_H_

#include <stdbool.h>
#include <stdint.h>

#include "mixer.h"

void knobs_init(void);
void knobs_task(void);

// Positions (0..KNOB_POS_ONE) the mixer uses: the pot, or the console's value.
extern volatile uint32_t knob_positions[MIX_KNOBS];

extern const char *const knob_name[MIX_KNOBS];
// Knob by console name (`1v`, `ch1vol`, `2a`, `ch2senda`, `3b`, `rtna`, `ra`,
// `main`, ...; case, '-' and '_' ignored); -1 if none.
int knobs_parse(const char *name);
// Set a knob from the console (`pos` 0..KNOB_POS_ONE) or back to its pot (`pos` < 0).
void knobs_override(int k, int32_t pos);
// Knobs set from the console.
int knobs_overridden(void);

typedef struct {
  uint16_t raw;          // last averaged ADC reading, 12-bit
  uint16_t lo, hi;       // single ADC reads of that knob since the last knobs_get()
  uint32_t pos;          // position in use
  bool overridden;
  uint8_t cc;            // last CC value sent (or taken as the start value); KNOB_CC_NONE: no CC (MAIN)
} knob_info_t;

void knobs_get(knob_info_t info[MIX_KNOBS]);
// The host asked for every knob's CC (MIDI_SYSEX_KNOB_DUMP) or opened the
// port (midi.c): all 14 (not MAIN) go out with their current values.
void knobs_request_dump(void);
// CC messages sent since the start; CC values replaced by a newer one before
// they went out (no program reading the port); dumps sent (port opens, requests, MAIN moves).
extern uint32_t knobs_cc_sent, knobs_cc_merged, knobs_dumps;

#endif
