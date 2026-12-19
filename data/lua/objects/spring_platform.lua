-- Moving Spring Platform (SP 132..133).
-- 1:1 GBA parity port of src/game/sa3/interactables/spring_platform.c.

local TILE_WIDTH = 8

local BOOST_ANIMS = {
    [168] = true, [184] = true, [204] = true, [230] = true,
    [254] = true, [255] = true, [256] = true, [258] = true,
    [259] = true, [260] = true,
}

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

local function is_boost_anim(p)
    local anim = p.anim_state
    return BOOST_ANIMS[anim] or (anim == 213 and p.anim_step == 1)
end

-- Exact port of platform_shared.c:PlatformShared_ComputePhase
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

-- Exact port of platform_shared.c:PlatformShared_UpdatePosition
local function update_platform_pos(self)
    local theta
    if self.speed_mul ~= 0 then
        theta = (self.phase + self.speed_mul * sa3.stage.timer) & 0x3FF
    else
        theta = ((sa3.stage.timer + (self.phase >> 2)) % 256) * 4
    end
    local s = sa3.int.sin(theta)
    self.qx = self.q_mid_x + sa3.int.asr(self.q_half_w * s, 14)
    self.qy = self.q_mid_y + sa3.int.asr(self.q_half_h * s, 14)
end

return {
    anim = "spring_platform_4",
    anim_zone6 = "spring_platform_6",
    sound = "se.spring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local kind = ((props and props.kind) == "spring_platform_b" or (props and props.index) == 133) and 3 or 0
        local s0 = (props and props.s0) or 0
        local s1 = (props and props.s1) or 0
        local u2 = (props and props.u2) or 0
        local u3 = (props and props.u3) or 0
        local u4 = (props and props.u4) or 0

        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        self.some_x = wx
        self.some_y = wy
        self.qx = wx * 256
        self.qy = wy * 256
        self.kind = kind
        self.phase = compute_initial_phase(kind, wx, wy, s0, s1, u2, u3)

        local q_top = self.qy + (s1 * TILE_WIDTH) * 256
        local q_left = self.qx + (s0 * TILE_WIDTH) * 256
        self.q_half_h = (u3 * 4) * 256
        self.q_half_w = (u2 * 4) * 256
        self.q_mid_x = q_left + self.q_half_w
        self.q_mid_y = q_top + self.q_half_h

        self.speed_mul = sa3.objects.first_set_bit(u4, 5) + 1
        self.strength_tier = (u4 >> 6) & 0xF
        self.y_flipped = (u4 >> 5) & 1

        local zone = sa3.stage and sa3.stage.zone or 0
        local anim_name = (zone == 3) and (cfg.anim or "spring_platform_4") or (cfg.anim_zone6 or "spring_platform_6")

        self.sprite = self:add_sprite({
            anim = anim_name,
            variant = 0,
            flip_v = (self.y_flipped ~= 0),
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
        update_platform_pos(self)

        local wx = sa3.int.i(self.qx)
        local wy = sa3.int.i(self.qy)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p and sa3.collision.is_player_active(p) then
                local boosted = false
                if is_boost_anim(p) and spr:collide_player(p, 1, 1, wx, wy) then
                    boosted = true
                end

                if boosted or spr:collide_player(p, 1, boosted and 1 or 0, wx, wy) then
                    if spr.variant == 0 then
                        spr.variant = 1
                    end
                    if boosted then
                        p:set_state("spring_launch_boosted")
                    else
                        p:set_state("spring_platform_launch")
                    end
                    p.gimmick_arg = (self.y_flipped << 4) | (self.strength_tier & 0xF)
                    sa3.objects.player_play_song(p, cfg.sound or "se.spring")
                else
                    local res = spr:collide_rect(p, 0, 0, 1, wx, wy)
                    if (res & 0x20000) ~= 0 then
                        if p.gravity_flipped then
                            p.y_q = p.y_q - 4 * 256 + q8_low(res)
                        else
                            p.y_q = p.y_q + 4 * 256 + q8_low(res)
                        end
                        p.speed_y_q = 0
                        local a0 = p.anim_state
                        if a0 == 238 or a0 == 239 or a0 == 244 or a0 == 245 then
                            sa3.collision.player_terrain_snap(p)
                            p:set_anim("fall")
                            p:set_state("shared.airborne_keep_anim")
                            p:run_state()
                        end
                    end

                    if (res & 0xC0000) ~= 0 then
                        if (p.move_state & 0x40004) == 0x40000 then
                            local dx = math.abs(wx - sa3.int.i(p.x_q))
                            if dx < 13 and p.interactive then
                                p:kill()
                            end
                        else
                            p.x_q = p.x_q + q8_high(res)
                        end

                        if sa3.collision.player_crush_left(p) < 0 then
                            if p.interactive then p:kill() end
                        elseif sa3.collision.player_crush_right(p) < 0 then
                            if p.interactive then p:kill() end
                        end
                        p.speed_x_q = 0
                    end
                end
            end
        end

        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        if not sa3.collision.is_pt_or_screen_active(self.some_x, self.some_y, sx, sy) then
            self:despawn(true)
            return
        end

        -- PlatformShared_Draw
        spr:update()
        local vw = sa3.camera.view_width or 240
        local vh = sa3.camera.view_height or 160
        if sx > -31 and sx < vw + 32 and sy > -32 and sy < vh + 32 then
            spr:display(wx, wy)
        end

        if spr.variant == 1 and spr.anim_over then
            spr.variant = 0
        end
    end,
}
