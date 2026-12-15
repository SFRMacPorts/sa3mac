-- Deterministic frame-based easing and tweening helpers.
-- Tween state is a plain serializable Lua table (safe for self.persist & rollback).

local M = {}

local PI = math.pi
local HALF_PI = math.pi * 0.5

-- Easing functions: t in [0, 1] -> eased progress.
M.ease = {}

function M.ease.linear(t) return t end
function M.ease.in_quad(t) return t * t end
function M.ease.out_quad(t) return 1.0 - (1.0 - t) * (1.0 - t) end
function M.ease.in_out_quad(t)
    if t < 0.5 then return 2.0 * t * t end
    local u = -2.0 * t + 2.0
    return 1.0 - (u * u) * 0.5
end

function M.ease.in_cubic(t) return t * t * t end
function M.ease.out_cubic(t)
    local u = 1.0 - t
    return 1.0 - u * u * u
end
function M.ease.in_out_cubic(t)
    if t < 0.5 then return 4.0 * t * t * t end
    local u = -2.0 * t + 2.0
    return 1.0 - (u * u * u) * 0.5
end

function M.ease.in_sine(t) return 1.0 - math.cos(t * HALF_PI) end
function M.ease.out_sine(t) return math.sin(t * HALF_PI) end
function M.ease.in_out_sine(t) return -(math.cos(PI * t) - 1.0) * 0.5 end

function M.ease.out_bounce(t)
    local n1 = 7.5625
    local d1 = 2.75
    if t < 1.0 / d1 then
        return n1 * t * t
    elseif t < 2.0 / d1 then
        t = t - 1.5 / d1
        return n1 * t * t + 0.75
    elseif t < 2.5 / d1 then
        t = t - 2.25 / d1
        return n1 * t * t + 0.9375
    else
        t = t - 2.625 / d1
        return n1 * t * t + 0.984375
    end
end

function M.ease.in_out_back(t)
    local c1 = 1.70158
    local c2 = c1 * 1.525
    if t < 0.5 then
        local u = 2.0 * t
        return (u * u * ((c2 + 1.0) * u - c2)) * 0.5
    else
        local u = 2.0 * t - 2.0
        return (u * u * ((c2 + 1.0) * u + c2) + 2.0) * 0.5
    end
end

-- Create a plain-table tween state (ease_name is a string key in M.ease).
function M.new(from, to, duration_frames, ease_name)
    return {
        from = from,
        to = to,
        duration = math.max(1, math.floor(duration_frames or 1)),
        elapsed = 0,
        ease = ease_name or "linear",
        done = false,
    }
end

function M.value(tw)
    local t = tw.elapsed / tw.duration
    if t < 0.0 then t = 0.0 elseif t > 1.0 then t = 1.0 end
    local fn = M.ease[tw.ease] or M.ease.linear
    return tw.from + (tw.to - tw.from) * fn(t)
end

-- Advance by `dt` frames (default 1). Returns current value, done_bool.
function M.step(tw, dt)
    dt = dt or 1
    if not tw.done then
        tw.elapsed = tw.elapsed + dt
        if tw.elapsed >= tw.duration then
            tw.elapsed = tw.duration
            tw.done = true
        end
    end
    return M.value(tw), tw.done
end

function M.reset(tw, from, to, duration_frames, ease_name)
    if from ~= nil then tw.from = from end
    if to ~= nil then tw.to = to end
    if duration_frames ~= nil then tw.duration = math.max(1, math.floor(duration_frames)) end
    if ease_name ~= nil then tw.ease = ease_name end
    tw.elapsed = 0
    tw.done = false
    return tw
end

return M
