-- Standard moving / falling / solid stage platform (id "platform", vanilla SP 016..027, MP 008..011).
-- 1:1 GBA parity with platform.c + platform_shared.c using Q24.8 fixed-point math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_FACING_LEFT = 0x00000001
local MOVE_FLAG_SPINNING = 0x00000002
local MOVE_FLAG_IN_AIR = 0x00000004
local MOVE_FLAGS_JUMPING = 0x00000006
local MOVE_FLAG_PUSHING = 0x00000040
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20
local PLAY_MODE_MP_ONE_CART = 7
local ACT_SLOT_HUB_AREA = 2
local ACT_SLOT_BONUS_ENEMIES = 9

local SOLID_ANIMS = {
    [0] = { "platform_1_1", 1 },
    [1] = { "platform_wide_2_1", 0 },
    [2] = { "platform_square_3", 0 },
    [3] = { "platform_square_4", 0 },
    [4] = { "platform_ts", 0 },
    [5] = { "platform_boss_6", 1 },
    [6] = { "platform_ca", 1 },
    [7] = { "platform_tall_2_1", 0 },
}

local NORMAL_ANIMS = {
    [0] = { "platform_1_1", 0 },
    [1] = { "platform_2", 0 },
    [2] = { "platform_crumbling_3_idle", 0 },
    [3] = { "platform_4_1", 0 },
    [4] = { "platform_5_1", 0 },
    [5] = { "platform_boss_6", 0 },
    [6] = { "platform_ca", 0 },
}

local MP_VARIANTS = {
    [8] = { 0, 0 },
    [9] = { 0, 3 },
    [10] = { 1, 0 },
    [11] = { 1, 3 },
}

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

-- Exact port of Terrain_MeasureTileDistance(y, x, layer, step, Terrain_ProbeTileAlongY).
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

-- Exact port of PlatformShared_ComputePhase (platform_shared.c).
local function compute_initial_phase(kind, world_x, world_y, s0, s1, u2, u3)
    if u2 == 0 and u3 == 0 then
        return 0
    end
    local vertical, half_px, r1, r0
    if u3 < u2 then
        half_px = u2 * 4
        r1 = world_x
        r0 = world_x + s0 * 8
        vertical = false
    else
        half_px = u3 * 4
        r1 = world_y
        r0 = world_y + s1 * 8
        vertical = true
    end
    if half_px == 0 then
        return 0
    end
    local r2 = I.s16(I.div((r1 - (r0 + half_px)) * 16384, half_px))
    if r2 >= 0 then
        local i = 0
        while i < 256 and r2 > I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return 512 - i
        elseif kind == 1 then
            return vertical and i or (512 - i)
        elseif kind == 2 then
            return (not vertical) and i or (512 - i)
        else
            return i
        end
    else
        local i = 512
        while i < 768 and r2 < I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return i
        elseif kind == 1 then
            return (not vertical) and i or (1536 - i)
        elseif kind == 2 then
            return vertical and i or (1536 - i)
        elseif kind == 3 then
            return 1536 - i
        end
    end
    return 0
end

-- Exact port of PlatformShared_UpdatePosition (platform_shared.c).
local function update_shared_pos(self)
    local timer = OBJ.get_stage_field("timer")
    local speed_multiplier = self.speed_multiplier
    local theta = self.phase
    if speed_multiplier ~= 0 then
        theta = (theta + speed_multiplier * timer) & 1023
    else
        theta = ((timer + (theta >> 2)) % 256) * 4
    end
    local sv = I.sin(theta)
    self.q_x = self.q_mid_x + I.asr(self.q_half_w * sv, 14)
    self.q_y = self.q_mid_y + I.asr(self.q_half_h * sv, 14)
end

-- Exact port of MovingPlatform_DestroyIfOffscreen (platform.c): cull only when BOTH spawn and current positions are out of cam range.
local function check_cull(self)
    local cam_x = sa3.camera.x
    local cam_y = sa3.camera.y
    local cur_sx = I.i(self.q_x) - cam_x
    local cur_sy = I.i(self.q_y) - cam_y
    if not COL.is_pt_or_screen_active(self.spawn_ix, self.spawn_iy, cur_sx, cur_sy) then
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil
        if p0 ~= nil then self.spr:detach_player(p0) end
        if p1 ~= nil then self.spr:detach_player(p1) end
        self:despawn(true)
        return true
    end
    return false
end

