// MIDI: the MIDI IN jack (USART1 RX on PA10, 31250 baud, not inverted;
// docs/research.md section 11) forwarded to the host as USB-MIDI on its own
// cable, and the knob CCs (knobs.c) on the other. From the host only the knob
// dump request (MIDI_SYSEX_KNOB_DUMP, midi_stream.h) is used; the rest is
// counted and dropped.
//
// Nothing piles up while no program reads the ports (Linux polls the endpoint
// only while one is open): the knobs send only when the endpoint has no
// transfer waiting (a changed knob keeps just its latest value meanwhile), and
// jack messages are dropped once a transfer has waited HOST_IDLE_MS. An empty
// (zero-length) transfer keeps the endpoint probed while nothing else goes out;
// when the host takes one after not reading (a program opened the port), every
// knob's CC goes out (knobs_request_dump).
#ifndef MIDI_H_
#define MIDI_H_

#include <stdbool.h>
#include <stdint.h>

void midi_init(void);
// Main loop: parses the jack bytes into USB-MIDI packets, drains the host's.
void midi_task(void);
// True when the knobs may send: configured and no transfer waiting on the
// MIDI IN endpoint.
bool midi_knobs_ready(void);
// Writes up to `n` USB-MIDI packets (knobs cable) when midi_knobs_ready();
// returns how many went into the FIFO.
uint32_t midi_knobs_write(const uint8_t packets[][4], uint32_t n);
// The host took a MIDI IN transfer within the last HOST_IDLE_MS (none since the
// mount: not reading).
bool midi_host_reading(void);

// Console: one status line, and the last bytes from the jack.
void midi_print_status(void);
void midi_print_last(void);

#endif
