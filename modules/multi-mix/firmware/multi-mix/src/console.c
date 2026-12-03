#include "console.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "board.h"
#include "boot.h"
#include "knobs.h"
#include "midi.h"
#include "settings.h"
#include "ch32_usbhs_reg.h"
#include "codec.h"
#include "dcd_capture.h"
#include "tdm.h"
#include "tusb.h"

static char line[96];
static size_t line_len;
static bool line_long;   // characters dropped: the line did not fit
static bool meter_on;
static uint32_t meter_at;

// `blwrite <bytes> <crc32 hex>`: the next <bytes> raw bytes are a DFU bootloader
// image (../flash.sh --bootloader). Written only when the CRC-32 matches.
// The image is received into the audio's IN ring (audio_scratch): the audio
// stops for the transfer.
static uint8_t *bl_buf;
static uint32_t bl_len, bl_got, bl_crc, bl_deadline;
static bool bl_active;

static bool in_callback;   // inside tud_task(): no nested tud_task() in vout()

static void vout(const char *fmt, va_list ap) {
  char buf[512];
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  if (n <= 0) return;
  if (n > (int) sizeof(buf) - 1) n = sizeof(buf) - 1;
  // Wait up to 100 ms for room in the CDC FIFO (the audio runs in interrupts),
  // then drop rather than block.
  uint32_t const t0 = board_millis();
  while (!in_callback && tud_cdc_write_available() < (uint32_t) n && tud_cdc_connected() &&
         board_millis() - t0 < 100) {
    tud_task();
  }
  tud_cdc_write(buf, (uint32_t) n);
  tud_cdc_write_flush();
}

static void out(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vout(fmt, ap);
  va_end(ap);
}

void console_printf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vout(fmt, ap);
  va_end(ap);
}

static bool parse_mv(const char *s, int32_t *mv);

static void print_v(const char *label, int32_t mv) {
  out("%s%c%ld.%03ld", label, mv < 0 ? '-' : '+', (long) (mv < 0 ? -mv : mv) / 1000,
      (long) (mv < 0 ? -mv : mv) % 1000);
}

// Buffer level now and its range since the previous status, in frames.
static void print_stream(const char *label, audio_stream_t const *s, const char *rate_label) {
  out("%s %s%s, buffer %u frames (%u..%u, held at %u), %s%lu.%04lu samples/uframe", label,
      s->streaming ? "streaming" : "idle", s->streaming && !s->primed ? " (filling)" : "", s->level, s->level_min,
      s->level_max, s->target, rate_label, (unsigned long) (s->rate >> 16),
      (unsigned long) (((s->rate & 0xFFFF) * 10000) >> 16));
}

