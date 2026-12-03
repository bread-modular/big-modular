# MULTI-MIX firmware (CH32V307RCT6)

USB 2.0 High-Speed device **"Bread Modular Multi-Mix"** for the PCM3168A carrier: USB audio
6 in / 4 out (24-bit, 48 kHz), USB-MIDI (two ports) and a console. Built on
modules/usb-audio-max 1.1.0 (USB driver, TDM, codec, stream buffers + feedback, DFU), with the
MULTI-MIX MCU board's pins (`../docs/research.md` section 5). TinyUSB + WCH peripheral library,
bare metal, built and flashed through the shared `opt/ch32v307-tools`.

**0.3.0 (2026-12-01): steps 1-3 of the plan below + the knob part of step 4.** The mixer makes
SEND A, SEND B and OUT from IN 1-4 and the returns, with the 15 knobs read through the mux and sent as
MIDI CCs. Not calibrated (nominal levels). Patch detect is not done yet, so an RTN input plays the jack
and the host's RTN channel added together, and an empty input is not muted. 0.3.0 adds a SysEx request
for every knob's CC and keeps old CCs / MIDI IN messages from piling up while no program reads the
ports. **0.4.2 (first as 0.3.1) sends every knob's CC when a program opens the Knobs / MIDI IN port** (below), so a DAW
learns the knob positions without a request. **`monitor/`** is a PC program (web page) that shows the 6 inputs, the 15 knobs and MIDI IN, and
plays a PC-made copy of the mix to the USB 1 / USB 2 jacks.

**0.4.4 (2026-12-03): MAIN sends no CC; turning it sends the other knobs** (user: to sync the DAW to the knobs). MAIN's
CC7 on MIDI channel 5 is gone everywhere (moves, port open, SysEx request). Each 1/64 of MAIN's travel (about 4 degrees)
sends the CCs of the other 14 knobs with their current values, also while turning (about 60 times over a full turn).
MAIN's audio level is unchanged. PC-tested and flashed on the first board (bench notes below).

**0.4.0 (2026-12-02): settings** saved in flash and set over the console (`cfg`, section
[Settings](#settings)) for the module's web settings page: the USB product name, the mix gain law (`pot`
lin / log), the CC law of the knobs (`cc` lin / log / ilog) and each return's source (`rtna` / `rtnb`
jack / usb / both). Defaults = 0.3.0's behaviour. Compiled + PC-tested, **not flashed**.

