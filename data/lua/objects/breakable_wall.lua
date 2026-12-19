-- Breakable Wall (SP 057).
-- 1:1 GBA parity port of src/game/sa3/interactables/breakable_wall.c.

-- Zone table (zones 0..5; Zone 6 & Bonus Enemies map to Zone 0).
-- Each entry: { anim, intact_vars = { [0]=..., [1]=... }, hit_vars = { [0]..[3] }, debris_vars = { [0]=6, [1]=7 } }
local ZONE_SPECS = {
    [0] = { "breakable_wall_1", { [0] = 3, [1] = 0 }, { [0] = 4, [1] = 5, [2] = 1, [3] = 2 } },
    [1] = { "breakable_wall_2", { [0] = 0, [1] = 3 }, { [0] = 1, [1] = 2, [2] = 4, [3] = 5 } },
    [2] = { "breakable_wall_3", { [0] = 0, [1] = 3 }, { [0] = 1, [1] = 2, [2] = 4, [3] = 5 } },
    [3] = { "breakable_wall_4", { [0] = 0, [1] = 3 }, { [0] = 1, [1] = 2, [2] = 4, [3] = 5 } },
    [4] = { "breakable_wall_5", { [0] = 0, [1] = 3 }, { [0] = 1, [1] = 2, [2] = 4, [3] = 5 } },
    [5] = { "breakable_wall_6", { [0] = 3, [1] = 0 }, { [0] = 4, [1] = 5, [2] = 1, [3] = 2 } },
}

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

local function resolve_zone()
    local act = sa3.stage and sa3.stage.act or 0
    if act == 9 then -- ACT_SLOT_BONUS_ENEMIES
        return 0
    end
    local zone = sa3.stage and sa3.stage.zone or 0
    return (zone ~= 6 and ZONE_SPECS[zone]) and zone or 0
end

local function apply_damage(self, tier)
    local cfg = self.config or {}
    local spr = self.sprite
    local spec = ZONE_SPECS[self.zone_idx]

    if self.min_tier >= tier then
        sa3.objects.play_se(cfg.sound_bounce or "se.pendulum_hit")
        return
    end

    local dmg = tier - self.min_tier
    if self.hp <= dmg then
        self.hp = 0
        sa3.objects.play_se(cfg.sound_break or "se.ice_spike")
        spr.variant = spec[3][self.orient * 2 + 1]
    else
        self.hp = self.hp - dmg
        sa3.objects.play_se(cfg.sound_crack or "se.breakable_wall")
        spr.variant = spec[3][self.orient * 2 + self.crack_stage]
        if self.crack_stage == 0 then
            self.crack_stage = 1
        end
    end
end

