#!/bin/bash
# Runs every headless check against a game binary (default ./sa3.sdl) and reports pass / fail.
# With a sanitizer build (sa3_asan.sdl) any AddressSanitizer or UndefinedBehaviorSanitizer
# report that is not in tests/ubsan.supp fails the check.
#
#   scripts/run_checks.sh [binary] [CHECK ...]     e.g. scripts/run_checks.sh ./sa3_asan.sdl LUA CHARS
#
# Each check runs in its own isolated temp working directory under build/checks/<binary>/work/
# with --portable-save, so sa3.sav, settings.json, mods_order.json, mod_data/, and mods/zz_*
# fixtures never collide across parallel checks and the repository root's user files stay untouched.
# ./vanilla/ is ensured once up front and symlinked into isolated work dirs (except SOUNDFILES,
# which gets its own copy so its --reextract test exercises full re-extraction in isolation).
set -u
cd "$(dirname "$0")/.."
ROOT="$PWD"
BIN="${1:-./sa3.sdl}"
[ $# -gt 0 ] && shift
[ -x "$BIN" ] || { echo "run_checks: $BIN not built"; exit 2; }
BIN_ABS="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"
REQ_CHECKS="$*"

# name:extra environment (using absolute paths so checks work from isolated work dirs)
ALL_CHECKS=(
    "ASSETS:"
    "MODS:"
    "SAVE:"
    "LUA:"
    "VERBS:HEADLESS_AUDIO_TONES=$ROOT/build/audio_test_tones"
    "API:"
    "SPRITES:"
    "PICTURES:"
    "CHARS:"
    "CHARS3C:"
    "CHARLOOKS:"
    "CHARBOXES:"
    "CHARMOVES:"
    "TEAMUPS:"
    "CHARSEL:"
    "PRESENTATION:"
    "CHAR3G:"
    "CHAR3H:"
    "LIMITS:"
    "RINGS:"
    "INPUT:"
    "BOSSES:"
    "SPECIAL:"
    "VIDEO:HEADLESS_FRAMES=240"
    "ZOOM:HEADLESS_FRAMES=240"
    "FIXES:HEADLESS_FRAMES=18000"
    "RENDER:HEADLESS_FRAMES=240"
    "AUDIOAPI:HEADLESS_AUDIO_TONES=$ROOT/build/audio_test_tones"
    "AUDIOSFX:HEADLESS_AUDIO_TONES=$ROOT/build/audio_test_tones"
    "SOUNDFILES:HEADLESS_AUDIO_TONES=$ROOT/build/audio_test_tones"
    "AUDIOSTREAM:HEADLESS_AUDIO_TONES=$ROOT/build/audio_stream"
    "R8:HEADLESS_AUDIO_TONES=$ROOT/build/audio_r8"
    "AUDIO:SA3_AUDIO_FEATURES=$ROOT/tests/audio/features.txt"
    "AUDIOOUT:"
    "AUDIOTHREAD:SDL_AUDIODRIVER=dummy"
    "PALFILES:SA3_ASSETS_DIR=$ROOT/build/palette_test"
    "SPRITEFILES:SA3_ASSETS_DIR=$ROOT/build/sprite_test"
    "TILEMAPFILES:SA3_ASSETS_DIR=$ROOT/build/tilemap_test"
    "STAGEFILES:SA3_ASSETS_DIR=$ROOT/build/stagefiles_test"
    "MISCFILES:SA3_ASSETS_DIR=$ROOT/build/miscfiles_test"
    "TABLEFILES:SA3_ASSETS_DIR=$ROOT/build/tablefiles_test"
    "TOUR:"
)

TIMEOUT="${CHECK_TIMEOUT:-1200}"
JOBS="${CHECK_JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
case "$JOBS" in
    ''|*[!0-9]*) JOBS=4 ;;
esac
[ "$JOBS" -lt 1 ] && JOBS=1

LOG_DIR="build/checks/$(basename "$BIN")"
KEEP="$LOG_DIR/.user_files"
USER_FILES=(sa3.sav sa3.modsave.json saves settings.json mods_order.json mod_data)
rm -rf "$LOG_DIR"
mkdir -p "$KEEP" "$LOG_DIR/work"

# Snapshot user files once so isolated work dirs start from the same state without mutating $ROOT.
for f in "${USER_FILES[@]}"; do
    [ -e "./$f" ] && cp -Rp "./$f" "$KEEP/$f"
done

