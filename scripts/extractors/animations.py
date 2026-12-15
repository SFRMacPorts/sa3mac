"""Reading the game's sprite animations out of the ROM (LUA_MOD_PLAN.md Phase 3T; the files are
written by sprites.py, Step T2R).

The ROM's sprite tables (the SpriteTables struct at SPRITE_TABLES) hold, for each of the 1524
animation numbers:
  - a list of variants, each a script of animation commands (32-bit words);
  - a list of frames (12 bytes each: OAM index and flips, number of parts, width, height, origin);
  - a list of OAM layouts (6 bytes each: the GBA's three OAM attributes without the affine word).
Of the 1524 entries, 298 are empty, 34 hold the same pointers as an earlier entry (the same
animation under two numbers), and 78 own animations share their frames and OAM layouts with
another one in 22 groups. The files keep that: an empty entry is {"empty": true}, an alias is
{"same_as": n}, and a shared frame list is "frames_of": n (n is always the lowest number). Every
number has a file, so a missing one is an error and a mod can fill an empty number.

Every file is encoded back to the ROM's words and compared before it is written, so the program
(src/platform/shared/sprite_store.c, whose header documents the format) builds exactly the tables
the ROM holds. Nothing is written as C.
"""

import json
import struct
from pathlib import Path
from typing import Dict, List, Optional

SPRITE_TABLES = 0x0033186C
NUM_ANIMATIONS = 1524
ROM_BASE = 0x08000000

# the SpriteTables fields this extractor expects to find, as a check that this is the right ROM
EXPECTED_PALETTES = 0x08354048
EXPECTED_TILES_4BPP = 0x0876CE98
EXPECTED_TILES_8BPP = 0x08DFE6F8

TILES_4BPP_COUNT = 0x691860 // 32
TILES_8BPP_COUNT = 0x11100 // 64
PALETTE_COUNT = 551

CMD_TILES, CMD_PALETTE, CMD_JUMP_BACK, CMD_END, CMD_SOUND, CMD_HITBOX = -1, -2, -3, -4, -5, -6
CMD_TRANSLATE, CMD_8, CMD_CHANGE_ANIM, CMD_10, CMD_PRIORITY, CMD_OAM_ORDER = -7, -8, -9, -10, -11, -12
ARG_WORDS = {
    CMD_TILES: 2, CMD_PALETTE: 2, CMD_JUMP_BACK: 1, CMD_END: 0, CMD_SOUND: 1, CMD_HITBOX: 2,
    CMD_TRANSLATE: 1, CMD_8: 2, CMD_CHANGE_ANIM: 1, CMD_10: 3, CMD_PRIORITY: 1, CMD_OAM_ORDER: 1,
}


class AnimationError(RuntimeError):
    pass


def _u32(rom: bytes, off: int) -> int:
    return struct.unpack_from("<I", rom, off)[0]


def _s32(rom: bytes, off: int) -> int:
    return struct.unpack_from("<i", rom, off)[0]


def _s8(v: int) -> int:
    v &= 0xFF
    return v - 0x100 if v & 0x80 else v


def _s16(v: int) -> int:
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def _is_rom_pointer(v: int) -> bool:
    return ROM_BASE <= v < ROM_BASE + 0x02000000


def _script_words(rom: bytes, off: int) -> List[int]:
    """A script's words: commands up to and including END, JUMP_BACK or CHANGE_ANIM."""
    words: List[int] = []
    while True:
        w = _s32(rom, off)
        off += 4
        if w < 0:
            if w not in ARG_WORDS:
                raise AnimationError(f"unknown animation command {w} at 0x{off - 4:X}")
            n = ARG_WORDS[w]
            words += [w] + [_s32(rom, off + 4 * k) for k in range(n)]
            off += 4 * n
            if w in (CMD_END, CMD_JUMP_BACK, CMD_CHANGE_ANIM):
                return words
        else:
            words += [w, _s32(rom, off)]
            off += 4