**0.4.1 (2026-12-02): bench fixes for the settings page.** The `cfg` query starts with `cfg fw=<version>`;
`cfg save` tells a failed flash write (`cfg err flash write`) from a bad read-back (`cfg err verify`). Bug
fixed: in 0.4.0 a name shorter than the one before it (e.g. `cfg name Bench Test` over the default) left the
old name's tail after the NUL in RAM, so the read-back compare failed and `cfg save` answered `cfg err save
failed` although the record **was** written (it loads at the next start). The read-back now compares the name
as a string and `cfg name` clears the buffer. PC test `tools/test_settings.c` (stub flash). **New factory
defaults** (user, 2026-12-02): `pot lin` (unchanged), `cc ilog` (CC = 127 x cbrt(p), so a DAW fader follows about
the travel of the module's linear mix), `rtna` / `rtnb` `jack` (the returns play the RTN jacks only, the host's
RTN A / RTN B channels are ignored); name unchanged. They apply to a module with a blank (or bad) settings page and
after `cfg reset`; a saved record keeps its values. The console's help chunk with the `cfg` lines went over the
512-byte print buffer and lost its last lines (`cfg save ... ~0.5 s)`, `cfg reset`); split in two.

**0.4.1 on the bench (2026-12-02, `./flash.sh`, `tools/console.py`).** The module ran 0.4.0, and its settings page
already held a record the user's 0.4.0 save had written (name `BM Multi Mix 1`, `cc lin`, both returns `jack`) although
0.4.0 had answered an error: the shorter-name bug above. Under 0.4.1: `cfg` starts with `cfg fw=0.4.1`; `cfg name BM
Multi Mix 1` + `cfg save` -> `cfg ok save` (record already equal, no write); `cfg reset` -> pot lin, cc ilog, rtna /
rtnb jack, `cfg save` -> `cfg ok save` (written, 18,987 us); `cfg name BM Multi Mix 1`, `cfg cc log`, `cfg rtn b both`
over the default name + `cfg save` (18,992 us) survived `reboot` and a re-flash with `./flash.sh`, and the USB
product string read `BM Multi Mix 1` after the reboot; the defaults saved again at the end survive `reboot`
(`status`: flash saved). Audio restarted after each write (TDM ovr / udr / slip 0). Not tried: the web page,
macOS / Windows names, a write failure (none seen).

**0.4.3 (2026-12-02): no more click + silence from the codec check.** User, during a set: now and then a
crackle and about a second of silence, on the OUT jack and in the USB recording of every channel, while another
module recorded at the same time was clean. `status` after that set (0.4.1, 55 min up, 31 min of USB streaming)
said `restarts 2` and `Last: codec stopped answering on I2C, restarted` with every stream, TDM, USB and mixer
counter at 0: the audio path and the CPU load were fine, the firmware itself had reset the codec after **one**
failed read of its once-a-second codec check (0.71 s of silence in the recording, measured below).

- **Cause** (traced on the board): `codec_read()` set the ACK bit again right after the data byte, a
  read-modify-write of the I2C `CTLR1` register while the STOP of that read was still going out. The controller
  clears the STOP bit when the STOP has been sent; when an interrupt fell between the read and the write of that
  update, the old value put the bit back. This second STOP request stayed pending on the idle bus (`CTLR1` 0601h
  before the next START), ended the next transfer right after its address byte, and the abort then asked for a
  STOP again, so every read failed until the restart reset the peripheral. With USB audio streaming (17 USB
  interrupts per ms) about one read in 1000-2000 left a STOP behind: one dropout per 20-30 min of streaming.
  Without streaming 9300 reads passed. Not a hardware fault: both lines were high and the codec ran on.
- **Fix** (`src/codec.c`): ACK is never enabled (master, one data byte per read), so `CTLR1` is not written
  while a STOP is pending, and a START waits until the STOP bit and BUSY are clear; the flags are polled in
  `STAR1` only (`STAR2`, read after `STAR1`, clears an ADDR flag that was set in between: it is read only to
  clear ADDR); a failed transfer is followed by a bus clear + peripheral reset instead of a STOP request.
- **One failed read no longer restarts the audio** (`src/audio.c`): a codec check tries 3 times, and only 3
  failed checks in a row (3 s) restart the codec. A codec that has really reset stops its clocks, which
  `tdm_check` sees within 20 ms as before.
- `status` has an `I2C:` line (failed transfers, failed codec checks, step and registers of the last failure);
  `i2cfail <n>` makes the next n transfers fail (bench test of the two points above).

modules/usb-audio-max 1.1.0 has the same `codec_read()` and the same check: ported there as 1.1.1.
modules/usb-audio 1.1.0 has the same `codec_read()` but no check while it plays (no dropout there): its
transfers are rewritten the same way as 1.1.1. Both compiled only, not flashed (their READMEs).

```sh
./setup.sh      # once: RISC-V GCC, TinyUSB, WCH SDK, wchisp (pinned)
./compile.sh    # -> multi-mix/.build/multi-mix.bin
./flash.sh      # build + write over the panel USB-C, no buttons (the running firmware restarts into its DFU bootloader)
./flash.sh --full        # first install / recovery: hold BOOT (SW2), press RESET (SW1), release BOOT (WCH ROM bootloader)
./flash.sh --bootloader  # rewrite only the DFU bootloader, through the running firmware's console
tools/console.py status  # console commands from the shell (pyserial, or plain termios without it)
tools/longrun.py --minutes 60 --stream-only   # play 4 + record 6 over ALSA, check the stream counters
tools/mixtest.py         # mixer bench test: routing (DAC zero flags), levels from the host, knob CCs
monitor/run.sh           # the monitor page on http://localhost:3010 (holds the sound card while it runs)
cc -std=c11 -O1 -Wall -Wextra -Imulti-mix/src tools/test_mixer.c multi-mix/src/mixer.c -lm -o /tmp/m && /tmp/m
cc -std=c11 -Wall -Wextra -Imulti-mix/src tools/test_midi_stream.c multi-mix/src/midi_stream.c -o /tmp/t && /tmp/t
cc -std=gnu11 -Wall -Wextra -Imulti-mix/src tools/test_settings.c -o /tmp/s && /tmp/s
```

USB IDs (pid.codes **test** PIDs, development only): firmware `1209:0005`, DFU bootloader
`1209:0006` (modules/usb-audio uses `0001` / `0002`, modules/usb-audio-max `0003` / `0004`, so all
three can be on one host). `flash.sh --dfu` needs a udev rule for `1209:0006` (else `sudo`): on
azero2 it is `/etc/udev/rules.d/63-big-modular-multi-mix.rules`, added by hand on 2026-12-01 until
Azero OS's `63-azero-flash.rules` carries it.

## What the host sees

| Interface | |
|---|---|
| USB Audio Class 2 (driverless: Linux, macOS, Windows 10 1703+) | **6 in**: IN 1-4, RTN A, RTN B, straight from the jacks (before any knob: the DAW gets the knobs as MIDI). **4 out**: USB 1, USB 2 (the two jacks), RTN A, RTN B (the return feeds of the mixer; by setting `rtna` / `rtnb`: added to the RTN jack's signal (`both`, 0.3.0 / 0.4.0 default), alone (`usb`) or unused (`jack`, default since 0.4.1); patch detect (step 4) is still open). 24-bit in 32-bit slots, 48 kHz only, asynchronous: the codec oscillator is the clock, the host follows it through the feedback endpoint. Channels named as on the panel. No MAIN mix to the host (user, 2026-12-01) |
| USB-MIDI 1.0 | port 1 **Knobs** (14 knobs as CCs on change: mixer channel n on MIDI channel n with VOL = CC7, SEND A = CC91, SEND B = CC93; MIDI channel 5: RETURN A = CC91, RETURN B = CC93; **MAIN has no CC: turning it sends the other 14** (0.4.4; CC7 on channel 5 before); 7-bit, law by setting `cc`: inverse log (cbrt) by default since 0.4.1, linear before), port 2 **MIDI IN** (the panel's MIDI IN jack, forwarded as received). Linux names them "Bread Modular Multi-Mix Knobs" / "... MIDI IN" (the product name, setting `name`). From the host only **`F0 7D 4D 4D 01 F7`** on the Knobs port is used (7D = non-commercial ID, "MM", 01 = send every knob): all 14 CCs go out with their current values (`monitor/` sends it when it opens the port); everything else is counted and dropped. **Nothing piles up while no program reads the ports** (Linux polls the endpoint only while a port is open; 0.2.0 queued about 260 old CCs): a changed knob waits as one value, its latest, and goes out when the endpoint has no transfer waiting; MIDI IN messages are dropped once a transfer has waited 100 ms (counted in `midi`). A program opening the port gets at most the one transfer that was waiting (Linux dropped it on the bench), then the current values. **0.4.2 (first as 0.3.1): every knob on port open.** While nothing else goes out, a zero-length transfer is queued on the endpoint 20 ms after the last one was taken (0 bytes, no MIDI for the host); it waits while no program reads, and when the host takes it after not reading (a program opened a port: on Linux the endpoint is polled only then) all 14 CCs go out with their current values. Nothing repeats, so MIDI learn, recording and automation see only real knob moves (and the 14 CCs when MAIN is turned). macOS reads the endpoint all the time (expected, not tested): there the dump goes out once at enumeration, and a DAW started later needs a turn of MAIN (0.4.4) or the SysEx request. Windows not tested |
| CDC serial ("Multi-Mix console", any baud) | commands below |

Product string (iProduct): the `name` setting, default "Bread Modular Multi-Mix". The audio-control and
MIDI interfaces carry the same string index (as before 0.4.0), so they show the name too; the
manufacturer ("Bread Modular"), console, audio and channel / MIDI port strings are fixed. Serial number:
the chip's 64-bit unique ID, so linked units are told apart.

## Signal path

| | |
|---|---|
| Codec | PCM3168A on I2C2 (100 kHz) at 0x44 (ADR0 = GND, ADR1 = R15 to GND). After every reset: DAC slave, 24-bit I2S-mode TDM (41h = 06h); **ADC high-pass on** (52h = 00h; the inputs are AC-coupled, it removes the converter offset); ADC 1-6 single-ended (53h = 3Fh) and inverted against the inverting input drivers (54h = 3Fh); then, as clock master, ADC master 512 fS from Y1 (51h = 26h): 48 kHz, BCK 12.288 MHz |
| TDM | I2S3 slave RX <- DOUT1 (PB5; ADC 1-6 in slots 1-6), I2S2 slave TX -> DIN1 (PB15 -> R110; DAC slots 1-8), 32-bit words, circular DMA (DMA2 ch1 RX, DMA1 ch5 TX), 48 frames per half (1 ms). PB14 (tied to PB15) stays an input. Start and frame position as modules/usb-audio-max (both slaves armed while the codec holds BCK still; the slot position is found from the data after 400 ms) |
| Jack outputs | codec DAC per jack (`../docs/research.md` D4a): SEND A = VOUT5, SEND B = VOUT3, OUT = VOUT4, USB 1 = VOUT1, USB 2 = VOUT2; VOUT6-8 get zeros. SEND A / SEND B / OUT from the mixer, host USB 1 / USB 2 straight to their jacks |
| Mixer (`src/mixer.c`) | As modules/4mix, unity at full CW: **SEND A** = sum(IN n x VOL n x SEND A n), **SEND B** alike (post-fader), **OUT** = MAIN x (sum(IN n x VOL n) + RTN A x RETURN A + RTN B x RETURN B); RTN A / B = jack + host channel, or one of them (settings `rtna` / `rtnb`; patch detect still open); the returns are not in the sends. Gain law by setting `pot` on every path (VOL, SEND A / B, RETURN A / B, MAIN): `lin` gain = knob position p (the B50K pots, user; default) or `log` gain = p^3; 0 = exact silence, 1 at full CW; nominal trim 7.07 / 7.2 V so 1 V in is 1 V out. 64-bit sums, clipped to 24-bit full scale (counted per output, no wrap). Gains follow the knobs through a one-pole per sample (256 samples = 5.3 ms), so knob moves do not click. Runs in the TX half from the RX half of the same millisecond (`tdm.c` services RX half h before TX half h, waiting up to 20 us; counted if it ever misses): about 2 ms from ADC data to DAC data |
| Knobs (`src/knobs.c`) | 74HC4067 (MUX_S0-S3 = PC2, PC3, PA0, PA1) -> R61 1k -> PC1 = ADC_IN11, mux order of `../docs/research.md` section 3. Main loop: one knob at a time, 1 ms for the mux to settle, 32 ADC reads averaged (each knob about every 19 ms); 8-count hysteresis, 48-count dead zones at both ends (fully CCW = 0, fully CW = 1); CC value = round(127 x f(p)) by setting `cc` (`lin` p, `log` p^3, `ilog` cbrt(p); exactly 0 / 127 at the ends), CC hysteresis of 0.75 step on that value (a still knob at +/-14 counts of read noise sends no CCs with `lin` / `log`, PC test; `ilog` stretches the bottom of the travel, so there a step of the held reading can be a CC step: one in 234,400 noisy reads in the PC test). CCs go out after the first full scan, all waiting ones in one USB transfer when the MIDI IN endpoint has none waiting (one pending value per knob, the latest; `status` counts the replaced ones); the SysEx request above and a MAIN move of 1/64 of the travel since the last one it sent (0.4.4) send all 14. `knob` sets a knob from the console instead of its pot (bench tests, CCs too) |
| Levels (nominal, not calibrated) | IN +/-7.07 V and OUT +/-7.2 V at full scale (`../docs/research.md` section 2). No DC calibration (usb-audio-max's `cal` is dropped: the inputs are AC-coupled) |
| Clock link | LINK_N (PA2) high: clock master, as above. **LINK_N low (CLK IN connected): not started yet** (step 6): the codec stays in reset (ADC slave), `status` says so and the firmware retries every 2 s. A ribbon plugged in while running as master stops the codec at once (the link receiver would drive BCK / LRCK against the ADC) |
| MIDI IN | USART1 RX (PA10), 31250 baud 8N1, not inverted, interrupt at the USBHS priority into a 256-byte ring; the main loop turns the bytes into USB-MIDI packets (`src/midi_stream.c`: running status, real time inside messages, system common, SysEx; undefined bytes and data without a status dropped), dropped instead of queued while the host is not reading (above). PC-tested (`tools/test_midi_stream.c`, also the host SysEx assembler), **not tested with a MIDI source yet** |
| CPU / USB | As modules/usb-audio-max: the USBHS interrupt only captures transfer status, a software interrupt (the audio worker) processes the USB transfers and the TDM halves. APB2 = HCLK / 2 (72 MHz) for the ADC clock (knob step) and USART1 |

## Console

Open the CDC port (e.g. `picocom /dev/ttyACM0`) and press Enter, or `tools/console.py <command>`.

| Command | |
|---|---|
| `status` / Enter | firmware, uptime + reset cause, USB, codec + LINK_N, TDM frame position, stream buffers + feedback, error counters, the reason of the last audio restart (`Last:`), codec I2C failures (`I2C:`, 0.4.3), iso packets, worker timing, MIDI counters, settings (`Cfg:` line: the five values, saved or not, the last flash write time), jack output sources |
| `meter` | toggle a 2 Hz line: frame rate, IN 1-4 / RTN A / RTN B mean and peak-to-peak volts, and the peak volts sent to each jack output (nominal scale) |
| `tone [jack]` | 1 kHz sine at half scale (3.6 V peak) on a jack output instead of its signal, default all. Jacks: `senda`, `sendb`, `out` (or `main`), `usb1`, `usb2`, `1`-`5`, `all` |
| `dc <jack> <volts>` | DC on a jack output (nominal scale; the outputs are DC-coupled) |
| `off` | every jack output back to its signal |
| `knobs` | the 15 knobs: averaged ADC reading (min..max of single reads since the last `knobs`), position, CC value (`-` for MAIN), pot or console |
| `knob <k> <v>` | set knob `k` (`1v 1a 1b` .. `4v 4a 4b`, `rtna`, `rtnb`, `main`, `all`) to `v` % instead of its pot (its CC, or for `main` the other 14, is sent as from the pot), `auto` = back to the pot |
| `cfg` ... | the settings, [below](#settings) |
| `midi` | MIDI counters (jack bytes, packets, dropped while the host was not reading, host reading yes / no, port opens (every knob sent), empty probes, dump requests) and the last 16 bytes from the jack |
| `i2cfail <n>` | bench test (0.4.3): the next n codec I2C transfers fail without touching the bus. 1-8 must not restart the audio, 9 (three codec checks of three tries) must |
| `regs`, `raw`, `align`, `misses`, `restart [s]`, `reboot`, `dfu`, `blwrite` | as modules/usb-audio-max |

## Settings

Since 0.4.0. One live copy in RAM, which the firmware uses at once; **only `cfg save` writes flash**, so a
power cycle without it goes back to the saved (or default) values.

| Key | Values | Default | Effect |
|---|---|---|---|
| `name` | 1..32 printable ASCII (0x20..0x7E), no `=`; leading / trailing spaces trimmed | `Bread Modular Multi-Mix` | USB product string (iProduct). Served from RAM at every descriptor request, so it shows after the next enumeration (re-plug or USB reset), no rebuild. Hosts may cache names per VID:PID |
| `pot` | `lin`, `log` | `lin` | mix gain law on every path: `lin` gain = p, `log` gain = p^3 |
| `cc` | `lin`, `log`, `ilog` | `ilog` (0.4.1; `lin` in 0.4.0) | outgoing knob CC value = round(127 x p), round(127 x p^3), round(127 x cbrt(p)); CC numbers, channels and the hysteresis unchanged; a knob whose value changes with the law sends its new CC at its next reading |
| `rtna`, `rtnb` | `jack`, `usb`, `both` | `jack` (0.4.1; `both` in 0.4.0) | what feeds RETURN A / B: only the RTN jack, only the host's RTN channel, or both added (as 0.3.0). The returns stay out of the sends |

p = knob position 0..1 (after the dead zones). The curves at 0 / 25 / 50 / 75 / 100 %:

| | 0 % | 25 % | 50 % | 75 % | 100 % |
|---|---|---|---|---|---|
| `pot lin` gain | 0 | 0.25 (-12.0 dB) | 0.5 (-6.0 dB) | 0.75 (-2.5 dB) | 1 |
| `pot log` gain | 0 | 0.0156 (-36.1 dB) | 0.125 (-18.1 dB) | 0.42 (-7.5 dB) | 1 |
| `cc lin` | 0 | 32 | 64 | 95 | 127 |
| `cc log` | 0 | 2 | 16 | 54 | 127 |
| `cc ilog` | 0 | 80 | 101 | 115 | 127 |

**Console protocol** (the web settings page is coded against it; each line ends in CRLF and starts with
`cfg `, no other decoration; the console echoes the typed command and prints `> ` after the reply):

| Send | Reply |
|---|---|
| `cfg` | `cfg fw=<version>` (0.4.1+, the firmware version, e.g. `0.4.1`), `cfg name=<name>`, `cfg pot=<lin\|log>`, `cfg cc=<lin\|log\|ilog>`, `cfg rtna=<jack\|usb\|both>`, `cfg rtnb=<jack\|usb\|both>`, `cfg end` (one line each, this order) |
| `cfg name <text>` | `cfg ok name` |
| `cfg pot <lin\|log>` | `cfg ok pot` |
| `cfg cc <lin\|log\|ilog>` | `cfg ok cc` |
| `cfg rtn a <jack\|usb\|both>`, `cfg rtn b <...>` | `cfg ok rtn a`, `cfg ok rtn b` |
| `cfg save` | `cfg ok save`: written to flash and read back (decoded and compared with RAM); nothing is written when flash already holds the same record. `cfg err flash write`: erase / program / page compare failed (0.4.1+); `cfg err verify`: the page does not decode to the live settings (0.4.1+) |
| `cfg reset` | `cfg ok reset`: RAM back to the defaults, flash untouched until `cfg save` |
| anything wrong | `cfg err <reason>`: `name empty`, `name too long`, `name not printable ascii`, `name has =`, `pot must be lin or log`, `cc must be lin, log or ilog`, `rtn must be a or b`, `rtn must be jack, usb or both`, `save takes no value`, `reset takes no value`, `unknown setting`, `line too long` (over 95 characters), `flash write`, `verify`, `save failed` (live settings out of range, nothing written; 0.4.0: every save failure) |

**Flash.** One packed 52-byte record (magic `MMFG`, version 1, size, name NUL-padded to 33 bytes, the four
codes, 3 reserved bytes, CRC-32 of the bytes before it) at the start of the **settings page, flash
0x0003FF00..0x0003FFFF** (the last 256-byte fast-mode page of the 256 KiB code flash, read through the
0x0803FF00 alias; `src/board.h`). It is safe because nothing else ever writes there: the application is
linked into 0x00004000..0x0003FBFF (`__FLASH_SIZE=239K`, 0.4.0 image ends at 0x00014FBC), the DFU bootloader
lives in 0x00000000..0x00003FFF and erases / programs only the 256-byte pages of the image it receives
(never past the linked image), and `blwrite` / `board_write_bootloader` rewrites only 0x00000000..0x00003FFF.
So the settings survive `flash.sh` and `flash.sh --bootloader`; `flash.sh --full` (WCH ROM bootloader) erases
the chip and with it the settings. At start-up (before USB) the record is checked (magic, version, size, CRC,
every field in range); a blank page (0xE339E339) or a bad record gives the defaults, never a hang; `status`
says which.

**Save time.** `cfg save` runs in the main loop: it stops TDM and the codec (as modules/usb-audio-max `cal`:
the write halves HCLK to 72 MHz for the flash clock limit and stalls flash reads), erases + programs +
verifies the page and restarts the audio. The main loop blocks for the flash part: **about 18 ms** by the
datasheet (CH32V303/305/307 DS, table 4-20: 256-byte page erase 16 ms, page program 2 ms typical), **not
measured yet**; `status` shows the measured erase + program + verify time of the last write (SysTick, `last
flash write ... us`). The USB interrupt keeps running meanwhile. The jacks and USB audio are silent while
the codec restarts, **about 0.5 s** (estimate: codec reset + set-up + the 400 ms frame-position measurement,
as a `restart`). Flash endurance 10k cycles minimum (datasheet table 4-21).

## Monitor (`monitor/`, 2026-12-01)

A PC program to watch the module and hear a PC copy of its mix: `monitor/run.sh` (Linux, Python 3 + numpy;
ALSA through libasound with ctypes, nothing else to install) serves a page on **http://localhost:3010**
(`--lan` for other machines, `PORT=` / `--port` for another port; an earlier monitor on the port is stopped).

- **Inputs:** IN 1-4 and RTN A / RTN B (the 6 capture channels): an `in` meter (the jack, before any knob) and a
  `post` meter (after the channel's VOL, or the RETURN level, before MAIN) per strip, peak dB of full scale and
  volts (nominal 7.07 V), clip shown inverted.
- **Knobs:** all 15 as dials with their CC value and gain (dB; MAIN shows `no cc` with firmware >= 0.4.4), lit (inverted label) while they move; a log of
  every Knobs-port message with its knob name. The page asks for every knob at start (the SysEx above,
  firmware >= 0.3.0) and on `sync knobs`.
- **MIDI IN:** a decoded log of the MIDI IN port (notes, CCs, program, bend, transport, SysEx), activity, message
  count and the clock tempo (clock and active sensing are counted, not logged).
- **PC mix to USB:** the firmware's mix law (`src/mixer.h`) computed on the PC from the 6 inputs and the knob CCs
  (CC / 127, linear; gains ramped over each 5 ms block; it assumes `cfg pot lin` / `cc lin`: with
  other laws its PC mix no longer matches the module's; since 0.4.1 the default CC law is `ilog`, so set `cfg cc lin`
  first; MAIN counts as fully up with firmware >= 0.4.4, which sends no CC for it), scaled so 1 V in is 1 V out: OUT, SEND A, SEND B. Each
  USB jack plays one of: PC OUT (default for both), PC SEND A / SEND B, one input straight, a 1 kHz 1 V test tone,
  or nothing. The host's RTN A / RTN B feeds get silence, so the module's own SEND A / SEND B / OUT jacks are
  unchanged.
- ALSA `hw:` directly, 48 kHz S32_LE, 5 ms periods, 20 ms buffers (`--latency-ms`); xruns and CPU in the header.
  It holds the sound card and both MIDI ports while it runs (stop it before `tools/longrun.py` / `mixtest.py`);
  it reconnects after a re-flash or re-plug.

## Plan (2026-12-01, user decisions included)

1. **Base** (0.1.0): pin map, name, USB IDs, codec HPF on, no DC calibration. Done.
2. **USB device** (0.1.0): 6 in / 4 out, USB-MIDI (Knobs, MIDI IN), console, serial from the chip ID. Done.
3. **Mixer** in the audio worker: MAIN = channels x VOL + returns x level, all x MAIN; SEND A / B
   post-fader; gains smoothed (no zipper clicks), outputs clipped safely; input -> output trim
   7.07 / 7.2; PC test (`tools/test_mixer.c`). Done in 0.2.0.
4. **Knobs and patch detect** (knobs done in 0.2.0, not tried with pots; patch detect open, needs the
   jacks): one knob per 1 ms, averaged with hysteresis; **linear**
   volume law, as the B50K pots (user); MIDI CCs on change: VOL = **CC7** (channel volume, user),
   SEND A = CC91, SEND B = CC93, mixer channel n on MIDI channel n, RTN A / B levels and MAIN on
   channel 5. NORM probe as a pseudo-random pattern on PA8, matched in each input: an empty input is
   muted, an empty RTN jack takes its signal from USB.
5. **MIDI IN** -> USB-MIDI: code in 0.1.0 (above), no backlog in 0.3.0, bench test with a MIDI source open
   (the monitor's MIDI IN log shows what arrives).
6. **Clock slave**: start both I2S slaves on the running link clock, frame position from the data,
   DAC check with the zero flags; counting BCK on TIM2 as the fallback. Needs two units.
7. **Settings and tests**: settings saved in flash, set from the console / web page (0.4.0: name, laws,
   return sources; more MIDI settings later); tone-based loop tests; long run.

## Bench results (first board)

### Bring-up (2026-12-01, usb-audio-max 1.1.0 with the MULTI-MIX pin map, `../research/bringup/`)

USB high speed, DFU without buttons; codec at 0x44, every register reads back; 48000 frames/s,
slot 1 at stream bit 129, all 6 ADC LSBs toggling; `tone 4` set only DAC4's zero flag; 6 s of
8-out / 6-in ALSA streaming with 0 missed packets; inputs idle at -47 .. -72 mV (codec offset, HPF
off then), 0.4 mV p-p; mux and ADC read (the pots are not soldered, so the wipers float); NORM
probe toggles on PA8 (no jacks, so nothing to pick it up); LINK_N / VBUS high.

### Firmware 0.1.0 (2026-12-01)

- Install: new DFU bootloader written through the bring-up firmware's `blwrite`, then the application
  over DFU `1209:0006` as `azero` (no `sudo`, the udev rule above). Afterwards `./flash.sh` (1200 baud
  touch -> DFU -> back as `1209:0005`) and `./flash.sh --bootloader` both work without buttons.
- Host (Linux, ALSA): card `MultiMix`, playback 4 ch / capture 6 ch, S32_LE, 48 kHz, async + feedback;
  MIDI ports "Bread Modular Multi-Mix Knobs" / "... MIDI IN"; console on `ttyACM`.
- Codec: running, 52h = 00h (HPF on). Inputs (nothing patched, no jacks): mean 0.000 .. -0.003 mV,
  noise 40-56 uV rms, 0.35-0.50 mV p-p.
- Mapping by the DAC zero flags (45h): host USB 1 -> DAC1, USB 2 -> DAC2, RTN A / RTN B -> none (no
  mixer yet); `tone senda` -> DAC5, `sendb` -> DAC3, `out` -> DAC4, `usb1` -> DAC1, `usb2` -> DAC2.
- Streaming, `tools/longrun.py --stream-only`, 1 + 2 min: 0 missed iso packets, 0 OUT / IN underruns
  or overruns, 0 TDM errors, 1 start, worst processing delay 56 us, worker halves <= 190 us; no host
  errors.
- USB-MIDI host -> device: 3 messages sent with `amidi`, counted and dropped.
- Not tested: anything analog at the jacks (not soldered), MIDI IN from a source, the clock link.

### Firmware 0.2.0 (2026-12-01): mixer, knobs as CCs

Pots and jacks not soldered, so the knobs were set from the console (`knob`) and nothing analog was
measured at a jack. Flashed with `./flash.sh` (no buttons).

- PC test `tools/test_mixer.c`: 24 checks pass (unity and linear law, sends post-fader, VOL 0 = exact
  silence, returns not in the sends, clipping without wrap, gain smoothing without a jump and back to
  exactly 0, knob dead zones / hysteresis / CC values). At +/-25 counts of read noise (the worst the
  bring-up saw on the grounded mux input) a still knob would send one stray CC about every 139 s.
- `tools/mixtest.py` on the board, 28 checks pass:
  - routing by the DAC zero flags (45h), from the inputs' idle noise: each channel's VOL + MAIN reaches
    only OUT (DAC4), VOL + SEND A only SEND A (DAC5), VOL + SEND B only SEND B (DAC3), for IN 1-4; VOL 0
    mutes all three; RETURN A / RETURN B + MAIN reach only OUT; MAIN 0 silences OUT;
  - levels from the host's RTN A / RTN B (console meter, nominal volts): 3.535 V for 0.5 FS at unity,
    MAIN 50 % 1.767 V, RETURN A 25 % 0.883 V, RETURN B 50 % x MAIN 70 % 0.618 V (all within 1 mV of the
    expected value); the returns stay out of the sends; two 0.9 FS returns in phase clip OUT at 7.2 V,
    counted, no wrap;
  - knob CCs: console values come out as B0 07 40, B1 5B 7F, B2 5D 20, B3 07 7F, B4 07 7F, B4 5B 40,
    B4 5D 7F, B0 07 00 on the Knobs port.
- Streaming with every knob at 100 %, `tools/longrun.py --minutes 3 --stream-only`: 0 missed iso packets,
  0 OUT / IN underruns or overruns, 0 TDM errors, 1 start, worst processing delay 82 us; worker halves
  RX <= 194 us / TX <= 354 us (of 1 ms); TX half waited <= 1.9 us for its RX half, never missed it.
- Not tested: real pots (floating wipers now, so without `knob` overrides the gains and CCs follow the
  noise), anything at the jacks, patch detect (not written), MIDI IN from a source, the clock link.

### Firmware 0.4.4 (2026-12-03): MAIN sends the other knobs' CCs, on the board

`./compile.sh` without warnings (application text 70,020 bytes). `tools/test_mixer.c` (two new checks: a still MAIN at
+/-25 counts of read noise never sends, a slow full turn sends 60 times each way), `tools/test_settings.c` and
`tools/test_midi_stream.c` pass. `tools/mixtest.py` part 3 now expects the port-open CCs, the 14 CCs on a MAIN move and
no MAIN CC (0 / 100 % values, so any `cfg cc` law); not run.

Flashed with `./flash.sh` on 2026-12-03 (0.4.3 -> 0.4.4, settings kept, BreadMix reconnected by itself). From the
`status` counters, with the user turning the pots: 14 CCs at the port open; then MAIN's pot went from 85 to 100 % with
33 sends (14 + 33 x 14 = 476 of the 478 CCs sent by then, so it was turned back and forth); afterwards MAIN stood still
and the send count stayed at 34 while other knobs sent their own CCs. Audio: 0 underruns, overruns, TDM and I2C errors
after the flash. Not verified: the CC contents on the wire (BreadMix held the MIDI port) and what the DAW does with
them, `tools/mixtest.py`, the monitor with 0.4.4.

### Firmware 0.4.3 (2026-12-02): codec I2C fix, on the board

Host: Linux, `arecord` 6 ch + `aplay` 4 ch (silence) on `hw:` for the streaming runs; the console's `regs`
(31 codec reads) looped at about 110 reads/s as the load on the I2C code (the firmware itself reads once a
second). Flashed with `./flash.sh`; the board now runs 0.4.3 (0.4.2's port-open CC dump came with it, not
checked again here).

- **Before, 0.4.1 as the user played it:** streaming, 18,693 good reads in 176 s: **9 failures, 9 audio restarts**
  (`restarts` 1 -> 10, `Last: codec stopped answering on I2C`), each one the read that failed and every read after
  it until the restart. Not streaming: 9,300 reads, 0 failed.
- **Trace build** (0.4.2 + the state kept at each failed transfer), streaming: first failure after 1,240 and after
  310 reads. Every failed transfer (11 and 23) had `CTLR1` 0601h **before its START** (STOP pending on an idle
  bus), failed at the address byte with `STAR1` 0000 / `STAR2` 0000 (no longer master, bus not busy), SCL and SDA
  high, and had `CTLR1` 0601h again after the abort's STOP request.
- **0.4.3, streaming:** 21,700 reads, then a 21.5 min soak with 142,507 reads: **0 failed transfers, 0 restarts**;
  OUT / IN underruns and overruns 0, TDM errors 0, missed iso packets 0, worker halves RX <= 168 / TX <= 344 us.
  (Three `regs` commands of the soak got no reply within 3 s on the console; nothing counted in the firmware.)
- **`i2cfail`**, streaming: 1, 3 and 6 failed transfers (0, 1 and 2 failed codec checks) did not restart the
  audio; 9 (three checks in a row) did. The 6-channel recording made over that test has one gap, at the forced
  restart: **710 ms** of digital silence. Reads after each injected failure worked (bus clear + peripheral reset
  with the codec running).
- Clean `./compile.sh` without warnings (application text 69,900 bytes); `tools/test_mixer.c`,
  `tools/test_settings.c` and `tools/test_midi_stream.c` pass.
- **30 min with the user playing into it** (2026-12-02, 0.4.3, music on IN 1 / 2 / 4 and both returns, IN 3
  without a signal; `arecord` 6 ch + `aplay` 4 ch of silence, `status` every minute; script and log in
  `research/live-watch/`): **0 audio restarts, 0 failed I2C transfers** (`restarts` 2 and `I2C: failed
  transfers 19` stayed as the `i2cfail` test above left them), OUT / IN underruns and overruns 0, TDM errors 0,
  missed iso packets 0, VBUS dips / unplugs 0, mixer clipped samples 0, host xruns 0. In the 30.0 min recording
  no stretch of 3 or more samples in which no channel changed, after the 12 zero samples of the stream start
  (a restart sends 710 ms of them); IN 3 (noise only, 10 ms blocks at -76 dBFS median) had no block above
  -69 dBFS; peaks IN 1 -4.6 dBFS, the others -23.7 to -28.5 dBFS. Clicks inside the music itself were not looked
  for by the script (drum hits look the same); the user listened.
- Not tested: a long set by the user without this PC, macOS / Windows hosts. While the module was on this PC it
  left USB twice (16:48:24 and 16:48:56) and the second time came back with `last reset: power on`: the user
  changed the power supply then.

### Firmware 0.4.2 (2026-12-02): every knob's CC when a program opens the port, on 0.4.1

The 0.3.1 change below, merged onto 0.4.1 (main). Clean `./compile.sh` without warnings (application 69,824 bytes); `tools/test_mixer.c`, `tools/test_settings.c` and `tools/test_midi_stream.c` pass; **not flashed** (the board runs 0.4.1).

### Firmware 0.4.0 (2026-12-02): settings, PC only

Not flashed, nothing run on the board (it stays on 0.3.0).

- `./compile.sh` (clean build): no warnings; application 69,564 bytes, ends at 0x00014FBC, the linker region
  stops at 0x0003FC00, below the settings page.
- `tools/test_mixer.c`: 45 checks pass (the 23 earlier ones + 22 new; plus the two info lines): `pot lin` / `log` gains at 0 / 25 / 50 /
  75 / 100 % within 1e-8 of 0, .25, .5, .75, 1 and 0, 1/64, 1/8, 27/64, 1; the law on all 14 paths; log audio
  OUT = IN / 8, SEND A = IN / 64; the three curves monotonic with exact ends; every CC law = round(127 x f(p)) at
  all 65,537 positions (half up, also at the cbrt(1/8) tie), 0 / 127 at the ends whatever the last value; still
  knob and slow sweeps with each CC law; `rtna` / `rtnb` jack / usb / both sums exact and out of the sends, and
  the two returns set apart.
- The `cfg` command and `settings.c` built on the PC against a stub flash page (one-off, not kept): replies as
  in the table above, a 34-character name refused, save writes once and not again when unchanged, a reload
  decodes the same values, a blank page and a flipped bit give the defaults, a failed write gives `cfg err save
  failed`.
- Not verified: anything on the hardware (flash write and its time, the audio restart around it, the name after
  re-enumeration on Linux / macOS / Windows, the laws by ear).

### Firmware 0.3.1 (2026-12-01): every knob's CC when a program opens the port (branch build, now in 0.4.2)

User: the DAW did not know the knobs' start positions. Every knob goes out when the host starts reading the
MIDI IN endpoint (zero-length probe, above), instead of a periodic resend (that would catch MIDI learn, write
into recordings and fight automation). Compiled (no warnings), `tools/test_midi_stream.c` and
`tools/test_mixer.c` pass. **Flashed 2026-12-01** with `./flash.sh` (monitor stopped first): `amidi -p hw:2,0,0
-d -t 1.5` opened three times in a row got all 15 CCs each time (`B0 07 4F` .. `B4 07 7F`, the knobs as set);
`midi` counted 6 port opens (the three above plus three earlier `amidi` runs) and 455 empty probes. Not yet
tried in a DAW; macOS / Windows not tested.

### Firmware 0.3.0 + monitor (2026-12-01): pots and jacks soldered, audio patched by the user

Flashed with `./flash.sh`. The user patched audio into all six inputs and set the channel knobs to about
half way (RETURN A / B and MAIN fully CW).

- PC tests: `tools/test_midi_stream.c` all pass (incl. 8 new SysEx assembler cases), `tools/test_mixer.c` pass.
- Knob dump: `amidi -S "F0 7D 4D 4D 01 F7"` on the Knobs port gave all 15 CCs at once (CH1-4 VOL / SEND A /
  SEND B 62..70, RETURN A / B and MAIN 127).
- No backlog: with no program reading, CH4 SEND B was set to 10, 20 .. 90 % from the console; `amidi` opened
  afterwards received only `B3 5D 72` (90 %), `status` counted 7 replaced values. (0.2.0 queued about 260.)
- Monitor, both USB jacks on PC OUT, firmware `meter` at the same time: USB 1 / USB 2 peaks 1.851 / 2.292 /
  3.050 V against the module's OUT 1.862 / 2.307 / 3.065 V (0.5 % lower: the PC uses the 7-bit CCs, the module
  the 16-bit knob positions). Test tone on USB 1: 1.000 V peak; IN 2 straight to USB 2: 3.17 V peak for IN 2's
  6.33 V p-p. Knob moves (console) showed up in the log and the PC mix; `sync knobs` re-sent all 15.
- Streaming with the monitor (6 in / 4 out over ALSA, 5 ms periods), 5.8 min: 0 ALSA xruns either way,
  0 missed iso packets, 0 OUT / IN underruns or overruns, 0 TDM errors, no mixer clips; worker halves RX <= 195 /
  TX <= 343 us. Monitor CPU about 9 % of one core.
- Not tested: MIDI IN with a source, anything measured at the jacks with a meter, patch detect (not written),
  the clock link.

