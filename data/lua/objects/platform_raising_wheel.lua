-- Raising wheel & wheel-driven platform (id "platform_raising_wheel", vanilla SP 061 wheel & 062 platform).
-- 1:1 GBA parity with platform_raising_wheel.c + platform_raising_wheel_platform.c.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_PUSHING = 0x40
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20

local PHYS_EVENT_STATES = {
    land = "shared.ground",
    land_tag_charged = "tag.hold_walk",
    land_rolling = "shared.spin_roll",
    left_ground = "shared.airborne_keep_anim",
    water_float = "knuckles.water_float",
    water_float_alt = "cream.water_float_enter",
    glide_drop = "knuckles.glide_drop",
}

local function collide_air_apply(p)
    local ev = p:collide_air()
    if ev ~= nil then
        local st = PHYS_EVENT_STATES[ev]
        if st ~= nil then
            p:set_state(st)
        end
    end
end

local function update_wheel(self)
    local spr = self.spr
    local wx = self.world_x
    local wy = self.world_y
    local p = sa3.players.get(sa3.stage.player_index)

    if p ~= nil and COL.is_player_active(p) then
        local mask = spr:collide_solid(p, 0, wx, wy)
        if mask ~= 0 then
            if (mask & 0x10000) == 0 and (mask & 0xC0000) ~= 0 then
                p.speed_x_q = 0
                p.ground_speed_q = 0
                p.x_q = p.x_q + I.s16(mask & 0xFF00)

                if (mask & 0x40000) ~= 0 and (p.keys & DPAD_LEFT) ~= 0 then
                    p.x_q = p.x_q - 256
                    p.move_state = p.move_state | MOVE_FLAG_PUSHING
                elseif (mask & 0x80000) ~= 0 and (p.keys & DPAD_RIGHT) ~= 0 then
                    p.x_q = p.x_q + 256
                    p.move_state = p.move_state | MOVE_FLAG_PUSHING
                end
            else
                p.y_q = p.y_q + I.s16((mask & 0xFF) << 8)
            end
        end

        if spr:collide_player(p, 1, 0, wx, wy) then
            local a = p.anim_state
            if a == 10 or a == 247 then
                if p:pressed("jump") or self.is_charged == 0 then
                    self.spin_power = self.max_spin_power
                    self.is_charged = 1
                    OBJ.set_stage_field("wheel_drain_speeds", 0, self.channel)
                end
            else
                self.is_charged = 0
            end
        else
            spr.speed = 0.0
        end
    end

    local raise_level = OBJ.get_stage_field("wheel_raise_levels", self.channel)
    OBJ.set_stage_field("wheel_raise_levels", I.s16(raise_level + I.asr(self.spin_power, 4)), self.channel)

    if self.spin_power ~= 0 then
        self.spin_power = self.spin_power - 2
        OBJ.play_se_loop("se.crumble") -- SFX_UNUSED_588
    end
    if self.spin_power < 0 then
        self.spin_power = 0
    end

    local spd_raw = I.asr(self.spin_power, 2)
    if spd_raw > 32 then
        spd_raw = 32
    end
    if spd_raw < 0 then
        spd_raw = 0
    end
    spr.speed = spd_raw / 16.0

    if not COL.is_world_pt_active(wx, wy) then
        local p1 = p and p.partner or nil
        if p ~= nil then spr:detach_player(p) end
        if p1 ~= nil then spr:detach_player(p1) end
        self:despawn(true)
        return
    end

    spr.x = wx
    spr.y = wy
    spr:update()
    spr:display(wx, wy)
end

local function update_platform(self)
    local spr = self.spr
    local q_origin_x = self.world_x * 256
    local q_origin_y = self.world_y * 256
    local q_top = (self.s1 * 8) * 256
    local q_left = (self.s0 * 8) * 256

    local prev_x = self.q_x
    local prev_y = self.q_y
    local progress = OBJ.get_stage_field("wheel_platform_levels", self.channel)

    self.q_x = q_origin_x + I.asr(q_left * progress, 10)
    self.q_y = q_origin_y + I.asr(q_top * progress, 10)

    local dx = prev_x - self.q_x
    local dy = prev_y - self.q_y

    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    self.x = wx
    self.y = wy

    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
            if spr:is_player_standing(p) then
                p.x_q = p.x_q - dx
                p.y_q = p.y_q - (dy - 1024)
                local dist = COL.player_sensor(3, p)
                if dist <= -6 then
                    p.y_q = p.y_q + dist * 256
                end
                collide_air_apply(p)
            end

            local res = spr:collide_solid(p, 0, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
            end

            COL.player_sensor(3, p)
        end
    end

    if (not COL.is_world_pt_active(wx, wy)) and (not COL.is_world_pt_active(self.world_x, self.world_y)) then
        if p0 ~= nil then spr:detach_player(p0) end
        if p1 ~= nil then spr:detach_player(p1) end
        self:despawn(true)
        return
    end

    spr.x = wx
    spr.y = wy
    spr:update()
    spr:display(wx, wy)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local is_platform = (props.kind == "platform") or (props.index == 62)
        self.is_platform = is_platform

        local u4 = I.u8(props.u4 or 0)
        local ch = OBJ.first_set_bit(u4, 8)
        if ch > 7 then
            ch = 7
        end
        self.channel = props.channel or ch

        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.world_x = ix
        self.world_y = iy

        if is_platform then
            self.s0 = I.s8(props.s0 or 0)
            self.s1 = I.s8(props.s1 or 0)
            -- Matches GBA quirk: qPosX/qPosY start as pixel values before first tick.
            self.q_x = ix
            self.q_y = iy
            self.spr = self:add_sprite({
                anim = props.anim or "platform_raising_wheel",
                variant = props.variant or 2,
                priority = 2,
                oam_order = 28,
                auto_update = false,
                update_on_spawn = true,
            })
        else
            self.max_spin_power = I.s16(I.s8(props.s0 or 0) * 8)
            self.spin_power = 0
            self.is_charged = 0
            self.spr = self:add_sprite({
                anim = props.anim or "platform_raising_wheel",
                variant = props.variant or 1,
                speed = 0.0,
                priority = 1,
                oam_order = 24,
                auto_update = false,
                update_on_spawn = true,
            })
        end
    end,

    on_update = function(self)
        if self.is_platform then
            update_platform(self)
        else
            update_wheel(self)
        end
    end,
}
