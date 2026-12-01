// MIDI 1.0 byte stream -> USB-MIDI 1.0 event packets (USB MIDI 1.0 spec section 4),
// hardware-free so the PC test (../../tools/test_midi_stream.c) runs it:
// running status, real-time bytes inside other messages, system common, SysEx
// in three-byte packets. Undefined status bytes (F4, F5, F9, FD) and data bytes
// without a status are dropped; a SysEx cut by a status byte is closed with F7.
#ifndef MIDI_STREAM_H_
#define MIDI_STREAM_H_

#include <stdbool.h>
#include <stdint.h>

// One packet: CIN (code index number) and its three bytes (unused ones 0).
typedef void (*midi_emit_fn)(uint8_t cin, uint8_t b0, uint8_t b1, uint8_t b2);

typedef struct {
  uint8_t running;      // running status of a channel voice message, 0 = none
  uint8_t msg[3];       // status + data bytes of the message being collected
  uint8_t msg_len, msg_need;
  uint8_t sx[3];        // SysEx bytes not sent yet
  uint8_t sx_len;
  bool in_sysex;
} midi_stream_t;

void midi_stream_byte(midi_stream_t *st, uint8_t b, midi_emit_fn emit);

// Host -> device: SysEx messages out of USB-MIDI 1.0 packets (CIN 4 start /
// continue, CIN 5 / 6 / 7 end with 1 / 2 / 3 bytes). A message longer than
// MIDI_SYSEX_MAX bytes is skipped; real-time packets (CIN F) inside one are
// ignored, any other packet ends it unfinished.
#define MIDI_SYSEX_MAX 16
typedef struct {
  uint8_t buf[MIDI_SYSEX_MAX];
  uint8_t len;
  bool on, overflow;
} midi_sysex_t;
// The packet `p`; returns the length of the message in s->buf (F0 .. F7) when
// `p` completes one, else 0.
uint32_t midi_sysex_packet(midi_sysex_t *s, const uint8_t p[4]);

// Multi-Mix SysEx (manufacturer ID 7D, non-commercial): "send every knob's CC
// now", on the Knobs port. tools/monitor sends it when it opens the port.
#define MIDI_SYSEX_KNOB_DUMP {0xF0, 0x7D, 0x4D, 0x4D, 0x01, 0xF7}

#endif
