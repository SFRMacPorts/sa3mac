-- Panda Cart (Interactable 115, Toy Kingdom).
-- 1:1 port of src/game/sa3/interactables/panda_cart.c.

local START_SPEED_Q = 3 * 256 -- IA_PANDA_CART_LAUNCH_SPEED = 3.0
local PANDA_SPARK_COUNT = 8
local SFX_PANDA_CART = 0x257
local SFX_MINECART_DESTROYED = 0x258
local DPAD_RIGHT = 0x0010
local DPAD_LEFT = 0x0020

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function update_stars(self, step_mode)
    local I = sa3.int
    if step_mode == 0 then
        for i = 1, PANDA_SPARK_COUNT do
            local theta = (I.rand32() % 256) + 640 -- 0.625 * 1024
            local mult = ((i - 1) % 2) + 3
            self.star_vx[i] = I.s16(I.div(I.cos(theta & 1023) * mult, 64))
            self.star_vy[i] = I.s16(I.div(I.sin(theta & 1023) * mult, 64))
            self.star_x[i] = self.qx
            self.star_y[i] = self.qy
        end
    else
        for i = 1, PANDA_SPARK_COUNT do
            self.star_vy[i] = I.s16(self.star_vy[i] + 32)
            self.star_x[i] = self.star_x[i] + self.star_vx[i]
            self.star_y[i] = self.star_y[i] + self.star_vy[i]
        end
    end
end

local function draw_stars(self)
    local I = sa3.int
    local is = 1
    for ip = 1, PANDA_SPARK_COUNT do
        local s = self.star_sprs[is]
        if ip <= 3 then
            s:update()
        end
        s:display(I.i(self.star_x[ip]), I.i(self.star_y[ip]))
        is = is + 1
        if is > 3 then
            is = 1
        end
    end
end

local function update_terrain(self)
    local I = sa3.int
    local col = sa3.collision
    local objs = sa3.objects
    local surface_angle = self.angle
    local ang = (surface_angle * 4) & 1023
    local r7 = I.asr(-(I.sin(ang) * 24), 6)
    local r2 = I.asr(I.cos(ang) * 24, 6)

    surface_angle = I.u8(surface_angle + 0x20)
    local quad = surface_angle >> 6
    local res, new_ang = 0, 0

    if quad == 0 then
        res, new_ang = col.terrain_scan_v(I.i(self.qy + r2), I.i(self.qx + r7), 1, 8)
        if res < 8 then
            self.qy = self.qy + res * 256
            if (new_ang & 1) == 0 then
                self.angle = new_ang
            end
        end
    elseif quad == 1 then
        res, new_ang = col.terrain_scan_h(I.i(self.qx + r7), I.i(self.qy + r2), 1, -8)
        if res < 8 then
            self.qx = self.qx - res * 256
            if (new_ang & 1) == 0 then
                self.angle = new_ang
            end
        end
    elseif quad == 2 then
        self.angle = 0
    else
        res, new_ang = col.terrain_scan_h(I.i(self.qx + r7), I.i(self.qy + r2), 1, 8)
        if res < 8 then
            self.qx = self.qx + res * 256
            if (new_ang & 1) == 0 then
                self.angle = new_ang
            end
        end
    end

    if res > 8 then
        if self.ride_state == 2 then
            self.ride_state = 3
            if self.air_counter == 0 then
                self.q_vx = self.move_left and (-START_SPEED_Q) or START_SPEED_Q
                self.q_vy = -6 * 256
            end
            if self.air_counter < 8 then
                self.air_counter = self.air_counter + 1
            else
                self.angle = 0
            end
            if self.rider then
                objs.player_stop_song(self.rider, SFX_PANDA_CART)
            end
        end
    else
        if self.ride_state == 1 then
            self.ride_state = 2
        elseif self.ride_state == 3 then
            self.ride_state = 4
        end
        self.air_counter = 0
    end
end