SDL3_LINK=""
CHILD_PIDS=()
cleanup() {
    if [ ${#CHILD_PIDS[@]} -gt 0 ]; then
        kill "${CHILD_PIDS[@]}" 2>/dev/null || true
    fi
    [ -n "${SDL3_LINK:-}" ] && rm -f "$SDL3_LINK"
    rm -rf "$LOG_DIR/work" "$LOG_DIR/.jobs.fifo" "$LOG_DIR"/*.rc
}
trap cleanup EXIT
trap 'exit 130' INT TERM

export ASAN_OPTIONS="detect_leaks=0:abort_on_error=0:exitcode=99"
# Homebrew's SDL2 is a shim that loads SDL3 relative to itself. AddressSanitizer intercepts that
# load, the relative lookup fails and the shim shows an error dialog. It also looks next to the
# executable, so for a sanitizer binary put a link to SDL3 there for the duration of the run.
if [[ "$BIN_ABS" == *_asan* || "$BIN_ABS" == *_tsan* ]]; then
    SDL_LIB_DIR="$(sdl2-config --libs | sed -n 's/^-L\([^ ]*\).*/\1/p')"
    SDL3_LINK="$(dirname "$BIN_ABS")/libSDL3.dylib"
    if [ -e "$SDL3_LINK" ] || [ ! -e "$SDL_LIB_DIR/libSDL3.dylib" ]; then
        SDL3_LINK=""
    else
        ln -s "$SDL_LIB_DIR/libSDL3.dylib" "$SDL3_LINK"
    fi
fi

# prepare_workdir <work_dir> <vanilla_mode: link|copy> <copy_user: yes|no>
prepare_workdir() {
    local wdir="$1" vmode="$2" copy_user="$3"
    rm -rf "$wdir"
    mkdir -p "$wdir"
    ln -s "$ROOT/tests" "$wdir/tests"
    ln -s "$ROOT/data" "$wdir/data"
    [ -d "$ROOT/extracted" ] && ln -s "$ROOT/extracted" "$wdir/extracted"
    [ -e "$ROOT/baserom_sa3.gba" ] && ln -s "$ROOT/baserom_sa3.gba" "$wdir/baserom_sa3.gba"
    if [ "$vmode" = "copy" ]; then
        cp -cR "$ROOT/vanilla" "$wdir/vanilla" 2>/dev/null || cp -R "$ROOT/vanilla" "$wdir/vanilla"
    else
        ln -s "$ROOT/vanilla" "$wdir/vanilla"
    fi
    if [ "$copy_user" = "yes" ]; then
        local f
        for f in "${USER_FILES[@]}"; do
            if [ -e "$ROOT/$KEEP/$f" ]; then
                cp -cRp "$ROOT/$KEEP/$f" "$wdir/$f" 2>/dev/null || cp -Rp "$ROOT/$KEEP/$f" "$wdir/$f"
            fi
        done
    fi
}

# Do not start the suite with a binary that cannot even start (it would hang once per check).
# Running this once up front with vanilla -> $ROOT/vanilla also ensures ./vanilla/ is extracted
# and synced with data/lua/ before parallel checks start.
mkdir -p "$ROOT/vanilla"
prepare_workdir "$ROOT/$LOG_DIR/work/startup" link no
if ! (cd "$ROOT/$LOG_DIR/work/startup" && perl -e 'alarm shift; exec @ARGV' 300 env HEADLESS=true HEADLESS_FRAMES=2 \
    "$BIN_ABS" --portable-save) >"$LOG_DIR/startup.log" 2>&1; then
    echo "run_checks: $BIN does not start; see $LOG_DIR/startup.log"
    head -20 "$LOG_DIR/startup.log"
    exit 2
fi
rm -rf "$ROOT/$LOG_DIR/work/startup"

export UBSAN_OPTIONS="print_stacktrace=1:suppressions=$ROOT/tests/ubsan.supp"

want_check() {
    [ -z "$REQ_CHECKS" ] || [[ " $REQ_CHECKS " == *" $1 "* ]]
}

# Build selected check list in canonical ALL_CHECKS order.
SELECTED_ENTRIES=()
HAS_TOUR=0
for entry in "${ALL_CHECKS[@]}"; do
    name="${entry%%:*}"
    if want_check "$name"; then
        SELECTED_ENTRIES+=("$entry")
        [ "$name" = "TOUR" ] && HAS_TOUR=1
    fi
done

# Generate test fixtures needed by the selected checks (in parallel).
FIX_PIDS=()
FIX_MSGS=()
FIX_LOGS=()

# AUDIOAPI, AUDIOSFX, VERBS and SOUNDFILES play test tones in every supported format. They are made
# here, at test time (sine tones and deliberately broken files; the .ogg through ffmpeg), and are never committed.
if want_check AUDIOAPI || want_check AUDIOSFX || want_check VERBS || want_check SOUNDFILES; then
    (
        rm -rf build/audio_test_tones
        python3 scripts/audio/gen_test_tones.py build/audio_test_tones
    ) >"$LOG_DIR/tones.log" 2>&1 &
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the test tones for AUDIOAPI / AUDIOSFX")
    FIX_LOGS+=("$LOG_DIR/tones.log")
fi

# PALFILES runs the game on edited copies of some of its palette files (and a fixture mod that
# replaces others), to show that the files are the palettes the game uses.
if want_check PALFILES; then
    python3 scripts/assets/make_palette_test_dir.py build/palette_test >"$LOG_DIR/palette_test.log" 2>&1 &
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the palette files for PALFILES")
    FIX_LOGS+=("$LOG_DIR/palette_test.log")
fi

# SPRITEFILES runs the game on edited copies of some of its sprite and animation files (and a
# fixture mod that replaces some of the same files by path).
if want_check SPRITEFILES; then
    python3 scripts/assets/make_sprite_test_dir.py build/sprite_test >"$LOG_DIR/sprite_test.log" 2>&1 &
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the sprite files for SPRITEFILES")
    FIX_LOGS+=("$LOG_DIR/sprite_test.log")
fi

# TILEMAPFILES runs the game on edited copies of a stage BG whole-picture PNG, a stage FG tileset
# PNG + .pal, a menu tilemap PNG + .pal, and a fixture mod exercising sa3.assets.list/get/replace.
if want_check TILEMAPFILES; then
    python3 - build/tilemap_test >"$LOG_DIR/tilemap_test.log" 2>&1 <<'PY' &
import json, os, re, shutil, struct, sys, zlib
from pathlib import Path

out = Path(sys.argv[1])
src = Path("vanilla")
shutil.rmtree(out, ignore_errors=True)

def read_png(path: Path):
    data = path.read_bytes()
    pos, idat, plte, trns = 8, b"", b"", b""
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos : pos + 8])
        body = data[pos + 8 : pos + 8 + length]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert ctype == 3 and interlace == 0 and depth == 8, f"{path}: expected 8-bit indexed PNG"
        elif kind == b"PLTE":
            plte = body
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    rows, prev, i = [], bytearray(w), 0
    for _ in range(h):
        ftype, line = raw[i], bytearray(raw[i + 1 : i + 1 + w])
        i += 1 + w
        for x in range(w):
            a = line[x - 1] if x >= 1 else 0
            b = prev[x]
            c = prev[x - 1] if x >= 1 else 0
            if ftype == 1:
                line[x] = (line[x] + a) & 0xFF
            elif ftype == 2:
                line[x] = (line[x] + b) & 0xFF
            elif ftype == 3:
                line[x] = (line[x] + (a + b) // 2) & 0xFF
            elif ftype == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        prev = line
        rows.append(bytearray(line))
    return w, h, plte, trns, rows

def write_png(path: Path, rows, plte: bytes, trns: bytes = b"\x00"):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(r) for r in rows)
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    path.parent.mkdir(parents=True, exist_ok=True)
    parts = [
        b"\x89PNG\r\n\x1a\n",
        chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)),
        chunk(b"PLTE", plte),
    ]
    if trns:
        parts.append(chunk(b"tRNS", trns))
    parts.append(chunk(b"IDAT", zlib.compress(raw, 6)))
    parts.append(chunk(b"IEND", b""))
    path.write_bytes(b"".join(parts))

