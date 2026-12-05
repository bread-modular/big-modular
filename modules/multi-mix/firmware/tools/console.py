#!/usr/bin/env python3
"""Send commands to the Bread Modular Multi-Mix console and print the replies.

  tools/console.py status                       # reply until 0.5 s quiet
  tools/console.py "tone out" off
  tools/console.py status midi -p /dev/ttyACM1
"""
import argparse
import fcntl
import glob
import os
import re
import select
import struct
import sys
import termios
import time
import tty

try:
    import serial
except ImportError:  # no pyserial (e.g. a managed OS): RawPort below
    serial = None


class RawPort:
    """The pyserial calls used here on a raw termios tty. Opening the tty raises
    DTR before raw mode is set, so the console's greeting can be echoed back by
    the tty: DTR is dropped and raised again in raw mode (at 115200 baud, never
    1200: that is the touch that restarts into DFU), so the firmware starts a
    clean line and greets again."""

    def __init__(self, port, timeout=0.05):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)
        attrs = termios.tcgetattr(self.fd)
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        dtr = struct.pack("I", termios.TIOCM_DTR)
        fcntl.ioctl(self.fd, termios.TIOCMBIC, dtr)
        time.sleep(0.05)
        fcntl.ioctl(self.fd, termios.TIOCMBIS, dtr)
        self.timeout = timeout

    def write(self, data):
        return os.write(self.fd, data)

    def read(self, n):
        r, _, _ = select.select([self.fd], [], [], self.timeout)
        return os.read(self.fd, n) if r else b""

    def reset_input_buffer(self):
        termios.tcflush(self.fd, termios.TCIFLUSH)

    def close(self):
        os.close(self.fd)

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()


def open_port(port):
    return serial.Serial(port, 115200, timeout=0.05) if serial else RawPort(port)


def find_port():
    ports = sorted(glob.glob("/dev/serial/by-id/*Bread_Modular_Multi-Mix*")) or sorted(glob.glob("/dev/ttyACM*"))
    if not ports:
        sys.exit("no console port")
    return ports[0]


def talk(s, cmd, wait=10.0, until=None, quiet=0.5):
    """One command on an open port; the reply ends at `until` (regex), else after
    `quiet` s without data, at most `wait` s."""
    s.write((cmd + "\r").encode())
    buf = b""
    t0 = last = time.time()
    while time.time() - t0 < wait:
        d = s.read(4096)
        now = time.time()
        if d:
            buf += d
            last = now
            if until and re.search(until, buf.decode(errors="replace")):
                time.sleep(0.2)
                buf += s.read(4096)
                break
        elif not until and buf and now - last > quiet:
            break
    return buf.decode(errors="replace").replace("\r", "")


def run(port, cmds, wait=10.0, until=None, quiet=0.5):
    """Opens the port, sends each command (talk()) and closes it again."""
    with open_port(port) as s:
        time.sleep(0.2)
        s.reset_input_buffer()
        return [talk(s, cmd, wait, until, quiet) for cmd in cmds]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmds", nargs="+")
    ap.add_argument("-p", "--port")
    ap.add_argument("-w", "--wait", type=float, default=10.0, help="longest wait per reply, s")
    ap.add_argument("-u", "--until", help="regex that ends a reply")
    a = ap.parse_args()
    for r in run(a.port or find_port(), a.cmds, a.wait, a.until):
        sys.stdout.write(r)
    sys.stdout.write("\n")


if __name__ == "__main__":
    main()
