#!/usr/bin/env python3
"""The pictures of the fixture mods of check CHARLOOKS (CHARACTER_LUA_PLAN.md Step 3C3 item 11).

    python3 scripts/assets/make_charlooks_fixture.py tests/mods

Writes full-colour PNGs (RGBA) into tests/mods/charlooks: one plain box per pose, each animation
its own colour, so a frame shows at a glance whose pose is on screen. Nothing of the game's is
read. The files are committed; run this again only to change them.

    sprites/charlooks/<name>/1.png    the poses of animation charlooks.<name> (idle, run, spin,
                                      spring, hurt, glide, other, mono); 24x32
    sprites/charlooks/folk/...        the folder of character charlooks.folk: idle/1.png and
                                      2.png (its idle.lua times them), wave/1.png and 2.png (its
                                      wave.lua), spin/1.png .. 3.png (no file: the PNGs alone)
    sprites/sonic/idle/1.png          a pose at the path of one of Sonic's: replaces that pose
"""

import struct
import sys
import zlib
from pathlib import Path

# The colours the check looks for (CHARLOOKS_* in src/platform/pret_sdl/sdl2.c).
HERO = {
    "idle": (0x20, 0xE0, 0x40),
    "run": (0x20, 0x60, 0xF8),
    "spin": (0xF8, 0xE0, 0x20),
    "spring": (0x20, 0xE0, 0xE0),
    "hurt": (0xF8, 0x20, 0x20),
    "glide": (0xE0, 0x20, 0xE0),
    "other": (0xF8, 0x80, 0x20),
    "mono": (0x80, 0x40, 0xF8),
}
FOLK = {
    "idle": [(0x40, 0xA0, 0x40), (0x60, 0xC0, 0x60)],
    "wave": [(0xC0, 0xC0, 0x40), (0xE0, 0xE0, 0x60)],
    "spin": [(0xC0, 0x40, 0x40), (0xC0, 0x80, 0x40), (0xC0, 0x40, 0x80)],
}
SONIC_IDLE = (0x00, 0xC0, 0xA0)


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
    root = Path(sys.argv[1]) / "charlooks"
    for name, color in HERO.items():
        write_rgba_png(root / "sprites" / "charlooks" / name / "1.png", 24, 32, color)
    for anim, colors in FOLK.items():
        for i, color in enumerate(colors, 1):
            write_rgba_png(root / "sprites" / "charlooks" / "folk" / anim / f"{i}.png", 24, 32, color)
    write_rgba_png(root / "sprites" / "sonic" / "idle" / "1.png", 32, 40, SONIC_IDLE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