def _decode_script(words: List[int], where: str) -> List[dict]:
    """Words to commands; a jump back names the command it goes to."""
    starts: List[int] = []
    cmds: List[dict] = []
    pos = 0
    while pos < len(words):
        starts.append(pos)
        w = words[pos]
        if w >= 0:
            cmds.append({"op": "show", "frame": words[pos + 1], "duration": w})
            pos += 2
            continue
        a = words[pos + 1 : pos + 1 + ARG_WORDS[w]]
        if w == CMD_TILES:
            index = a[0] & 0xFFFFFFFF
            cmd = {"op": "tiles", "index": index & 0x7FFFFFFF, "count": a[1]}
            if index & 0x80000000:
                cmd["bpp"] = 8
        elif w == CMD_PALETTE:
            cmd = {"op": "palette", "id": a[0], "colors": a[1] & 0xFFFF, "at": (a[1] >> 16) & 0xFFFF}
        elif w == CMD_JUMP_BACK:
            cmd = {"op": "loop", "to": pos - a[0]}  # a word index for now; made a command index below
        elif w == CMD_END:
            cmd = {"op": "end"}
        elif w == CMD_SOUND:
            if (a[0] >> 16) & 0xFFFF:
                raise AnimationError(f"{where}: a sound command with bits above its 16-bit number")
            cmd = {"op": "sound", "cue": a[0] & 0xFFFF}
        elif w == CMD_HITBOX:
            if not 0 <= a[0] <= 15:
                raise AnimationError(f"{where}: hitbox index {a[0]} is not a slot 0..15")
            b = a[1] & 0xFFFFFFFF
            cmd = {"op": "hitbox", "slot": a[0], "left": _s8(b), "top": _s8(b >> 8), "right": _s8(b >> 16), "bottom": _s8(b >> 24)}
        elif w == CMD_TRANSLATE:
            cmd = {"op": "translate", "x": _s16(a[0]), "y": _s16(a[0] >> 16)}
        elif w == CMD_8:
            cmd = {"op": "cmd_8", "a": a[0], "b": a[1]}
        elif w == CMD_CHANGE_ANIM:
            cmd = {"op": "change_anim", "anim": a[0] & 0xFFFF, "variant": (a[0] >> 16) & 0xFFFF}
        elif w == CMD_10:
            cmd = {"op": "cmd_10", "a": a[0], "b": a[1], "c": a[2]}
        elif w == CMD_PRIORITY:
            cmd = {"op": "priority", "value": a[0]}
        else:
            cmd = {"op": "oam_order", "value": a[0]}
        cmds.append(cmd)
        pos += 1 + len(a)
    for cmd in cmds:
        if cmd["op"] == "loop":
            if cmd["to"] not in starts:
                raise AnimationError(f"{where}: a jump back into the middle of a command")
            cmd["to"] = starts.index(cmd["to"])
    return cmds


def encode_script(cmds: List[dict]) -> List[int]:
    """Commands to words (the program's encoder does the same; this checks the files)."""
    starts: List[int] = []
    pos = 0
    for c in cmds:
        starts.append(pos)
        pos += 2 if c["op"] == "show" else 1 + {
            "tiles": 2, "palette": 2, "loop": 1, "end": 0, "sound": 1, "hitbox": 2, "translate": 1,
            "cmd_8": 2, "change_anim": 1, "cmd_10": 3, "priority": 1, "oam_order": 1,
        }[c["op"]]
    words: List[int] = []
    for i, c in enumerate(cmds):
        op = c["op"]
        if op == "show":
            words += [c["duration"], c["frame"]]
        elif op == "tiles":
            index = c["index"] | (0x80000000 if c.get("bpp", 4) == 8 else 0)
            words += [CMD_TILES, _s32_of(index), c["count"]]
        elif op == "palette":
            words += [CMD_PALETTE, c["id"], _s32_of(c["colors"] | (c["at"] << 16))]
        elif op == "loop":
            words += [CMD_JUMP_BACK, starts[i] - starts[c["to"]]]
        elif op == "end":
            words += [CMD_END]
        elif op == "sound":
            words += [CMD_SOUND, c["cue"]]
        elif op == "hitbox":
            b = (c["left"] & 0xFF) | ((c["top"] & 0xFF) << 8) | ((c["right"] & 0xFF) << 16) | ((c["bottom"] & 0xFF) << 24)
            words += [CMD_HITBOX, c["slot"], _s32_of(b)]
        elif op == "translate":
            words += [CMD_TRANSLATE, _s32_of((c["x"] & 0xFFFF) | ((c["y"] & 0xFFFF) << 16))]
        elif op == "cmd_8":
            words += [CMD_8, c["a"], c["b"]]
        elif op == "change_anim":
            words += [CMD_CHANGE_ANIM, _s32_of(c["anim"] | (c["variant"] << 16))]
        elif op == "cmd_10":
            words += [CMD_10, c["a"], c["b"], c["c"]]
        elif op == "priority":
            words += [CMD_PRIORITY, c["value"]]
        else:
            words += [CMD_OAM_ORDER, c["value"]]
    return words