def read_pal(path: Path):
    lines = path.read_bytes().decode("ascii").replace("\r\n", "\n").split("\n")
    n = int(lines[2])
    return [tuple(int(v) for v in line.split()) for line in lines[3 : 3 + n]]

def write_pal(path: Path, colors):
    lines = ["JASC-PAL", "0100", str(len(colors))] + [f"{r} {g} {b}" for r, g, b in colors]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))

# (a) Stage BG whole-picture PNG (zone_1_act_1_bg0 -> solid magenta 0x7C1F at palette index 241)
# (b) Stage FG tileset PNG + palette (zone_1_act_1_fg -> rows 0..14 green 0x03E0, row 15 magenta 0x7C1F)
# Note: Zone 1 Act 1 BG0 inherits gBgPalette from zone_1_act_1_fg (BACKGROUND_DISABLE_PALETTE_UPDATE),
# so row 15 (241..255) holds magenta for the edited BG0 picture while rows 0..14 hold green for FG tiles.
bg_idx = 241
fg_pal = read_pal(src / "stages/zone_1_act_1_fg/palette.pal")
for i in range(1, min(240, len(fg_pal))):
    fg_pal[i] = (0, 255, 0)
for i in range(241, len(fg_pal)):
    fg_pal[i] = (255, 0, 255)
write_pal(out / "stages/zone_1_act_1_fg/palette.pal", fg_pal)
bg_pal = read_pal(src / "backgrounds/zone_1_act_1_bg0/palette.pal")
if bg_idx < len(bg_pal):
    bg_pal[bg_idx] = (255, 0, 255)
write_pal(out / "backgrounds/zone_1_act_1_bg0/palette.pal", bg_pal)
w, h, plte, trns, rows = read_png(src / "backgrounds/zone_1_act_1_bg0/layer.png")
filled_bg = [bytearray([bg_idx] * w) for _ in range(h)]
write_png(out / "backgrounds/zone_1_act_1_bg0/layer.png", filled_bg, plte, trns)

w, h, plte, trns, rows = read_png(src / "stages/zone_1_act_1_fg/tiles.png")
for r in rows:
    for x in range(len(r)):
        if r[x] != 0:
            row_nibble = (r[x] & 0xF0)
            if row_nibble == 0xF0:
                row_nibble = 0x00
            r[x] = row_nibble | 1
write_png(out / "stages/zone_1_act_1_fg/tiles.png", rows, plte, trns)

# (c) Menu tilemap PNG + palette (unknown_358 on Options -> solid cyan 0x7FE0)
menu_pal = read_pal(src / "tilemaps/unknown_358/palette.pal")
for i in range(1, len(menu_pal)):
    menu_pal[i] = (0, 255, 255)
write_pal(out / "tilemaps/unknown_358/palette.pal", menu_pal)
w, h, plte, trns, rows = read_png(src / "tilemaps/unknown_358/tiles.png")
for r in rows:
    for x in range(len(r)):
        if r[x] != 0:
            r[x] = (r[x] & 0xF0) | 1
write_png(out / "tilemaps/unknown_358/tiles.png", rows, plte, trns)

