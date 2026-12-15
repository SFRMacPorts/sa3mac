"""The game's sprites as pictures, animation files and colour lists (LUA_MOD_PLAN.md Phase 3T,
Step T2R; Section 0.0 rule 11; Section 3.2).

Writes, under extracted/assets:
  sprites/index.json        the animation names by number (null for an empty number)
  sprites/rows.json         for the game's own code only: the poses drawn a few colour rows past
                            their sprite's, and the rows each variant's colours go to when it
                            starts (the game's screens fill rows of colours by number)
  sprites/<name>.lua        one animation, a Lua definition file that returns a table: its variants
                            as steps that name pictures and colour lists (ids: the path with dots,
                            sprites/sonic/idle.lua is "sonic.idle", colors/sonic/normal.pal "sonic.normal")
  sprites/<name>/<n>.png    its poses, one indexed PNG each, in their real colours (index 0 clear)
  colors/<list>.pal         the game's sprite colour lists (JASC-PAL, 16 or 256 colours)
  colors/index.json         the list names by the game's own palette numbers (for game code)
  colors/underwater.json    per zone with water: which list a list becomes below the water line

How the GBA split a pose into pieces of tiles stays in sprite_poses.py; nothing written here holds
a tile, a piece, a palette row or a tile number. src/platform/shared/sprite_store.c reads the
files and its header documents them for modders.

Where the colours come from: every animation the game draws loads its colours with a palette step
at the row its frames use (checked against a census of the running game, 2026-12-13), so each
pose's colours are those of the step in force when the animation first shows it. Where a later
step changes them while the same picture stays (flashes, glows), the animation gets a "colors"
step naming the list. Which list each one becomes below the water line comes from where the game
keeps it on each zone with water: the census recorded that (sprite_census.json, "rows").
"""

import json
import struct
import zlib
from collections import Counter, defaultdict
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import shutil

from extractors.animations import check_against_rom, read_animations, NUM_ANIMATIONS
from extractors.common import write_bytes_if_changed
from extractors.palettes import pal_bytes, read_pal
from extractors.sprite_poses import PoseError, compose, frames_of, read_palettes, walk_variant

HERE = Path(__file__).parent
CHARACTERS = ("sonic", "cream", "tails", "knuckles", "amy")
ZONE_NAMES = ("sunset_hill", "ocean_base", "toy_kingdom", "twinkle_snow", "cyber_track", "chaos_angel",
              "nonaggression", "final", "extra")
# the anims whose 256 colours are a zone's water colours (gUnknown_080D1BF6), by zone index - 1;
# the fifth is zone 4 act 9
WATER_ANIMS = (1350, 1351, 1352, 1353, 1354)
WATER_ZONES = ("ocean_base", "toy_kingdom", "twinkle_snow", "cyber_track", "cyber_track_act9")
# the characters' own underwater colours (ModChar_WaterPalette): an anim per zone with water
CHAR_WATER_ANIMS = {"sonic": (0x557, 0x558, 0x559, 0x55A)}

# Palettes game code picks for a player, a state or an object, named for what they are. Every
# other list is named after the animation that uses it (see list_names).
HAND_NAMES: Dict[int, str] = {}
# the characters' underwater colours on the four zones with water (anims 0x54B..0x55E, the
# characters' "water_palettes"): palettes 464..483, four per character
for _i, _ch in enumerate(("amy", "cream", "knuckles", "sonic", "tails")):
    for _z in range(4):
        HAND_NAMES[464 + 4 * _i + _z] = f"{_ch}/underwater/{WATER_ZONES[_z]}"


class SpriteError(RuntimeError):
    pass


# ----------------------------------------------------------------------------- PNG

def _chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def channel(c5: int) -> int:
    """A 5-bit channel as 8 bits, as the game's .pal files write it (reads back exactly by / 8)."""
    return c5 * 255 // 31


def png_indexed(w: int, h: int, pixels: bytes, colors: List[int]) -> bytes:
    """An 8-bit indexed PNG; index 0 is transparent (tRNS)."""
    plte = bytearray()
    for c in colors:
        plte += bytes((channel(c & 31), channel((c >> 5) & 31), channel((c >> 10) & 31)))
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += pixels[y * w : (y + 1) * w]
    return (b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
            + _chunk(b"PLTE", bytes(plte)) + _chunk(b"tRNS", b"\x00")
            + _chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + _chunk(b"IEND", b""))


