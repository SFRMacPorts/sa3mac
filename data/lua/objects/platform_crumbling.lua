-- Crumbling stage platform (id "platform_crumbling", vanilla ids 069..070).
-- 1:1 GBA parity with platform_crumbling.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local ZONE_ANIMS = {
    [0] = "platform_crumbling_1",
    [1] = "platform_crumbling_2",
    [2] = "platform_crumbling_3",
    [3] = "platform_crumbling_4",
    [4] = "platform_crumbling_5",
    [5] = "platform_crumbling_6",
    [6] = "platform_crumbling_7",
}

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

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local kind = props.shared_kind
        if kind == nil then
            kind = (props.index == 70 or props.kind == "b") and 3 or 0
        end

        self.s0 = I.s8(props.s0 or 0)
        self.s1 = I.s8(props.s1 or 0)
        self.u2 = I.u8(props.u2 or 0)
        self.u3 = I.u8(props.u3 or 0)
        local u4 = I.u8(props.u4 or 0)

        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.spawn_ix = ix
        self.spawn_iy = iy

        -- Matches GBA quirk: qWorldX/Y start as pixel values before first update.
        self.q_x = ix
        self.q_y = iy
        self.phase_offset = compute_initial_phase(kind, ix, iy, self.s0, self.s1, self.u2, self.u3)
        self.theta = 0
        self.shared_kind = kind

        local speed_multiplier = 7
        for bit = 0, 5 do
            if (u4 & (1 << bit)) ~= 0 then
                speed_multiplier = bit + 1
                break
            end
        end
        self.speed_multiplier = speed_multiplier
        self.crumble_timer = 0
        self.is_crumbling = false

        local zone = sa3.stage.zone or 0
        local anim = props.anim or ZONE_ANIMS[zone]
        if anim ~= nil then
            self.spr = self:add_sprite({
                anim = anim,
                variant = props.variant or 0,
                priority = 1,
                oam_order = 24,
                auto_update = false,
                update_on_spawn = true,
            })
        end
    end,

    on_update = function(self)
        local spr = self.spr
        if spr == nil then
            self:despawn(true)
            return
        end

        local q_origin_x = self.spawn_ix * 256
        local q_origin_y = self.spawn_iy * 256
        local timer = OBJ.get_stage_field("timer")

        if self.speed_multiplier ~= 0 then
            self.theta = (timer * self.speed_multiplier + self.phase_offset) & 1023
        else
            self.theta = ((timer + (self.phase_offset // 4)) % 256) * 4
        end

        local q_top = q_origin_y + (self.s1 * 8) * 256
        local q_rel_mid_y = (self.u3 * 4) * 256
        local q_left = q_origin_x + (self.s0 * 8) * 256
        local q_rel_mid_x = (self.u2 * 4) * 256
        local q_mid_x = q_left + q_rel_mid_x
        local q_mid_y = q_top + q_rel_mid_y

        local prev_x = self.q_x
        local prev_y = self.q_y
        local sv = I.sin(self.theta)
        self.q_x = q_mid_x + I.asr(q_rel_mid_x * sv, 14)
        self.q_y = q_mid_y + I.asr(q_rel_mid_y * sv, 14)

        local dx = prev_x - self.q_x
        local dy = prev_y - self.q_y

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        local stood_on = false
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - dx
                    p.y_q = p.y_q + 1024 - dy
                    stood_on = true
                end

                if not self.is_crumbling then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(res << 8)
                    end
                elseif spr:is_player_standing(p) then
                    spr:detach_player(p)
                end
            end
        end

        if stood_on or self.is_crumbling then
            if self.crumble_timer < 64 then
                self.crumble_timer = self.crumble_timer + 1
            end
            if self.crumble_timer > 48 then
                self.is_crumbling = true
            end
        else
            if self.crumble_timer > 0 then
                self.crumble_timer = self.crumble_timer - 1
            end
        end

        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        if not COL.is_pt_or_screen_active(self.spawn_ix, self.spawn_iy, sx, sy) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        local variant = self.crumble_timer >> 2
        if variant < 4 then
            variant = 0
        else
            variant = variant - 4
        end

        if variant < 12 then
            spr.x = wx
            spr.y = wy
            spr.variant = variant
            spr:update()
            spr:display(wx, wy)
        end
    end,
}
