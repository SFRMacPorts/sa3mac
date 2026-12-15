-- Shared object gameplay helpers built on top of sa3.objects, sa3.collision, and sa3.players.
-- Follows owner requirement #9: every player box test uses `player.collision` (never Sonic's size).

local M = {}

local TWO_PI = math.pi * 2.0

-- Returns the player's current world-space collision box:
-- left, top, right, bottom, cx, cy, half_w, half_h.
function M.player_box(player)
    local col = player.collision
    local hw = (col and col.width and col.width * 0.5) or 8.0
    local hh = (col and col.height and col.height * 0.5) or 16.0
    local cx = player.x
    local cy = player.y
    return cx - hw, cy - hh, cx + hw, cy + hh, cx, cy, hw, hh
end

-- Tests whether a player's live collision box overlaps world rect (x, y, w, h).
function M.overlap_player(player, x, y, w, h)
    local pl, pt, pr, pb = M.player_box(player)
    return sa3.collision.overlap_rect(pl, pt, pr - pl, pb - pt, x, y, w, h)
end

-- Multiplayer-safe player iteration (never assumes player 0 is the only player).
function M.for_each_player(fn, include_dead)
    local players = sa3.players.all()
    for i = 1, #players do
        local p = players[i]
        if include_dead or not p.dead then
            fn(p, i)
        end
    end
end

-- Opt-in solid box resolution convenience wrapper.
function M.solid_box(player, x, y, w, h, opts)
    return sa3.collision.resolve_solid(player, { x = x, y = y, w = w, h = h }, opts)
end

-- Common launch helper for springs, boosters, ramps, and launchers.
function M.launch_player(player, vx, vy, state_name, anim_slot)
    if vx ~= nil then
        player.speed_x = vx
        player.ground_speed = vx
    end
    if vy ~= nil then
        player.speed_y = vy
        player.in_air = true
    end
    if state_name ~= nil then
        player:set_state(state_name)
    end
    if anim_slot ~= nil then
        player:play(anim_slot)
    end
end

-- Deterministic sinusoidal oscillation for moving platforms, lifts, pendulums, and wheels.
-- `t` is frame counter, `period` is frames per full cycle, `amplitude` in pixels, `phase` in [0, 1).
function M.oscillate_sin(t, period, amplitude, phase)
    phase = phase or 0.0
    return math.sin(((t / period) + phase) * TWO_PI) * amplitude
end

-- Deterministic triangle wave in [-amplitude, +amplitude].
function M.oscillate_triangle(t, period, amplitude, phase)
    phase = phase or 0.0
    local u = ((t / period) + phase) % 1.0
    local tri
    if u < 0.25 then
        tri = u * 4.0
    elseif u < 0.75 then
        tri = 2.0 - u * 4.0
    else
        tri = u * 4.0 - 4.0
    end
    return tri * amplitude
end

return M
