-- Ice Spike (Interactable 106, Twinkle Snow).
-- 1:1 port of src/game/sa3/interactables/ice_spike.c.

local SFX_ICE_SPIKE = 0x24A

-- Exact kIceSpikeShardParams[0..13] shard spawn offsets & velocities (Q24.8).
local SHARD_PARAMS = {
    {   512,  4096,  256, -640 },
    {  1024,  1024, -288, -640 },
    {  2560,  2560,  320, -640 },
    { -3584, -2048, -352, -640 },
    { -2048,     0,  384, -640 },
    { -1536, -4608, -416, -640 },
    {     0, -2560,  448, -640 },
    {  -512, -2048, -480, -640 },
    { -2560, -3072,  512, -640 },
    {  3072,     0, -544, -640 },
    {  4096,  2048,  576, -640 },
    {  4608,  1536, -608, -640 },
    { -1024, -1024,  640, -640 },
    { -2048, -2560, -672, -640 },
}

-- Exact kIceSpikeShardSpriteIndices[0..13] shard sprite variant base indices.
local SHARD_SPRITE_IDX = { 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 1, 0, 0, 1 }

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

local function init_shards_phase1(self)
    local I = sa3.int
    local qx = self.qx
    local qy = self.qy
    local time = I.s16(sa3.objects.get_stage_field("timer") * 16)
    self.sx = {}
    self.sy = {}
    self.svx = {}
    self.svy = {}
    for i = 1, self.shard_count do
        local pr = SHARD_PARAMS[i]
        self.sx[i] = qx + pr[1]
        self.sy[i] = qy + pr[2]
        self.svx[i] = I.s16(I.asr(pr[3], 1))
        self.svy[i] = I.s16(pr[4] + (time & 0xFF))
        time = I.s16(time + 0x40)
    end
    self.step_count = 2
    sa3.objects.play_se(SFX_ICE_SPIKE)
end

local function split_shards_phase2(self)
    local I = sa3.int
    local time = I.s16(sa3.objects.get_stage_field("timer") * 16)
    for i = 1, 7 do
        local pr = SHARD_PARAMS[i]
        self.svx[i] = I.s16(I.asr(pr[3], 1) + (time & 0xFF))
        self.svy[i] = I.s16(pr[4] + (time & 0xFF))
        time = I.s16(time + 0x40)
    end
    for i = 8, self.shard_count do
        local pr = SHARD_PARAMS[i]
        self.sx[i] = self.sx[i - 7]
        self.sy[i] = self.sy[i - 7]
        self.svx[i] = I.s16(I.asr(pr[3], 1) + (time & 0xFF))
        self.svy[i] = I.s16(pr[4] + (time & 0xFF))
        time = I.s16(time + 0x40)
    end
    self.step_count = 1
end

local function step_shards(self)
    local I = sa3.int
    local objs = sa3.objects
    if self.shatter_timer >= 16 then
        local r7 = self.shatter_timer - 16
        if r7 == 0 and self.shard_count ~= 14 then
            self.shard_count = 14
            self.shatter_timer = 80
            split_shards_phase2(self)
        end
        r7 = 64 - I.asr(objs.cos((r7 * 4) & 1023), 2)
        r7 = 64 - I.asr(objs.cos((r7 * 4) & 1023), 2)
        r7 = 64 - I.asr(objs.cos((r7 * 4) & 1023), 2)
        r7 = 96 - I.asr(I.cos((r7 * 4) & 1023) * 3, 9)
        if r7 < 10 then
            r7 = 10
        end
        for i = 1, self.shard_count do
            self.svy[i] = I.s16(self.svy[i] + 0x10)
            self.sx[i] = self.sx[i] + I.asr(self.svx[i] * r7, 5)
            self.sy[i] = self.sy[i] + I.asr(self.svy[i] * r7, 5)
        end
    else
        for i = 1, self.shard_count do
            self.svy[i] = I.s16(self.svy[i] + 0x10)
            self.sx[i] = self.sx[i] + self.svx[i]
            self.sy[i] = self.sy[i] + self.svy[i]
        end
    end
end

