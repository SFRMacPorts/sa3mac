-- Maze Tube Launcher / Corner / Exit (Interactables 136..138, Cyber Track).
-- 1:1 port of src/game/sa3/interactables/maze.c.

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function apply_solid_collision(spr, p, wx, wy)
    local I = sa3.int
    local res = spr:collide_solid(p, 0, wx, wy)
    if (res & 0x10000) ~= 0 then
        p.y_q = p.y_q + I.s16(I.shl(res, 8))
    elseif (res & 0x20000) ~= 0 then
        p.y_q = p.y_q + I.s16(I.shl(res, 8))
        if (p.move_state & 0x00010000) ~= 0 then
            p.y_q = p.y_q - 256
        else
            p.y_q = p.y_q + 256
        end
        p.speed_y_q = 0
        p.ground_speed_q = 0
    end

    if (res & 0xC0000) ~= 0 then
        p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
        p.speed_x_q = 0
        p.ground_speed_q = 0
    end
end

local function enter_maze_launcher(p, dir_kind, wx, wy)
    p.anchor_x_q = wx * 256
    p.anchor_y_q = wy * 256
    p.ground_speed_q = 0
    p.speed_x_q = 0
    p.speed_y_q = 0
    if dir_kind == 0 or dir_kind == 1 then
        p:set_state("maze_launcher_aim_vertical")
    elseif dir_kind == 2 or dir_kind == 3 then
        p:set_state("maze_launcher_aim_horizontal")
    end
end

