-- Trampoline (SP 041..042).
-- 1:1 GBA parity port of src/game/sa3/interactables/trampoline.c.

local TILE_WIDTH = 8
local TRAMPOLINE_REBOUND_MIN = 3 * 256
local TRAMPOLINE_REBOUND_MAX = 8 * 256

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
    anim = "trampoline",
    sound = "se.trampoline",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local kind = ((props and props.kind) == "trampoline_b" or (props and props.index) == 42) and 3 or 0
        local s0 = (props and props.s0) or 0
        local s1 = (props and props.s1) or 0
        local u2 = (props and props.u2) or 0
        local u3 = (props and props.u3) or 0
        local u4 = (props and props.u4) or 0

        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        self.qx = wx * 256
        self.qy = wy * 256
        self.kind = kind
        self.phase = compute_initial_phase(kind, wx, wy, s0, s1, u2, u3)
        self.speed_mul = sa3.objects.first_set_bit(u4, 6) + 1

        local q_top = self.qy + (s1 * TILE_WIDTH) * 256
        local q_left = self.qx + (s0 * TILE_WIDTH) * 256
        self.q_half_h = (u3 * 4) * 256
        self.q_half_w = (u2 * 4) * 256
        self.q_mid_x = q_left + self.q_half_w
        self.q_mid_y = q_top + self.q_half_h

        self.sprite = self:add_sprite({
            anim = cfg.anim or "trampoline",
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
        local prev_qx = self.qx
        local prev_qy = self.qy
        update_platform_pos(self)

        local dqx = prev_qx - self.qx
        local dqy = prev_qy - self.qy
        local wx = sa3.int.i(self.qx)
        local wy = sa3.int.i(self.qy)

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner
        local result = 0

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - dqx
                    p.y_q = (p.y_q + 2 * 256) - dqy
                    result = result | (1 << i)
                end

                if sa3.collision.is_player_active(p) then
                    local spd_y = p.speed_y_q
                    local mask = spr:collide_solid(p, 0, wx, wy)
                    if (mask & 0x10000) ~= 0 then
                        if spd_y > TRAMPOLINE_REBOUND_MIN then
                            result = result | 0x80
                        end
                        p.y_q = p.y_q + sa3.int.s8(mask & 0xFF) * 256
                        result = result | (1 << i)
                    end
                end
            end
        end

        if (result & 0x80) ~= 0 then
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and (result & (1 << i)) ~= 0 then
                    local spd = math.abs(p.speed_y_q)
                    spr:detach_player(p)
                    p.launched_into_air = true
                    p:set_state("trampoline_bounce")

                    local bounce = spd + sa3.int.asr(spd, 3)
                    if bounce < TRAMPOLINE_REBOUND_MIN then
                        bounce = TRAMPOLINE_REBOUND_MIN
                    elseif bounce > TRAMPOLINE_REBOUND_MAX then
                        bounce = TRAMPOLINE_REBOUND_MAX
                    end
                    p.speed_y_q = -bounce
                    sa3.objects.player_play_song(p, cfg.sound or "se.trampoline")
                end
            end
            spr.variant = 1
            spr:reset()
        end

        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        if not sa3.collision.is_pt_or_screen_active(sa3.int.s16(sa3.int.i(self.q_mid_x)), sa3.int.s16(sa3.int.i(self.q_mid_y)), sx, sy) then
            self:despawn(true)
            return
        end

        if spr:update() and spr.variant ~= 0 then
            spr:display(wx, wy)
            spr.variant = 0
            spr:reset()
            return
        end
        spr:display(wx, wy)
    end,
}
