-- Goal Ring (IA 055) & Boss/Goal Trigger (IA 087).
-- 1:1 GBA port of goal_ring.c, goal_ring_impl.c, and trigger_boss_and_goal_ring.c.

local I = sa3.int

local GAME_MODE_MP_STORY_COOP    = 5
local GAME_MODE_MP_MULTI_PACK    = 6
local GAME_MODE_BOSS_TIME_ATTACK = 4

local MS_DEAD    = 0x00000100
local MS_1000000 = 0x01000000

local SPRITE_FLAG_PRIO_1   = 0x00001000
local SPRITE_FLAG_MASK_18  = 0x00040000

local ACT_BOSS = 7
local ZONE_5   = 4
local ZONE_6   = 5

-- gUnknown_080CFA58[0..17]: boss id + post-defeat camera bounds (-1 = unchanged).
local TRIGGER_BOSS_TABLE = {
    [0]  = { boss = "gemerl",     min_x = -1, max_x = 7488,  min_y = 0,  max_y = 3168 },
    [1]  = { boss = "gemerl",     min_x = -1, max_x = 8160,  min_y = 0,  max_y = 2880 },
    [2]  = { boss = "gemerl",     min_x = -1, max_x = 12960, min_y = 0,  max_y = 1632 },
    [3]  = { boss = "gemerl",     min_x = -1, max_x = 2400,  min_y = -1, max_y = -1   },
    [4]  = { boss = "boss_1",     min_x = -1, max_x = 2400,  min_y = -1, max_y = -1   },
    [5]  = { boss = "boss_2",     min_x = -1, max_x = -1,    min_y = -1, max_y = -1   },
    [6]  = { boss = "boss_3",     min_x = -1, max_x = -1,    min_y = -1, max_y = -1   },
    [7]  = { boss = "boss_4",     min_x = -1, max_x = 2208,  min_y = -1, max_y = -1   },
    [8]  = { boss = "boss_5",     min_x = -1, max_x = 2016,  min_y = -1, max_y = -1   },
    [9]  = { boss = "boss_6",     min_x = -1, max_x = 2496,  min_y = 0,  max_y = 480  },
    [10] = { boss = "boss_7",     min_x = -1, max_x = 1728,  min_y = -1, max_y = -1   },
    [11] = { boss = "boss_final", min_x = -1, max_x = -1,    min_y = -1, max_y = -1   },
    [12] = { boss = nil,          min_x = 0,  max_x = 0,     min_y = 0,  max_y = 0    },
    [13] = { boss = nil,          min_x = 0,  max_x = 0,     min_y = 0,  max_y = 0    },
    [14] = { boss = nil,          min_x = 0,  max_x = 0,     min_y = 0,  max_y = 0    },
    [15] = { boss = nil,          min_x = 0,  max_x = 0,     min_y = 0,  max_y = 0    },
    [16] = { boss = nil,          min_x = 0,  max_x = 0,     min_y = 0,  max_y = 0    },
    [17] = { boss = "goal_impl",  min_x = -1, max_x = -1,    min_y = -1, max_y = -1   },
}

local function is_in_cam_range(sx, sy)
    local vw = sa3.camera.view_width
    local vh = sa3.camera.view_height
    return sx >= -128 and sx <= vw + 128 and sy >= -128 and sy <= vh + 128
end

local function spawn_goal_ring_sprites(self, anim_id, sparkle_order)
    self.sprite = self:add_sprite({
        anim = anim_id,
        variant = 0,
        priority = 1,
        oam_order = 24,
        world_space = true,
        auto_update = false,
        update_on_spawn = true,
    })
    self.sparkle_sprite = self:add_sprite({
        anim = anim_id,
        variant = 8,
        priority = 1,
        oam_order = sparkle_order,
        frame_flags = I.bor(SPRITE_FLAG_MASK_18, SPRITE_FLAG_PRIO_1),
        world_space = true,
        auto_update = false,
        update_on_spawn = true,
    })