-- Exact port of PlatformShared_Draw (platform_shared.c).
local function draw_shared(self)
    local wx = I.i(self.q_x)
    local wy = I.i(self.q_y)
    self.x = wx
    self.y = wy
    local spr = self.spr
    spr.x = wx
    spr.y = wy
    spr:update()
    local sx = wx - sa3.camera.x
    local sy = wy - sa3.camera.y
    local vw = sa3.camera.view_width or 240
    local vh = sa3.camera.view_height or 160
    if sx > -31 and sx < vw + 32 and sy > -32 and sy < vh + 32 then
        spr:display(wx, wy)
    end
end

local function is_death_crush_anim(anim0)
    return anim0 == 238 or anim0 == 239 or anim0 == 244 or anim0 == 245
end

local function get_sp_players()
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil
    return p0, p1
end

local function resolve_falling_player_collision(self, p, res)
    local single_pak = (sa3.stage.game_mode == PLAY_MODE_MP_ONE_CART)
    if (res & 0x10000) ~= 0 then
        p.y_q = p.y_q + I.s16(res << 8)
        p.angle = 0
        if COL.player_crush_up(p) < 0 and COL.is_player_interactive(p) then
            p:kill()
        end
    elseif self.solid_all_sides and (res & 0x20000) ~= 0 then
        if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
            p.y_q = p.y_q - 1024 + I.s16(res << 8)
        else
            p.y_q = p.y_q + 1024 + I.s16(res << 8)
        end
        p.speed_y_q = 0
        if not single_pak then
            if COL.player_crush_down(p) < 0 then
                if COL.is_player_interactive(p) then
                    p:kill()
                end
            elseif is_death_crush_anim(p.anim_state) then
                COL.player_terrain_snap(p)
                p:set_anim("fall")
                p:set_state("shared.airborne_keep_anim")
                p:run_state()
            end
        end
    end

    if self.solid_all_sides and (res & 0xC0000) ~= 0 then
        local dx_q = I.s16(res & 0xFF00)
        p.x_q = p.x_q + dx_q
        p.speed_x_q = 0

        local facing_left = (p.move_state & MOVE_FLAG_FACING_LEFT) ~= 0
        if ((res & 0x40000) ~= 0 and facing_left) or ((res & 0x80000) ~= 0 and not facing_left) then
            p.ground_speed_q = 0
        end

        if is_death_crush_anim(p.anim_state) and COL.is_player_interactive(p) then
            p:kill()
        end

        if COL.player_crush_left(p) < 0 and COL.is_player_interactive(p) then
            p:kill()
        end

        if COL.player_crush_right(p) < 0 and COL.is_player_interactive(p) then
            p:kill()
        end
    end
end