local function apply_maze_dir_speed(p, direction, wx, wy)
    p.anchor_x_q = wx * 256
    p.anchor_y_q = wy * 256
    if direction == 0 then
        p.speed_x_q = -8 * 256
        p.speed_y_q = 0
    elseif direction == 1 then
        p.speed_x_q = 8 * 256
        p.speed_y_q = 0
    elseif direction == 2 then
        p.speed_x_q = 0
        p.speed_y_q = -8 * 256
    elseif direction == 3 then
        p.speed_x_q = 0
        p.speed_y_q = 8 * 256
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local objs = sa3.objects
        local u4 = p.u4 or 0
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)

        local kind = p.kind
        if not kind then
            if p.index == 137 then
                kind = "corner"
            elseif p.index == 138 then
                kind = "exit"
            else
                kind = "enter"
            end
        end
        self.kind = kind
        self.dir = objs.first_set_bit(u4, 4) -- MazeEntity.direction
        self.aux = 0 -- MazeEntity.modeOrOutDirection

        if kind == "enter" then
            local is_h = (self.dir & 0x2) ~= 0
            local flip = (self.dir & 0x1) ~= 0
            self.spr = self:add_sprite({
                anim = "maze",
                variant = is_h and 3 or 0,
                priority = 1,
                oam_order = 12,
                flip_h = (not is_h) and flip or false,
                flip_v = is_h and flip or false,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        elseif kind == "corner" then
            local out_dir = 4
            for bit = 0, 3 do
                if (u4 & (1 << (bit + 4))) ~= 0 then
                    out_dir = bit
                    break
                end
            end
            self.aux = out_dir

            local flip_h = false
            local flip_v = false
            if self.dir == 0 then
                flip_h = true
                if out_dir == 2 then flip_v = true end
            elseif self.dir == 1 then
                if out_dir == 2 then flip_v = true end
            elseif self.dir == 2 then
                flip_v = true
                if out_dir == 0 then flip_h = true end
            elseif self.dir == 3 then
                if out_dir == 0 then flip_h = true end
            end

            self.spr = self:add_sprite({
                anim = "maze",
                variant = 6,
                priority = 1,
                oam_order = 24,
                flip_h = flip_h,
                flip_v = flip_v,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        else
            -- exit (138)
            local is_h = (self.dir & 0x2) ~= 0
            local flip_not = (self.dir & 0x1) == 0
            self.spr = self:add_sprite({
                anim = "maze",
                variant = is_h and 7 or 8,
                priority = 1,
                oam_order = 12,
                flip_h = (not is_h) and flip_not or false,
                flip_v = is_h and flip_not or false,
                auto_update = false,
                update_on_spawn = true,
                world_space = true,
            })
        end
    end,

    on_update = function(self)
        local objs = sa3.objects
        local col = sa3.collision
        local spr = self.spr
        local wx = self.wx
        local wy = self.wy
        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        if self.kind == "enter" then
            self.aux = ((self.aux + 1) & 0xFF) % 16

            for i = 1, 2 do
                local p = targets[i]
                if p then
                    if spr:is_player_standing(p) then
                        if (p.move_state & 0x00010000) ~= 0 then
                            p.y_q = p.y_q - 2 * 256
                        else
                            p.y_q = p.y_q + 2 * 256
                        end
                    end

                    local skip_solid = false
                    if col.is_player_interactive(p) then
                        if objs.player_is_state(p, "maze_launcher_aim_vertical_update")
                            or objs.player_is_state(p, "maze_launcher_aim_horizontal_update")
                            or objs.player_is_state(p, "maze_travel") then
                            if p.role == 1 then
                                if p.speed_x_q < 0 or p.speed_y_q < 0 then
                                    self.aux = (self.aux & 0xF) | 0x10
                                else
                                    self.aux = (self.aux & 0xF) | 0x20
                                end
                            end
                            skip_solid = true
                        elseif spr:collide_player(p, 1, 0, wx, wy) then
                            enter_maze_launcher(p, self.dir, wx, wy)
                            skip_solid = true
                        end
                    end

                    if not skip_solid and col.is_player_valid_role(p) and col.is_player_active(p) then
                        apply_solid_collision(spr, p, wx, wy)
                    end
                end
            end

            if not col.is_world_pt_active(wx, wy) then
                self:despawn(true)
                return
            end

            local state_nibble = self.aux >> 4
            local is_h = (self.dir & 0x2) ~= 0
            if state_nibble == 0 then
                spr.variant = is_h and 3 or 0
            elseif state_nibble == 1 then
                spr.variant = is_h and 4 or 1
            elseif state_nibble == 2 then
                spr.variant = is_h and 5 or 2
            end

            spr:update()
            spr:display(wx, wy)
            return
        end

        if self.kind == "corner" then
            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_interactive(p)
                    and objs.player_is_state(p, "maze_travel")
                    and not objs.player_is_state(p, "maze_corner_turn") then
                    if spr:collide_player(p, 1, 0, wx, wy) then
                        p.ground_speed_q = 0
                        apply_maze_dir_speed(p, self.aux, wx, wy)
                        p:set_state("maze_turn")
                    end
                end
            end

            if not col.is_world_pt_active(wx, wy) then
                self:despawn(true)
                return
            end

            spr:update()
            spr:display(wx, wy)
            return
        end

        -- Exit (138)
        self.aux = ((self.aux + 1) & 0xFF) % 16
        for i = 1, 2 do
            local p = targets[i]
            if p then
                if spr:is_player_standing(p) then
                    if (p.move_state & 0x00010000) ~= 0 then
                        p.y_q = p.y_q - 2 * 256
                    else
                        p.y_q = p.y_q + 2 * 256
                    end
                end

                local skip_solid = false
                if col.is_player_interactive(p) then
                    if objs.player_is_state(p, "maze_travel") then
                        if spr:collide_player(p, 0, 0, wx, wy) then
                            apply_maze_dir_speed(p, self.dir, wx, wy)
                            p:set_state("maze_exit")
                        end
                        skip_solid = true
                    elseif objs.player_is_state(p, "maze_exit_align")
                        or objs.player_is_state(p, "maze_exit_launch") then
                        skip_solid = true
                    end
                end

                if not skip_solid and col.is_player_valid_role(p) and col.is_player_active(p) then
                    apply_solid_collision(spr, p, wx, wy)
                end
            end
        end

        if not col.is_world_pt_active(wx, wy) then
            for i = 1, 2 do
                if targets[i] then
                    spr:detach_player(targets[i])
                end
            end
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
