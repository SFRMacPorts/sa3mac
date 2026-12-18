-- Waterfall Resist (Interactable 095, Sunset Hill / Ocean Base / Chaos Angel).
-- 1:1 port of src/game/sa3/interactables/waterfall_resist.c.

local SFX_JUMP = 0x74

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.wx = wx
        self.wy = wy

        local qx = wx * 256
        local qy = wy * 256
        self.q_left = qx + (p.s0 or 0) * 8 * 256
        self.q_right = self.q_left + (p.u2 or 0) * 8 * 256
        self.q_top = qy + (p.s1 or 0) * 8 * 256
        self.q_bottom = self.q_top + (p.u3 or 0) * 8 * 256
        self.active_mask = 0

        local anim = (sa3.stage and sa3.stage.zone == 6) and "mud_fx_chaos_angel" or "mud_fx"
        self.spr = self:add_sprite({
            anim = anim,
            variant = 0,
            priority = 1,
            oam_order = 12,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local jump_mask = sa3.stage.jump_button
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            local bit = 1 << (i - 1)
            if p and col.is_player_valid_role(p) then
                if col.is_player_interactive(p) then
                    if not objs.player_is_state(p, "mp_warp_item_wait")
                        and not objs.player_is_state(p, "mp_teleport_wait") then
                        local px = p.x_q
                        local py = p.y_q
                        if self.q_left < px and self.q_right > px and self.q_top < py and self.q_bottom > py then
                            p.speed_x_q = I.asr(p.speed_x_q * 15, 4)
                            p.speed_y_q = I.asr(p.speed_y_q * 15, 4)

                            if (p.move_state & 0x4) ~= 0 and not objs.player_is_state(p, "waterfall_resist_airborne") then
                                p:set_anim("spin_neutral")
                                p:set_state("waterfall_resist_airborne")
                            end

                            if p.speed_y_q > 0 and (p.keys_pressed & jump_mask) ~= 0 then
                                objs.player_enter_action(p, "waterfall_jump")
                                objs.player_play_song(p, SFX_JUMP)
                            end

                            self.active_mask = self.active_mask | bit
                        else
                            self.active_mask = self.active_mask & (~bit)
                        end
                    end
                else
                    self.active_mask = self.active_mask & (~bit)
                end
            end
        end

        if self.active_mask == 0 then
            if not col.is_world_pt_active(self.wx, self.wy) then
                self:despawn(true)
                return
            end
        else
            local spr = self.spr
            spr:update()
            for i = 1, 2 do
                local p = targets[i]
                if p and (self.active_mask & (1 << (i - 1))) ~= 0 then
                    spr:display(I.i(p.x_q), I.i(p.y_q))
                end
            end
        end
    end,
}
