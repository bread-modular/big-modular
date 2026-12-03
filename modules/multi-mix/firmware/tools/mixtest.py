#!/usr/bin/env python3
"""Bench test of the Multi-Mix mixer without anything patched (Linux, ALSA).

The knobs are set from the console (`knob`), so the pots need not be soldered.
Three parts:

1. Routing from the jacks: every input carries its idle noise (tens of uV), so
   with one path's knobs open that output's codec DAC gets non-zero data. The
   PCM3168A DAC zero flags (45h, ZERO[8:1]) show which DACs get data: each
   channel VOL / SEND A / SEND B and each RETURN level is opened alone and must
   reach exactly its output (SEND A = DAC5, SEND B = DAC3, OUT = DAC4).
2. Levels from the host: sines on the host's RTN A / RTN B channels, the
   output peaks from the console `meter` against the expected volts (host full
   scale is treated as the input full scale, 7.07 V nominal); MAIN and the
   RETURN levels are linear; the returns stay out of the sends; two returns at
   0.9 in phase clip OUT at full scale (counted) without wrapping.
3. MIDI: knob values set from the console come out as CCs on the Knobs port.

  tools/mixtest.py            # all three
  tools/mixtest.py --skip-midi
At the end every knob is back on its pot (`knob all auto`).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import console  # noqa: E402

RATE = 48000
IN_FS_V = 7.07
OUT_FS_V = 7.2
DAC_BIT = {"SENDA": 4, "SENDB": 2, "OUT": 3}   # ZERO flag bit (DACn = bit n-1)

failures = 0


def result(name, ok, detail=""):
    global failures
    print(f"{name:62s} {'PASS' if ok else 'FAIL'}  {detail}")
    if not ok:
        failures += 1


def card():
    for line in open("/proc/asound/cards"):
        m = re.match(r"\s*(\d+)\s+\[MultiMix", line)
        if m:
            return int(m.group(1))
    sys.exit("no MultiMix sound card")


class Board:
    def __init__(self, port):
        self.s = console.open_port(port)
        time.sleep(0.3)
        self.s.reset_input_buffer()

    def cmd(self, c, wait=3.0):
        return console.talk(self.s, c, wait=wait, quiet=0.3)

    def knobs(self, **kv):
        self.cmd("knob all 0")
        for k, v in kv.items():
            self.cmd(f"knob {k} {v}")
        time.sleep(0.4)   # gains settle (exactly 0 within 84 ms) and the zero detector (1024 samples)

    def zero_flags(self):
        r = self.cmd("regs")
        m = re.search(r"45h = 0x([0-9A-F]{2})", r)
        return int(m.group(1), 16) if m else None

    def meter(self, seconds=1.3):
        self.cmd("meter", wait=0.2)
        t0 = time.time()
        buf = ""
        while time.time() - t0 < seconds:
            d = self.s.read(4096)
            if d:
                buf += d.decode(errors="replace")
        self.cmd("meter", wait=0.3)
        lines = [ln for ln in buf.replace("\r", "").split("\n") if " out |" in ln]
        if not lines:
            return None
        return {n: float(v) for n, v in re.findall(r"(SENDA|SENDB|OUT|USB1|USB2) pk ([+-][0-9.]+)", lines[-1])}

    def clips(self):
        m = re.search(r"clipped samples SEND A (\d+), SEND B (\d+), OUT (\d+)", self.cmd("status"))
        return tuple(int(x) for x in m.groups()) if m else None


def routing(b):
    print("-- 1. routing from the jacks (input noise, DAC zero flags 45h)")
    base = b.knobs()
    base = b.zero_flags()
    print(f"   all knobs 0: 45h = 0x{base:02X}")
    # which bit means "zero"? all three mix outputs silent now
    zero_is_one = all((base >> DAC_BIT[o]) & 1 for o in DAC_BIT)
    zero_is_zero = all(not (base >> DAC_BIT[o]) & 1 for o in DAC_BIT)
    result("all knobs at 0: SEND A / SEND B / OUT data all zero", zero_is_one or zero_is_zero, f"45h = 0x{base:02X}")
    if not (zero_is_one or zero_is_zero):
        return

    def live(flags):
        return {o for o, bit in DAC_BIT.items() if ((flags >> bit) & 1) != (1 if zero_is_one else 0)}

    cases = []
    for ch in range(1, 5):
        cases.append((f"IN {ch} -> OUT (VOL {ch} + MAIN)", {f"{ch}v": 100, "main": 100}, {"OUT"}))
        cases.append((f"IN {ch} -> SEND A (VOL {ch} + SEND A {ch})", {f"{ch}v": 100, f"{ch}a": 100}, {"SENDA"}))
        cases.append((f"IN {ch} -> SEND B (VOL {ch} + SEND B {ch})", {f"{ch}v": 100, f"{ch}b": 100}, {"SENDB"}))
        cases.append((f"IN {ch}: VOL 0 mutes its sends and OUT", {f"{ch}a": 100, f"{ch}b": 100, "main": 100}, set()))
    cases.append(("RTN A jack -> OUT (RETURN A + MAIN)", {"rtna": 100, "main": 100}, {"OUT"}))
    cases.append(("RTN B jack -> OUT (RETURN B + MAIN)", {"rtnb": 100, "main": 100}, {"OUT"}))
    cases.append(("returns at 100, MAIN 0: nothing", {"rtna": 100, "rtnb": 100}, set()))
    for name, kv, want in cases:
        b.knobs(**kv)
        f = b.zero_flags()
        got = live(f)
        result(name, got == want, f"45h = 0x{f:02X}, data on {sorted(got) or 'none'}")


def tone_file(path, seconds, rtn_a, rtn_b, freq_b=1000):
    n = int(RATE * seconds)
    t = np.arange(n) / RATE
    x = np.zeros((n, 4))
    x[:, 2] = rtn_a * np.sin(2 * np.pi * 1000 * t)
    x[:, 3] = rtn_b * np.sin(2 * np.pi * freq_b * t)
    np.round(x * (2**31 - 256)).astype("<i4").tofile(path)


def play(path):
    return subprocess.Popen(["aplay", "-q", "-D", f"hw:{card()},0", "-c", "4", "-f", "S32_LE", "-r", str(RATE),
                             "-t", "raw", path], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)


def levels(b):
    print("-- 2. levels from the host's RTN A / RTN B (console meter, nominal volts)")
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "t.raw")
        tone_file(path, 40, 0.5, 0.25, 700)
        p = play(path)
        time.sleep(1.0)
        a, bb = 0.5 * IN_FS_V, 0.25 * IN_FS_V   # sine peaks, volts at unity
        cases = [
            ("host RTN A 0.5, RETURN A 100 %, MAIN 100 %", {"rtna": 100, "main": 100}, {"OUT": a}),
            ("  MAIN 50 % (linear: half)", {"rtna": 100, "main": 50}, {"OUT": a / 2}),
            ("  RETURN A 25 %, MAIN 100 %", {"rtna": 25, "main": 100}, {"OUT": a / 4}),
            ("host RTN B 0.25, RETURN B 100 %, MAIN 100 %", {"rtnb": 100, "main": 100}, {"OUT": bb}),
            ("  RETURN B 50 %, MAIN 70 %", {"rtnb": 50, "main": 70}, {"OUT": bb * 0.35}),
            ("returns stay out of the sends (all sends 100 %)",
             {"rtna": 100, "rtnb": 100, "main": 0, "1a": 100, "1b": 100, "2a": 100, "2b": 100, "3a": 100, "3b": 100,
              "4a": 100, "4b": 100}, {"OUT": 0, "SENDA": 0, "SENDB": 0}),
        ]
        for name, kv, want in cases:
            b.knobs(**kv)
            m = b.meter()
            if m is None:
                result(name, False, "no meter line")
                continue
            ok = True
            parts = []
            for o, v in want.items():
                got = m[o]
                tol = max(0.003, 0.01 * v)   # 1 % or 3 mV (input noise; the mix adds the jack's idle noise)
                ok &= abs(got - v) <= tol
                parts.append(f"{o} {got:.3f} V (want {v:.3f})")
            result(name, ok, ", ".join(parts))
        p.terminate()
        p.wait()

        tone_file(path, 20, 0.9, 0.9)
        p = play(path)
        time.sleep(1.0)
        c0 = b.clips()
        b.knobs(rtna=100, rtnb=100, main=100)
        m = b.meter()
        c1 = b.clips()
        b.knobs()
        p.terminate()
        p.wait()
        clipped = c1[2] - c0[2]
        result("RTN A + RTN B at 0.9 in phase: OUT clips at full scale, counted",
               m is not None and abs(m["OUT"] - OUT_FS_V) < 0.01 and clipped > 0 and c1[:2] == c0[:2],
               f"OUT peak {m['OUT'] if m else '?'} V, {clipped} samples clipped")


def midi(b):
    print("-- 3. knob CCs on the Knobs port")
    port = f"hw:{card()},0,0"
    b.knobs()   # every knob from the console at 0: the floating pots stop sending
    # drain what the floating pots queued while nobody read the port
    subprocess.run(["amidi", "-p", port, "-d", "-t", "1"], capture_output=True)
    dump = subprocess.Popen(["amidi", "-p", port, "-d", "-t", "3"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                            text=True)
    time.sleep(0.5)
    # 0 / 100 % only: the same CC value with every `cfg cc` law
    sets = [("1v", 100, "B0 07 7F"), ("2a", 100, "B1 5B 7F"), ("3b", 100, "B2 5D 7F"), ("4v", 100, "B3 07 7F"),
            ("main", 100, None), ("rtna", 100, "B4 5B 7F"), ("rtnb", 100, "B4 5D 7F"), ("1v", 0, "B0 07 00")]
    for k, v, _ in sets:
        b.cmd(f"knob {k} {v}")
        time.sleep(0.1)
    out, _ = dump.communicate()
    got = re.findall(r"[0-9A-F]{2} [0-9A-F]{2} [0-9A-F]{2}", out)
    # MAIN has no CC: moving it sends the other 14 knobs' (0.4.4). The same 14,
    # all 0, come first: the port was opened (0.4.2).
    keys = [f"B{c} {n}" for c in range(4) for n in ("07", "5B", "5D")] + ["B4 5B", "B4 5D"]
    state = dict.fromkeys(keys, "00")
    want = [f"{k} {x}" for k, x in state.items()]
    for _, _, w in sets:
        if w is None:
            want += [f"{k} {x}" for k, x in state.items()]
        else:
            state[w[:5]] = w[6:]
            want.append(w)
    result("knob CCs on MIDI channels 1-5; MAIN: no CC, sends the other 14", got == want,
           f"got {got}" if got != want else f"{len(got)} CCs")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-p", "--port")
    ap.add_argument("--skip-midi", action="store_true")
    a = ap.parse_args()
    b = Board(a.port or console.find_port())
    try:
        b.cmd("off")
        routing(b)
        levels(b)
        if not a.skip_midi:
            midi(b)
    finally:
        b.cmd("knob all auto")
    print(f"{'PASS' if not failures else 'FAIL'}: {failures} failure(s)")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
