-- Audio audit capture script for /Applications/mGBA.app (0.10.x), Sonic Advance 3 (baserom_sa3.gba).
--
-- Load once in Tools > Scripting. The script then takes its work from a control file, so no further
-- menu action is needed except starting and stopping the app's own audio recorder around a batch:
--
--   build/audio_audit/emu/control.lua    written by scripts/audio/emu_ctl.py; `return { seq = N, cmd = "...", ... }`
--   build/audio_audit/emu/status.txt     written here when command N has finished
--
-- Commands: probe, keys, shot, savestate, loadstate, peek, poke, call, batch (see handlers below).
-- A batch runs a list of cases (tests/audio/cases.json converted by scripts/audio/make_case_table.py)
-- and writes trace.jsonl, markers.json and screenshots. The app's scripting cannot read audio, so the
-- sound itself comes from Audio/Video > Record A/V, started before the batch command is sent.

local ROOT
do
    local src = debug.getinfo(1, "S").source or ""
    local dir = src:match("^@(.*)/scripts/audio/[^/]*$")
    if not dir and script and script.dir then
        dir = tostring(script.dir):match("^(.*)/scripts/audio/?$")
    end
    ROOT = dir
end
if not ROOT then
    console:error("mgba_capture: cannot find the repository root from the script path")
    return
end
local EMU_DIR = ROOT .. "/build/audio_audit/emu"
local CONTROL = EMU_DIR .. "/control.lua"
local STATUS = EMU_DIR .. "/status.txt"

-- ---------------------------------------------------------------------------------------------
-- ROM identity: refuse anything that is not Sonic Advance 3 (USA).
local GAME_TITLE = "SONIC ADVANC"
local GAME_CODE = "B3SP"
local function rom_ok()
    local t = emu:readRange(0x080000A0, 12)
    local c = emu:readRange(0x080000AC, 4)
    return t == GAME_TITLE and c == GAME_CODE, t, c
end

-- ---------------------------------------------------------------------------------------------
-- Addresses in the original ROM / its RAM.
local ROM_BASE = 0x08000000
local SOUND_INFO_PTR = 0x03007FF0
local IRQ_VECTOR = 0x03007FFC
local MPLAY_TABLE = 0x080EB77C
local STUB_ADDR = 0x0203FF00 -- top of EWRAM; checked to be unused before every use
local STUB_SIZE = 0x100

local function u32(a) return emu:read32(a) end
local function romoff(p)
    if p >= 0x08000000 and p < 0x0A000000 then return p - ROM_BASE end
    if p == 0 then return 0 end
    return -1
end

local players = {}
local function load_players()
    for i = 0, 3 do
        local e = MPLAY_TABLE + i * 12
        players[i] = { info = u32(e), tracks = u32(e + 4), ntracks = emu:read16(e + 8) }
    end
end

local function track_index(p)
    if p == 0 then return -1 end
    for i = 0, 3 do
        local base = players[i].tracks
        if p >= base and p < base + 0x50 * 16 then
            return i * 16 + (p - base) // 0x50
        end
    end
    return -2
end

-- ---------------------------------------------------------------------------------------------
-- Trace. One JSON object per frame; arrays follow the field order in scripts/audio/trace_schema.py.
local sunpack = string.unpack
local concat = table.concat
local hexcache = {}
for i = 0, 255 do hexcache[i] = string.format("%02x", i) end
local function tohex(s)
    local t = {}
    for i = 1, #s do t[i] = hexcache[s:byte(i)] end
    return concat(t)
end

