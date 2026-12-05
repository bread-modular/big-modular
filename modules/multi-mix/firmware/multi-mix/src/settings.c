#include "settings.h"

#include <string.h>

#include "audio.h"
#include "board.h"

// The flash record. Version 1; a record with another magic, version, size or
// CRC, or with a field out of range, is not used (defaults instead).
#define SETTINGS_MAGIC   0x47464D4Du   // "MMFG" in memory order
#define SETTINGS_VERSION 1u

typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint16_t version;
  uint16_t size;                      // sizeof(settings_rec_t)
  char name[SETTINGS_NAME_MAX + 1];   // NUL-padded
  uint8_t pot, cc, rtn_a, rtn_b;
  uint8_t reserved[3];                // 0
  uint32_t crc;                       // CRC-32 (board_crc32) of every byte before it
} settings_rec_t;

_Static_assert(sizeof(settings_rec_t) == 52, "settings record layout");
_Static_assert(sizeof(settings_rec_t) <= BOARD_SETTINGS_BYTES, "settings record fits the page");

settings_t settings;
static settings_source_t source;
static uint32_t save_us;

void settings_defaults(settings_t *s) {
  memset(s, 0, sizeof(*s));
  strcpy(s->name, SETTINGS_NAME_DEFAULT);
  s->pot = KNOB_LAW_LIN;            // mix gain = p
  s->cc = KNOB_LAW_ILOG;            // CC = 127 x cbrt(p): a DAW fader follows about the travel of the mix
  s->rtn[0] = s->rtn[1] = MIX_RTN_JACK;   // returns from the RTN jacks only, host RTN channels ignored
}

const char *settings_name_check(const char *name) {
  size_t const n = strlen(name);
  if (n == 0) return "name empty";
  if (n > SETTINGS_NAME_MAX) return "name too long";
  for (size_t i = 0; i < n; i++) {
    unsigned char const c = (unsigned char) name[i];
    if (c < 0x20 || c > 0x7E) return "name not printable ascii";
    if (c == '=') return "name has =";
  }
  return NULL;
}

static bool valid(settings_t const *s) {
  return s->name[SETTINGS_NAME_MAX] == 0 && !settings_name_check(s->name) &&
         (s->pot == KNOB_LAW_LIN || s->pot == KNOB_LAW_LOG) && s->cc < KNOB_LAWS && s->rtn[0] >= MIX_RTN_JACK &&
         s->rtn[0] <= MIX_RTN_BOTH && s->rtn[1] >= MIX_RTN_JACK && s->rtn[1] <= MIX_RTN_BOTH;
}

// Same settings: the name compared as a string, so bytes after its NUL (left
// over from a longer name in the live copy) do not count.
static bool same(settings_t const *a, settings_t const *b) {
  return !strncmp(a->name, b->name, sizeof(a->name)) && a->pot == b->pot && a->cc == b->cc &&
         a->rtn[0] == b->rtn[0] && a->rtn[1] == b->rtn[1];
}

static void to_rec(settings_t const *s, settings_rec_t *r) {
  memset(r, 0, sizeof(*r));
  r->magic = SETTINGS_MAGIC;
  r->version = SETTINGS_VERSION;
  r->size = sizeof(*r);
  memcpy(r->name, s->name, strnlen(s->name, SETTINGS_NAME_MAX));
  r->pot = s->pot;
  r->cc = s->cc;
  r->rtn_a = s->rtn[0];
  r->rtn_b = s->rtn[1];
  r->crc = board_crc32(r, offsetof(settings_rec_t, crc));
}

// Reads the flash record into `s`: SETTINGS_FROM_FLASH if it is good.
static settings_source_t from_flash(settings_t *s) {
  settings_rec_t r;
  memcpy(&r, board_settings(), sizeof(r));   // the page through the 0x08000000 alias
  if (r.magic == 0xE339E339u || r.magic == 0xFFFFFFFFu) return SETTINGS_FROM_BLANK;
  if (r.magic != SETTINGS_MAGIC || r.version != SETTINGS_VERSION || r.size != sizeof(r) ||
      r.crc != board_crc32(&r, offsetof(settings_rec_t, crc))) {
    return SETTINGS_FROM_BAD;
  }
  memset(s, 0, sizeof(*s));
  memcpy(s->name, r.name, SETTINGS_NAME_MAX);   // name[SETTINGS_NAME_MAX] stays 0
  s->pot = r.pot;
  s->cc = r.cc;
  s->rtn[0] = r.rtn_a;
  s->rtn[1] = r.rtn_b;
  return valid(s) ? SETTINGS_FROM_FLASH : SETTINGS_FROM_BAD;
}

void settings_init(void) {
  settings_t s;
  source = from_flash(&s);
  if (source == SETTINGS_FROM_FLASH) {
    settings = s;
  } else {
    settings_defaults(&settings);
  }
}

settings_source_t settings_source(void) {
  return source;
}

bool settings_saved(void) {
  settings_rec_t r;
  to_rec(&settings, &r);
  return !memcmp(&r, board_settings(), sizeof(r));
}

settings_save_t settings_save(void) {
  if (!valid(&settings)) return SETTINGS_SAVE_INVALID;
  settings_rec_t r;
  to_rec(&settings, &r);
  if (memcmp(&r, board_settings(), sizeof(r))) {
    // Flash erase / program halve HCLK and stall flash reads: the TDM stops
    // around the write and starts again (as modules/usb-audio-max `cal`).
    audio_restart(0);
    bool const ok = board_settings_write(&r, sizeof(r));
    save_us = board_settings_write_us;
    audio_restart(0);
    if (!ok) return SETTINGS_SAVE_FLASH;
  }
  // Read back as at start-up: the record must decode to the live settings.
  settings_t back;
  if (from_flash(&back) != SETTINGS_FROM_FLASH || !same(&back, &settings)) return SETTINGS_SAVE_VERIFY;
  return SETTINGS_SAVE_OK;
}

uint32_t settings_save_us(void) {
  return save_us;
}

static const char *const law_names[KNOB_LAWS] = {"lin", "log", "ilog"};
static const char *const rtn_names[4] = {"?", "jack", "usb", "both"};

const char *settings_law_name(int law) {
  return law >= 0 && law < KNOB_LAWS ? law_names[law] : "?";
}

int settings_law_parse(const char *w, bool allow_ilog) {
  for (int k = 0; k < (allow_ilog ? KNOB_LAWS : KNOB_LAW_ILOG); k++) {
    if (!strcmp(w, law_names[k])) return k;
  }
  return -1;
}

const char *settings_rtn_name(int src) {
  return src >= MIX_RTN_JACK && src <= MIX_RTN_BOTH ? rtn_names[src] : "?";
}

int settings_rtn_parse(const char *w) {
  for (int k = MIX_RTN_JACK; k <= MIX_RTN_BOTH; k++) {
    if (!strcmp(w, rtn_names[k])) return k;
  }
  return -1;
}
