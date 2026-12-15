#!/usr/bin/env python3
"""
Parse and inspect VisualBoyAdvance ReRecording (.vbm) TAS movie files for Sonic Advance 3.

Supports:
  - Header verification (magic, version, start mode, controller/system/option flags,
    ROM title, game code / region, header checksum, frame & rerecord counts, author/desc)
  - Comparison against a local GBA ROM (e.g. baserom_sa3.gba)
  - Per-frame 16-bit GBA KEYINPUT bitmask statistics (button hold frames, tap counts,
    transitions, high-bit / soft-reset check, and long idle-gap detection)
  - Optional frame range dumping (--dump START:END) and raw u16 keymask slicing (--slice START:END --out PATH)
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import struct
import sys
import zlib
from dataclasses import dataclass, asdict
from typing import Dict, List, Optional, Tuple

VBM_MAGIC = b"VBM\x1a"
VBM_HEADER_SIZE = 256
GBA_FPS = 16777216.0 / 280896.0  # 59.72750056960583 Hz

GBA_BUTTONS: List[Tuple[int, str]] = [
    (0x0001, "A"),
    (0x0002, "B"),
    (0x0004, "Select"),
    (0x0008, "Start"),
    (0x0010, "Right"),
    (0x0020, "Left"),
    (0x0040, "Up"),
    (0x0080, "Down"),
    (0x0100, "R"),
    (0x0200, "L"),
]
GBA_KEYS_MASK = 0x03FF

REGION_MAP = {
    "E": "USA",
    "P": "Europe",
    "J": "Japan",
    "D": "Germany",
    "F": "France",
    "I": "Italy",
    "S": "Spain",
}


@dataclass
class VbmHeader:
    magic_ok: bool
    major_version: int
    minor_version: int
    uid: int
    uid_utc: str
    frame_count: int
    rerecord_count: int
    start_flags: int
    start_mode: str
    controller_flags: int
    active_controllers: List[int]
    system_flags: int
    system_name: str
    option_flags: int
    win_save_type: int
    win_flash_size: int
    gb_emu_type: int
    rom_title: str
    rom_crc: int
    rom_crc16: int
    game_code: str
    region: str
    sram_offset: int
    controller_data_offset: int
    author: str
    description: str


def decode_start_mode(flags: int) -> str:
    if flags & 0x01:
        return "savestate"
    if flags & 0x02:
        return "sram"
    return "power-on"


def decode_system(flags: int) -> str:
    if flags & 0x01:
        return "GBA"
    if flags & 0x02:
        return "GBC"
    if flags & 0x04:
        return "SGB"
    return "GB"


def decode_region(game_code: str) -> str:
    if len(game_code) == 4:
        return REGION_MAP.get(game_code[3], f"Unknown({game_code[3]!r})")
    return "Unknown"


def format_keymask(mask: int) -> str:
    names = [name for bit, name in GBA_BUTTONS if mask & bit]
    extra = mask & ~GBA_KEYS_MASK
    if extra:
        names.append(f"EXTRA(0x{extra:04x})")
    return "+".join(names) if names else "---"


def parse_vbm(path: str) -> Tuple[VbmHeader, List[int], int]:
    with open(path, "rb") as f:
        data = f.read()

    if len(data) < VBM_HEADER_SIZE:
        raise ValueError(f"{path}: file too small ({len(data)} bytes < {VBM_HEADER_SIZE})")

    magic = data[0:4]
    magic_ok = magic == VBM_MAGIC
    if not magic_ok:
        raise ValueError(f"{path}: invalid magic {magic!r}, expected {VBM_MAGIC!r}")

    major_ver, uid, frame_count, rerecord_count = struct.unpack_from("<IIII", data, 0x04)
    start_flags, ctrl_flags, sys_flags, opt_flags = struct.unpack_from("<BBBB", data, 0x14)
    win_save_type, win_flash_size, gb_emu_type = struct.unpack_from("<III", data, 0x18)
    rom_title = data[0x24:0x30].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    minor_ver = data[0x30]
    rom_crc = data[0x31]
    rom_crc16 = struct.unpack_from("<H", data, 0x32)[0]
    game_code = data[0x34:0x38].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    sram_offset, ctrl_offset = struct.unpack_from("<II", data, 0x38)
    author = data[0x40:0x80].split(b"\x00", 1)[0].decode("latin1", errors="replace")
    description = data[0x80:0x100].split(b"\x00", 1)[0].decode("latin1", errors="replace")

    active_controllers = [i + 1 for i in range(4) if ctrl_flags & (1 << i)]
    num_ctrls = max(1, len(active_controllers))

    try:
        uid_utc = dt.datetime.fromtimestamp(uid, tz=dt.timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC")
    except (OverflowError, OSError, ValueError):
        uid_utc = "invalid"

    header = VbmHeader(
        magic_ok=magic_ok,
        major_version=major_ver,
        minor_version=minor_ver,
        uid=uid,
        uid_utc=uid_utc,
        frame_count=frame_count,
        rerecord_count=rerecord_count,
        start_flags=start_flags,
        start_mode=decode_start_mode(start_flags),
        controller_flags=ctrl_flags,
        active_controllers=active_controllers,
        system_flags=sys_flags,
        system_name=decode_system(sys_flags),
        option_flags=opt_flags,
        win_save_type=win_save_type,
        win_flash_size=win_flash_size,
        gb_emu_type=gb_emu_type,
        rom_title=rom_title,
        rom_crc=rom_crc,
        rom_crc16=rom_crc16,
        game_code=game_code,
        region=decode_region(game_code),
        sram_offset=sram_offset,
        controller_data_offset=ctrl_offset,
        author=author,
        description=description,
    )

    if ctrl_offset > len(data):
        raise ValueError(f"{path}: controller_data_offset ({ctrl_offset}) exceeds file size ({len(data)})")

    ctrl_bytes = data[ctrl_offset:]
    stride = 2 * num_ctrls
    sample_count = len(ctrl_bytes) // stride
    trailing_bytes = len(ctrl_bytes) % stride

    # Extract Controller 1 keymasks (little-endian uint16 per frame)
    if num_ctrls == 1:
        frames = list(struct.unpack_from(f"<{sample_count}H", ctrl_bytes, 0))
    else:
        frames = [struct.unpack_from("<H", ctrl_bytes, i * stride)[0] for i in range(sample_count)]

    return header, frames, trailing_bytes


def inspect_gba_rom(rom_path: str) -> Dict[str, object]:
    with open(rom_path, "rb") as f:
        data = f.read()
    title = data[0xA0:0xAC].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    game_code = data[0xAC:0xB0].decode("ascii", errors="replace")
    maker = data[0xB0:0xB2].decode("ascii", errors="replace")
    hdr_chk = data[0xBD]
    crc32 = zlib.crc32(data) & 0xFFFFFFFF
    return {
        "path": rom_path,
        "size": len(data),
        "title": title,
        "game_code": game_code,
        "region": decode_region(game_code),
        "maker": maker,
        "header_checksum": hdr_chk,
        "crc32": f"0x{crc32:08x}",
    }


def compute_stats(frames: List[int], min_idle_gap: int = 120) -> Dict[str, object]:
    total = len(frames)
    nonzero = 0
    transitions = 0
    high_bit_frames = 0
    or_all = 0

    hold_counts: Dict[str, int] = {name: 0 for _, name in GBA_BUTTONS}
    tap_counts: Dict[str, int] = {name: 0 for _, name in GBA_BUTTONS}

    prev = 0
    idle_start: Optional[int] = None
    idle_gaps: List[Tuple[int, int, int]] = []  # (start, end_exclusive, length)

    for i, w in enumerate(frames):
        or_all |= w
        if w != 0:
            nonzero += 1
            if idle_start is not None:
                gap_len = i - idle_start
                if gap_len >= min_idle_gap:
                    idle_gaps.append((idle_start, i, gap_len))
                idle_start = None
        else:
            if idle_start is None:
                idle_start = i

        if i > 0 and w != prev:
            transitions += 1
        if w & ~GBA_KEYS_MASK:
            high_bit_frames += 1

        rising = w & ~prev
        for bit, name in GBA_BUTTONS:
            if w & bit:
                hold_counts[name] += 1
            if rising & bit:
                tap_counts[name] += 1
        prev = w

    if idle_start is not None:
        gap_len = total - idle_start
        if gap_len >= min_idle_gap:
            idle_gaps.append((idle_start, total, gap_len))

    idle_gaps_sorted = sorted(idle_gaps, key=lambda x: x[2], reverse=True)

    return {
        "sample_count": total,
        "nonzero_frames": nonzero,
        "idle_frames": total - nonzero,
        "active_ratio": round(nonzero / total, 4) if total else 0.0,
        "input_transitions": transitions,
        "or_all_hex": f"0x{or_all:04x}",
        "high_bit_frames": high_bit_frames,
        "duration_gba_sec": round(total / GBA_FPS, 2),
        "duration_60hz_sec": round(total / 60.0, 2),
        "button_hold_frames": hold_counts,
        "button_tap_counts": tap_counts,
        "idle_gaps_count": len(idle_gaps),
        "longest_idle_gaps": [
            {"start": s, "end": e, "length": l} for s, e, l in idle_gaps_sorted[:10]
        ],
    }


def format_duration(sec: float) -> str:
    m, s = divmod(sec, 60.0)
    h, m = divmod(int(m), 60)
    if h:
        return f"{h:d}:{m:02d}:{s:05.2f}"
    return f"{m:02d}:{s:05.2f}"


def parse_range(spec: str, limit: int) -> Tuple[int, int]:
    parts = spec.split(":")
    if len(parts) != 2:
        raise ValueError(f"Invalid range {spec!r}, expected START:END")
    start = int(parts[0]) if parts[0] else 0
    end = int(parts[1]) if parts[1] else limit
    start = max(0, min(start, limit))
    end = max(start, min(end, limit))
    return start, end


def main() -> int:
    ap = argparse.ArgumentParser(description="Inspect VisualBoyAdvance (.vbm) TAS movie files.")
    ap.add_argument("vbm_files", nargs="+", help="Path(s) to .vbm movie file(s)")
    ap.add_argument("--rom", default=None, help="Optional GBA ROM path to compare region/title/checksum")
    ap.add_argument("--min-idle-gap", type=int, default=120, help="Min idle frames for gap detection (default: 120)")
    ap.add_argument("--dump", default=None, metavar="START:END", help="Dump frame-by-frame keymasks in [START, END)")
    ap.add_argument("--slice", default=None, metavar="START:END", help="Slice frames [START, END) to --out raw u16 file")
    ap.add_argument("--out", default=None, help="Output path for --slice raw little-endian u16 keymask stream")
    ap.add_argument("--json", action="store_true", help="Emit JSON summary")
    args = ap.parse_args()

    rom_info = inspect_gba_rom(args.rom) if args.rom else None
    results = []

    for path in args.vbm_files:
        hdr, frames, trailing = parse_vbm(path)
        stats = compute_stats(frames, min_idle_gap=args.min_idle_gap)

        rom_match = None
        if rom_info is not None:
            rom_match = {
                "game_code_match": hdr.game_code == rom_info["game_code"],
                "title_match": hdr.rom_title == rom_info["title"],
                "header_checksum_match": hdr.rom_crc == rom_info["header_checksum"],
                "region_match": hdr.region == rom_info["region"],
            }

        results.append({
            "file": path,
            "file_size": os.path.getsize(path),
            "trailing_bytes": trailing,
            "header": asdict(hdr),
            "stats": stats,
            "rom_comparison": rom_match,
            "rom_info": rom_info,
        })

        if args.slice:
            if not args.out:
                ap.error("--slice requires --out PATH")
            s, e = parse_range(args.slice, len(frames))
            sliced = frames[s:e]
            with open(args.out, "wb") as out_f:
                out_f.write(struct.pack(f"<{len(sliced)}H", *(w & GBA_KEYS_MASK for w in sliced)))
            if not args.json:
                print(f"[slice] wrote {len(sliced)} frames ({s}..{e}) to {args.out}")

        if args.dump and not args.json:
            s, e = parse_range(args.dump, len(frames))
            print(f"\n--- Frame dump {path} [{s}:{e}) ---")
            for idx in range(s, e):
                w = frames[idx]
                print(f"  {idx:06d}: 0x{w:04x}  {format_keymask(w)}")

    if args.json:
        print(json.dumps(results, indent=2))
        return 0

    for item in results:
        hdr = item["header"]
        st = item["stats"]
        print(f"=== {item['file']} ({item['file_size']:,} bytes) ===")
        print(f"  Magic/Version : VBM\\x1a v{hdr['major_version']}.{hdr['minor_version']}  (UID={hdr['uid']}, {hdr['uid_utc']})")
        print(f"  Author        : {hdr['author']}")
        print(f"  Description   : {hdr['description']}")
        print(f"  System/Start  : {hdr['system_name']} | start={hdr['start_mode']} (0x{hdr['start_flags']:02x}) | ctrls={hdr['active_controllers']} (0x{hdr['controller_flags']:02x}) | opts=0x{hdr['option_flags']:02x}")
        print(f"  Save/Flash    : save_type={hdr['win_save_type']} flash_size={hdr['win_flash_size']} gb_emu={hdr['gb_emu_type']}")
        print(f"  ROM Header    : title={hdr['rom_title']!r} game_code={hdr['game_code']!r} ({hdr['region']}) hdr_chk=0x{hdr['rom_crc']:02x} crc16=0x{hdr['rom_crc16']:04x}")
        print(f"  Offsets       : sram_offset={hdr['sram_offset']} ctrl_offset={hdr['controller_data_offset']} trailing={item['trailing_bytes']}")
        print(f"  Frames        : {hdr['frame_count']:,} header frames ({st['sample_count']:,} keymask samples) | rerecords={hdr['rerecord_count']:,}")
        print(f"  Duration      : {format_duration(st['duration_gba_sec'])} @ GBA 59.7275 Hz ({format_duration(st['duration_60hz_sec'])} @ 60 Hz)")
        print(f"  Input Activity: {st['nonzero_frames']:,} active / {st['idle_frames']:,} idle ({st['active_ratio']*100:.1f}% active) | {st['input_transitions']:,} transitions")
        print(f"  Bitmask Range : OR=0x{int(st['or_all_hex'], 16):04x} | high-bit (reset/motion) frames={st['high_bit_frames']}")

        btn_parts = []
        for _, name in GBA_BUTTONS:
            holds = st["button_hold_frames"][name]
            taps = st["button_tap_counts"][name]
            btn_parts.append(f"{name}:{holds}f/{taps}t")
        print("  Buttons (f=held, t=taps):")
        print("    " + "  ".join(btn_parts[:5]))
        print("    " + "  ".join(btn_parts[5:]))

        if st["longest_idle_gaps"]:
            top_gaps = ", ".join(f"{g['start']}..{g['end']} ({g['length']}f)" for g in st["longest_idle_gaps"][:5])
            print(f"  Idle Gaps (>={args.min_idle_gap}f): {st['idle_gaps_count']} total; longest: {top_gaps}")

        if item["rom_comparison"] is not None:
            ri = item["rom_info"]
            rc = item["rom_comparison"]
            match_str = "MATCH" if all(rc.values()) else "MISMATCH"
            print(f"  vs Local ROM  : {match_str} ({ri['path']}: title={ri['title']!r} game_code={ri['game_code']!r} ({ri['region']}) hdr_chk=0x{ri['header_checksum']:02x} crc32={ri['crc32']})")
        print()

    return 0


if __name__ == "__main__":
    sys.exit(main())