return {
    anim = "breakable_wall_1",
    sound_bounce = "se.pendulum_hit",
    sound_crack = "se.breakable_wall",
    sound_break = "se.ice_spike",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local u4 = (props and props.u4) or 0
        self.min_tier = sa3.objects.first_set_bit(u4, 3)
        self.orient = (u4 >> 7) & 1
        self.hp = ((props and props.s0) or 1) & 0xFF
        self.crack_stage = 0
        self.broken = false
        self.break_timer = 0
        self.debris = {}

        local z = resolve_zone()
        self.zone_idx = z
        local spec = ZONE_SPECS[z]
        local anim_name = (cfg.anim ~= "breakable_wall_1" and cfg.anim) or spec[1]
        self.wall_anim = anim_name

        self.sprite = self:add_sprite({
            anim = anim_name,
            variant = spec[2][self.orient],
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)

        if self.broken then
            -- BreakableWall_TaskBreaking + BreakableWall_TaskDebrisFlight
            if self.break_timer == 0 then
                local count = sa3.players.count()
                for i = 0, count - 1 do
                    local p = sa3.players.get(i)
                    if p and spr:is_player_standing(p) then
                        spr:detach_player(p)
                    end
                end

                local _, _, bx2, by2 = spr:box(0)
                local off_x = bx2 and sa3.int.div(math.floor(bx2 - wx + 0.5), 2) or 0
                local off_y = by2 and sa3.int.div(math.floor(by2 - wy + 0.5), 2) or 0
                local cx = wx + off_x
                local cy = wy + off_y

                for i = 0, 5 do
                    local r = sa3.int.rand32() & 0x1FF
                    local vx = sa3.int.asr(sa3.int.cos(r) * 0x200, 14)
                    local vy = sa3.int.asr(sa3.int.sin(r) * 0x200, 14)
                    local ds = self:add_sprite({
                        anim = self.wall_anim,
                        variant = 6 + (i & 1),
                        priority = 0,
                        oam_order = 8,
                        speed = 1.0,
                        auto_update = false,
                        update_on_spawn = true,
                    })
                    if i > 1 then
                        ds.frame_flags = 0x80000 -- FRAME_BIT_MASK_SKIP_TILE_LOAD
                    end
                    self.debris[#self.debris + 1] = {
                        spr = ds,
                        qx = cx * 256,
                        qy = cy * 256,
                        vx = vx,
                        vy = vy,
                        life = 30,
                    }
                end
            elseif self.break_timer == 40 then
                self:despawn(true)
                return
            end

            for i = 1, #self.debris do
                local d = self.debris[i]
                if d.life > 0 then
                    d.life = d.life - 1
                    if d.life > 0 then
                        d.qx = d.qx + d.vx
                        d.vy = d.vy + 32
                        d.qy = d.qy + d.vy
                        d.spr:display(sa3.int.i(d.qx), sa3.int.i(d.qy))
                    end
                end
            end

            self.break_timer = self.break_timer + 1
            return
        end

        -- BreakableWall_TaskCollide
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner
        local stage_state = sa3.objects.get_stage_field("stage_state")
        local can_attack = (stage_state ~= 6 and stage_state ~= 7 and stage_state ~= 8)

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p and sa3.collision.is_player_active(p) then
                local atk_res = can_attack and spr:collide_rect(p, 0, 1, 1, wx, wy) or 0
                if atk_res ~= 0 then
                    if (atk_res & 0x10000) ~= 0 then
                        if self.orient == 0 then
                            p.y_q = p.y_q + q8_low(atk_res)
                            p.speed_y_q = -2 * 256
                        else
                            p.x_q = p.x_q - p.speed_x_q
                            p.speed_x_q = 0
                        end
                    elseif (atk_res & 0x20000) ~= 0 then
                        if self.orient == 0 then
                            p.y_q = p.y_q + q8_low(atk_res) + (p.gravity_flipped and -256 or 256)
                            p.speed_y_q = 0
                        else
                            p.x_q = p.x_q - p.speed_x_q
                            p.speed_x_q = 0
                        end
                    else
                        p.x_q = p.x_q + q8_high(atk_res)
                        if self.orient ~= 0 then
                            p.speed_y_q = -2 * 256
                        end
                    end

                    apply_damage(self, p.break_tier)
                    sa3.objects.player_enter_action(p, "breakable_wall_bounce")
                elseif sa3.collision.is_player_valid_role(p) then
                    local res = spr:collide_solid(p, 0, wx, wy)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + q8_low(res)
                        p.speed_y_q = 0
                    elseif (res & 0x20000) ~= 0 then
                        p.y_q = p.y_q + q8_low(res) + (p.gravity_flipped and -256 or 256)
                        p.speed_y_q = 0
                    end

                    if (res & 0xC0000) ~= 0 then
                        p.x_q = p.x_q + q8_high(res)
                        p.speed_x_q = 0
                        p.ground_speed_q = 0
                        if (res & 0x40000) ~= 0 and (p.keys & 0x20) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | 0x40
                        elseif (res & 0x80000) ~= 0 and (p.keys & 0x10) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | 0x40
                        end
                    end
                end
            end
        end

        if self.hp == 0 then
            self.broken = true
            self.break_timer = 0
        end

        -- BreakableWall_DisplayOrDestroy
        if not sa3.collision.is_world_pt_active(wx, wy) then
            if p0 then spr:detach_player(p0) end
            if p1 then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