end

-- ---- IA 055: Standard Stage Goal Ring (goal_ring.c) ----

local function start_goal_rise(self, is_impl)
    local cam = sa3.camera
    self.phase = is_impl and "impl_rising" or "rising"
    self.rise_timer = 0
    self.anim_spd_raw = 16 -- SPRITE_ANIM_SPEED(1.0)
    self.screen_x = self.world_x - cam.x
    self.screen_y = self.world_y - cam.y
    if self.sprite then
        self.sprite.variant = 4
        self.sprite.speed = 1.0
        self.sprite.world_space = false
    end
    if self.sparkle_sprite then
        self.sparkle_sprite.speed = 1.0
        self.sparkle_sprite.world_space = false
    end
end

local function update_goal_ring_055(self)
    local wx, wy = self.world_x, self.world_y

    if self.phase == "rising" then
        self.rise_timer = self.rise_timer + 1
        if self.rise_timer > 120 then
            self.rise_timer = 0
            for i = 0, 1 do
                local pl = sa3.player(i)
                if pl then
                    pl:set_state("goal_pose")
                end
            end
            self:despawn(true)
            return
        end

        self.screen_y = self.screen_y - I.asr(self.rise_timer, 3)
        if self.screen_y < -16 then
            self.screen_y = -16
        end
        if self.anim_spd_raw < 64 then
            self.anim_spd_raw = I.band(self.anim_spd_raw + I.asr(self.rise_timer, 1), 0xFF)
        end
        local spd = self.anim_spd_raw / 16.0
        if self.sprite then self.sprite.speed = spd end
        if self.sparkle_sprite then self.sparkle_sprite.speed = spd end

        if is_in_cam_range(self.screen_x, self.screen_y) then
            if self.sprite then
                self.sprite:update()
                self.sprite:display(self.screen_x, self.screen_y)
            end
            if self.sparkle_sprite then
                self.sparkle_sprite:update()
                self.sparkle_sprite:display(self.screen_x, self.screen_y)
            end
        end
        return
    end

    -- sub_803414C: cull check and sprite update/display BEFORE collision check (matches GBA).
    if not sa3.collision.is_world_pt_active(wx, wy) then
        self.impl_phase = "culled"
        self:despawn(true)
        return
    end
    if self.sprite then
        self.sprite:update()
        self.sprite:display(wx, wy)
    end
    if self.sparkle_sprite then
        self.sparkle_sprite:update()
        self.sparkle_sprite:display(wx, wy)
    end

    local p1 = sa3.player()
    if not p1 then
        return
    end
    local p2 = p1.partner
    local mode = sa3.stage.game_mode
    local unk4 = sa3.objects.get_stage_field("unk4")
    local cfg = self.config or {}
    local cue = cfg.sound or "se.goal_ring"

    if mode == GAME_MODE_MP_STORY_COOP then
        local hit1 = (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        local hit2 = p2 and (not p2.dead) and self.sprite and self.sprite:collide_player(p2, 0, 0, wx, wy)
        if hit1 or hit2 or (unk4 == 5) then
            sa3.objects.player_play_song(p1, cue)
            p1:set_state("goal_walk_to_center")
            sa3.objects.set_stage_field("unk4", 5)
            start_goal_rise(self, false)
        end
    else
        local blocked = I.band(p1.move_state, I.bor(MS_1000000, MS_DEAD)) ~= 0
        local hit1 = (not blocked) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        if hit1 or (unk4 == 5) then
            local already_clear = (unk4 == 5)
            sa3.objects.player_play_song(p1, cue)
            p1:set_state("goal_walk_to_center")

            if mode <= GAME_MODE_MP_STORY_COOP then
                if p2 and p2.role == 2 then
                    p2:set_state("goal_walk_to_center")
                end
            end

            sa3.objects.set_stage_field("unk4", 5)

            if (mode == GAME_MODE_MP_MULTI_PACK) and (not already_clear) then
                local r3 = 0x55
                r3 = r3 - I.shl(1, p1.index * 2)
                r3 = r3 - I.shl(1, p1.partner_index * 2)
                sa3.objects.set_stage_field("unk5", I.band(r3, 0xFF))
            end

            start_goal_rise(self, false)
        end
    end
end

-- ---- IA 087: Boss & Boss-Act Goal Ring Trigger (trigger_boss_and_goal_ring.c + goal_ring_impl.c) ----

local function init_trigger_cam_origin(self)
    local cam = sa3.camera
    self.q_cam_x = I.shl(cam.x, 8)
    self.q_cam_y = I.shl(cam.y, 8)
    if (sa3.stage.act == ACT_BOSS) and (sa3.stage.zone == ZONE_5) then
        if cam.x < 1280 then
            self.q_min_y = I.shl(1340, 8)
        else
            self.q_min_y = I.shl(1304, 8)
        end
    end
end

local function expand_trigger_cam_for_viewport(self)
    local is_single_pak = (sa3.stage.game_mode == 7)
    local max_lvl_x = (not is_single_pak) and I.shl(sa3.camera.max_level_x or 0, 8) or 0
    local max_lvl_y = (not is_single_pak) and I.shl(sa3.camera.max_level_y or 0, 8) or 0
    local vw = sa3.camera.view_width
    local vh = sa3.camera.view_height
    local q_vw = I.shl(vw, 8)
    local q_vh = I.shl(vh, 8)
    local dx = self.q_max_x - self.q_min_x
    local dy = self.q_max_y - self.q_min_y

    if dx < q_vw then
        local mid_x = I.div(self.q_min_x + self.q_max_x, 2)
        self.q_min_x = mid_x - I.shl(I.div(vw, 2), 8)
        if self.q_min_x < 0 then
            self.q_min_x = 0
        end
        self.q_max_x = self.q_min_x + q_vw
    end
    if max_lvl_x > 0 and self.q_max_x > max_lvl_x then
        local overflow = self.q_max_x - max_lvl_x
        self.q_max_x = max_lvl_x
        self.q_min_x = self.q_min_x - overflow
        if self.q_min_x < 0 then
            self.q_min_x = 0
        end
    end

    if dy < q_vh then
        self.q_min_y = self.q_max_y - q_vh
        if self.q_min_y < 0 then
            self.q_min_y = 0
            self.q_max_y = q_vh
        end
    end
    if max_lvl_y > 0 and self.q_max_y > max_lvl_y then
        local overflow = self.q_max_y - max_lvl_y
        self.q_max_y = max_lvl_y
        self.q_min_y = self.q_min_y - overflow
        if self.q_min_y < 0 then
            self.q_min_y = 0
        end
    end
end

local function update_goal_impl(self)
    local wx, wy = self.world_x, self.world_y

    if self.phase == "impl_rising" then
        local t = self.rise_timer
        self.rise_timer = t + 1
        if t >= 120 then
            if sa3.stage.game_mode == GAME_MODE_BOSS_TIME_ATTACK then
                for i = 0, 1 do
                    local pl = sa3.player(i)
                    if pl then
                        pl:set_state("goal_pose")
                    end
                end
                self:despawn(false)
                return
            else
                sa3.stage.results_finish("boss_clear")
                return
            end
        end

        self.screen_y = self.screen_y - I.asr(self.rise_timer, 3)
        if self.screen_y < -16 then
            self.screen_y = -16
        end
        if self.anim_spd_raw < 64 then
            self.anim_spd_raw = I.band(self.anim_spd_raw + I.asr(self.rise_timer, 1), 0xFF)
        end
        local spd = self.anim_spd_raw / 16.0
        if self.sprite then self.sprite.speed = spd end
        if self.sparkle_sprite then self.sparkle_sprite.speed = spd end

        if is_in_cam_range(self.screen_x, self.screen_y) then
            if self.sprite then
                self.sprite:update()
                self.sprite:display(self.screen_x, self.screen_y)
            end
            if self.sparkle_sprite then
                self.sparkle_sprite:update()
                self.sparkle_sprite:display(self.screen_x, self.screen_y)
            end
        end
        return
    end

    if not sa3.collision.is_world_pt_active(wx, wy) then
        self.impl_phase = "culled"
        self:despawn(true)
        return
    end
    if self.sprite then
        self.sprite:update()
        self.sprite:display(wx, wy)
    end
    if self.sparkle_sprite then
        self.sparkle_sprite:update()
        self.sparkle_sprite:display(wx, wy)
    end

    local p1 = sa3.player(0)
    local p2 = sa3.player(1)
    if not p1 then
        return
    end
    local mode = sa3.stage.game_mode
    local cue = (self.config and self.config.sound) or "se.goal_ring"

    if mode == GAME_MODE_MP_STORY_COOP then
        local hit1 = (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        local hit2 = p2 and (not p2.dead) and self.sprite and self.sprite:collide_player(p2, 0, 0, wx, wy)
        if hit1 or hit2 or (sa3.objects.get_stage_field("unk4") == GAME_MODE_MP_STORY_COOP) then
            sa3.objects.player_play_song(p1, cue)
            sa3.objects.player_reset_move_fx(p1)
            sa3.objects.set_stage_field("unk4", 5)
            p1:set_state("goal_run_off_right")
            start_goal_rise(self, true)
        end
    else
        if (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy) then
            sa3.objects.player_play_song(p1, cue)
            sa3.objects.player_reset_move_fx(p1)
            sa3.objects.set_stage_field("unk4", 5)
            if mode ~= GAME_MODE_BOSS_TIME_ATTACK then
                p1:set_state("goal_run_off_right")
                if p2 then p2:set_state("goal_run_off_right") end
            else
                p1:set_state("goal_walk_to_center")
            end
            start_goal_rise(self, true)
        end
    end
end

local function check_trigger_abort_bd(self)
    if sa3.objects.get_stage_field("unkbd") == 0 then
        return false
    end
    local p = sa3.player()
    if not p then
        return false
    end
    local px = I.asr(p.x_q, 8)
    local py = I.asr(p.y_q, 8)
    local cam = sa3.camera
    if px >= cam.min_x - 10 and px <= cam.max_x + 10 and py >= cam.min_y - 10 and py <= cam.max_y + 10 then
        sa3.objects.set_stage_field("unkbd", 0)
        return false
    end

    cam.min_x = self.orig_min_x
    cam.min_y = self.orig_min_y
    cam.max_x = self.orig_max_x
    cam.max_y = self.orig_max_y

    if self.boss_num >= 3 and self.boss_num < 13 then
        self.phase = "trig_reenter_wait"
    else
        if self.boss_handle and sa3.bosses and sa3.bosses.set_trigger_phase then
            sa3.bosses.set_trigger_phase(self.boss_handle, 3)
        end
        self.boss_handle = nil
        self:despawn(true)
    end
    return true
end

local function apply_post_defeat_bounds(self)
    local tc = TRIGGER_BOSS_TABLE[self.boss_num]
    if tc then
        local cam = sa3.camera
        if tc.min_x ~= -1 then cam.min_x = tc.min_x end
        if tc.min_y ~= -1 then cam.min_y = tc.min_y end
        if tc.max_x ~= -1 then cam.max_x = tc.max_x end
        if tc.max_y ~= -1 then cam.max_y = tc.max_y end
    end
    self:despawn(false)
end

local function resolve_boss_spawn_pos(boss_name, wx, wy)
    if boss_name == "boss_4" then
        return 1488, wy
    elseif boss_name == "boss_5" or boss_name == "boss_6" then
        return wx + 4, wy
    elseif boss_name == "boss_7" then
        return 0x408, 0x249 -- (1032, 585) per boss_7.c
    elseif boss_name == "boss_final" then
        return 1656, 150
    end
    return wx, wy
end

local function update_trigger_087(self)
    if self.impl_phase ~= nil then
        update_goal_impl(self)
        if self.impl_phase == "culled" or self.phase == "impl_rising" then
            return
        end
    end

    if self.phase == "trig_reenter_wait" then
        local p = sa3.player()
        if p and p.x_q >= self.q_min_x - 0x8000 and p.x_q <= self.q_max_x + 0x8000
            and p.y_q >= self.q_min_y - 0x8000 and p.y_q <= self.q_max_y + 0x8000 then
            self.unk3c = 0
            init_trigger_cam_origin(self)
            expand_trigger_cam_for_viewport(self)
            self.phase = "trig_pan"
        end
        return
    end

    if self.phase == "trig_active" then
        if self.boss_spawned and sa3.bosses and sa3.bosses.count and sa3.bosses.count() == 0 then
            apply_post_defeat_bounds(self)
            return
        end
        check_trigger_abort_bd(self)
        return
    end

    -- trig_pan (Task_TriggerBossAndGoalRingInit)
    self.unk3c = self.unk3c + 1
    local tc = TRIGGER_BOSS_TABLE[self.boss_num]
    if (not self.boss_spawned) and tc and tc.boss and self.unk3c > 4 then
        self.boss_spawned = true
        if tc.boss == "goal_impl" then
            local anim_id = (self.config and self.config.anim) or "goal_ring"
            spawn_goal_ring_sprites(self, anim_id, 24)
            self.impl_phase = "idle"
        elseif sa3.bosses and sa3.bosses.spawn then
            local boss_name = self.boss_id or tc.boss
            local sx, sy = resolve_boss_spawn_pos(boss_name, self.world_x, self.world_y)
            -- Exact GBA trigger_boss_and_goal_ring.c:168,231: trig->unk2F = 1 while panning.
            self.boss_handle = sa3.bosses.spawn(boss_name, sx, sy, 1)
        end
    end

    local cam = sa3.camera
    local q_vw = I.shl(cam.view_width, 8)
    local q_vh = I.shl(cam.view_height, 8)

    if self.q_cam_x < self.q_min_x then
        self.q_cam_x = self.q_cam_x + self.unk2c
        if self.q_cam_x > self.q_min_x then self.q_cam_x = self.q_min_x end
    elseif self.q_cam_x + q_vw > self.q_max_x then
        local target_x = math.max(self.q_min_x, self.q_max_x - q_vw)
        if self.q_cam_x > target_x then
            self.q_cam_x = self.q_cam_x - self.unk2c
            if self.q_cam_x < target_x then self.q_cam_x = target_x end
        end
    end

    local step_y = I.asr(self.unk2c, 1)
    if self.q_cam_y < self.q_min_y then
        self.q_cam_y = self.q_cam_y + step_y
        if self.q_cam_y > self.q_min_y then self.q_cam_y = self.q_min_y end
    elseif self.q_cam_y + q_vh > self.q_max_y then
        local target_y = math.max(self.q_min_y, self.q_max_y - q_vh)
        if self.q_cam_y > target_y then
            self.q_cam_y = self.q_cam_y - step_y
            if self.q_cam_y < target_y then self.q_cam_y = target_y end
        end
    end

    cam.min_x = I.asr(self.q_min_x >= self.q_cam_x and self.q_cam_x or self.q_min_x, 8)
    cam.max_x = (self.q_max_x <= self.q_cam_x + q_vw) and (I.asr(self.q_cam_x, 8) + cam.view_width) or I.asr(self.q_max_x, 8)
    cam.min_y = I.asr(self.q_min_y >= self.q_cam_y and self.q_cam_y or self.q_min_y, 8)
    cam.max_y = (self.q_max_y <= self.q_cam_y + q_vh) and (I.asr(self.q_cam_y, 8) + cam.view_height) or I.asr(self.q_max_y, 8)

    local min_x_i = I.asr(self.q_min_x, 8)
    local max_x_i = I.asr(self.q_max_x, 8)
    local min_y_i = I.asr(self.q_min_y, 8)
    local max_y_i = I.asr(self.q_max_y, 8)
    local is_single_pak = (sa3.stage.game_mode == 7)
    local level_max_x = (not is_single_pak) and (cam.max_level_x or 0) or 0
    local level_max_y = (not is_single_pak) and (cam.max_level_y or 0) or 0
    local x_ready = (cam.x >= min_x_i and cam.x + cam.view_width <= max_x_i)
        or (level_max_x > 0 and cam.view_width > level_max_x and cam.x == 0 and self.q_cam_x <= self.q_min_x)
    local y_ready = (cam.y >= min_y_i and cam.y + cam.view_height <= max_y_i)
        or (level_max_y > 0 and cam.view_height > level_max_y and cam.y == 0 and self.q_cam_y <= self.q_min_y)

    if x_ready and y_ready and self.unk3c > 4 then
        cam.min_x = min_x_i
        cam.max_x = max_x_i
        cam.min_y = min_y_i
        cam.max_y = max_y_i
        -- Exact GBA trigger_boss_and_goal_ring.c:333: trig->unk2F = 2 on pan completion.
        if self.boss_handle and sa3.bosses and sa3.bosses.set_trigger_phase then
            sa3.bosses.set_trigger_phase(self.boss_handle, 2)
        end
        self.phase = "trig_active"
    end

    check_trigger_abort_bd(self)
end

return {
    anim = "goal_ring",
    sound = "se.goal_ring",
    sound_vs = "se.vs.goal",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.boss_id = props.boss_id

        local is_trigger = (props.kind == "trigger_boss_or_goal") or (props.entity_id == 87) or (props.boss_id ~= nil)
        self.is_trigger = is_trigger

        if is_trigger then
            local u4 = props.u4 or 0
            local boss_num = I.band(u4, 0x1F)
            if props.from_map_entity and sa3.stage.game_mode == GAME_MODE_MP_MULTI_PACK and boss_num <= 3 then
                self:despawn(false)
                return
            end

            self.boss_num = boss_num
            self.boss_spawned = false
            self.boss_handle = nil
            self.unk2c = 0x300 + I.shl(I.lsr(u4, 5), 6)
            self.unk3c = 0
            sa3.objects.set_stage_field("unkbd", 0)

            local cam = sa3.camera
            self.orig_min_x = cam.min_x
            self.orig_min_y = cam.min_y
            self.orig_max_x = cam.max_x
            self.orig_max_y = cam.max_y

            local qwx = I.shl(self.world_x, 8)
            local qwy = I.shl(self.world_y, 8)
            local s0 = props.s0 or 0
            local s1 = props.s1 or 0
            local u2 = props.u2 or 0
            local u3 = props.u3 or 0
            self.q_min_x = qwx + I.shl(s0 * 8, 8)
            self.q_max_x = self.q_min_x + I.shl(u2 * 8, 8)
            self.q_min_y = qwy + I.shl(s1 * 8, 8)
            self.q_max_y = self.q_min_y + I.shl(u3 * 8, 8)

            init_trigger_cam_origin(self)
            expand_trigger_cam_for_viewport(self)
            self.phase = "trig_pan"
            return
        end

        -- IA 055: only spawn while gStageData.unk4 == 3 (active gameplay).
        if props.from_map_entity and sa3.objects.get_stage_field("unk4") ~= 3 then
            self:despawn(true)
            return
        end

        self.phase = "idle"
        local anim_id = cfg.anim or "goal_ring"
        spawn_goal_ring_sprites(self, anim_id, 23)
    end,

    on_update = function(self)
        if self.is_trigger then
            update_trigger_087(self)
        else
            update_goal_ring_055(self)
        end
    end,
}