static void cmd_status(void) {
  static uint32_t last_ms, last_blocks;
  audio_status_t st;
  audio_get_status(&st);
  tdm_align_info_t al;
  tdm_align_get(&al);
  uint32_t const now = board_millis(), blocks = tdm_rx_blocks;
  uint32_t const dt = now - last_ms;
  uint32_t const rate = dt && last_ms ? (uint32_t) ((uint64_t) (blocks - last_blocks) * TDM_BLOCK_FRAMES * 1000 / dt) : 0;
  last_ms = now;
  last_blocks = blocks;

  out("\r\nBread Modular Multi-Mix firmware %s (%s)\r\n", FW_VERSION, FW_GIT);
  out("MCU:   up %lu s, last reset: %s\r\n", (unsigned long) (now / 1000), board_reset_cause());
  out("USB:   %s, %s speed, VBUS dips %lu (< %u ms, ignored), unplugs %lu\r\n",
      tud_mounted() ? "configured" : "not configured", tud_speed_get() == TUSB_SPEED_HIGH ? "high" : "full",
      (unsigned long) board_vbus_dips, BOARD_VBUS_OFF_MS, (unsigned long) board_vbus_offs);
  out("Codec: %s", codec_state_name(codec_state()));
  out(", LINK_N %s", codec_linked() ? "low (CLK IN connected: clock slave)" : "high (CLK IN open: clock master)");
  if (codec_state() == CODEC_BAD_REGS) {
    uint8_t r, g, w;
    codec_bad_reg(&r, &g, &w);
    out(" (%02Xh = 0x%02X, expected 0x%02X)", r, g, w);
  }
  out("\r\nAudio: %s, restarts %lu", audio_state_name(st.state), (unsigned long) st.restarts);
  if (rate) out(", frames %lu/s since the last status", (unsigned long) rate);
  out("\r\n");
  if (al.offset >= 0) {
    out("TDM:   slot 1 at stream bit %d (word %d, bit %d), %d of 6 LSBs toggling, slots 7/8 %s\r\n", al.offset,
        al.offset / 32, al.offset % 32, al.lsb_toggling, al.slots78_zero ? "zero" : "NOT zero");
  } else {
    out("TDM:   frame position %s\r\n", al.state == TDM_ALIGN_MEASURING ? "being measured"
                                        : al.state == TDM_ALIGN_FAILED  ? "not found (see `align`)"
                                                                        : "not measured");
  }
  print_stream("OUT:  ", &st.out, "feedback ");
  out(", target %u ms\r\n", st.out_target_ms);
  print_stream("IN:   ", &st.in, "packets ");
  out("\r\n");
  out("Count: OUT underruns %lu overruns %lu, IN underruns %lu overruns %lu\r\n", (unsigned long) st.out.underruns,
      (unsigned long) st.out.overruns, (unsigned long) st.in.underruns, (unsigned long) st.in.overruns);
  out("       TDM ovr %lu udr %lu slip %lu stall %lu late %lu\r\n", (unsigned long) tdm_err_ovr,
      (unsigned long) tdm_err_udr, (unsigned long) tdm_err_slip, (unsigned long) tdm_err_stall,
      (unsigned long) tdm_err_late);
  if (st.last_error[0]) out("Last:  %s\r\n", st.last_error);
  out("I2C:   failed transfers %lu, codec checks failed %lu", (unsigned long) codec_i2c.fails,
      (unsigned long) codec_i2c.check_fails);
  if (codec_i2c.fails) {
    out(" (last at %lu s: step %u, STAR1 %04X STAR2 %04X CTLR1 %04X)", (unsigned long) (codec_i2c.ms / 1000),
        codec_i2c.step, codec_i2c.star1, codec_i2c.star2, codec_i2c.ctlr1);
  }
  out("\r\n");

  static uint32_t iso_ms;
  audio_iso_stats_t iso;
  audio_take_iso_stats(&iso);
  out("ISO:   %lu ms: OUT %lu packets (%lu missed), IN %lu (%lu missed), feedback %lu (%lu missed)\r\n",
      (unsigned long) (now - iso_ms), (unsigned long) iso.packets[0], (unsigned long) iso.missed[0],
      (unsigned long) iso.packets[1], (unsigned long) iso.missed[1], (unsigned long) iso.packets[2],
      (unsigned long) iso.missed[2]);
  iso_ms = now;
  out("       since the reset: missed OUT %lu, IN %lu, feedback %lu\r\n", (unsigned long) iso.missed_total[0],
      (unsigned long) iso.missed_total[1], (unsigned long) iso.missed_total[2]);
  out("DCD:   capture overflows %lu, iso waits timed out %lu, empty OUT packets %lu\r\n",
      (unsigned long) dcd_capture_overflows, (unsigned long) dcd_capture_iso_timeouts,
      (unsigned long) dcd_iso_out_empty);
  out("       iso OUT packets flagged NAK %lu (taken; %lu with the previous packet's bytes)\r\n",
      (unsigned long) dcd_iso_out_nak, (unsigned long) dcd_iso_out_nak_stale);
  out("       processing delay: worst %lu us, over 100 us %lu\r\n",
      (unsigned long) (dcd_delay_max / (SystemCoreClock / 1000000u)), (unsigned long) dcd_delay_late);
  dcd_delay_max = 0;
  uint32_t const us = SystemCoreClock / 1000000u;
  out("       worker: longest stretch without USB service %lu us, longest half RX %lu / TX %lu us\r\n",
      (unsigned long) (tdm_gap_max / us), (unsigned long) (tdm_half_max[0] / us), (unsigned long) (tdm_half_max[1] / us));
  tdm_gap_max = tdm_half_max[0] = tdm_half_max[1] = 0;
  audio_mix_status_t mx;
  audio_get_mix_status(&mx);
  out("Mixer: clipped samples SEND A %lu, SEND B %lu, OUT %lu; blocks without their input block %lu\r\n",
      (unsigned long) mx.clips[0], (unsigned long) mx.clips[1], (unsigned long) mx.clips[2],
      (unsigned long) mx.no_input);
  out("       TX half waits for its RX half: longest %lu.%02lu us, none within %u us %lu\r\n",
      (unsigned long) (tdm_order_wait_max / us), (unsigned long) (tdm_order_wait_max % us * 100 / us),
      TDM_ORDER_WAIT_US, (unsigned long) tdm_err_order);
  tdm_order_wait_max = 0;
  out("Knobs: %d of %d set from the console (`knobs`), CCs sent %lu, replaced before the host read them %lu,"
      " dumps (port opened, requested or MAIN moved) %lu\r\n",
      knobs_overridden(), MIX_KNOBS,
      (unsigned long) knobs_cc_sent, (unsigned long) knobs_cc_merged, (unsigned long) knobs_dumps);
  midi_print_status();
  out("Cfg:   name \"%s\", pot %s, cc %s, rtna %s, rtnb %s; flash: %s", settings.name,
      settings_law_name(settings.pot), settings_law_name(settings.cc), settings_rtn_name(settings.rtn[0]),
      settings_rtn_name(settings.rtn[1]),
      settings_saved()                                ? "saved"
      : settings_source() == SETTINGS_FROM_BLANK      ? "unsaved (flash blank, defaults at start)"
      : settings_source() == SETTINGS_FROM_BAD        ? "unsaved (flash record bad, defaults at start)"
                                                      : "unsaved changes");
  if (settings_save_us()) out(", last flash write %lu us", (unsigned long) settings_save_us());
  out("\r\n");
  out("Jacks:");
  for (int j = 0; j < AUDIO_JACK_OUTS; j++) {
    gen_mode_t const m = audio_gen_mode(j);
    out(" %s ", audio_jack_name[j]);
    if (m == GEN_SINE) {
      out("sine");
    } else if (m == GEN_DC) {
      print_v("", audio_out_code_to_mv(audio_gen_value(j)));
    } else {
      out(j == JACK_USB1 || j == JACK_USB2 ? "host" : "mix");
    }
    out(j == AUDIO_JACK_OUTS - 1 ? "\r\n" : ",");
  }
}

