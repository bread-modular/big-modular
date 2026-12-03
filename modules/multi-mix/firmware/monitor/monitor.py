#!/usr/bin/env python3
"""Multi-Mix monitor: the 6 inputs, the 15 knobs and the MIDI IN jack of a Bread
Modular Multi-Mix on one web page, and a mix made on the PC from the same
inputs and knobs, played to the USB 1 / USB 2 jacks.

The PC mix follows the firmware's mixer (multi-mix/src/mixer.h) with the knob
CCs as gains (CC / 127, linear like the B50K pots):

  OUT    = MAIN x (sum(IN n x VOL n) + RTN A x RETURN A + RTN B x RETURN B)
  SEND A = sum(IN n x VOL n x SEND A n)        SEND B alike

MAIN = 1 with firmware >= 0.4.4, which sends no CC for it. The mix is
scaled so 1 V at an input jack is 1 V at a USB jack (input full scale 7.07 V,
output 7.2 V, nominal). The hardware's own SEND A / SEND B / OUT jacks are not
changed: the program sends silence on the host's RTN A / RTN B feeds.

Linux only: ALSA through libasound (ctypes) + numpy, nothing else to install.
The card `MultiMix` is opened directly (hw:, 48 kHz, S32_LE): capture 6 ch
(IN 1-4, RTN A, RTN B), playback 4 ch (USB 1, USB 2, RTN A, RTN B); the Knobs
MIDI port (its CCs; at start a SysEx asks firmware >= 0.3.0 for every knob) and
the MIDI IN port. While it runs, no other program can use the card.

  ./run.sh                    # then open http://localhost:3010
  ./run.sh --lan              # also from other machines on the network
  ./monitor.py --help
"""
import argparse
import collections
import ctypes
import ctypes.util
import errno
import json
import math
import os
import re
import signal
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import numpy as np

RATE = 48000
N_IN, N_OUT = 6, 4
IN_FS_V, OUT_FS_V = 7.07, 7.2      # nominal full scales (firmware README, not calibrated)
TRIM = IN_FS_V / OUT_FS_V          # input code -> output code at unity: 1 V in = 1 V out
KNOB_DUMP_REQUEST = bytes([0xF0, 0x7D, 0x4D, 0x4D, 0x01, 0xF7])   # midi_stream.h MIDI_SYSEX_KNOB_DUMP

IN_NAMES = ["in 1", "in 2", "in 3", "in 4", "rtn a", "rtn b"]
# The 15 knobs in mux order (firmware knobs.c): name, MIDI channel (1-based), CC
KNOBS = []
for _c in range(4):
    KNOBS += [(f"ch{_c + 1} vol", _c + 1, 7), (f"ch{_c + 1} send a", _c + 1, 91), (f"ch{_c + 1} send b", _c + 1, 93)]
KNOBS += [("return a", 5, 91), ("return b", 5, 93), ("main", 5, 7)]
K_RTN_A, K_RTN_B, K_MAIN = 12, 13, 14
KNOB_OF_CC = {(ch, cc): k for k, (_, ch, cc) in enumerate(KNOBS)}

# What each USB jack plays
SOURCES = [
    ("main", "pc mix: out"), ("senda", "pc mix: send a"), ("sendb", "pc mix: send b"),
    ("in1", "in 1"), ("in2", "in 2"), ("in3", "in 3"), ("in4", "in 4"), ("rtna", "rtn a"), ("rtnb", "rtn b"),
    ("tone", "test tone 1 kHz, 1 V"), ("off", "off"),
]
SOURCE_IDS = [s for s, _ in SOURCES]


# --------------------------------------------------------------------------
# ALSA (libasound) through ctypes
# --------------------------------------------------------------------------
class AlsaError(Exception):
    def __init__(self, what, err):
        self.err = err
        super().__init__(f"{what}: {lib.snd_strerror(err).decode()}")