local function update_idle(self)
    local spr = self.spr
    local prev_x = self.q_x
    local prev_y = self.q_y

    update_shared_pos(self)

    local q_dx = prev_x - self.q_x
    local q_dy = prev_y - self.q_y
    local q_init_dy = q_dy

    local rider_state = 0
    local single_pak = (sa3.stage.game_mode == PLAY_MODE_MP_ONE_CART)
    local p0, p1 = get_sp_players()

    for i = 0, 1 do
        if (not single_pak) or (i == 0) then
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - q_dx
                    if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                        q_dy = q_dy + 1024
                    else
                        q_dy = q_dy - 1024
                    end
                    p.y_q = p.y_q - q_dy
                    rider_state = 1

                    if self.falls_on_ride then
                        -- MovingPlatform_BeginFall
                        self.rider_frames = 0
                        if check_cull(self) then
                            return
                        end
                        self.state = "falling_1"
                    end
                elseif rider_state == 0 then
                    rider_state = -1
                end

                local res = spr:collide_solid(p, 0, I.i(self.q_x), I.i(self.q_y))

                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                    p.speed_y_q = 0
                    p.angle = 0

                    if not single_pak then
                        if (rider_state == 1 and q_init_dy > 512) or (rider_state ~= 1 and q_init_dy > 0) then
                            if COL.player_crush_up(p) < 0 and COL.is_player_interactive(p) then
                                p:kill()
                            end
                        end
                    end
                elseif self.solid_all_sides then
                    if (res & 0x20000) ~= 0 then
                        local q_off_y = (res & 0xFF00) * 256
                        if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                            local pad = (rider_state == 1) and 1536 or 1024
                            p.y_q = p.y_q - pad + q_off_y
                        else
                            local pad = (rider_state == 1) and 1536 or 1024
                            p.y_q = p.y_q + pad + q_off_y
                            if (rider_state == 1 and q_init_dy < 512) or (rider_state ~= 1 and q_init_dy < 0) then
                                p.y_q = p.y_q - q_init_dy
                            end
                        end

                        if (rider_state == 1 and q_init_dy < 512) or (rider_state ~= 1 and q_init_dy < 0) then
                            p.speed_y_q = -q_init_dy
                        else
                            p.speed_y_q = 0
                        end

                        if COL.is_player_interactive(p) and not single_pak then
                            if COL.player_crush_down(p) < 0 then
                                p:kill()
                            elseif (p.move_state & MOVE_FLAG_IN_AIR) == 0 then
                                COL.player_terrain_snap(p)
                                p:set_anim("fall")
                                p:set_state("shared.airborne_keep_anim")
                                p:run_state()
                            end
                        end
                    end

                    if (res & 0xC0000) ~= 0 then
                        local dx_q = I.s16(res & 0xFF00)
                        p.x_q = p.x_q + dx_q

                        local facing_left = (p.move_state & MOVE_FLAG_FACING_LEFT) ~= 0
                        if ((res & 0x40000) ~= 0 and facing_left) or ((res & 0x80000) ~= 0 and not facing_left) then
                            if (p.move_state & MOVE_FLAGS_JUMPING) ~= 0 then
                                p.speed_x_q = 0
                                p.ground_speed_q = 0
                                if COL.player_sensor(3, p) < 0 then
                                    p.y_q = p.y_q - 2304
                                    if facing_left then
                                        p.x_q = p.x_q + 4096
                                    else
                                        p.x_q = p.x_q - 4096
                                    end
                                end
                            elseif not (p:has_capability("can_glide") and p:anim_is("glide")) then
                                if (res & 0x40000) ~= 0 and (p.keys & DPAD_LEFT) ~= 0 then
                                    p.x_q = p.x_q - ((q_dx ~= 0) and 512 or 256)
                                    p.ground_speed_q = -q_dx
                                    p.move_state = p.move_state | MOVE_FLAG_PUSHING
                                elseif (res & 0x80000) ~= 0 and (p.keys & DPAD_RIGHT) ~= 0 then
                                    p.x_q = p.x_q + ((q_dx ~= 0) and 512 or 256)
                                    p.ground_speed_q = -q_dx
                                    p.move_state = p.move_state | MOVE_FLAG_PUSHING
                                else
                                    p.ground_speed_q = 0
                                end
                            end
                        end

                        if is_death_crush_anim(p.anim_state) then
                            p:kill()
                        end

                        if COL.player_crush_left(p) < 0 or COL.player_crush_right(p) < 0 then
                            if COL.is_player_interactive(p) then
                                p:kill()
                            end
                        end
                    end
                end
            end
        end
    end

    if rider_state ~= 0 then
        if rider_state == 1 and self.rider_frames < 16 then
            self.rider_frames = self.rider_frames + 1
        elseif rider_state == -1 and self.rider_frames > 0 then
            self.rider_frames = self.rider_frames - 1
        end
    end

    local q_dip = I.asr(I.sin(self.rider_frames * 16), 5)
    self.q_y = self.q_y + q_dip

    if not check_cull(self) then
        draw_shared(self)
    end
end

local function update_falling_1(self)
    local spr = self.spr
    local prev_y = self.q_y
    self.q_y = prev_y + self.rider_frames * 42
    self.rider_frames = (self.rider_frames + 1) & 0xFF
    local q_dy = prev_y - self.q_y

    local p0, p1 = get_sp_players()
    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
            if spr:is_player_standing(p) then
                p.y_q = p.y_q - q_dy * 2
                collide_air_apply(p)
            end
            local res = spr:collide_solid(p, 0, I.i(self.q_x), I.i(self.q_y))
            resolve_falling_player_collision(self, p, res)
        end
    end

    if check_cull(self) then
        return
    end

    if self.lands_on_terrain then
        local dist = terrain_probe_simple_v(I.i(self.q_y), I.i(self.q_x), 1, 8)
        if dist <= 0 then
            self.q_y = self.q_y - dist * 256
            self.rider_frames = 0xFF
            self.state = "falling_2"
        end
    end

    draw_shared(self)

    if self.rider_frames >= 30 and self.rider_frames ~= 0xFF then
        self.state = "falling_2"
    end
end