# (d) Fixture mod for sa3.assets.list / get / replace round-trip
mod_dir = out / "mod"
mod_dir.mkdir(parents=True, exist_ok=True)
(mod_dir / "mod.json").write_text(json.dumps({
    "id": "tilemaptest.files",
    "name": "Tilemap Files Test",
    "version": "1.0.0",
    "author": "test",
}, indent=2) + "\n")
shutil.copy(out / "backgrounds/zone_1_act_1_bg0/layer.png", mod_dir / "bg_override.png")
(mod_dir / "main.lua").write_text("""
sa3.assets.replace("backgrounds/zone_1_act_1_bg0/layer.png", "bg_override.png")

local wrote = false
sa3.on("frame_update", function()
    if wrote then return end
    wrote = true
    local bgs = sa3.assets.list("backgrounds/") or {}
    local stages = sa3.assets.list("stages/") or {}
    local tms = sa3.assets.list("tilemaps/") or {}
    local bg = sa3.assets.get("backgrounds/zone_1_act_1_bg0/layer.png") or {}
    local st = sa3.assets.get("stages/zone_1_act_1_fg/tiles.png") or {}
    local mt = sa3.assets.get("tilemaps/unknown_358/tiles.png") or {}
    local ok, err = pcall(sa3.assets.replace, "backgrounds/zone_1_act_1_bg0/layer.png", "bg_override.png")
    sa3.storage.set("bg_list_count", #bgs)
    sa3.storage.set("stage_list_count", #stages)
    sa3.storage.set("tm_list_count", #tms)
    sa3.storage.set("bg_kind", bg.kind or "")
    sa3.storage.set("bg_width", bg.width or 0)
    sa3.storage.set("bg_height", bg.height or 0)
    sa3.storage.set("bg_mod", bg.mod or "")
    sa3.storage.set("stage_tiles_kind", st.kind or "")
    sa3.storage.set("stage_tiles_size", st.size or 0)
    sa3.storage.set("menu_tiles_kind", mt.kind or "")
    sa3.storage.set("late_replace_ok", ok and true or false)
    sa3.storage.set("late_replace_err", tostring(err or ""))
    sa3.storage.save()
end)
""")
print(f"edited tilemap files in {out}")
PY
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the tilemap files for TILEMAPFILES")
    FIX_LOGS+=("$LOG_DIR/tilemap_test.log")
fi

# STAGEFILES runs the game on edited copies of stages/zone_1_act_1_fg/entities.tmj (ring at Sonic's
# shifted spawn) and stages/contents.lua (Zone 1 Act 1 respawn X shifted 144 -> 176), plus a fixture
# mod exercising sa3.assets.list / get / replace.
if want_check STAGEFILES; then
    python3 - build/stagefiles_test >"$LOG_DIR/stagefiles_test.log" 2>&1 <<'PY' &
import json, re, shutil, sys
from pathlib import Path

out = Path(sys.argv[1])
src = Path("vanilla")
shutil.rmtree(out, ignore_errors=True)

# (a) Edit stages/contents.lua: shift Zone 1 Act 1 respawn X from 144 to 176
contents_src = (src / "stages/contents.lua").read_text()
edited_contents, n_sub = re.subn(
    r'(\{\s*144\s*,\s*369\s*\})',
    '{ 176, 369 }',
    contents_src,
    count=1,
)
assert n_sub == 1, "Could not find Zone 1 Act 1 respawn { 144, 369 } in vanilla/stages/contents.lua"
(out / "stages").mkdir(parents=True, exist_ok=True)
(out / "stages/contents.lua").write_text(edited_contents)

# (b) Edit stages/zone_1_act_1_fg/entities.tmj: add a ring at (176, 360) right on Sonic's spawn
ent_path = src / "stages/zone_1_act_1_fg/entities.tmj"
ent = json.loads(ent_path.read_text())
max_id = 0
rings_layer = None
for layer in ent.get("layers", []):
    for obj in layer.get("objects", []):
        if obj.get("id", 0) > max_id:
            max_id = obj["id"]
    if layer.get("name") == "rings":
        rings_layer = layer
assert rings_layer is not None, "rings layer missing in vanilla/stages/zone_1_act_1_fg/entities.tmj"
rings_layer["objects"].append({"id": max_id + 1, "type": "ring", "x": 176, "y": 360})
(out / "stages/zone_1_act_1_fg").mkdir(parents=True, exist_ok=True)
(out / "stages/zone_1_act_1_fg/entities.tmj").write_text(json.dumps(ent))

# (c) Fixture mod for sa3.assets.list / get / replace round-trip
mod_dir = out / "mod"
mod_dir.mkdir(parents=True, exist_ok=True)
(mod_dir / "mod.json").write_text(json.dumps({
    "id": "stagefiles.test",
    "name": "Stage Files Test",
    "version": "1.0.0",
    "author": "test",
}, indent=2) + "\n")
shutil.copy(out / "stages/zone_1_act_1_fg/entities.tmj", mod_dir / "entities_override.tmj")
(mod_dir / "main.lua").write_text("""
sa3.assets.replace("stages/zone_1_act_1_fg/entities.tmj", "entities_override.tmj")

local wrote = false
sa3.on("frame_update", function()
    if wrote then return end
    wrote = true
    local list = sa3.assets.list("stages/") or {}
    local has_ent, has_cnt = false, false
    for _, p in ipairs(list) do
        if p == "stages/zone_1_act_1_fg/entities.tmj" then has_ent = true end
        if p == "stages/contents.lua" then has_cnt = true end
    end
    local ent = sa3.assets.get("stages/zone_1_act_1_fg/entities.tmj") or {}
    local cnt = sa3.assets.get("stages/contents.lua") or {}
    local ok, err = pcall(sa3.assets.replace, "stages/zone_1_act_1_fg/entities.tmj", "entities_override.tmj")
    sa3.storage.set("has_entities_in_list", has_ent)
    sa3.storage.set("has_contents_in_list", has_cnt)
    sa3.storage.set("ent_kind", ent.kind or "")
    sa3.storage.set("ent_mod", ent.mod or "")
    sa3.storage.set("ent_rings", ent.rings or 0)
    sa3.storage.set("cnt_kind", cnt.kind or "")
    sa3.storage.set("cnt_levels", cnt.levels or 0)
    sa3.storage.set("late_replace_ok", ok and true or false)
    sa3.storage.set("late_replace_err", tostring(err or ""))
    sa3.storage.save()
end)
""")
print(f"edited stage files in {out}")
PY
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the stage files for STAGEFILES")
    FIX_LOGS+=("$LOG_DIR/stagefiles_test.log")
fi

