-- Chain-and-handle pulley lift (id "lift", vanilla id 045).
-- 1:1 GBA parity with lift.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_FACING_LEFT = 0x00000001
local MOVE_FLAG_DEAD = 0x00000100
local MOVE_FLAG_TAG_SUMMONED = 0x01000000
local MOVE_FLAG_OBJECT_CONTROLLED = 0x10000000

local LIFT_CABLE_RATE = 512      -- Q(2)
local LIFT_MIN_CHAIN = 2048          -- Q(8)
local LIFT_MAX_CHAIN = 30720         -- Q(120)

local function draw_or_destroy(self)
    local wx = self.world_x
    local wy = self.world_y
    local sx = wx - sa3.camera.x
    local sy = wy - sa3.camera.y

    if (not self.holds[1] and not self.holds[2])
        and not COL.is_pt_or_screen_active(wx, wy + 32, sx, sy) then
        self:despawn(true)
        return
    end

    local plat = self.spr_plat
    plat.x = wx
    plat.y = wy
    plat.flip_h = true
    plat:display(wx, wy)
    plat.flip_h = false
    plat:display(wx, wy)

    local handle_wy = wy + I.i(self.q_chain)
    local handle = self.spr_handle
    handle.x = wx
    handle.y = handle_wy
    handle.flip_h = true
    handle:display(wx, handle_wy)
    handle.flip_h = false
    handle:display(wx, handle_wy)

    local link = self.spr_link
    local link_y = handle_wy
    while link_y > wy do
        link:display(wx, link_y)
        link_y = link_y - 16
    end
end

local function update_idle(self)
    local plat = self.spr_plat
    local handle = self.spr_handle
    local wx = self.world_x
    local wy = self.world_y
    local held_any = false

    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 1, 2 do
        self.holds[i] = false
        local p = (i == 1) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            local res = plat:collide_solid(p, 0, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
            end

            if handle:collide_player(p, 0, 0, wx, wy + I.i(LIFT_MAX_CHAIN)) then
                OBJ.player_reset_move_fx(p)
                p.launched_into_air = false
                p:set_state("lift_handle_hang")
                self.holds[i] = true
                held_any = true
            end
        end
    end

    if held_any then
        OBJ.play_se("se.lift")
        self.state = "lifting"
    end

    draw_or_destroy(self)
end

local function update_lifting(self)
    local plat = self.spr_plat
    local handle = self.spr_handle
    self.q_chain = I.s16(self.q_chain - LIFT_CABLE_RATE)
    if self.q_chain < LIFT_MIN_CHAIN then
        self.q_chain = LIFT_MIN_CHAIN
        OBJ.stop_se("se.lift")
    end

    local wx = self.world_x
    local handle_wy = self.world_y + I.i(self.q_chain)
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 1, 2 do
        local p = (i == 1) and p0 or p1
        if p == nil or not COL.is_player_valid_role(p) then
            self.holds[i] = false
        else
            if COL.is_player_active(p) then
                local res = plat:collide_solid(p, 0, wx, self.world_y)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                end
            end

            if (p.move_state & (MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_DEAD)) ~= 0 then
                p.move_state = p.move_state & ~MOVE_FLAG_OBJECT_CONTROLLED
                self.holds[i] = false
            end

            if OBJ.player_is_state(p, "stage_clear_pose_wait") then
                p.move_state = p.move_state & ~MOVE_FLAG_OBJECT_CONTROLLED
                self.holds[i] = false
            end

            if self.holds[i] then
                p:set_anim("handle_hanging")
                p.speed_x_q = 0
                p.speed_y_q = 0
                if (p.move_state & MOVE_FLAG_FACING_LEFT) ~= 0 then
                    p.x_q = wx * 256 + 1024
                else
                    p.x_q = wx * 256 - 1024
                end
                p.y_q = handle_wy * 256 + 10240 -- Q(40)

                if p:pressed("jump") then
                    p.move_state = p.move_state & ~MOVE_FLAG_OBJECT_CONTROLLED
                    p:set_state("lift_handle_jump_off")
                    p.speed_y_q = -1280 -- -Q(5)
                    p.speed_x_q = 0
                    self.holds[i] = false
                end
            elseif COL.is_player_active(p) and p.speed_y_q > 0 then
                if handle:collide_player(p, 0, 0, wx, handle_wy) then
                    OBJ.player_reset_move_fx(p)
                    p.launched_into_air = false
                    p:set_state("lift_handle_hang")
                    self.holds[i] = true
                end
            end
        end
    end

    if not self.holds[1] and not self.holds[2] then
        OBJ.stop_se("se.lift")
        self.state = "returning"
    end

    draw_or_destroy(self)
end

local function update_returning(self)
    local plat = self.spr_plat
    self.q_chain = I.s16(self.q_chain + LIFT_CABLE_RATE)
    if self.q_chain >= LIFT_MAX_CHAIN then
        self.q_chain = LIFT_MAX_CHAIN
        self.state = "idle"
    end

    local wx = self.world_x
    local wy = self.world_y
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil

    for i = 1, 2 do
        local p = (i == 1) and p0 or p1
        if p ~= nil and COL.is_player_active(p) then
            local res = plat:collide_solid(p, 0, wx, wy)
            if (res & 0x10000) ~= 0 then
                p.y_q = p.y_q + I.s16(res << 8)
            end
        end
    end

    draw_or_destroy(self)
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        self.world_x = math.floor(self.x)
        self.world_y = math.floor(self.y) - 32
        self.x = self.world_x
        self.y = self.world_y
        self.q_chain = LIFT_MAX_CHAIN
        self.holds = { false, false }
        self.state = "idle"

        local anim = props.anim or "lift"
        self.spr_plat = self:add_sprite({
            anim = anim,
            variant = 2,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
        self.spr_link = self:add_sprite({
            anim = anim,
            variant = 1,
            priority = 1,
            oam_order = 25,
            auto_update = false,
            update_on_spawn = true,
        })
        self.spr_handle = self:add_sprite({
            anim = anim,
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        if self.state == "idle" then
            update_idle(self)
        elseif self.state == "lifting" then
            update_lifting(self)
        else
            update_returning(self)
        end
    end,
}