# ----------------------------------------------------------------------------- names

def anim_names(count: int) -> List[str]:
    names = json.loads((HERE / "sprite_names.json").read_text())
    out = []
    for n in range(count):
        name = names.get(str(n))
        if not name or name.isdigit():
            name = f"unnamed/{n:04d}"
        out.append(name)
    seen = Counter(out)
    for n, name in enumerate(out):
        if seen[name] > 1:
            out[n] = f"{name}_{n:04d}"
    return out


# ----------------------------------------------------------------------------- the walk

class Show:
    __slots__ = ("frame", "tiles", "palettes", "pose")

    def __init__(self, frame, tiles, palettes):
        self.frame, self.tiles, self.palettes, self.pose = frame, tiles, palettes, None


def palette_of(pal_state: Dict[int, Tuple[int, int]], row: int, bpp8: bool) -> Optional[int]:
    """The palette number the frame is drawn in: the step that filled its row (256-colour steps
    fill every row from theirs on)."""
    if bpp8:
        for at, (pid, n) in pal_state.items():
            if n == 256:
                return pid
        return None
    got = pal_state.get(row)
    if got and got[1] == 16:
        return got[0]
    for at, (pid, n) in pal_state.items():
        if n == 256 and at <= row:
            return pid + (row - at)
    return None