# MISCFILES runs the game on edited copies of demos/demo_0.lua, special_stage/hud.lua,
# misc/char_select_pal_0.pal, and misc/player_tile_info.lua, plus a fixture mod exercising
# sa3.assets.list / get / replace and clean reset.
if want_check MISCFILES; then
    python3 - build/miscfiles_test >"$LOG_DIR/miscfiles_test.log" 2>&1 <<'PY' &
import json, re, shutil, sys
from pathlib import Path

out = Path(sys.argv[1])
src = Path("vanilla")
shutil.rmtree(out, ignore_errors=True)

# (a) demos/demo_0.lua: mutate first frame to 0x5A3C (23100)
demo_txt = (src / "demos/demo_0.lua").read_text()
demo_edit, n = re.subn(r'(frames\s*=\s*\{\s*)(?:0x[0-9A-Fa-f]+|\d+)', r'\g<1>23100', demo_txt, count=1)
assert n == 1, "Could not patch first frame in vanilla/demos/demo_0.lua"
(out / "demos").mkdir(parents=True, exist_ok=True)
(out / "demos/demo_0.lua").write_text(demo_edit)

# (b) special_stage/hud.lua: mutate offsets_x[1] to 1234
hud_txt = (src / "special_stage/hud.lua").read_text()
hud_edit, n = re.subn(r'(offsets_x\s*=\s*\{\s*)-?\d+', r'\g<1>1234', hud_txt, count=1)
assert n == 1, "Could not patch offsets_x[1] in vanilla/special_stage/hud.lua"
(out / "special_stage").mkdir(parents=True, exist_ok=True)
(out / "special_stage/hud.lua").write_text(hud_edit)

# (c) misc/char_select_pal_0.pal: set colour 1 to magenta (255 0 255 -> 0x7C1F)
pal_lines = (src / "misc/char_select_pal_0.pal").read_text().splitlines()
pal_lines[4] = "255 0 255"
(out / "misc").mkdir(parents=True, exist_ok=True)
(out / "misc/char_select_pal_0.pal").write_text("\r\n".join(pal_lines) + "\r\n")

# (d) misc/player_tile_info.lua: mutate shields[1][1] to 777
pti_txt = (src / "misc/player_tile_info.lua").read_text()
pti_edit, n = re.subn(r'(shields\s*=\s*\{\s*\{\s*)\d+', r'\g<1>777', pti_txt, count=1)
assert n == 1, "Could not patch shields[1][1] in vanilla/misc/player_tile_info.lua"
(out / "misc/player_tile_info.lua").write_text(pti_edit)

# (e) Fixture mod exercising sa3.assets.list / get / replace
mod_dir = out / "mod"
mod_dir.mkdir(parents=True, exist_ok=True)
(mod_dir / "mod.json").write_text(json.dumps({
    "id": "miscfiles.test",
    "name": "Misc Files Test",
    "version": "1.0.0",
    "author": "test",
}, indent=2) + "\n")
cyan_lines = list(pal_lines)
cyan_lines[4] = "0 255 255"
(mod_dir / "pal_override.pal").write_text("\r\n".join(cyan_lines) + "\r\n")
(mod_dir / "main.lua").write_text("""
sa3.assets.replace("misc/char_select_pal_0.pal", "pal_override.pal")

local wrote = false
sa3.on("frame_update", function()
    if wrote then return end
    wrote = true
    local demos = sa3.assets.list("demos/") or {}
    local ss = sa3.assets.list("special_stage/") or {}
    local misc = sa3.assets.list("misc/") or {}
    local d0 = sa3.assets.get("demos/demo_0.lua") or {}
    local z1 = sa3.assets.get("special_stage/zone_1.lua") or {}
    local p0 = sa3.assets.get("misc/char_select_pal_0.pal") or {}
    local ok, err = pcall(sa3.assets.replace, "misc/char_select_pal_0.pal", "pal_override.pal")
    sa3.storage.set("demo_list_count", #demos)
    sa3.storage.set("ss_list_count", #ss)
    sa3.storage.set("misc_list_count", #misc)
    sa3.storage.set("demo_kind", d0.kind or "")
    sa3.storage.set("demo_frames", d0.frames or 0)
    sa3.storage.set("course_kind", z1.kind or "")
    sa3.storage.set("course_objects", z1.objects or 0)
    sa3.storage.set("pal_kind", p0.kind or "")
    sa3.storage.set("pal_mod", p0.mod or "")
    sa3.storage.set("late_replace_ok", ok and true or false)
    sa3.storage.set("late_replace_err", tostring(err or ""))
    sa3.storage.save()
end)
""")
print(f"edited misc files in {out}")
PY
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the misc files for MISCFILES")
    FIX_LOGS+=("$LOG_DIR/miscfiles_test.log")
fi

# TABLEFILES runs the game on edited copies of tables/stage_misc.lua, tables/menus.lua,
# tables/credits.lua, and tables/notifications/en.lua, plus a fixture mod overriding
# tables/sound_test_and_ta.lua and exercising sa3.assets.list / get / replace and clean reset.
if want_check TABLEFILES; then
    python3 - build/tablefiles_test >"$LOG_DIR/tablefiles_test.log" 2>&1 <<'PY' &
import json, re, shutil, sys
from pathlib import Path

out = Path(sys.argv[1])
src = Path("vanilla")
shutil.rmtree(out, ignore_errors=True)
(out / "tables/notifications").mkdir(parents=True, exist_ok=True)

# (a) tables/stage_misc.lua: mutate kGameMedalTimeThresholds[1] -> 77
sm_txt = (src / "tables/stage_misc.lua").read_text()
sm_edit, n = re.subn(r'(kGameMedalTimeThresholds\s*=\s*\{\s*)(?:0x[0-9A-Fa-f]+|\d+)', r'\g<1>77', sm_txt, count=1)
assert n == 1, "Could not patch kGameMedalTimeThresholds[1] in vanilla/tables/stage_misc.lua"
(out / "tables/stage_misc.lua").write_text(sm_edit)

