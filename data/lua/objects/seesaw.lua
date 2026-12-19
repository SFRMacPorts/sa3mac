-- Tilting seesaw with launching counterweight ball (id "seesaw", vanilla id 063).
-- 1:1 GBA parity with seesaw.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_SPINNING = 0x00000002
local MOVE_FLAG_IN_AIR = 0x00000004
local MOVE_FLAGS_JUMPING = 0x00000006
local MOVE_FLAG_ON_ENTITY = 0x00000020
local MOVE_FLAG_PUSHING = 0x00000040
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local MOVE_FLAG_TAG_ACTION_CHARGED = 0x00800000
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20

local function attach_player(spr, p, clear_in_air)
    spr:attach_player(p, clear_in_air)
end

local function terrain_probe_simple_v(y, x, layer, step)
    local h = COL.terrain_col(y, x, layer)
    local mod8 = y % 8
    if h == 0 then
        return (step > 0) and (8 - mod8) or (mod8 + 1)
    elseif h == 8 then
        return (step > 0) and (-mod8 - 1) or ((-8) | y)
    elseif h > 0 then
        return (h - 1) - mod8
    else
        return h + mod8
    end
end

local function player_shape_height(p, shape)
    if sa3.characters and sa3.characters.get then
        local def = sa3.characters.get(p.char_id)
        if def and def.collision and def.collision[shape] then
            return def.collision[shape][2]
        end
    end
    return (shape == "curled") and 18 or 28
end

-- Exact port of Seesaw_TryLandPlayer.
local function check_land_on_board(self, p)
    local wx = self.world_x
    local wy = self.world_y
    local dx = I.i(p.x_q) - wx
    if math.abs(dx) > 32 then
        self.spr:detach_player(p)
        return false
    end

    local sv = I.sin(self.angle & 1023)
    local r1 = I.asr(dx * sv * 4, 16)
    local surf_y = wy + r1
    local feet_y = I.i(p.y_q) + p.half_height

    local a = p.anim_state
    if a == 92 or a == 93 then
        if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
            feet_y = feet_y - 32
        else
            feet_y = feet_y + 32
        end
    end

    if feet_y > surf_y and feet_y < surf_y + 8 and p.speed_y_q >= 0 then
        p.y_q = (feet_y - p.half_height) * 256
        return true
    end
    return false
end

