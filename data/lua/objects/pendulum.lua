-- Pendulum (Interactable 131, Toy Kingdom / Cyber Track).
-- 1:1 port of src/game/sa3/interactables/pendulum.c.

local PEND_LEFT = 1
local PEND_RIGHT = 2
local PEND_COUNT = 2
local SEGMENTS_PER_PEND = 3
local PEND_IDLE_POS = 24 -- Q(24/256)
local PEND_MAX_POS = 256 -- Q(1.0)
local PEND_FORCE_DELTA = 2
local SE_PENDULUM_HIT = 0x25B

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.active_pend = PEND_LEFT
        self.swing_pos = { -PEND_IDLE_POS, PEND_IDLE_POS }
        self.swing_force = { -0xC0, 0 }
        self.ball_dx = { 0, 0 }
        self.ball_dy = { 0, 0 }
        self.seg_dx = { 0, 0, 0, 0, 0, 0 }
        self.seg_dy = { 0, 0, 0, 0, 0, 0 }

        local anim = (sa3.stage and sa3.stage.zone == 5) and "pendulum_cyber" or "pendulum"
        self.spr_balls = {}
        for i = 1, PEND_COUNT do
            self.spr_balls[i] = self:add_sprite({
                anim = anim,
                variant = 0,
                priority = 1,
                oam_order = 24,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        end
        self.spr_segs = {}
        for i = 1, SEGMENTS_PER_PEND * PEND_COUNT do
            self.spr_segs[i] = self:add_sprite({
                anim = anim,
                variant = 1,
                priority = 1,
                oam_order = 25,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        end
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local cam = sa3.camera

        if self.active_pend == PEND_LEFT then
            if self.swing_pos[PEND_LEFT] <= -PEND_IDLE_POS then
                self.swing_force[PEND_LEFT] = I.s16(self.swing_force[PEND_LEFT] + PEND_FORCE_DELTA)
                self.swing_pos[PEND_LEFT] = I.s16(self.swing_pos[PEND_LEFT] + 1 + I.asr(self.swing_force[PEND_LEFT], 5))
                if self.swing_pos[PEND_LEFT] < -PEND_MAX_POS then
                    self.swing_pos[PEND_LEFT] = -PEND_MAX_POS
                end
            else
                self.active_pend = PEND_RIGHT
                self.swing_force[PEND_LEFT] = 0
                self.swing_force[PEND_RIGHT] = 0xC0
                self.swing_pos[PEND_LEFT] = -PEND_IDLE_POS
                objs.play_se(SE_PENDULUM_HIT)
            end
        else
            if self.swing_pos[PEND_RIGHT] >= PEND_IDLE_POS then
                self.swing_force[PEND_RIGHT] = I.s16(self.swing_force[PEND_RIGHT] - PEND_FORCE_DELTA)
                self.swing_pos[PEND_RIGHT] = I.s16(self.swing_pos[PEND_RIGHT] + I.asr(self.swing_force[PEND_RIGHT], 5))
                if self.swing_pos[PEND_RIGHT] > PEND_MAX_POS then
                    self.swing_pos[PEND_RIGHT] = PEND_MAX_POS
                end
            else
                self.active_pend = PEND_LEFT
                self.swing_force[PEND_LEFT] = -0xC0
                self.swing_force[PEND_RIGHT] = 0
                self.swing_pos[PEND_RIGHT] = PEND_IDLE_POS
                objs.play_se(SE_PENDULUM_HIT)
            end
        end

        local delta_x = { 0, 0 }
        local delta_y = { 0, 0 }
        for i = 1, PEND_COUNT do
            local ang = self.swing_pos[i] & 1023
            local prev_x = self.ball_dx[i]
            local prev_y = self.ball_dy[i]
            self.ball_dx[i] = I.asr(I.sin(ang), 7)
            self.ball_dy[i] = I.asr(I.cos(ang), 7)
            delta_x[i] = prev_x - self.ball_dx[i]
            delta_y[i] = prev_y - self.ball_dy[i]

            local sin9 = I.asr(I.sin(ang), 9)
            local cos9 = I.asr(I.cos(ang), 9)
            for j = 1, SEGMENTS_PER_PEND do
                local idx = (i - 1) * SEGMENTS_PER_PEND + j
                self.seg_dx[idx] = sin9 * j
                self.seg_dy[idx] = cos9 * j
            end
        end

        local wx = self.wx
        local wy = self.wy
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for j = 1, 2 do
            local p = targets[j]
            if p and col.is_player_valid_role(p) and col.is_player_active(p) then
                for i = 1, PEND_COUNT do
                    local s = self.spr_balls[i]
                    if s:is_player_standing(p) then
                        p.x_q = p.x_q - delta_x[i] * 256
                        p.y_q = (p.y_q + 4 * 256) - delta_y[i] * 256
                    end
                    local mask = s:collide_solid(p, 0, self.ball_dx[i] + wx, self.ball_dy[i] + wy)
                    if (mask & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(I.shl(mask, 8))
                    end
                end
            end
        end

        -- Render & cull (sub_804C008)
        local r8 = 0
        if col.is_world_pt_active(wx, wy) then
            r8 = r8 | 1
        end
        local b1x = self.ball_dx[1] + wx
        local b1y = self.ball_dy[1] + wy
        if col.is_screen_pt_active_128(b1x - cam.x, b1y - cam.y) then
            r8 = r8 | 2
        end
        local b2x = self.ball_dx[2] + wx
        local b2y = self.ball_dy[2] + wy
        if col.is_screen_pt_active_128(b2x - cam.x, b2y - cam.y) then
            r8 = r8 | 4
        end

        if r8 == 0 then
            self:despawn(true)
            return
        end

        if (r8 & 2) ~= 0 then
            self.spr_balls[1]:update()
            self.spr_balls[1]:display(b1x, b1y)
        end
        if (r8 & 4) ~= 0 then
            self.spr_balls[2]:update()
            self.spr_balls[2]:display(b2x, b2y)
        end

        for idx = 1, SEGMENTS_PER_PEND * PEND_COUNT do
            local sx = wx + self.seg_dx[idx]
            local sy = wy + self.seg_dy[idx]
            if col.is_screen_pt_active_128(sx - cam.x, sy - cam.y) then
                self.spr_segs[idx]:update()
                self.spr_segs[idx]:display(sx, sy)
            end
        end
    end,
}
