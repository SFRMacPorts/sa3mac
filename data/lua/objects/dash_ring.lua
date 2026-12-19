-- Dash Ring (SP 058..059).
-- 1:1 GBA parity port of src/game/sa3/interactables/dash_ring.c.

local TILE_WIDTH = 8
local CLEAR_RING_FLAGS = ~(0x08000000 | 0x00040000) -- ~(MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_SPECIAL_LOCOMOTION)

-- Exact port of platform_shared.c:PlatformShared_ComputePhase initial phase calculation.
local function compute_initial_phase(kind, wx, wy, s0, s1, u2, u3)
    if u2 == 0 and u3 == 0 then
        return 0
    end
    local half, r1, r0, vert
    if u3 < u2 then
        half = u2 * 4
        r1 = wx
        r0 = wx + s0 * TILE_WIDTH
        vert = false
    else
        half = u3 * 4
        r1 = wy
        r0 = wy + s1 * TILE_WIDTH
        vert = true
    end
    if half == 0 then
        return 0
    end
    local r2 = sa3.int.s16(sa3.int.div(sa3.int.shl(r1 - (r0 + half), 14), half))
    if r2 >= 0 then
        local i = 0
        while i < 256 and r2 > sa3.int.sin(i) do
            i = i + 4
        end
        if kind == 0 then return 512 - i
        elseif kind == 1 then return vert and i or (512 - i)
        elseif kind == 2 then return (not vert) and i or (512 - i)
        else return i end
    else
        local i = 512
        while i < 768 and r2 < sa3.int.sin(i) do
            i = i + 4
        end
        if kind == 0 then return i
        elseif kind == 1 then return (not vert) and i or (1536 - i)
        elseif kind == 2 then return vert and i or (1536 - i)
        elseif kind == 3 then return 1536 - i
        end
    end
    return 0
end

local function update_position(self)
    local q_left = math.floor(self.spawn_x + 0.5) * 256 + (self.s0 * TILE_WIDTH) * 256
    local q_top = math.floor(self.spawn_y + 0.5) * 256 + (self.s1 * TILE_WIDTH) * 256
    local q_w = (self.u2 * 4) * 256
    local q_h = (self.u3 * 4) * 256
    local q_mid_x = q_left + q_w
    local q_mid_y = q_top + q_h

    local angle = ((sa3.stage.timer * self.speed_mul) + self.phase) & 0x3FF
    self.angle = angle
    local s = sa3.int.sin(angle)
    local vx = sa3.int.asr(s * q_w, 14)
    local vy = sa3.int.asr(q_h * s, 14)
    self.qx = ((self.kind & 2) ~= 0) and (q_mid_x - vx) or (q_mid_x + vx)
    self.qy = ((self.kind & 1) ~= 0) and (q_mid_y - vy) or (q_mid_y + vy)
end

local function trigger_dash_ring(self, p, i)
    local wx = sa3.int.i(self.qx)
    local wy = sa3.int.i(self.qy)
    if not self.s_front:collide_player(p, 0, 0, wx, wy) then
        return false
    end

    if (p.move_state & 0x01000000) == 0 then
        sa3.objects.player_reset_move_fx(p)
    end
    if (p.move_state & 0x40000) ~= 0 then
        p.move_state = p.move_state & ~0x40000
        return false
    end

    p.launched_into_air = true
    local spd = self.speed_mul << 9 -- 4 << 9 = 2048 = Q(8)
    local dir_case = (self.launch_type & 0xF) - 1

    if dir_case == 0 then
        p.anim_prev = -1
        p:set_state("dash_ring_launch_up")
        p.speed_y_q = -spd
        p.speed_x_q = 0
        p.x_q = self.qx
        p.angle = 0x40
    elseif dir_case == 1 then
        p:set_state("dash_ring_launch_down")
        p.speed_y_q = spd
        p.speed_x_q = 0
        p.x_q = self.qx
        p.angle = 0xC0
    elseif dir_case == 3 then
        p:set_state("dash_ring_launch_side")
        p.facing_left = true
        self.facing[i] = -1
        p.speed_x_q = -spd
        p.speed_y_q = 0
        p.y_q = self.qy
        p.angle = 0x80
    elseif dir_case == 7 then
        p:set_state("dash_ring_launch_side")
        p.facing_left = false
        self.facing[i] = 1
        p.speed_x_q = spd
        p.speed_y_q = 0
        p.y_q = self.qy
        p.angle = 0x00
    elseif dir_case == 4 then
        p:set_state("dash_ring_launch_side")
        p.facing_left = true
        self.facing[i] = -1
        p.speed_y_q = -spd
        p.speed_x_q = -spd
        p.x_q = self.qx
        p.y_q = self.qy
        p.angle = 0x60
    elseif dir_case == 5 then
        p:set_state("dash_ring_launch_down")
        p.facing_left = true
        self.facing[i] = -1
        p.speed_y_q = spd
        p.speed_x_q = -spd
        p.x_q = self.qx
        p.y_q = self.qy
        p.angle = 0xA0
    elseif dir_case == 8 then
        p:set_state("dash_ring_launch_side")
        p.facing_left = false
        self.facing[i] = 1
        p.speed_y_q = -spd
        p.speed_x_q = spd
        p.x_q = self.qx
        p.y_q = self.qy
        p.angle = 0x20
    elseif dir_case == 9 then
        p:set_state("dash_ring_launch_down")
        p.facing_left = false
        self.facing[i] = 1
        p.speed_y_q = spd
        p.speed_x_q = spd
        p.x_q = self.qx
        p.y_q = self.qy
        p.angle = 0xE0
    end

    if self.facing[i] ~= 0 then
        p.ground_speed_q = -p.ground_speed_q
    end

    p:run_state()
    local cfg = self.config or {}
    sa3.objects.player_play_song(p, cfg.sound or "se.dash_ring")

    self.saved_vx[i] = p.speed_x_q
    self.saved_vy[i] = p.speed_y_q
    self.active[i] = 1
    self.timer[i] = 30
    return true
