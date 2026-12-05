// Persistent settings (0.4.0): USB product name, knob laws, return sources.
//
// The live copy (`settings`) is what the firmware uses; the console's `cfg`
// commands change it, and only `cfg save` writes it to flash, as one packed
// record with a version and a CRC-32 in the settings page (board.h: the last
// 256 bytes of the application area, 0x0003FF00..0x0003FFFF, which neither the
// application image, the DFU bootloader nor `blwrite` ever writes). At start-up
// a blank or bad record gives the defaults (0.4.1: name "Bread Modular
// Multi-Mix", pot lin, cc ilog, rtna / rtnb jack).
#ifndef SETTINGS_H_
#define SETTINGS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mixer.h"

#define SETTINGS_NAME_MAX     32
#define SETTINGS_NAME_DEFAULT "Bread Modular Multi-Mix"

typedef struct {
  char name[SETTINGS_NAME_MAX + 1];   // USB iProduct (STRID_PRODUCT), NUL-terminated
  uint8_t pot;                        // mix gain law: KNOB_LAW_LIN / KNOB_LAW_LOG
  uint8_t cc;                         // CC law: KNOB_LAW_LIN / LOG / ILOG
  uint8_t rtn[2];                     // RTN A / RTN B source: MIX_RTN_JACK / USB / BOTH
} settings_t;

// Live settings: written from the main loop only (console); the audio worker
// reads `pot` and `rtn` once per block (single bytes).
extern settings_t settings;

// Where the live settings came from at start-up.
typedef enum { SETTINGS_FROM_FLASH, SETTINGS_FROM_BLANK, SETTINGS_FROM_BAD } settings_source_t;

// Loads the record from flash (before USB starts); defaults if blank / bad.
void settings_init(void);
settings_source_t settings_source(void);
void settings_defaults(settings_t *s);
// Result of settings_save (console: `cfg ok save` / `cfg err ...`).
typedef enum {
  SETTINGS_SAVE_OK,        // flash holds the live settings (written, or already equal)
  SETTINGS_SAVE_INVALID,   // live settings out of range: nothing written
  SETTINGS_SAVE_FLASH,     // board_settings_write failed (erase / program / page compare)
  SETTINGS_SAVE_VERIFY,    // the page read back does not decode to the live settings
} settings_save_t;
// Writes the live settings to flash when they differ from the saved record
// (the audio stops for the write and restarts, about 0.5 s of silence), then
// reads the record back and checks it. OK only if both held.
settings_save_t settings_save(void);
// True when the flash record holds exactly the live settings.
bool settings_saved(void);
// Flash erase + program time of the last write that changed the page, us (0: none since start).
uint32_t settings_save_us(void);

// NULL if `name` (NUL-terminated) is a valid name, else a short reason.
const char *settings_name_check(const char *name);
// Value words <-> codes; parse returns -1 for an unknown word.
const char *settings_law_name(int law);
int settings_law_parse(const char *w, bool allow_ilog);
const char *settings_rtn_name(int src);
int settings_rtn_parse(const char *w);

#endif
