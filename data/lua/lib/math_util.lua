-- Shared math, angle, vector, and spline helpers for Lua objects, enemies, and stages.
-- Pure Lua (no C dependencies, deterministic, multiplayer-safe).

local M = {}

local TWO_PI = math.pi * 2.0

function M.clamp(x, lo, hi)
    if x < lo then return lo end
    if x > hi then return hi end
    return x
end

function M.sign(x)
    if x > 0 then return 1 end
    if x < 0 then return -1 end
    return 0
end

function M.lerp(a, b, t)
    return a + (b - a) * t
end

function M.inverse_lerp(a, b, v)
    if b == a then return 0.0 end
    return (v - a) / (b - a)
end

function M.remap(in_min, in_max, out_min, out_max, v)
    return M.lerp(out_min, out_max, M.inverse_lerp(in_min, in_max, v))
end

function M.approach(cur, target, step)
    if cur < target then
        cur = cur + step
        if cur > target then return target end
        return cur
    elseif cur > target then
        cur = cur - step
        if cur < target then return target end
        return cur
    end
    return target
end

function M.smoothstep(edge0, edge1, x)
    local t = M.clamp(M.inverse_lerp(edge0, edge1, x), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)
end

-- Wrap GBA 8-bit ground angle (0..255) and 10-bit trig angle (0..1023).
function M.wrap_angle_256(a)
    return a % 256
end

function M.wrap_angle_1024(a)
    return a % 1024
end

-- Shortest signed difference between two angles in a period (default 256).
function M.angle_diff(from, to, period)
    period = period or 256
    local half = period * 0.5
    local d = ((to - from) % period)
    if d >= half then d = d - period end
    return d
end

-- Sine / cosine using 1024-unit GBA circle (0..1023 -> 0..2*pi).
function M.gba_sin(angle1024)
    return math.sin((angle1024 % 1024) * (TWO_PI / 1024.0))
end

function M.gba_cos(angle1024)
    return math.cos((angle1024 % 1024) * (TWO_PI / 1024.0))
end

function M.dist_sq(x1, y1, x2, y2)
    local dx = x2 - x1
    local dy = y2 - y1
    return dx * dx + dy * dy
end

function M.dist(x1, y1, x2, y2)
    return math.sqrt(M.dist_sq(x1, y1, x2, y2))
end

function M.vec_norm(x, y)
    local len = math.sqrt(x * x + y * y)
    if len < 1e-9 then return 0.0, 0.0, 0.0 end
    return x / len, y / len, len
end

-- Quadratic Bezier curve at parameter t in [0, 1].
function M.bezier_quad(x0, y0, cx, cy, x1, y1, t)
    local u = 1.0 - t
    local uu = u * u
    local tt = t * t
    local x = uu * x0 + 2.0 * u * t * cx + tt * x1
    local y = uu * y0 + 2.0 * u * t * cy + tt * y1
    return x, y
end

-- Cubic Bezier curve at parameter t in [0, 1].
function M.bezier_cubic(x0, y0, c1x, c1y, c2x, c2y, x1, y1, t)
    local u = 1.0 - t
    local uu = u * u
    local uuu = uu * u
    local tt = t * t
    local ttt = tt * t
    local x = uuu * x0 + 3.0 * uu * t * c1x + 3.0 * u * tt * c2x + ttt * x1
    local y = uuu * y0 + 3.0 * uu * t * c1y + 3.0 * u * tt * c2y + ttt * y1
    return x, y
end

-- Uniform Catmull-Rom spline through p0, p1, p2, p3 at t in [0, 1] (interpolates p1 -> p2).
function M.catmull_rom(x0, y0, x1, y1, x2, y2, x3, y3, t)
    local t2 = t * t
    local t3 = t2 * t
    local x = 0.5 * ((2.0 * x1)
        + (-x0 + x2) * t
        + (2.0 * x0 - 5.0 * x1 + 4.0 * x2 - x3) * t2
        + (-x0 + 3.0 * x1 - 3.0 * x2 + x3) * t3)
    local y = 0.5 * ((2.0 * y1)
        + (-y0 + y2) * t
        + (2.0 * y0 - 5.0 * y1 + 4.0 * y2 - y3) * t2
        + (-y0 + 3.0 * y1 - 3.0 * y2 + y3) * t3)
    return x, y
end

-- Evaluate a polyline of points { {x=..., y=...}, ... } at normalized t in [0, 1].
function M.eval_path(points, t, closed)
    local n = #points
    if n == 0 then return 0.0, 0.0 end
    if n == 1 then return points[1].x, points[1].y end
    t = M.clamp(t, 0.0, 1.0)
    local segs = closed and n or (n - 1)
    local scaled = t * segs
    local idx = math.floor(scaled)
    if idx >= segs then
        if closed then
            return points[1].x, points[1].y
        end
        return points[n].x, points[n].y
    end
    local frac = scaled - idx
    local p1 = points[idx + 1]
    local p2 = points[((idx + 1) % n) + 1]
    return M.lerp(p1.x, p2.x, frac), M.lerp(p1.y, p2.y, frac)
end

return M
