-- Zone 3 Boss: Egg Foot / Egg Totem (Ocean Base) — 1:1 GBA C-to-Lua port
-- Ported from src/game/sa3/bosses/boss_3.c.

local escape = require("bosses/eggman_escape")

local I = sa3.int
local q = I.q
local to_i = I.i
local asr = I.asr
local band = I.band
local bor = I.bor
local gsin = I.sin
local gcos = I.cos
local rand32 = I.rand32

local TWO_PI = math.pi * 2.0
local INVULN_FRAMES = 122 -- 0x7A in boss_3.c

local LEG_EXT_MIN_Q = 0x4800 -- 72px
local LEG_EXT_MAX_Q = 0x8000 -- 128px
local LEG_OFFSET_X = 37

-- kBoss3WalkSpeedByLives[lives] (Q24.8 pixels/frame)
local SPEED_BY_HP_Q = {
    [1] = 0x0300,
    [2] = 0x0200,
    [3] = 0x0180,
    [4] = 0x0180,
    [5] = 0x0100,
    [6] = 0x0100,
    [7] = 0x0100,
    [8] = 0x0100,
}

-- kBoss3DefeatBounceSpeeds (defeat bounce velocities)
local DEFEAT_BOUNCE_VY_Q = { -q(8), -q(6), -q(4), -q(3) }

local LEG_PART_NAMES = {
    "disc_l", "disc_r",
    "ankle_l", "ankle_r",
    "foot_l", "foot_r",
    "screw_l_1", "screw_l_2", "screw_l_3", "screw_l_4",
    "screw_r_1", "screw_r_2", "screw_r_3", "screw_r_4",
}

-- Exact hitboxes from vanilla/sprites/boss_3_cockpit.lua & boss_3_foot.lua & boss_3_proj.lua
local COCKPIT_HURTBOX = { -14, -3, 14, 31 }
local FOOT_BOXES_VAR0 = {
    { -36, -6, 14, 9 },   -- frame 0 (ticks 0..3)
    { -21, -5, 4, 30 },   -- frame 1 (ticks 4..7)
    { -6, -14, 9, 36 },   -- frame 2 (ticks 8..11)
    { -5, -4, 30, 21 },   -- frame 3 (ticks 12..15)
    { -14, -9, 36, 6 },   -- frame 4 (ticks 16+)
}
local FOOT_BOXES_VAR1 = {
    { -14, -9, 36, 6 },   -- frame 0 (ticks 0..3)
    { -5, -4, 30, 21 },   -- frame 1 (ticks 4..7)
    { -6, -14, 9, 36 },   -- frame 2 (ticks 8..11)
    { -21, -5, 4, 30 },   -- frame 3 (ticks 12..15)
    { -36, -6, 14, 9 },   -- frame 4 (ticks 16+)
}
local PROJ_TOP_BY_FRAME = { -18, -28, -35, -38, -37, -34, -30, -26, -22, -18 }

local function boxes_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax1 <= bx2 and ax2 >= bx1 and ay1 <= by2 and ay2 >= by1
end

local function get_players_list()
    if sa3 and sa3.players and sa3.players.list then
        return sa3.players.list(true) or {}
    end
    return {}
end

local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_timer or 0) > 0
    local show_a = true
    if active and step_flash then
        if (self.flash_qdelay or 0) > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        show_a = self.flash_phase
    elseif active then
        show_a = self.flash_phase
    end

    local want_state = active and (show_a and "a" or "b") or "off"
    if self.flash_applied == want_state then
        return
    end
    self.flash_applied = want_state

    local body_col = active and (show_a and "palette_boss_3_a" or "palette_boss_3_a_2") or nil
    local cockpit = self:get_part("cockpit")
    if cockpit then
        cockpit:set_colors(body_col)
    end
    for i = 1, #LEG_PART_NAMES do
        local lp = self:get_part(LEG_PART_NAMES[i])
        if lp then
            lp:set_colors(body_col)
        end
    end
    local eggman = self:get_part("eggman")
    if eggman then
        eggman:set_colors(active and (show_a and "palette_boss_2_b" or "boss_3_eggman") or nil)
    end
end

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function spawn_explosion(self, wx, wy, life)
    self:spawn_projectile({
        x = wx,
        y = wy,
        vx = 0,
        vy = 0,
        anim = "explosion_1273",
        damage = false,
        radius = 0,
        life = life or 30,
    })
end

local function set_eggman_variant(self, v)
    local eggman = self:get_part("eggman")
    if eggman then
        eggman:set_anim("boss_3_eggman", v)
    end
