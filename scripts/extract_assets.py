#!/usr/bin/env python3
"""Deterministic Tier B asset extractor from baserom_sa3.gba."""

import argparse
import inspect
import sys
from collections import OrderedDict
from pathlib import Path
from typing import Callable, Dict

from extractors.batch_5a import BATCH_5A_TARGETS
from extractors.batch_5b import BATCH_5B_TARGETS
from extractors.batch_5c import BATCH_5C_TARGETS
from extractors.batch_5d import BATCH_5D_TARGETS
from extractors.batch_5e import BATCH_5E_TARGETS
from extractors.common import load_rom, write_if_changed
from extractors.gfx_data_0 import GFX_DATA_0_TARGETS
from extractors.sound import SOUND_TARGETS
from extractors.tilemaps import TILEMAP_TARGETS
from extractors.trivial import TRIVIAL_TARGETS

TargetFn = Callable[[bytes], str]

# Targets that write portable asset files only and no C.
ASSET_ONLY_TARGETS = ("sound",)

TARGETS: Dict[str, TargetFn] = OrderedDict()
TARGETS.update(TRIVIAL_TARGETS)
TARGETS.update(GFX_DATA_0_TARGETS)
TARGETS.update(SOUND_TARGETS)
TARGETS.update(TILEMAP_TARGETS)
TARGETS.update(BATCH_5A_TARGETS)
TARGETS.update(BATCH_5B_TARGETS)
TARGETS.update(BATCH_5C_TARGETS)
TARGETS.update(BATCH_5D_TARGETS)
TARGETS.update(BATCH_5E_TARGETS)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="Extract Tier B C asset files from baserom_sa3.gba."
    )
    parser.add_argument(
        "--list",
        action="store_true",
        help="List registered target names (one per line) and exit.",
    )
    parser.add_argument(
        "--target",
        help="Extract a single registered target by name.",
    )
    parser.add_argument(
        "--all",
        action="store_true",
        help="Extract all registered targets.",
    )
    parser.add_argument(
        "--out-dir",
        default="extracted/data",
        help="Output directory for generated .c files (default: extracted/data).",
    )
    parser.add_argument(
        "--assets-dir",
        default="extracted/assets",
        help="Output directory for extracted editable assets (default: extracted/assets).",
    )
    parser.add_argument(
        "--rom",
        default="baserom_sa3.gba",
        help="Path to baserom_sa3.gba (default: baserom_sa3.gba).",
    )
    args = parser.parse_args(argv)

    if args.list:
        # the targets that become a .c file; "sound" writes only files the game reads at run time
        for name in TARGETS:
            if name not in ASSET_ONLY_TARGETS:
                print(name)
        return 0

    if not args.all and not args.target:
        parser.error("Specify --list, --target <name>, or --all.")

    if args.target and args.target not in TARGETS:
        parser.error(f"Unknown target '{args.target}'.")

    rom = load_rom(args.rom)
    out_dir = Path(args.out_dir)
    assets_dir = Path(args.assets_dir)

    selected = list(TARGETS.keys()) if args.all else [args.target]
    for name in selected:
        fn = TARGETS[name]
        if len(inspect.signature(fn).parameters) >= 2:
            content = fn(rom, assets_dir)
        else:
            content = fn(rom)
        if content is not None:
            out_path = out_dir / f"{name}.c"
            write_if_changed(out_path, content)

    return 0


if __name__ == "__main__":
    sys.exit(main())
