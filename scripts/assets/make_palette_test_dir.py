#!/usr/bin/env python3
"""Edited copies of some of the game's palette files, for check PALFILES.

    python3 scripts/assets/make_palette_test_dir.py <out-dir>

The game runs with SA3_ASSETS_DIR=<out-dir>: a file found there is used in place of the extracted
one (asset_files.h), every other file is the extracted one. What is edited, and what the check
(HEADLESS_TEST_PALFILES in src/platform/pret_sdl/sdl2.c) expects to see:

    colors/sonic/normal.pal             colours 1..15 magenta (Sonic's colour list)
    data_1_3/kOptionsMenuBackdropPalette.pal      colours 1..255 green (the options screen draws with it)
    stage_ui_singlepak_palettes/char_1.pal   colour 5 = 8 16 24, written with LF line ends
    data_1_2_2/kHariisenFlashPalette.pal    colour 8 = 248 8 16
    data_1_4/kNewGameOpeningResultPaletteSlot1.pal      colour 31 = 16 248 8
    gb_player_gfx/kGbPlayerLogoPalette.pal colour 255 = 255 255 255
"""

import os
import shutil
import sys
from pathlib import Path

LEGACY_SRC = Path("extracted/assets")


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


def read(path: Path):
    lines = path.read_bytes().decode("ascii").replace("\r\n", "\n").split("\n")
    count = int(lines[2])
    return [tuple(int(v) for v in line.split()) for line in lines[3 : 3 + count]]


def write(path: Path, colors, crlf=True):
    nl = "\r\n" if crlf else "\n"
    lines = ["JASC-PAL", "0100", str(len(colors))] + [f"{r} {g} {b}" for r, g, b in colors]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((nl.join(lines) + nl).encode("ascii"))


def edit(out: Path, rel: str, change, crlf=True):
    colors = read(find_src(rel))
    change(colors)
    write(out / rel, colors, crlf)


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = Path(sys.argv[1])
    if not find_src("colors/sonic/normal.pal").is_file():
        roots = ", ".join(str(r) for r in candidate_roots())
        print(f"No extracted palettes found in ({roots}): launch the game once with a ROM or run extract")
        return 1
    shutil.rmtree(out, ignore_errors=True)

    def fill(first, last, rgb):
        def change(colors):
            for i in range(first, last + 1):
                colors[i] = rgb
        return change

    def put(index, rgb):
        def change(colors):
            colors[index] = rgb
        return change

    edit(out, "colors/sonic/normal.pal", fill(1, 15, (255, 0, 255)))
    edit(out, "data_1_3/kOptionsMenuBackdropPalette.pal", fill(1, 255, (0, 255, 0)))
    edit(out, "stage_ui_singlepak_palettes/char_1.pal", put(5, (8, 16, 24)), crlf=False)
    edit(out, "data_1_2_2/kHariisenFlashPalette.pal", put(8, (248, 8, 16)))
    edit(out, "data_1_4/kNewGameOpeningResultPaletteSlot1.pal", put(31, (16, 248, 8)))
    edit(out, "gb_player_gfx/kGbPlayerLogoPalette.pal", put(255, (255, 255, 255)))
    print(f"edited palette files in {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
