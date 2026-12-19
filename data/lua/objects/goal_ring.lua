-- Goal Ring (IA 055) & Boss/Goal Trigger (IA 087).
-- 1:1 GBA port of goal_ring.c, goal_ring_impl.c, and trigger_boss_and_goal_ring.c.

local I = sa3.int

local GAME_MODE_MP_STORY_COOP   = 5
local GAME_MODE_MP_MULTI_PACK   = 6
local PLAY_MODE_BOSS_TIME_TRIAL = 4
local STAGE_STATE_FINISHED      = 5

local MS_DEAD    = 0x00000100
local MS_TAG_SUMMONED = 0x01000000

local SPRITE_FLAG_PRIO_1               = 0x00001000
local FRAME_BIT_MASK_SKIP_PALETTE_LOAD = 0x00040000

local ACT_SLOT_BOSS = 7
local ZONE_INDEX_4  = 4
local ZONE_INDEX_5  = 5

-- kTriggerBossOrGoalConfigs[0..17]: boss id + post-defeat camera bounds (-1 = unchanged).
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
        frame_flags = I.bor(FRAME_BIT_MASK_SKIP_PALETTE_LOAD, SPRITE_FLAG_PRIO_1),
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
    self.anim_spd_raw = 16 -- SPRITE_PLAYBACK_RATE(1.0)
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
            local p1 = sa3.players.get(sa3.stage.player_index)
            local p2 = p1 and p1.partner
            if p1 then p1:set_state("goal_pose") end
            if p2 then p2:set_state("goal_pose") end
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

    -- GoalRing_RenderOrDespawn: cull check and sprite update/display BEFORE collision check (matches GBA).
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

    local p1 = sa3.players.get(sa3.stage.player_index)
    if not p1 then
        return
    end
    local p2 = p1.partner
    local mode = sa3.stage.game_mode
    local stage_state = sa3.objects.get_stage_field("stage_state")
    local cfg = self.config or {}
    local cue = (mode == GAME_MODE_MP_MULTI_PACK) and (cfg.sound_vs or "se.vs.goal") or (cfg.sound or "se.goal_ring")

    if mode == GAME_MODE_MP_STORY_COOP then
        local hit1 = (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        local hit2 = p2 and (not p2.dead) and self.sprite and self.sprite:collide_player(p2, 0, 0, wx, wy)
        if hit1 or hit2 or (stage_state == 5) then
            sa3.objects.player_play_song(p1, cue)
            p1:set_state("goal_walk_to_center")
            sa3.objects.set_stage_field("stage_state", 5)
            start_goal_rise(self, false)
        end
    else
        local blocked = I.band(p1.move_state, I.bor(MS_TAG_SUMMONED, MS_DEAD)) ~= 0
        local hit1 = (not blocked) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        if hit1 or (stage_state == 5) then
            local already_clear = (stage_state == 5)
            sa3.objects.player_play_song(p1, cue)
            p1:set_state("goal_walk_to_center")

            if mode <= GAME_MODE_MP_STORY_COOP then
                if p2 and p2.role == 2 then
                    p2:set_state("goal_walk_to_center")
                end
            end

            sa3.objects.set_stage_field("stage_state", 5)

            if (mode == GAME_MODE_MP_MULTI_PACK) and (not already_clear) then
                local r3 = 0x55
                r3 = r3 - I.shl(1, p1.index * 2)
                r3 = r3 - I.shl(1, p1.partner_index * 2)
                sa3.objects.set_stage_field("vs_outcomes", I.band(r3, 0xFF))
                sa3.objects.mp_notify_task90()
            end

            start_goal_rise(self, false)
        end
    end
end

-- ---- IA 087: Boss & Boss-Act Goal Ring Trigger (trigger_boss_and_goal_ring.c + goal_ring_impl.c) ----

local function init_trigger_cam_origin(self)
    local cam = sa3.camera
    self.q_cam_x = I.shl(cam.x, 8)
    self.q_view_y = I.shl(cam.y, 8)
    self.q_left_limit_x = nil
    if (sa3.stage.act == ACT_SLOT_BOSS) and (sa3.stage.zone == ZONE_INDEX_4) then
        if self.world_x < 1600 then
            self.q_limit_top = I.shl(1340, 8)
        else
            self.q_limit_top = I.shl(1304, 8)
        end
    end
end

local function resolve_trigger_target_cam(min_x_i, max_x_i, min_y_i, max_y_i, view_w, view_h, level_max_x, level_max_y)
    local eff_max_x = (level_max_x > 0 and max_x_i > level_max_x) and level_max_x or max_x_i
    local eff_max_y = (level_max_y > 0 and max_y_i > level_max_y) and level_max_y or max_y_i
    local cam_lo_x, cam_hi_x
    if (eff_max_x - min_x_i) >= view_w then
        cam_lo_x = min_x_i
        cam_hi_x = eff_max_x - view_w
    else
        local cx = (min_x_i + eff_max_x - view_w) // 2
        if level_max_x > 0 then
            local lvl_hi_x = math.max(0, level_max_x - view_w)
            if cx > lvl_hi_x then cx = lvl_hi_x end
        end
        if cx < 0 then cx = 0 end
        cam_lo_x = cx
        cam_hi_x = cx
    end

    local cam_lo_y, cam_hi_y
    if (eff_max_y - min_y_i) >= view_h then
        cam_lo_y = min_y_i
        cam_hi_y = eff_max_y - view_h
    else
        local cy = eff_max_y - view_h
        if level_max_y > 0 then
            local lvl_hi_y = math.max(0, level_max_y - view_h)
            if cy > lvl_hi_y then cy = lvl_hi_y end
        end
        if cy < 0 then cy = 0 end
        cam_lo_y = cy
        cam_hi_y = cy
    end

    return cam_lo_x, cam_hi_x, cam_lo_y, cam_hi_y
end

-- When the arena is narrower than the view, the camera reaches its spot long before its left edge could reach
-- the arena's left side, and snapping the left limit there would teleport any player still outside the arena
-- (the engine keeps players 12 px inside it). On the GBA the left limit is the panning camera's left edge
-- (trigger_boss_and_goal_ring.c:270-275), so it closes in at the pan speed and pushes players along instead.
-- Move the limit the same way, from the camera's left edge to the arena's. The camera centres itself between the
-- two limits, so the right limit mirrors the left one around the camera to keep it exactly where the pan left it;
-- but never inside the arena's own right edge, or it would push players back out. That floor only ever applies
-- when the camera is held at the level's end, where moving the centre point cannot move it anyway.
-- Returns true once the left limit has reached the arena.
local function sweep_left_limit_into_arena(self, cam, arena_min_x, arena_max_x, cam_x, view_w)
    local q_arena_min_x = I.shl(arena_min_x, 8)
    local q_limit = self.q_left_limit_x or I.shl(cam_x, 8)
    if q_limit < q_arena_min_x then
        q_limit = math.min(q_limit + self.q_cam_pan_speed, q_arena_min_x)
    end
    self.q_left_limit_x = q_limit
    local limit_x = I.asr(q_limit, 8)
    cam.min_x = limit_x
    cam.max_x = math.max(2 * cam_x + view_w - limit_x, arena_max_x)
    return q_limit >= q_arena_min_x
end

-- A boss reports its fight over by setting its trigger phase to 0 (GBA: *bossPhase = 0), which is what the GBA
-- trigger waits for before opening the stage (TriggerBossOrGoal_TaskArenaLocked). It may stay alive after that,
-- e.g. to keep parts of its arena on screen, without holding up the stage.
local function boss_fight_over(boss)
    return boss.trigger_phase == 0
end

local function any_boss_fight_in_progress()
    if not (sa3.bosses and sa3.bosses.active) then
        return false
    end
    for _, boss in ipairs(sa3.bosses.active()) do
        if not boss_fight_over(boss) then
            return true
        end
    end
    return false
end

local function can_activate_widescreen_trigger(self)
    if any_boss_fight_in_progress() then
        return false
    end
    local cam = sa3.camera
    local min_x_i = I.asr(self.q_min_x, 8)
    local max_x_i = I.asr(self.q_max_x, 8)
    local min_y_i = I.asr(self.q_limit_top, 8)
    local max_y_i = I.asr(self.q_max_y, 8)
    if min_x_i >= cam.max_x or max_x_i <= cam.min_x
        or min_y_i >= cam.max_y or max_y_i <= cam.min_y then
        return false
    end
    local p = sa3.players.get(sa3.stage.player_index)
    if not p then
        return false
    end
    return p.x_q >= self.q_min_x - 0x8000 and p.x_q <= self.q_max_x + 0x8000
        and p.y_q >= self.q_limit_top - 0x8000 and p.y_q <= self.q_max_y + 0x8000
end

local function begin_trigger_pan(self)
    local cam = sa3.camera
    self.frames_active = 0
    sa3.objects.set_stage_field("arena_recheck_pending", 0)
    self.orig_min_x = cam.min_x
    self.orig_min_y = cam.min_y
    self.orig_max_x = cam.max_x
    self.orig_max_y = cam.max_y
    init_trigger_cam_origin(self)
    self.phase = "trig_pan"
end

local function update_goal_impl(self)
    local wx, wy = self.world_x, self.world_y

    if self.phase == "impl_rising" then
        local t = self.rise_timer
        self.rise_timer = t + 1
        local vw = (sa3.camera and sa3.camera.view_width) or 240
        local ready_to_finish = (t >= 120)
        if ready_to_finish and vw > 240 and sa3.stage.game_mode ~= PLAY_MODE_BOSS_TIME_TRIAL then
            local p1 = sa3.players.get(sa3.stage.player_index)
            if p1 and not p1.dead and (p1.screen_x or 0) <= vw + 16 and t < 300 then
                ready_to_finish = false
            end
        end
        if ready_to_finish then
            if sa3.stage.game_mode == PLAY_MODE_BOSS_TIME_TRIAL then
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

    if self.impl_phase == "coop_wait" then
        if self.phase == "trig_active" and sa3.objects.mp_coop_goal_check() then
            self.impl_phase = "coop_ready"
        end
        return
    elseif self.impl_phase == "coop_ready" then
        if sa3.objects.mp_coop_goal_ready() then
            self.impl_timer = 0
            self.impl_phase = "coop_delay"
        end
        return
    elseif self.impl_phase == "coop_delay" then
        self.impl_timer = (self.impl_timer or 0) + 1
        if self.impl_timer > 8 then
            self.impl_phase = "idle"
        end
        return
    end

    local p1 = sa3.players.get(sa3.stage.player_index)
    local p2 = p1 and p1.partner
    if not p1 then
        return
    end
    local mode = sa3.stage.game_mode
    local cue = (self.config and self.config.sound) or "se.goal_ring"

    if mode == GAME_MODE_MP_STORY_COOP then
        local hit1 = (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy)
        local hit2 = p2 and (not p2.dead) and self.sprite and self.sprite:collide_player(p2, 0, 0, wx, wy)
        if hit1 or hit2 or (sa3.objects.get_stage_field("stage_state") == STAGE_STATE_FINISHED) then
            sa3.objects.player_play_song(p1, cue)
            sa3.objects.player_reset_move_fx(p1)
            sa3.objects.set_stage_field("stage_state", 5)
            p1:set_state("goal_run_off_right")
            if p2 then p2:set_state("goal_run_off_right") end
            if ((sa3.camera and sa3.camera.view_width) or 240) > 240 then
                sa3.camera.lock_flags = I.bor(sa3.camera.lock_flags or 0, 1)
            end
            start_goal_rise(self, true)
        end
    else
        if (not p1.dead) and self.sprite and self.sprite:collide_player(p1, 0, 0, wx, wy) then
            sa3.objects.player_play_song(p1, cue)
            sa3.objects.player_reset_move_fx(p1)
            sa3.objects.set_stage_field("stage_state", 5)
            if mode ~= PLAY_MODE_BOSS_TIME_TRIAL then
                p1:set_state("goal_run_off_right")
                if p2 then p2:set_state("goal_run_off_right") end
                if ((sa3.camera and sa3.camera.view_width) or 240) > 240 then
                    sa3.camera.lock_flags = I.bor(sa3.camera.lock_flags or 0, 1)
                end
            else
                p1:set_state("goal_walk_to_center")
            end
            start_goal_rise(self, true)
        end
    end
end

local function check_trigger_abort_bd(self)
    if sa3.objects.get_stage_field("arena_recheck_pending") == 0 then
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
        sa3.objects.set_stage_field("arena_recheck_pending", 0)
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

-- After the fight the GBA leaves limitLeft at the arena's left edge (TriggerBossOrGoal_TaskUnlockArena), so the
-- players can never walk back past it (limitLeft + 12, player.c:11244). A view wider than the arena already shows
-- ground left of that edge; keeping the camera's limit there when the right side opens would make the camera jump
-- right. So the camera's left limit starts where the camera is and follows it right until it reaches the arena's
-- edge, and until then the players alone keep the arena's edge as their bound.
local function hold_players_at_arena_left(self)
    local cam = sa3.camera
    local arena_left = self.held_left_x
    cam.min_x = math.max(cam.min_x, math.min(cam.x, arena_left))
    if cam.min_x >= arena_left then
        cam.player_min_x = nil
        self:despawn(false)
    end
end

local function apply_post_defeat_bounds(self)
    local tc = TRIGGER_BOSS_TABLE[self.boss_num]
    if tc then
        local cam = sa3.camera
        if tc.min_x ~= -1 then
            cam.min_x = tc.min_x
        elseif tc.max_x ~= -1 and cam.x < cam.min_x then
            self.held_left_x = cam.min_x
            cam.player_min_x = cam.min_x
            cam.min_x = cam.x
        end
        if tc.min_y ~= -1 then
            cam.min_y = tc.min_y
        elseif tc.max_y ~= -1 and cam.y < cam.min_y then
            cam.min_y = cam.y
        end
        if tc.max_x ~= -1 then cam.max_x = tc.max_x end
        if tc.max_y ~= -1 then cam.max_y = tc.max_y end
    end
    if self.held_left_x then
        self.phase = "post_defeat_hold"
        return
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

    if self.phase == "trig_wait" then
        local cam = sa3.camera
        if self.world_x < cam.x - 128 or self.world_x > cam.x + cam.view_width + 128
            or self.world_y < cam.y - 128 or self.world_y > cam.y + cam.view_height + 128 then
            self:despawn(true)
            return
        end
        if can_activate_widescreen_trigger(self) then
            begin_trigger_pan(self)
        end
        return
    end

    if self.phase == "trig_reenter_wait" then
        local p = sa3.players.get(sa3.stage.player_index)
        if p and p.x_q >= self.q_min_x - 0x8000 and p.x_q <= self.q_max_x + 0x8000
            and p.y_q >= self.q_limit_top - 0x8000 and p.y_q <= self.q_max_y + 0x8000 then
            self.frames_active = 0
            init_trigger_cam_origin(self)
            self.phase = "trig_pan"
        end
        return
    end

    if self.phase == "post_defeat_hold" then
        hold_players_at_arena_left(self)
        return
    end

    if self.phase == "trig_active" then
        if self.boss_spawned and sa3.bosses and sa3.bosses.count
            and (sa3.bosses.count() == 0 or (self.boss_handle and boss_fight_over(self.boss_handle))) then
            apply_post_defeat_bounds(self)
            return
        end
        check_trigger_abort_bd(self)
        return
    end

    -- trig_pan (TriggerBossOrGoal_TaskSpawnBossAndPan)
    self.frames_active = self.frames_active + 1
    local tc = TRIGGER_BOSS_TABLE[self.boss_num]
    if (not self.boss_spawned) and tc and tc.boss and self.frames_active > 4 then
        if tc.boss == "goal_impl" then
            if self.impl_phase == nil then
                local anim_id = (self.config and self.config.anim) or "goal_ring"
                spawn_goal_ring_sprites(self, anim_id, 24)
                if sa3.stage.game_mode == GAME_MODE_MP_STORY_COOP then
                    self.impl_phase = "coop_wait"
                else
                    self.impl_phase = "idle"
                end
            end
        elseif sa3.bosses and sa3.bosses.spawn then
            local boss_name = self.boss_id or tc.boss
            local sx, sy = resolve_boss_spawn_pos(boss_name, self.world_x, self.world_y)
            -- Exact GBA trigger_boss_and_goal_ring.c:168,231: trig->arenaState = 1 while panning.
            self.boss_handle = sa3.bosses.spawn(boss_name, sx, sy, 1)
            if self.boss_handle then
                self.boss_spawned = true
            end
        end
    end

    local cam = sa3.camera
    local vw = cam.view_width
    local vh = cam.view_height
    local q_vw = I.shl(vw, 8)
    local q_vh = I.shl(vh, 8)
    local min_x_i = I.asr(self.q_min_x, 8)
    local max_x_i = I.asr(self.q_max_x, 8)
    local min_y_i = I.asr(self.q_limit_top, 8)
    local max_y_i = I.asr(self.q_max_y, 8)
    local is_single_pak = (sa3.stage.game_mode == 7)
    local level_max_x = (not is_single_pak) and (cam.max_level_x or 0) or 0
    local level_max_y = (not is_single_pak) and (cam.max_level_y or 0) or 0
    local eff_max_x = (level_max_x > 0 and max_x_i > level_max_x) and level_max_x or max_x_i
    local eff_max_y = (level_max_y > 0 and max_y_i > level_max_y) and level_max_y or max_y_i
    local cam_lo_x, cam_hi_x, cam_lo_y, cam_hi_y =
        resolve_trigger_target_cam(min_x_i, max_x_i, min_y_i, max_y_i, vw, vh, level_max_x, level_max_y)

    local narrow_x = (eff_max_x - min_x_i) < vw
    if narrow_x then
        local q_target_x = I.shl(cam_lo_x, 8)
        if self.q_cam_x < q_target_x then
            self.q_cam_x = self.q_cam_x + self.q_cam_pan_speed
            if self.q_cam_x > q_target_x then self.q_cam_x = q_target_x end
        elseif self.q_cam_x > q_target_x then
            self.q_cam_x = self.q_cam_x - self.q_cam_pan_speed
            if self.q_cam_x < q_target_x then self.q_cam_x = q_target_x end
        end
    else
        if self.q_cam_x < self.q_min_x then
            self.q_cam_x = self.q_cam_x + self.q_cam_pan_speed
            if self.q_cam_x > self.q_min_x then self.q_cam_x = self.q_min_x end
        elseif self.q_cam_x + q_vw > self.q_max_x then
            local target_x = math.max(self.q_min_x, self.q_max_x - q_vw)
            if self.q_cam_x > target_x then
                self.q_cam_x = self.q_cam_x - self.q_cam_pan_speed
                if self.q_cam_x < target_x then self.q_cam_x = target_x end
            end
        end
    end

    local step_y = I.asr(self.q_cam_pan_speed, 1)
    local short_y = (eff_max_y - min_y_i) < vh
    if short_y then
        local q_target_y = I.shl(cam_lo_y, 8)
        if self.q_view_y < q_target_y then
            self.q_view_y = self.q_view_y + step_y
            if self.q_view_y > q_target_y then self.q_view_y = q_target_y end
        elseif self.q_view_y > q_target_y then
            self.q_view_y = self.q_view_y - step_y
            if self.q_view_y < q_target_y then self.q_view_y = q_target_y end
        end
    else
        if self.q_view_y < self.q_limit_top then
            self.q_view_y = self.q_view_y + step_y
            if self.q_view_y > self.q_limit_top then self.q_view_y = self.q_limit_top end
        elseif self.q_view_y + q_vh > self.q_max_y then
            local target_y = math.max(self.q_limit_top, self.q_max_y - q_vh)
            if self.q_view_y > target_y then
                self.q_view_y = self.q_view_y - step_y
                if self.q_view_y < target_y then self.q_view_y = target_y end
            end
        end
    end

    if narrow_x then
        local cur_x_i = I.asr(self.q_cam_x, 8)
        cam.min_x = math.min(min_x_i, cur_x_i)
        cam.max_x = math.max(max_x_i, cur_x_i + vw)
    else
        cam.min_x = I.asr(self.q_min_x >= self.q_cam_x and self.q_cam_x or self.q_min_x, 8)
        cam.max_x = (self.q_max_x <= self.q_cam_x + q_vw) and (I.asr(self.q_cam_x, 8) + vw) or max_x_i
    end
    if short_y then
        local cur_y_i = I.asr(self.q_view_y, 8)
        cam.min_y = math.min(min_y_i, cur_y_i)
        cam.max_y = math.max(max_y_i, cur_y_i + vh)
    else
        cam.min_y = I.asr(self.q_limit_top >= self.q_view_y and self.q_view_y or self.q_limit_top, 8)
        cam.max_y = (self.q_max_y <= self.q_view_y + q_vh) and (I.asr(self.q_view_y, 8) + vh) or max_y_i
    end

    local x_pan_done = (not narrow_x) or (self.q_cam_x == I.shl(cam_lo_x, 8))
    if narrow_x and x_pan_done then
        x_pan_done = sweep_left_limit_into_arena(self, cam, min_x_i, max_x_i, cam_lo_x, vw)
    end
    local y_pan_done = (not short_y) or (self.q_view_y == I.shl(cam_lo_y, 8))
    local x_ready = x_pan_done and ((cam.x >= cam_lo_x and cam.x <= cam_hi_x)
        or (level_max_x > 0 and vw > level_max_x and cam.x == 0 and self.q_cam_x <= self.q_min_x))
    local y_ready = y_pan_done and ((cam.y >= cam_lo_y and cam.y <= cam_hi_y)
        or (level_max_y > 0 and vh > level_max_y and cam.y == 0))

    if x_ready and y_ready and self.frames_active > 4 then
        cam.min_x = min_x_i
        cam.max_x = max_x_i
        cam.min_y = min_y_i
        cam.max_y = max_y_i
        -- Exact GBA trigger_boss_and_goal_ring.c:333: trig->arenaState = 2 on pan completion.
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
    priority = 0x0FFF,

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.boss_id = props.boss_id

        local is_trigger = (props.kind == "trigger_boss_or_goal") or (props.index == 87) or (props.boss_id ~= nil)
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
            self.q_cam_pan_speed = 0x300 + I.shl(I.lsr(u4, 5), 6)
            self.frames_active = 0

            local cam = sa3.camera
            local qwx = I.shl(self.world_x, 8)
            local qwy = I.shl(self.world_y, 8)
            local s0 = props.s0 or 0
            local s1 = props.s1 or 0
            local u2 = props.u2 or 0
            local u3 = props.u3 or 0
            self.q_min_x = qwx + I.shl(s0 * 8, 8)
            self.q_max_x = self.q_min_x + I.shl(u2 * 8, 8)
            self.q_limit_top = qwy + I.shl(s1 * 8, 8)
            self.q_max_y = self.q_limit_top + I.shl(u3 * 8, 8)
            if (sa3.stage.act == ACT_SLOT_BOSS) and (sa3.stage.zone == ZONE_INDEX_4) then
                if self.world_x < 1600 then
                    self.q_limit_top = I.shl(1340, 8)
                else
                    self.q_limit_top = I.shl(1304, 8)
                end
            end

            if props.from_map_entity and (cam.view_width > 240 or cam.view_height > 160)
                and not can_activate_widescreen_trigger(self) then
                self.phase = "trig_wait"
                return
            end

            begin_trigger_pan(self)
            return
        end

        -- IA 055: only spawn while gStageData.stageState == 3 (active gameplay).
        if props.from_map_entity and sa3.objects.get_stage_field("stage_state") ~= 3 then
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
