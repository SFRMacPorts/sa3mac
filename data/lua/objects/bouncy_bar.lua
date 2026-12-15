-- Bouncy Bar (SP 056).
-- 1:1 GBA parity port of src/game/sa3/interactables/bouncy_bar.c.

local LAUNCH_SPEED_Q = 1920 -- Q(7.5)

-- sWindupOffsets[11] (0-indexed)
local WINDUP_OFFSETS = {
    [0] = 0, [1] = 0, [2] = 0,
    [3] = 4, [4] = 4, [5] = 4,
    [6] = 8, [7] = 8, [8] = 8, [9] = 8,
    [10] = 0,
}

local function update_sprite(self, wx, wy)
    local spr = self.sprite
    if not sa3.collision.is_world_pt_active(wx, wy) then
        self:despawn(true)
        return false
    end
    if spr:update() and spr.variant == 1 then
        spr.variant = 0
    end
    spr:display(wx, wy)
    return true
end

return {
    anim = "bouncy_bar",
    sound = "se.bouncy_bar",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local u4 = (props and props.u4) or 0
        self.is_x_flipped = (u4 & 1) ~= 0
        self.launching = false
        self.timer = 0
        self.active_player = nil

        self.sprite = self:add_sprite({
            anim = cfg.anim or "bouncy_bar",
            variant = 0,
            flip_h = not self.is_x_flipped,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)

        if self.launching then
            if not update_sprite(self, wx, wy) then
                return
            end
            local ap = self.active_player
            if not ap
                or not sa3.objects.player_is_state(ap, "bouncy_bar_hang_held")
                or not sa3.collision.is_player_active(ap)
            then
                self.launching = false
                return
            end

            ap.x_q = (self.is_x_flipped and (wx + 16) or (wx - 16)) * 256
            local offset = (WINDUP_OFFSETS[self.timer] or 0) + 20
            ap.y_q = (wy + offset) * 256

            self.timer = self.timer + 1
            if self.timer < 10 then
                return
            end

            ap:set_state("bouncy_bar_launch")
            ap.speed_x_q = 0
            ap.speed_y_q = -LAUNCH_SPEED_Q
            self.launching = false
            return
        end

        -- Task_BouncyBarIdle
        if self.timer > 0 then
            self.timer = self.timer - 1
        end

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        for i = 0, 1 do
            if not self.launching then
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_valid_role(p)
                    and sa3.collision.is_player_active(p)
                    and not sa3.objects.player_is_state(p, "mp_warp_item_wait")
                    and not sa3.objects.player_is_state(p, "mp_teleport_wait")
                    and (self.active_player ~= p or self.timer == 0)
                then
                    if spr:collide_player(p, 0, 0, wx, wy) then
                        if spr.variant == 0 then
                            spr.variant = 1
                        end
                        if self.is_x_flipped then
                            p.x_q = (wx + 16) * 256
                            p.facing_left = true
                        else
                            p.x_q = (wx - 16) * 256
                            p.facing_left = false
                        end
                        p.y_q = (wy + 20) * 256
                        p:set_state("bouncy_bar_hang")
                        self.active_player = p
                        self.timer = 0
                        self.launching = true
                        sa3.objects.player_play_song(p, cfg.sound or "se.bouncy_bar")
                    end
                end
            end
        end

        if not self.launching then
            update_sprite(self, wx, wy)
        end
    end,
}