def _s32_of(v: int) -> int:
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


def _decode_frame(raw: bytes) -> dict:
    oam, parts, width, height, ox, oy = struct.unpack("<HHHHhh", raw)
    frame = {"oam": oam & 0x3FFF, "parts": parts, "width": width, "height": height, "origin": [ox, oy]}
    if oam & 0x4000:
        frame["flip_x"] = True
    if oam & 0x8000:
        frame["flip_y"] = True
    return frame


def encode_frame(f: dict) -> bytes:
    oam = f["oam"] | (0x4000 if f.get("flip_x") else 0) | (0x8000 if f.get("flip_y") else 0)
    return struct.pack("<HHHHhh", oam, f["parts"], f["width"], f["height"], f["origin"][0], f["origin"][1])


def _decode_oam(raw: bytes) -> dict:
    a0, a1, a2 = struct.unpack("<HHH", raw)
    y = a0 & 0xFF
    x = a1 & 0x1FF
    entry = {"x": x - 0x200 if x > 0xFF else x, "y": y - 0x100 if y > 0x7F else y,
             "shape": (a0 >> 14) & 3, "size": (a1 >> 14) & 3, "tile": a2 & 0x3FF}
    optional = (
        ("palette", (a2 >> 12) & 15), ("priority", (a2 >> 10) & 3), ("affine", (a0 >> 8) & 3),
        ("mode", (a0 >> 10) & 3), ("matrix", (a1 >> 9) & 31),
    )
    for key, value in optional:
        if value:
            entry[key] = value
    if (a0 >> 12) & 1:
        entry["mosaic"] = True
    if (a0 >> 13) & 1:
        entry["bpp"] = 8
    return entry


def encode_oam(e: dict) -> bytes:
    a0 = (e["y"] & 0xFF) | (e.get("affine", 0) << 8) | (e.get("mode", 0) << 10) | ((1 if e.get("mosaic") else 0) << 12)
    a0 |= (1 if e.get("bpp", 4) == 8 else 0) << 13 | (e["shape"] << 14)
    a1 = (e["x"] & 0x1FF) | (e.get("matrix", 0) << 9) | (e["size"] << 14)
    a2 = e["tile"] | (e.get("priority", 0) << 10) | (e.get("palette", 0) << 12)
    return struct.pack("<HHH", a0, a1, a2)