static void print_meter(void) {
  static uint32_t last_ms;
  audio_meter_t m;
  audio_take_meter(&m);
  uint32_t const now = board_millis();
  uint32_t const dt = now - last_ms;
  last_ms = now;
  out("%5lu Hz |", dt ? (unsigned long) ((uint64_t) m.frames * 1000 / dt) : 0UL);
  static const char *const names[TDM_IN_CHANNELS] = {"IN1", "IN2", "IN3", "IN4", "RTNA", "RTNB"};
  for (int c = 0; c < TDM_IN_CHANNELS; c++) {
    out(" %s", names[c]);
    print_v(" ", audio_in_code_to_mv(m.in_mean[c]));
    print_v(" pp ", audio_in_code_to_mv(m.in_max[c] - m.in_min[c]));
    out(c == TDM_IN_CHANNELS - 1 ? " V\r\n" : " |");
  }
  out("     out |");
  static const char *const jn[AUDIO_JACK_OUTS] = {"SENDA", "SENDB", "OUT", "USB1", "USB2"};
  for (int j = 0; j < AUDIO_JACK_OUTS; j++) {
    out(" %s", jn[j]);
    print_v(" pk ", audio_out_code_to_mv(m.out_peak[j]));
    out(j == AUDIO_JACK_OUTS - 1 ? " V\r\n" : " |");
  }
}

static void print_pct(uint32_t pos) {
  uint32_t const t = (uint32_t) (((uint64_t) pos * 1000 + KNOB_POS_ONE / 2) / KNOB_POS_ONE);   // 0.1 %
  out("%3lu.%lu %%", (unsigned long) (t / 10), (unsigned long) (t % 10));
}

