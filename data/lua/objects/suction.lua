-- Suction (Interactable 104, Ocean Base / Cyber Track).
-- 1:1 port of src/game/sa3/interactables/suction.c.

local SFX_SUCTION = 0x251

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function enter_suction_in(p, dir, wx, wy)
    p.anchor_x_q = wx * 256
    p.anchor_y_q = wy * 256
    if dir == 0 then
        p.anchor_x_q = p.anchor_x_q + 20 * 256
        p.anchor_y_q = p.anchor_y_q + 5 * 256
        p:set_state("suction_pull_in_right")
    elseif dir == 1 then
        p.anchor_x_q = p.anchor_x_q - 20 * 256
        p.anchor_y_q = p.anchor_y_q + 5 * 256
        p:set_state("suction_pull_in_left")
    elseif dir == 2 then
        p.anchor_y_q = p.anchor_y_q - 20 * 256
        p:set_state("suction_pull_in_up")
    elseif dir == 3 then
        p.anchor_y_q = p.anchor_y_q + 20 * 256
        p:set_state("suction_pull_in_down")
    end
end

local function enter_suction_out(p, dir, wx, wy)
    p.anchor_x_q = wx * 256
    p.anchor_y_q = wy * 256
    if dir == 0 then
        p.anchor_x_q = p.anchor_x_q - 16
        p:set_state("suction_eject_left")
    elseif dir == 1 then
        p.anchor_x_q = p.anchor_x_q + 16
        p:set_state("suction_eject_right")
    elseif dir == 2 then
        p.anchor_x_q = p.anchor_x_q + 4
        p.anchor_y_q = p.anchor_y_q + 16
        p:set_state("suction_eject_down")
    elseif dir == 3 then
        p.anchor_x_q = p.anchor_x_q + 4
        p.anchor_y_q = p.anchor_y_q - 16
        p:set_state("suction_eject_up")
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local u4 = p.u4 or 0
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.is_exit = (u4 & 0xF0) ~= 0

        local dir = 0
        for i = 0, 7 do
            if (u4 & (1 << i)) ~= 0 then
                dir = i
                break
            end
        end
        if dir >= 4 then
            dir = dir - 4
        end
        self.dir = dir
        self.timer = 0

        local is_vert = (dir & 0x2) ~= 0
        local is_flip = (dir & 0x1) ~= 0
        local body_anim
        if self.is_exit then
            body_anim = is_vert and "suction_vertical" or "suction_horizontal"
        else
            body_anim = is_vert and "suction_3_vertical" or "suction_3_horizontal"
        end
        local stream_anim = is_vert and "suction_stream_vertical" or "suction_stream_horizontal"

        self.spr_body = self:add_sprite({
            anim = body_anim,
            variant = 0,
            priority = 0,
            oam_order = 9,
            flip_h = (not is_vert) and is_flip or false,
            flip_v = is_vert and is_flip or false,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr_stream = self:add_sprite({
            anim = stream_anim,
            variant = 0,
            priority = 0,
            oam_order = 9,
            flip_h = (not is_vert) and is_flip or false,
            flip_v = is_vert and is_flip or false,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local s = self.spr_body
        local wx = self.wx
        local wy = self.wy
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        for i = 1, 2 do
            local p = targets[i]
            if p then
                local handled = false
                if col.is_player_interactive(p) then
                    if not self.is_exit then
                        if objs.player_is_state(p, "suction_pull_in_update")
                            or objs.player_is_state(p, "suction_pipe_travel") then
                            handled = true
                        elseif s:collide_player(p, 1, 0, wx, wy) then
                            self.timer = 60
                            enter_suction_in(p, self.dir, wx, wy)
                            objs.play_se(SFX_SUCTION)
                            objs.player_reset_move_fx(p)
                            handled = true
                        end
                    else
                        if objs.player_is_state(p, "suction_pipe_exit_align")
                            or objs.player_is_state(p, "suction_eject_release") then
                            handled = true
                        elseif s:collide_player(p, 1, 0, wx, wy) then
                            enter_suction_out(p, self.dir, wx, wy)
                            handled = true
                        end
                    end
                end

                if not handled and col.is_player_valid_role(p) and col.is_player_active(p) then
                    if s:is_player_standing(p) then
                        p.y_q = p.y_q + 256
                    end

                    local res = s:collide_solid(p, 0, wx, wy)
                    if (res & 0x30000) ~= 0 then
                        p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        if (res & 0x20000) ~= 0 then
                            if (p.move_state & 0x00010000) ~= 0 then
                                p.y_q = p.y_q - 256
                            else
                                p.y_q = p.y_q + 256
                            end
                            p.speed_y_q = 0
                            p.ground_speed_q = 0
                        end
                    end

                    if (res & 0xC0000) ~= 0 then
                        p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                        p.speed_x_q = 0
                        p.ground_speed_q = 0
                    end
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            for i = 1, 2 do
                local p = targets[i]
                if p then
                    s:detach_player(p)
                end
            end
            self:despawn(true)
            return
        end

        local draw_x = wx
        local draw_y = wy
        local is_vert = (self.dir & 0x2) ~= 0
        if is_vert then
            draw_x = draw_x + 4
        else
            draw_y = draw_y + 4
        end

        s:update()
        if is_vert then
            s.flip_h = false
            s:display(draw_x, draw_y)
            s.flip_h = true
            s:display(draw_x, draw_y)
        else
            s.flip_v = false
            s:display(draw_x, draw_y)
            s.flip_v = true
            s:display(draw_x, draw_y)
        end

        if not self.is_exit then
            local st = self.spr_stream
            st:update()
            st:display(draw_x, draw_y)
        end
    end,
}
