// PC test of the MIDI IN parser (multi-mix/src/midi_stream.c): byte streams in,
// the USB-MIDI 1.0 packets (CIN + 3 bytes) it must give out; and the host ->
// device SysEx assembler (the knob dump request).
//   cc -std=c11 -Wall -Wextra -I../multi-mix/src test_midi_stream.c ../multi-mix/src/midi_stream.c -o /tmp/t && /tmp/t
#include <stdio.h>
#include <string.h>

#include "midi_stream.h"

static unsigned char got[64][4];
static int ngot;

static void emit(uint8_t cin, uint8_t b0, uint8_t b1, uint8_t b2) {
  if (ngot < 64) {
    got[ngot][0] = cin;
    got[ngot][1] = b0;
    got[ngot][2] = b1;
    got[ngot][3] = b2;
  }
  ngot++;
}

static int failures;

// want: n packets of 4 bytes (CIN, b0, b1, b2)
static void check(const char *name, const unsigned char *in, int nin, const unsigned char (*want)[4], int nwant) {
  midi_stream_t st;
  memset(&st, 0, sizeof(st));
  ngot = 0;
  for (int i = 0; i < nin; i++) midi_stream_byte(&st, in[i], emit);
  int ok = ngot == nwant;
  for (int i = 0; ok && i < nwant; i++) ok = !memcmp(got[i], want[i], 4);
  printf("%-40s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) {
    failures++;
    printf("  got %d:", ngot);
    for (int i = 0; i < ngot && i < 64; i++) printf(" [%X %02X %02X %02X]", got[i][0], got[i][1], got[i][2], got[i][3]);
    printf("\n  want %d:", nwant);
    for (int i = 0; i < nwant; i++) printf(" [%X %02X %02X %02X]", want[i][0], want[i][1], want[i][2], want[i][3]);
    printf("\n");
  }
}

#define CHECK(name, in, want) check(name, in, (int) sizeof(in), want, (int) (sizeof(want) / 4))

