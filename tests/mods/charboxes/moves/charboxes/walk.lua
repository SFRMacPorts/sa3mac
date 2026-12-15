local C = sa3.constants
-- Move charboxes.walk (check CHARBOXES, cases d and f): walks while left or right is held and shows
-- one of its slots by the other buttons, so the check can put any pose of the character on and
-- see the box it gives. The check enters it from C (it is bound to nothing).
--   no button: walk_plain   L: walk_crawl   R: walk_wide   up: walk_high   down: walk_ball
--   L + R: walk_own   L + up: walk_steps   R + up: walk_reach
--   B: write what the player has now into the folder's storage (rec1, rec2, ...; rec_count)
--   select: back to the ground state
local count = 0
local held = 0

local function has(keys, mask)
    return (keys & mask) == mask
end

local function slot_for(keys)
    if has(keys, C.BUTTON_L | C.BUTTON_R) then
        return "walk_own"
    elseif has(keys, C.BUTTON_L | C.BUTTON_UP) then
        return "walk_steps"
    elseif has(keys, C.BUTTON_R | C.BUTTON_UP) then
        return "walk_reach"
    elseif has(keys, C.BUTTON_L) then
        return "walk_crawl"
    elseif has(keys, C.BUTTON_R) then
        return "walk_wide"
    elseif has(keys, C.BUTTON_UP) then
        return "walk_high"
    elseif has(keys, C.BUTTON_DOWN) then
        return "walk_ball"
    end
    return "walk_plain"
end

-- A box from player:box as { left, top, right, bottom } around the player's position (the whole
-- pixel it is in), or false.
local function around(player, l, t, r, b)
    if l == nil then
        return false
    end
    local x, y = math.floor(player.x), math.floor(player.y) -- the boxes are in whole pixels around them
    return { l - x, t - y, r - x, b - y }
end

local function record(player)
    local c = player.collision
    local w = c.waiting
    count = count + 1
    sa3.storage.set("rec" .. count, {
        shape = c.shape or "",
        width = c.width,
        height = c.height,
        from = c.from,
        waiting = w ~= nil,
        wait_shape = w and (w.shape or "") or "",
        wait_width = w and w.width or 0,
        wait_height = w and w.height or 0,
        x = player.x,
        y = player.y,
        hurtbox = around(player, player:box("hurtbox")),
        attack = around(player, player:box("attack")),
        slot = player.animation or "",
    })
    sa3.storage.set("rec_count", count)
    sa3.storage.save()
end

return {
    slots = { "walk_plain", "walk_crawl", "walk_wide", "walk_high", "walk_ball", "walk_own", "walk_steps", "walk_reach" },
    on_enter = function(player)
        held = player.keys
        player.ground_speed = 0
        player.speed_x = 0
        player:play(slot_for(player.keys))
        -- the old names are refused with a message that gives the new ones (case j)
        local ok, err = pcall(player.hitbox, player, 0)
        sa3.storage.set("err_player_hitbox", ok and "" or tostring(err))
        ok, err = pcall(function() return player.sprite_offset_x end)
        sa3.storage.set("err_sprite_offset", ok and "" or tostring(err))
        sa3.storage.save()
    end,
    on_update = function(player)
        local keys = player.keys
        if has(keys, C.BUTTON_SELECT) then
            player:set_state("shared.ground")
            return
        end
        local slot = slot_for(keys)
        if player.animation ~= slot then
            player:play(slot)
        end
        local speed = 0
        if has(keys, C.BUTTON_RIGHT) then
            speed = 1.5
        elseif has(keys, C.BUTTON_LEFT) then
            speed = -1.5
        end
        if player.in_air then
            player.speed_x = speed
            player:apply_gravity()
        else
            player.ground_speed = speed
        end
        player:move_and_collide()
        if has(keys, C.BUTTON_B) and not has(held, C.BUTTON_B) then
            record(player)
        end
        held = keys
    end,
}
