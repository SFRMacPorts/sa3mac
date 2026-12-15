#!/usr/bin/env python3
"""The pictures of the fixture mod of check CHARBOXES (CHARACTER_LUA_PLAN.md Step 3C2 item 12).

    python3 scripts/assets/make_charboxes_fixture.py tests/mods

Writes full-colour PNGs (RGBA) into tests/mods/charboxes: one plain box per pose, the size of the
collision box the pose gives (so a frame shows at a glance whether the picture sits on its box),
each its own colour. Nothing of the game's is read. The files are committed; run this again only to
change them.

    sprites/charboxes/crawler/plain/1.png   12 x 36  (the crawler's standing box)
    sprites/charboxes/crawler/crawl/1.png   24 x 14
    sprites/charboxes/crawler/wide/1.png    40 x 28
    sprites/charboxes/crawler/high/1.png    12 x 48
    sprites/charboxes/crawler/steps/1.png   20 x 30, 2.png 16 x 20
    sprites/charboxes/crawler/own/1.png     18 x 38  (its hurtbox)
    sprites/charboxes/crawler/reach/1.png   12 x 36
    sprites/charboxes/short/ball/1.png      12 x 14  (the short character's curled box)
    sprites/charboxes/glider/glide/1.png    20 x 20  (the glider's glide box)
"""

import struct
import sys
import zlib
from pathlib import Path

PICTURES = {
    "crawler/plain/1.png": (12, 36, (0x40, 0xC0, 0x40)),
    "crawler/crawl/1.png": (24, 14, (0x40, 0x80, 0xF8)),
    "crawler/wide/1.png": (40, 28, (0xF8, 0xA0, 0x40)),
    "crawler/high/1.png": (12, 48, (0xA0, 0x40, 0xF8)),
    "crawler/steps/1.png": (20, 30, (0x40, 0xE0, 0xC0)),
    "crawler/steps/2.png": (16, 20, (0x20, 0xA0, 0x80)),
    "crawler/own/1.png": (18, 38, (0xE0, 0x60, 0x90)),
    "crawler/reach/1.png": (12, 36, (0xC0, 0xC0, 0xC0)),
    "short/ball/1.png": (12, 14, (0x60, 0x60, 0xE0)),
    "glider/glide/1.png": (20, 20, (0xE0, 0x40, 0x40)),
}


def write_rgba_png(path: Path, width: int, height: int, color):
    """A box of `color` with a one-pixel darker edge; transparent nowhere."""
    edge = tuple(c // 2 for c in color)
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            c = edge if x in (0, width - 1) or y in (0, height - 1) else color
            raw += bytes(c) + b"\xff"

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + chunk(b"IEND", b"")
    )


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    root = Path(sys.argv[1]) / "charboxes" / "sprites" / "charboxes"
    for rel, (w, h, color) in PICTURES.items():
        write_rgba_png(root / rel, w, h, color)
    return 0


if __name__ == "__main__":
    sys.exit(main())
