# MCC firmware for the 32bit apps (ATtiny1616)

`tessera_mcc/`: custom firmware for a single MCC module paired with the 32bit `tessera` firmware. Controls in
[`../README.md`](../README.md#tessera), LEDs in the sketch's header.

All incoming MIDI notes, CCs and realtime messages (MIDI clock / start for
32bit's 4-bar motion recorder) pass straight through to MIDI OUT.
`SimpleMIDI.h` is symlinked to `modules/mcc/firmware/mcc/SimpleMIDI.h`.

## Use

```sh
./setup.sh                    # once: arduino-cli + megaTinyCore (shared opt/attiny1616-tools)
./compile.sh p                # JP1 setting: p = protected (JP1 1-2), d = direct (JP1 2-3)
./flash.sh p                  # build + flash MCC, pick the UPDI port
./flash.sh p /dev/ttyUSB0     # explicit UPDI port
```

Flash through the MCC's `J4` (UPDI) header with the module powered from ±12 V.
Flashing `modules/mcc/firmware/flash.sh` restores the stock 3-bank MCC firmware.
