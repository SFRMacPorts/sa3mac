-- Closing Wall (Interactable 123, Twinkle Snow / Chaos Angel).
-- 1:1 port of src/game/sa3/interactables/closing_wall.c.

local WALLSTATE_IDLE = 0
local WALLSTATE_CLOSING = 1
local WALLSTATE_CLOSED = 2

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
        local p = props or {}
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.state = WALLSTATE_IDLE
        self.half_gap = (p.u2 or 8) * 4 -- rawParams[2] * (TILE_WIDTH / 2)
        self.prev_timer = sa3.objects.get_stage_field("timer")

        self.sprs = {
            self:add_sprite({
                anim = "closing_wall",
                variant = 0,
                priority = 1,
                oam_order = 24,
                flip_h = false,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            }),
            self:add_sprite({
                anim = "closing_wall",
                variant = 0,
                priority = 1,
                oam_order = 24,
                flip_h = true,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            }),
        }
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local wx = self.wx
        local wy = self.wy

        local left_x, right_x, top_y, bot_y
        if self.state ~= WALLSTATE_CLOSED then
            left_x = wx - self.half_gap
            right_x = wx + self.half_gap
            top_y = wy - 24
            bot_y = wy + 24
        else
            left_x = 0
            right_x = 0
            top_y = 0
            bot_y = 0
        end

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p then
                for j = 1, 2 do
                    local s = self.sprs[j]
                    local wall_x = (j == 2) and (wx + self.half_gap) or (wx - self.half_gap)
                    if col.is_player_active(p) then
                        local res = s:collide_solid(p, 0, wall_x, wy)
                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        elseif (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8)) + 256
                            p.speed_y_q = 0
                        end

                        if (res & 0xC0000) ~= 0 then
                            p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                            p.speed_x_q = 0
                            p.ground_speed_q = 0
                        end

                        if self.state ~= WALLSTATE_CLOSED then
                            local px = I.i(p.x_q)
                            local py = I.i(p.y_q)
                            if px > left_x and px < right_x and py > top_y and py < bot_y then
                                if self.state == WALLSTATE_IDLE then
                                    local role = p.role
                                    if role ~= 2 and role ~= 5 then
                                        self.state = WALLSTATE_CLOSING
                                    end
                                else
                                    if self.half_gap < 38 and col.is_player_interactive(p) then
                                        p:kill()
                                    end
                                end
                            end
                        end
                    end
                end
            end
        end

        local cur_timer = objs.get_stage_field("timer")
        if self.state == WALLSTATE_CLOSING then
            local dt = (cur_timer - self.prev_timer) & 0xFFFF
            if self.half_gap <= 32 then
                self.state = WALLSTATE_CLOSED
            else
                self.half_gap = self.half_gap - dt
                if self.half_gap <= 32 then
                    self.state = WALLSTATE_CLOSED
                end
            end
        end
        self.prev_timer = cur_timer

        if not col.is_world_pt_active(wx, wy) then
            for j = 1, 2 do
                for i = 1, 2 do
                    if targets[i] then
                        self.sprs[j]:detach_player(targets[i])
                    end
                end
            end
            self:despawn(true)
            return
        end

        for j = 1, 2 do
            local s = self.sprs[j]
            local draw_x = (j == 1) and (wx - self.half_gap) or (wx + self.half_gap)
            s.flip_v = false
            s:display(draw_x, wy)
            s.flip_v = true
            s:display(draw_x, wy)
        end
    end,
}
