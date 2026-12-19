-- Rotating Handle (SP 044).
-- 1:1 GBA parity port of src/game/sa3/interactables/rotating_handle.c.

local MOVE_FLAGS_TAG_SUMMONED_OR_DEAD = 0x01000100

local function draw_handle(self, wx, wy, keep_alive)
    local spr = self.sprite
    if not keep_alive and not sa3.collision.is_world_pt_active(wx, wy) then
        self:despawn(true)
        return
    end
    spr:update()
    spr:display(wx, wy)
end

return {
    anim = "rotating_handle",
    sound = "se.rotating_handle",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        self.phase = 0 -- 0=idle, 1=spinning (RotatingHandle_TaskSpin), 2=cooldown (RotatingHandle_TaskSlowDown)
        self.angle_acc = 0
        self.rot_speed = 0
        self.entry_dir = 0
        self.rider_slot = 0
        self.rider = nil
        self.saved_vx = 0
        self.saved_vy = 0

        self.sprite = self:add_sprite({
            anim = cfg.anim or "rotating_handle",
            variant = 0,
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
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner
        local is_sp = not sa3.mp.is_multiplayer()

        if self.phase == 0 then
            local grabbed = false
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.input_source ~= 2
                    and (is_sp or p.input_source ~= 3)
                    and not grabbed
                    and sa3.collision.is_player_active(p)
                    and spr:collide_player(p, 0, 0, wx, wy)
                then
                    grabbed = true
                    self.rider = p
                    self.rider_slot = i
                    self.angle_acc = 0
                    local spd = math.abs(p.speed_x_q) + math.abs(p.speed_y_q)
                    if spd < 0xE0 then spd = 0xE0 elseif spd > 0x180 then spd = 0x180 end
                    self.rot_speed = spd

                    local py = sa3.int.i(p.y_q)
                    if p.speed_x_q > 0 then
                        p.facing_left = false
                        if py > wy then
                            spr.flip_h = true
                            p:set_anim("rotating_handle_a")
                            self.entry_dir = 0
                        else
                            spr.flip_h = false
                            p:set_anim("rotating_handle_b")
                            self.entry_dir = 1
                        end
                    else
                        p.facing_left = true
                        if py > wy then
                            spr.flip_h = false
                            p:set_anim("rotating_handle_a")
                            self.entry_dir = 2
                        else
                            spr.flip_h = true
                            p:set_anim("rotating_handle_b")
                            self.entry_dir = 3
                        end
                    end

                    p.x_q = wx * 256
                    p.y_q = wy * 256
                    p.anim_step = 0
                    p.force_anim_restart = true
                    sa3.objects.player_reset_move_fx(p)
                    sa3.objects.player_play_song(p, cfg.sound or "se.rotating_handle")

                    p.reserved_99 = 0
                    self.saved_vx = p.speed_x_q
                    self.saved_vy = p.speed_y_q
                    p.move_state = p.move_state | 0x30000000
                    self.phase = 1
                end
            end

            draw_handle(self, wx, wy, false)
        elseif self.phase == 1 then
            -- RotatingHandle_TaskSpin
            self.angle_acc = (self.angle_acc + self.rot_speed) & 0x3FF0
            local ang = self.angle_acc >> 4
            local jump_btn = sa3.stage.jump_button

            for pid = 0, 1 do
                local p = (pid == 0) and p0 or p1
                if p and not (not is_sp and p.input_source == 3) then
                    local skip = false
                    if self.rider_slot ~= pid then
                        if (p.move_state & MOVE_FLAGS_TAG_SUMMONED_OR_DEAD) ~= 0
                            or not spr:collide_player(p, 0, 0, wx, wy)
                        then
                            skip = true
                        else
                            local ap = self.rider
                            if ap and ap.input_source == 2 then
                                ap.keys_pressed = ap.keys_pressed | jump_btn
                                p.speed_x_q = sa3.int.asr(p.speed_x_q, 1)
                                p.speed_y_q = sa3.int.asr(p.speed_y_q, 1)
                                self.phase = 2
                                skip = true
                            elseif ap and ap.input_source == 1 and p.input_source == 2 then
                                draw_handle(self, wx, wy, true)
                                return
                            end
                        end
                    else
                        if p.anim_state == 0x66 then
                            if self.rider then
                                self.rider.keys_pressed = self.rider.keys_pressed | jump_btn
                            end
                            p.speed_x_q = sa3.int.asr(p.speed_x_q, 1)
                            p.speed_y_q = sa3.int.asr(p.speed_y_q, 1)
                            self.phase = 2
                            return
                        end
                        local da = (p.anim_state - 120) & 0xFFFF
                        if da > 1 then
                            self.phase = 2
                            return
                        end
                        p.speed_x_q = self.saved_vx
                        p.speed_y_q = self.saved_vy
                    end

                    if not skip then
                        if (p.move_state & MOVE_FLAGS_TAG_SUMMONED_OR_DEAD) ~= 0
                            or sa3.objects.player_is_state(p, "stage_clear_pose_wait")
                        then
                            p.move_state = p.move_state & ~0x10000000
                            self.phase = 2
                        elseif (p.keys_pressed & jump_btn) ~= 0 then
                            p.launched_into_air = true
                            p:set_state("airborne_spin_ball")
                            p.move_state = p.move_state & ~(0x10000000 | 8)
                            self.phase = 2
                            sa3.objects.player_stop_song(p, cfg.sound or "se.rotating_handle")

                            local launch_ang = 0
                            local sv = sa3.int.asr(sa3.int.sin(ang), 1)
                            local cv = sa3.int.asr(sa3.int.cos(ang), 1)
                            local dir = self.entry_dir
                            if dir == 0 then
                                launch_ang = (0x20 - ang) & 0x3FF
                                p.x_q = p.x_q + sv
                                p.y_q = p.y_q + cv
                            elseif dir == 1 then
                                launch_ang = (ang + 0x20) & 0x3FF
                                p.x_q = p.x_q + sv
                                p.y_q = p.y_q - cv
                            elseif dir == 2 then
                                launch_ang = (ang + 0x1E0) & 0x3FF
                                p.x_q = p.x_q - sv
                                p.y_q = p.y_q + cv
                            elseif dir == 3 then
                                launch_ang = (0x220 - ang) & 0x3FF
                                p.x_q = p.x_q - sv
                                p.y_q = p.y_q - cv
                            end
                            p.speed_x_q = sa3.int.s16(sa3.int.div(sa3.int.cos(launch_ang) * 2, 17))
                            p.speed_y_q = sa3.int.s16(sa3.int.div(sa3.int.sin(launch_ang) * 2, 17))
                            p.force_anim_restart = true
                        else
                            local pattern = sa3.int.div(ang, 86)
                            if pattern > 11 then pattern = 11 end
                            spr.variant = pattern
                            spr:reset()
                            p.anim_step = pattern
                            p.force_anim_restart = true
                            p.x_q = wx * 256
                            p.y_q = wy * 256
                            p.speed_x_q = 0
                            p.speed_y_q = 0
                        end
                    end
                end
            end

            draw_handle(self, wx, wy, true)
        else
            -- RotatingHandle_TaskSlowDown: spin down to rest
            self.rot_speed = self.rot_speed - 1
            if self.rot_speed < 0xE0 then
                self.rot_speed = 0xE0
            end
            self.angle_acc = (self.angle_acc + self.rot_speed) & 0x3FF0
            local new_variant = sa3.int.div(self.angle_acc >> 4, 85)
            if new_variant > 11 then new_variant = 11 end
            spr.variant = new_variant
            spr:reset()
            if new_variant == 0 then
                self.angle_acc = 0
                self.rot_speed = 0
                self.phase = 0
            end
            draw_handle(self, wx, wy, false)
        end
    end,
}
