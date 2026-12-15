#!/usr/bin/env python3
"""The fixture of check LIMITS (LIMITS_PLAN.md Section 2 item 7). Not shipped content.

    python3 scripts/assets/make_limits_fixture.py [tests/mods]

scripts/run_checks.sh runs this before the check; nothing it writes is committed. It writes, past
every old Kind A cap (64 characters, 256 team-up entries, 128 Lua moves, 160 player sound events,
4,096 colour lists, 1,024 looks, 8,192 added animations, 64 mods, 64 hooks on one event, 256 font
glyphs with 8-bit codes, 32 mod sounds at once, 256 timers, 128 Lua sprites, 8 game sounds by handle,
64 sound events a frame):

    limits_main/      (limits.main) its main.lua adds
                        300 characters, copies of Sonic (sa3.characters.get), limits.c001 .. c300,
                          with a team-up between every two of them: character i has an entry in its
                          interactions for every j < i (44,850 entries), its jump as leader sounding
                          limits.p<j mod 10>;
                        200 Lua moves limits.m001 .. m200, each with its own slot limits_slot<n>
                          and sound event limits_ev<n>; m001 .. m003 drive the run-time part of the
                          check, m200 is bound to limits.c300's attack;
                        5,000 colour lists limits.col00001 .. col05000 and 2,000 looks limits.look00001 .. look02000;
                        10,000 animations limits.a00001 .. a10000, all showing the pictures of
                          limits.pic (sprites/limits/pic/1.png, one indexed 16 x 24 pose);
                        311 sound cues: limits.s001 .. s300 (sounds/tone.wav), limits.p0 .. p9
                          (sounds/pair.wav), limits.short (sounds/short.wav);
                        a font of 301 glyphs (font.png) whose characters are U+0100 .. U+022B and U+8A9E.
                      What it finds is written to its storage (mod_data/limits.main.json).
    limits_hook_01 .. limits_hook_70/  (limits.hook01 .. hook70) each hooks frame_update and tells
                      limits.main that it ran (sa3.import); hook01 and hook02 overwrite 260 colour
                      lists (conflicts past 256); hook70 (index > 64) depends on main + hook01 .. 10
                      (11 dependencies past 8) and tests sa3.storage + sa3.export; limits.main also
                      registers 150 distinct event names (past 128).
                        past other old limits: a look of 12 effects (8), a sheet cut into 1,152
                          pictures (1,024 in one load), a picture name of 27 characters (15), a colour
                          list and an animation whose ids have 202 characters (95).
    limits_ceiling/   (limits.ceiling) adds looks until one is refused (the ceiling 65,535);
    limits_ceiling_anims/ (limits.ceiling_anims) adds animations until one is refused (32,767 in all);
                      each keeps the refusal's message. Two folders: main.lua is one call into the
                      mod, which has 2,000,000 Lua instructions.
"""

import math
import shutil
import struct
import sys
import zlib
from pathlib import Path

HOOK_FOLDERS = 70
EXTRA_DEPS = 10  # limits.hook70 depends on limits.main + limits.hook01..10 (11 > old cap 8)
CONFLICT_COLORS = 260  # limits.hook01 and limits.hook02 both overwrite 260 colour lists (> old cap 256)
EXTRA_EVENTS = 150  # distinct event names registered by limits.main (> old cap 128)
CHARACTERS = 300
MOVES = 200
COLOR_LISTS = 5000
LOOKS = 2000
ANIMATIONS = 10000
SOUNDS = 300
FONT_FIRST = 0x100
FONT_CODES = 300  # U+0100 .. U+022B
FONT_HIGH = 0x8A9E  # a code no 8-bit table can hold
SHEET_COLUMNS, SHEET_ROWS = 64, 18  # a sheet of 4 x 4 cells: 1,152 pictures (the old cap of one load was 1,024)
LONG_PICTURE = "a_picture_name_of_27_chars.png"  # longer than 15 characters
LONG_ID = "limits." + "long_id_" * 24 + "end"  # 202 characters (the old cap was 95)