local function trace_line(frame)
    local si = u32(SOUND_INFO_PTR)
    local out = {}
    local n = 0
    local function put(s) n = n + 1; out[n] = s end
    put('{"f":' .. frame)
    if si < 0x02000000 or si >= 0x04000000 then
        put(',"si":null}')
        return concat(out)
    end
    local h = emu:readRange(si, 0x50)
    local ident, dmaC, reverb, maxChans, masterVol, freq, mode, c15, dmaPeriod, maxLines, _, _, _, spv, pcmFreq, divFreq, cgbPtr =
        sunpack("<I4BBBBBBBBBBBBi4i4i4I4", h)
    put(string.format(',"si":[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]', reverb, maxChans, masterVol, freq, mode, c15, dmaPeriod, maxLines,
        spv, pcmFreq, dmaC))
    -- direct sound channels
    put(',"ch":[')
    local raw = emu:readRange(si + 0x50, 64 * 12)
    local first = true
    for i = 0, 11 do
        local o = i * 64 + 1
        local status = raw:byte(o)
        if status ~= 0 then
            local st, ty, rv, lv, at, de, su, re, key, ev, evr, evl, pev, pel, _, _, gt, mk, vel, pri, rp, _, _, _, count, fw, fr, wav, cur, trk =
                sunpack("<BBBBBBBBBBBBBBBBBBBBbBBBI4I4I4I4I4I4", raw, o)
            local pos = -1
            if wav ~= 0 and cur >= wav then pos = cur - wav - 16 end
            if not first then put(",") end
            first = false
            put(string.format("[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", i, st, ty, rv, lv, at, de, su,
                re, key, ev, evr, evl, pev, pel, gt, mk, vel, pri, rp, count, fr, romoff(wav), pos, track_index(trk)))
        end
    end
    put('],"cgb":[')
    first = true
    if cgbPtr >= 0x02000000 and cgbPtr < 0x04000000 then
        raw = emu:readRange(cgbPtr, 64 * 4)
        for i = 0, 3 do
            local o = i * 64 + 1
            local status = raw:byte(o)
            if status ~= 0 then
                local st, ty, rv, lv, at, de, su, re, key, ev, eg, ec, pev, pel, _, _, gt, mk, vel, pri, rp, _, _, _, _, sg, n4, pan, pm, mod, len, sw,
                    fr, wav, _, trk = sunpack("<BBBBBBBBBBBBBBBBBBBBbBBBBBBBBBBBI4I4I4I4", raw, o)
                if not first then put(",") end
                first = false
                put(string.format("[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", i, st, ty, rv,
                    lv, at, de, su, re, key, ev, eg, ec, pev, pel, gt, mk, vel, pri, rp, sg, n4, pan, pm, mod, len, sw, fr, romoff(wav),
                    track_index(trk)))
            end
        end
    end
    put('],"mp":[')
    local tr = {}
    for p = 0, 3 do
        local pi = players[p]
        local m = emu:readRange(pi.info, 0x40)
        local song, status, tcount, prio, cmd, _, clock = sunpack("<I4I4BBBBI4", m)
        local tempoD, tempoU, tempoI, tempoC, fadeOI, fadeOC, fadeOV = sunpack("<I2I2I2I2I2I2I2", m, 29)
        if p > 0 then put(",") end
        put(string.format("[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", romoff(song), status, tcount, prio, cmd, clock, tempoD, tempoU, tempoI,
            tempoC, fadeOI, fadeOC, fadeOV))
        if (status & 0x80000000) == 0 and (status & 0xFFFF) ~= 0 or song ~= 0 then
            local traw = emu:readRange(pi.tracks, 0x50 * pi.ntracks)
            for t = 0, pi.ntracks - 1 do
                local o = t * 0x50 + 1
                local flags = traw:byte(o)
                if (flags & 0x80) ~= 0 then
                    local st, wait, pl, rn, gt, key, vel, rs, keyM, pitM, ks, ksx, tune, pitX, bend, br, vmr, vml, vol, volx, pan, panx, modM, mod,
                        modT, ls, lsc, ld, ldc, pr, ecv, ecl = sunpack("<BBBBBBBBbBbbbBbBBBBBbbbBBBBBBBBB", traw, o)
                    local cmdPtr = sunpack("<I4", traw, o + 0x40)
                    tr[#tr + 1] = string.format(
                        "[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", p, t, st,
                        wait, pl, rn, gt, key, vel, rs, keyM, pitM, ks, ksx, tune, pitX, bend, br, vmr, vml, vol, volx, pan, panx, modM, mod, modT,
                        ls, lsc, ld, ldc, pr, ecv, ecl, romoff(cmdPtr))
                end
            end
        end
    end
    put('],"tr":[' .. concat(tr, ",") .. "]")
    local io = emu.memory and emu.memory.io
    local psg, wave
    if io then
        psg = io:readRange(0x60, 0x2A)
        wave = io:readRange(0x90, 0x10)
    else
        psg = emu:readRange(0x04000060, 0x2A)
        wave = emu:readRange(0x04000090, 0x10)
    end
    put(',"psg":"' .. tohex(psg) .. '","wave":"' .. tohex(wave) .. '"}')
    return concat(out)
