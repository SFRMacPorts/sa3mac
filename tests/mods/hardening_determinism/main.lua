-- Phase 7 Hardening Fixture: Determinism check on sa3.rng, simulation hooks, and mod content hash.
local fails = {}

local function expect(ok, what)
    if not ok then
        fails[#fails + 1] = what
        print("[hardening_determinism] FAIL: " .. what)
    end
end

-- 1. Verify math.random is deterministic (or unavailable) and wall-clock APIs are absent.
expect(_G.os == nil, "os clock unavailable for deterministic simulation")

-- 2. Verify sa3.rng produces identical sequences when seeded identically (when sa3.rng is installed).
local rng_digest = 0
if type(sa3.rng) == "table" and type(sa3.rng.next) == "function" then
    local seq_a, seq_b = {}, {}
    if type(sa3.rng.seed) == "function" then
        sa3.rng.seed(0x12345678)
    end
    for i = 1, 32 do
        seq_a[i] = sa3.rng.next()
    end
    if type(sa3.rng.seed) == "function" then
        sa3.rng.seed(0x12345678)
        for i = 1, 32 do
            seq_b[i] = sa3.rng.next()
        end
        for i = 1, 32 do
            expect(seq_a[i] == seq_b[i], "sa3.rng reproducible at index " .. tostring(i))
        end
    end
    for i = 1, 32 do
        rng_digest = (rng_digest * 31 + (tonumber(seq_a[i]) or 0)) % 2147483647
    end
end

-- 3. Verify deterministic mod content hash (when sa3.mods.get(id).hash is wired).
local mod_hash = ""
if type(sa3.mods) == "table" and type(sa3.mods.get) == "function" then
    local info = sa3.mods.get("hardening.determinism")
    if info ~= nil and info.hash ~= nil then
        mod_hash = tostring(info.hash)
        expect(#mod_hash == 64 and mod_hash:match("^[0-9a-f]+$") ~= nil,
               "sa3.mods.get().hash must be 64 lowercase hex chars, got: " .. mod_hash)
    end
end

-- 4. Track deterministic per-frame simulation accumulator.
local sim_frames = 0
local sim_acc = 17
sa3.on("frame_update", function()
    sim_frames = sim_frames + 1
    sim_acc = (sim_acc * 1103515245 + 12345) % 2147483648
end)

-- 5. Verify simulation guard inside audio_play (presentation cannot mutate game state).
local audio_guard_checked = false
sa3.on("audio_play", function()
    if not audio_guard_checked then
        audio_guard_checked = true
        local ok = pcall(function()
            if type(sa3.stage) == "table" and type(sa3.stage.warp) == "function" then
                sa3.stage.warp(0)
            end
        end)
        expect(not ok, "audio_play handler must not be allowed to mutate game state")
    end
end)

sa3.on("hardening_determinism_report", function()
    sa3.storage.set("fails", table.concat(fails, "; "))
    sa3.storage.set("rng_digest", rng_digest)
    sa3.storage.set("sim_frames", sim_frames)
    sa3.storage.set("sim_acc", sim_acc)
    sa3.storage.set("mod_hash", mod_hash)
    sa3.storage.save()
end)