# The pose's colours (index 1 is its body, index 2 its edge). The check counts pixels of these.
POSE_BODY = (0xF8, 0x20, 0xC8)
POSE_EDGE = (0x40, 0x00, 0x40)
FONT_INK = (0xF8, 0xF8, 0x00)


def png_chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)


def write_indexed_png(path: Path, width, height, palette, alpha, pixel):
    """An indexed PNG: palette is a list of (r, g, b), alpha the tRNS entries, pixel(x, y) the index."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.append(pixel(x, y))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 3, 0, 0, 0))
        + png_chunk(b"PLTE", b"".join(bytes(c) for c in palette))
        + png_chunk(b"tRNS", bytes(alpha))
        + png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + png_chunk(b"IEND", b"")
    )


def write_rgba_png(path: Path, width, height, pixel):
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw += bytes(pixel(x, y))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
        + png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
        + png_chunk(b"IEND", b"")
    )


def write_wav(path: Path, seconds, hz, amp, rate=48000):
    """16-bit mono sine. A whole number of cycles, so it loops without a click."""
    frames = int(round(seconds * rate))
    data = bytearray()
    for n in range(frames):
        data += struct.pack("<h", int(round(amp * 32767 * math.sin(2 * math.pi * hz * n / rate))))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(
        b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE"
        + b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16)
        + b"data" + struct.pack("<I", len(data)) + bytes(data)
    )


def mod_json(mod_id, name, deps=()):
    deps_text = ", ".join('"%s"' % d for d in deps)
    return (
        "{\n"
        f'  "id": "{mod_id}",\n'
        f'  "name": "{name}",\n'
        '  "version": "1.0.0",\n'
        '  "author": "check LIMITS",\n'
        '  "description": "Generated by scripts/assets/make_limits_fixture.py; not shipped.",\n'
        '  "api_version": 2,\n'
        f'  "dependencies": [{deps_text}]\n'
        "}\n"
    )


MAIN_LUA = r"""-- limits.main (generated by scripts/assets/make_limits_fixture.py): content past every old cap,
-- and the run-time part of check LIMITS, driven by the C check entering the moves limits.m001 .. m003.
local CHARACTERS, MOVES, COLOR_LISTS, LOOKS, ANIMATIONS, SOUNDS = @CHARACTERS@, @MOVES@, @COLOR_LISTS@, @LOOKS@, @ANIMATIONS@, @SOUNDS@
local HOOK_FOLDERS = @HOOK_FOLDERS@

local function C(i) return string.format("limits.c%03d", i) end
local function M(i) return string.format("limits.m%03d", i) end
local function A(i) return string.format("limits.a%05d", i) end
local function COL(i) return string.format("limits.col%05d", i) end
local function LOOK(i) return string.format("limits.look%05d", i) end
local function S(i) return string.format("limits.s%03d", i) end

local R = { timers = 0, stops = 0, hooks = {}, frames = 0 }

local function result(key, value) sa3.storage.set(key, value) end

-- Every add in a loop; the first refusal's message is kept, and false is the result. One pcall
-- for the whole loop: main.lua is one call into the mod, which has 2,000,000 Lua instructions.
local function each(kind, n, fn)
    local at = 0
    local ok, err = pcall(function()
        for i = 1, n do
            at = i
            fn(i)
        end
    end)
    if not ok then
        result("err_" .. kind, string.format("%s %d: %s", kind, at, tostring(err)))
    end
    return ok
end

-- ---- sounds ----
result("cues_added", each("cues", SOUNDS, function(i)
    sa3.audio.add(S(i), { file = "sounds/tone.wav", loop = true, max_instances = 1000 })
end) and each("cues", 10, function(i)
    sa3.audio.add("limits.p" .. (i - 1), { file = "sounds/pair.wav" })
end) and each("cues", 1, function()
    sa3.audio.add("limits.short", { file = "sounds/short.wav", loop = true })
end))