end

-- ---------------------------------------------------------------------------------------------
-- Calling a ROM function from a quiet frame, using memory writes only.
-- A small ARM routine is written to unused RAM and the user IRQ vector (0x03007FFC) is pointed at it.
-- On the next interrupt (the VBlank that follows the frame callback) it calls the function(s) with the
-- given arguments, puts the original vector back and continues into the game's own handler.
local function w32(a, v) emu:write32(a, v & 0xFFFFFFFF) end

local stub_saved
local function stub_region_free()
    local s = emu:readRange(STUB_ADDR, STUB_SIZE)
    return s == string.rep("\0", STUB_SIZE)
end

-- calls: list of { addr, r0, r1 } (at most 4)
local function install_calls(calls)
    if stub_saved then return false, "stub busy" end
    if not stub_region_free() then return false, "stub region in use" end
    local orig = u32(IRQ_VECTOR)
    local ncalls = #calls
    local code_words = 1 + ncalls * 5 + 5
    local words = {}
    local pool = {}
    local function emit(w) words[#words + 1] = w end
    local function ldr(reg, value)
        pool[#pool + 1] = value
        local here = #words -- 0-based index of the instruction being emitted
        local off = (code_words + #pool - 1 - here - 2) * 4
        emit(0xE59F0000 | (reg << 12) | off) -- ldr reg, [pc, #off]
    end
    emit(0xE92D500F) -- stmfd sp!, {r0-r3, r12, lr}
    for _, c in ipairs(calls) do
        ldr(0, c[2] or 0)
        ldr(1, c[3] or 0)
        ldr(2, c[1] | 1) -- Thumb entry
        emit(0xE1A0E00F) -- mov lr, pc
        emit(0xE12FFF12) -- bx r2
    end
    ldr(0, IRQ_VECTOR)
    ldr(1, orig)
    emit(0xE5801000) -- str r1, [r0]      (one shot: put the game's handler back)
    emit(0xE8BD500F) -- ldmfd sp!, {r0-r3, r12, lr}
    ldr(15, orig) -- ldr pc, =orig       (continue into the game's handler)
    for _, v in ipairs(pool) do emit(v) end
    if #words * 4 > STUB_SIZE then return false, "stub too large" end
    for i, w in ipairs(words) do w32(STUB_ADDR + (i - 1) * 4, w) end
    stub_saved = { orig = orig, size = #words * 4 }
    w32(IRQ_VECTOR, STUB_ADDR)
    return true
end

-- Called on the frame after install: the routine has run and restored the vector; wipe the routine.
local function finish_calls()
    if not stub_saved then return true end
    local ok = u32(IRQ_VECTOR) == stub_saved.orig
    for i = 0, stub_saved.size - 4, 4 do w32(STUB_ADDR + i, 0) end
    if not ok then w32(IRQ_VECTOR, stub_saved.orig) end
    stub_saved = nil
    return ok
end

-- ---------------------------------------------------------------------------------------------
-- Small helpers
local function write_file(path, text)
    local f, err = io.open(path, "w")
    if not f then
        console:error("mgba_capture: cannot write " .. path .. ": " .. tostring(err))
        return false
    end
    f:write(text)
    f:close()
    return true
end

local function status(seq, state, detail)
    write_file(STATUS, string.format("seq=%d\nstate=%s\n%s\n", seq, state, detail or ""))
end

local function mkdir(path) os.execute('mkdir -p "' .. path .. '"') end

local SS_FLAGS = 31 -- everything except what the app adds itself (screenshot, savedata, cheats, rtc, metadata)

-- ---------------------------------------------------------------------------------------------
-- Step interpreter, shared by single commands and batch cases. Same semantics as the port's
-- HEADLESS_AUDIO_SCRIPT (src/platform/shared/audio/audio_capture.c):
--   { "keys", mask, frames }     hold the keys for that many frames
--   { "wait", frames }           no keys
--   { "call", fn, a0, a1 }       call a sound engine function before the next frame (zero time)
--   { "shot", name }             screenshot (zero time)
--   { "wait_song", player, song_offset, timeout }  wait until that player's song header is the given
--                                ROM offset and it is playing; then continue (fails after timeout)
--   { "wait_stop", player, timeout }                wait until that player is no longer playing
local function new_runner(steps, fn_addr, shot_dir)
    local r = { steps = steps, pc = 1, left = 0, keys = 0, done = false, err = nil, waited = 0, pending_calls = nil }
    function r:tick()
        -- returns the key mask for the coming frame
        if stub_saved then
            if not finish_calls() then self.err = "call routine did not run" end
        end
        local calls = nil
        while not self.done do
            if self.left > 0 then
                self.left = self.left - 1
                break
            end
            local s = self.steps[self.pc]
            if not s then
                self.done = true
                self.keys = 0
                break
            end
            local op = s[1]
            if op == "keys" then
                self.keys = s[2]
                self.left = s[3]
                self.pc = self.pc + 1
            elseif op == "wait" then
                self.keys = 0
                self.left = s[2]
                self.pc = self.pc + 1
            elseif op == "call" then
                local addr = fn_addr[s[2]]
                if not addr then
                    self.err = "unknown function " .. tostring(s[2])
                    self.done = true
                    break
                end
                calls = calls or {}
                calls[#calls + 1] = { addr, s[3] or 0, s[4] or 0 }
                self.pc = self.pc + 1
            elseif op == "shot" then
                if shot_dir then emu:screenshot(shot_dir .. "/" .. s[2] .. ".png") end
                self.pc = self.pc + 1
            elseif op == "wait_song" or op == "wait_stop" then
                local pi = players[s[2]]
                local song = u32(pi.info)
                local st = u32(pi.info + 4)
                local playing = (st & 0x80000000) == 0 and (st & 0xFFFF) ~= 0
                local hit
                local timeout
                if op == "wait_song" then
                    hit = playing and romoff(song) == s[3]
                    timeout = s[4]
                else
                    hit = not playing
                    timeout = s[3]
                end
                if hit then
                    self.waited = 0
                    self.pc = self.pc + 1
                else
                    self.waited = self.waited + 1
                    if self.waited > timeout then
                        self.err = op .. " timed out at step " .. self.pc
                        self.done = true
                    end
                    self.keys = 0
                    break
                end
            else
                self.err = "unknown step " .. tostring(op)
                self.done = true
            end
        end
        if calls then
            local ok, why = install_calls(calls)
            if not ok then self.err = why end
        end
        return self.keys
    end
    return r
end

-- ---------------------------------------------------------------------------------------------
-- Command handling
local job = nil -- current command state
local want_keys = 0
local keys_active = false
-- The app sets the pad state from the host each frame, so a mask set in the frame callback is lost.
-- Keys are applied when the game reads the pad ("keysRead") and, as a fallback, every frame.
local function set_keys(mask)
    want_keys = mask
    keys_active = true
    emu:setKeys(mask)
end
local function release_keys()
    want_keys = 0
    keys_active = false
    emu:setKeys(0)
end
local keys_read_count = 0
local keytest_log
local function on_keys_read()
    keys_read_count = keys_read_count + 1
    if keytest_log then keytest_log() end
    if keys_active then pcall(function() emu:setKeys(want_keys) end) end
end
local last_seq = -1
local frame_no = 0 -- callbacks since the script was loaded

local handlers = {}

function handlers.probe(cmd)
    local lines = {}
    local function dump(name, obj)
        local keys = {}
        local ok = pcall(function()
            for k in pairs(obj) do keys[#keys + 1] = tostring(k) end
        end)
        table.sort(keys)
        lines[#lines + 1] = name .. ": " .. (ok and concat(keys, " ") or "(not iterable)")
    end
    lines[#lines + 1] = "lua=" .. _VERSION
    lines[#lines + 1] = "root=" .. ROOT
    lines[#lines + 1] = "source=" .. tostring(debug.getinfo(1, "S").source)
    local ok, t, c = rom_ok()
    lines[#lines + 1] = string.format("rom_ok=%s title=%q code=%q", tostring(ok), t, c)
    lines[#lines + 1] = "frame=" .. tostring(emu:currentFrame())
    for _, name in ipairs({ "readRegister", "writeRegister", "saveStateFile", "loadStateFile", "saveStateBuffer", "loadStateBuffer",
        "screenshot", "setKeys", "addKeys", "clearKeys", "addKey", "clearKey", "getKeys", "frequency", "frameCycles", "checksum" }) do
        lines[#lines + 1] = name .. "=" .. type(emu[name])
    end
    if emu.memory then dump("emu.memory", emu.memory) end
    if C then dump("C", C) end
    if C and C.SAVESTATE then dump("C.SAVESTATE", C.SAVESTATE) end
    if C and C.GBA_KEY then dump("C.GBA_KEY", C.GBA_KEY) end
    lines[#lines + 1] = "script=" .. type(script) .. " io=" .. type(io) .. " os=" .. type(os)
    lines[#lines + 1] = string.format("soundinfo=%08x irqvec=%08x stub_free=%s", u32(SOUND_INFO_PTR), u32(IRQ_VECTOR), tostring(stub_region_free()))
    for i = 0, 3 do lines[#lines + 1] = string.format("player%d info=%08x tracks=%08x n=%d", i, players[i].info, players[i].tracks, players[i].ntracks) end
    if emu.memory and emu.memory.io then
        lines[#lines + 1] = "io raw 60..89: " .. tohex(emu.memory.io:readRange(0x60, 0x2A))
    end
    lines[#lines + 1] = "bus    60..89: " .. tohex(emu:readRange(0x04000060, 0x2A))
    return true, concat(lines, "\n")
end

-- { cmd="steps", steps={...}, fn_addr={...}, shot_dir="..." }: run steps, then report
function handlers.steps(cmd)
    if cmd.shot_dir then mkdir(cmd.shot_dir) end
    local runner = new_runner(cmd.steps, cmd.fn_addr or {}, cmd.shot_dir)
    job = {
        seq = cmd.seq,
        tick = function()
            local keys = runner:tick()
            set_keys(keys)
            if runner.done and not stub_saved then
                release_keys()
                return true, runner.err and ("error=" .. runner.err) or "ok"
            end
        end,
    }
end

-- diagnostic: which key functions may be called from which callback
function handlers.keytest(cmd)
    local n = 0
    local log = {}
    local function try(name, f)
        local ok, e = pcall(f)
        log[#log + 1] = name .. "=" .. tostring(ok) .. ":" .. tostring(e)
    end
    keytest_log = function()
        try("keysRead.setKeys", function() emu:setKeys(cmd.mask) end)
        keytest_log = nil
    end
    job = {
        seq = cmd.seq,
        tick = function()
            n = n + 1
            if n == 1 then
                try("frame.setKeys", function() emu:setKeys(cmd.mask) end)
                try("frame.addKeys", function() emu:addKeys(cmd.mask) end)
                try("frame.addKey", function() emu:addKey(3) end)
            end
            try("f" .. n .. ".getKeys", function() return string.format("%x io=%04x reads=%d", emu:getKeys(), emu:read16(0x04000130), keys_read_count) end)
            if n >= 6 then
                try("frame.clearKeys", function() emu:clearKeys(cmd.mask) end)
                try("frame.setKeys0", function() emu:setKeys(0) end)
                return true, concat(log, "\n")
            end
        end,
    }
end

function handlers.shot(cmd)
    emu:screenshot(cmd.path)
    return true, "ok"
end

function handlers.savestate(cmd)
    local ok = emu:saveStateFile(cmd.path, cmd.flags or SS_FLAGS)
    return true, "saved=" .. tostring(ok)
end

function handlers.loadstate(cmd)
    local ok = emu:loadStateFile(cmd.path, cmd.flags or SS_FLAGS)
    load_players()
    return true, "loaded=" .. tostring(ok)
end

function handlers.reset(cmd)
    emu:reset()
    return true, "ok"
end

function handlers.peek(cmd)
    return true, "data=" .. tohex(emu:readRange(cmd.addr, cmd.len))
end

function handlers.trace(cmd)
    return true, trace_line(frame_no)
end

-- { cmd="batch", table="/abs/path/batch.lua" }
function handlers.batch(cmd)
    local chunk, err = loadfile(cmd.table)
    if not chunk then return true, "error=" .. tostring(err) end
    local b = chunk()
    local ok, t, c = rom_ok()
    if not ok then return true, string.format("error=wrong ROM (%q %q)", t, c) end
    mkdir(b.out_dir)
    mkdir(b.out_dir .. "/shots")
    -- the per-frame trace is optional (b.trace = true); spectrogram runs only need the markers
    local trace = { write = function() end, flush = function() end, close = function() end }
    if b.trace then
        local terr
        trace, terr = io.open(b.out_dir .. "/trace.jsonl", "w")
        if not trace then return true, "error=" .. tostring(terr) end
    end
    local markers = {}
    local bf = 0 -- batch frame counter
    local phase = "lead"
    local phase_left = b.lead_frames or 120
    local case_i = 0
    local runner = nil
    local case = nil
    local case_start = 0
    local sync_frame = -1
    local errors = {}

    local function load_state(path)
        if not emu:loadStateFile(path, SS_FLAGS) then errors[#errors + 1] = "cannot load state " .. path end
        load_players()
    end
    load_state(b.state)
    set_keys(0)

    local function next_case()
        case_i = case_i + 1
        case = b.cases[case_i]
        if not case then
            phase = "tail"
            phase_left = b.gap_frames or 30
            return
        end
        load_state(case.state or b.state)
        phase = "gap"
        phase_left = b.gap_frames or 30
    end

    job = {
        seq = cmd.seq,
        tick = function()
            bf = bf + 1
            if phase == "lead" then
                -- silence before the sync cue
                phase_left = phase_left - 1
                if phase_left <= 0 then
                    sync_frame = bf
                    local okc, why = install_calls({ { b.fn_addr.m4aSongNumStart, b.sync_song, 0 } })
                    if not okc then errors[#errors + 1] = "sync cue: " .. tostring(why) end
                    phase = "sync"
                    phase_left = b.sync_frames or 90
                end
            elseif phase == "sync" then
                if stub_saved and not finish_calls() then errors[#errors + 1] = "sync cue routine did not run" end
                phase_left = phase_left - 1
                if phase_left <= 0 then next_case() end
            elseif phase == "gap" then
                phase_left = phase_left - 1
                if phase_left <= 0 then
                    phase = "case"
                    case_start = bf
                    runner = new_runner(case.steps, b.fn_addr, b.out_dir .. "/shots")
                    trace:write('{"case":"' .. case.id .. '","start":' .. (bf - sync_frame) .. "}\n")
                end
            end
            if phase == "case" then
                if b.trace then trace:write(trace_line(bf - case_start), "\n") end
                local keys = runner:tick()
                set_keys(keys)
                if runner.done and not stub_saved then
                    markers[#markers + 1] = string.format('{"id":"%s","start":%d,"end":%d,"error":%s}', case.id, case_start - sync_frame,
                        bf - sync_frame, runner.err and ('"' .. runner.err .. '"') or "null")
                    if runner.err then errors[#errors + 1] = case.id .. ": " .. runner.err end
                    set_keys(0)
                    if case_i % 20 == 0 then
                        trace:flush()
                        write_file(STATUS, string.format("seq=%d\nstate=running\ncase=%d/%d\n", cmd.seq, case_i, #b.cases))
                    end
                    next_case()
                end
            elseif phase == "tail" then
                phase_left = phase_left - 1
                if phase_left <= 0 then
                    trace:close()
                    release_keys()
                    write_file(b.out_dir .. "/markers.json",
                        string.format('{"batch":"%s","sync_song":%d,"lead_frames":%d,"frames":%d,"cases":[\n%s\n]}\n', b.batch, b.sync_song,
                            b.lead_frames or 120, bf - sync_frame, concat(markers, ",\n")))
                    return true, string.format("cases=%d\nerrors=%d\n%s", #b.cases, #errors, concat(errors, "\n"))
                end
            end
        end,
    }
end

local function poll()
    local chunk = loadfile(CONTROL)
    if not chunk then return end
    local ok, cmd = pcall(chunk)
    if not ok or type(cmd) ~= "table" or type(cmd.seq) ~= "number" then return end
    if cmd.seq == last_seq then return end
    last_seq = cmd.seq
    local h = handlers[cmd.cmd]
    if not h then
        status(cmd.seq, "done", "error=unknown command " .. tostring(cmd.cmd))
        return
    end
    status(cmd.seq, "running", "")
    local okh, done, detail = pcall(h, cmd)
    if not okh then
        job = nil
        status(cmd.seq, "done", "error=" .. tostring(done))
    elseif done then
        status(cmd.seq, "done", detail)
    end
end

local function on_frame()
    frame_no = frame_no + 1
    if job then
        local ok, done, detail = pcall(job.tick)
        if not ok then
            status(job.seq, "done", "error=" .. tostring(done))
            job = nil
            release_keys()
        elseif done then
            status(job.seq, "done", detail)
            job = nil
        end
    elseif frame_no % 6 == 0 then
        poll()
    end
end

do
    local ok, t, c = rom_ok()
    if not ok then
        console:error(string.format("mgba_capture: this is not Sonic Advance 3 (title %q, code %q); refusing to run", t, c))
        return
    end
    mkdir(EMU_DIR)
    load_players()
    -- ignore a control file left over from an earlier session
    local chunk = loadfile(CONTROL)
    if chunk then
        local okc, cmd = pcall(chunk)
        if okc and type(cmd) == "table" and type(cmd.seq) == "number" then last_seq = cmd.seq end
    end
    -- loading the script again replaces the earlier copy
    if __mgba_capture_ids then
        for _, id in ipairs(__mgba_capture_ids) do pcall(function() callbacks:remove(id) end) end
    end
    __mgba_capture_ids = { callbacks:add("frame", on_frame), callbacks:add("keysRead", on_keys_read) }
    write_file(EMU_DIR .. "/ready.txt", "last_seq=" .. last_seq .. "\n")
    console:log("mgba_capture: ready, control file " .. CONTROL)
end
