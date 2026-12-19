-- The solid surface of the Zone 7 boss's sphere chain (id "boss_7_chain"), spawned by bosses/boss_7.lua.
--
-- The GBA draws and collides all 21 links with one sprite (Boss7LinkChain.sprLink in boss_7.c): each player is
-- tested against that sprite at the position of the link under them. This object owns that sprite. The boss
-- runs the chain itself (how the links move, who presses them, drawing them) and asks this object for the
-- collision; the solid box is the one the link picture carries.

return {
    auto_cull = false,

    on_spawn = function(self)
        self.link = self:add_sprite({
            anim = "boss_7_rail_chain",
            variant = 0,
            visible = false,
            auto_update = false,
            update_on_spawn = true, -- loads the link's solid box from the picture
        })
    end,

    -- Collide a player with the link at (link_x, link_y). Returns the Player_CollideSolidSprite contact mask;
    -- the caller applies the push it carries (Boss7Chain_HandlePlayer does more with it than push).
    collide = function(self, player, link_x, link_y)
        return self.link:collide_solid(player, 0, link_x, link_y)
    end,

    -- Whether the player stands on the chain.
    is_standing = function(self, player)
        return self.link:is_player_standing(player)
    end,

    -- A player standing on the chain drops off it (PlayerCollision_DetachFromSprite).
    release = function(self, player)
        self.link:detach_player(player)
    end,
}