end

local function sync_foot_hitboxes(self)
    local tbl = (self.foot_variant == 0) and FOOT_BOXES_VAR0 or FOOT_BOXES_VAR1
    local frame = math.floor(self.foot_anim_tick / 4) + 1
    if frame > 5 then frame = 5 end
    local box = tbl[frame]
    local fl = self:get_part("foot_l")
    local fr = self:get_part("foot_r")
    if fl then
        fl:set_box("attack", { x1 = box[1], y1 = box[2], x2 = box[3], y2 = box[4] })
    end
    if fr then
        -- foot_r has flip_h = true
        fr:set_box("attack", { x1 = -box[3], y1 = box[2], x2 = -box[1], y2 = box[4] })
    end
end

local function set_feet_variant(self, v)
    if self.foot_variant ~= v then
        self.foot_variant = v
        self.foot_anim_tick = 0
        local fl = self:get_part("foot_l")
        local fr = self:get_part("foot_r")
        if fl then fl:set_anim("boss_3_foot", v) end
        if fr then fr:set_anim("boss_3_foot", v) end
    end
    sync_foot_hitboxes(self)
end

local function update_all_parts(self)
    self.x = to_i(self.q_x)
    self.y = to_i(self.q_y)

    if not self.parts_detached then
        self.foot_anim_tick = math.min(20, (self.foot_anim_tick or 0) + 1)
        sync_foot_hitboxes(self)

        local disc_y = 8
        local ext_i = to_i(self.q_leg_ext)
        local ankle_y = disc_y + ext_i

        local dl = self:get_part("disc_l")
        local dr = self:get_part("disc_r")
        local al = self:get_part("ankle_l")
        local ar = self:get_part("ankle_r")
        local fl = self:get_part("foot_l")
        local fr = self:get_part("foot_r")

        if dl then dl:set_offset(-LEG_OFFSET_X, disc_y) end
        if dr then dr:set_offset(LEG_OFFSET_X, disc_y) end
        if al then al:set_offset(-LEG_OFFSET_X, ankle_y) end
        if ar then ar:set_offset(LEG_OFFSET_X, ankle_y) end
        if fl then fl:set_offset(-LEG_OFFSET_X, ankle_y) end
        if fr then fr:set_offset(LEG_OFFSET_X, ankle_y) end

        -- 4 telescoping screws per leg (matching Boss3_LayoutParts)
        local y_incr = math.floor((self.q_leg_ext - q(28)) / 4) + 1
        local sy_q = q(disc_y + 12)
        for i = 1, 4 do
            local sy_i = to_i(sy_q)
            local sl = self:get_part("screw_l_" .. i)
            local sr = self:get_part("screw_r_" .. i)
            if sl then sl:set_offset(-LEG_OFFSET_X, sy_i) end
            if sr then sr:set_offset(LEG_OFFSET_X, sy_i) end
            sy_q = sy_q + y_incr
        end
    else
        -- Defeat debris: all 14 leg parts fly outward and fall with gravity (boss_3.c:783-793)
        self.q_debris_vy = self.q_debris_vy + 0x20
        for i = 1, #self.debris do
            local d = self.debris[i]
            d.q_x = d.q_x + d.q_vx
            d.q_y = d.q_y + self.q_debris_vy
            local p = self:get_part(d.name)
            if p then
                p:set_pos(to_i(d.q_x), to_i(d.q_y))
            end
        end
    end
end

local function detach_leg_parts(self)
    self.parts_detached = true
    self.debris = {}
    self.q_debris_vy = -0x400
    -- Match Boss3_UpdateDefeatSequence part order (part_index = 2..15: disc_l/r, ankle_l/r, foot_l/r, screw_l_1..4, screw_r_1..4)
    local c_order = {
        "disc_l", "disc_r",
        "ankle_l", "ankle_r",
        "foot_l", "foot_r",
        "screw_l_1", "screw_l_2", "screw_l_3", "screw_l_4",
        "screw_r_1", "screw_r_2", "screw_r_3", "screw_r_4",
    }
    local offset_step = 0x80
    for idx = 1, #c_order do
        local part_index = idx + 1 -- 2..15
        local name = c_order[idx]
        local p = self:get_part(name)
        local px = p and p.x or self.x
        local py = p and p.y or self.y
        local q_vx
        if band(part_index, 1) ~= 0 then
            q_vx = offset_step
            offset_step = offset_step + 0x80
        else
            q_vx = -offset_step
        end
        self.debris[idx] = { name = name, q_x = q(px), q_y = q(py), q_vx = q_vx }
        if p then
            p:set_box("attack", nil)
        end
    end
    local cockpit = self:get_part("cockpit")
    if cockpit then
        cockpit:set_box("attack", nil)
    end