// Host packets in; `want_at` = index of the packet that must complete a message
// equal to `want` (-1: none may complete).
static void check_sysex(const char *name, const unsigned char (*p)[4], int np, int want_at,
                        const unsigned char *want, int nwant) {
  midi_sysex_t s;
  memset(&s, 0, sizeof(s));
  int ok = 1;
  for (int i = 0; i < np; i++) {
    uint32_t const n = midi_sysex_packet(&s, p[i]);
    if (i == want_at) {
      ok &= n == (uint32_t) nwant && !memcmp(s.buf, want, (size_t) nwant);
    } else {
      ok &= n == 0;
    }
  }
  printf("%-40s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) failures++;
}

int main(void) {
  {
    static const unsigned char in[] = {0x90, 0x3C, 0x64, 0x80, 0x3C, 0x00};
    static const unsigned char want[][4] = {{0x9, 0x90, 0x3C, 0x64}, {0x8, 0x80, 0x3C, 0x00}};
    CHECK("note on / off", in, want);
  }
  {
    static const unsigned char in[] = {0xB2, 0x07, 0x40, 0x0A, 0x20, 0x5B, 0x7F};
    static const unsigned char want[][4] = {{0xB, 0xB2, 0x07, 0x40}, {0xB, 0xB2, 0x0A, 0x20}, {0xB, 0xB2, 0x5B, 0x7F}};
    CHECK("running status CC", in, want);
  }
  {
    static const unsigned char in[] = {0xC5, 0x10, 0x11, 0xD0, 0x40};
    static const unsigned char want[][4] = {{0xC, 0xC5, 0x10, 0}, {0xC, 0xC5, 0x11, 0}, {0xD, 0xD0, 0x40, 0}};
    CHECK("program change, running, pressure", in, want);
  }
  {
    static const unsigned char in[] = {0xE0, 0x00, 0x40};
    static const unsigned char want[][4] = {{0xE, 0xE0, 0x00, 0x40}};
    CHECK("pitch bend", in, want);
  }
  {
    static const unsigned char in[] = {0x90, 0x3C, 0xF8, 0x64, 0xFA, 0x3E, 0xFE, 0x70};
    static const unsigned char want[][4] = {
        {0xF, 0xF8, 0, 0}, {0x9, 0x90, 0x3C, 0x64}, {0xF, 0xFA, 0, 0}, {0xF, 0xFE, 0, 0}, {0x9, 0x90, 0x3E, 0x70}};
    CHECK("real time inside messages", in, want);
  }
  {
    static const unsigned char in[] = {0xF9, 0xFD, 0xF8};
    static const unsigned char want[][4] = {{0xF, 0xF8, 0, 0}};
    CHECK("undefined real time dropped", in, want);
  }
  {
    static const unsigned char in[] = {0xF2, 0x10, 0x20, 0xF1, 0x35, 0xF3, 0x02, 0xF6};
    static const unsigned char want[][4] = {
        {0x3, 0xF2, 0x10, 0x20}, {0x2, 0xF1, 0x35, 0}, {0x2, 0xF3, 0x02, 0}, {0x5, 0xF6, 0, 0}};
    CHECK("system common", in, want);
  }
  {
    static const unsigned char in[] = {0x90, 0x3C, 0x64, 0xF2, 0x00, 0x00, 0x3C, 0x00};
    static const unsigned char want[][4] = {{0x9, 0x90, 0x3C, 0x64}, {0x3, 0xF2, 0x00, 0x00}};
    CHECK("system common ends running status", in, want);
  }
  {
    static const unsigned char in[] = {0x3C, 0x64, 0x90, 0x3C, 0x64};
    static const unsigned char want[][4] = {{0x9, 0x90, 0x3C, 0x64}};
    CHECK("data without status dropped", in, want);
  }
  {
    static const unsigned char in[] = {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7};
    static const unsigned char want[][4] = {{0x4, 0xF0, 0x7E, 0x7F}, {0x7, 0x06, 0x01, 0xF7}};
    CHECK("SysEx 6 bytes", in, want);
  }
  {
    static const unsigned char in[] = {0xF0, 0x01, 0xF7, 0xF0, 0xF7, 0xF0, 0x01, 0x02, 0xF7};
    static const unsigned char want[][4] = {
        {0x7, 0xF0, 0x01, 0xF7}, {0x6, 0xF0, 0xF7, 0}, {0x4, 0xF0, 0x01, 0x02}, {0x5, 0xF7, 0, 0}};
    CHECK("SysEx 3 / 2 / 4 bytes (end CIN 7, 6, 5)", in, want);
  }
  {
    static const unsigned char in[] = {0xF0, 0x01, 0x02, 0xF8, 0x03, 0xF7};
    static const unsigned char want[][4] = {{0x4, 0xF0, 0x01, 0x02}, {0xF, 0xF8, 0, 0}, {0x6, 0x03, 0xF7, 0}};
    CHECK("real time inside SysEx", in, want);
  }
  {
    static const unsigned char in[] = {0xF0, 0x01, 0x90, 0x3C, 0x64};
    static const unsigned char want[][4] = {{0x7, 0xF0, 0x01, 0xF7}, {0x9, 0x90, 0x3C, 0x64}};
    CHECK("SysEx cut by a status byte", in, want);
  }
  {
    static const unsigned char in[] = {0xF7, 0xF4, 0x01, 0xF5, 0x90, 0x01, 0x02};
    static const unsigned char want[][4] = {{0x9, 0x90, 0x01, 0x02}};
    CHECK("stray F7, F4, F5 dropped", in, want);
  }
  {
    static const unsigned char in[] = {0x90, 0x3C, 0x80, 0x3C, 0x00};
    static const unsigned char want[][4] = {{0x8, 0x80, 0x3C, 0x00}};
    CHECK("message cut by a new status", in, want);
  }
  {
    static const unsigned char dump[] = MIDI_SYSEX_KNOB_DUMP;
    static const unsigned char p1[][4] = {{0x04, 0xF0, 0x7D, 0x4D}, {0x07, 0x4D, 0x01, 0xF7}};
    check_sysex("knob dump request (CIN 4 + 7)", p1, 2, 1, dump, 6);
    static const unsigned char p2[][4] = {{0x04, 0xF0, 0x7D, 0x4D}, {0x0F, 0xF8, 0, 0}, {0x07, 0x4D, 0x01, 0xF7}};
    check_sysex("real time inside the request", p2, 3, 2, dump, 6);
    static const unsigned char p3[][4] = {{0x04, 0xF0, 0x7D, 0x4D}, {0x0B, 0xB0, 0x07, 0x40}, {0x07, 0x4D, 0x01, 0xF7}};
    check_sysex("CC inside: cut, nothing complete", p3, 3, -1, dump, 6);
    static const unsigned char p4[][4] = {{0x0B, 0xB0, 0x07, 0x40}, {0x07, 0x4D, 0x01, 0xF7}};
    check_sysex("end without a start: nothing", p4, 2, -1, dump, 6);
    static const unsigned char p5[][4] = {
        {0x04, 0xF0, 1, 2}, {0x04, 3, 4, 5}, {0x04, 6, 7, 8}, {0x04, 9, 10, 11}, {0x04, 12, 13, 14}, {0x06, 15, 0xF7, 0}};
    check_sysex("17 bytes: too long, skipped", p5, 6, -1, dump, 6);
    static const unsigned char p6[][4] = {{0x04, 0xF0, 1, 2}, {0x04, 0xF0, 0x7D, 0x4D}, {0x07, 0x4D, 0x01, 0xF7}};
    check_sysex("a new F0 restarts the message", p6, 3, 2, dump, 6);
    static const unsigned char p8[][4] = {{0x04, 0xF0, 1, 2}, {0x05, 0xF7, 0, 0}};
    static const unsigned char want8[] = {0xF0, 1, 2, 0xF7};
    check_sysex("F7 alone ends it (CIN 5)", p8, 2, 1, want8, 4);
    static const unsigned char p7[][4] = {{0x06, 0xF0, 0xF7, 0}, {0x05, 0xF6, 0, 0}};
    static const unsigned char want7[] = {0xF0, 0xF7};
    check_sysex("F0 F7 in one packet; F6 ignored", p7, 1, 0, want7, 2);
  }
  printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures != 0;
}
