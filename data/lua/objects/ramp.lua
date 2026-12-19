-- Launch Ramp (SP 043, MP 012).
-- 1:1 GBA parity port of src/game/sa3/interactables/ramp.c.

-- 40-pixel ramp surface height offsets (kRampSurfaceHeights, 0-indexed 0..39).
local RAMP_HEIGHTS = {
    [0]  = 6,   [1]  = 6,   [2]  = 6,   [3]  = 6,   [4]  = 6,
    [5]  = 6,   [6]  = 6,   [7]  = 6,   [8]  = 5,   [9]  = 5,
    [10] = 5,   [11] = 4,   [12] = 4,   [13] = 4,   [14] = 3,
    [15] = 3,   [16] = 2,   [17] = 2,   [18] = 1,   [19] = 1,
    [20] = 0,   [21] = 0,   [22] = -1,  [23] = -2,  [24] = -3,
    [25] = -4,  [26] = -5,  [27] = -6,  [28] = -7,  [29] = -8,
    [30] = -9,  [31] = -10, [32] = -11, [33] = -12, [34] = -13,
    [35] = -14, [36] = -15, [37] = -16, [38] = -17, [39] = -18,
}

-- 6 launch velocity pairs (kRampLaunchSpeeds, 0-indexed 0..5).
local LAUNCH_VECS = {
    [0] = { 128, -128 },
    [1] = { 256, -192 },
    [2] = { 256, -128 },
    [3] = { 128, -192 },
    [4] = { 192, -256 },
    [5] = { 192, -192 },
}

local function launch_from_ramp(spr, p, flip_x, ramp_type, tier)
    local vec = LAUNCH_VECS[ramp_type * 3 + tier]
    local vx = vec[1]
    local vy = vec[2]
    if flip_x ~= 0 then
        vx = -vx
        p.facing_left = true
    else
        p.facing_left = false
    end
    p.standing_on_object = false
    sa3.objects.player_enter_action(p, "ramp_launch", vx, vy)
end

local function check_ramp_surface(spr, wx, wy, flip_x, p)
    if not spr:collide_player(p, 0, 0, wx, wy) then
        return false
    end
    local dx = sa3.int.i(p.x_q) - wx
    local dy = (p.half_height + sa3.int.i(p.y_q)) - wy
    local udx = (dx + 19) & 0xFFFF
    if udx > 38 then
        return false
    end
    local idx = (flip_x ~= 0) and (20 - dx) or (dx + 20)
    local surf_y = RAMP_HEIGHTS[idx]
    if surf_y == nil or surf_y > dy then
        return false
    end
    p.y_q = (wy + surf_y - p.half_height) * 256
    if p.speed_y_q > 0 then
        p.speed_y_q = 0
    end
    return true
end

local function snap_to_curve(wx, wy, flip_x, p)
    local dx = sa3.int.i(p.x_q) - wx
    if flip_x ~= 0 then
        dx = -dx
    end
    dx = dx + 20
    if dx < 0 then dx = 0 elseif dx > 39 then dx = 39 end
    local y = wy + RAMP_HEIGHTS[dx]
    p.y_q = (y - p.half_height) * 256
end

return {
    anim = "ramp",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local u4 = (props and props.u4) or 0
        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        self.ramp_type = single_pak and 0 or (u4 & 1)
        self.flip_x = (u4 >> 1) & 1

        self.sprite = self:add_sprite({
            anim = cfg.anim or "ramp",
            variant = (not single_pak and self.ramp_type ~= 0) and 0 or 1,
            flip_h = (self.flip_x ~= 0),
            mosaic = single_pak,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = false,
        })
    end,

    on_update = function(self)
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local flip_x = self.flip_x
        local ramp_type = self.ramp_type
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        -- Original ramp.c loop only checks i == 0 (leader player).
        local p = p0
        if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
            local blocked = false
            if (p.move_state & 0x24) == 0 then -- neither COLLIDING_ENT nor IN_AIR
                local res = spr:collide_rect(p, 0, 0, 0, wx, wy)
                if flip_x ~= 0 then
                    if (res & 0x80000) ~= 0 then
                        if (p.keys & 0x10) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | 0x40
                        end
                        p.x_q = p.x_q + sa3.int.s16(res & 0xFF00)
                        p.ground_speed_q = 0
                        blocked = true
                    end
                else
                    if (res & 0x40000) ~= 0 then
                        if (p.keys & 0x20) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | 0x40
                        end
                        p.x_q = p.x_q + sa3.int.s16(res & 0xFF00)
                        p.ground_speed_q = 0
                        blocked = true
                    end
                end
            end

            if not blocked then
                if not check_ramp_surface(spr, wx, wy, flip_x, p) then
                    if spr:is_player_standing(p) then
                        local px = sa3.int.i(p.x_q)
                        if p.state_step > 1 and (
                            (px < wx and flip_x ~= 0 and p.ground_speed_q < 0)
                            or (px > wx and flip_x == 0 and p.ground_speed_q > 0)
                        ) then
                            launch_from_ramp(spr, p, flip_x, ramp_type, 0)
                        elseif math.abs(px - wx) < 20 and p.speed_y_q >= 0 then
                            snap_to_curve(wx, wy, flip_x, p)
                        else
                            p.standing_on_object = false
                        end
                    end
                else
                    if not spr:is_player_standing(p) then
                        spr:attach_player(p)
                        if p.in_air then
                            p.ground_speed_q = p.speed_x_q
                        end
                        if p.tag_charged then
                            p:set_state("tag.hold_walk")
                        else
                            p:set_state("shared.run")
                        end
                    end

                    local jump_btn = sa3.stage.jump_button
                    local px = sa3.int.i(p.x_q)
                    if p.speed_y_q >= 0
                        and (p.keys_pressed & jump_btn) == 0
                        and not p.in_air
                        and spr:is_player_standing(p)
                        and math.abs(px - wx) < 20
                    then
                        snap_to_curve(wx, wy, flip_x, p)
                    end

                    if p.ground_speed_q >= 2368 then -- Q(9.25)
                        p.x_q = p.x_q - 3 * 256
                        p.y_q = p.y_q - 256
                    end

                    if (p.keys_pressed & jump_btn) ~= 0 and p.state_step > 1 then
                        local cur_px = sa3.int.i(p.x_q)
                        if flip_x == 0 then
                            if p.ground_speed_q > 0 then
                                launch_from_ramp(spr, p, flip_x, ramp_type, (wx >= cur_px) and 2 or 1)
                            end
                        else
                            if p.ground_speed_q < 0 then
                                launch_from_ramp(spr, p, flip_x, ramp_type, (wx > cur_px) and 1 or 2)
                            end
                        end
                    end
                end
            end
        end

        -- Ramp_Display
        if not sa3.collision.is_world_pt_active(wx, wy) then
            if p0 then spr:detach_player(p0) end
            if p1 then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx, wy - 2)
    end,
}
