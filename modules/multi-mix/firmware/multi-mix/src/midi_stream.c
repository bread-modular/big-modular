#include "midi_stream.h"

// SysEx bytes go out three at a time (CIN 4); the end (F7) with the bytes
// before it as CIN 5 / 6 / 7.
static void sysex_byte(midi_stream_t *st, uint8_t b, midi_emit_fn emit) {
  st->sx[st->sx_len++] = b;
  if (b == 0xF7) {
    uint8_t const n = st->sx_len;
    emit((uint8_t) (4 + n), st->sx[0], n > 1 ? st->sx[1] : 0, n > 2 ? st->sx[2] : 0);
    st->sx_len = 0;
    st->in_sysex = false;
  } else if (st->sx_len == 3) {
    emit(0x4, st->sx[0], st->sx[1], st->sx[2]);
    st->sx_len = 0;
  }
}

// Data bytes a status byte takes, -1 for the ones that are dropped (F4, F5, F7).
static int data_len(uint8_t status) {
  switch (status & 0xF0) {
    case 0xC0:
    case 0xD0: return 1;
    case 0xF0: break;
    default: return 2;
  }
  switch (status) {
    case 0xF1:
    case 0xF3: return 1;
    case 0xF2: return 2;
    case 0xF6: return 0;
    default: return -1;
  }
}

static void message_done(midi_stream_t *st, midi_emit_fn emit) {
  uint8_t const s = st->msg[0], n = st->msg_len;
  // channel voice: CIN = the status nibble; system common by its length
  uint8_t const cin = s < 0xF0 ? (uint8_t) (s >> 4) : n == 1 ? 0x5 : n == 2 ? 0x2 : 0x3;
  emit(cin, s, n > 1 ? st->msg[1] : 0, n > 2 ? st->msg[2] : 0);
  st->msg_len = s < 0xF0 ? 1 : 0;   // running status keeps the status byte
}

void midi_stream_byte(midi_stream_t *st, uint8_t b, midi_emit_fn emit) {
  if (b >= 0xF8) {   // real time: at once, even inside another message
    if (b != 0xF9 && b != 0xFD) emit(0xF, b, 0, 0);
    return;
  }
  if (b & 0x80) {
    if (st->in_sysex) {
      sysex_byte(st, 0xF7, emit);   // F7 ends it; any other status cuts it
      if (b == 0xF7) return;
    }
    if (b == 0xF0) {
      st->in_sysex = true;
      st->running = 0;
      st->msg_len = 0;
      sysex_byte(st, b, emit);
      return;
    }
    int const need = data_len(b);
    if (need < 0) {   // undefined, or an F7 outside a SysEx
      st->running = 0;
      st->msg_len = 0;
      return;
    }
    st->running = b < 0xF0 ? b : 0;   // system common cancels running status
    st->msg[0] = b;
    st->msg_len = 1;
    st->msg_need = (uint8_t) need;
    if (!need) message_done(st, emit);
    return;
  }
  // data byte
  if (st->in_sysex) {
    sysex_byte(st, b, emit);
    return;
  }
  if (!st->msg_len) {
    if (!st->running) return;   // no status to go with it
    st->msg[0] = st->running;
    st->msg_len = 1;
    st->msg_need = (uint8_t) data_len(st->running);
  }
  st->msg[st->msg_len++] = b;
  if (st->msg_len > st->msg_need) message_done(st, emit);
}

static void sysex_add(midi_sysex_t *s, uint8_t b) {
  if (s->len < MIDI_SYSEX_MAX) {
    s->buf[s->len++] = b;
  } else {
    s->overflow = true;
  }
}

uint32_t midi_sysex_packet(midi_sysex_t *s, const uint8_t p[4]) {
  uint8_t const cin = p[0] & 0x0Fu;
  uint8_t n;
  switch (cin) {
    case 0x4: n = 3; break;
    case 0x5: n = 1; break;
    case 0x6: n = 2; break;
    case 0x7: n = 3; break;
    case 0xF: return 0;   // real time (or a single byte): may sit inside a SysEx
    default: s->on = false; return 0;
  }
  if (cin == 0x5 && p[1] != 0xF7) return 0;   // single-byte system common
  if (p[1] == 0xF0) {
    s->on = true;
    s->overflow = false;
    s->len = 0;
  }
  if (!s->on) return 0;
  for (uint8_t i = 0; i < n; i++) sysex_add(s, p[1 + i]);
  if (cin == 0x4) return 0;
  s->on = false;
  if (s->overflow || s->len < 2 || s->buf[s->len - 1] != 0xF7) return 0;
  return s->len;
}
