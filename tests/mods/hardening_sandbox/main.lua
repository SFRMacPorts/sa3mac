-- Phase 7 Hardening Fixture: Hostile-mod sandbox escape & error containment tests.
local fails = {}

local function expect(ok, what)
    if not ok then
        fails[#fails + 1] = what
        print("[hardening_sandbox] FAIL: " .. what)
    end
end

local function raises(fn, needle)
    local ok, err = pcall(fn)
    return (not ok) and (needle == nil or tostring(err):find(needle, 1, true) ~= nil)
end

-- 1. Dangerous standard libraries and file loaders must not exist in the sandbox.
expect(_G.io == nil, "io library must be nil")
expect(_G.os == nil, "os library must be nil")
expect(_G.debug == nil, "debug library must be nil")
expect(_G.package == nil, "package library must be nil")
expect(_G.dofile == nil, "dofile must be nil")
expect(_G.loadfile == nil, "loadfile must be nil")
expect(_G.collectgarbage == nil, "collectgarbage must be nil")

-- 2. Path traversal via require() must be refused.
expect(raises(function() require("../escape") end), "require('../escape') must raise")
expect(raises(function() require("..\\escape") end), "require('..\\\\escape') must raise")
expect(raises(function() require("/etc/passwd") end), "require('/etc/passwd') must raise")
expect(raises(function() require("sub/../../outside") end), "require('sub/../../outside') must raise")

-- 3. Binary bytecode loading must be refused (text-only Lua or nil load).
if type(_G.load) == "function" then
    local fn, err = _G.load("\27Lua\84\0\25\147\13\10\26\10", "evil", "b")
    expect(fn == nil and err ~= nil, "binary bytecode load() must be refused")
end

-- 4. User settings (audio buses) must be strictly read-only (W12) and metatables locked.
expect(raises(function() sa3.audio.bus("sfx").volume = 0.0 end, "player's settings"),
       "writing sfx bus volume must raise (W12)")
expect(raises(function() sa3.audio.bus("music").muted = true end, "player's settings"),
       "writing music bus mute must raise (W12)")
expect(raises(function() sa3.audio.master.volume = 0.0 end, "player's settings"),
       "writing master bus volume must raise (W12)")
expect(getmetatable(sa3.audio.master) == false or getmetatable(sa3.audio.master) == nil,
       "audio bus metatable must be locked")

-- 5. Hostile error inside an event hook must be contained (never crash the engine)
--    and must not break subsequent sibling hooks.
local sibling_ran = 0
local hostile_ran = 0
sa3.on("frame_update", function()
    hostile_ran = hostile_ran + 1
    error("intentional hostile hook error")
end)
sa3.on("frame_update", function()
    sibling_ran = sibling_ran + 1
end)

sa3.on("hardening_sandbox_report", function()
    expect(hostile_ran >= 1, "hostile hook was invoked")
    expect(sibling_ran >= 1, "sibling hook still ran after hostile hook errored")
    sa3.storage.set("fails", table.concat(fails, "; "))
    sa3.storage.set("hostile_ran", hostile_ran)
    sa3.storage.set("sibling_ran", sibling_ran)
    sa3.storage.save()
end)