end

-- Exact Player_ReboundFromEnemyHit(PlayerActor *p) in Zone 3 (player.c:580-585: qSpeedAirX = 0, qSpeedAirY = 0!)
local function bounce_player_zone3(p)
    if not p then
        return
    end
    p.move_state = bor(p.move_state or 0, 0x4000)
    if p.in_air then
        p.speed_x_q = 0
        p.speed_y_q = 0 -- Zone 3 special case in Player_ReboundFromEnemyHit!
        p.move_state = bor(band(p.move_state, 0xDDFFFFBF), 0x00000006)
        p:set_anim("spin_jump_a")
        p:set_state("shared.airborne_update")
    end
end

-- Exact Boss3_CollidePlayer(Boss3Walker *boss, u8 playerIndex) (boss_3.c:466-537)
local function check_combat_collision(self, players)
    local cx = to_i(self.q_x)
    local cy = to_i(self.q_y)
    local hx1 = cx + COCKPIT_HURTBOX[1]
    local hy1 = cy + COCKPIT_HURTBOX[2]
    local hx2 = cx + COCKPIT_HURTBOX[3]
    local hy2 = cy + COCKPIT_HURTBOX[4]

    local hit = false
    local hit_player = nil

    if (self.contact_disabled or 0) == 0 then
        self:register_homing_target(cx, cy)

        if (self.hurt_timer or 0) == 0 and (self.hp or 0) > 0 then
            local _, via_cheese = self:check_attack_overlap(hx1, hy1, hx2, hy2)
            if via_cheese then
                hit = true
            end
        end
    end

    for pi = 1, #players do
        local p = players[pi]
        if p and p.interactive and not p.dead then
            if (self.contact_disabled or 0) == 0 then
                local ax1, ay1, ax2, ay2 = p:box("attack")
                if ax1 ~= nil and boxes_overlap(ax1, ay1, ax2, ay2, hx1, hy1, hx2, hy2) then
                    -- Player_GetSpriteHitboxContact top-hit check (boss_3.c:498-505)
                    local px = to_i(p.x_q)
                    local py = to_i(p.y_q)
                    local mid_x = cx
                    local mid_y = cy + math.floor((COCKPIT_HURTBOX[2] + COCKPIT_HURTBOX[4]) / 2) -- cy + 14
                    local dx_pen = (mid_x <= px) and (hx2 - ax1) or (hx1 - ax2)
                    if mid_y <= py then
                        local dy_pen = hy2 - ay1
                        if math.abs(dx_pen) >= math.abs(dy_pen + 2) then
                            local new_y = math.min(q(self.origin_y - 7), p.y_q + q(4 + dy_pen))
                            p.y_q = new_y
                            p.speed_y_q = 0
                        end
                    end
                    if (self.hurt_timer or 0) == 0 then
                        bounce_player_zone3(p)
                    end
                    hit = true
                    hit_player = hit_player or p
                end
            else
                local bx1, by1, bx2, by2 = p:box("hurtbox")
                if bx1 ~= nil and boxes_overlap(bx1, by1, bx2, by2, hx1, hy1, hx2, hy2) then
                    self:hurt_player(p)
                end
            end

            -- Shockwave projectile hitboxes (boss_3.c:514-525)
            local bx1, by1, bx2, by2 = p:box("hurtbox")
            if bx1 ~= nil and self.shock_projs then
                for k = 1, #self.shock_projs do
                    local sp = self.shock_projs[k]
                    local frame = math.floor(sp.age / 2) + 1
                    local top = PROJ_TOP_BY_FRAME[frame] or -18
                    if boxes_overlap(bx1, by1, bx2, by2, sp.x - 4, sp.y + top, sp.x + 3, sp.y) then
                        if self:hurt_player(p) then
                            break
                        end
                    end
                end
            end
        end
    end

    if hit and (self.hurt_timer or 0) == 0 and (self.hp or 0) > 0 then
        self:damage(1, hit_player, "cockpit")
    end

    -- All 15 part attack boxes ([0], [2..15]) resolved by C Pass 3
    self:check_player_hits()
end

local function start_ground_shockwaves(self)
    self.wave_active = true
    self.wave_lx_q = self.q_x - q(LEG_OFFSET_X)
    self.wave_rx_q = self.q_x + q(LEG_OFFSET_X)
    self.wave_l_alive = true
    self.wave_r_alive = true
    self.wave_step_timer = 4
    self:play_sound("se.boss_3.charge")
