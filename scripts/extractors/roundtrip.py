"""Round-trip verification harness for Tier C editable assets."""

import os
import subprocess
import tempfile
from pathlib import Path
from typing import Callable, Optional, Tuple

from extractors.common import write_bytes_if_changed


def _tool_path(rel_base: str) -> Path:
    base = Path(rel_base)
    exe = Path(f"{rel_base}.exe")
    if os.name == "nt" or exe.is_file():
        return exe
    return base


GBAGFX = _tool_path("tools/gbagfx/gbagfx")
AIF2PCM = _tool_path("tools/aif2pcm/aif2pcm")
MID2AGB = _tool_path("tools/mid2agb/mid2agb")


def verify_roundtrip(
    raw_bytes: bytes,
    extract_cmd_fn: Callable[[Path], Optional[bytes]],
    rebuild_cmd_fn: Callable[[Path, bytes], Optional[bytes]],
) -> Tuple[bool, Optional[bytes]]:
    """Run extract then rebuild in a temp dir and assert exact byte equality."""
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        editable = extract_cmd_fn(tmp)
        if editable is None:
            return False, None
        rebuilt = rebuild_cmd_fn(tmp, editable)
        if rebuilt is None or rebuilt != raw_bytes:
            return False, None
        return True, editable


def pick_tile_width(num_tiles: int) -> int:
    """Choose a clean PNG tile width that evenly divides num_tiles."""
    preferred = (16, 32, 8, 12, 10, 20, 4, 24, 15, 6, 14, 18, 28)
    for w in preferred:
        if num_tiles % w == 0:
            return w
    for w in range(min(32, num_tiles), 0, -1):
        if num_tiles % w == 0:
            return w
    if num_tiles <= 64:
        return num_tiles
    return 1


def extract_pal_verified(raw_gbapal: bytes, out_pal: Path) -> bool:
    """Extract raw GBA palette bytes to JASC .pal if gbagfx round-trips identically."""
    if len(raw_gbapal) < 2 or len(raw_gbapal) > 512 or len(raw_gbapal) % 2 != 0:
        return False

    def _extract(tmp: Path) -> Optional[bytes]:
        in_p = tmp / "in.gbapal"
        out_p = tmp / "out.pal"
        in_p.write_bytes(raw_gbapal)
        res = subprocess.run([str(GBAGFX), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    def _rebuild(tmp: Path, editable: bytes) -> Optional[bytes]:
        in_p = tmp / "check.pal"
        out_p = tmp / "rebuilt.gbapal"
        in_p.write_bytes(editable)
        res = subprocess.run([str(GBAGFX), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    ok, editable = verify_roundtrip(raw_gbapal, _extract, _rebuild)
    if not ok or editable is None:
        return False
    write_bytes_if_changed(out_pal, editable)
    return True


def _canonical_palette_gbapal(bpp: int) -> bytes:
    """Build a canonical little-endian BGR555 palette so extracted PNGs are always indexed."""
    import struct

    if bpp == 4:
        colors = [0]
        for i in range(1, 16):
            v = (i * 31 + 7) // 15
            colors.append(v | (v << 5) | (v << 10))
        return struct.pack("<16H", *colors)
    colors = [0]
    for i in range(1, 256):
        bank = i >> 4
        shade = i & 0xF
        if shade == 0:
            v = 2 + (bank & 0x7)
            colors.append(v | ((31 - v) << 5) | (v << 10))
        else:
            r = min(31, (shade * 31 + 7) // 15)
            g = min(31, ((shade * (16 + (bank & 3) * 5)) // 15))
            b = min(31, ((shade * (16 + ((bank >> 2) & 3) * 5)) // 15))
            colors.append(r | (g << 5) | (b << 10))
    return struct.pack("<256H", *colors)


def extract_tiles_png_verified(
    raw_tiles: bytes,
    out_png: Path,
    bpp: int = 4,
    width: Optional[int] = None,
    palette_gbapal: Optional[bytes] = None,
) -> bool:
    """Extract 4bpp/8bpp tiles to an indexed .png if gbagfx round-trips identically."""
    if bpp not in (4, 8):
        return False
    tile_size = 32 if bpp == 4 else 64
    if len(raw_tiles) == 0 or len(raw_tiles) % tile_size != 0:
        return False
    num_tiles = len(raw_tiles) // tile_size
    chosen_width = width if width is not None else pick_tile_width(num_tiles)
    if num_tiles % chosen_width != 0:
        return False
    ext = f"{bpp}bpp"
    effective_pal = palette_gbapal if palette_gbapal is not None else _canonical_palette_gbapal(bpp)

    def _extract(tmp: Path) -> Optional[bytes]:
        in_p = tmp / f"in.{ext}"
        out_p = tmp / "out.png"
        pal_p = tmp / "pal.gbapal"
        in_p.write_bytes(raw_tiles)
        pal_p.write_bytes(effective_pal)
        cmd = [str(GBAGFX), str(in_p), str(out_p), "-width", str(chosen_width), "-palette", str(pal_p)]
        res = subprocess.run(cmd, capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    def _rebuild(tmp: Path, editable: bytes) -> Optional[bytes]:
        in_p = tmp / "check.png"
        out_p = tmp / f"rebuilt.{ext}"
        in_p.write_bytes(editable)
        res = subprocess.run([str(GBAGFX), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    ok, editable = verify_roundtrip(raw_tiles, _extract, _rebuild)
    if not ok or editable is None:
        return False
    write_bytes_if_changed(out_png, editable)
    return True


def extract_compressed_bin_verified(
    raw_comp: bytes, out_bin: Path, kind: str
) -> bool:
    """Decompress .lz/.rl blob to editable .bin if gbagfx recompression matches byte-for-byte."""
    if kind not in ("lz", "rl") or len(raw_comp) < 4:
        return False

    def _extract(tmp: Path) -> Optional[bytes]:
        in_p = tmp / f"in.{kind}"
        out_p = tmp / "out.bin"
        in_p.write_bytes(raw_comp)
        res = subprocess.run([str(GBAGFX), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    def _rebuild(tmp: Path, editable: bytes) -> Optional[bytes]:
        in_p = tmp / "check.bin"
        out_p = tmp / f"rebuilt.{kind}"
        in_p.write_bytes(editable)
        res = subprocess.run([str(GBAGFX), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    ok, editable = verify_roundtrip(raw_comp, _extract, _rebuild)
    if not ok or editable is None:
        return False
    write_bytes_if_changed(out_bin, editable)
    return True


def extract_aif_verified(raw_pcm: bytes, out_aif: Path) -> bool:
    """Extract WaveData PCM bytes to .aif if aif2pcm round-trips identically."""
    if len(raw_pcm) < 16:
        return False

    def _extract(tmp: Path) -> Optional[bytes]:
        in_p = tmp / "in.bin"
        out_p = tmp / "out.aif"
        in_p.write_bytes(raw_pcm)
        res = subprocess.run([str(AIF2PCM), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    def _rebuild(tmp: Path, editable: bytes) -> Optional[bytes]:
        in_p = tmp / "check.aif"
        out_p = tmp / "rebuilt.bin"
        in_p.write_bytes(editable)
        res = subprocess.run([str(AIF2PCM), str(in_p), str(out_p)], capture_output=True)
        if res.returncode != 0 or not out_p.is_file():
            return None
        return out_p.read_bytes()

    ok, editable = verify_roundtrip(raw_pcm, _extract, _rebuild)
    if not ok or editable is None:
        return False
    write_bytes_if_changed(out_aif, editable)
    return True