# (b) tables/menus.lua: mutate kLinkLobbySelectStageText -> "EDITED STAGE"
mn_txt = (src / "tables/menus.lua").read_text()
mn_edit, n = re.subn(r'(kLinkLobbySelectStageText\s*=\s*)"[^"]*"', r'\g<1>"EDITED STAGE"', mn_txt, count=1)
assert n == 1, "Could not patch kLinkLobbySelectStageText in vanilla/tables/menus.lua"
(out / "tables/menus.lua").write_text(mn_edit)

# (c) tables/credits.lua: mutate first entry text -> "TEST CREDITS"
cr_txt = (src / "tables/credits.lua").read_text()
cr_edit, n = re.subn(r'(text\s*=\s*)"[^"]*"', r'\g<1>"TEST CREDITS"', cr_txt, count=1)
assert n == 1, "Could not patch first credits entry in vanilla/tables/credits.lua"
(out / "tables/credits.lua").write_text(cr_edit)

# (d) tables/notifications/en.lua: mutate strings[4] (C index 3 = NTXT_03_EN) -> "ZZZ"
en_txt = (src / "tables/notifications/en.lua").read_text()
# Replace the 4th string literal inside strings = { ... }
en_edit, n = re.subn(r'(\[4\]\s*=\s*)"(?:\\.|[^"\\])*"', r'\g<1>"ZZZ"', en_txt, count=1)
if n == 0:
    # Positional array form: match the 4th quoted string after `strings = {`
    m = re.search(r'strings\s*=\s*\{', en_txt)
    assert m, "strings table not found in vanilla/tables/notifications/en.lua"
    matches = list(re.finditer(r'"(?:\\.|[^"\\])*"', en_txt[m.end():]))
    assert len(matches) >= 4, "fewer than 4 strings in vanilla/tables/notifications/en.lua"
    s0 = m.end() + matches[3].start()
    s1 = m.end() + matches[3].end()
    en_edit = en_txt[:s0] + '"ZZZ"' + en_txt[s1:]
(out / "tables/notifications/en.lua").write_text(en_edit)

# (e) Fixture mod overriding tables/sound_test_and_ta.lua (kSoundTestTrackTitles[1].text -> "MOD SONG")
mod_dir = out / "mod"
mod_dir.mkdir(parents=True, exist_ok=True)
(mod_dir / "mod.json").write_text(json.dumps({
    "id": "tablefiles.test",
    "name": "Table Files Test",
    "version": "1.0.0",
    "author": "test",
}, indent=2) + "\n")
st_txt = (src / "tables/sound_test_and_ta.lua").read_text()
st_edit, n = re.subn(r'(text\s*=\s*)"(?:\\.|[^"\\])*"', r'\g<1>"MOD SONG"', st_txt, count=1)
assert n == 1, "Could not patch first song name in vanilla/tables/sound_test_and_ta.lua"
(mod_dir / "sound_test_override.lua").write_text(st_edit)
(mod_dir / "main.lua").write_text("""
sa3.assets.replace("tables/sound_test_and_ta.lua", "sound_test_override.lua")

local wrote = false
sa3.on("frame_update", function()
    if wrote then return end
    wrote = true
    local list = sa3.assets.list("tables/") or {}
    local st = sa3.assets.get("tables/sound_test_and_ta.lua") or {}
    local cr = sa3.assets.get("tables/credits.lua") or {}
    local nf = sa3.assets.get("tables/notifications/font.lua") or {}
    local ns = sa3.assets.get("tables/notifications/en.lua") or {}
    local ok, err = pcall(sa3.assets.replace, "tables/sound_test_and_ta.lua", "sound_test_override.lua")
    sa3.storage.set("tables_list_count", #list)
    sa3.storage.set("st_kind", st.kind or "")
    sa3.storage.set("st_mod", st.mod or "")
    sa3.storage.set("cr_kind", cr.kind or "")
    sa3.storage.set("nf_kind", nf.kind or "")
    sa3.storage.set("ns_kind", ns.kind or "")
    sa3.storage.set("late_replace_ok", ok and true or false)
    sa3.storage.set("late_replace_err", tostring(err or ""))
    sa3.storage.save()
end)
""")
print(f"edited table files in {out}")
PY
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the table files for TABLEFILES")
    FIX_LOGS+=("$LOG_DIR/tablefiles_test.log")
fi

# AUDIOSTREAM plays streamed music: its fixture mod as a .zip with generated tones and noise.
if want_check AUDIOSTREAM; then
    python3 - build/audio_stream >"$LOG_DIR/stream_test.log" 2>&1 <<'PY' &
import math, os, shutil, struct, subprocess, sys, zipfile
out = sys.argv[1]
shutil.rmtree(out, ignore_errors=True)
mod = os.path.join(out, "mod")
os.makedirs(mod)
p = lambda name: os.path.join(mod, name)
def sine(freq, rate, seconds, amp=0.5):
    return [amp * math.sin(2.0 * math.pi * freq * n / rate) for n in range(int(round(rate * seconds)))]
def wav16(path, samples, rate, channels):
    data = b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * 32767.0))))) * channels for s in samples)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * channels * 2, channels * 2, 16))
        f.write(b"data" + struct.pack("<I", len(data)) + data)
def ogg(path, samples, rate):
    src = path + ".src.wav"
    wav16(src, samples, rate, 2)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-c:a", "vorbis", "-strict", "-2", "-b:a", "160k", path], check=True)
    os.remove(src)