static void cmd_knobs(void) {
  knob_info_t ki[MIX_KNOBS];
  knobs_get(ki);
  out("knob         ADC (min..max since the last `knobs`)   position   CC    source\r\n");
  for (int k = 0; k < MIX_KNOBS; k++) {
    out("  %-10s %4u (%4u..%4u)                      ", knob_name[k], ki[k].raw, ki[k].lo, ki[k].hi);
    print_pct(ki[k].pos);
    if (ki[k].cc == KNOB_CC_NONE) {
      out("    -");
    } else {
      out("  %3u", ki[k].cc);
    }
    out("   %s\r\n", ki[k].overridden ? "console" : "pot");
  }
}

// `knob <name|all> <percent|auto>`
static void cmd_knob(const char *args) {
  while (*args == ' ') args++;
  const char *v = args;
  while (*v && *v != ' ') v++;
  int k = -2;
  if (!strncmp(args, "all ", 4)) {
    k = -1;
  } else {
    k = knobs_parse(args);
  }
  while (*v == ' ') v++;
  int32_t pos = -1;
  int32_t milli;
  bool ok = k >= -1 && *v;
  if (ok && strcmp(v, "auto") && strcmp(v, "pot")) {
    ok = parse_mv(v, &milli) && milli >= 0 && milli <= 100000;   // percent x 1000
    pos = (int32_t) (((int64_t) milli * KNOB_POS_ONE + 50000) / 100000);
  }
  if (!ok) {
    out("knob: knob <1v|1a|1b ... 4v|4a|4b|rtna|rtnb|main|all> <0-100 %%|auto>\r\n");
    return;
  }
  for (int i = 0; i < MIX_KNOBS; i++) {
    if (k < 0 || i == k) knobs_override(i, pos);
  }
  cmd_knobs();
}

// The USB events captured up to the first missed iso packet since the last
// `misses`: time since the previous event, microframe, event, INT_FG at the
// capture, token / endpoint, length.
static void cmd_misses(void) {
  dcd_trace_t t[AUDIO_MISS_TRACE];
  int ep;
  uint16_t step;
  if (!audio_take_miss_trace(t, &ep, &step)) {
    out("no missed iso packet since the last `misses`\r\n");
    return;
  }
  static const char *const ep_name[] = {"OUT", "IN", "feedback"};
  static const char *const tok[] = {"OUT", "SOF", "IN", "SETUP"};
  out("first missed %s packet: %u microframes since the previous one; events up to it:\r\n", ep_name[ep], step);
  uint32_t const period = (uint32_t) SysTick->CMP + 1u, us = SystemCoreClock / 1000000u;
  for (int k = 0; k < AUDIO_MISS_TRACE; k++) {
    uint16_t const uf = (uint16_t) (((t[k].frame & 0x7FFu) << 3) | (t[k].frame >> 13));
    uint32_t const dt = k ? (t[k].t + period - t[k - 1].t) % period / us : 0;
    out("  %+6lu us  uf %5u  ", (unsigned long) dt, uf);
    if (t[k].flags & USBHS_TRANSFER_FLAG) {
      out("%-5s EP%u%s len %3u", tok[(t[k].status & MASK_UIS_TOKEN) >> 4], t[k].status & MASK_UIS_ENDP,
          (t[k].status & USBHS_DEV_UIS_IS_NAK) ? " NAK" : "", t[k].len);
    } else {
      out("%s", (t[k].flags & USBHS_SETUP_FLAG)     ? "SETUP"
                : (t[k].flags & USBHS_BUS_RST_FLAG) ? "bus reset"
                                                    : "suspend");
    }
    out("  INT_FG %02X\r\n", t[k].fg);
  }
}

static void cmd_regs(void) {
  for (uint8_t r = PCM_REG_FIRST; r <= PCM_REG_LAST; r++) {
    uint8_t v;
    if (codec_read(r, &v)) {
      out("  %02Xh = 0x%02X%s", r, v, (r & 3) == 3 ? "\r\n" : "");
    } else {
      out("  %02Xh: ----%s", r, (r & 3) == 3 ? "\r\n" : "");
    }
  }
  out("\r\n");
}

static void print_bits(uint32_t w) {
  for (int i = 31; i >= 0; i--) {
    out("%c", (w >> i) & 1u ? '1' : '.');
    if (i && !(i & 7)) out(" ");
  }
}