def _load_asound():
    a = ctypes.CDLL(ctypes.util.find_library("asound") or "libasound.so.2")
    vp, pvp = ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)
    sig = {
        "snd_strerror": ([ctypes.c_int], ctypes.c_char_p),
        "snd_pcm_open": ([pvp, ctypes.c_char_p, ctypes.c_int, ctypes.c_int], ctypes.c_int),
        "snd_pcm_set_params": ([vp, ctypes.c_int, ctypes.c_int, ctypes.c_uint, ctypes.c_uint, ctypes.c_int,
                                ctypes.c_uint], ctypes.c_int),
        "snd_pcm_get_params": ([vp, ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong)], ctypes.c_int),
        "snd_pcm_readi": ([vp, vp, ctypes.c_ulong], ctypes.c_long),
        "snd_pcm_writei": ([vp, vp, ctypes.c_ulong], ctypes.c_long),
        "snd_pcm_recover": ([vp, ctypes.c_int, ctypes.c_int], ctypes.c_int),
        "snd_pcm_prepare": ([vp], ctypes.c_int),
        "snd_pcm_start": ([vp], ctypes.c_int),
        "snd_pcm_drop": ([vp], ctypes.c_int),
        "snd_pcm_close": ([vp], ctypes.c_int),
        "snd_rawmidi_open": ([pvp, pvp, ctypes.c_char_p, ctypes.c_int], ctypes.c_int),
        "snd_rawmidi_read": ([vp, vp, ctypes.c_size_t], ctypes.c_ssize_t),
        "snd_rawmidi_write": ([vp, vp, ctypes.c_size_t], ctypes.c_ssize_t),
        "snd_rawmidi_close": ([vp], ctypes.c_int),
    }
    for name, (args, res) in sig.items():
        f = getattr(a, name)
        f.argtypes, f.restype = args, res
    return a


lib = _load_asound()
PCM_PLAYBACK, PCM_CAPTURE = 0, 1
PCM_FORMAT_S32_LE, PCM_ACCESS_RW_INTERLEAVED = 10, 3
RAWMIDI_NONBLOCK = 0x0002


def find_card():
    """Index of the MultiMix sound card, or None."""
    try:
        with open("/proc/asound/cards") as f:
            for line in f:
                m = re.match(r"\s*(\d+)\s+\[MultiMix\s*\]", line)
                if m:
                    return int(m.group(1))
    except OSError:
        pass
    return None


class Pcm:
    def __init__(self, dev, stream, channels, latency_us):
        self.h = ctypes.c_void_p()
        self.channels = channels
        r = lib.snd_pcm_open(ctypes.byref(self.h), dev.encode(), stream, 0)
        if r < 0:
            raise AlsaError(f"open {dev}", r)
        r = lib.snd_pcm_set_params(self.h, PCM_FORMAT_S32_LE, PCM_ACCESS_RW_INTERLEAVED, channels, RATE, 0, latency_us)
        if r < 0:
            self.close()
            raise AlsaError(f"{dev}: {channels} ch / {RATE} Hz / S32_LE", r)
        buf, per = ctypes.c_ulong(), ctypes.c_ulong()
        lib.snd_pcm_get_params(self.h, ctypes.byref(buf), ctypes.byref(per))
        self.buffer, self.period = buf.value, per.value

    def close(self):
        if self.h:
            lib.snd_pcm_drop(self.h)
            lib.snd_pcm_close(self.h)
            self.h = ctypes.c_void_p()


class RawMidi:
    def __init__(self, dev, want_out=False):
        self.inp, self.out = ctypes.c_void_p(), ctypes.c_void_p()
        r = lib.snd_rawmidi_open(ctypes.byref(self.inp), ctypes.byref(self.out) if want_out else None,
                                 dev.encode(), RAWMIDI_NONBLOCK)
        if r < 0:
            raise AlsaError(f"open MIDI {dev}", r)
        self.buf = ctypes.create_string_buffer(512)

    def read(self):
        """Bytes waiting (b"" if none); raises AlsaError if the port is gone."""
        n = lib.snd_rawmidi_read(self.inp, self.buf, len(self.buf))
        if n == -errno.EAGAIN or n == 0:
            return b""
        if n < 0:
            raise AlsaError("MIDI read", int(n))
        return self.buf.raw[:n]

    def write(self, data):
        if self.out:
            lib.snd_rawmidi_write(self.out, data, len(data))

    def close(self):
        for h in (self.inp, self.out):
            if h:
                lib.snd_rawmidi_close(h)
        self.inp, self.out = ctypes.c_void_p(), ctypes.c_void_p()


