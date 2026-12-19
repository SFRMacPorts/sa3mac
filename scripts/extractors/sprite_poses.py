"""The game's sprite poses: every frame an animation can show, composed into one picture
(LUA_MOD_PLAN.md Phase 3T, Step T2R; Section 0.0 rule 11).

On the GBA a frame is a layout of hardware sprites ("pieces", 8x8 to 64x64 pixels each) drawn
from tiles a "tiles" step of the animation copied to the sprite's video memory, in the colours
of a palette row a "palette" step filled. This module walks every variant of every animation as
the engine runs it, and for each "show" it composes the frame from the tiles loaded at that
moment: the pose. Only this module knows how the GBA split a pose into pieces; nothing it writes
holds a tile, a piece or a palette row.

Composition is as the GBA draws: a piece of a lower number lies over the pieces after it; a
piece mirrored on its own is mirrored in place; a frame stored mirrored ("flip_x" / "flip_y") is
drawn mirrored with the pieces placed from the frame's other edge. A pose is the frame's box
(its width and height) and its origin is the frame's (the point put at the sprite's position).
"""

import struct
from typing import Dict, List, Optional, Tuple

from extractors.animations import read_animations, NUM_ANIMATIONS

TILES_4BPP = 0x0076CE98
TILES_4BPP_COUNT = 0x691860 // 32
TILES_8BPP = 0x00DFE6F8
TILES_8BPP_COUNT = 0x11100 // 64
PALETTES = 0x00354048
PALETTE_COUNT = 551

SHAPES = (
    ((8, 8), (16, 16), (32, 32), (64, 64)),
    ((16, 8), (32, 8), (32, 16), (64, 32)),
    ((8, 16), (8, 32), (16, 32), (32, 64)),
)


class PoseError(RuntimeError):
    pass


def read_palettes(rom: bytes) -> List[List[int]]:
    raw = rom[PALETTES : PALETTES + PALETTE_COUNT * 32]
    return [list(struct.unpack_from("<16H", raw, i * 32)) for i in range(PALETTE_COUNT)]


class Pose:
    """One picture: w x h colour indices (0 transparent), the origin, 16 or 256 colours."""

    __slots__ = ("w", "h", "pixels", "origin", "bpp8", "key", "lost")

    def __init__(self, w, h, pixels, origin, bpp8, key):
        self.w, self.h, self.pixels, self.origin, self.bpp8, self.key = w, h, pixels, origin, bpp8, key
        self.lost = 0  # non-transparent pixels of pieces that lie outside the frame's box


def frames_of(anims: Dict[int, dict], number: int) -> Tuple[Optional[list], Optional[list]]:
    a = anims[number]
    while "same_as" in a:
        a = anims[a["same_as"]]
    if "frames" in a:
        return a["frames"], a["oam"]
    if "frames_of" in a:
        b = anims[a["frames_of"]]
        return b["frames"], b["oam"]
    return None, None


def frame_row(frame: dict, oam: list) -> Tuple[int, bool]:
    """The palette row the frame's pieces use (the game never mixes rows in a frame) and 8bpp."""
    rows = set()
    bpp8 = False
    for o in oam[frame["oam"] : frame["oam"] + frame["parts"]]:
        rows.add(o.get("palette", 0))
        bpp8 = bpp8 or o.get("bpp", 4) == 8
    if len(rows) > 1:
        raise PoseError("a frame with pieces in two palette rows")
    return (rows.pop() if rows else 0), bpp8


def compose(rom: bytes, frame: dict, oam: list, tiles: Tuple[int, int, bool]) -> Pose:
    """The pose of `frame` drawn from the tiles a "tiles" step loaded: (index, count, 8bpp)."""
    index, count, tiles8 = tiles
    w, h = frame["width"], frame["height"]
    ox, oy = frame["origin"]
    painted = {}
    flip_x, flip_y = bool(frame.get("flip_x")), bool(frame.get("flip_y"))
    pieces = oam[frame["oam"] : frame["oam"] + frame["parts"]]
    bpp8 = False
    # the last piece first: a piece of a lower number lies over the later ones
    for o in reversed(pieces):
        pw, ph = SHAPES[o["shape"]][o["size"]]
        p8 = o.get("bpp", 4) == 8
        bpp8 = bpp8 or p8
        if p8 != tiles8:
            raise PoseError("a piece of another bit depth than the tiles its animation loads")
        px0, py0 = o["x"], o["y"]
        # the engine clears a piece's affine bit and keeps its mirror bits (SpriteDraw_Emit)
        mirror_x = bool(o.get("matrix", 0) & 8)
        mirror_y = bool(o.get("matrix", 0) & 16)
        if flip_x:
            px0 = w - pw - px0
            mirror_x = not mirror_x
        if flip_y:
            py0 = h - ph - py0
            mirror_y = not mirror_y
        tiles_w = pw // 8
        for y in range(ph):
            ty = ph - 1 - y if mirror_y else y
            for x in range(pw):
                tx = pw - 1 - x if mirror_x else x
                t = o["tile"] + (ty // 8) * tiles_w + (tx // 8)
                if p8:
                    if t >= count:
                        v = 0  # past the tiles the animation loaded: never set on the GBA either
                    else:
                        gt = index + t
                        v = rom[TILES_8BPP + gt * 64 + (ty % 8) * 8 + (tx % 8)] if gt < TILES_8BPP_COUNT else 0
                else:
                    if t >= count:
                        v = 0
                    else:
                        gt = index + t
                        b = rom[TILES_4BPP + gt * 32 + (ty % 8) * 4 + (tx % 8) // 2] if gt < TILES_4BPP_COUNT else 0
                        v = (b >> 4) if (tx & 1) else (b & 15)
                if v == 0:
                    continue
                painted[(px0 + x, py0 + y)] = v
    # the picture is the frame box, grown to take in any piece that reaches out of it (the game
    # draws those pixels too; a few frames have a box of 0 x 0 and all of their pieces outside)
    x0, y0, x1, y1 = 0, 0, w, h
    for (X, Y) in painted:
        x0, y0, x1, y1 = min(x0, X), min(y0, Y), max(x1, X + 1), max(y1, Y + 1)
    lost = sum(1 for (X, Y) in painted if not (0 <= X < w and 0 <= Y < h))
    w, h = x1 - x0, y1 - y0
    pixels = bytearray(w * h)
    for (X, Y), v in painted.items():
        pixels[(Y - y0) * w + (X - x0)] = v
    ox, oy = ox - x0, oy - y0
    pose = Pose(w, h, bytes(pixels), (ox, oy), bpp8, None)
    pose.lost = lost
    return pose


def walk_variant(script: list, passes: int = 2):
    """The steps of a variant in the order the engine runs them: (step index, step), through
    `passes` rounds of its loop. Ends at "end", "change_anim" or the last pass."""
    out = []
    i = 0
    loops = 0
    guard = 0
    while i < len(script) and guard < 100000:
        guard += 1
        c = script[i]
        out.append((i, c))
        op = c["op"]
        if op == "end" or op == "change_anim":
            break
        if op == "loop":
            loops += 1
            if loops >= passes:
                break
            i = c["to"]
            continue
        i += 1
    return out


def read_all(rom: bytes):
    return read_animations(rom)
