#!/usr/bin/env python3
"""Draws the example mod's sprite sheets (mods/example_mod/sprites/*.png).

The sheets are plain 16-colour indexed PNGs (palette index 0 = transparent), which is
all a runtime sprite sheet needs to be. Run from the repository root:

    python3 scripts/make_example_sprites.py
"""
import math
import os
import struct
import zlib

OUT_DIR = os.path.join("mods", "example_mod", "sprites")

PALETTE = [
    (255, 0, 255),    # 0 transparent
    (16, 16, 24),     # 1 outline
    (40, 96, 216),    # 2 body
    (96, 160, 248),   # 3 body light
    (24, 56, 144),    # 4 body dark
    (248, 248, 248),  # 5 white
    (248, 208, 64),   # 6 yellow
    (216, 56, 48),    # 7 red
    (120, 120, 136),  # 8 metal
    (184, 184, 200),  # 9 metal light
    (72, 200, 96),    # 10 green
    (248, 144, 48),   # 11 orange
]


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [[0] * w for _ in range(h)]

    def put(self, x, y, c):
        x, y = int(x), int(y)
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(int(y0), int(y1) + 1):
            for x in range(int(x0), int(x1) + 1):
                self.put(x, y, c)

    def ellipse(self, cx, cy, rx, ry, c, outline=None):
        for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
                d = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
                if d <= 1.0:
                    edge = outline is not None and d > (1.0 - 2.2 / min(rx, ry))
                    self.put(x, y, outline if edge else c)

    def blit(self, other, ox, oy):
        for y in range(other.h):
            for x in range(other.w):
                if other.px[y][x]:
                    self.put(ox + x, oy + y, other.px[y][x])

    def save(self, path):
        raw = b"".join(b"\x00" + bytes(row) for row in self.px)

        def chunk(tag, data):
            body = tag + data
            return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

        plte = b"".join(bytes(c) for c in PALETTE)
        png = b"\x89PNG\r\n\x1a\n"
        png += chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 3, 0, 0, 0))
        png += chunk(b"PLTE", plte)
        png += chunk(b"tRNS", b"\x00")
        png += chunk(b"IDAT", zlib.compress(raw, 9))
        png += chunk(b"IEND", b"")
        with open(path, "wb") as f:
            f.write(png)


# ---------------------------------------------------------------- Bolt, a small robot

BOLT_W, BOLT_H = 40, 44  # deliberately not one hardware sprite size: sliced into several


def bolt_frame(bob=0, leg=0.0, arm=0.0, eyes="open", lean=0, mouth="flat", arms_up=False):
    c = Canvas(BOLT_W, BOLT_H)
    cx = 20 + lean
    body_y = 22 + bob
    # antenna
    c.rect(cx, body_y - 19, cx, body_y - 13, 1)
    c.ellipse(cx, body_y - 20, 2, 2, 6, 1)
    # legs / feet
    for side, phase in ((-1, leg), (1, -leg)):
        fx = 20 + side * 6 + phase * 5
        fy = 40 - abs(phase) * 2
        c.rect(20 + side * 5, body_y + 9, 20 + side * 5 + 1, fy - 2, 8)
        c.ellipse(fx, fy, 5, 3, 7, 1)
    # arms
    for side, phase in ((-1, -arm), (1, arm)):
        ax = cx + side * 14
        ay = body_y - 12 if arms_up else body_y + 2 + phase * 4
        c.rect(min(cx + side * 10, ax), min(body_y, ay), max(cx + side * 10, ax), max(body_y, ay), 8)
        c.ellipse(ax, ay, 3, 3, 5, 1)
    # body
    c.ellipse(cx, body_y, 12, 12, 2, 1)
    c.ellipse(cx - 3, body_y - 4, 6, 5, 3)
    c.ellipse(cx + 2, body_y + 6, 7, 4, 4)
    # visor
    c.rect(cx - 7, body_y - 5, cx + 8, body_y + 1, 1)
    c.rect(cx - 6, body_y - 4, cx + 7, body_y, 5 if eyes != "shut" else 8)
    if eyes == "open":
        c.rect(cx - 3, body_y - 3, cx - 2, body_y - 1, 1)
        c.rect(cx + 3, body_y - 3, cx + 4, body_y - 1, 1)
    elif eyes == "x":
        for i in range(3):
            c.put(cx - 4 + i, body_y - 3 + i, 7)
            c.put(cx - 2 - i, body_y - 3 + i, 7)
            c.put(cx + 2 + i, body_y - 3 + i, 7)
            c.put(cx + 4 - i, body_y - 3 + i, 7)
    elif eyes == "happy":
        for dx in (-3, 3):
            c.put(cx + dx - 1, body_y - 1, 1)
            c.put(cx + dx, body_y - 2, 1)
            c.put(cx + dx + 1, body_y - 1, 1)
    if mouth == "smile":
        c.rect(cx - 2, body_y + 5, cx + 2, body_y + 5, 6)
    return c