static void cmd_raw(void) {
  uint32_t w[24];
  if (!tdm_raw_capture(w, 24, 50)) {
    out("raw: TDM not running\r\n");
    return;
  }
  out("raw: 3 frames of stream words (word 0 = first after the DMA start)\r\n");
  for (int i = 0; i < 24; i++) out("%08lX%s", (unsigned long) w[i], (i & 7) == 7 ? "\r\n" : " ");
}

static void cmd_align(bool measure) {
  if (measure) {
    tdm_align_start(4800);
    uint32_t const t0 = board_millis();
    tdm_align_info_t al;
    do {
      tud_task();
      tdm_align_task();
      tdm_align_get(&al);
    } while (al.state == TDM_ALIGN_MEASURING && board_millis() - t0 < 500);
  }
  tdm_align_info_t al;
  tdm_align_get(&al);
  out("frame period, 8 words of 32 bits (1 = ever set / ever toggled over 4800 frames):\r\n");
  for (int j = 0; j < TDM_SLOTS; j++) {
    out("  w%d set ", j);
    print_bits(al.ones[j]);
    out("  toggled ");
    print_bits(al.toggled[j]);
    out("\r\n");
  }
  if (al.state == TDM_ALIGN_OK) {
    out("slot 1 at stream bit %d (word %d, bit %d): %d of 6 LSBs toggling, slots 7/8 %s\r\n", al.offset,
        al.offset / 32, al.offset % 32, al.lsb_toggling, al.slots78_zero ? "zero" : "NOT zero");
  } else {
    out("no unique slot position (%d candidates)\r\n", al.candidates);
  }
}

