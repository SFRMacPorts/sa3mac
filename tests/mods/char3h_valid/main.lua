-- Step 3H valid fixture (char3h.valid):
--   1. Registers custom character "char3h.runner" with all 5 new Step 3H hooks:
--      on_hurt, on_death, on_ring_gain, on_ring_loss, on_stage_clear.
--   2. Emits a >250-character multi-line console message to verify the 199-char limit is removed.
--   3. Passes `--validate-mod tests/mods/char3h_valid` with 0 errors.

local runner = sa3.characters.get("sonic")
runner.number = nil
runner.name = "RUNNER3H"
runner.unlocked = false
runner.select_order = 20

runner.on_hurt = function(p)
    sa3.log("CHAR3H_HOOK_HURT")
end

runner.on_death = function(p)
    sa3.log("CHAR3H_HOOK_DEATH")
end

runner.on_ring_gain = function(p, count, total)
    sa3.log("CHAR3H_HOOK_RING_GAIN:" .. tostring(count) .. ":" .. tostring(total))
end

runner.on_ring_loss = function(p, count)
    sa3.log("CHAR3H_HOOK_RING_LOSS:" .. tostring(count))
end

runner.on_stage_clear = function(p, level, timer, rings)
    sa3.log("CHAR3H_HOOK_STAGE_CLEAR:" .. tostring(level) .. ":" .. tostring(rings))
end

sa3.characters.add("char3h.runner", runner)

local long_msg = "CHAR3H_LONG_MSG_HEAD " .. string.rep("0123456789abcdef", 18) .. "\nline2: CHAR3H_LONG_MSG_TAIL_OK"
sa3.console.info(long_msg)
