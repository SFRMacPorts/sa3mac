-- Windup Block (Interactable 113, Toy Kingdom / Chaos Angel).
-- 1:1 port of src/game/sa3/interactables/windup_block.c.

local SFX_WINDUP_BLOCK_PUSH = 0x25D
local DPAD_RIGHT = 0x0010
local DPAD_LEFT = 0x0020
local ACT_SLOT_BONUS_ENEMIES = 9

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function is_push_anim(a0)
    return a0 == 0 or a0 == 8 or a0 == 0x21 or a0 == 9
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
        self.min_x = wx -- pushLimitX
        self.min_y = wy -- pushLimitY
        self.head_x = wx -- blockX
        self.head_y = wy -- blockY
        self.hold_timer = 0 -- releaseTimer (6-bit)
        self.push_sub = 0 -- pushStepDelay (2-bit)
        self.launch_power = 0 -- launchStrength
        self.dir_flags = (p.u4 or 0) & 0x3 -- orientation
        self.state = 0 -- state: 0=rest, 1=winding, 2=snapping_back

        if (self.dir_flags & 0x1) ~= 0 then
            self.head_y = self.head_y - 0x60
            self.min_y = self.min_y - 0x10
        elseif (self.dir_flags & 0x2) == 0 then
            self.head_x = self.head_x + 0x60
            self.min_x = self.min_x + 0x10
        else
            self.head_x = self.head_x - 0x60
            self.min_x = self.min_x - 0x10
        end

        self.rest_x = self.head_x -- restX
        self.rest_y = self.head_y -- restY

        local zone = sa3.stage and sa3.stage.zone or 0
        local act = sa3.stage and sa3.stage.act or 0
        local is_vert = (self.dir_flags & 0x1) ~= 0
        local flip_x = is_vert and ((self.dir_flags & 0x2) == 0)

        local base_anim = (zone == 6) and "windup_block_7" or "windup_block"
        local head_anim = (zone == 6 and act ~= ACT_SLOT_BONUS_ENEMIES) and "windup_block_7" or "windup_block"

        self.spr_base = self:add_sprite({
            anim = base_anim,
            variant = is_vert and 3 or 1,
            priority = 1,
            oam_order = 24,
            flip_h = flip_x,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr_head = self:add_sprite({
            anim = head_anim,
            variant = is_vert and 2 or 0,
            priority = 1,
            oam_order = 24,
            flip_h = flip_x,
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
        local s2 = self.spr_head
        local is_vert = (self.dir_flags & 0x1) ~= 0
        local is_sp = not (sa3.mp and sa3.mp.is_multiplayer())

        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_active(p) then
                local res = s2:collide_solid(p, 0, self.head_x, self.head_y)

                if is_vert then
                    if self.state ~= 2 then
                        if s2:is_player_standing(p) then
                            local pushing = false
                            if is_sp then
                                local a0 = p.anim_state
                                if a0 == 2 or a0 == 5 then
                                    pushing = true
                                end
                            else
                                if p:anim_index_is("look_down") or p:anim_index_is("tag_action_hold_look_down") then
                                    pushing = true
                                end
                            end

                            if pushing then
                                self.push_sub = (self.push_sub - 1) & 3
                                if self.push_sub == 0 then
                                    self.head_y = self.head_y + 2
                                    self.push_sub = 3
                                end
                                p.y_q = p.y_q + 3 * 256
                                self.hold_timer = 4
                                self.state = 1
                                if self.head_y < self.min_y then
                                    objs.play_se_loop(SFX_WINDUP_BLOCK_PUSH)
                                end
                            end
                        end

                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        elseif (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + 256 + I.s16(I.shl(res, 8))
                            p.speed_y_q = 0
                        end

                        if (res & 0xC0000) ~= 0 then
                            p.speed_x_q = 0
                            p.ground_speed_q = 0
                        end
                    elseif s2:collide_player(p, 0, 0, self.head_x, self.head_y) then
                        p.speed_y_q = -((self.launch_power + 8) * 112) -- Q(0.4375) = 112
                        p.y_q = p.y_q - 8 * 256
                        objs.player_reset_move_fx(p)
                        p.cam_offset_y_q = 0
                        p.move_state = (p.move_state & (~0x40)) | 0x4
                        p:set_state("airborne_spin_ball")
                    end
                else
                    -- Horizontal windup block
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        p.speed_y_q = 0
                    elseif (res & 0x20000) ~= 0 then
                        p.y_q = p.y_q + 256 + I.s16(I.shl(res, 8))
                        p.speed_y_q = 0
                    end

                    if (res & 0xC0000) ~= 0 then
                        local dx_px = I.s8((res >> 8) & 0xFF)
                        if self.state ~= 2 then
                            local keys = p.keys or 0
                            local on_ground = (p.move_state & 0x4) == 0
                            local push_ok = on_ground and is_push_anim(p.anim_state)

                            if (self.dir_flags & 0x2) == 0 then
                                if (res & 0x40000) ~= 0 and self.head_x > self.min_x then
                                    p.x_q = p.x_q + dx_px * 256
                                    if push_ok then
                                        self.head_x = self.head_x - I.asr(dx_px, 1)
                                        if (keys & DPAD_LEFT) ~= 0 or p.role == 3 then
                                            self.hold_timer = 15
                                            p.x_q = p.x_q - 256
                                            p.move_state = p.move_state | 0x40
                                        end
                                        self.state = 1
                                        objs.play_se_loop(SFX_WINDUP_BLOCK_PUSH)
                                    end
                                else
                                    p.x_q = p.x_q + dx_px * 256
                                end
                            else
                                if (res & 0x80000) ~= 0 and self.head_x < self.min_x then
                                    p.x_q = p.x_q + dx_px * 256
                                    if push_ok then
                                        self.head_x = self.head_x - I.asr(dx_px, 1)
                                        if (keys & DPAD_RIGHT) ~= 0 or p.role == 3 then
                                            self.hold_timer = 15
                                            p.x_q = p.x_q + 256
                                            p.move_state = p.move_state | 0x40
                                        end
                                        self.state = 1
                                        objs.play_se_loop(SFX_WINDUP_BLOCK_PUSH)
                                    end
                                else
                                    p.x_q = p.x_q + dx_px * 256
                                end
                            end

                            p.speed_x_q = 0
                            p.ground_speed_q = 0

                            if push_ok then
                                if (res & 0x40000) ~= 0 then
                                    if (keys & DPAD_LEFT) ~= 0 or p.role == 3 then
                                        if (self.dir_flags & 0x2) == 0 then
                                            self.hold_timer = 15
                                        end
                                        p.x_q = p.x_q - 256
                                        p.move_state = p.move_state | 0x40
                                    end
                                elseif (res & 0x80000) ~= 0 then
                                    if (keys & DPAD_RIGHT) ~= 0 or p.role == 3 then
                                        if (self.dir_flags & 0x2) ~= 0 then
                                            self.hold_timer = 15
                                        end
                                        p.x_q = p.x_q + 256
                                        p.move_state = p.move_state | 0x40
                                    end
                                end
                            end
                        elseif s2:collide_player(p, 0, 0, self.head_x, self.head_y) then
                            local gspd = self.launch_power << 7
                            if (self.dir_flags & 0x2) ~= 0 then
                                gspd = -gspd
                                p.move_state = p.move_state | 0x1
                            else
                                p.move_state = p.move_state & (~0x1)
                            end
                            p.ground_speed_q = gspd
                            p.x_q = p.x_q + dx_px * 512
                            p.move_state = p.move_state & (~0x40)
                            p:set_state("shared.spin_roll")
                        end
                    end
                end
            end
        end

        if is_vert then
            if self.head_y > self.min_y then
                self.head_y = self.min_y
                objs.stop_se(SFX_WINDUP_BLOCK_PUSH)
            end
        elseif (self.dir_flags & 0x2) == 0 then
            if self.head_x <= self.min_x then
                self.head_x = self.min_x
                objs.stop_se(SFX_WINDUP_BLOCK_PUSH)
            end
        else
            if self.head_x >= self.min_x then
                self.head_x = self.min_x
                objs.stop_se(SFX_WINDUP_BLOCK_PUSH)
            end
        end

        if self.hold_timer ~= 0 then
            self.hold_timer = self.hold_timer - 1
        end

        if self.hold_timer == 0 and self.state == 1 then
            objs.stop_se(SFX_WINDUP_BLOCK_PUSH)
            self.state = 2
            local dx = math.abs(self.head_x - self.rest_x)
            local dy = math.abs(self.head_y - self.rest_y)
            local max_diff = (dx > dy) and dx or dy
            self.launch_power = (max_diff >> 2) + 1
        end

        if self.state == 2 then
            if self.head_x == self.rest_x and self.head_y == self.rest_y then
                self.state = 0
            else
                if self.head_x < self.rest_x then
                    self.head_x = math.min(self.head_x + 16, self.rest_x)
                elseif self.head_x > self.rest_x then
                    self.head_x = math.max(self.head_x - 16, self.rest_x)
                end

                if self.head_y < self.rest_y then
                    self.head_y = math.min(self.head_y + 16, self.rest_y)
                elseif self.head_y > self.rest_y then
                    self.head_y = math.max(self.head_y - 16, self.rest_y)
                end
            end
        end

        -- Render & cull (WindupBlock_DisplayOrDestroy)
        if not col.is_pt_or_screen_active(self.wx, self.wy, self.head_x - cam.x, self.head_y - cam.y) then
            objs.stop_se(SFX_WINDUP_BLOCK_PUSH)
            for i = 1, 2 do
                if targets[i] then
                    s2:detach_player(targets[i])
                end
            end
            self:despawn(true)
            return
        end

        s2:update()
        s2:display(self.head_x, self.head_y)
        self.spr_base:update()
        self.spr_base:display(self.wx, self.wy)
    end,
}