-- ---- colour lists and looks ----
result("colors_added", each("colors", COLOR_LISTS, function(i)
    sa3.colors.add(COL(i), { [0] = "#000000", i == COLOR_LISTS and "#10f810" or "#f8f8f8", "#101010" })
end))
result("looks_added", each("looks", LOOKS, function(i)
    sa3.looks.add(LOOK(i), { flash = (i == LOOKS) and "#f81010" or "#1010f8" })
end))

-- ---- animations: every one shows the one pose of limits.pic (sprites/limits/pic/1.png) ----
result("anims_added", each("anims", ANIMATIONS, function(i)
    sa3.animations.add(A(i), { pictures = "limits.pic", frames = { { picture = "1.png", time = 4 } } })
end))

-- ---- past other old limits: a look of 12 effects, a sheet cut into 1,152 pictures, a picture
-- name of 27 characters, ids of 200 characters ----
do
    local effects = {}
    for k = 1, 12 do effects[k] = { lighten = 0.01 } end
    result("many_effects_added", each("looks", 1, function() sa3.looks.add("limits.many_effects", effects) end))
    result("sheet_added", each("anims", 1, function()
        sa3.animations.add("limits.sheet", { pictures = "limits.sheet_src", sheet = "sheet.png", grid = { w = 4, h = 4 }, time = 1 })
    end))
    result("long_picture_added", each("anims", 1, function()
        sa3.animations.add("limits.longpic", { frames = { { picture = "@LONG_PICTURE@", time = 4 } } })
    end))
    result("long_ids_added", each("colors", 1, function()
        sa3.colors.add("@LONG_ID@", { [0] = "#000000", "#ffffff" })
    end) and each("anims", 1, function()
        sa3.animations.add("@LONG_ID@", { pictures = "limits.pic", frames = { { picture = "1.png", time = 4 } } })
    end))
end

