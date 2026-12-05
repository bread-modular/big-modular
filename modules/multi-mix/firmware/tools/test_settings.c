// PC test of the settings save path (multi-mix/src/settings.c) against a stub
// flash page: blank page -> defaults, a failed board_settings_write ->
// SETTINGS_SAVE_FLASH, a page that reads back wrong -> SETTINGS_SAVE_VERIFY,
// a good write -> OK with the audio stopped and restarted around it, an equal
// record -> OK without a write, and a name shorter than the one before it
// (bytes of the longer name left after the NUL in the live copy, 0.4.0 bug).
//   cc -std=gnu11 -Wall -Wextra -Imulti-mix/src tools/test_settings.c -o /tmp/s && /tmp/s
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Stand-ins for board.h / audio.h (MCU headers): their guards keep them out.
#define BOARD_H_
#define AUDIO_H_
#define BOARD_SETTINGS_BYTES 256u
void const *board_settings(void);
bool board_settings_write(void const *data, uint32_t len);
extern uint32_t board_settings_write_us;
uint32_t board_crc32(void const *data, uint32_t len);
void audio_restart(uint32_t hold_ms);

#include "../multi-mix/src/settings.c"

static uint8_t page[BOARD_SETTINGS_BYTES];
static enum { FLASH_GOOD, FLASH_FAILS, FLASH_CORRUPTS } flash_mode;
static int restarts, writes;
uint32_t board_settings_write_us;

static void erase(void) {
  for (unsigned i = 0; i < sizeof(page); i += 4) memcpy(page + i, "\x39\xE3\x39\xE3", 4);   // 0xE339E339
}

void audio_restart(uint32_t hold_ms) {
  (void) hold_ms;
  restarts++;
}

void const *board_settings(void) {
  return page;
}

bool board_settings_write(void const *data, uint32_t len) {
  writes++;
  erase();
  if (flash_mode == FLASH_FAILS) return false;
  memcpy(page, data, len);
  if (flash_mode == FLASH_CORRUPTS) page[10] ^= 1;   // reports success, reads back wrong
  return true;
}

uint32_t board_crc32(void const *data, uint32_t len) {
  uint8_t const *p = data;
  uint32_t c = 0xFFFFFFFFu;
  while (len--) {
    c ^= *p++;
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

static int failures;

static void check(const char *what, bool ok) {
  printf("%-58s %s\n", what, ok ? "PASS" : "FAIL");
  failures += !ok;
}

// As console.c `cfg name`.
static void set_name(const char *n) {
  memset(settings.name, 0, sizeof(settings.name));
  strcpy(settings.name, n);
}

int main(void) {
  erase();
  settings_init();
  check("blank page: defaults, source blank", settings_source() == SETTINGS_FROM_BLANK &&
                                                  !strcmp(settings.name, SETTINGS_NAME_DEFAULT));
  check("defaults (0.4.1): pot lin, cc ilog, rtna / rtnb jack",
        settings.pot == KNOB_LAW_LIN && settings.cc == KNOB_LAW_ILOG && settings.rtn[0] == MIX_RTN_JACK &&
            settings.rtn[1] == MIX_RTN_JACK && !strcmp(settings.name, "Bread Modular Multi-Mix"));

  set_name("Bench Test");
  flash_mode = FLASH_FAILS;
  restarts = writes = 0;
  check("write fails: SETTINGS_SAVE_FLASH, audio restarted",
        settings_save() == SETTINGS_SAVE_FLASH && writes == 1 && restarts == 2 && !settings_saved());

  flash_mode = FLASH_CORRUPTS;
  check("write reads back wrong: SETTINGS_SAVE_VERIFY", settings_save() == SETTINGS_SAVE_VERIFY && !settings_saved());

  flash_mode = FLASH_GOOD;
  restarts = writes = 0;
  check("good write: OK, saved, audio stopped + restarted",
        settings_save() == SETTINGS_SAVE_OK && settings_saved() && writes == 1 && restarts == 2);
  restarts = writes = 0;
  check("same record again: OK without a write", settings_save() == SETTINGS_SAVE_OK && writes == 0 && restarts == 0);

  settings_defaults(&settings);
  check("reset + save: OK (defaults written)", settings_save() == SETTINGS_SAVE_OK && writes == 1);

  // The 0.4.0 bug: a shorter name strcpy'd over the default left its tail
  // after the NUL, and the whole-struct compare reported a good write as failed.
  settings_defaults(&settings);
  strcpy(settings.name, "Bench Test");   // tail of the default name left in the buffer
  settings.pot = KNOB_LAW_LOG;
  settings.cc = KNOB_LAW_LOG;
  settings.rtn[1] = MIX_RTN_BOTH;
  check("shorter name over a longer one: OK", settings_save() == SETTINGS_SAVE_OK && settings_saved());

  settings_defaults(&settings);
  settings_init();
  check("start-up reads the record back", settings_source() == SETTINGS_FROM_FLASH &&
                                              !strcmp(settings.name, "Bench Test") && settings.pot == KNOB_LAW_LOG &&
                                              settings.cc == KNOB_LAW_LOG && settings.rtn[0] == MIX_RTN_JACK &&
                                              settings.rtn[1] == MIX_RTN_BOTH);

  page[20] ^= 0x01;
  settings_init();
  check("bad CRC at start-up: defaults, source bad", settings_source() == SETTINGS_FROM_BAD &&
                                                         !strcmp(settings.name, SETTINGS_NAME_DEFAULT) &&
                                                         settings.cc == KNOB_LAW_ILOG && settings.rtn[0] == MIX_RTN_JACK);

  settings.pot = 7;
  writes = 0;
  check("out-of-range live settings: SETTINGS_SAVE_INVALID, no write",
        settings_save() == SETTINGS_SAVE_INVALID && writes == 0);

  printf("%s: %d failure(s)\n", failures ? "FAIL" : "PASS", failures);
  return failures != 0;
}
