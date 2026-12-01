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
ports. **`monitor/`** is a PC program (web page) that shows the 6 inputs, the 15 knobs and MIDI IN, and
plays a PC-made copy of the mix to the USB 1 / USB 2 jacks.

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
```

USB IDs (pid.codes **test** PIDs, development only): firmware `1209:0005`, DFU bootloader
`1209:0006` (modules/usb-audio uses `0001` / `0002`, modules/usb-audio-max `0003` / `0004`, so all
three can be on one host). `flash.sh --dfu` needs a udev rule for `1209:0006` (else `sudo`): on
azero2 it is `/etc/udev/rules.d/63-big-modular-multi-mix.rules`, added by hand on 2026-12-01 until
Azero OS's `63-azero-flash.rules` carries it.

## What the host sees

| Interface | |
|---|---|
| USB Audio Class 2 (driverless: Linux, macOS, Windows 10 1703+) | **6 in**: IN 1-4, RTN A, RTN B, straight from the jacks (before any knob: the DAW gets the knobs as MIDI). **4 out**: USB 1, USB 2 (the two jacks), RTN A, RTN B (the return feeds of the mixer; until patch detect (step 4) added to the RTN jack's signal, later used only when the RTN jack is empty). 24-bit in 32-bit slots, 48 kHz only, asynchronous: the codec oscillator is the clock, the host follows it through the feedback endpoint. Channels named as on the panel. No MAIN mix to the host (user, 2026-12-01) |
| USB-MIDI 1.0 | port 1 **Knobs** (the 15 knobs as CCs on change: mixer channel n on MIDI channel n with VOL = CC7, SEND A = CC91, SEND B = CC93; MIDI channel 5: MAIN = CC7, RETURN A = CC91, RETURN B = CC93; 7-bit, linear), port 2 **MIDI IN** (the panel's MIDI IN jack, forwarded as received). Linux names them "Bread Modular Multi-Mix Knobs" / "... MIDI IN". From the host only **`F0 7D 4D 4D 01 F7`** on the Knobs port is used (7D = non-commercial ID, "MM", 01 = send every knob): all 15 CCs go out with their current values (`monitor/` sends it when it opens the port); everything else is counted and dropped. **Nothing piles up while no program reads the ports** (Linux polls the endpoint only while a port is open; 0.2.0 queued about 260 old CCs): a changed knob waits as one value, its latest, and goes out when the endpoint has no transfer waiting; MIDI IN messages are dropped once a transfer has waited 100 ms (counted in `midi`). A program opening the port gets at most the one transfer that was waiting (Linux dropped it on the bench), then the current values |
| CDC serial ("Multi-Mix console", any baud) | commands below |

Serial number: the chip's 64-bit unique ID, so linked units are told apart.

## Signal path

| | |
|---|---|
| Codec | PCM3168A on I2C2 (100 kHz) at 0x44 (ADR0 = GND, ADR1 = R15 to GND). After every reset: DAC slave, 24-bit I2S-mode TDM (41h = 06h); **ADC high-pass on** (52h = 00h; the inputs are AC-coupled, it removes the converter offset); ADC 1-6 single-ended (53h = 3Fh) and inverted against the inverting input drivers (54h = 3Fh); then, as clock master, ADC master 512 fS from Y1 (51h = 26h): 48 kHz, BCK 12.288 MHz |
| TDM | I2S3 slave RX <- DOUT1 (PB5; ADC 1-6 in slots 1-6), I2S2 slave TX -> DIN1 (PB15 -> R110; DAC slots 1-8), 32-bit words, circular DMA (DMA2 ch1 RX, DMA1 ch5 TX), 48 frames per half (1 ms). PB14 (tied to PB15) stays an input. Start and frame position as modules/usb-audio-max (both slaves armed while the codec holds BCK still; the slot position is found from the data after 400 ms) |
| Jack outputs | codec DAC per jack (`../docs/research.md` D4a): SEND A = VOUT5, SEND B = VOUT3, OUT = VOUT4, USB 1 = VOUT1, USB 2 = VOUT2; VOUT6-8 get zeros. SEND A / SEND B / OUT from the mixer, host USB 1 / USB 2 straight to their jacks |
| Mixer (`src/mixer.c`) | As modules/4mix, unity at full CW: **SEND A** = sum(IN n x VOL n x SEND A n), **SEND B** alike (post-fader), **OUT** = MAIN x (sum(IN n x VOL n) + RTN A x RETURN A + RTN B x RETURN B); RTN A / B = jack + host channel (until patch detect); the returns are not in the sends. Linear gains (the B50K pots, user), 0 = exact silence; nominal trim 7.07 / 7.2 V so 1 V in is 1 V out. 64-bit sums, clipped to 24-bit full scale (counted per output, no wrap). Gains follow the knobs through a one-pole per sample (256 samples = 5.3 ms), so knob moves do not click. Runs in the TX half from the RX half of the same millisecond (`tdm.c` services RX half h before TX half h, waiting up to 20 us; counted if it ever misses): about 2 ms from ADC data to DAC data |
| Knobs (`src/knobs.c`) | 74HC4067 (MUX_S0-S3 = PC2, PC3, PA0, PA1) -> R61 1k -> PC1 = ADC_IN11, mux order of `../docs/research.md` section 3. Main loop: one knob at a time, 1 ms for the mux to settle, 32 ADC reads averaged (each knob about every 19 ms); 8-count hysteresis, 48-count dead zones at both ends (fully CCW = 0, fully CW = 1); CC hysteresis of 0.75 step (a still knob at +/-14 counts of read noise sends no CCs, PC test). CCs go out after the first full scan, all waiting ones in one USB transfer when the MIDI IN endpoint has none waiting (one pending value per knob, the latest; `status` counts the replaced ones); the SysEx request above sends all 15. `knob` sets a knob from the console instead of its pot (bench tests, CCs too) |
| Levels (nominal, not calibrated) | IN +/-7.07 V and OUT +/-7.2 V at full scale (`../docs/research.md` section 2). No DC calibration (usb-audio-max's `cal` is dropped: the inputs are AC-coupled) |
| Clock link | LINK_N (PA2) high: clock master, as above. **LINK_N low (CLK IN connected): not started yet** (step 6): the codec stays in reset (ADC slave), `status` says so and the firmware retries every 2 s. A ribbon plugged in while running as master stops the codec at once (the link receiver would drive BCK / LRCK against the ADC) |
| MIDI IN | USART1 RX (PA10), 31250 baud 8N1, not inverted, interrupt at the USBHS priority into a 256-byte ring; the main loop turns the bytes into USB-MIDI packets (`src/midi_stream.c`: running status, real time inside messages, system common, SysEx; undefined bytes and data without a status dropped), dropped instead of queued while the host is not reading (above). PC-tested (`tools/test_midi_stream.c`, also the host SysEx assembler), **not tested with a MIDI source yet** |
| CPU / USB | As modules/usb-audio-max: the USBHS interrupt only captures transfer status, a software interrupt (the audio worker) processes the USB transfers and the TDM halves. APB2 = HCLK / 2 (72 MHz) for the ADC clock (knob step) and USART1 |

## Console

Open the CDC port (e.g. `picocom /dev/ttyACM0`) and press Enter, or `tools/console.py <command>`.

| Command | |
|---|---|
| `status` / Enter | firmware, uptime + reset cause, USB, codec + LINK_N, TDM frame position, stream buffers + feedback, error counters, iso packets, worker timing, MIDI counters, jack output sources |
| `meter` | toggle a 2 Hz line: frame rate, IN 1-4 / RTN A / RTN B mean and peak-to-peak volts, and the peak volts sent to each jack output (nominal scale) |
| `tone [jack]` | 1 kHz sine at half scale (3.6 V peak) on a jack output instead of its signal, default all. Jacks: `senda`, `sendb`, `out` (or `main`), `usb1`, `usb2`, `1`-`5`, `all` |
| `dc <jack> <volts>` | DC on a jack output (nominal scale; the outputs are DC-coupled) |
| `off` | every jack output back to its signal |
| `knobs` | the 15 knobs: averaged ADC reading (min..max of single reads since the last `knobs`), position, CC value, pot or console |
| `knob <k> <v>` | set knob `k` (`1v 1a 1b` .. `4v 4a 4b`, `rtna`, `rtnb`, `main`, `all`) to `v` % instead of its pot (its CC is sent as from the pot), `auto` = back to the pot |
| `midi` | MIDI counters (jack bytes, packets, dropped while the host was not reading, host reading yes / no, dump requests) and the last 16 bytes from the jack |
| `regs`, `raw`, `align`, `misses`, `restart [s]`, `reboot`, `dfu`, `blwrite` | as modules/usb-audio-max |

## Monitor (`monitor/`, 2026-12-01)

A PC program to watch the module and hear a PC copy of its mix: `monitor/run.sh` (Linux, Python 3 + numpy;
ALSA through libasound with ctypes, nothing else to install) serves a page on **http://localhost:3010**
(`--lan` for other machines, `PORT=` / `--port` for another port; an earlier monitor on the port is stopped).

- **Inputs:** IN 1-4 and RTN A / RTN B (the 6 capture channels): an `in` meter (the jack, before any knob) and a
  `post` meter (after the channel's VOL, or the RETURN level, before MAIN) per strip, peak dB of full scale and
  volts (nominal 7.07 V), clip shown inverted.
- **Knobs:** all 15 as dials with their CC value and gain (dB), lit (inverted label) while they move; a log of
  every Knobs-port message with its knob name. The page asks for every knob at start (the SysEx above,
  firmware >= 0.3.0) and on `sync knobs`.
- **MIDI IN:** a decoded log of the MIDI IN port (notes, CCs, program, bend, transport, SysEx), activity, message
  count and the clock tempo (clock and active sensing are counted, not logged).
- **PC mix to USB:** the firmware's mix law (`src/mixer.h`) computed on the PC from the 6 inputs and the knob CCs
  (CC / 127, linear; gains ramped over each 5 ms block), scaled so 1 V in is 1 V out: OUT, SEND A, SEND B. Each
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
7. **Settings and tests**: MIDI settings saved in flash; tone-based loop tests; long run.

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