def bolt_ball(angle):
    c = Canvas(BOLT_W, BOLT_H)
    cx, cy = 20, 28
    c.ellipse(cx, cy, 13, 13, 2, 1)
    c.ellipse(cx, cy, 8, 8, 4)
    for k in range(4):
        a = angle + k * math.pi / 2
        c.ellipse(cx + math.cos(a) * 8, cy + math.sin(a) * 8, 3, 3, 6 if k % 2 == 0 else 5, 1)
    c.ellipse(cx, cy, 3, 3, 9, 1)
    return c


def make_bolt():
    frames = [
        bolt_frame(bob=0),                                   # 0 idle
        bolt_frame(bob=1, eyes="shut"),                      # 1 idle blink
        bolt_frame(leg=1.0, arm=1.0),                        # 2 walk
        bolt_frame(leg=0.3, arm=0.3, bob=-1),                # 3
        bolt_frame(leg=-1.0, arm=-1.0),                      # 4
        bolt_frame(leg=-0.3, arm=-0.3, bob=-1),              # 5
        bolt_frame(leg=1.0, arm=1.0, lean=3),                # 6 run
        bolt_frame(leg=0.0, arm=0.0, lean=3, bob=-2),        # 7
        bolt_frame(leg=-1.0, arm=-1.0, lean=3),              # 8
        bolt_frame(leg=0.0, arm=0.0, lean=3, bob=-2),        # 9
        bolt_ball(0.0),                                      # 10 ball
        bolt_ball(math.pi / 8),                              # 11
        bolt_ball(math.pi / 4),                              # 12
        bolt_ball(3 * math.pi / 8),                          # 13
        bolt_frame(eyes="x", arms_up=True, bob=-2),          # 14 hurt
        bolt_frame(eyes="x", arms_up=True, bob=-4, leg=0.6), # 15 dead
        bolt_frame(eyes="happy", mouth="smile", arms_up=True),          # 16 victory
        bolt_frame(eyes="happy", mouth="smile", arms_up=True, bob=-3),  # 17
    ]
    cols = 8
    rows = (len(frames) + cols - 1) // cols
    sheet = Canvas(cols * BOLT_W, rows * BOLT_H)
    for i, f in enumerate(frames):
        sheet.blit(f, (i % cols) * BOLT_W, (i // cols) * BOLT_H)
    sheet.save(os.path.join(OUT_DIR, "bolt.png"))


# ---------------------------------------------------------------- a spinning emblem (48x48)

def make_emblem():
    size, count = 48, 4
    sheet = Canvas(size * count, size)
    for i in range(count):
        c = Canvas(size, size)
        a0 = i * (math.pi / 2) / count
        c.ellipse(24, 24, 22, 22, 6, 1)
        c.ellipse(24, 24, 17, 17, 11)
        for k in range(4):
            a = a0 + k * math.pi / 2
            c.ellipse(24 + math.cos(a) * 12, 24 + math.sin(a) * 12, 5, 5, 10 if k % 2 else 7, 1)
        c.ellipse(24, 24, 5, 5, 5, 1)
        sheet.blit(c, i * size, 0)
    sheet.save(os.path.join(OUT_DIR, "emblem.png"))


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    make_bolt()
    make_emblem()
    print("wrote", OUT_DIR)
