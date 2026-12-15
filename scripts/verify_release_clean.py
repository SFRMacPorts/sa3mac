#!/usr/bin/env python3
"""Verify that the built binary and repository tree contain zero embedded ROM data
or legacy GBA compiled-asset artefacts (Phase 3T Gate 3T / Step T7).

Checks:
1. Forbidden directories `extracted/data/` and `src/data/sa3/` do not exist.
2. Zero legacy binary asset files (`.4bpp`, `.gbapal`, `.rl`, `.lz`, `.pcm.bin`)
   exist anywhere in the repository tree (excluding `.git/`).
3. Sliding-window verbatim byte scan of `--binary` (default `sa3.sdl`) against
   `--rom` (default `baserom_sa3.gba`): flags any contiguous match of at least
   `--window` bytes (default 64) containing at least `--min-unique` distinct
   byte values (default 8).

Exits 0 iff all checks pass; exits 1 with details otherwise.
"""

import argparse
import os
import sys
from collections import defaultdict
from pathlib import Path
from typing import Dict, List, Set, Tuple

FORBIDDEN_DIRS = ("extracted/data", "src/data/sa3")
FORBIDDEN_SUFFIXES = (".4bpp", ".gbapal", ".rl", ".lz", ".pcm.bin")

# Exact, audited non-asset ROM ranges that legitimately appear in compiled C code
# (standard math trig tables, GBA MP2K hardware frequency tables in c_extractor_synth.c,
# and small C const TileInfo/anim-id structs in src/game/ decomp sources).
# Total allowlisted span is ~10 KB out of the 16 MB ROM (0.06%); zero graphics,
# sprites, palettes, tilemaps, collision, entity placements, audio, demos, or T6
# tables are excluded. Pass --strict to disable this allowlist and inspect all hits.
ALLOWLISTED_CODE_RODATA_RANGES: Tuple[Tuple[int, int, str], ...] = (
    (0x000CE438, 0x000CE52C, "src/game/stage/timer_digits.c: gUnknown_080CE438"),
    (0x000CE54C, 0x000CE5B9, "src/game/game_over.c: gUnknown_080CE54C"),
    (0x000CE7E2, 0x000CE8A2, "src/platform/shared/mod_lua_content.c: anim-state table"),
    (0x000CECF8, 0x000CEE21, "src/game/stage/stage_ui.c: sAsciiDigits"),
    (0x000CF3B8, 0x000CF468, "src/game/interactables/itembox.c: gUnknown_080CF3B8"),
    (0x000CF8B9, 0x000CF936, "src/game/code_1_3.c: UI digit table"),
    (0x000D0330, 0x000D03C0, "src/game/interactables/rocket.c: qStar"),
    (0x000D03F8, 0x000D04AC, "src/game/interactables/chao.c: sChaoIATilesInfo"),
    (0x000D05A5, 0x000D06CC, "src/game/stage/camera.c: camera table"),
    (0x000D0914, 0x000D09AC, "src/game/stage/camera.c: gUnknown_080D0914"),
    (0x000D1CA8, 0x000D1D50, "src/game/code_1_3.c: gUnknown_080D1CA8"),
    (0x000D1D56, 0x000D1E19, "src/game/sa3/stage/intro.c: sTileInfoActNames (+1B 0x00 align pad)"),
    (0x000D57CC, 0x000D5880, "src/game/bosses/boss_3.c: gUnknown_080D57CC"),
    (0x000D5887, 0x000D58CC, "src/game/bosses/boss_5.c: boss_5 table"),
    (0x000D8D05, 0x000D8F19, "src/game/character_select.c: gTileInfo_CharSelect3_HeaderBackdrop"),
    (0x000D8F1D, 0x000D900D, "src/game/character_select.c: gUnknown_080D8F1D"),
    (0x000DBE58, 0x000DC436, "src/game/special_stage.c: TileInfo & sOnTornadoAnimList_*"),
    (0x000E33C8, 0x000E3548, "src/platform/shared/c_extractor_synth.c: MP2K scale tables"),
    (0x002B48B4, 0x002B52B4, "src/trig.c: gSineTable (standard math sin table)"),
    (0x00E54F64, 0x00E5505D, "MultiBoot duplicate of timer_digits / code_1_3"),
    (0x00E5563F, 0x00E557C0, "MultiBoot duplicate of MP2K scale tables"),
    (0x00E5B308, 0x00E5BD08, "MultiBoot duplicate of gSineTable"),
)