end

local function tick_ground_shockwaves(self)
    -- Age existing shockwave hitboxes
    if self.shock_projs then
        local keep = {}
        for i = 1, #self.shock_projs do
            local sp = self.shock_projs[i]
            sp.age = sp.age + 1
            if sp.age < 20 then
                keep[#keep + 1] = sp
            end
        end
        self.shock_projs = keep
    end

    if not self.wave_active then
        return
    end
    if self.wave_l_alive then
        self.wave_lx_q = self.wave_lx_q - q(3)
        if to_i(self.wave_lx_q) <= self.arena_min_x then
            self.wave_l_alive = false
        end
    end
    if self.wave_r_alive then
        self.wave_rx_q = self.wave_rx_q + q(3)
        if to_i(self.wave_rx_q) >= self.arena_max_x then
            self.wave_r_alive = false
        end
    end

    self.wave_step_timer = self.wave_step_timer - 1
    if self.wave_step_timer <= 0 then
        self.wave_step_timer = 4
        local proj_y = self.origin_y + 8 -- 192 (0xC0 in boss_3.c:429)
        if self.wave_l_alive then
            local wx = to_i(self.wave_lx_q)
            self:spawn_projectile({
                x = wx,
                y = proj_y,
                vx = 0,
                vy = 0,
                anim = "boss_3_proj",
                damage = false,
                radius = 0,
                life = 20,
            })
            self.shock_projs[#self.shock_projs + 1] = { x = wx, y = proj_y, age = 0 }
        end
        if self.wave_r_alive then
            local wx = to_i(self.wave_rx_q)
            self:spawn_projectile({
                x = wx,
                y = proj_y,
                vx = 0,
                vy = 0,
                anim = "boss_3_proj",
                damage = false,
                radius = 0,
                life = 20,
            })
            self.shock_projs[#self.shock_projs + 1] = { x = wx, y = proj_y, age = 0 }
        end
    end

    if not self.wave_l_alive and not self.wave_r_alive then
        self.wave_active = false
    end
end

local function tick_defeat(self)
    self.defeat_timer = (self.defeat_timer or 0) + 1
    local cockpit = self:get_part("cockpit")
    local eggman = self:get_part("eggman")

    local players = get_players_list()
    for i = 1, #players do
        if players[i] then
            players[i].input_locked = true
            players[i].ground_speed_q = 0
            players[i].speed_x_q = 0
        end
    end

    if self.defeat_stage == "wait" then
        if self.hurt_timer <= 0 then
            set_eggman_variant(self, 3) -- defeated face
            self.defeat_bounce_idx = 1
            self.q_vy = DEFEAT_BOUNCE_VY_Q[1]
            detach_leg_parts(self)
            self:play_sound("se.boss_explosion")
            self.defeat_stage = "bounce"
        end
    elseif self.defeat_stage == "bounce" then
        self.q_vy = math.min(q(8), self.q_vy + 0x20)
        self.q_y = self.q_y + self.q_vy
        update_all_parts(self)

        if (self.defeat_timer % 2) == 1 then
            local ang = band(rand32(), 0x3FF)
            local r = rand32() % 48
            local ox_q = asr(r * gcos(ang), 6)
            local oy_q = asr(r * gsin(ang), 6)
            escape.spawn_effect_particle(self, 7, to_i(self.q_x + ox_q), to_i(self.q_y + oy_q), 0x400, ang, 20, 0x80)
        end
        if (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end

        if (self.q_y + q(16)) >= self.q_floor_y then
            self.q_y = self.q_floor_y - q(16)
            self:screen_shake(0x800, 0x20, 0, -1, 0x91)
            self:play_sound("se.boss_3.laser")
            self.defeat_bounce_idx = self.defeat_bounce_idx + 1
            if self.defeat_bounce_idx > #DEFEAT_BOUNCE_VY_Q then
                self.defeat_delay = 180 -- 0xB4 in boss_3.c:830
                self.defeat_stage = "explode"
            else
                self.q_vy = DEFEAT_BOUNCE_VY_Q[self.defeat_bounce_idx]
            end
        end
    elseif self.defeat_stage == "explode" then
        self.defeat_delay = self.defeat_delay - 1
        if (self.defeat_delay % 2) == 1 then
            local ang = rand32() % 1024
            local r = rand32() % 80
            local ox_q = asr(r * gcos(ang), 6)
            local oy = asr(r * gsin(ang), 14)
            local cam_y = (sa3.camera and sa3.camera.y) or 0
            local vh = (sa3.camera and sa3.camera.view_height) or 160
            local center_y = (vh == 160) and (cam_y + 80) or (((sa3.camera and sa3.camera.max_y) or 216) - 80)
            escape.spawn_effect_particle(self, 7, to_i(self.q_x + ox_q), center_y + oy, 0x200, ang, 30, 0)
        end
        if (self.defeat_delay % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end
        if self.defeat_delay <= 0 then
            self.defeat_delay = 25
            self.defeat_stage = "blink"
        end
    elseif self.defeat_stage == "blink" then
        self.defeat_delay = self.defeat_delay - 1
        local vis = ((self.defeat_delay % 2) == 0)
        if cockpit then cockpit:set_visible(vis) end
        if eggman then eggman:set_visible(vis) end
        for i = 1, #LEG_PART_NAMES do
            local lp = self:get_part(LEG_PART_NAMES[i])
            if lp then lp:set_visible(vis) end
        end
        if self.defeat_delay <= 0 then
            local bx = to_i(self.q_x)
            local by = to_i(self.q_y)
            for i = 0, 7 do
                escape.spawn_effect_particle(self, 7, bx, by, 0x200, i * 128, 30, 0)
            end
            self:hide_all_parts()
            self:play_sound("se.boss_explosion")
            self.defeat_delay = 10
            self.defeat_stage = "post_blink_1"
        end
    elseif self.defeat_stage == "post_blink_1" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            local bx = to_i(self.q_x)
            local by = to_i(self.q_y)
            for i = 0, 7 do
                escape.spawn_effect_particle(self, 7, bx, by, 0x200, i * 128, 30, 0)
            end
            self.defeat_delay = 10
            self.defeat_stage = "post_blink_2"
        end
    elseif self.defeat_stage == "post_blink_2" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            -- Match GBA boss_3.c:262-266 (Boss3_TaskDefeatedRelease):
            -- gCameraState.limitBottom is locked to the boss trigger's bottom (216 = self.origin_y + 32),
            -- NOT kCameraMapLimits[ZONE_3_BOSS][1] (288)!
            local floor_cam_y = (sa3.camera and sa3.camera.max_y and sa3.camera.max_y > 0)
                and sa3.camera.max_y or (self.origin_y + 32)
            self.x = to_i(self.q_x)
            self.y = floor_cam_y - 50
            self.defeat_stage = "escape"
            escape.start_escape(self, {
                zone = 3,
                exact_c = true,
                use_world_exit = true,
                gemerl_ox = 0,
                gemerl_oy = 13, -- (gCameraState.limitBottom - 37) - (gCameraState.limitBottom - 50)
                unlock_add_x = 480,
            })
            return
        end
    elseif self.defeat_stage == "escape" then
        if escape.tick_escape(self) then
            self:destroy()
            return
        end
    end
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        self.origin_x = math.floor(self.x + 0.5)
        self.origin_y = math.floor(self.y + 0.5)

        -- Arena bounds matching zone_3_act_boss_fg/entities.tmj trigger (1416, 184):
        -- arena [1248..1608], floor ~181 (origin_y - 3), ceiling ~0 (floor_y - 181)
        self.q_patrol_min_x = q(self.origin_x - 104) -- 0x52000 = 1312
        self.q_patrol_max_x = q(self.origin_x + 128) -- 0x60800 = 1544
        self.arena_min_x = self.origin_x - 168
        self.arena_max_x = self.origin_x + 192
        self.floor_y = self.origin_y - 3
        self.q_floor_y = q(self.floor_y) -- 0xB500 at origin_y=184
        self.q_normal_land_y = self.q_floor_y - q(8) -- 0xAD00
        self.q_shock_land_y = self.q_floor_y - q(4) -- 0xB100
        self.q_ceiling_y = self.q_floor_y - q(181) -- 0

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        -- Start above ceiling like GBA (qX = worldX<<8, qY = -0xC800 = -200, qLegLength = 0x4800)
        self.q_x = q(self.origin_x)
        self.q_y = -0xC800
        self.y = -200.0
        self.q_vx = 0
        self.q_vy = 0
        self.q_leg_ext = LEG_EXT_MIN_Q
        self.q_leg_vel = 0x200
        self.patrol_dir = 0
        self.hurt_timer = 0
        self.contact_disabled = 0 -- Boss3Walker.stateBytes[4]: nonzero skips player contact checks
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.parts_detached = false
        self.debris = {}
        self.wave_active = false
        self.shock_projs = {}
        self.foot_variant = 1
        self.foot_anim_tick = 20

        self.state = "wait_trigger"
        self.delay = 1

        self:lock_arena(self.arena_min_x, self.arena_max_x)

        -- 16 articulated parts matching kBoss3PartDefs[0..15]
        -- [0] Cockpit (spiked top attack box; hurtbox checked manually via Boss3_CollidePlayer)
        self:add_part("cockpit", {
            anim = "boss_3_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 21,
            priority = 1,
            attack = { x1 = -26, y1 = -25, x2 = 26, y2 = -4 },
        })
        -- [1] Eggman inside cockpit
        self:add_part("eggman", {
            anim = "boss_3_eggman",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 20,
            priority = 1,
        })
        -- [2, 3] Left & right hip discs
        self:add_part("disc_l", {
            anim = "boss_3_disc",
            variant = 0,
            ox = -LEG_OFFSET_X,
            oy = 8,
            flip_h = false,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -9, y1 = -10, x2 = 8, y2 = 8 },
        })
        self:add_part("disc_r", {
            anim = "boss_3_disc",
            variant = 0,
            ox = LEG_OFFSET_X,
            oy = 8,
            flip_h = true,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -8, y1 = -10, x2 = 9, y2 = 8 },
        })
        -- [4, 5] Left & right ankles
        self:add_part("ankle_l", {
            anim = "boss_3_ankle",
            variant = 0,
            ox = -LEG_OFFSET_X,
            oy = 80,
            flip_h = false,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -8, y1 = -20, x2 = 8, y2 = 5 },
        })
        self:add_part("ankle_r", {
            anim = "boss_3_ankle",
            variant = 0,
            ox = LEG_OFFSET_X,
            oy = 80,
            flip_h = true,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -8, y1 = -20, x2 = 8, y2 = 5 },
        })
        -- [6, 7] Left & right feet (variant 1 = normal, 0 = shockwave charged)
        self:add_part("foot_l", {
            anim = "boss_3_foot",
            variant = 1,
            ox = -LEG_OFFSET_X,
            oy = 80,
            flip_h = false,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -36, y1 = -6, x2 = 14, y2 = 9 },
        })
        self:add_part("foot_r", {
            anim = "boss_3_foot",
            variant = 1,
            ox = LEG_OFFSET_X,
            oy = 80,
            flip_h = true,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -14, y1 = -6, x2 = 36, y2 = 9 },
        })
        -- [8..11] Left telescoping leg screws, [12..15] Right telescoping leg screws
        for i = 1, 4 do
            self:add_part("screw_l_" .. i, {
                anim = "boss_3_screw",
                variant = 0,
                ox = -LEG_OFFSET_X,
                oy = 20 + (i - 1) * 11,
                flip_h = false,
                oam_order = 20,
                priority = 1,
                attack = { x1 = -9, y1 = -8, x2 = 9, y2 = 7 },
            })
            self:add_part("screw_r_" .. i, {
                anim = "boss_3_screw",
                variant = 0,
                ox = LEG_OFFSET_X,
                oy = 20 + (i - 1) * 11,
                flip_h = true,
                oam_order = 20,
                priority = 1,
                attack = { x1 = -9, y1 = -8, x2 = 9, y2 = 7 },
            })
        end

        update_all_parts(self)
    end,

    on_update = function(self)
        if self.defeated then
            if self.hurt_timer > 0 then
                apply_hit_flash(self, true)
                self.hurt_timer = self.hurt_timer - 1
                if self.hurt_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end
            tick_defeat(self)
            return
        end

        -- Recover Eggman face & hit flash after invuln timer (0x7A frames)
        if self.hurt_timer > 0 then
            apply_hit_flash(self, true)
            self.hurt_timer = self.hurt_timer - 1
            if self.hurt_timer == 0 then
                apply_hit_flash(self, false)
                set_eggman_variant(self, 0)
            end
        end

        tick_ground_shockwaves(self)

        local st = self.state
        local players = get_players_list()

        -- === WAIT FOR TRIGGER PAN + PLAYERS IN [1249..1607] (boss_3.c:201) ===
        if st == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 then
                local all_in = (#players > 0)
                for i = 1, #players do
                    local px = to_i(players[i].x_q)
                    if px <= (self.origin_x - 168) or px >= (self.origin_x + 192) then
                        all_in = false
                        break
                    end
                end
                if all_in then
                    self:set_music("mus.vs.boss")
                    self.state = "intro_ready"
                end
            end
            update_all_parts(self)
            return

        elseif st == "intro_ready" then
            self.state = "intro_drop"
            update_all_parts(self)
            return

        -- === INTRO SEQUENCE (Boss3_UpdateIntroDrop) ===
        elseif st == "intro_drop" then
            self.q_vy = math.min(0x400, self.q_vy + 0x20)
            self.q_y = self.q_y + self.q_vy
            self.q_leg_ext = math.min(LEG_EXT_MAX_Q, self.q_leg_ext + self.q_leg_vel)
            if (self.q_y + 0x800 + self.q_leg_ext) >= self.q_floor_y then
                self.q_y = self.q_normal_land_y - self.q_leg_ext
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
                self:play_sound("se.boss_3.laser")
                self.q_leg_vel = -0x200
                self.state = "intro_compress"
            end
        elseif st == "intro_compress" then
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext <= LEG_EXT_MIN_Q then
                self.q_leg_vel = -0x1C0
                self.state = "intro_spring"
            end
            self.q_y = self.q_normal_land_y - self.q_leg_ext
        elseif st == "intro_spring" then
            self.q_leg_vel = self.q_leg_vel + 0x10
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext >= LEG_EXT_MIN_Q then
                self.q_leg_ext = LEG_EXT_MIN_Q
                self.delay = 60
                self.state = "intro_pause_1"
            end
            self.q_y = self.q_normal_land_y - self.q_leg_ext
        elseif st == "intro_pause_1" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                set_eggman_variant(self, 1) -- taunt
                self.delay = 60
                self.state = "intro_taunt"
            end
        elseif st == "intro_taunt" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                set_eggman_variant(self, 0) -- idle
                self.delay = 60
                self.state = "intro_pause_2"
            end
        elseif st == "intro_pause_2" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.patrol_dir = 0
                self.delay = 2
                self.state = "jump_coil_prep"
            end

        elseif st == "jump_coil_prep" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.q_leg_vel = -0x1C0
                self.state = "jump_coil"
            end

        -- === SPRING JUMP TO CEILING (states 0x64 -> 0x6E -> 0xC8) ===
        elseif st == "jump_coil" then
            self.q_leg_vel = self.q_leg_vel + 0x10
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext >= LEG_EXT_MAX_Q then
                self.q_leg_ext = LEG_EXT_MAX_Q
                self.q_vy = -self.q_leg_vel
                self.q_leg_vel = -0x180
                self.state = "jump_rise"
            end
            local anchor_q = self.last_was_shock and self.q_shock_land_y or self.q_normal_land_y
            self.q_y = anchor_q - self.q_leg_ext

        elseif st == "jump_rise" then
            self.q_vy = self.q_vy - 0x20
            self.q_y = self.q_y + self.q_vy
            if self.q_y <= self.q_ceiling_y then
                self.q_y = self.q_ceiling_y
            end
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext <= LEG_EXT_MIN_Q then
                self.q_leg_ext = LEG_EXT_MIN_Q
            end
            if self.q_y <= self.q_ceiling_y and self.q_leg_ext <= LEG_EXT_MIN_Q then
                set_feet_variant(self, 1)
                self.q_vy = 0
                self.delay = 60
                self.state = "ceiling_wait"
            end

        -- === CEILING PATROL (states 0x12C -> 0x136 -> 0x190) ===
        elseif st == "ceiling_wait" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.contact_disabled = 0
                local spd_q = SPEED_BY_HP_Q[self.hp] or 0x100
                self.q_vx = (self.patrol_dir ~= 0) and spd_q or -spd_q
                self.patrol_dir = 1 - self.patrol_dir

                local r = rand32() % 10000
                if r <= 999 then
                    self.delay = 60
                elseif r <= 3999 then
                    self.delay = 180
                elseif r <= 7999 then
                    self.delay = 240
                else
                    self.delay = 300
                end
                self.state = "patrol"
            end

        elseif st == "patrol" then
            self.q_x = self.q_x + self.q_vx
            if self.q_vx < 0 and self.q_x <= self.q_patrol_min_x then
                self.q_x = self.q_patrol_min_x
                self.q_vx = -self.q_vx
            elseif self.q_vx > 0 and self.q_x >= self.q_patrol_max_x then
                self.q_x = self.q_patrol_max_x
                self.q_vx = -self.q_vx
            end
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.q_vx = 0
                self.delay = 60
                self.state = "stomp_telegraph"
            end

        elseif st == "stomp_telegraph" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                -- Attack selection (0x19A): Phase 1 = 80/20, Pinch Phase 2 = 60/40
                local r = asr(rand32(), 1) % 10000
                local normal_thresh = (self.phase >= 2) and 6000 or 8000
                if r < normal_thresh then
                    self.last_was_shock = false
                    self.q_vx = 0
                    self.q_vy = 0
                    self.q_leg_vel = 0x200
                    self.state = "normal_drop"
                else
                    self.last_was_shock = true
                    set_feet_variant(self, 0) -- charged/spiked feet telegraph
                    self.delay = 60
                    self.state = "shock_charge"
                end
            end

        -- === NORMAL STOMP (states 0x1F4..0x212) ===
        elseif st == "normal_drop" then
            self.q_vy = math.min(0x400, self.q_vy + 0x20)
            self.q_y = self.q_y + self.q_vy
            self.q_leg_ext = math.min(LEG_EXT_MAX_Q, self.q_leg_ext + self.q_leg_vel)
            if (self.q_y + 0x800 + self.q_leg_ext) >= self.q_floor_y then
                self.q_y = self.q_normal_land_y - self.q_leg_ext
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
                self:play_sound("se.boss_3.laser")
                self.q_leg_vel = -0x200
                self.state = "normal_compress"
            end
        elseif st == "normal_compress" then
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext <= LEG_EXT_MIN_Q then
                self.q_leg_vel = -0x1C0
                self.state = "normal_spring"
            end
            self.q_y = self.q_normal_land_y - self.q_leg_ext
        elseif st == "normal_spring" then
            self.q_leg_vel = self.q_leg_vel + 0x10
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext >= LEG_EXT_MIN_Q then
                self.q_leg_ext = LEG_EXT_MIN_Q
                self.delay = 60
                self.state = "normal_rest"
            end
            self.q_y = self.q_normal_land_y - self.q_leg_ext
        elseif st == "normal_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.delay = 2
                self.state = "jump_coil_prep"
            end

        -- === SHOCKWAVE STOMP (states 0x258..0x294) ===
        elseif st == "shock_charge" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.q_vx = 0
                self.q_vy = 0
                self.q_leg_vel = 0x200
                self.state = "shock_drop"
            end
        elseif st == "shock_drop" then
            self.q_vy = math.min(0x400, self.q_vy + 0x20)
            self.q_y = self.q_y + self.q_vy
            self.q_leg_ext = math.min(LEG_EXT_MAX_Q, self.q_leg_ext + self.q_leg_vel)
            if (self.q_y + 0x800 + self.q_leg_ext) >= (self.q_floor_y + 0x400) then
                self.q_y = self.q_shock_land_y - self.q_leg_ext
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
                self:play_sound("se.boss_3.laser")
                start_ground_shockwaves(self)
                self.q_leg_vel = -0x200
                self.state = "shock_compress"
            end
        elseif st == "shock_compress" then
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext <= LEG_EXT_MIN_Q then
                self.q_leg_vel = -0x1C0
                self.state = "shock_spring"
            end
            self.q_y = self.q_shock_land_y - self.q_leg_ext
        elseif st == "shock_spring" then
            self.q_leg_vel = self.q_leg_vel + 0x10
            self.q_leg_ext = self.q_leg_ext + self.q_leg_vel
            if self.q_leg_ext >= LEG_EXT_MIN_Q then
                self.q_leg_ext = LEG_EXT_MIN_Q
                self.delay = 60
                self.state = "shock_rest"
            end
            self.q_y = self.q_shock_land_y - self.q_leg_ext
        elseif st == "shock_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.delay = 2
                self.state = "jump_coil_prep"
            end
        end

        update_all_parts(self)
        if st ~= "wait_trigger" and st ~= "intro_ready" and st ~= "intro_drop"
            and st ~= "intro_compress" and st ~= "intro_spring"
            and st ~= "intro_pause_1" and st ~= "intro_taunt" and st ~= "intro_pause_2" then
            check_combat_collision(self, players)
        end
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        set_eggman_variant(self, 2) -- hurt expression
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.boss_pinch")
    end,

    on_defeat = function(self)
        self.defeat_stage = "wait"
        self.defeat_timer = 0
        self.wave_active = false
        self.shock_projs = {}
        local cockpit = self:get_part("cockpit")
        if cockpit then
            cockpit:set_box("attack", nil)
        end
        local players = get_players_list()
        for i = 1, #players do
            if players[i] then
                players[i].input_locked = true
                players[i].ground_speed_q = 0
                players[i].speed_x_q = 0
            end
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_3", def)
end

return def