-- Exact port of Seesaw_PinPlayerToSurface.
local function snap_player_to_board(self, p, max_dx)
    local spr = self.spr
    local dx = I.i(p.x_q) - self.world_x
    if math.abs(dx) >= max_dx then
        spr:detach_player(p)
        return 0
    end

    local sv = I.sin(self.angle & 1023)
    local r1 = I.asr(dx * sv * 4, 16)
    local surf_y = self.world_y + r1
    local shape = ((p.move_state & MOVE_FLAG_SPINNING) ~= 0) and "curled" or "standing"
    local h = player_shape_height(p, shape)
    local target_y_q = (surf_y - ((h + 1) // 2 + 2)) * 256

    local standing_on_ground = ((p.move_state & (MOVE_FLAG_ON_ENTITY | MOVE_FLAG_IN_AIR)) == MOVE_FLAG_ON_ENTITY)
        and spr:is_player_standing(p)

    if p.y_q >= target_y_q or standing_on_ground then
        p.y_q = target_y_q
        local dist = COL.terrain_scan_v(I.i(p.y_q), I.i(p.x_q), p.layer, 8)
        if dist < 0 then
            p.y_q = p.y_q + dist * 256
        end
        p.move_state = p.move_state & ~MOVE_FLAG_IN_AIR
        attach_player(spr, p, false)
        return 1
    end
    return 0
end

-- Exact port of Seesaw_UpdateBall: counterweight ball physics.
local function update_ball(self, side_flag, is_swinging)
    local wx = self.world_x
    local wy = self.world_y
    local s2 = self.spr_ball
    local trigger = 0

    self.ball_q_vy = I.s16(self.ball_q_vy + 32)
    if self.ball_q_vy > 1536 then
        self.ball_q_vy = 1536
    end
    self.ball_q_y = self.ball_q_y + self.ball_q_vy

    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil
    local bx = I.i(self.ball_q_x)
    local by = I.i(self.ball_q_y)
    if p0 ~= nil then s2:collide_hurt(p0, 0, bx, by) end
    if p1 ~= nil then s2:collide_hurt(p1, 0, bx, by) end

    local w = bx - wx
    local sin_val = (w * I.sin(self.angle & 1023)) << 2
    local q_surf_y = (wy + I.asr(sin_val, 16)) * 256

    if self.ball_q_y >= q_surf_y then
        self.ball_q_y = q_surf_y
        if is_swinging ~= 0 then
            if (side_flag ~= 0 and wx < bx) or (side_flag == 0 and wx > bx) then
                self.ball_q_vy = -1536 -- -Q(6)
                self.ball_q_vx = (wx > I.i(self.ball_q_x)) and 160 or -160
            end
        else
            if (side_flag ~= 0 and wx > bx) or (side_flag == 0 and wx < bx) then
                trigger = 1
            end
        end
    else
        self.ball_q_x = self.ball_q_x + self.ball_q_vx
        local cur_bx = I.i(self.ball_q_x)
        if math.abs(wx - cur_bx) > 30 then
            if wx > cur_bx then
                self.ball_q_x = (wx - 30) * 256
            else
                self.ball_q_x = (wx + 30) * 256
            end
        end
    end

    if I.i(self.ball_q_y) > wy + 4 then
        self.ball_q_y = (wy + 4) * 256
    end

    return trigger
end

-- Exact port of Seesaw_UpdateWaiting: idle board collision check.
local function check_idle_board(self, side_flag)
    local spr = self.spr
    local wx = self.world_x
    local wy = self.world_y
    local trigger = 0
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 1, 2 do
        local p = (i == 1) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            local coll = spr:collide_rect(p, 0, 0, 0, wx, wy)
            if coll == 0 then
                if self.on_board[i] then
                    if spr:is_player_standing(p) then
                        p.standing_on_object = false
                    end
                    self.on_board[i] = false
                end
            else
                local enter_board = false
                if not spr:is_player_standing(p) then
                    if side_flag ~= 0 and (coll & 0x80000) ~= 0 then
                        if (p.keys & DPAD_RIGHT) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        p.x_q = p.x_q + I.s16(coll & 0xFF00)
                        p.ground_speed_q = 0
                        p.speed_x_q = 0
                    elseif side_flag == 0 and (coll & 0x40000) ~= 0 then
                        if (p.keys & DPAD_LEFT) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        p.x_q = p.x_q + I.s16(coll & 0xFF00)
                        p.ground_speed_q = 0
                        p.speed_x_q = 0
                    else
                        if check_land_on_board(self, p) then
                            self.on_board[i] = true
                            attach_player(spr, p, false)
                            if (p.move_state & MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
                                p:set_state("tag.hold_walk")
                            else
                                p:set_state("shared.ground")
                            end
                            enter_board = true
                        end
                    end
                else
                    enter_board = true
                end

                if enter_board and self.on_board[i] then
                    local px = I.i(p.x_q)
                    if (side_flag ~= 0 and wx > px) or (side_flag == 0 and wx < px) then
                        local saved_vy = p.speed_y_q
                        local saved_y = p.y_q
                        if (spr:collide_solid(p, 0, wx, wy) & 0x10000) ~= 0 then
                            p.move_state = p.move_state | MOVE_FLAG_IN_AIR
                            p.speed_y_q = saved_vy
                            p.y_q = saved_y
                            trigger = 1
                        end
                        if (spr:collide_player(p, 0, 0, wx, wy) and spr:is_player_standing(p))
                            or ((p.move_state & MOVE_FLAG_IN_AIR) ~= 0 and p.speed_y_q > 0) then
                            trigger = trigger | snap_player_to_board(self, p, 0x30)
                        else
                            spr:detach_player(p)
                        end
                    else
                        if snap_player_to_board(self, p, 0x30) == 0 then
                            local ms = p.move_state
                            local keep_air = (((ms & MOVE_FLAGS_JUMPING) ~= MOVE_FLAGS_JUMPING) or p.speed_y_q <= 0)
                                and (ms & MOVE_FLAG_IN_AIR) ~= 0
                                and (terrain_probe_simple_v(I.i(p.y_q), I.i(p.x_q), p.layer, 8) <= 4
                                    or ((ms & MOVE_FLAG_IN_AIR) ~= 0 and p.speed_y_q < 0))
                            spr:detach_player(p)
                            if not keep_air then
                                p.move_state = p.move_state & ~MOVE_FLAG_IN_AIR
                            end
                        end
                    end
                end
            end
        end
    end

    trigger = trigger | update_ball(self, side_flag, 0)
    return trigger
end

-- Exact port of Seesaw_UpdateSwinging: tilting board collision & launch.
local function update_tilting_board(self, side_flag)
    local spr = self.spr
    local wx = self.world_x
    local wy = self.world_y
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 1, 2 do
        local p = (i == 1) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            local coll = spr:collide_rect(p, 0, 0, 0, wx, wy)
            if coll == 0 then
                if self.on_board[i] then
                    if spr:is_player_standing(p) then
                        p.standing_on_object = false
                    end
                    self.on_board[i] = false
                end
            else
                local enter_board = false
                if not spr:is_player_standing(p) then
                    if side_flag ~= 0 and (coll & 0x80000) ~= 0 then
                        if (p.keys & DPAD_RIGHT) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        p.x_q = p.x_q + I.s16(coll & 0xFF00)
                        p.ground_speed_q = 0
                        p.speed_x_q = 0
                    elseif side_flag == 0 and (coll & 0x40000) ~= 0 then
                        if (p.keys & DPAD_LEFT) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                        p.x_q = p.x_q + I.s16(coll & 0xFF00)
                        p.ground_speed_q = 0
                        p.speed_x_q = 0
                    else
                        if check_land_on_board(self, p) then
                            self.on_board[i] = true
                            attach_player(spr, p, false)
                            if (p.move_state & MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
                                p:set_state("tag.hold_walk")
                            else
                                p:set_state("shared.ground")
                            end
                            enter_board = true
                        end
                    end
                else
                    enter_board = true
                end

                if enter_board and self.on_board[i] then
                    local px = I.i(p.x_q)
                    local launch_side = (side_flag ~= 0 and wx < px) or (side_flag == 0 and wx > px)
                    if launch_side then
                        if snap_player_to_board(self, p, 0x30) == 1 then
                            spr:detach_player(p)
                            local dist_x = math.abs(I.i(p.x_q) - wx)
                            p.speed_y_q = I.s16(I.asr(-(dist_x << 10), 5) - 1280)
                            p.launched_into_air = true
                            p:set_state("launched_air")
                            OBJ.player_play_song(p, "se.waggle_coil")
                        end
                    else
                        if spr:is_player_standing(p) then
                            p.y_q = p.y_q + 4096 -- Q(16)
                            if snap_player_to_board(self, p, 0x30) == 0 then
                                p.y_q = p.y_q - 4096
                                spr:detach_player(p)
                            end
                        end
                    end
                end
            end
        end
    end

    update_ball(self, side_flag, 1)
end

-- Exact port of Seesaw_Display: draw board + counterweight ball or cull.
local function draw_or_destroy(self)
    local wx = self.world_x
    local wy = self.world_y
    if not COL.is_world_pt_active(wx, wy) then
        self:despawn(true)
        return
    end

    local spr = self.spr
    local ang = self.angle & 0x3FF
    spr.flip_h = (ang <= 0x200)

    local abs_ang = (ang > 0x200) and (0x400 - ang) or ang
    local variant = 0
    if abs_ang > 27 then
        variant = (abs_ang < 56) and 1 or 2
    end

    spr.variant = variant
    spr.x = wx
    spr.y = wy
    spr:update()
    spr:display(wx, wy)

    local bx = I.i(self.ball_q_x)
    local by = I.i(self.ball_q_y)
    self.spr_ball.x = bx
    self.spr_ball.y = by
    self.spr_ball:display(bx, by)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.world_x = ix
        self.world_y = iy
        self.on_board = { false, false }

        local s4 = I.u8(props.u4 or 0)
        local init_a = (s4 ~= 0)
        if init_a then
            self.state = "init_a"
            self.angle = 84
            self.ball_q_x = (ix + 24) * 256
        else
            self.state = "init_b"
            self.angle = 1024 - 84
            self.ball_q_x = (ix - 24) * 256
        end
        self.ball_q_y = (iy + 5) * 256
        self.ball_q_vx = 0
        self.ball_q_vy = 0

        local zone = sa3.stage.zone or 0
        local anim = props.anim or ((zone == 6) and "seesaw_3" or "seesaw_1")
        self.spr = self:add_sprite({
            anim = anim,
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
        self.spr_ball = self:add_sprite({
            anim = anim,
            variant = 3,
            priority = 1,
            oam_order = 23,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        if self.state == "init_a" then
            if check_idle_board(self, 1) ~= 0 then
                self.state = "tilt_to_b"
            end
            draw_or_destroy(self)
        elseif self.state == "init_b" then
            if check_idle_board(self, 0) ~= 0 then
                self.state = "tilt_to_a"
            end
            draw_or_destroy(self)
        elseif self.state == "tilt_to_b" then
            update_tilting_board(self, 1)
            self.angle = (self.angle - 20) & 0x3FF
            if self.angle > 512 and self.angle < 940 then
                self.angle = 940
                self.state = "init_b"
            end
            draw_or_destroy(self)
        else
            update_tilting_board(self, 0)
            self.angle = (self.angle + 20) & 0x3FF
            if self.angle > 84 and self.angle < 512 then
                self.angle = 84
                self.state = "init_a"
            end
            draw_or_destroy(self)
        end
    end,
}