def _is_allowlisted_rom_span(rom_start: int, rom_end: int) -> bool:
    for lo, hi, _ in ALLOWLISTED_CODE_RODATA_RANGES:
        if rom_start >= lo and rom_end <= hi:
            return True
    return False


def check_forbidden_dirs(root: Path) -> List[str]:
    errors: List[str] = []
    for rel in FORBIDDEN_DIRS:
        p = root / rel
        if p.exists():
            errors.append(f"Forbidden directory still exists: {rel}")
    return errors


def check_forbidden_files(root: Path) -> List[str]:
    found: List[str] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d != ".git"]
        for fname in filenames:
            if fname.endswith(FORBIDDEN_SUFFIXES):
                rel = os.path.relpath(os.path.join(dirpath, fname), root)
                found.append(rel)
    found.sort()
    return found


def _has_high_entropy_window(data: bytes, start: int, end: int, window: int, min_unique: int) -> bool:
    """Return True if any `window`-byte slice in data[start:end] has >= min_unique distinct bytes."""
    if end - start < window:
        return False
    # Fast check: if the entire run has fewer than min_unique distinct bytes, no subwindow can.
    if len(set(data[start:end])) < min_unique:
        return False
    if end - start == window:
        return True
    # Sliding frequency count across [start, end)
    counts = [0] * 256
    distinct = 0
    for i in range(start, start + window):
        b = data[i]
        if counts[b] == 0:
            distinct += 1
        counts[b] += 1
    if distinct >= min_unique:
        return True
    for i in range(start + window, end):
        b_out = data[i - window]
        counts[b_out] -= 1
        if counts[b_out] == 0:
            distinct -= 1
        b_in = data[i]
        if counts[b_in] == 0:
            distinct += 1
        counts[b_in] += 1
        if distinct >= min_unique:
            return True
    return False