# --------------------------------------------------------------------------
# MIDI bytes -> messages -> text
# --------------------------------------------------------------------------
class MidiParser:
    """MIDI 1.0 byte stream -> complete messages (bytes): running status, real
    time inside other messages, system common, SysEx (cut at 256 bytes)."""

    def __init__(self):
        self.running = 0
        self.msg = []
        self.need = 0
        self.sysex = None

    def feed(self, data):
        out = []
        for b in data:
            if b >= 0xF8:                       # real time: anywhere
                out.append(bytes([b]))
            elif b == 0xF0:
                self.sysex, self.msg, self.running = [b], [], 0
            elif b == 0xF7:
                if self.sysex is not None:
                    self.sysex.append(b)
                    out.append(bytes(self.sysex))
                self.sysex = None
            elif b >= 0x80:
                if self.sysex is not None:     # SysEx cut by a status byte
                    out.append(bytes(self.sysex))
                    self.sysex = None
                if b < 0xF0:
                    self.running, self.msg = b, [b]
                    self.need = 1 if (b & 0xF0) in (0xC0, 0xD0) else 2
                else:                           # system common cancels running status
                    self.running = 0
                    if b in (0xF1, 0xF3):
                        self.msg, self.need = [b], 1
                    elif b == 0xF2:
                        self.msg, self.need = [b], 2
                    else:
                        self.msg = []
                        if b == 0xF6:
                            out.append(bytes([b]))
            else:
                if self.sysex is not None:
                    if len(self.sysex) < 256:
                        self.sysex.append(b)
                    continue
                if not self.msg:
                    if not self.running:
                        continue                # data without a status: dropped
                    self.msg = [self.running]
                self.msg.append(b)
                if len(self.msg) - 1 == self.need:
                    out.append(bytes(self.msg))
                    self.msg = []
        return out


NOTE_NAMES = ["c", "c#", "d", "d#", "e", "f", "f#", "g", "g#", "a", "a#", "b"]
CC_NAMES = {0: "bank", 1: "mod wheel", 2: "breath", 4: "foot", 5: "porta time", 7: "volume", 10: "pan",
            11: "expression", 64: "sustain", 65: "portamento", 71: "resonance", 74: "cutoff", 91: "reverb send",
            93: "chorus send", 120: "all sound off", 121: "reset controllers", 123: "all notes off"}
SYSTEM_NAMES = {0xF8: "clock", 0xFA: "start", 0xFB: "continue", 0xFC: "stop", 0xFE: "active sensing",
                0xFF: "reset", 0xF6: "tune request"}


def note_name(n):
    return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}"


def describe(m):
    s = m[0]
    if s < 0xF0:
        ch, t = (s & 15) + 1, s & 0xF0
        if t == 0x90 and m[2] > 0:
            return f"ch {ch}  note on  {note_name(m[1])} ({m[1]})  vel {m[2]}"
        if t in (0x80, 0x90):
            return f"ch {ch}  note off {note_name(m[1])} ({m[1]})  vel {m[2]}"
        if t == 0xA0:
            return f"ch {ch}  poly pressure {note_name(m[1])}  {m[2]}"
        if t == 0xB0:
            name = CC_NAMES.get(m[1])
            return f"ch {ch}  cc {m[1]}{f' ({name})' if name else ''}  = {m[2]}"
        if t == 0xC0:
            return f"ch {ch}  program {m[1] + 1}"
        if t == 0xD0:
            return f"ch {ch}  pressure {m[1]}"
        return f"ch {ch}  pitch bend {((m[2] << 7) | m[1]) - 8192:+d}"
    if s == 0xF0:
        return f"sysex, {len(m)} bytes"
    if s == 0xF2:
        return f"song position {(m[2] << 7) | m[1]}"
    if s == 0xF3:
        return f"song select {m[1]}"
    if s == 0xF1:
        return f"time code {m[1]:02x}"
    return SYSTEM_NAMES.get(s, f"{s:02x}")