ogg(p("stage.ogg"), sine(440, 44100, 1.0) + sine(660, 44100, 2.2), 44100)
wav16(p("none.wav"), sine(550, 48000, 2.0), 48000, 1)
wav16(p("slow.wav"), sine(330, 48000, 2.0), 48000, 1)
wav16(p("fast.wav"), sine(990, 48000, 1.0), 48000, 1)
wav16(p("jingle.wav"), sine(880, 48000, 0.6), 48000, 1)
wav16(p("one_up.wav"), sine(880, 48000, 1.0), 48000, 1)
ogg(p("late.ogg"), sine(770, 44100, 1.2), 44100)
seed, noise = 12345, []
for _ in range(24000):
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    value = ((seed >> 8) % 16001 - 8000) / 32767.0
    noise.append(value if value != 0.0 else 1.0 / 32767.0)
wav16(p("loop.wav"), noise, 48000, 1)
shutil.copy(p("loop.wav"), os.path.join(out, "loop.wav"))
chirp = [0.5 * math.sin(2.0 * math.pi * (300.0 * t + 900.0 * t * t)) for t in (n / 48000.0 for n in range(28800))]
ogg(p("loop.ogg"), chirp, 48000)
for name in ("tone.aif", "tone.mp3"):
    with open(p(name), "wb") as f:
        f.write(b"not a stream")
for name in ("mod.json", "main.lua"):
    shutil.copy(os.path.join("tests/mods/audio_stream", name), p(name))
