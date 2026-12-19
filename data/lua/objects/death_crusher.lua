-- Death Crusher (Interactable 100, Ocean Base / Cyber Track / Chaos Angel).
-- 1:1 port of src/game/sa3/interactables/death_crusher.c.

local SFX_DEATH_CRUSHER = 0x254
local SFX_SPIKES = 0x9A
local DPAD_RIGHT = 0x0010
local DPAD_LEFT = 0x0020

local SPEEDUP_TABLE = { 32, 64, 96, 0, 0, 0 }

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
        self.qx = wx * 256
        self.qy = wy * 256
        self.s1 = p.s1 or 0
        self.u3 = p.u3 or 8
        local u4 = p.u4 or 0
        self.is_spiked_variant = (u4 & 0x1) ~= 0
        self.ticks_elapsed = 0

        local cycle_offset = 0
        if (u4 & 0xFC) ~= 0 then
            local idx = 6
            for i = 2, 6 do
                if (u4 & (1 << i)) ~= 0 then
                    idx = i
                    break
                end
            end
            cycle_offset = SPEEDUP_TABLE[idx - 1] or 0
        end
        self.cycle_offset = cycle_offset

        self.spr = self:add_sprite({
            anim = self.is_spiked_variant and "death_crusher" or "death_crusher_no_led",
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local cam = sa3.camera
        local spr = self.spr

        local q_base_y = self.wy * 256
        local timer = objs.get_stage_field("timer")
        local r4 = (timer + self.cycle_offset) & 127
        local q_path_top = q_base_y + (self.s1 * 8) * 256
        local q_path_h = (self.u3 * 8) * 256

        local prev_qx = self.qx
        local prev_qy = self.qy

        if r4 < 64 then
            local q_bottom = q_path_top + q_path_h
            self.qy = q_bottom - I.asr(q_path_h * r4, 6)
        elseif r4 < 80 then
            self.qy = q_path_top
        elseif r4 < 96 then
            self.qy = q_path_top + ((r4 & 0x4) << 6)
        elseif r4 < 104 then
            self.qy = q_path_top + I.asr((r4 - 96) * q_path_h, 3)
        elseif r4 < 120 then
            if r4 == 104 then
                local cam = sa3.camera
                local vw = (cam and cam.view_width) or 240
                local vh = (cam and cam.view_height) or 160
                if vw == 240 and vh == 160 then
                    objs.play_se(SFX_DEATH_CRUSHER)
                else
                    local wx = I.i(self.qx)
                    local wy = I.i(q_path_top + q_path_h)
                    local cx = (cam and cam.x or 0) + (vw // 2)
                    local cy = (cam and cam.y or 0) + (vh // 2)
                    if math.abs(wx - cx) <= 248 and math.abs(wy - cy) <= 208 then
                        objs.play_se(SFX_DEATH_CRUSHER)
                    end
                end
            end
            self.qy = q_path_top + q_path_h + ((r4 & 3) * 256)
        else
            self.qy = q_path_top + q_path_h
        end

        local dqx = prev_qx - self.qx
        local dqy = prev_qy - self.qy
        local cur_ix = I.i(self.qx)
        local cur_iy = I.i(self.qy)

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p then
                local hit_spikes = false
                if col.is_player_interactive(p) and self.is_spiked_variant
                    and p.invulnerable_frames == 0 and p.invincible_frames == 0
                    and spr:collide_hurt(p, 1, cur_ix, cur_iy) then
                    objs.player_play_song(p, SFX_SPIKES)
                    hit_spikes = true
                end

                if not hit_spikes and col.is_player_active(p) then
                    if spr:is_player_standing(p) then
                        p.x_q = p.x_q - dqx
                        p.y_q = p.y_q + (4 * 256 - dqy)
                        if self.is_spiked_variant and self.ticks_elapsed == 0 then
                            self.ticks_elapsed = self.ticks_elapsed + 1
                        end
                    end

                    if col.is_player_valid_role(p) then
                        local res = spr:collide_solid(p, 0, cur_ix, cur_iy)
                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                            p.speed_y_q = 0
                            if col.player_crush_up(p) < 0 and col.is_player_interactive(p) then
                                p:kill()
                            end
                        elseif (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8)) + 256
                            p.speed_y_q = 0
                            if col.player_crush_down(p) < 0 and col.is_player_interactive(p) then
                                p:kill()
                            end
                        end

                        if (res & 0xC0000) ~= 0 then
                            p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                            local keys = p.keys or 0
                            if (res & 0x40000) ~= 0 and (keys & DPAD_LEFT) ~= 0 then
                                p.x_q = p.x_q - 256
                                p.move_state = p.move_state | 0x40
                            elseif (res & 0x80000) ~= 0 and (keys & DPAD_RIGHT) ~= 0 then
                                p.x_q = p.x_q + 256
                                p.move_state = p.move_state | 0x40
                            end
                            p.speed_x_q = 0
                            p.ground_speed_q = 0
                        end
                    end
                end
            end
        end

        -- DeathCrusher_UpdateAnimations
        if not col.is_pt_or_screen_active(self.wx, self.wy, cur_ix - cam.x, cur_iy - cam.y) then
            for i = 1, 2 do
                if targets[i] then
                    spr:detach_player(targets[i])
                end
            end
            self:despawn(true)
            return
        end

        if self.is_spiked_variant then
            if self.ticks_elapsed ~= 0 then
                self.ticks_elapsed = self.ticks_elapsed + 1
                if self.ticks_elapsed >= 320 then
                    self.ticks_elapsed = 0
                end
            end

            local ta = self.ticks_elapsed
            if ta == 0 then
                spr.anim = "death_crusher"
                spr.variant = 0
            elseif ta < 174 then
                spr.anim = "death_crusher"
                spr.variant = 1
                spr.speed = (ta // 8) / 16.0
            elseif ta < 180 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 0
                spr.speed = 1.0
            elseif ta < 182 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 1
            elseif ta < 184 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 2
            elseif ta < 304 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 3
            elseif ta < 306 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 2
            elseif ta < 308 then
                spr.anim = "death_crusher_spiked"
                spr.variant = 1
            elseif ta < 320 then
                spr:clear_hitbox(1)
                spr.anim = "death_crusher"
                spr.variant = 0
            end
        end

        spr:update()
        spr.flip_h = true
        spr:display(cur_ix, cur_iy)
        spr.flip_h = false
        spr:display(cur_ix, cur_iy)
    end,
}