end

return {
    anim = "dash_ring",
    sound = "se.dash_ring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local kind = ((props and props.kind) == "dash_ring_1" or (props and props.index) == 59) and 1 or 0
        self.kind = kind
        self.s0 = (props and props.s0) or 0
        self.s1 = (props and props.s1) or 0
        self.u2 = (props and props.u2) or 0
        self.u3 = (props and props.u3) or 0
        self.launch_type = (props and props.u4) or 8
        self.speed_mul = 4
        self.angle = 0

        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        self.qx = wx * 256
        self.qy = wy * 256
        self.phase = compute_initial_phase(kind, wx, wy, self.s0, self.s1, self.u2, self.u3)

        self.active = { [0] = 0, [1] = 0 }
        self.facing = { [0] = 0, [1] = 0 }
        self.timer = { [0] = 0, [1] = 0 }
        self.saved_vx = { [0] = 0, [1] = 0 }
        self.saved_vy = { [0] = 0, [1] = 0 }

        local ring_type = self.launch_type & 0xF
        local v_front, v_back = 2, 3
        local flip_h, flip_v = false, false
        if ring_type == 2 then
            flip_v = true
        elseif ring_type == 4 or ring_type == 8 then
            v_front, v_back = 0, 1
            flip_h = (ring_type == 4)
        elseif ring_type == 5 or ring_type == 6 or ring_type == 9 or ring_type == 10 then
            v_front, v_back = 4, 5
            flip_v = (ring_type & 2) ~= 0
            flip_h = (ring_type & 4) == 0
        end

        local anim_id = cfg.anim or "dash_ring"
        self.s_front = self:add_sprite({
            anim = anim_id,
            variant = v_front,
            flip_h = flip_h,
            flip_v = flip_v,
            priority = 1,
            oam_order = 12,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
        self.s_back = self:add_sprite({
            anim = anim_id,
            variant = v_back,
            flip_h = flip_h,
            flip_v = flip_v,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local pindex = sa3.stage.player_index
        local other = (pindex + 1) & 1

        for i = 0, 1 do
            local p = sa3.players.get((i == 0) and pindex or other)
            if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                if self.active[i] == 1 then
                    if (self.launch_type & 0xF) > 2 then
                        if self.facing[i] == -1 then
                            p.facing_left = true
                        elseif self.facing[i] == 1 then
                            p.facing_left = false
                        end
                    end
                    if self.timer[i] < 30 then
                        p.speed_x_q = self.saved_vx[i]
                        p.speed_y_q = self.saved_vy[i]
                        local wx = sa3.int.i(self.qx)
                        local wy = sa3.int.i(self.qy)
                        if not self.s_front:collide_player(p, 0, 0, wx, wy) and (p.move_state & 0x40000) == 0 then
                            self.timer[i] = 0
                            self.active[i] = 0
                            p.move_state = p.move_state & ~0x40000
                        end
                    end
                else
                    trigger_dash_ring(self, p, i)
                end

                local t = self.timer[i]
                if t ~= 0 then
                    if ((t - 1) & 0xFFFF) < 30 then
                        t = t - 1
                        if t > 30 then t = 0 end
                        self.timer[i] = t
                    else
                        p.move_state = p.move_state & CLEAR_RING_FLAGS
                    end
                else
                    p.move_state = p.move_state & CLEAR_RING_FLAGS
                end
            end
        end

        update_position(self)

        local swx = math.floor(self.spawn_x + 0.5)
        local swy = math.floor(self.spawn_y + 0.5)
        if not sa3.collision.is_world_pt_active(swx, swy) then
            self:despawn(true)
            return
        end

        local wx = sa3.int.i(self.qx)
        local wy = sa3.int.i(self.qy)
        self.s_front:display(wx, wy)
        self.s_back:display(wx, wy)
    end,

    on_despawn = function(self)
        local pindex = sa3.stage.player_index
        local other = (pindex + 1) % 2
        for i = 0, 1 do
            local p = sa3.players.get((i == 0) and pindex or other)
            if p then
                p.move_state = p.move_state & CLEAR_RING_FLAGS
            end
        end
    end,
}