def extract_sprites(rom: bytes, assets_dir: Path = Path("extracted/assets")) -> None:
    anims = read_animations(rom)
    check_against_rom(rom, anims)
    pals = read_palettes(rom)
    names = anim_names(NUM_ANIMATIONS)
    census = json.loads((HERE / "sprite_census.json").read_text())

    def real(n: int) -> int:
        while "same_as" in anims[n]:
            n = anims[n]["same_as"]
        return n

    # --- walk every variant as the engine runs it: what each show step draws, in which colours
    pictures: Dict[int, list] = {}           # anim -> [(pose, palette)] in first-shown order
    pose_rows: Dict[Tuple[int, int], int] = {}  # (anim, picture number) -> its row past the sprite's, when not 0
    # (anim, variant, visit) -> (picture number, palette number): what each show the walk visits draws
    visit_pose: Dict[Tuple[int, int, int], Tuple[int, int]] = {}
    palette_users: Dict[int, Counter] = defaultdict(Counter)
    unknown_colors = []
    extra_colors: Dict[str, List[int]] = {}   # colours no palette step holds, by a made-up key
    for n, a in sorted(anims.items()):
        if "variants" not in a:
            continue
        frames, oam = frames_of(anims, n)
        cache: Dict[tuple, int] = {}
        by_pixels: Dict[tuple, int] = {}
        pics: list = []
        for vi, v in enumerate(a["variants"]):
            tiles = None
            pal_state: Dict[int, Tuple[int, int]] = {}
            for visit, (si, c) in enumerate(walk_variant(v)):
                op = c["op"]
                if op == "tiles":
                    tiles = (c["index"], c["count"], c.get("bpp", 4) == 8)
                elif op == "palette":
                    pal_state[c["at"] // 16] = (c["id"], c["colors"])
                    palette_users[c["id"]][n] += 1
                elif op == "show" and c["frame"] >= 0:
                    f = frames[c["frame"]]
                    if tiles is None:
                        raise SpriteError(f"animation {n} variant {vi}: a frame shown before any tiles")
                    rows = {o.get("palette", 0) for o in oam[f["oam"] : f["oam"] + f["parts"]]}
                    row = rows.pop() if rows else 0
                    pid = palette_of(pal_state, row, tiles[2])
                    if pid is None:
                        # a variant drawn in colours another variant of the animation loads
                        others = Counter()
                        for v2 in a["variants"]:
                            st = {c2["at"] // 16: (c2["id"], c2["colors"]) for c2 in v2 if c2["op"] == "palette"}
                            p2 = palette_of(st, row, tiles[2])
                            if p2 is not None:
                                others[p2] += 1
                        if others:
                            pid = others.most_common(1)[0][0]
                    if pid is None and tiles[2]:
                        # an 8-bit pose drawn in the whole sprite palette as other code left it
                        if str(n) in census["anim_colors256"]:
                            pid = f"census:{n}"
                            extra_colors[pid] = [int(x, 16) & 0x7FFF for x in census["anim_colors256"][str(n)].split()]
                        else:
                            pid = f"made:{n}"
                            unknown_colors.append((n, vi))
                            words = [0] * 256
                            for v2 in a["variants"]:
                                for c2 in v2:
                                    if c2["op"] == "palette" and c2["colors"] == 16:
                                        words[c2["at"] : c2["at"] + 16] = pals[c2["id"]]
                            extra_colors[pid] = [w & 0x7FFF for w in words]
                    if pid is None:
                        got = census["anim_colors"].get(str(real(n)), {}).get(str(row))
                        if got is None:
                            unknown_colors.append((n, vi))
                            got = next((p for (p, k) in pal_state.values()), 0)
                        pid = got
                    key = (c["frame"], tiles)
                    if key not in cache:
                        pose = compose(rom, f, oam, tiles)
                        same = (pose.w, pose.h, tuple(pose.origin), pose.bpp8, pose.pixels)
                        if same not in by_pixels:
                            by_pixels[same] = len(pics)
                            if row:
                                pose_rows[(n, len(pics))] = row
                            pics.append([pose, pid])
                        cache[key] = by_pixels[same]
                    num = cache[key]
                    visit_pose[(n, vi, visit)] = (num, pid)
        # pictures that are the same pose twice (the same pixels from two frame layouts) are one
        pictures[n] = pics

    # --- colour lists: one per palette number, named from where the game uses it
    numbered = name_lists(anims, names, palette_users)
    list_names: Dict[object, str] = {pid: nm for pid, nm in enumerate(numbered) if nm is not None}
    for key in sorted(extra_colors):
        list_names[key] = claim_name(set(list_names.values()), names[int(key.split(":")[1])])
    big = big_palettes(anims)

    def colors_of(pid) -> List[int]:
        if pid in extra_colors:
            return extra_colors[pid]
        count = 16 if pid not in big else 16 * min(16, len(pals) - pid)
        return [w & 0x7FFF for k in range(count // 16) for w in pals[pid + k]]

    colors_dir = assets_dir / "colors"
    for pid, lname in list_names.items():
        words = colors_of(pid)
        raw = b"".join(struct.pack("<H", w & 0x7FFF) for w in words)
        data = pal_bytes(raw)
        if read_pal(data) != [w & 0x7FFF for w in words]:
            raise SpriteError(f"colour list {lname} does not read back")
        write(colors_dir / f"{lname}.pal", data)
    # colours the game's code picks for a state rather than an animation: the HUD's warning flash
    # (time over 9:00, no rings) draws its digits in the stage's common object colours (those of
    # the spring); it gets a list of its own so it can be recoloured apart from them
    for lname, like in (("hud/warning", "spring"),):
        pid = next(p for p, n in list_names.items() if n == like)
        write(colors_dir / f"{lname}.pal", pal_bytes(b"".join(struct.pack("<H", w & 0x7FFF) for w in colors_of(pid))))
        list_names[f"state:{lname}"] = lname
    all_lists = sorted(set(list_names.values()))
    uw_names = write_underwater(anims, pals, list_names, census, colors_dir)
    write(colors_dir / "index.json", (json.dumps({"palettes": numbered, "lists": sorted(set(all_lists) | uw_names)}, indent=0) + "\n").encode())


    # --- pictures and animation files
    sprites_dir = assets_dir / "sprites"
    index: List[Optional[str]] = []
    for n in range(NUM_ANIMATIONS):
        a = anims.get(n)
        if a is None:
            index.append(None)
            continue
        index.append(names[n])
        out: dict = {"name": names[n], "number": n}
        if "same_as" in a:
            out["same_as"] = names[a["same_as"]]
            write_lua(sprites_dir / f"{names[n]}.lua", out)
            continue
        pics = pictures[n]
        own = [pid for _, pid in pics]
        default = Counter(own).most_common(1)[0][0] if own else None
        if default is not None:
            out["colors"] = list_names[default]
        steps = [c for v in a["variants"] for c in v if c["op"] == "palette"]
        recolour = not pics and bool(steps)
        if recolour:
            # an animation that shows no picture and only changes colours (the bosses' hit flashes):
            # while it plays, its first list (the sprites' own) is drawn as the list it names; on a
            # background it writes that row of the background's colours
            out["colors"] = list_names[steps[0]["id"]]
            out["row"] = steps[0]["at"] // 16
            recolors = recolored_lists(n, anims, names, list_names, out["row"])
            if recolors:
                out["recolors"] = recolors
        for k, (pose, pid) in enumerate(pics):
            colors = colors_of(pid)
            write(sprites_dir / names[n] / f"{k + 1}.png", png_indexed(pose.w, pose.h, pose.pixels, colors))
        origins = Counter(tuple(p.origin) for p, _ in pics)
        anim_origin = origins.most_common(1)[0][0] if origins else None
        if anim_origin is not None:
            out["origin"] = list(anim_origin)
        out["variants"] = [convert_variant(n, vi, v, pics, visit_pose, list_names, names, anim_origin, recolour, default)
                           for vi, v in enumerate(a["variants"])]
        write_lua(sprites_dir / f"{names[n]}.lua", out)
    write_json(sprites_dir / "index.json", index)
    rows_out = {f"{names[n]}/{k + 1}.png": r for (n, k), r in sorted(pose_rows.items()) if names[n] is not None and "same_as" not in anims[n]}
    # what each variant's palette steps write when it starts: [rows past the sprite's, list]
    writes_out: Dict[str, Dict[str, list]] = {}
    for n, a in sorted(anims.items()):
        if names[n] is None or "variants" not in a:
            continue
        for vi, v in enumerate(a["variants"]):
            ws = [[c["at"] // 16, list_names[c["id"]]] for c in v if c["op"] == "palette" and c["id"] in list_names]
            if ws:
                writes_out.setdefault(names[n], {})[str(vi)] = ws
    write(sprites_dir / "rows.json", (json.dumps({"poses": rows_out, "writes": writes_out}, indent=0, sort_keys=True) + "\n").encode())
    # what Step T2 wrote (tile sheets went with gfx_data_1), and files of an earlier run that this
    # one did not write
    for old in ("animations", "obj_palettes"):
        if (assets_dir / old).is_dir():
            shutil.rmtree(assets_dir / old)
    for top in (sprites_dir, colors_dir):
        for f in sorted(top.rglob("*"), reverse=True):
            if f.is_file() and f not in WRITTEN:
                f.unlink()
            elif f.is_dir() and not any(f.iterdir()):
                f.rmdir()
    if unknown_colors:
        print(f"sprites: {len(unknown_colors)} shows without known colours: {sorted(set(unknown_colors))}")


def claim_name(taken: set, name: str) -> str:
    base, k = name, 2
    while name in taken:
        name = f"{base}_{k}"
        k += 1
    return name


def big_palettes(anims) -> set:
    out = set()
    for a in anims.values():
        for v in a.get("variants", []):
            for c in v:
                if c["op"] == "palette" and c["colors"] == 256:
                    out.add(c["id"])
    return out


WRITTEN: set = set()


def write(path: Path, data: bytes) -> None:
    WRITTEN.add(path)
    write_bytes_if_changed(path, data)


def write_json(path: Path, obj) -> None:
    write(path, (dump(obj) + "\n").encode())


_CUE_NAMES = None


def cue_id(number: int) -> str:
    """The id of one of the game's sound cues (the engine's table in mod_audio_names.c)."""
    global _CUE_NAMES
    if _CUE_NAMES is None:
        import re
        src = Path(__file__).resolve().parents[2] / "src/platform/shared/mod_audio_names.c"
        _CUE_NAMES = {int(n): name for n, name in re.findall(r'\{\s*(\d+),\s*"([^"]+)"', src.read_text())}
    return _CUE_NAMES[number]


def ident(name: str) -> str:
    """A content id from a name that is a path: "sonic/idle" -> "sonic.idle"."""
    return name.replace("/", ".")


# step and animation fields whose value is the id of an animation or a colour list
_ID_FIELDS = ("name", "same_as", "colors", "goto")


def with_ids(obj):
    """The animation description with every animation and colour-list name written as its id."""
    if isinstance(obj, dict):
        out = {}
        for k, v in obj.items():
            if k in _ID_FIELDS and isinstance(v, str):
                out[k] = ident(v)
            elif k == "recolors" and isinstance(v, list):
                out[k] = [ident(x) if isinstance(x, str) else with_ids(x) for x in v]
            else:
                out[k] = with_ids(v)
        return out
    if isinstance(obj, list):
        return [with_ids(v) for v in obj]
    return obj


def write_lua(path: Path, obj) -> None:
    """A Lua definition file: `return` and the table, one step or one small list per line."""
    write(path, ("-- " + path.name + ": written by the extractor from the game\n" + "return " + lua(with_ids(obj)).lstrip() + "\n").encode())


_LUA_WORDS = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in", "local", "nil",
              "not", "or", "repeat", "return", "then", "true", "until", "while"}


def _lua_key(k: str) -> str:
    if k.isidentifier() and k.isascii() and k not in _LUA_WORDS:
        return k
    return "[" + json.dumps(k) + "]"


def _lua_atom(v) -> str:
    if v is True:
        return "true"
    if v is False:
        return "false"
    if v is None:
        return "nil"
    if isinstance(v, str):
        return json.dumps(v)
    if isinstance(v, (int, float)):
        return json.dumps(v)
    if isinstance(v, list):
        return "{ " + ", ".join(_lua_atom(x) for x in v) + " }" if v else "{}"
    if isinstance(v, dict):
        return "{ " + ", ".join(f"{_lua_key(k)} = {_lua_atom(x)}" for k, x in v.items()) + " }" if v else "{}"
    raise TypeError(type(v))


def lua(obj, indent: int = 0) -> str:
    """A Lua table constructor laid out like dump()."""
    pad = "  " * indent
    if isinstance(obj, dict) and any(isinstance(v, (list, dict)) and len(json.dumps(v)) > 60 for v in obj.values()):
        items = [f"{pad}  {_lua_key(k)} = {lua(v, indent + 1).lstrip()}" for k, v in obj.items()]
        return pad + "{\n" + ",\n".join(items) + ",\n" + pad + "}"
    if isinstance(obj, list) and obj and all(isinstance(v, (list, dict)) for v in obj):
        items = [lua(v, indent + 1) for v in obj]
        return pad + "{\n" + ",\n".join(items) + ",\n" + pad + "}"
    return pad + _lua_atom(obj)


def dump(obj, indent: int = 0) -> str:
    """JSON with one step or one small list per line."""
    pad = "  " * indent
    if isinstance(obj, dict) and any(isinstance(v, (list, dict)) and len(json.dumps(v)) > 60 for v in obj.values()):
        items = [f'{pad}  {json.dumps(k)}: {dump(v, indent + 1).lstrip()}' for k, v in obj.items()]
        return pad + "{\n" + ",\n".join(items) + "\n" + pad + "}"
    if isinstance(obj, list) and obj and all(isinstance(v, (list, dict)) for v in obj):
        items = [dump(v, indent + 1) for v in obj]
        return pad + "[\n" + ",\n".join(items) + "\n" + pad + "]"
    return pad + json.dumps(obj)


# ----------------------------------------------------------------------------- lists

def name_lists(anims, names: List[str], users: Dict[int, Counter]) -> List[Optional[str]]:
    """A name for every palette number an animation loads; None for the rest of a 256-colour
    block and for numbers nothing loads."""
    big = big_palettes(anims)
    count = 551
    out: List[Optional[str]] = [None] * count
    taken = set()

    def claim(name: str) -> str:
        base, k = name, 2
        while name in taken:
            name = f"{base}_{k}"
            k += 1
        taken.add(name)
        return name

    for pid, name in HAND_NAMES.items():
        out[pid] = claim(name)
    # a character's most used palette is its "normal" colours
    for ch in CHARACTERS:
        best = Counter()
        for pid, u in users.items():
            for n, k in u.items():
                if names[n].startswith(ch + "/"):
                    best[pid] += k
        if best:
            pid = best.most_common(1)[0][0]
            if out[pid] is None:
                out[pid] = claim(f"{ch}/normal")
    for zone, anim in zip(WATER_ZONES, WATER_ANIMS):
        for pid, u in users.items():
            if anim in u and out[pid] is None:
                out[pid] = claim(f"water/{zone}")
    for pid in sorted(users):
        if out[pid] is not None:
            continue
        # a list is named after the first animation drawn in it, before the colour-only ones
        drawn = [n for n in users[pid] if not names[n].startswith("palette_")]
        first = min(drawn) if drawn else min(users[pid])
        out[pid] = claim(names[first] if not names[first].startswith("unnamed/") else f"unnamed/{pid:03d}")
    for pid in big:
        for k in range(1, 16):
            if pid + k < count and out[pid + k] is not None and pid + k not in users:
                out[pid + k] = None
    # numbers nothing loads but game code may name (gSpritePalettes): the colours stay reachable
    for pid in range(count):
        if out[pid] is None and not any(pid in range(b + 1, b + 16) for b in big):
            out[pid] = claim(f"unused/{pid:03d}")
    return out


def write_underwater(anims, pals, list_names, census, colors_dir: Path) -> set:
    """colors/underwater.json: {zone: {list: underwater list}} and the underwater lists."""
    water_pid = {}
    for zone, anim in zip(WATER_ZONES, WATER_ANIMS):
        for v in anims[anim]["variants"]:
            for c in v:
                if c["op"] == "palette" and c["colors"] == 256:
                    water_pid[zone] = c["id"]
    # below the water line every sprite row but the players' takes the zone's water row: a list
    # takes the row the census saw it in, else the one row its animations' palette steps write it to
    step_rows: Dict[int, set] = defaultdict(set)
    for a in anims.values():
        for v in a.get("variants", []):
            for c in v:
                if c["op"] == "palette" and c["colors"] == 16:
                    step_rows[c["id"]].add(c["at"] // 16)
    table: Dict[str, Dict[str, str]] = {}
    for zone_index, seen in census["rows"].items():
        rows = {str(pid): r for pid, rs in step_rows.items() if len(rs) == 1 for r in rs}
        rows.update(seen)
        z = int(zone_index) - 1
        if not 0 <= z < 4:
            continue
        zones = [WATER_ZONES[z]] + (["cyber_track_act9"] if z == 3 else [])
        for zone in zones:
            base = water_pid[zone]
            mapping = {}
            for pid_s, row in rows.items():
                pid, row = int(pid_s), int(row)
                lname = list_names.get(pid)
                if lname is None or row < 3 or row == 8:
                    continue  # the players' rows have their own lists; row 8 stays as it is
                words = list(pals[base + row])
                if row == 15:
                    words[9:15] = pals[pid][9:15]
                if [w & 0x7FFF for w in words] == [w & 0x7FFF for w in pals[pid]]:
                    continue
                uname = f"{lname}/underwater/{zone}"
                raw = b"".join(struct.pack("<H", w & 0x7FFF) for w in words)
                write(colors_dir / f"{uname}.pal", pal_bytes(raw))
                mapping[lname] = uname
            table[zone] = dict(sorted(mapping.items()))
    write(colors_dir / "underwater.json", (json.dumps(table, indent=1, sort_keys=True) + "\n").encode())
    return {u for m in table.values() for u in m.values()}


# ----------------------------------------------------------------------------- steps

def convert_variant(n, vi, v, pics, visit_pose, list_names, names, anim_origin, recolour=False, default_pid=None) -> list:
    """A variant's steps in the file's words, in the order the engine runs them. Tiles and palette
    steps go: a show names its picture, and where a variant shows a picture in other colours than
    its own, a "colors" step stands before every show of it. When a loop comes back to shows that
    draw other pictures than on the first pass (a frame shown over tiles a later step loaded), the
    loop's stretch is written twice: as the first pass draws it, then as every later pass does."""
    visits = walk_variant(v)
    loops = [k for k, (si, c) in enumerate(visits) if c["op"] == "loop"]
    shows = {k: visit_pose[(n, vi, k)] for k in range(len(visits)) if (n, vi, k) in visit_pose}
    # a "colors" step names the list wherever a show is not in the animation's own list (so the
    # engine knows the list, and its underwater colours, also for a picture in a list of its own)
    changes_colors = any(pid != pics[num][1] or pid != default_pid for num, pid in shows.values())

    def emit(out: List[dict], ks: List[int]) -> None:
        pending: List[dict] = []
        for k in ks:
            si, c = visits[k]
            op = c["op"]
            if op == "palette" and recolour:
                out.append({"colors": list_names[c["id"]]})
                continue
            if op in ("tiles", "palette"):
                continue
            if op == "hitbox":
                box = [c["left"], c["top"], c["right"], c["bottom"]]
                if c["left"] == c["right"] and c["top"] == c["bottom"]:
                    box = "none"
                pending.append({"slot": c["slot"], "box": box})
                continue
            if op == "show":
                if c["frame"] < 0:
                    step = {"show": "none", "time": c["duration"]}
                else:
                    num, pid = shows[k]
                    pose, own_pid = pics[num]
                    if changes_colors:
                        out.append({"colors": list_names[pid]})
                    step = {"show": f"{num + 1}.png", "time": c["duration"]}
                    if tuple(pose.origin) != anim_origin:
                        step["origin"] = list(pose.origin)
                # the boxes set before the show go on it (hurtbox: box 0, attack: box 1, hitboxes:
                # 2..15); a box set twice before one show is written as its own step first
                for i, hb in enumerate(pending):
                    if any(later["slot"] == hb["slot"] for later in pending[i + 1:]):
                        out.append(box_step(hb))
                    else:
                        put_box(step, hb)
                pending = []
                out.append(step)
                continue
            flush_hitboxes(out, pending)
            pending = []
            if op == "loop":
                continue  # written by the caller
            elif op == "end":
                out.append({"end": True})
            elif op == "sound":
                out.append({"sound": cue_id(c["cue"])})
            elif op == "translate":
                out.append({"move": [c["x"], c["y"]]})
            elif op == "priority":
                out.append({"priority": c["value"]})
            elif op == "oam_order":
                out.append({"order": c["value"]})
            elif op == "change_anim":
                out.append({"goto": names[c["anim"]], "variant": c["variant"]})
            else:
                raise SpriteError(f"animation {n} variant {vi}: the game's data has no {op} step")
        flush_hitboxes(out, pending)

    out: List[dict] = []
    if not loops:
        emit(out, list(range(len(visits))))
        return out
    first_loop = loops[0]
    target_si = visits[first_loop][1]["to"]
    start = next(k for k in range(first_loop) if visits[k][0] >= target_si) if target_si < visits[first_loop][0] else first_loop
    second = range(first_loop + 1, loops[1] if len(loops) > 1 else len(visits))
    body = list(range(start, first_loop))
    same = len(second) == len(body) and all(shows.get(a) == shows.get(b) for a, b in zip(body, second))
    emit(out, list(range(start)))
    at = len(out)
    emit(out, body)
    if not same:
        at = len(out)
        emit(out, list(second))
    out.append({"loop": at})
    return out


def recolored_lists(n, anims, names, list_names, row) -> List[str]:
    """The lists a colour-only animation recolours: on the GBA it rewrote one palette row, so it
    recoloured whatever its boss drew in that row. Those are the lists of the boss's own animations
    (the ones named like it: palette_boss_3_a goes with boss_3_*, palette_gemerl_hit with gemerl_*)
    loaded at that row."""
    key = names[n][len("palette_"):].split("_")
    key = "_".join(key[:2]) if key[0] == "boss" else key[0]
    out: List[str] = []
    for m in sorted(anims):
        a = anims[m]
        if m == n or "variants" not in a or not names[m].startswith(key + "_"):
            continue
        for v in a["variants"]:
            for c in v:
                if c["op"] == "palette" and c["at"] // 16 == row and c["id"] in list_names:
                    name = list_names[c["id"]]
                    if name not in out:
                        out.append(name)
    return out


BOX_NAMES = {0: "hurtbox", 1: "attack"}  # box 0: where it is hit; box 1: where it hits (Step 3C2)


def put_box(step: dict, hb: dict) -> None:
    """A box on a step: "hurtbox", "attack", or "hitboxes" for the numbered ones (2..15)."""
    if hb["slot"] in BOX_NAMES:
        step[BOX_NAMES[hb["slot"]]] = hb["box"]
    else:
        step.setdefault("hitboxes", {})[str(hb["slot"])] = hb["box"]


def box_step(hb: dict) -> dict:
    step: dict = {}
    put_box(step, hb)
    return step


def flush_hitboxes(out: List[dict], pending: List[dict]) -> None:
    for hb in pending:
        out.append(box_step(hb))


SPRITE_TARGETS = {
    "sprites": extract_sprites,
}