def hexstr(m, limit=12):
    h = " ".join(f"{b:02X}" for b in m[:limit])
    return h + (" .." if len(m) > limit else "")


def db(v):
    return round(20.0 * math.log10(v), 1) if v > 1e-6 else -120.0


# --------------------------------------------------------------------------
# The monitor: audio thread, MIDI thread, UI frames
# --------------------------------------------------------------------------
class Monitor:
    def __init__(self, latency_ms):
        self.latency_us = int(latency_ms * 1000)
        self.lock = threading.Lock()
        self.stop = threading.Event()
        # knobs (written by the MIDI thread, read by the audio thread)
        self.knob_cc = [None] * len(KNOBS)
        self.knob_changed = [0.0] * len(KNOBS)
        self.gains = np.zeros(len(KNOBS), dtype=np.float32)
        self.gains[K_MAIN] = 1.0    # firmware >= 0.4.4 sends no CC for MAIN: the PC mix is made at full MAIN
        self.prev_paths = None
        self.route = {"usb1": "main", "usb2": "main"}
        self.tone_phase = 0.0
        # meters since the last UI frame
        self._reset_acc()
        # status
        self.audio = {"state": "starting", "error": "", "period": 0, "buffer_in": 0, "buffer_out": 0,
                      "xruns_in": 0, "xruns_out": 0, "frames": 0, "load": 0.0}
        self.midi = {"knobs": "closed", "midi_in": "closed", "error": "", "dumps": 0, "knob_msgs": 0,
                     "in_msgs": 0, "in_last": 0.0, "clock_bpm": None, "transport": "", "clock_count": 0}
        self.clock_times = collections.deque(maxlen=48)
        self.log = collections.deque(maxlen=400)
        self.log_id = 0
        self.dump_wanted = True
        # frames for the page
        self.frame = "{}"
        self.frame_seq = 0
        self.frame_cond = threading.Condition()

    def _reset_acc(self):
        self.acc = {
            "in": np.zeros(N_IN), "in_ss": np.zeros(N_IN), "in_clip": np.zeros(N_IN, bool), "n": 0,
            "post": np.zeros(N_IN), "send": np.zeros((4, 2)), "mix": np.zeros(3), "mix_clip": np.zeros(3, bool),
            "usb": np.zeros(2), "usb_clip": np.zeros(2, bool),
        }

    # ---------------- audio ----------------
    def _paths(self, g):
        """14 path gains from the 15 knob gains: per channel VOL x MAIN, VOL x SEND A,
        VOL x SEND B, then RETURN A x MAIN, RETURN B x MAIN."""
        vol, sa, sb = g[0:12:3], g[1:12:3], g[2:12:3]
        m = g[K_MAIN]
        return np.concatenate([vol * m, vol * sa, vol * sb, [g[K_RTN_A] * m, g[K_RTN_B] * m]]).astype(np.float32)

    def process(self, raw):
        n = raw.shape[0]
        x = raw.astype(np.float32) * np.float32(1.0 / 2147483648.0)    # 1.0 = input full scale
        g = self.gains.copy()
        p1 = self._paths(g)
        p0 = self.prev_paths if self.prev_paths is not None else p1
        self.prev_paths = p1
        # gains ramp over the block, so knob moves do not click
        t = (np.arange(1, n + 1, dtype=np.float32) / np.float32(n))[:, None]
        P = p0 + (p1 - p0) * t
        ch = x[:, :4]
        main = (ch * P[:, 0:4]).sum(1) + x[:, 4] * P[:, 12] + x[:, 5] * P[:, 13]
        senda = (ch * P[:, 4:8]).sum(1)
        sendb = (ch * P[:, 8:12]).sum(1)
        mixes = np.stack([main, senda, sendb]) * np.float32(TRIM)          # output full scale

        def source(sid):
            if sid == "main":
                return mixes[0]
            if sid == "senda":
                return mixes[1]
            if sid == "sendb":
                return mixes[2]
            if sid.startswith("in"):
                return x[:, int(sid[2]) - 1] * np.float32(TRIM)
            if sid == "rtna":
                return x[:, 4] * np.float32(TRIM)
            if sid == "rtnb":
                return x[:, 5] * np.float32(TRIM)
            return None

        out = np.zeros((n, N_OUT), dtype=np.float32)                       # RTN A / RTN B feeds stay silent
        tone = None
        for j, key in enumerate(("usb1", "usb2")):
            sid = self.route[key]
            if sid == "tone":
                if tone is None:
                    ph = self.tone_phase + 2 * np.pi * 1000.0 / RATE * np.arange(1, n + 1)
                    self.tone_phase = float(ph[-1] % (2 * np.pi))
                    tone = (np.sin(ph) * (1.0 / OUT_FS_V)).astype(np.float32)
                out[:, j] = tone
            else:
                s = source(sid)
                if s is not None:
                    out[:, j] = s
        usb_pk = np.abs(out[:, :2]).max(0)
        pcm = (np.clip(out, -1.0, 0.99999988) * np.float32(2147483648.0)).astype(np.int32)

        # meters
        ax = np.abs(x)
        post = np.empty(N_IN, dtype=np.float32)
        post[:4] = np.abs(ch * g[0:12:3]).max(0)
        post[4] = np.abs(x[:, 4] * g[K_RTN_A]).max()
        post[5] = np.abs(x[:, 5] * g[K_RTN_B]).max()
        send = np.stack([np.abs(ch * (g[0:12:3] * g[1:12:3])).max(0),
                         np.abs(ch * (g[0:12:3] * g[2:12:3])).max(0)], 1) * TRIM
        mix_pk = np.abs(mixes).max(1)
        with self.lock:
            a = self.acc
            np.maximum(a["in"], ax.max(0), out=a["in"])
            a["in_ss"] += (x.astype(np.float64) ** 2).sum(0)
            a["in_clip"] |= ax.max(0) >= 0.999
            a["n"] += n
            np.maximum(a["post"], post, out=a["post"])
            np.maximum(a["send"], send, out=a["send"])
            np.maximum(a["mix"], mix_pk, out=a["mix"])
            a["mix_clip"] |= mix_pk >= 1.0
            np.maximum(a["usb"], usb_pk, out=a["usb"])
            a["usb_clip"] |= usb_pk >= 1.0
        return pcm

    def audio_loop(self):
        while not self.stop.is_set():
            card = find_card()
            if card is None:
                self.audio.update(state="no device", error="no MultiMix sound card (is the module plugged in?)")
                self.stop.wait(1.0)
                continue
            dev = f"hw:{card},0"
            cap = play = None
            try:
                cap = Pcm(dev, PCM_CAPTURE, N_IN, self.latency_us)
                play = Pcm(dev, PCM_PLAYBACK, N_OUT, self.latency_us)
                self.audio.update(state="running", error="", period=cap.period, buffer_in=cap.buffer,
                                  buffer_out=play.buffer)
                self._run(cap, play)
            except AlsaError as e:
                busy = e.err == -errno.EBUSY
                self.audio.update(state="busy" if busy else "error",
                                  error=("another program has the MultiMix card open (" + str(e) + ")") if busy
                                  else str(e))
            finally:
                for p in (cap, play):
                    if p:
                        p.close()
                self.prev_paths = None
            self.stop.wait(2.0)
        self.audio["state"] = "stopped"

    def _prefill(self, play):
        z = np.zeros(play.buffer * N_OUT, dtype=np.int32)
        self._write(play, z, play.buffer)

    def _write(self, play, data, frames):
        done = 0
        while done < frames and not self.stop.is_set():
            r = lib.snd_pcm_writei(play.h, data.ctypes.data + done * N_OUT * 4, frames - done)
            if r == -errno.EAGAIN:
                continue
            if r < 0:
                if r in (-errno.EPIPE, -errno.ESTRPIPE):
                    self.audio["xruns_out"] += 1
                    if lib.snd_pcm_recover(play.h, int(r), 1) < 0:
                        raise AlsaError("playback", int(r))
                    continue
                raise AlsaError("playback", int(r))
            done += r

    @staticmethod
    def _start_capture(cap):
        # snd_pcm_set_params() puts the start threshold at a full buffer, which a
        # period read never reaches: start the capture by hand.
        r = lib.snd_pcm_start(cap.h)
        if r < 0:
            raise AlsaError("capture start", r)

    def _run(self, cap, play):
        per = cap.period
        inbuf = np.zeros(per * N_IN, dtype=np.int32)
        self._prefill(play)
        self._start_capture(cap)
        busy = 0.0
        t_stat = time.monotonic()
        while not self.stop.is_set():
            r = lib.snd_pcm_readi(cap.h, inbuf.ctypes.data, per)
            if r < 0:
                if r in (-errno.EPIPE, -errno.ESTRPIPE):
                    self.audio["xruns_in"] += 1
                    if lib.snd_pcm_recover(cap.h, int(r), 1) < 0:
                        raise AlsaError("capture", int(r))
                    self._start_capture(cap)
                    continue
                raise AlsaError("capture", int(r))
            if r == 0:
                continue
            t0 = time.monotonic()
            pcm = self.process(inbuf[:r * N_IN].reshape(r, N_IN))
            busy += time.monotonic() - t0
            self._write(play, pcm.reshape(-1), r)
            self.audio["frames"] += r
            now = time.monotonic()
            if now - t_stat >= 1.0:
                self.audio["load"] = round(100.0 * busy / (now - t_stat), 1)
                busy, t_stat = 0.0, now

    # ---------------- MIDI ----------------
    def _log(self, port, m, text):
        self.log_id += 1
        self.log.append({"id": self.log_id, "t": time.strftime("%H:%M:%S") + f".{int(time.time() * 1000) % 1000:03d}",
                         "port": port, "hex": hexstr(m), "text": text})

    def _knob_msg(self, m):
        self.midi["knob_msgs"] += 1
        k = None
        if len(m) == 3 and (m[0] & 0xF0) == 0xB0:
            k = KNOB_OF_CC.get(((m[0] & 15) + 1, m[1]))
        if k is None:
            self._log("knobs", m, describe(m))
            return
        v = m[2]
        old = self.knob_cc[k]
        self.knob_cc[k] = v
        self.gains[k] = v / 127.0
        if old != v:
            self.knob_changed[k] = time.time()
        g = v / 127.0
        gdb = "-inf" if v == 0 else f"{20 * math.log10(g):+.1f} dB"
        self._log("knobs", m, f"{KNOBS[k][0]}  = {v}  ({gdb})")

    def _in_msg(self, m):
        now = time.time()
        s = m[0]
        if s == 0xF8:
            self.midi["clock_count"] += 1
            self.clock_times.append(now)
            if len(self.clock_times) >= 12:
                span = self.clock_times[-1] - self.clock_times[0]
                if span > 0:
                    self.midi["clock_bpm"] = round(60.0 / (24.0 * span / (len(self.clock_times) - 1)), 1)
            self.midi["in_last"] = now
            return
        if s == 0xFE:                             # active sensing: counted, not logged
            self.midi["in_last"] = now
            return
        self.midi["in_msgs"] += 1
        self.midi["in_last"] = now
        if s in (0xFA, 0xFB, 0xFC):
            self.midi["transport"] = {0xFA: "start", 0xFB: "continue", 0xFC: "stop"}[s]
        self._log("midi in", m, describe(m))

    def midi_loop(self):
        while not self.stop.is_set():
            card = find_card()
            if card is None:
                self.midi.update(knobs="closed", midi_in="closed", error="no MultiMix MIDI ports")
                self.stop.wait(1.0)
                continue
            knobs = jack = None
            try:
                knobs = RawMidi(f"hw:{card},0,0", want_out=True)
                self.midi["knobs"] = "open"
                jack = RawMidi(f"hw:{card},0,1")
                self.midi.update(midi_in="open", error="")
                pk, pj = MidiParser(), MidiParser()
                self.dump_wanted = True
                while not self.stop.is_set():
                    if self.dump_wanted:
                        self.dump_wanted = False
                        knobs.write(KNOB_DUMP_REQUEST)
                        self.midi["dumps"] += 1
                    got = False
                    for port, parser, handler in ((knobs, pk, self._knob_msg), (jack, pj, self._in_msg)):
                        data = port.read()
                        if data:
                            got = True
                            with self.lock:
                                for m in parser.feed(data):
                                    handler(m)
                    if self.clock_times and time.time() - self.clock_times[-1] > 1.0:
                        self.midi["clock_bpm"] = None
                        self.clock_times.clear()
                    if not got:
                        time.sleep(0.002)
            except AlsaError as e:
                self.midi.update(knobs="closed" if knobs is None else self.midi["knobs"], midi_in="closed",
                                 error=str(e))
            finally:
                for p in (knobs, jack):
                    if p:
                        p.close()
                self.midi.update(knobs="closed", midi_in="closed")
            self.stop.wait(2.0)

    # ---------------- page frames ----------------
    def make_frame(self):
        with self.lock:
            a = self.acc
            self._reset_acc()
            knobs = list(self.knob_cc)
            changed = list(self.knob_changed)
        n = max(a["n"], 1)
        now = time.time()
        rms = np.sqrt(a["in_ss"] / n)
        frame = {
            "audio": self.audio, "midi": dict(self.midi, in_age=round(now - self.midi["in_last"], 2)
                                               if self.midi["in_last"] else None),
            "in": [{"pk": db(a["in"][i]), "rms": db(rms[i]), "v": round(a["in"][i] * IN_FS_V, 2),
                    "clip": bool(a["in_clip"][i])} for i in range(N_IN)],
            "post": [db(v) for v in a["post"]],
            "send": [[db(a["send"][c][0]), db(a["send"][c][1])] for c in range(4)],
            "mix": [{"pk": db(a["mix"][i]), "v": round(a["mix"][i] * OUT_FS_V, 2), "clip": bool(a["mix_clip"][i])}
                    for i in range(3)],
            "usb": [{"pk": db(a["usb"][i]), "v": round(a["usb"][i] * OUT_FS_V, 2), "clip": bool(a["usb_clip"][i])}
                    for i in range(2)],
            "knobs": knobs,
            "knob_age": [round(now - t, 2) if t else None for t in changed],
            "route": self.route,
        }
        return frame

    def frame_loop(self):
        while not self.stop.is_set():
            f = json.dumps(self.make_frame(), separators=(",", ":"))
            with self.frame_cond:
                self.frame = f
                self.frame_seq += 1
                self.frame_cond.notify_all()
            self.stop.wait(0.04)

    def log_since(self, last_id):
        with self.lock:
            return [e for e in self.log if e["id"] > last_id]

    def init_state(self):
        return {
            "knobs": [k[0] for k in KNOBS], "inputs": IN_NAMES, "sources": SOURCES,
            "in_fs": IN_FS_V, "out_fs": OUT_FS_V, "log": list(self.log)[-120:],
            "frame": json.loads(self.frame) if self.frame != "{}" else None,
        }