-- ---- the run-time part: m001 starts it, m002 checks and ends it, m003 reports ----
local function pick_game_cues(n)
    local out = {}
    for _, id in ipairs(sa3.audio.list()) do
        if string.sub(id, 1, 3) == "se." and #out < n then
            out[#out + 1] = id
        end
    end
    return out
end

local function phase1()
    -- (a sprite of the sheet animation and one of the long-id animation, among the 1,000 below)
    R.drawFont = true
    -- 1,000 sprites: two at the top in a colour list and a look of the fixture's, the rest below
    R.sprites = {}
    R.sprites[1] = sa3.sprites.spawn({ anim = A(1), x = 60, y = 40, world_space = false, colors = COL(COLOR_LISTS) })
    R.sprites[2] = sa3.sprites.spawn({ anim = A(2), x = 180, y = 40, world_space = false, look = LOOK(LOOKS) })
    R.sprites[3] = sa3.sprites.spawn({ anim = "limits.sheet", x = 120, y = 70, world_space = false })
    R.sprites[4] = sa3.sprites.spawn({ anim = "@LONG_ID@", x = 140, y = 70, world_space = false })
    R.sprites[5] = sa3.sprites.spawn({ anim = "limits.longpic", x = 160, y = 70, world_space = false })
    for i = 6, 1000 do
        R.sprites[i] = sa3.sprites.spawn({ anim = A(i), x = 8 + (i % 40) * 6, y = 100 + (i // 40) * 2, world_space = false })
    end
    -- 1,000 timers
    for i = 1, 1000 do
        sa3.after(5, function() R.timers = R.timers + 1 end)
    end
    -- 300 mod sounds at once
    R.sounds = {}
    for i = 1, SOUNDS do
        R.sounds[i] = sa3.audio.play(S(i), { volume = 0.003 })
    end
    -- 20 game sounds held by handle (waiting out a delay, so none takes another's place)
    R.game = {}
    for _, id in ipairs(pick_game_cues(20)) do
        R.game[#R.game + 1] = sa3.audio.play(id, { delay = 5 })
    end
    local all = #R.sounds == SOUNDS
    for i = 1, #R.sounds do all = all and R.sounds[i].playing end
    result("sounds_started", all)
    all = #R.game == 20
    for i = 1, #R.game do all = all and R.game[i].playing end
    result("game_handles_started", all)
    all = true
    for i = 1, 1000 do all = all and R.sprites[i] ~= nil and R.sprites[i].valid end
    result("sprites_spawned", all)
end

local function phase2()
    result("timers_all_fired", R.timers == 1000)
    local all = true
    for i = 1, SOUNDS do all = all and R.sounds[i].playing end
    result("sounds_all_playing", all)
    all = #R.game == 20
    for i = 1, #R.game do all = all and R.game[i].playing and R.game[i].cue ~= nil end
    result("game_handles_all_held", all)
    all = true
    for i = 1, 1000 do all = all and R.sprites[i].valid end
    result("sprites_all_valid", all)
    -- the burst: 300 stops in one frame, each an audio_stop event
    for i = 1, SOUNDS do R.sounds[i]:stop() end
    for i = 1, #R.game do R.game[i]:stop() end
    for i = 1, 1000 do R.sprites[i]:destroy() end
    all = true
    for i = 1, 1000 do all = all and not R.sprites[i].valid end
    result("sprites_all_destroyed", all)
    -- a destroyed sprite's handle is refused, not reused by the next sprite
    local s = sa3.sprites.spawn({ anim = A(3), x = 10, y = 10, world_space = false })
    s:destroy()
    local s2 = sa3.sprites.spawn({ anim = A(4), x = 20, y = 20, world_space = false })
    pcall(function() s.x = 99 end)
    result("sprite_stale_refused", (not s.valid) and s2.valid and s2.x == 20)
    s2:destroy()
    -- a finished sound's handle is refused, not reused by the next sound
    local h = sa3.audio.play("limits.short")
    h:stop()
    local h2 = sa3.audio.play("limits.short")
    pcall(function() h.volume = 0.25 end)
    result("sound_stale_refused", (not h.playing) and h2.playing and h2.volume == 1)
    h2:stop()
    -- a cancelled timer's id cancels nothing later
    local t1 = sa3.after(2, function() R.t1 = true end)
    sa3.cancel(t1)
    sa3.after(2, function() R.t2 = true end)
    sa3.cancel(t1)
    -- underwater colour list and look roundtrip
    local su1 = sa3.sprites.spawn({ anim = A(3), x = 10, y = 10, world_space = false, underwater = COL(COLOR_LISTS) })
    local su2 = sa3.sprites.spawn({ anim = A(4), x = 20, y = 20, world_space = false, underwater = LOOK(LOOKS) })
    result("sprite_underwater_roundtrip", su1.underwater == COL(COLOR_LISTS) and su2.underwater == LOOK(LOOKS))
    su1:destroy()
    su2:destroy()
    -- the verbs and sa3.on after start
    result("late_add_refused", not pcall(sa3.colors.add, "limits.late", { [0] = "#000000", "#ffffff" }))
    local onOk, onErr = pcall(sa3.on, "frame_update", function() end)
    result("late_on_refused", (not onOk) and type(onErr) == "string" and string.find(onErr, "only while mods load", 1, true) ~= nil)
    R.drawFont = false
end

local function phase3()
    result("burst_all_delivered", R.stops == SOUNDS)
    result("burst_count", R.stops)
    result("timer_stale_refused", R.t2 == true and R.t1 == nil)
    local h70 = sa3.import("limits.hook70")
    result("hook70_imported", h70 ~= nil and h70.ping() == 70)
    local ran = 0
    for n = 1, HOOK_FOLDERS do
        if (R.hooks[n] or 0) > 0 then ran = ran + 1 end
    end
    result("hooks_ran", ran)
    result("hooks_all_ran", ran == HOOK_FOLDERS and R.frames > 0)
    result("font_drawn", R.fontDrawn ~= nil and R.fontDrawn > 0)
    sa3.storage.save()
end

-- ---- moves, each with its own slot and sound event (m001 .. m003 run the phases above) ----
local phase = { phase1, phase2, phase3 }
result("moves_added", each("moves", MOVES, function(i)
    local def = {
        slots = { "limits_slot" .. i },
        sound_events = { "limits_ev" .. i },
        on_update = function(p) p:set_state("ground") end,
    }
    if phase[i] ~= nil then
        def.on_enter = phase[i]
    end
    if i == MOVES then
        -- bound to limits.c300's attack: shows its slot and sounds its event, then back to the ground
        local t = 0
        def.on_enter = function(p) t = 0 end
        def.on_update = function(p)
            t = t + 1
            if t == 1 then
                p:play("limits_slot" .. i)
                result("move_sound", p:sound("limits_ev" .. i))
                result("move_entered", p.state == M(i))
            end
            if t >= 30 then
                p:set_state("ground")
            end
        end
    end
    sa3.moves.add(M(i), def)
end))

-- ---- 300 characters, a team-up between every two ----
local ids, entries = {}, {}
for j = 1, CHARACTERS do ids[j] = C(j) end
for k = 0, 9 do entries[k] = { as_leader = { sounds = { jump = "limits.p" .. k } } } end
result("chars_added", each("chars", CHARACTERS, function(i)
    local d = sa3.characters.get("sonic")
    d.number = nil
    d.name = string.format("LIMITS %d", i)
    d.select_order = 100 + i
    local it = { anyone = {} }
    for j = 1, i - 1 do
        it[ids[j]] = entries[j % 10]
    end
    d.interactions = it
    if i == CHARACTERS then
        d.animations.idle = A(ANIMATIONS)
        d.animations["limits_slot" .. MOVES] = A(ANIMATIONS - 1)
        d.abilities.attack_ground = M(MOVES)
        d.sounds["limits_ev" .. MOVES] = "limits.short"
    end
    sa3.characters.add(C(i), d)
end))

-- ---- a font with codes above 255 ----
do
    local chars = {}
    for c = @FONT_FIRST@, @FONT_FIRST@ + @FONT_CODES@ - 1 do
        chars[#chars + 1] = utf8.char(c)
    end
    chars[#chars + 1] = utf8.char(@FONT_HIGH@)
    local ok, err = pcall(function()
        R.font = sa3.ui.load_font("font.png", { cell_w = 8, cell_h = 8, chars = table.concat(chars) })
    end)
    if not ok then
        result("err_font", tostring(err))
    end
    local f = R.font
    local high, last, first = utf8.char(@FONT_HIGH@), utf8.char(@FONT_FIRST@ + @FONT_CODES@ - 1), utf8.char(@FONT_FIRST@)
    result("font_loaded", f ~= nil)
    result("font_has_high", f ~= nil and f:has(high) and f:has(last) and f:has(first) and not f:has(utf8.char(0x4E00)))
    -- every glyph is 6 pixels wide: a code above 255 is one glyph, not three bytes
    local w1 = (f ~= nil) and sa3.ui.text_width(high, f) or 0
    result("font_width", w1 >= 6 and w1 <= 8 and sa3.ui.text_width(high .. last, f) == 2 * w1)
end

-- ---- the 70 hook folders, and this folder's own hook on the same event ----
sa3.export({ hit = function(n) R.hooks[n] = (R.hooks[n] or 0) + 1 end })
sa3.on("frame_update", function() R.frames = R.frames + 1 end)
sa3.on("audio_stop", function(e)
    if e.cue ~= nil and string.match(e.cue, "^limits%.s%d+$") ~= nil then
        R.stops = R.stops + 1
    end
end)
sa3.on("hud_render", function(hud)
    if R.font ~= nil and R.drawFont then
        R.fontDrawn = hud:draw_text(4, 4, utf8.char(@FONT_HIGH@, @FONT_FIRST@), { font = R.font })
    end
end)
result("events_added", each("events", @EXTRA_EVENTS@, function(i)
    sa3.on("limits_ev_" .. i, function() end)
end))

result("loaded", true)
sa3.storage.save()
"""

HOOK_LUA = r"""-- limits.hook@N@ (generated by scripts/assets/make_limits_fixture.py): one of 70 folders hooking frame_update.
local main = sa3.import("limits.main")
sa3.on("frame_update", function() main.hit(@N@) end)
@EXTRA@"""

HOOK_CONFLICT_LUA = """for i = 1, @CONFLICT_COLORS@ do
    sa3.colors.overwrite(string.format("limits.col%05d", i), { [1] = "@CONFLICT_COLOR@" })
end
"""

HOOK70_LUA = """sa3.export({ ping = function() return 70 end })
sa3.storage.set("hook70_ran", true)
sa3.storage.set("hook70_import_ok", type(main) == "table" and type(main.hit) == "function")
sa3.storage.set("hook70_readback", sa3.storage.get("hook70_ran") == true)
sa3.storage.save()
"""

CEILING_LUA = r"""-- limits.ceiling (generated by scripts/assets/make_limits_fixture.py): adds looks until one is refused
-- (the ceiling 65,535), and keeps the refusal's message.
local fmt, add, effect = string.format, sa3.looks.add, { lighten = 0.5 }
local function fill(kind, most, addOne)
    local n = 0
    local ok, err = pcall(function()
        for i = 1, most do
            addOne(i)
            n = i
        end
    end)
    sa3.storage.set(kind .. "_added", n)
    sa3.storage.set(kind .. "_err", ok and "" or tostring(err))
end

fill("looks", 70000, function(i) add(fmt("limits_ceiling.l%05d", i), effect) end)
sa3.storage.save()
"""

CEILING_ANIMS_LUA = r"""-- limits.ceiling_anims (generated by scripts/assets/make_limits_fixture.py): adds animations until one
-- is refused (32,767 in all, the game's included). A folder of its own: main.lua is one call into the
-- mod, which has 2,000,000 Lua instructions.
local fmt, add, n = string.format, sa3.animations.add, 0
local def = { pictures = "limits_ceiling_anims.pic", frames = { { picture = "1.png", time = 4 } } }
local ok, err = pcall(function()
    for i = 1, 40000 do
        add(fmt("limits_ceiling_anims.a%05d", i), def)
        n = i
    end
end)
sa3.storage.set("anims_added", n)
sa3.storage.set("anims_err", ok and "" or tostring(err))
sa3.storage.save()
"""


def fill(template, values):
    for k, v in values.items():
        template = template.replace("@" + k + "@", str(v))
    return template


def pose_png(path: Path):
    palette = [(0, 0, 0), POSE_BODY, POSE_EDGE]
    alpha = [0, 255, 255]
    write_indexed_png(path, 16, 24, palette, alpha, lambda x, y: 2 if x in (0, 15) or y in (0, 23) else 1)


def sheet_png(path: Path):
    """Every 4 x 4 cell has a pixel in the middle, so each one is a picture of its own."""
    palette = [(0, 0, 0), POSE_BODY] + [(0, 0, 0)] * 14
    alpha = [0] + [255] * 15
    write_indexed_png(path, SHEET_COLUMNS * 4, SHEET_ROWS * 4, palette, alpha, lambda x, y: 1 if (x % 4, y % 4) in ((1, 1), (2, 2)) else 0)


def font_png(path: Path):
    cells = FONT_CODES + 1
    cols = 16
    rows = (cells + cols - 1) // cols

    def pixel(x, y):
        cell = (y // 8) * cols + (x // 8)
        cx, cy = x % 8, y % 8
        if cell < cells and cx < 6 and 1 <= cy < 7:  # every glyph 6 wide
            return FONT_INK + (255,)
        return (0, 0, 0, 0)

    write_rgba_png(path, cols * 8, rows * 8, pixel)


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "tests/mods")
    for old in root.glob("limits_*"):
        shutil.rmtree(old)

    values = dict(CHARACTERS=CHARACTERS, MOVES=MOVES, COLOR_LISTS=COLOR_LISTS, LOOKS=LOOKS, ANIMATIONS=ANIMATIONS, SOUNDS=SOUNDS,
                  HOOK_FOLDERS=HOOK_FOLDERS, EXTRA_EVENTS=EXTRA_EVENTS, FONT_FIRST=FONT_FIRST, FONT_CODES=FONT_CODES, FONT_HIGH=FONT_HIGH,
                  LONG_PICTURE=LONG_PICTURE, LONG_ID=LONG_ID)

    main_dir = root / "limits_main"
    main_dir.mkdir(parents=True)
    (main_dir / "mod.json").write_text(mod_json("limits.main", "LIMITS main"))
    (main_dir / "main.lua").write_text(fill(MAIN_LUA, values))
    pose_png(main_dir / "sprites" / "limits" / "pic" / "1.png")
    pose_png(main_dir / "sprites" / "limits" / "longpic" / LONG_PICTURE)
    (main_dir / "sprites" / "limits" / "sheet_src.lua").write_text('return { frames = { { picture = "1.png", time = 4 } } }\n')
    pose_png(main_dir / "sprites" / "limits" / "sheet_src" / "1.png")
    sheet_png(main_dir / "sprites" / "limits" / "sheet_src" / "sheet.png")
    font_png(main_dir / "font.png")
    write_wav(main_dir / "sounds" / "tone.wav", 0.5, 480.0, 0.5)
    write_wav(main_dir / "sounds" / "pair.wav", 0.25, 600.0, 0.5)
    write_wav(main_dir / "sounds" / "short.wav", 0.1, 800.0, 0.5)

    for n in range(1, HOOK_FOLDERS + 1):
        d = root / ("limits_hook_%02d" % n)
        d.mkdir(parents=True)
        deps = ["limits.main"]
        extra = ""
        if n == 1:
            extra = fill(HOOK_CONFLICT_LUA, {"CONFLICT_COLORS": CONFLICT_COLORS, "CONFLICT_COLOR": "#f8f8f0"})
        elif n == 2:
            extra = fill(HOOK_CONFLICT_LUA, {"CONFLICT_COLORS": CONFLICT_COLORS, "CONFLICT_COLOR": "#f0f0f8"})
        elif n == HOOK_FOLDERS:
            deps += ["limits.hook%02d" % k for k in range(1, EXTRA_DEPS + 1)]
            extra = HOOK70_LUA
        (d / "mod.json").write_text(mod_json("limits.hook%02d" % n, "LIMITS hook %d" % n, deps))
        (d / "main.lua").write_text(fill(HOOK_LUA, {"N": n, "EXTRA": extra}))

    ceiling = root / "limits_ceiling"
    ceiling.mkdir(parents=True)
    (ceiling / "mod.json").write_text(mod_json("limits.ceiling", "LIMITS ceiling"))
    (ceiling / "main.lua").write_text(CEILING_LUA)

    ceiling = root / "limits_ceiling_anims"
    ceiling.mkdir(parents=True)
    (ceiling / "mod.json").write_text(mod_json("limits.ceiling_anims", "LIMITS ceiling animations"))
    (ceiling / "main.lua").write_text(CEILING_ANIMS_LUA)
    (ceiling / "sprites" / "limits_ceiling_anims").mkdir(parents=True, exist_ok=True)
    (ceiling / "sprites" / "limits_ceiling_anims" / "pic.lua").write_text('return { frames = { { picture = "1.png", time = 4 } } }\n')
    pose_png(ceiling / "sprites" / "limits_ceiling_anims" / "pic" / "1.png")

    print(f"limits fixture written to {root}/limits_main, limits_hook_01 .. {HOOK_FOLDERS:02d}, limits_ceiling, limits_ceiling_anims")


if __name__ == "__main__":
    main()
