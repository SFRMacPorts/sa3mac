-- Grind Rail & Rail End/Launch Triggers (SP 072..074, 076..080; MP 015..022).
-- 1:1 GBA parity port of src/game/sa3/interactables/grind_rail.c.

local TILE_WIDTH = 8
local MOVE_FLAGS_TAG_SUMMONED_OR_DEAD = 0x01000100

-- Map (is_mp, map_entity_index) -> { mode, rail_kind }
local SP_MAP = {
    [72] = { "rail", 0 },
    [73] = { "ia073", 0 },
    [74] = { "ia074", 0 },
    [76] = { "ia073", 0 },
    [77] = { "rail", 1 },
    [78] = { "rail", 2 },
    [79] = { "rail", 3 },
    [80] = { "rail", 4 },
}

local MP_MAP = {
    [15] = { "rail", 0 },
    [16] = { "ia073", 0 },
    [17] = { "ia074", 0 },
    [18] = { "ia073", 0 },
    [19] = { "rail", 1 },
    [20] = { "rail", 2 },
    [21] = { "rail", 3 },
    [22] = { "rail", 4 },
}

-- Exact port of GrindRail_IsPlayerInTriangle diagonal triangle inclusion test.
local function check_rail_triangle(q_left, q_top, width, height, kind, p)
    local bx = sa3.int.i(p.x_q - q_left)
    local by = sa3.int.i(p.y_q - q_top)

    if kind == 1 then
        if width < height then
            local ratio = sa3.int.div(sa3.int.shl(height, 4), width)
            local v = sa3.int.asr(bx * ratio, 4) + by
            return v <= height
        else
            local ratio = sa3.int.div(sa3.int.shl(width, 4), height)
            local v = sa3.int.asr(ratio * by, 4) + bx
            return v <= width
        end
    elseif kind == 2 then
        if width < height then
            local ratio = sa3.int.div(sa3.int.shl(height, 8), width)
            if bx == 0 then return true end
            return ratio <= sa3.int.div(sa3.int.shl(by, 8), bx)
        else
            local ratio = sa3.int.div(sa3.int.shl(width, 8), height)
            if by == 0 then return true end
            return ratio >= sa3.int.div(sa3.int.shl(bx, 8), by)
        end
    elseif kind == 3 then
        if width < height then
            local ratio = sa3.int.div(sa3.int.shl(height, 8), width)
            if bx == 0 then return by == 0 end
            return ratio >= sa3.int.div(sa3.int.shl(by, 8), bx)
        else
            local ratio = sa3.int.div(sa3.int.shl(width, 8), height)
            if by == 0 then return true end
            return ratio <= sa3.int.div(sa3.int.shl(bx, 8), by)
        end
    elseif kind == 4 then
        if width < height then
            local ratio = sa3.int.div(sa3.int.shl(height, 4), width)
            return (sa3.int.asr(ratio * bx, 4) + by) >= height
        else
            local ratio = sa3.int.div(sa3.int.shl(width, 4), height)
            return (sa3.int.asr(ratio * by, 4) + bx) >= width
        end
    end
    return false
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local is_mp = props and props.mp
        local idx = props and props.index
        local entry = (is_mp and MP_MAP[idx]) or (not is_mp and SP_MAP[idx])
        if entry then
            self.mode = entry[1]
            self.rail_kind = entry[2]
        else
            local k = (props and props.kind) or "start"
            if k == "end" then
                self.mode = "ia073"
                self.rail_kind = 0
            else
                self.mode = "rail"
                self.rail_kind = (props and props.rail_kind) or 0
            end
        end

        self.s0 = (props and props.s0) or 0
        self.s1 = (props and props.s1) or 0
        self.u2 = (props and props.u2) or 0
        self.u3 = (props and props.u3) or 0
        local u4 = (props and props.u4) or 0
        self.orientation = u4 >> 6
        self.rail_id = 1 + sa3.objects.first_set_bit(u4, 6)
    end,

    on_update = function(self)
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local q_world_x = wx * 256
        local q_world_y = wy * 256
        local q_left = q_world_x + (self.s0 * TILE_WIDTH) * 256
        local q_right = q_left + (self.u2 * TILE_WIDTH) * 256
        local q_top = q_world_y + (self.s1 * TILE_WIDTH) * 256
        local q_bottom = q_top + (self.u3 * TILE_WIDTH) * 256

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        if self.mode == "ia073" then
            for i = 0, 1 do
                if not (single_pak and i ~= 0) then
                    local p = (i == 0) and p0 or p1
                    if p and sa3.collision.is_player_valid_role(p)
                        and (p.move_state & MOVE_FLAGS_TAG_SUMMONED_OR_DEAD) == 0
                        and p.x_q > q_left and p.x_q < q_right
                        and p.y_q > q_top and p.y_q < q_bottom
                    then
                        if p.grinding then
                            p:set_state("rail_end_dismount")
                        end
                        p.layer = 1 -- PLAYER_LAYER_ID_BACK
                    end
                end
            end
            return
        end

        if self.mode == "ia074" then
            for i = 0, 1 do
                if not (single_pak and i ~= 0) then
                    local p = (i == 0) and p0 or p1
                    if p and sa3.collision.is_player_valid_role(p)
                        and (p.move_state & MOVE_FLAGS_TAG_SUMMONED_OR_DEAD) == 0
                        and p.grinding
                        and p.x_q > q_left and p.x_q < q_right
                        and p.y_q > q_top and p.y_q < q_bottom
                    then
                        sa3.objects.player_enter_action(p, "grind_rail_launch")
                    end
                end
            end
            return
        end

        -- GrindRail_TaskMain: GrindRail0..4
        local width = self.u2 * TILE_WIDTH
        local height = self.u3 * TILE_WIDTH
        local kind = self.rail_kind
        local orientation = self.orientation
        local rail_id = self.rail_id

        for i = 0, 1 do
            if not (single_pak and i ~= 0) then
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_valid_role(p)
                    and (p.move_state & MOVE_FLAGS_TAG_SUMMONED_OR_DEAD) == 0
                    and not sa3.objects.player_is_state(p, "maze_travel")
                    and not sa3.objects.player_is_state(p, "panda_cart_ride_update")
                    and (p.speed_y_q >= 0 or not p.in_air)
                    and p.anim_state ~= 238 and p.anim_state ~= 239
                    and (orientation ~= 3 or p.gravity_flipped)
                    and p.x_q >= q_left and p.x_q <= q_right
                    and p.y_q >= q_top and p.y_q <= q_bottom
                then
                    local inside = (kind == 0) or check_rail_triangle(q_left, q_top, width, height, kind, p)
                    if inside and p.grind_rail_id ~= rail_id then
                        p.layer = 0 -- PLAYER_LAYER_ID_FRONT
                        local anim0 = p.anim_state
                        local threshold = sa3.int.i(p.speed_y_q)
                        if anim0 == 231 or anim0 == 232 or anim0 == 234 then
                            threshold = threshold + 4
                        end

                        local grav = p.gravity_flipped
                        local px = sa3.int.i(p.x_q)
                        local py = sa3.int.i(p.y_q)
                        local hh = p.half_height
                        local dist, angle
                        local snapped = false

                        if not grav then
                            dist, angle = sa3.terrain.probe_far(py + hh, px, 0, "down")
                            if dist < threshold then
                                snapped = true
                            else
                                p.layer = 1 -- PLAYER_LAYER_ID_BACK
                            end
                        else
                            dist, angle = sa3.terrain.probe_far(py - hh, px, 0, "up")
                            if dist < threshold then
                                snapped = true
                            else
                                p.layer = 1 -- PLAYER_LAYER_ID_BACK
                            end
                        end

                        if snapped then
                            if grav then
                                p.y_q = p.y_q - dist * 256
                                angle = (angle + 0x80) & 0xFF
                            else
                                p.y_q = p.y_q + dist * 256
                            end
                            p.angle = angle
                            p.gimmick_arg = rail_id
                            p:set_state("grind")
                            return
                        end
                    end
                end
            end
        end
    end,
}
