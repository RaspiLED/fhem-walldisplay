#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pictures of the slim version on the ESP8266 over the USB cable, exactly what the display shows.

  usb_screenshot.py --port /dev/ttyUSB0 wait:40 shot:home.png tap:90,300 wait:1 shot:rooms.png

Steps: wait:<seconds>, tap:<x>,<y> (like a finger, so keys really switch), shot:<file.png>.
Connecting usually restarts the display, therefore wait first until the rooms have arrived. Needs pyserial.
"""
import argparse
import base64
import struct
import sys
import time
import zlib

import serial


def png(name, w, h, data):
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for v in data[y * w:(y + 1) * w]:   # RGB332
            rows += bytes(((v >> 5) * 255 // 7, (v >> 2 & 7) * 255 // 7, (v & 3) * 85))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(name, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def command(p, text):
    p.reset_input_buffer()
    p.write(("\n" + text + "\n").encode())
    end = time.time() + 5
    while time.time() < end:
        line = p.readline().decode("utf-8", "replace").strip()
        if line.startswith("@@SETUP "):
            return line[8:]
    return None


def shot(p, name):
    for _ in range(3):
        head = (command(p, "shot") or "").split()
        if len(head) != 3 or head[0] != "shot":
            continue
        w, h, data = int(head[1]), int(head[2]), b""
        for _ in range(h):
            try:
                row = base64.b64decode(p.readline().strip(), validate=True)
            except ValueError:
                break
            if len(row) != w:
                break
            data += row
        if len(data) == w * h:
            png(name, w, h, data)
            print(name)
            return
        time.sleep(1)
    sys.exit("No picture. Is it the slim version from 0.12.0 on?")


a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
a.add_argument("--port", required=True)
a.add_argument("steps", nargs="+")
a = a.parse_args()
with serial.Serial() as port:
    port.port, port.baudrate, port.timeout, port.dtr, port.rts = a.port, 115200, 2, False, False
    port.open()
    for step in a.steps:
        kind, _, value = step.partition(":")
        if kind == "wait":
            time.sleep(float(value))
        elif kind == "tap":
            print(step, command(port, "tap " + value.replace(",", " ")))
        elif kind == "shot":
            shot(port, value)
        else:
            sys.exit("Unknown step " + step)