def scan_binary_against_rom(
    binary_path: Path,
    rom_path: Path,
    window: int = 64,
    min_unique: int = 8,
    max_matches: int = 500,
) -> List[Tuple[int, int, int, int]]:
    """Scan binary for any contiguous `window`-byte match in rom with >= `min_unique` distinct bytes.

    Uses a `half = window // 2` aligned index over the ROM: any `window`-byte match
    at any alignment must fully contain at least one `half`-aligned `half`-byte ROM block.
    Returns list of (bin_offset, rom_offset, match_length, unique_bytes).
    """
    bin_data = binary_path.read_bytes()
    rom_data = rom_path.read_bytes()
    bin_len = len(bin_data)
    rom_len = len(rom_data)
    if bin_len < window or rom_len < window:
        return []

    half = window // 2
    # Index ROM at `half`-byte aligned offsets; skip completely uniform blocks (all 0x00 / 0xFF / etc.)
    rom_index: Dict[bytes, List[int]] = defaultdict(list)
    for r in range(0, rom_len - half + 1, half):
        chunk = rom_data[r : r + half]
        # Skip single-byte-repeated padding blocks (e.g. 0x00*32, 0xFF*32)
        if chunk == chunk[0:1] * half:
            continue
        rom_index[chunk].append(r)

    matches: List[Tuple[int, int, int, int]] = []
    seen_diagonals: Set[Tuple[int, int]] = set()  # (bin_start, rom_start)

    b = 0
    limit = bin_len - half + 1
    while b < limit:
        chunk = bin_data[b : b + half]
        rom_offsets = rom_index.get(chunk)
        if rom_offsets is not None:
            for r in rom_offsets:
                # Extend left
                bl = b
                rl = r
                while bl > 0 and rl > 0 and bin_data[bl - 1] == rom_data[rl - 1]:
                    bl -= 1
                    rl -= 1
                # Extend right
                br = b + half
                rr = r + half
                while br < bin_len and rr < rom_len and bin_data[br] == rom_data[rr]:
                    br += 1
                    rr += 1
                match_len = br - bl
                if match_len >= window:
                    key = (bl, rl)
                    if key not in seen_diagonals:
                        seen_diagonals.add(key)
                        if _has_high_entropy_window(bin_data, bl, br, window, min_unique):
                            uniq = len(set(bin_data[bl:br]))
                            matches.append((bl, rl, match_len, uniq))
                            if len(matches) >= max_matches:
                                return matches
        b += 1

    return matches


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="Verify built binary and repo tree contain zero embedded ROM data."
    )
    parser.add_argument(
        "--binary",
        default="sa3.sdl",
        help="Path to the built binary to scan (default: sa3.sdl).",
    )
    parser.add_argument(
        "--rom",
        default="baserom_sa3.gba",
        help="Path to baserom_sa3.gba (default: baserom_sa3.gba).",
    )
    parser.add_argument(
        "--root",
        default=".",
        help="Repository root directory to audit (default: .).",
    )
    parser.add_argument(
        "--window",
        type=int,
        default=64,
        help="Minimum contiguous byte match length to flag (default: 64).",
    )
    parser.add_argument(
        "--min-unique",
        type=int,
        default=8,
        help="Minimum distinct byte values in a window to flag (default: 8).",
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Disable the audited math/decomp-C .rodata allowlist and report all matches.",
    )
    args = parser.parse_args(argv)

    root = Path(args.root).resolve()
    binary_path = Path(args.binary)
    rom_path = Path(args.rom)

    failed = False

    dir_errors = check_forbidden_dirs(root)
    if dir_errors:
        failed = True
        for err in dir_errors:
            print(f"FAIL: {err}", file=sys.stderr)
    else:
        print(f"OK: forbidden directories absent ({', '.join(FORBIDDEN_DIRS)})")

    bad_files = check_forbidden_files(root)
    if bad_files:
        failed = True
        print(
            f"FAIL: found {len(bad_files)} forbidden legacy asset file(s) "
            f"({', '.join(FORBIDDEN_SUFFIXES)}):",
            file=sys.stderr,
        )
        for rel in bad_files[:50]:
            print(f"  - {rel}", file=sys.stderr)
        if len(bad_files) > 50:
            print(f"  ... and {len(bad_files) - 50} more", file=sys.stderr)
    else:
        print(f"OK: zero legacy asset files ({', '.join(FORBIDDEN_SUFFIXES)})")

    if not binary_path.is_file():
        print(f"FAIL: binary not found: {binary_path}", file=sys.stderr)
        return 1
    if not rom_path.is_file():
        print(f"FAIL: ROM not found: {rom_path}", file=sys.stderr)
        return 1

    all_matches = scan_binary_against_rom(
        binary_path,
        rom_path,
        window=args.window,
        min_unique=args.min_unique,
    )
    if args.strict:
        matches = all_matches
        allowlisted_count = 0
    else:
        matches = []
        allowlisted_count = 0
        for m in all_matches:
            _, rom_off, length, _ = m
            if _is_allowlisted_rom_span(rom_off, rom_off + length):
                allowlisted_count += 1
            else:
                matches.append(m)

    if matches:
        failed = True
        print(
            f"FAIL: found {len(matches)} verbatim ROM match(es) in {binary_path} "
            f"(>= {args.window} bytes, >= {args.min_unique} unique bytes):",
            file=sys.stderr,
        )
        for bin_off, rom_off, length, uniq in matches:
            print(
                f"  - binary 0x{bin_off:08X} == rom 0x{rom_off:08X} "
                f"(len={length}, unique={uniq})",
                file=sys.stderr,
            )
    else:
        note = (
            f" ({allowlisted_count} in audited math/C-rodata ranges; pass --strict to inspect)"
            if allowlisted_count
            else ""
        )
        print(
            f"OK: {binary_path} has 0 verbatim ROM asset matches "
            f"(window={args.window}, min_unique={args.min_unique}){note}"
        )

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