local function update_falling_2(self)
    local spr = self.spr
    local prev_y = self.q_y
    if self.rider_frames ~= 0xFF then
        self.q_y = prev_y + self.rider_frames * 42
        self.rider_frames = (self.rider_frames + 1) & 0xFF
    end
    local q_dy = prev_y - self.q_y

    local p0, p1 = get_sp_players()
    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
            if spr:is_player_standing(p) then
                p.y_q = p.y_q - q_dy
                collide_air_apply(p)
            end
            local res = spr:collide_solid(p, 0, I.i(self.q_x), I.i(self.q_y))
            resolve_falling_player_collision(self, p, res)
        end
    end

    if check_cull(self) then
        return
    end

    if self.lands_on_terrain and self.rider_frames ~= 0xFF then
        local _, _, _, b = spr:box(0)
        local hb_bottom = b and (math.floor(b) - math.floor(spr.y)) or 0
        local dist = terrain_probe_simple_v(I.i(self.q_y) + hb_bottom, I.i(self.q_x), 1, 8)
        if dist <= 0 then
            self.q_y = self.q_y + dist * 256
            self.rider_frames = 0xFF
        end
    end

    draw_shared(self)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local kind_a = props.kind_a
        local shared_kind = props.shared_kind
        if kind_a == nil or shared_kind == nil then
            local idx = props.index or 16
            if props.mp and MP_VARIANTS[idx] then
                kind_a = kind_a or MP_VARIANTS[idx][1]
                shared_kind = shared_kind or MP_VARIANTS[idx][2]
            elseif idx >= 16 and idx <= 27 then
                local off = idx - 16
                kind_a = kind_a or (off // 4)
                shared_kind = shared_kind or (off % 4)
            else
                kind_a = kind_a or 0
                shared_kind = shared_kind or 0
            end
        end

        local s0 = I.s8(props.s0 or 0)
        local s1 = I.s8(props.s1 or 0)
        local u2 = I.u8(props.u2 or 0)
        local u3 = I.u8(props.u3 or 0)
        local u4 = I.u8(props.u4 or 0)

        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.spawn_ix = ix
        self.spawn_iy = iy
        self.q_x = ix * 256
        self.q_y = iy * 256

        self.phase = compute_initial_phase(shared_kind, ix, iy, s0, s1, u2, u3)
        self.shared_kind = shared_kind
        self.rider_frames = 0
        self.style_slot = kind_a & 3

        local q_top = self.q_y + (s1 * 8) * 256
        local q_half_h = (u3 * 4) * 256
        local q_left = self.q_x + (s0 * 8) * 256
        local q_half_w = (u2 * 4) * 256
        self.q_half_h = q_half_h
        self.q_half_w = q_half_w
        self.q_mid_x = q_left + q_half_w
        self.q_mid_y = q_top + q_half_h

        local speed_multiplier = 6
        for bit = 0, 4 do
            if (u4 & (1 << bit)) ~= 0 then
                speed_multiplier = bit + 1
                break
            end
        end
        self.speed_multiplier = speed_multiplier

        local make_wood = false
        if kind_a == 0 then
            self.solid_all_sides = (u4 & 0x80) ~= 0
            self.falls_on_ride = false
            self.lands_on_terrain = false
        elseif kind_a == 1 then
            self.solid_all_sides = false
            self.falls_on_ride = true
            self.lands_on_terrain = false
        else
            self.solid_all_sides = true
            self.falls_on_ride = (u4 & 0x80) ~= 0
            self.lands_on_terrain = (u4 & 0x40) ~= 0
            make_wood = (u4 & 0x20) ~= 0
        end

        local anim, variant, mosaic = "platform_1_1", 0, false
        local game_mode = sa3.stage.game_mode
        local zone = sa3.stage.zone or 0
        local act = sa3.stage.act or 0

        if game_mode ~= PLAY_MODE_MP_ONE_CART then
            if self.style_slot == 2 then
                if act == ACT_SLOT_BONUS_ENEMIES then
                    anim, variant = "platform_bonus", 0
                elseif make_wood then
                    anim, variant = SOLID_ANIMS[7][1], SOLID_ANIMS[7][2]
                else
                    local entry = SOLID_ANIMS[zone] or SOLID_ANIMS[0]
                    anim, variant = entry[1], entry[2]
                end
            else
                if act == ACT_SLOT_BONUS_ENEMIES then
                    anim, variant = "platform_bonus", 1
                elseif act ~= ACT_SLOT_HUB_AREA then
                    local entry = NORMAL_ANIMS[zone] or NORMAL_ANIMS[0]
                    anim, variant = entry[1], entry[2]
                else
                    anim, variant = "unnamed.0965", zone
                end
            end
        else
            anim, variant, mosaic = "platform_2", 0, true
        end

        self.spr = self:add_sprite({
            anim = props.anim or anim,
            variant = props.variant or variant,
            priority = 1,
            oam_order = 24,
            mosaic = mosaic,
            auto_update = false,
        })
        self.state = "idle"
    end,

    on_update = function(self)
        if self.state == "idle" then
            update_idle(self)
        elseif self.state == "falling_1" then
            update_falling_1(self)
        else
            update_falling_2(self)
        end
    end,
}