local function update_display_or_break(self)
    local I = sa3.int
    local objs = sa3.objects
    local col = sa3.collision
    local wx = I.i(self.qx)
    local wy = I.i(self.qy)

    if self.ride_state == 4 then
        if self.rider then
            local p = self.rider
            p.move_state = p.move_state & (~0x20)
            self.rider = nil
            objs.player_play_song(p, SFX_MINECART_DESTROYED)
        end
        self.air_counter = 0
        self.task_phase = 2
    end

    if not col.is_world_pt_active(wx, wy) then
        if self.rider then
            local p = self.rider
            p.move_state = p.move_state & (~0x20)
            p:clear_colliding()
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.ground_speed_q = 0
            p:set_state("shared.ground")
            self.rider = nil
        end
        self:despawn(true)
        return
    end

    self.spr:update()
    self.spr:display(wx, wy)
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.qx = wx * 256
        self.qy = wy * 256
        self.q_speed = 0
        self.q_vx = 0
        self.q_vy = 0
        self.rider = nil
        self.move_left = ((p.u4 or 0) & 0x1) ~= 0
        self.angle = 0 -- PandaCartEntity.rotation
        self.ride_state = 0 -- PandaCartEntity.phase
        self.air_counter = 0 -- PandaCartEntity.subPhase
        self.star_timer = 0 -- base.counter in break phase
        self.task_phase = 0 -- 0=init, 1=riding, 2=broken_stars

        self.star_x = {}
        self.star_y = {}
        self.star_vx = {}
        self.star_vy = {}
        for i = 1, PANDA_SPARK_COUNT do
            self.star_x[i] = self.qx
            self.star_y[i] = self.qy
            self.star_vx[i] = 0
            self.star_vy[i] = 0
        end

        self.spr = self:add_sprite({
            anim = "panda_cart",
            variant = 0,
            priority = 1,
            oam_order = 12,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.star_sprs = {}
        for i = 1, 3 do
            self.star_sprs[i] = self:add_sprite({
                anim = "rocket",
                variant = i,
                priority = 0,
                oam_order = 8,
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
        local spr = self.spr

        if self.task_phase == 2 then
            -- PandaCart_TaskCrashed: broken stars
            if self.air_counter == 0 then
                self.air_counter = 10
                self.star_timer = 30
                update_stars(self, 0)
            elseif self.air_counter == 10 then
                self.star_timer = self.star_timer - 1
                if self.star_timer == 0 then
                    self.star_timer = 60
                    self.air_counter = 20
                end
                update_stars(self, 1)
            elseif self.air_counter == 20 then
                self.star_timer = self.star_timer - 1
                if self.star_timer == 0 then
                    self.air_counter = 100
                end
                update_stars(self, 1)
            elseif self.air_counter == 100 then
                self:despawn(true)
                return
            end
            draw_stars(self)
            return
        end

        if self.task_phase == 0 then
            -- PandaCart_TaskAwaitRider
            local wx = I.i(self.qx)
            local wy = I.i(self.qy)
            local p0, p1 = sp_players()
            local targets = { p0, p1 }

            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_active(p)
                    and not objs.player_is_state(p, "mp_warp_item_wait")
                    and not objs.player_is_state(p, "mp_teleport_wait") then
                    if not objs.player_is_state(p, "panda_cart_ride_update")
                        and spr:collide_player(p, 1, 0, wx, wy) then
                        objs.player_reset_move_fx(p)
                        p:set_state("panda_cart_ride")
                        spr:attach_player(p)
                        self.rider = p

                        local all_p = sa3.players.all()
                        for j = 1, #all_p do
                            local chk = all_p[j]
                            if chk.index ~= p.index and spr:is_player_standing(chk) then
                                chk.move_state = chk.move_state & (~0x20)
                                chk:clear_colliding()
                            end
                        end

                        self.q_speed = self.move_left and (-START_SPEED_Q) or START_SPEED_Q
                        self.angle = 0
                        self.ride_state = 1
                        spr.variant = 1
                        self.task_phase = 1
                        return
                    else
                        local res = spr:collide_solid(p, 0, wx, wy)
                        if (res & 0x10000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8))
                        elseif (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + I.s16(I.shl(res, 8)) + 256
                            p.speed_y_q = 0
                        end

                        if (res & 0xC0000) ~= 0 then
                            local keys = p.keys or 0
                            if (res & 0x80000) ~= 0 then
                                if (keys & DPAD_RIGHT) ~= 0 then
                                    p.x_q = p.x_q + 256
                                    p.move_state = p.move_state | 0x40
                                end
                            else
                                if (keys & DPAD_LEFT) ~= 0 then
                                    p.x_q = p.x_q - 256
                                    p.move_state = p.move_state | 0x40
                                end
                            end
                            p.x_q = p.x_q + I.asr(I.s16(res), 8) * 256
                            p.speed_x_q = 0
                            p.ground_speed_q = 0
                        end
                    end
                end
            end

            update_display_or_break(self)
            return
        end

        -- Phase 1: riding (PandaCart_TaskRide)
        update_terrain(self)

        if self.ride_state == 2 then
            local theta = self.angle
            if theta ~= 0 and theta <= 64 then
                self.q_speed = self.q_speed + 16
            elseif theta >= 192 then
                self.q_speed = self.q_speed - 16
            end
            if math.abs(self.q_speed) > 8 * 256 then
                self.q_speed = (self.q_speed < 0) and (-8 * 256) or (8 * 256)
            end
            local ang = (theta * 4) & 1023
            self.q_vx = I.qmul(objs.cos(ang), self.q_speed)
            self.q_vy = I.qmul(objs.sin(ang), self.q_speed) + 2 * 256
        elseif self.ride_state == 3 or self.ride_state == 1 then
            self.q_vy = self.q_vy + 32
        end

        self.qx = self.qx + self.q_vx
        self.qy = self.qy + self.q_vy

        local p = self.rider
        if p then
            local stage_state = objs.get_stage_field("stage_state")
            local is_coop = (sa3.mp and sa3.mp.mode() == "coop")
            if objs.player_is_state(p, "mp_warp_item_wait") or objs.player_is_state(p, "mp_teleport_wait") then
                objs.player_stop_song(p, SFX_PANDA_CART)
                self.rider = nil
            elseif (stage_state == 5 or stage_state == 6) and is_coop then
                objs.player_stop_song(p, SFX_PANDA_CART)
                self.rider = nil
            elseif spr:is_player_standing(p) then
                p.x_q = self.qx
                p.y_q = self.qy
            else
                self.rider = nil
            end
        end

        update_display_or_break(self)
    end,
}
