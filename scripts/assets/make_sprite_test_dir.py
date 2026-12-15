#!/usr/bin/env python3
"""Edited copies of some of the game's sprite files, for check SPRITEFILES.

    python3 scripts/assets/make_sprite_test_dir.py <out-dir>
    python3 scripts/assets/make_sprite_test_dir.py --fixture tests/mods/sprite_test
    python3 scripts/assets/make_sprite_test_dir.py --fixture-api tests/mods/sprites_test
    python3 scripts/assets/make_sprite_test_dir.py --fixture-pictures tests/mods/pictures_test

The game runs with SA3_ASSETS_DIR=<out-dir>: a file found there is used in place of the extracted
one (asset_files.h), every other file is the extracted one. What is edited, and what the check
(HEADLESS_TEST_SPRITEFILES in src/platform/pret_sdl/sdl2.c) expects to see:

    sprites/sonic/idle.lua       (Sonic stands with it at the start of 1-1) every variant shows
                                 pose 1.png for 60 frames, sets a hurtbox and loops
    sprites/sonic/idle/1.png     a 32x32 box, every pixel colour 15
    colors/sonic/normal.pal      colour 15 magenta (the box's PNG carries the same colours)

The fixture mod tests/mods/sprite_test replaces some of the same files by path (its files sit at
the game's paths in its folder); its files are made here too (--fixture <dir>), from nothing of the
game's.
"""

import json
import os
import re
import shutil
import struct
import sys
import zlib
from pathlib import Path

LEGACY_SRC = Path("extracted/assets")
ANIM = "sonic/idle"  # the animation Sonic stands with at the start of 1-1 (SPRITEFILES_ANIM)


def candidate_roots():
    roots = []
    env_dir = os.environ.get("SA3_ASSETS_DIR", "").strip()
    if env_dir:
        roots.append(Path(env_dir))
    roots.append(Path.home() / "Library/Application Support/sa3mac/SonicAdvance3/vanilla")
    roots.append(Path("vanilla"))
    roots.append(LEGACY_SRC)
    return roots


def find_src(rel: str) -> Path:
    for root in candidate_roots():
        p = root / rel
        if p.is_file():
            return p
    return LEGACY_SRC / rel


