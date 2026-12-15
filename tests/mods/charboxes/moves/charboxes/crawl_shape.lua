local C = sa3.constants
-- Move charboxes.crawl_shape (check CHARBOXES, case h): asks for the shape "crawl" with
-- player:set_collision (the character doing it gives its size: charboxes.crawler 24 x 14) and keeps
-- it while left or right walks; select goes back to the ground state, which asks for "standing".
-- What it saw goes to the folder's storage: crawl_set (what set_collision returned), crawl_shape,
-- crawl_width, crawl_height, crawl_from, and the feet before and after (crawl_feet_before/after).
local frames = 0

local function feet(player)
    return player.y + player.collision.height / 2
end

return {
    shapes = { "crawl" },
    slots = { "crawl_move" },
    on_enter = function(player)
        frames = 0
        player.ground_speed = 0
        player.speed_x = 0
        sa3.storage.set("crawl_feet_before", feet(player))
        sa3.storage.set("crawl_set", player:set_collision("crawl"))
        local c = player.collision
        sa3.storage.set("crawl_shape", c.shape or "")
        sa3.storage.set("crawl_width", c.width)
        sa3.storage.set("crawl_height", c.height)
        sa3.storage.set("crawl_from", c.from)
        sa3.storage.set("crawl_feet_after", feet(player))
        local ok, res = pcall(player.set_collision, player, "nosuchshape")
        sa3.storage.set("crawl_unknown_refused", (not ok) or res == false)
        sa3.storage.save()
        player:play("crawl_move")
    end,
    on_update = function(player)
        frames = frames + 1
        if (player.keys & C.BUTTON_SELECT) ~= 0 then
            player:set_state("shared.ground")
            return
        end
        if (player.keys & C.BUTTON_RIGHT) ~= 0 then
            player.ground_speed = 1.5
        elseif (player.keys & C.BUTTON_LEFT) ~= 0 then
            player.ground_speed = -1.5
        else
            player.ground_speed = 0
        end
        if player.in_air then
            player:apply_gravity()
        end
        player:move_and_collide()
        if frames == 20 then
            local c = player.collision
            sa3.storage.set("crawl_later_shape", c.shape or "")
            sa3.storage.set("crawl_later_height", c.height)
            sa3.storage.set("crawl_later_feet", feet(player))
            sa3.storage.save()
        end
    end,
}
