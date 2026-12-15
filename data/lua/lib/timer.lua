-- Deterministic frame-based timer and cooldown helpers.
-- All timer state is stored in plain serializable Lua tables (safe for self.persist & rollback).

local M = {}

-- Create a frame timer that fires after `duration` frames.
-- If `loop` is true, automatically resets after firing.
function M.new(duration, loop)
    return {
        duration = math.max(1, math.floor(duration or 1)),
        elapsed = 0,
        loop = loop and true or false,
        done = false,
    }
end

-- Advance timer by 1 frame (or `dt` frames). Returns true on the frame it fires.
function M.step(tm, dt)
    dt = dt or 1
    if tm.done and not tm.loop then
        return false
    end
    tm.elapsed = tm.elapsed + dt
    if tm.elapsed >= tm.duration then
        if tm.loop then
            tm.elapsed = tm.elapsed - tm.duration
            return true
        else
            tm.elapsed = tm.duration
            tm.done = true
            return true
        end
    end
    return false
end

function M.reset(tm, new_duration)
    if new_duration ~= nil then
        tm.duration = math.max(1, math.floor(new_duration))
    end
    tm.elapsed = 0
    tm.done = false
    return tm
end

function M.remaining(tm)
    local r = tm.duration - tm.elapsed
    return r > 0 and r or 0
end

function M.progress(tm)
    if tm.duration <= 0 then return 1.0 end
    local p = tm.elapsed / tm.duration
    if p < 0.0 then return 0.0 end
    if p > 1.0 then return 1.0 end
    return p
end

function M.is_done(tm)
    return tm.done == true
end

return M
