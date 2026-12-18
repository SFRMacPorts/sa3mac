-- Rocket (Interactable 111, Toy Kingdom).
-- 1:1 port of src/game/sa3/interactables/rocket.c.

local SFX_ROCKET_ACCELERATING = 0x256
local SFX_ROCKET_EXPLODING = 0x299

-- Initial star particle offsets and velocities (Q24.8): { off_x, off_y, vel_x, vel_y }
local STAR_INIT = {
    {   512,  4096,  256, -448 },
    {  1024,  1024, -288,  512 },
    {  2560,  2560,  320,  448 },
    { -3584, -2048, -352, -512 },
    { -2048,     0,  384, -448 },
    { -1536, -4608, -416,  384 },
    {     0, -2560,  448,  512 },
    {  -512, -2048, -480, -512 },
    { -2560, -3072,  512, -448 },
    {  3072,     0, -544,  512 },
    {  4096,  2048,  576,  512 },
    {  4608,  1536, -608, -448 },
    { -1024, -1024,  640, -576 },
    { -2048, -2560, -672,  576 },
    { -3072, -4096,  704,  448 },
    { -2560, -4608, -736, -688 },
}

local STAR_SPRITE_IDX = { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1 }

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function release_all_riders(self, targets)
    local objs = sa3.objects
    for i = 1, 2 do
        local p = targets[i]
        if p and ((self.rider_bits >> ((i - 1) * 2)) & 1) ~= 0 then
            objs.player_enter_action(p, "spring_box_launch")
            p.move_state = p.move_state & (~0x10000020) -- clear 0x10000000 | MOVE_FLAG_ON_ENTITY
            p:clear_colliding()
            p.speed_y_q = -4 * 256
            p.speed_x_q = 0
        end
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        local I = sa3.int
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.wx = wx
        self.wy = wy
        self.qx = wx * 256
        self.qy = wy * 256
        self.q_top = self.qy + (p.s1 or -16) * 8 * 256
        self.rider_bits = 0
        self.phase = 0 -- 0=idle, 1=ascending, 2=star_particles
        self.star_timer = 0

        self.star_x = {}
        self.star_y = {}
        self.star_vx = {}
        self.star_vy = {}
        for i = 1, 16 do
            local st = STAR_INIT[i]
            self.star_x[i] = st[1] + self.qx
            self.star_y[i] = st[2] + self.q_top
            self.star_vx[i] = I.s16(I.asr(st[3], 1))
            self.star_vy[i] = I.s16(I.asr(st[4], 1))
        end

        self.spr = self:add_sprite({
            anim = "rocket",
            variant = 0,
            priority = 1,
            oam_order = 20,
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
                oam_order = 4,
                auto_update = false,
                world_space = true,
            })
        end
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local cam = sa3.camera
        local spr = self.spr

        if self.phase == 2 then
            self.star_timer = self.star_timer - 1
            if self.star_timer == 0 then
                self:despawn(true)
                return
            end

            if self.star_timer >= 26 then
                local theta = self.star_timer - 26
                local v = 64 - I.asr(objs.cos((theta * 4) & 1023), 2)
                v = 64 - I.asr(objs.cos((v * 4) & 1023), 2)
                v = 64 - I.asr(objs.cos((v * 4) & 1023), 2)
                v = 96 - I.asr(I.cos((v * 4) & 1023) * 3, 9)
                if v < 10 then
                    v = 10
                end
                for i = 1, 16 do
                    self.star_vy[i] = I.s16(self.star_vy[i] + 16)
                    self.star_x[i] = self.star_x[i] + I.asr(self.star_vx[i] * v, 5)
                    self.star_y[i] = self.star_y[i] + I.asr(self.star_vy[i] * v, 5)
                end
            else
                for i = 1, 16 do
                    self.star_vy[i] = I.s16(self.star_vy[i] + 32)
                    self.star_x[i] = self.star_x[i] + self.star_vx[i]
                    self.star_y[i] = self.star_y[i] + self.star_vy[i]
                end
            end

            if self.star_timer < 30 and (self.star_timer & 0x2) ~= 0 then
                return
            end

            for i = 1, 3 do
                self.star_sprs[i]:update()
            end
            for i = 1, 16 do
                local s = self.star_sprs[STAR_SPRITE_IDX[i]]
                s:display(I.i(self.star_x[i]), I.i(self.star_y[i]))
            end
            return
        end

        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        if self.phase == 0 then
            self.rider_bits = 0
            local wx = self.wx
            local wy = self.wy

            for i = 1, 2 do
                local p = targets[i]
                if p then
                    local ms = p.move_state
                    if (ms & 0x01000100) == 0
                        and not objs.player_is_state(p, "tag.knuckles_thrown_windup")
                        and (ms & 0x4) ~= 0 then
                        if spr:collide_player(p, 0, 0, wx, wy) then
                            objs.player_reset_move_fx(p)
                            objs.player_enter_action(p, "rocket_grab")
                            spr:attach_player(p)
                            self.rider_bits = self.rider_bits | (1 << ((i - 1) * 2))
                        end
                    end
                end
            end

            if self.rider_bits ~= 0 then
                objs.play_se(SFX_ROCKET_ACCELERATING)
                self.phase = 1
            end

            if not col.is_pt_or_screen_active(wx, wy, wx - cam.x, wy - cam.y) then
                for i = 1, 2 do
                    local p = targets[i]
                    if p and ((self.rider_bits >> ((i - 1) * 2)) & 1) ~= 0 then
                        objs.player_enter_action(p, "spring_box_launch")
                        p.move_state = p.move_state & (~0x10000000)
                        p.speed_y_q = -4 * 256
                        p.speed_x_q = 0
                    end
                end
                objs.stop_se(SFX_ROCKET_ACCELERATING)
                self:despawn(true)
                return
            end

            spr:update()
            spr:display(I.i(self.qx), I.i(self.qy))
            return
        end

        -- Phase 1: ascending (Rocket_TaskAscend)
        self.qy = self.qy - 6 * 256
        local cur_ix = I.i(self.qx)
        local cur_iy = I.i(self.qy)
        local jump_mask = sa3.stage.jump_button

        for i = 1, 2 do
            local p = targets[i]
            if p then
                local shift = (i - 1) * 2
                local bit1 = 1 << shift
                local bit2 = 2 << shift
                if (p.move_state & 0x01000100) ~= 0 then
                    self.rider_bits = (self.rider_bits & (~bit1)) | bit2
                end

                local mask = self.rider_bits & (3 << shift)
                if mask == 0 then
                    local ms = p.move_state
                    if (ms & 0x01000100) == 0 and (ms & 0x4) ~= 0 and p.speed_y_q > 0 then
                        if spr:collide_player(p, 0, 0, cur_ix, cur_iy) then
                            objs.player_reset_move_fx(p)
                            objs.player_enter_action(p, "rocket_grab")
                            spr:attach_player(p)
                            self.rider_bits = self.rider_bits | bit1
                        end
                    end
                elseif mask == (self.rider_bits & bit1) then
                    p.y_q = p.y_q - 6 * 256
                    if not spr:is_player_standing(p) then
                        self.rider_bits = (self.rider_bits & (~bit1)) | bit2
                    end

                    if objs.player_is_state(p, "stage_clear_pose_wait")
                        or not objs.player_is_state(p, "held_by_rocket_or_gemerl") then
                        p.move_state = p.move_state & (~0x10000020)
                        p:clear_colliding()
                        self.rider_bits = (self.rider_bits & (~bit1)) | bit2
                    elseif (p.keys_pressed & jump_mask) ~= 0 then
                        self.rider_bits = (self.rider_bits & (~bit1)) | bit2
                        p.move_state = p.move_state & (~0x10000028) -- 0x10000000 | COLLIDING_ENT | MOVE_FLAG_NO_AIR_CONTROL
                        p:clear_colliding()
                        p.speed_y_q = 0
                        p.speed_x_q = 0
                        if (p.ability_bits & 0x40) ~= 0 then
                            p:set_state("shared.jump")
                        else
                            p:set_state("shared.jump_no_spin")
                        end
                    else
                        p.y_q = self.qy + 39 * 256
                        if (p.move_state & 0x1) == 0 then
                            p.x_q = self.qx - 4 * 256
                        else
                            p.x_q = self.qx + 4 * 256
                        end
                    end
                end
            end
        end

        if self.qy < self.q_top then
            release_all_riders(self, targets)
            self.star_timer = 90
            self.phase = 2
            objs.stop_se(SFX_ROCKET_ACCELERATING)
            objs.play_se(SFX_ROCKET_EXPLODING)
        end

        if not col.is_pt_or_screen_active(self.wx, self.wy, cur_ix - cam.x, cur_iy - cam.y) then
            release_all_riders(self, targets)
            objs.stop_se(SFX_ROCKET_ACCELERATING)
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(cur_ix, cur_iy)
    end,
}