local function update_shattered(self)
    local I = sa3.int
    self.shatter_timer = self.shatter_timer - self.step_count
    if self.shatter_timer == 0 then
        self:despawn(true)
        return
    end
    for _ = 1, self.step_count do
        step_shards(self)
    end
    if self.shatter_timer >= 30 or (self.shatter_timer & 0x2) == 0 then
        local r8 = (self.shard_count == 14) and 1 or 0
        for i = 1, 3 do
            self.spr_shards[i]:update()
        end
        for i = 1, self.shard_count do
            local s2 = self.spr_shards[SHARD_SPRITE_IDX[i] + r8 + 1]
            s2:display(I.i(self.sx[i]), I.i(self.sy[i]))
        end
    end
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local wx = math.floor(self.x)
        local wy = math.floor(self.y)
        self.qx = wx * 256
        self.qy = wy * 256
        self.vy = 0
        self.phase = 0 -- 0=hanging, 1=falling, 2=shattered
        self.standing_mask = 0
        self.layer = 1
        self.shatter_timer = 80
        self.shard_count = 7
        self.step_count = 2

        self.spr = self:add_sprite({
            anim = "ice_spike",
            variant = 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
            world_space = true,
        })
        self.spr_shards = {}
        for i = 1, 3 do
            self.spr_shards[i] = self:add_sprite({
                anim = "ice_spike",
                variant = i,
                priority = 1,
                oam_order = 24,
                auto_update = false,
                world_space = true,
            })
        end
    end,

    on_update = function(self)
        local I = sa3.int
        local col = sa3.collision
        local cam = sa3.camera
        local spr = self.spr

        if self.phase == 2 then
            update_shattered(self)
            return
        end

        local p0, p1 = sp_players()
        local targets = { p0, p1 }

        if self.phase == 0 then
            local wx = I.i(self.qx)
            local wy = I.i(self.qy)
            local on_top_this_frame = 0

            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_valid_role(p) and col.is_player_active(p) then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(I.shl(res + 1, 8))
                        on_top_this_frame = on_top_this_frame | (1 << (i - 1))
                    elseif col.is_player_interactive(p) then
                        spr:collide_hurt(p, 1, wx, wy)
                    end
                end
            end

            local trig1 = false
            local trig2 = false
            for i = 1, 2 do
                local p = targets[i]
                if p then
                    local dy = I.i(p.y_q - self.qy)
                    local dx = I.i(p.x_q - self.qx)
                    local ang = I.atan2_1024(dy, dx)
                    local in_cone = (I.u16(ang - 0x81) < 0xFF)
                    if in_cone then
                        local dist_sq = dx * dx + dy * dy
                        if dist_sq <= 0x2710 then
                            if i == 1 then trig1 = true else trig2 = true end
                        end
                    end
                end
            end

            if (self.standing_mask ~= 0 and on_top_this_frame == 0) or trig1 or trig2 then
                self.phase = 1
            end

            if not col.is_pt_or_screen_active(wx, wy, wx - cam.x, wy - cam.y) then
                self:despawn(true)
                return
            end

            self.standing_mask = on_top_this_frame
            if self.standing_mask ~= 0 then
                spr:update()
            end
            spr:display(wx, wy)
            return
        end

        -- Phase 1: falling (IceSpike_TaskFall)
        local wx = I.i(self.qx)
        local wy = I.i(self.qy)

        self.vy = I.s16(self.vy + 0x20)
        self.qy = self.qy + self.vy

        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_interactive(p) then
                if spr:is_player_standing(p) then
                    p.y_q = p.y_q + self.vy
                end
                local res = spr:collide_solid(p, 0, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(I.shl(res + 1, 8))
                else
                    spr:collide_hurt(p, 1, wx, wy)
                end
            end
        end

        local floor_res = col.terrain_scan_v(wy + 6, wx, self.layer, 8)
        if floor_res < 0 then
            self.qy = self.qy + I.s16(I.shl(floor_res, 8))
            self.phase = 2
            init_shards_phase1(self)
            update_shattered(self)

            for i = 1, 2 do
                local p = targets[i]
                if p and col.is_player_active(p) and spr:is_player_standing(p) then
                    spr:detach_player(p)
                    p:set_state("spin_launch_rise")
                    p:run_state()
                    p.speed_y_q = p.speed_y_q - 768 -- -Q(3)
                end
            end
            return
        end

        if not col.is_pt_or_screen_active(wx, wy, wx - cam.x, wy - cam.y) then
            self:despawn(true)
            return
        end

        if self.standing_mask ~= 0 then
            spr:update()
        end
        spr:display(I.i(self.qx), I.i(self.qy))
    end,
}