def read_png(path: Path):
    """An indexed PNG: (width, height, bit depth, palette chunk, rows of colour indices)."""
    data = path.read_bytes()
    pos, idat, plte = 8, b"", b""
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos : pos + 8])
        body = data[pos + 8 : pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert ctype == 3 and interlace == 0 and depth in (4, 8), f"{path}: not a plain indexed PNG"
        elif kind == b"PLTE":
            plte = body
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = (width * depth + 7) // 8
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(height):
        ftype, line = raw[i], bytearray(raw[i + 1 : i + 1 + stride])
        i += 1 + stride
        bpp = 1
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ftype == 1:
                line[x] = (line[x] + a) & 0xFF
            elif ftype == 2:
                line[x] = (line[x] + b) & 0xFF
            elif ftype == 3:
                line[x] = (line[x] + (a + b) // 2) & 0xFF
            elif ftype == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        prev = line
        if depth == 8:
            rows.append(list(line))
        else:
            rows.append([(line[x // 2] >> (4 if x % 2 == 0 else 0)) & 15 for x in range(width)])
    return width, height, depth, plte, rows


def write_png(path: Path, rows, plte: bytes):
    """An 8-bit indexed PNG of `rows` (colour indices) with the palette chunk `plte`."""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(r) for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0))
        + chunk(b"PLTE", plte)
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )


def read_pal(path: Path):
    lines = path.read_bytes().decode("ascii").replace("\r\n", "\n").split("\n")
    return [tuple(int(v) for v in line.split()) for line in lines[3 : 3 + int(lines[2])]]


def write_pal(path: Path, colors):
    lines = ["JASC-PAL", "0100", str(len(colors))] + [f"{r} {g} {b}" for r, g, b in colors]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))


def lua_value(v, indent=0):
    """A Lua table constructor for a definition file (data only)."""
    if v is True:
        return "true"
    if v is False:
        return "false"
    if isinstance(v, str):
        return json.dumps(v)
    if isinstance(v, (int, float)):
        return json.dumps(v)
    if isinstance(v, list):
        return "{ " + ", ".join(lua_value(x) for x in v) + " }" if v else "{}"
    keys = [(k if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", k) and k not in ("end", "goto") else f'["{k}"]') for k in v]
    return "{ " + ", ".join(f"{k} = {lua_value(x)}" for k, x in zip(keys, v.values())) + " }"


def write_lua(path: Path, table):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("return " + lua_value(table) + "\n")


def read_lua(path: Path):
    """The table a definition file of the extractor's returns (constructors of strings, numbers,
    booleans and tables only)."""
    text = re.sub(r"--[^\n]*", "", path.read_text())
    tokens = re.findall(r'"(?:[^"\\]|\\.)*"|[A-Za-z_][A-Za-z0-9_]*|-?\d+(?:\.\d+)?|[{}\[\]=,]', text)
    pos = 0

    def value():
        nonlocal pos
        t = tokens[pos]
        pos += 1
        if t == "{":
            items, fields = [], {}
            while tokens[pos] != "}":
                if tokens[pos] == "[":
                    key = json.loads(tokens[pos + 1])
                    pos += 4  # [ "k" ] =
                    fields[key] = value()
                elif pos + 1 < len(tokens) and tokens[pos + 1] == "=" and tokens[pos][0].isalpha():
                    key = tokens[pos]
                    pos += 2
                    fields[key] = value()
                else:
                    items.append(value())
                if tokens[pos] == ",":
                    pos += 1
            pos += 1
            return fields if fields else items
        if t.startswith('"'):
            return json.loads(t)
        if t in ("true", "false"):
            return t == "true"
        return float(t) if "." in t else int(t)

    assert tokens[pos] == "return"
    pos += 1
    return value()


def plte_of(colors):
    return b"".join(bytes(c) for c in colors)


def box(size, color):
    return [[color] * size for _ in range(size)]


def grey_palette(colors):
    return b"".join(bytes((i * 255 // (colors - 1),) * 3) for i in range(colors))


def make_fixture(out: Path):
    """The fixture mod's files, at the game's paths in its folder: nothing of the game's in them."""
    a = out
    # one pose: a 16x16 box in colour 14 of its own grey colours (drawn in them: they are not Sonic's)
    write_png(a / "sprites/sonic/idle/1.png", box(16, 14), grey_palette(16))
    # an animation: Sonic's look_up shows its pose 2.png only, looped
    write_lua(a / "sprites/sonic/look_up.lua", {"name": "sonic.look_up", "colors": "sonic.normal", "origin": "bottom",
                                                 "variants": [[{"show": "2.png", "time": 30}, {"loop": 0}]]})
    # broken files: each refused with a console error, the game's kept
    write_lua(a / "sprites/sonic/look_down.lua", {"variants": [[{"jump": 1}, {"end": True}]]})  # a step the format does not have
    write_lua(a / "sprites/sonic/tag_action_hold.lua",
              {"variants": [[{"show": "1.png", "time": 1}, {"goto": "no.such", "variant": 0}]]})
    (a / "sprites/sonic/spin_dash").mkdir(parents=True, exist_ok=True)
    (a / "sprites/sonic/spin_dash/1.png").write_bytes(b"not a picture\n")
    (a / "colors/sonic").mkdir(parents=True, exist_ok=True)
    (a / "colors/sonic/atk_air.pal").write_bytes(b"JASC-PAL\r\n0100\r\n2\r\n0 0 0\r\n")  # 2 announced, 1 given


def write_rgba_png(path: Path, rows):
    """A full-colour PNG (8 bits a channel and alpha) of `rows` of (r, g, b, a)."""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + b"".join(bytes(px) for px in r) for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )


def make_api_fixture(out: Path):
    """The pictures of tests/mods/sprites_test (check SPRITES): nothing of the game's in them."""
    four = [(0, 0, 0), (248, 0, 0), (0, 248, 0), (255, 255, 255)]
    sp = out / "sprites/spritestest"  # each animation's pictures in its own folder: sprites/<id as a path>/
    write_png(sp / "blink/1.png", box(32, 1), plte_of(four))  # red
    write_png(sp / "blink/2.png", box(32, 2), plte_of(four))  # green
    write_png(sp / "sheet/sheet.png", [[1] * 32 + [2] * 32 for _ in range(32)], plte_of(four))
    rich = [(0, 0, 0)] + [((i * 37) % 256 & 0xF8, (i * 91) % 256 & 0xF8, (64 + i * 4) & 0xF8) for i in range(1, 41)]
    write_png(sp / "rich/rich.png", [[1 + (x + y) % 40 for x in range(32)] for y in range(32)], plte_of(rich))
    full = [[(248, 144, 48, max(0, min(255, 255 - 16 * max(0, max(abs(x - 15.5), abs(y - 15.5)) - 11)))) for x in range(32)]
            for y in range(32)]
    write_rgba_png(sp / "full/full.png", [[tuple(int(c) for c in px) for px in r] for r in full])
    edge = [(0, 0, 0), (248, 0, 248), (255, 255, 255)]
    ring = [[2 if x in (0, 15) or y in (0, 15) else 1 for x in range(16)] for y in range(16)]
    write_png(sp / "ring_like/replace_16x16.png", ring, plte_of(edge))
    write_png(out / "sprites/sonic/look_up/1.png", ring, plte_of(edge))  # one pose of the game's, at its path
    write_pal(out / "colors/spritestest/recolor.pal", [(0, 0, 0), (0, 248, 248), (0, 248, 0), (255, 255, 255)])


def make_pictures_fixture(out: Path):
    """The pictures of tests/mods/pictures_test (check PICTURES): nothing of the game's in them."""
    bw = [(0, 0, 0), (255, 255, 255), (96, 96, 96)]  # its own colours: the list replaces them
    out, pal = out / "sprites/picturestest", out / "colors/picturestest"
    write_png(out / "halves.png", [[1] * 16 + [2] * 16 for _ in range(32)], plte_of(bw))
    write_png(out / "grey.png", box(16, 1), plte_of([(0, 0, 0), (128, 128, 128)]))
    write_png(out / "red.png", box(32, 1), plte_of([(0, 0, 0), (248, 0, 0)]))
    write_rgba_png(out / "halves_full.png", [[(248, 144, 48, 255)] * 16 + [(0, 0, 248, 255)] * 16 for _ in range(32)])
    write_rgba_png(out / "orange.png", [[(248, 144, 48, 255)] * 32 for _ in range(32)])
    write_rgba_png(out / "soft.png", [[(0, 0, 248, 128)] * 16 for _ in range(16)])
    write_pal(pal / "list.pal", [(0, 0, 0), (248, 0, 0), (0, 248, 0)])
    write_pal(pal / "water.pal", [(0, 0, 0), (0, 0, 248), (0, 0, 248)])


def main() -> int:
    if len(sys.argv) == 3 and sys.argv[1] == "--fixture":
        make_fixture(Path(sys.argv[2]))
        return 0
    if len(sys.argv) == 3 and sys.argv[1] == "--fixture-pictures":
        make_pictures_fixture(Path(sys.argv[2]))
        return 0
    if len(sys.argv) == 3 and sys.argv[1] == "--fixture-api":
        make_api_fixture(Path(sys.argv[2]))
        return 0
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = Path(sys.argv[1])
    anim_src = find_src(f"sprites/{ANIM}.lua")
    pal_src = find_src("colors/sonic/normal.pal")
    if not anim_src.is_file() or not pal_src.is_file():
        roots = ", ".join(str(r) for r in candidate_roots())
        print(f"No extracted sprite files found in ({roots}): launch the game once with a ROM or run extract")
        return 1
    shutil.rmtree(out, ignore_errors=True)

    game = read_lua(anim_src)
    script = [{"show": "1.png", "time": 60, "hurtbox": [-8, -32, 8, 0]}, {"loop": 0}]
    edited = {"name": game["name"], "number": game["number"], "colors": "sonic.normal", "origin": "bottom",
              "variants": [script for _ in game["variants"]]}
    write_lua(out / f"sprites/{ANIM}.lua", edited)

    colors = read_pal(pal_src)
    colors[15] = (255, 0, 255)
    write_pal(out / "colors/sonic/normal.pal", colors)
    write_png(out / f"sprites/{ANIM}/1.png", box(32, 15), plte_of(colors))
    print(f"{out}: sprites/{ANIM}.lua, sprites/{ANIM}/1.png, colors/sonic/normal.pal")
    return 0


if __name__ == "__main__":
    sys.exit(main())
