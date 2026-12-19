-- Waypoint-following platform (id "platform_on_a_path", vanilla id 101).
-- 1:1 GBA parity with platform_on_a_path.c including exact vanilla kPlatformPathZoneTable waypoints.

local I = sa3.int
local COL = sa3.collision

local MOVE_FLAG_IN_AIR = 0x00000004
local MOVE_FLAG_PUSHING = 0x00000040
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20

local ROUTE_MARK_WAIT = 65534
local ROUTE_MARK_END = 65535

local DEFAULT_PATH_0 = { {752, 296, 16}, {800, 344, 16}, {800, 280, 16}, {65534, 60, 0}, {720, 280, 16}, {65535, 65535, 0} }
local DEFAULT_PATH_1 = { {752, 296, 16}, {800, 344, 16}, {65535, 65535, 0} }

local PLATFORM_PATHS = {
    [0] = { [0] = DEFAULT_PATH_0, [1] = DEFAULT_PATH_1 },
    [1] = { [0] = DEFAULT_PATH_0, [1] = DEFAULT_PATH_1 },
    [2] = {
        [0] = { {3024, 4504, 32}, {3024, 4288, 32}, {3216, 4288, 32}, {3216, 4464, 32}, {3360, 4464, 32}, {3408, 4408, 32}, {3408, 4216, 32}, {65535, 65535, 0} },
        [1] = { {2640, 3456, 32}, {2640, 3696, 32}, {2352, 3696, 32}, {2352, 3256, 32}, {65535, 65535, 0} },
        [2] = { {4080, 1728, 32}, {4080, 1488, 32}, {4752, 1488, 32}, {4752, 1296, 32}, {4608, 1296, 32}, {65535, 65535, 0} },
        [3] = { {3728, 2488, 32}, {3888, 2488, 32}, {3888, 2872, 32}, {3800, 2872, 32}, {65535, 65535, 0} },
        [4] = { {3080, 2256, 32}, {2544, 2256, 32}, {2544, 2400, 32}, {65535, 65535, 0} },
        [5] = { {2928, 864, 32}, {2928, 1216, 32}, {2736, 1216, 32}, {2736, 968, 32}, {65535, 65535, 0} },
        [6] = { {1968, 760, 32}, {1968, 816, 32}, {1776, 816, 32}, {1776, 528, 32}, {1488, 528, 32}, {1488, 912, 32}, {1296, 912, 32}, {1296, 1200, 32}, {1080, 1200, 32}, {65535, 65535, 0} },
        [7] = { {1968, 3256, 32}, {1968, 3408, 32}, {1584, 3408, 32}, {1584, 3256, 32}, {65535, 65535, 0} },
        [8] = { {2160, 2376, 32}, {1968, 2376, 32}, {1968, 2776, 32}, {65535, 65535, 0} },
        [9] = { {2544, 960, 32}, {2544, 1296, 32}, {2448, 1296, 32}, {2448, 1104, 32}, {2736, 1104, 32}, {2736, 912, 32}, {2640, 912, 32}, {2640, 720, 32}, {2448, 720, 32}, {2448, 768, 32}, {65535, 65535, 0} },
    },
    [3] = { [0] = DEFAULT_PATH_0, [1] = DEFAULT_PATH_1 },
    [4] = { [0] = DEFAULT_PATH_0, [1] = DEFAULT_PATH_1 },
    [5] = {
        [0] = { {2352, 1352, 48}, {2352, 1776, 48}, {2544, 1776, 48}, {2544, 1680, 48}, {65535, 65535, 0} },
        [1] = { {2544, 1584, 48}, {2544, 1352, 48}, {65535, 65535, 0} },
        [2] = { {4944, 1928, 48}, {4944, 2352, 48}, {5424, 2352, 48}, {65535, 65535, 0} },
        [3] = { {5712, 2360, 48}, {5712, 2544, 48}, {6096, 2544, 48}, {6096, 2024, 48}, {65535, 65535, 0} },
        [4] = { {6384, 2024, 48}, {6384, 2256, 48}, {5904, 2256, 48}, {5904, 2168, 48}, {65535, 65535, 0} },
        [5] = { {6000, 968, 48}, {6000, 1104, 48}, {6192, 1104, 48}, {6192, 680, 48}, {65535, 65535, 0} },
        [6] = { {6936, 368, 48}, {6936, 432, 48}, {6672, 432, 48}, {6672, 720, 48}, {7296, 720, 48}, {65535, 65535, 0} },
        [7] = { {6936, 528, 48}, {6936, 624, 48}, {7152, 624, 48}, {7152, 392, 48}, {65535, 65535, 0} },
        [8] = { {7920, 1728, 48}, {7920, 1968, 48}, {8304, 1968, 48}, {65535, 65535, 0} },
        [9] = { {9032, 1968, 48}, {9168, 1968, 48}, {9168, 1872, 48}, {9648, 1872, 48}, {9648, 2056, 48}, {65535, 65535, 0} },
        [10] = { {9696, 1832, 48}, {9840, 1832, 48}, {9840, 1536, 48}, {65535, 65535, 0} },
        [11] = { {11280, 2024, 48}, {11280, 2160, 48}, {11472, 2160, 48}, {11472, 1680, 48}, {65535, 65535, 0} },
        [12] = { {11568, 2120, 48}, {12384, 2120, 48}, {65535, 65535, 0} },
        [13] = { {6960, 1104, 48}, {6960, 1352, 48}, {7248, 1352, 48}, {7248, 960, 48}, {65535, 65535, 0} },
        [14] = { {4128, 2032, 21}, {4464, 2032, 21}, {4464, 1784, 21}, {65535, 65535, 0} },
        [15] = { {4960, 1040, 48}, {4960, 800, 48}, {65535, 65535, 0} },
        [16] = { {5064, 800, 48}, {5064, 912, 48}, {4720, 912, 48}, {4720, 720, 48}, {65535, 65535, 0} },
        [17] = { {5424, 536, 16}, {5784, 536, 16}, {65535, 65535, 0} },
        [18] = { {5472, 592, 16}, {5952, 592, 16}, {65535, 65535, 0} },
        [19] = { {4832, 680, 48}, {4832, 576, 48}, {65535, 65535, 0} },
        [20] = { {4720, 536, 48}, {4720, 336, 48}, {5008, 336, 48}, {5008, 584, 48}, {65534, 60, 0}, {5008, 680, 48}, {65535, 65535, 0} },
        [21] = { {2832, 1872, 48}, {2832, 1968, 48}, {2640, 1968, 48}, {2640, 1680, 48}, {65535, 65535, 0} },
        [22] = { {11616, 2120, 48}, {12240, 2120, 48}, {12240, 1728, 48}, {65535, 65535, 0} },
        [23] = { {9264, 392, 48}, {9264, 1008, 48}, {8976, 1008, 48}, {8976, 1104, 48}, {8784, 1104, 48}, {8784, 920, 48}, {65535, 65535, 0} },
        [24] = { {9072, 912, 48}, {9072, 1296, 48}, {8976, 1296, 48}, {65535, 65535, 0} },
        [25] = { {9624, 1360, 16}, {10480, 1360, 16}, {65535, 65535, 0} },
        [26] = { {9624, 1408, 16}, {10592, 1408, 16}, {10592, 880, 16}, {10840, 880, 16}, {65535, 65535, 0} },
        [27] = { {10488, 1176, 16}, {10488, 976, 16}, {65535, 65535, 0} },
    },
    [6] = { [0] = DEFAULT_PATH_0, [1] = DEFAULT_PATH_1 },
}

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local zone = sa3.stage.zone or 0
        local path_id = I.u8(props.u4 or 0)

        self.active = false
        self.q_x = math.floor(self.x) * 256
        self.q_y = math.floor(self.y) * 256

        local zone_table = PLATFORM_PATHS[zone] or PLATFORM_PATHS[0]
        local path = props.path or zone_table[path_id] or zone_table[0]
        self.path = path
        self.path_idx = 2
        self.q_target_x = path[1][1] * 256
        self.q_target_y = path[1][2] * 256
        self.q_move_speed = path[1][3] & 0xFF
        self.wait_frames = 0

        local anim = props.anim
        if anim == nil then
            if zone == 2 then
                anim = "platform_on_a_path_3"
            elseif zone == 5 then
                anim = "platform_on_a_path_6"
            end
        end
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

        local q_dx = 0
        local q_dy = 0
        local q_move_speed = self.q_move_speed << 4

        if self.active then
            local prev_x = self.q_x
            local prev_y = self.q_y

            if self.q_x < self.q_target_x then
                self.q_x = self.q_x + q_move_speed
            elseif self.q_x > self.q_target_x then
                self.q_x = self.q_x - q_move_speed
            end

            if self.q_y < self.q_target_y then
                self.q_y = self.q_y + q_move_speed
            elseif self.q_y > self.q_target_y then
                self.q_y = self.q_y - q_move_speed
            end

            if math.abs(self.q_x - self.q_target_x) < q_move_speed then
                self.q_x = self.q_target_x
            end
            if math.abs(self.q_y - self.q_target_y) < q_move_speed then
                self.q_y = self.q_target_y
            end

            local node = self.path[self.path_idx]
            if node ~= nil and node[1] ~= ROUTE_MARK_END and node[2] ~= ROUTE_MARK_END
                and self.q_x == self.q_target_x and self.q_y == self.q_target_y then
                if node[1] == ROUTE_MARK_WAIT then
                    if node[2] <= self.wait_frames then
                        self.wait_frames = 0
                        self.path_idx = self.path_idx + 1
                        local next_node = self.path[self.path_idx]
                        if next_node ~= nil then
                            self.q_target_x = next_node[1] * 256
                            self.q_target_y = next_node[2] * 256
                            self.q_move_speed = next_node[3] & 0xFF
                            self.path_idx = self.path_idx + 1
                        end
                    else
                        self.wait_frames = self.wait_frames + 1
                    end
                else
                    self.q_target_x = node[1] * 256
                    self.q_target_y = node[2] * 256
                    self.q_move_speed = node[3] & 0xFF
                    self.path_idx = self.path_idx + 1
                end
            end

            q_dx = prev_x - self.q_x
            q_dy = prev_y - self.q_y
        end

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - q_dx
                    if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                        q_dy = q_dy + 512
                    else
                        q_dy = q_dy - 512
                    end
                    p.y_q = p.y_q - q_dy
                    self.active = true
                end

                local res = spr:collide_solid(p, 1, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                    if self.q_y ~= self.q_target_y and self.q_y > self.q_target_y
                        and COL.player_crush_up(p) < 0 and COL.is_player_interactive(p) then
                        p:kill()
                    end
                elseif (res & 0x20000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                    if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                        p.y_q = p.y_q - 256
                    else
                        p.y_q = p.y_q + 256
                    end
                    p.speed_y_q = 0
                end

                if (res & 0xC0000) ~= 0 then
                    p.x_q = p.x_q + I.s16(res & 0xFF00)
                    p.speed_x_q = 0
                    if (p.move_state & MOVE_FLAG_IN_AIR) == 0 then
                        if (res & 0x40000) ~= 0 and (p.keys & DPAD_LEFT) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.ground_speed_q = 0
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        elseif (res & 0x80000) ~= 0 and (p.keys & DPAD_RIGHT) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.ground_speed_q = 0
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                    end
                end
            end
        end

        local sx = wx - sa3.camera.x
        local sy = wy - sa3.camera.y
        if not COL.is_screen_pt_active_128(I.s16(sx), I.s16(sy)) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr.x = wx
        spr.y = wy
        spr:update()
        spr:display(wx, wy)
    end,
}