with zipfile.ZipFile(os.path.join(out, "zz_audiostream.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    for name in sorted(os.listdir(mod)):
        z.write(p(name), name)
PY
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the sounds for AUDIOSTREAM")
    FIX_LOGS+=("$LOG_DIR/stream_test.log")
fi

# LIMITS loads content past every old cap of the engine's lists (LIMITS_PLAN.md Section 2 item 7): its
# fixture folders tests/mods/limits_* are written here, at test time, and are never committed or shipped.
if want_check LIMITS; then
    python3 scripts/assets/make_limits_fixture.py tests/mods >"$LOG_DIR/limits_fixture.log" 2>&1 &
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the fixture for LIMITS")
    FIX_LOGS+=("$LOG_DIR/limits_fixture.log")
fi

# R8 plays per-character and per-pair sounds: its fixture mod with a generated tone for every sound
# entry, installed as a folder and again as a .zip.
if want_check R8; then
    python3 scripts/audio/gen_r8_test.py build/audio_r8 >"$LOG_DIR/r8_test.log" 2>&1 &
    FIX_PIDS+=("$!")
    FIX_MSGS+=("could not make the tones for R8")
    FIX_LOGS+=("$LOG_DIR/r8_test.log")
fi

if [ ${#FIX_PIDS[@]} -gt 0 ]; then
    CHILD_PIDS=("${FIX_PIDS[@]}")
    for ((i = 0; i < ${#FIX_PIDS[@]}; i++)); do
        if ! wait "${FIX_PIDS[$i]}"; then
            echo "run_checks: ${FIX_MSGS[$i]}; see ${FIX_LOGS[$i]}"
            head -20 "${FIX_LOGS[$i]}"
        fi
    done
    CHILD_PIDS=()
fi

run_one_check() {
    local name="$1" extra="$2"
    local log="$ROOT/$LOG_DIR/$name.log"
    local rcfile="$ROOT/$LOG_DIR/$name.rc"
    local wdir="$ROOT/$LOG_DIR/work/$name"
    local code=0

    if [ "$name" = "TOUR" ]; then
        # the frame tour runs twice in folders of its own and compares with tests/frame_tour/reference.txt
        scripts/frame_tour.sh check "$BIN_ABS" >"$log" 2>&1
        code=$?
    elif [ "$name" = "CHARLOOKS" ]; then
        # the check in the game (its frames in $LOG_DIR/charlooks_frames, for looking at), then the frame
        # tour with the five characters loaded from a mod's folder (case g: the same as the reference)
        rm -rf "$ROOT/$LOG_DIR/charlooks_frames"
        prepare_workdir "$wdir" link yes
        (cd "$wdir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TEST_CHARLOOKS=1 \
            HEADLESS_DUMP_DIR="$ROOT/$LOG_DIR/charlooks_frames" "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$wdir"
        if [ $code -eq 0 ]; then
            scripts/frame_tour.sh parity "$BIN_ABS" >>"$log" 2>&1
            code=$?
        fi
    elif [ "$name" = "CHARMOVES" ]; then
        # CHARACTER_LUA_PLAN.md Step 3C4 item 7. (a) the recorded runs (HEADLESS_TEST_CHARMOVES in sdl2.c):
        # played in an empty folder of its own (no save, settings or mods of the user's) and compared byte
        # for byte with tests/charmoves/*.txt; what was played is kept in $LOG_DIR/charmoves. With
        # HEADLESS_CHARMOVES_RECORD=1 in the environment the references are written instead (rerecording).
        local cm_home="$ROOT/$LOG_DIR/charmoves_home"
        rm -rf "$cm_home" "$ROOT/$LOG_DIR/charmoves"
        prepare_workdir "$cm_home" link no
        (cd "$cm_home" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TEST_CHARMOVES=1 \
            HEADLESS_CHARMOVES_REF="$ROOT/tests/charmoves" HEADLESS_CHARMOVES_OUT="$ROOT/$LOG_DIR/charmoves" \
            "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$cm_home"
    elif [ "$name" = "CHARBOXES" ]; then
        # the check in the game with the box view on (its frames in $LOG_DIR/charboxes_frames, for
        # looking at), then the frame tour (case a: vanilla is byte-identical). When TOUR is also
        # running in this invocation, skip the duplicate frame_tour.sh check run.
        rm -rf "$ROOT/$LOG_DIR/charboxes_frames"
        prepare_workdir "$wdir" link yes
        (cd "$wdir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TEST_CHARBOXES=1 \
            HEADLESS_SHOW_BOXES=1 HEADLESS_DUMP_DIR="$ROOT/$LOG_DIR/charboxes_frames" \
            "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$wdir"
        if [ $code -eq 0 ]; then
            if [ "$HAS_TOUR" -eq 1 ]; then
                echo "[CHARBOXES] vanilla frame tour (case a) covered by TOUR check in this run" >>"$log"
            else
                scripts/frame_tour.sh check "$BIN_ABS" >>"$log" 2>&1
                code=$?
            fi
        fi
    elif [ "$name" = "LIMITS" ]; then
        # capture limits_idle.png and limits_sprites.png for visual inspection (plan/RULES.md 0.5)
        rm -rf "$ROOT/$LOG_DIR/limits_frames"
        prepare_workdir "$wdir" link yes
        (cd "$wdir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TEST_LIMITS=1 \
            HEADLESS_DUMP_DIR="$ROOT/$LOG_DIR/limits_frames" "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$wdir"
    elif [ "$name" = "SOUNDFILES" ]; then
        # SOUNDFILES deletes a vanilla cue and calls CExtractor_EnsureVanilla(TRUE) to test --reextract.
        # Give it its own copy of vanilla/ so it never mutates $ROOT/vanilla while parallel checks run.
        prepare_workdir "$wdir" copy yes
        (cd "$wdir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TEST_SOUNDFILES=1 \
            $extra "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$wdir"
    else
        local testvar
        if [ "$name" = "RENDER" ]; then
            testvar="HEADLESS_RENDER=true"
        else
            testvar="HEADLESS_TEST_$name=1"
        fi
        prepare_workdir "$wdir" link yes
        (cd "$wdir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true $testvar $extra \
            "$BIN_ABS" --portable-save) >"$log" 2>&1
        code=$?
        rm -rf "$wdir"
    fi

    echo "$code" >"$rcfile"
}

# Schedule heavier checks first to minimize tail latency, while still reporting in ALL_CHECKS order.
HEAVY_LIST=" TOUR AUDIOTHREAD SOUNDFILES CHARLOOKS CHARBOXES CHARMOVES LIMITS AUDIO AUDIOOUT R8 "
RUN_ORDER=()
if [ ${#SELECTED_ENTRIES[@]} -gt 0 ]; then
    for entry in "${SELECTED_ENTRIES[@]}"; do
        name="${entry%%:*}"
        if [[ "$HEAVY_LIST" == *" $name "* ]]; then
            RUN_ORDER+=("$entry")
        fi
    done
    for entry in "${SELECTED_ENTRIES[@]}"; do
        name="${entry%%:*}"
        if [[ "$HEAVY_LIST" != *" $name "* ]]; then
            RUN_ORDER+=("$entry")
        fi
    done
fi

# Execute checks (in parallel when JOBS > 1 and multiple checks are selected).
if [ ${#RUN_ORDER[@]} -le 1 ] || [ "$JOBS" -le 1 ]; then
    if [ ${#RUN_ORDER[@]} -gt 0 ]; then
        for entry in "${RUN_ORDER[@]}"; do
            run_one_check "${entry%%:*}" "${entry#*:}"
        done
    fi
else
    FIFO="$LOG_DIR/.jobs.fifo"
    rm -f "$FIFO"
    mkfifo "$FIFO"
    exec 3<>"$FIFO"
    rm -f "$FIFO"
    for ((i = 0; i < JOBS; i++)); do
        printf '\n' >&3
    done

    CHILD_PIDS=()
    for entry in "${RUN_ORDER[@]}"; do
        read -r <&3
        (
            trap 'printf "\n" >&3' EXIT
            run_one_check "${entry%%:*}" "${entry#*:}"
        ) &
        CHILD_PIDS+=("$!")
    done

    if [ ${#CHILD_PIDS[@]} -gt 0 ]; then
        for pid in "${CHILD_PIDS[@]}"; do
            wait "$pid" || true
        done
        CHILD_PIDS=()
    fi
    exec 3>&-
fi

# Report results in deterministic ALL_CHECKS order.
failed=0
if [ ${#SELECTED_ENTRIES[@]} -gt 0 ]; then
    for entry in "${SELECTED_ENTRIES[@]}"; do
        name="${entry%%:*}"
        log="$LOG_DIR/$name.log"
        rcfile="$LOG_DIR/$name.rc"
        code=1
        [ -f "$rcfile" ] && code="$(cat "$rcfile")"
        reports=$(grep -c -E "runtime error:|ERROR: AddressSanitizer|WARNING: ThreadSanitizer" "$log" || true)
        verdict=$(grep -E "PASS|FAIL" "$log" | tail -1 | cut -c1-110)
        if [ "$code" -ne 0 ] || [ "$reports" -ne 0 ] || grep -q "FAIL" "$log"; then
            failed=$((failed + 1))
            printf 'FAIL  %-8s exit=%d sanitizer_reports=%d  %s\n' "$name" "$code" "$reports" "$verdict"
        else
            printf 'ok    %-8s %s\n' "$name" "$verdict"
        fi
    done
fi

if [ $failed -ne 0 ]; then
    echo "$failed check(s) failed; logs in $LOG_DIR/"
    exit 1
fi
echo "all checks passed ($BIN)"