# --------------------------------------------------------------------------
# HTTP: the page, server-sent events, two small JSON calls
# --------------------------------------------------------------------------
HERE = os.path.dirname(os.path.abspath(__file__))


def make_handler(mon):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):
            pass

        def _send(self, code, body, ctype):
            data = body.encode() if isinstance(body, str) else body
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            path = self.path.split("?")[0]
            if path in ("/", "/index.html"):
                with open(os.path.join(HERE, "index.html"), encoding="utf-8") as f:
                    page = f.read()
                state = json.dumps(mon.init_state(), separators=(",", ":")).replace("</", "<\\/")
                self._send(200, page.replace("/*INIT*/null", state), "text/html; charset=utf-8")
            elif path == "/api/state":
                self._send(200, json.dumps({"frame": json.loads(mon.frame), "log": list(mon.log)[-50:]}),
                           "application/json")
            elif path == "/events":
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Connection", "close")
                self.end_headers()
                self.close_connection = True
                q = re.search(r"[?&]since=(\d+)", self.path)
                last_seq = 0
                last_log = int(self.headers.get("Last-Event-ID") or (q.group(1) if q else 0))
                try:
                    while not mon.stop.is_set():
                        with mon.frame_cond:
                            mon.frame_cond.wait_for(lambda: mon.frame_seq != last_seq or mon.stop.is_set(), 2.0)
                            seq, frame = mon.frame_seq, mon.frame
                        if seq == last_seq:
                            self.wfile.write(b": ping\n\n")
                            self.wfile.flush()
                            continue
                        last_seq = seq
                        entries = mon.log_since(last_log)
                        if entries:
                            last_log = entries[-1]["id"]
                        msg = '{"f":' + frame + ',"log":' + json.dumps(entries, separators=(",", ":")) + "}"
                        self.wfile.write(f"id: {last_log}\ndata: {msg}\n\n".encode())
                        self.wfile.flush()
                except (BrokenPipeError, ConnectionResetError):
                    pass
            else:
                self._send(404, "not found\n", "text/plain")

        def do_POST(self):
            path = self.path.split("?")[0]
            try:
                n = int(self.headers.get("Content-Length") or 0)
                body = json.loads(self.rfile.read(n) or b"{}")
            except (ValueError, json.JSONDecodeError):
                return self._send(400, '{"error":"bad json"}', "application/json")
            if path == "/api/route":
                for key in ("usb1", "usb2"):
                    if key in body:
                        if body[key] not in SOURCE_IDS:
                            return self._send(400, '{"error":"unknown source"}', "application/json")
                        mon.route = dict(mon.route, **{key: body[key]})
                return self._send(200, json.dumps(mon.route), "application/json")
            if path == "/api/sync":
                mon.dump_wanted = True
                return self._send(200, '{"ok":true}', "application/json")
            self._send(404, '{"error":"not found"}', "application/json")

    return Handler


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=int(os.environ.get("PORT", 3010)), help="HTTP port (3010)")
    ap.add_argument("--lan", action="store_true", help="listen on every interface, not only localhost")
    ap.add_argument("--latency-ms", type=float, default=20.0, help="ALSA buffer per direction (20 ms)")
    ap.add_argument("--usb1", choices=SOURCE_IDS, default="main", help="what USB 1 plays (main)")
    ap.add_argument("--usb2", choices=SOURCE_IDS, default="main", help="what USB 2 plays (main)")
    args = ap.parse_args()

    mon = Monitor(args.latency_ms)
    mon.route = {"usb1": args.usb1, "usb2": args.usb2}
    threads = [threading.Thread(target=f, daemon=True, name=f.__name__)
               for f in (mon.audio_loop, mon.midi_loop, mon.frame_loop)]
    for t in threads:
        t.start()

    host = "0.0.0.0" if args.lan else "127.0.0.1"
    server = ThreadingHTTPServer((host, args.port), make_handler(mon))
    server.daemon_threads = True

    def shutdown(*_):
        mon.stop.set()
        threading.Thread(target=server.shutdown, daemon=True).start()

    signal.signal(signal.SIGTERM, shutdown)
    signal.signal(signal.SIGINT, shutdown)
    print(f"Multi-Mix monitor: http://localhost:{args.port}" + ("  (and this machine's address)" if args.lan else ""),
          flush=True)
    try:
        server.serve_forever(poll_interval=0.25)
    finally:
        mon.stop.set()
        for t in threads:
            t.join(timeout=3.0)
        server.server_close()


if __name__ == "__main__":
    sys.exit(main())