def read_animations(rom: bytes) -> Dict[int, dict]:
    """Every non-empty entry of the ROM's animation table, as the file says it."""
    anim_t, dims_t, oam_t, pal, t4, t8, _ = struct.unpack_from("<7I", rom, SPRITE_TABLES)
    if (pal, t4, t8) != (EXPECTED_PALETTES, EXPECTED_TILES_4BPP, EXPECTED_TILES_8BPP):
        raise AnimationError("the sprite tables are not where this extractor expects them (not the right ROM?)")
    anim_t -= ROM_BASE
    dims_t -= ROM_BASE
    oam_t -= ROM_BASE
    entries = [_u32(rom, anim_t + 4 * i) for i in range(NUM_ANIMATIONS)]
    dims = [_u32(rom, dims_t + 4 * i) for i in range(NUM_ANIMATIONS)]
    oams = [_u32(rom, oam_t + 4 * i) for i in range(NUM_ANIMATIONS)]
    for i in range(NUM_ANIMATIONS):
        if (entries[i] == 0) != (dims[i] == 0) or (entries[i] == 0) != (oams[i] == 0):
            raise AnimationError(f"animation {i}: some of its tables are empty and others are not")

    array_starts = set(e - ROM_BASE for e in entries if e)
    dim_starts = sorted(set(d - ROM_BASE for d in dims if d))
    oam_starts = sorted(set(o - ROM_BASE for o in oams if o))

    def run_end(starts: List[int], start: int, table: int) -> int:
        later = [s for s in starts if s > start]
        return min(later) if later else table

    out: Dict[int, dict] = {}
    first_entry: Dict[int, int] = {}
    first_frames: Dict[int, int] = {}
    for i in range(NUM_ANIMATIONS):
        if entries[i] == 0:
            continue
        where = f"animation {i}"
        if entries[i] in first_entry:
            j = first_entry[entries[i]]
            if dims[i] != dims[j] or oams[i] != oams[j]:
                raise AnimationError(f"{where}: the same scripts as animation {j} with other frames")
            out[i] = {"same_as": j}
            continue
        first_entry[entries[i]] = i
        # the variant list: pointers, up to the next list or the table
        va = entries[i] - ROM_BASE
        variants = []
        k = 0
        while True:
            at = va + 4 * k
            if at >= anim_t and va < anim_t or (k > 0 and at in array_starts):
                break
            w = _u32(rom, at)
            if not _is_rom_pointer(w):
                break
            variants.append(_decode_script(_script_words(rom, w - ROM_BASE), f"{where} variant {k}"))
            k += 1
        if not variants:
            raise AnimationError(f"{where}: no variants")
        anim = {"variants": variants}
        if dims[i] in first_frames:
            j = first_frames[dims[i]]
            if oams[i] != oams[j]:
                raise AnimationError(f"{where}: the frames of animation {j} with other OAM layouts")
            anim["frames_of"] = j
        else:
            first_frames[dims[i]] = i
            d = dims[i] - ROM_BASE
            d_end = run_end(dim_starts, d, dims_t)
            if (d_end - d) % 12:
                raise AnimationError(f"{where}: its frame list is not a whole number of frames")
            anim["frames"] = [_decode_frame(rom[d + 12 * f : d + 12 * f + 12]) for f in range((d_end - d) // 12)]
            o = oams[i] - ROM_BASE
            o_end = run_end(oam_starts, o, oam_t)
            anim["oam"] = [_decode_oam(rom[o + 6 * n : o + 6 * n + 6]) for n in range((o_end - o) // 6)]
        out[i] = anim
    return out


def check_against_rom(rom: bytes, anims: Dict[int, dict]) -> None:
    """Every file, encoded, is the ROM's words and bytes."""
    anim_t, dims_t, oam_t = (v - ROM_BASE for v in struct.unpack_from("<3I", rom, SPRITE_TABLES))
    for i, a in anims.items():
        if "same_as" in a:
            continue
        va = _u32(rom, anim_t + 4 * i) - ROM_BASE
        for k, cmds in enumerate(a["variants"]):
            w = _u32(rom, va + 4 * k) - ROM_BASE
            rom_words = _script_words(rom, w)
            if [x & 0xFFFFFFFF for x in encode_script(cmds)] != [x & 0xFFFFFFFF for x in rom_words]:
                raise AnimationError(f"animation {i} variant {k} does not encode back to the ROM's script")
        if "frames" in a:
            d = _u32(rom, dims_t + 4 * i) - ROM_BASE
            if b"".join(encode_frame(f) for f in a["frames"]) != rom[d : d + 12 * len(a["frames"])]:
                raise AnimationError(f"animation {i}: its frames do not encode back to the ROM's")
            o = _u32(rom, oam_t + 4 * i) - ROM_BASE
            if b"".join(encode_oam(e) for e in a["oam"]) != rom[o : o + 6 * len(a["oam"])]:
                raise AnimationError(f"animation {i}: its OAM layouts do not encode back to the ROM's")
