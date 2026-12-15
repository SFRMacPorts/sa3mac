#!/usr/bin/env python3
"""Deterministic portable asset extractor from baserom_sa3.gba.

All game assets are now portable files loaded into RAM at runtime (zero generated
C sources). This script currently extracts the remaining Python-side targets
(`stage_ui_singlepak_palettes` and `sprites`) into `extracted/assets/`.
"""

import argparse
import sys
from collections import OrderedDict
from pathlib import Path
from typing import Callable, Dict

from extractors.common import load_rom
from extractors.sprites import SPRITE_TARGETS
from extractors.trivial import TRIVIAL_TARGETS

TargetFn = Callable[[bytes, Path], None]

TARGETS: Dict[str, TargetFn] = OrderedDict()
TARGETS.update(TRIVIAL_TARGETS)
TARGETS.update(SPRITE_TARGETS)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(
        description="Extract portable asset files from baserom_sa3.gba."
    )
    parser.add_argument(
        "--list",
        action="store_true",
        help="List registered asset target names (one per line) and exit.",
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
        for name in TARGETS:
            print(name)
        return 0

    if not args.all and not args.target:
        parser.error("Specify --list, --target <name>, or --all.")

    if args.target and args.target not in TARGETS:
        parser.error(f"Unknown target '{args.target}'.")

    rom = load_rom(args.rom)
    assets_dir = Path(args.assets_dir)

    selected = list(TARGETS.keys()) if args.all else [args.target]
    for name in selected:
        TARGETS[name](rom, assets_dir)

    return 0


if __name__ == "__main__":
    sys.exit(main())
