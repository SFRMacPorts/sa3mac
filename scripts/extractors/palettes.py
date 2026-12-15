"""The game's palettes as JASC-PAL files (LUA_MOD_PLAN.md Phase 3T, Step T1).

The program reads them when it starts (src/platform/shared/palette_store.c, whose header lists
every file and the format); nothing here becomes C. The files are written as gbagfx writes them,
so they are byte-identical to the ones the build used to turn into .gbapal blobs: CRLF lines
"JASC-PAL", "0100", the number of colours, then one "r g b" line per colour with 8-bit channels
c * 255 / 31. Reading back divides by 8, which gives every 5-bit channel exactly.

Every file is checked by reading it back. The one thing a .pal cannot hold is bit 15 of a GBA
colour word, which the hardware does not use; only the palette of the Game Boy Player screen has
it set (see extract_gb_player_palette in trivial.py), and only that file may lose it.
"""

from pathlib import Path
from typing import Dict, List

from extractors.common import write_bytes_if_changed

# The palettes the palette store makes, by the symbol the game uses: what the generated C of other
# targets declares when it refers to one (an extern of the store's own type, not of a byte blob).
STORE_SYMBOLS: Dict[str, str] = {
    "sCharacterPalettes": "extern u16 sCharacterPalettes[4][16];",
    "sPalette_082B5344": "extern u16 sPalette_082B5344[0x100];",
    "gOptionsBgPalette": "extern u16 gOptionsBgPalette[0x100];",
    "gPalette_080D206C": "extern u16 gPalette_080D206C[0x10];",
    "gPalette_080D208C": "extern u16 gPalette_080D208C[0x10];",
    "gPalette_080DBD90": "extern u16 gPalette_080DBD90[0x20];",
    "gPalette_080DBDD0": "extern u16 gPalette_080DBDD0[0x20];",
    "gPalette_080DBE10": "extern u16 gPalette_080DBE10[0x20];",
}


def _words(raw: bytes) -> List[int]:
    if len(raw) == 0 or len(raw) % 2 != 0 or len(raw) > 512:
        raise ValueError(f"a palette is 1 to 256 colours of 2 bytes, not {len(raw)} bytes")
    return [int.from_bytes(raw[i : i + 2], "little") for i in range(0, len(raw), 2)]


def pal_bytes(raw: bytes) -> bytes:
    """GBA colour words (little-endian) as a JASC-PAL file, as gbagfx writes it."""
    lines = ["JASC-PAL", "0100", str(len(raw) // 2)]
    for w in _words(raw):
        r, g, b = w & 31, (w >> 5) & 31, (w >> 10) & 31
        lines.append(f"{r * 255 // 31} {g * 255 // 31} {b * 255 // 31}")
    return ("\r\n".join(lines) + "\r\n").encode("ascii")


def read_pal(data: bytes) -> List[int]:
    """A JASC-PAL file as GBA colour words, as the palette store reads it (channels / 8)."""
    lines = data.decode("ascii").replace("\r\n", "\n").split("\n")
    if lines[:2] != ["JASC-PAL", "0100"]:
        raise ValueError("not a JASC-PAL file")
    count = int(lines[2])
    words = []
    for line in lines[3 : 3 + count]:
        r, g, b = (int(v) for v in line.split())
        words.append((r // 8) | ((g // 8) << 5) | ((b // 8) << 10))
    if len(words) != count:
        raise ValueError(f"{count} colours announced, {len(words)} given")
    return words


def write_pal(raw: bytes, path: Path, may_lose_bit15: bool = False) -> int:
    """Writes the palette and checks it by reading it back. Returns how many colours lost bit 15."""
    data = pal_bytes(raw)
    words = _words(raw)
    back = read_pal(data)
    lost = sum(1 for w in words if w & 0x8000)
    if back != [w & 0x7FFF for w in words] or (lost and not may_lose_bit15):
        raise RuntimeError(f"{path}: the palette does not read back as the ROM holds it")
    write_bytes_if_changed(path, data)
    return lost


def write_pal_set(raw: bytes, colors_each: int, paths: List[Path]) -> None:
    """Consecutive palettes of colors_each colours, one file each."""
    size = colors_each * 2
    if len(raw) != size * len(paths):
        raise ValueError(f"{len(raw)} bytes for {len(paths)} palettes of {colors_each} colours")
    for i, path in enumerate(paths):
        write_pal(raw[i * size : (i + 1) * size], path)


def extract_stage_ui_singlepak_palettes(rom: bytes, assets_dir: Path = Path("extracted/assets")) -> None:
    """sCharacterPalettes: the opponent's colours in the single-pak multiplayer stage UI, one per player."""
    out = assets_dir / "stage_ui_singlepak_palettes"
    write_pal_set(rom[0x000CEE40 : 0x000CEE40 + 0x80], 16, [out / f"char_{i}.pal" for i in range(4)])
    return None
