#!/usr/bin/env python3
"""Talks to the debug access of the display, see "Debug access" in docs/en/protocol.md."""
import hashlib, hmac, json, os, re, sys, time, urllib.error, urllib.request
from PIL import Image

STRIP = 20


class Display:
    def __init__(self, ip, password, port=8080):
        self.base, self.key, self.nonce = f"http://{ip}:{port}", password.encode(), None
        info = json.loads(self.call("/info"))
        self.w, self.h = info.get("width", 172), info.get("height", 320)

    def call(self, uri, body=b"", check=True):
        if not self.nonce:
            with urllib.request.urlopen(self.base + "/nonce", timeout=6) as r:
                self.nonce = r.headers["X-Nonce"]
        sig = hmac.new(self.key, self.nonce.encode() + b"\n" + uri.encode() + b"\n" + body, hashlib.sha256).hexdigest()
        self.nonce = None
        q = urllib.request.Request(self.base + uri, data=body or None, headers={"X-Auth": sig, "Content-Type": "text/plain"})
        try:
            with urllib.request.urlopen(q, timeout=8) as r:
                self.nonce = r.headers["X-Nonce"]
                return r.read()
        except urllib.error.HTTPError as e:
            self.nonce = e.headers.get("X-Nonce")
            if check:
                raise RuntimeError(f"{uri}: {e.code} {e.read()[:60]}")
            return e.code

    def shot(self, path=None, scale=1):
        raw = b"".join(self.call(f"/shot?y={y}&h={min(STRIP, self.h - y)}") for y in range(0, self.h, STRIP))
        px = bytearray()
        for i in range(0, len(raw), 2):
            v = raw[i] << 8 | raw[i + 1]  # the display wants the high byte first
            px += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
        im = Image.frombytes("RGB", (self.w, self.h), bytes(px))
        if scale > 1:
            im = im.resize((self.w * scale, self.h * scale), Image.LANCZOS)
        if path:
            im.save(path)
        return im

    def tap(self, x, y, ms=100):
        self.call(f"/tap?x={x}&y={y}&ms={ms}")
        time.sleep(ms / 1000 + 0.25)

    def log(self):
        return self.call("/log").decode().split("\n")[:-1]

    def texts(self):
        out = []
        for l in self.call("/texts").decode().split("\n"):
            m = re.match(r"(-?\d+) (-?\d+) (-?\d+) (-?\d+) \| (-?\d+) (-?\d+) \| (.*)", l)
            if m and int(m.group(2)) < self.h and int(m.group(4)) >= 0:  # only what is on the screen
                out.append((*map(int, m.groups()[:6]), m.group(7)))
        return out


def password(path="firmware/secrets.yaml"):
    return re.search(r'^test_password: "?([^"\n]+)', open(os.path.expanduser(path)).read(), re.M).group(1)