// Jack output by number (1-5, panel order) or name: senda, sendb, out (or
// main), usb1, usb2; case and '-' ignored ("SEND-A", "usb-1"). "all" = 0, -1
// if none. `*rest` is set past the word.
static int parse_jack(const char *s, const char **rest) {
  char w[8];
  size_t n = 0;
  while (*s == ' ') s++;
  for (; *s && *s != ' '; s++) {
    if (*s == '-' || *s == '_') continue;
    if (n == sizeof(w) - 1) return -1;
    w[n++] = (char) (*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
  }
  w[n] = 0;
  if (rest) *rest = s;
  static const char *const names[AUDIO_JACK_OUTS] = {"senda", "sendb", "out", "usb1", "usb2"};
  if (!strcmp(w, "all")) return 0;
  if (!strcmp(w, "main")) return JACK_MAIN + 1;
  for (int j = 0; j < AUDIO_JACK_OUTS; j++) {
    if (!strcmp(w, names[j])) return j + 1;
  }
  return n == 1 && w[0] >= '1' && w[0] < '1' + AUDIO_JACK_OUTS ? w[0] - '0' : -1;
}

// "1.25", "-3", "+0.5" -> millivolts
static bool parse_mv(const char *s, int32_t *mv) {
  char *end;
  long const whole = strtol(s, &end, 10);
  bool const neg = s[strspn(s, " ")] == '-';
  int32_t frac = 0, scale = 100;
  if (*end == '.') {
    for (end++; *end >= '0' && *end <= '9'; end++) {
      frac += (*end - '0') * scale;
      scale /= 10;
    }
  }
  if (end == s) return false;
  *mv = (int32_t) (labs(whole) * 1000 + frac) * (neg ? -1 : 1);
  return true;
}

static void cmd_blwrite(char *args) {
  char *end;
  unsigned long const len = strtoul(args, &end, 10);
  unsigned long const crc = strtoul(end, &end, 16);
  uint32_t room;
  audio_scratch(&room);
  if (room > BOOT_APP_BASE) room = BOOT_APP_BASE;
  if (len < 8 || len > room) {
    out("blwrite: size must be 8..%lu bytes\r\n", (unsigned long) room);
    return;
  }
  bl_buf = audio_scratch(NULL);   // stops the audio
  bl_len = len;
  bl_crc = crc;
  bl_got = 0;
  bl_deadline = board_millis() + 10000;
  bl_active = true;
  out("blwrite: send %lu bytes\r\n", len);
}

static void blwrite_task(void) {
  uint32_t const avail = tud_cdc_available();
  if (avail) {
    uint32_t const want = bl_len - bl_got;
    bl_got += tud_cdc_read(bl_buf + bl_got, avail < want ? avail : want);
  }
  if (bl_got < bl_len) {
    if ((int32_t) (board_millis() - bl_deadline) >= 0) {
      bl_active = false;
      audio_restart(0);
      out("blwrite: FAIL timeout, %lu of %lu bytes\r\n> ", (unsigned long) bl_got, (unsigned long) bl_len);
    }
    return;
  }
  bl_active = false;
  uint32_t const crc = board_crc32(bl_buf, bl_len);
  if (crc != bl_crc) {
    audio_restart(0);
    out("blwrite: FAIL CRC %08lX, expected %08lX\r\n> ", (unsigned long) crc, (unsigned long) bl_crc);
    return;
  }
  bool const ok = board_write_bootloader(bl_buf, bl_len);
  audio_restart(0);
  out(ok ? "blwrite: OK, bootloader written and verified (%lu bytes)\r\n> "
         : "blwrite: FAIL flash write/verify (%lu bytes): retry before any reset\r\n> ",
      (unsigned long) bl_len);
}

// Next space-separated word of `*p` (NUL-terminated in place); "" at the end.
static char *word(char **p) {
  char *s = *p;
  while (*s == ' ') s++;
  char *const w = s;
  while (*s && *s != ' ') s++;
  if (*s) *s++ = 0;
  *p = s;
  return w;
}

// `cfg ...`: the settings (settings.h). Replies are one `cfg ...` line each, no
// decoration, the contract of the module's web settings page.
static void cmd_cfg(char *args) {
  char *p = args;
  char *const key = word(&p);
  if (!*key) {
    out("cfg fw=%s\r\n", FW_VERSION);
    out("cfg name=%s\r\n", settings.name);
    out("cfg pot=%s\r\n", settings_law_name(settings.pot));
    out("cfg cc=%s\r\n", settings_law_name(settings.cc));
    out("cfg rtna=%s\r\n", settings_rtn_name(settings.rtn[0]));
    out("cfg rtnb=%s\r\n", settings_rtn_name(settings.rtn[1]));
    out("cfg end\r\n");
    return;
  }
  if (!strcmp(key, "name")) {
    // The rest of the line, spaces inside kept, ends trimmed.
    while (*p == ' ') p++;
    size_t n = strlen(p);
    while (n && p[n - 1] == ' ') p[--n] = 0;
    const char *const err = settings_name_check(p);
    if (err) {
      out("cfg err %s\r\n", err);
      return;
    }
    memset(settings.name, 0, sizeof(settings.name));   // no bytes of a longer name left after the NUL
    strcpy(settings.name, p);
    out("cfg ok name\r\n");
    return;
  }
  if (!strcmp(key, "save") || !strcmp(key, "reset")) {
    if (*word(&p)) {
      out("cfg err %s takes no value\r\n", key);
    } else if (key[1] == 'a') {
      settings_save_t const r = settings_save();
      out(r == SETTINGS_SAVE_OK       ? "cfg ok save\r\n"
          : r == SETTINGS_SAVE_FLASH  ? "cfg err flash write\r\n"
          : r == SETTINGS_SAVE_VERIFY ? "cfg err verify\r\n"
                                      : "cfg err save failed\r\n");
    } else {
      settings_defaults(&settings);
      out("cfg ok reset\r\n");
    }
    return;
  }
  if (!strcmp(key, "pot") || !strcmp(key, "cc")) {
    bool const cc = key[0] == 'c';
    char *const v = word(&p);
    int const law = *word(&p) ? -1 : settings_law_parse(v, cc);
    if (law < 0) {
      out(cc ? "cfg err cc must be lin, log or ilog\r\n" : "cfg err pot must be lin or log\r\n");
      return;
    }
    if (cc) {
      settings.cc = (uint8_t) law;
    } else {
      settings.pot = (uint8_t) law;
    }
    out("cfg ok %s\r\n", key);
    return;
  }
  if (!strcmp(key, "rtn")) {
    char *const r = word(&p);
    if (strcmp(r, "a") && strcmp(r, "b")) {
      out("cfg err rtn must be a or b\r\n");
      return;
    }
    char *const v = word(&p);
    int const src = *word(&p) ? -1 : settings_rtn_parse(v);
    if (src < 0) {
      out("cfg err rtn must be jack, usb or both\r\n");
      return;
    }
    settings.rtn[r[0] - 'a'] = (uint8_t) src;
    out("cfg ok rtn %s\r\n", r);
    return;
  }
  out("cfg err unknown setting\r\n");
}

static void cmd_help(void) {
  out("\r\ncommands:\r\n"
      "  status        firmware, USB, codec, TDM, stream state and error counters (also: Enter)\r\n"
      "  meter         toggle a 2 Hz line: frame rate, IN 1-4 / RTN A / RTN B mean and peak-to-peak volts,\r\n"
      "                and the peak volts sent to each jack output\r\n"
      "  regs          PCM3168A registers 40h-5Eh\r\n"
      "  raw           24 received TDM words as they come\r\n"
      "  align         measure the TDM frame position again and show the bit maps\r\n");
  out("  jack outputs: 1 senda, 2 sendb, 3 out (main), 4 usb1, 5 usb2, or all\r\n"
      "  tone [jack]   1 kHz sine, half scale (3.6 V peak), on a jack output (default all)\r\n"
      "  dc <jack> <volts>  DC level on a jack output, e.g. `dc out -2.5` (nominal scale)\r\n"
      "  off           every jack output back to its signal\r\n");
  out("  knobs         the 15 knobs: ADC reading, position, CC value, pot or console\r\n"
      "  knob <k> <v>  set knob k (1v 1a 1b .. 4v 4a 4b, rtna, rtnb, main, all) to v %% (0-100) instead of its\r\n"
      "                pot, or `auto` = back to the pot; sends its CC like the pot would\r\n");
  out("  midi          MIDI IN jack and USB-MIDI counters, the last bytes received\r\n");
  out("  cfg           settings: `cfg fw=<version>`, one `cfg <key>=<value>` line each, then `cfg end`\r\n"
      "  cfg name <text>          USB product name, 1-32 printable ASCII, no '=' (after re-enumeration)\r\n"
      "  cfg pot <lin|log>        mix gain law: gain = p or p^3 (default lin)\r\n"
      "  cfg cc <lin|log|ilog>    knob CC law: 127 x p, p^3 or cbrt(p) (default ilog)\r\n"
      "  cfg rtn <a|b> <jack|usb|both>  what feeds the return: jack, host channel or both (default jack)\r\n");
  out("  cfg save      write the settings to flash (audio restarts, ~0.5 s)\r\n"
      "  cfg reset     settings back to the defaults (flash unchanged until `cfg save`)\r\n");
  out("  misses        USB events captured up to the first missed iso packet since the last `misses`\r\n");
  out("  i2cfail <n>   test: the next n codec I2C transfers fail (a codec check tries 3 times, once a second;\r\n"
      "                3 failed checks in a row restart the audio)\r\n");
  out("  restart [s]   reset + restart codec and TDM (codec held in reset s seconds)\r\n"
      "  reboot        reset the MCU\r\n"
      "  dfu           reset into the DFU bootloader (../flash.sh uses a 1200 baud touch)\r\n"
      "  blwrite       <bytes> <crc32>: rewrite the DFU bootloader (../flash.sh --bootloader)\r\n");
}

static void run(char *cmd) {
  if (!strcmp(cmd, "cfg") || !strncmp(cmd, "cfg ", 4)) {
    if (line_long) {
      out("cfg err line too long\r\n");
    } else {
      cmd_cfg(cmd + 3);
    }
    return;
  }
  if (line_long) {
    out("line too long\r\n");
    return;
  }
  if (cmd[0] == 0 || !strcmp(cmd, "status") || !strcmp(cmd, "s")) {
    cmd_status();
    return;
  }
  if (!strcmp(cmd, "meter") || !strcmp(cmd, "m")) {
    meter_on = !meter_on;
    if (meter_on) {
      audio_meter_t m;
      audio_take_meter(&m);
      meter_at = board_millis() + 500;
    }
    return;
  }
  if (!strcmp(cmd, "misses")) {
    cmd_misses();
  } else if (!strcmp(cmd, "regs")) {
    cmd_regs();
  } else if (!strcmp(cmd, "raw")) {
    cmd_raw();
  } else if (!strcmp(cmd, "align")) {
    cmd_align(true);
  } else if (!strcmp(cmd, "tone") || !strncmp(cmd, "tone ", 5)) {
    int const c = cmd[4] ? parse_jack(cmd + 5, NULL) : 0;
    if (c < 0) {
      out("tone: tone [senda|sendb|out|usb1|usb2|1-5|all]\r\n");
      return;
    }
    for (int i = 0; i < AUDIO_JACK_OUTS; i++) {
      if (!c || i == c - 1) audio_gen_set(i, GEN_SINE, 0);
    }
  } else if (!strncmp(cmd, "dc ", 3)) {
    const char *v;
    int const c = parse_jack(cmd + 3, &v);
    int32_t mv;
    if (c < 0 || !*v || !parse_mv(v, &mv)) {
      out("dc: dc <senda|sendb|out|usb1|usb2|1-5|all> <volts>\r\n");
      return;
    }
    for (int i = 0; i < AUDIO_JACK_OUTS; i++) {
      if (!c || i == c - 1) audio_gen_set(i, GEN_DC, audio_out_mv_to_code(mv));
    }
  } else if (!strcmp(cmd, "off")) {
    for (int i = 0; i < AUDIO_JACK_OUTS; i++) audio_gen_set(i, GEN_OFF, 0);
  } else if (!strcmp(cmd, "knobs")) {
    cmd_knobs();
  } else if (!strncmp(cmd, "knob ", 5)) {
    cmd_knob(cmd + 5);
  } else if (!strcmp(cmd, "midi")) {
    midi_print_status();
    midi_print_last();
  } else if (!strncmp(cmd, "blwrite ", 8)) {
    cmd_blwrite(cmd + 8);
  } else if (!strcmp(cmd, "restart") || !strncmp(cmd, "restart ", 8)) {
    unsigned long const hold = strtoul(cmd + 7, NULL, 10);
    audio_restart((uint32_t) (hold > 60 ? 60 : hold) * 1000);
    out("codec restart\r\n");
  } else if (!strncmp(cmd, "i2cfail ", 8)) {
    unsigned long const n = strtoul(cmd + 8, NULL, 10);
    codec_i2c_inject(n > 1000 ? 1000 : (uint32_t) n);
    out("the next %lu codec I2C transfers fail\r\n", n > 1000 ? 1000ul : n);
  } else if (!strcmp(cmd, "reboot")) {
    out("rebooting\r\n");
    board_delay_ms(20);
    board_reset();
  } else if (!strcmp(cmd, "dfu")) {
    out("DFU bootloader\r\n");
    board_delay_ms(20);
    board_reset_to_dfu();
  } else {
    cmd_help();
  }
}

void console_task(void) {
  if (!tud_cdc_connected()) {
    meter_on = false;
    return;
  }

  if (bl_active) {
    blwrite_task();
    return;
  }

  while (tud_cdc_available() && !bl_active) {
    char c = (char) tud_cdc_read_char();
    if (c == '\r' || c == '\n') {
      if (c == '\n' && line_len == 0) continue;   // CRLF
      line[line_len] = 0;
      out("\r\n");
      run(line);
      line_len = 0;
      line_long = false;
      if (!bl_active) out("> ");   // blwrite: raw bytes follow, no prompt
    } else if ((c == 8 || c == 127) && line_len) {
      line_len--;
      out("\b \b");
    } else if ((unsigned char) c >= ' ' && c != 127) {
      // Bytes >= 0x80 (UTF-8) are kept, so `cfg name` can refuse them.
      if (line_len < sizeof(line) - 1) {
        line[line_len++] = c;
        tud_cdc_write_char(c);
        tud_cdc_write_flush();
      } else {
        line_long = true;
      }
    }
  }

  if (meter_on && (int32_t) (board_millis() - meter_at) >= 0) {
    meter_at += 500;
    print_meter();
  }
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  (void) itf;
  (void) rts;
  if (dtr) {
    line_len = 0;
    line_long = false;
    in_callback = true;
    out("\r\nBread Modular Multi-Mix console. Type help.\r\n> ");
    in_callback = false;
  } else {
    // 1200 baud touch (as Arduino / Pico): ../flash.sh opens the port at
    // 1200 baud and closes it to restart into the DFU bootloader.
    cdc_line_coding_t coding;
    tud_cdc_get_line_coding(&coding);
    if (coding.bit_rate == 1200) board_reset_to_dfu();
  }
}
