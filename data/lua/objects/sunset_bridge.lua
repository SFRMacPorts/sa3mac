-- Sagging multi-segment Sunset Hill rope bridge (id "sunset_bridge", vanilla id 108).
-- 1:1 GBA parity with sunset_bridge.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local COL = sa3.collision

local MAX_BRIDGE_SEGMENTS = 16
local SEGMENT_WIDTH = 24
local MOVESTATE_IN_AIR = 0x00000004

local function attach_player(spr, p)
    spr:attach_player(p, true)
end

local function position_player_on_bridge(self, p)
    local r2 = self.offset_mid * 2
    if r2 == 0 then
        return
    end
    local x = I.i(p.x_q) - self.left
    if x < 0 then
        x = 0
    end
    local sin_idx = I.s16(I.div((x * 2) * 256, r2))
    local v = I.asr(I.sin(sin_idx & 1023) * self.unk22, 6)
    local y = self.q_y + I.i(v * self.unk6c)
    p.y_q = y - p.half_height * 256
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        local s0 = I.s8(props.s0 or 0)
        local s1 = I.s8(props.s1 or 0)
        local u2 = I.u8(props.u2 or 0)
        local u3 = I.u8(props.u3 or 0)

        self.q_x = ix * 256
        self.q_y = iy * 256
        self.top = iy + s1 * 8
        self.bottom = self.top + u3 * 8
        self.left = ix + s0 * 8
        self.right = self.left + u2 * 8
        self.unk6c = 0x20
        self.unk70 = 0x20

        local width = u2 * 8
        local num_seg = width // SEGMENT_WIDTH
        if num_seg > MAX_BRIDGE_SEGMENTS then
            num_seg = MAX_BRIDGE_SEGMENTS
        end
        self.num_segments = num_seg

        self.offset_mid = u2 * 4
        self.q_mid_x = I.div((self.left + self.right) * 256, 2)
        self.unk22 = u3 * 8
        if num_seg > 1 then
            self.unk24 = 512 // (num_seg - 1)
        else
            self.unk24 = 512
        end

        -- sub_8045060: precompute per-segment sine weights
        self.weights = {}
        local r1 = 0
        for i = 1, MAX_BRIDGE_SEGMENTS do
            if i <= num_seg then
                self.weights[i] = I.asr(I.sin(I.s16(r1) & 1023) * self.unk22, 14)
                r1 = (r1 + self.unk24) & 0xFFFF
            else
                self.weights[i] = 0
            end
        end

        self.spr = self:add_sprite({
            anim = props.anim or "sunset_bridge",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        local num_seg = self.num_segments
        local rider = nil

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil then
                local hit = false
                local seg_x = self.left + (SEGMENT_WIDTH // 2)
                for j = 1, num_seg do
                    local seg_y = (self.weights[j] * self.unk70) * 256
                    if spr:collide_player(p, 0, 0, seg_x, wy + I.asr(seg_y, 16)) and p.speed_y_q >= 0 then
                        attach_player(spr, p)
                        position_player_on_bridge(self, p)
                        hit = true
                        if rider == nil then
                            rider = p
                        end
                        break
                    end
                    seg_x = seg_x + SEGMENT_WIDTH
                end

                if not hit and spr:is_player_standing(p) then
                    p.standing_on_object = false
                end
            end
        end

        if not COL.is_pt_or_screen_active(wx, wy, wx - sa3.camera.x, wy - sa3.camera.y) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        -- sub_8044F74: sag interpolation & segment rendering
        local r4
        if rider ~= nil and self.offset_mid ~= 0 then
            r4 = math.abs(rider.x_q - self.q_mid_x)
            r4 = I.div(r4, self.offset_mid)
            r4 = 256 - r4
            if r4 < 0 then r4 = 0 elseif r4 > 256 then r4 = 256 end
        else
            r4 = 0
        end

        self.unk70 = self.unk6c
        if r4 < self.unk70 then
            if rider ~= nil then
                self.unk6c = r4
            else
                self.unk6c = self.unk70 - 4
            end
        elseif r4 > self.unk70 then
            self.unk6c = self.unk70 + 4
        end

        r4 = self.unk70
        if r4 < 32 then r4 = 32 elseif r4 > 256 then r4 = 256 end

        local base_y = wy + 19
        local seg_x = self.left + (SEGMENT_WIDTH // 2)
        for j = 1, num_seg do
            spr:display(seg_x, base_y + I.i(r4 * self.weights[j]))
            seg_x = seg_x + SEGMENT_WIDTH
        end
    end,
}
