-- Zone 3 Boss: Egg Foot / Egg Totem (Ocean Base) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_3.c.

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local INVULN_FRAMES = 122 -- 0x7A in boss_3.c

local LEG_EXT_MIN = 72.0 -- 0x4800 / 256
local LEG_EXT_MAX = 128.0 -- 0x8000 / 256
local LEG_OFFSET_X = 37.0

-- gUnknown_080D584C[lives] / 256 (pixels per frame, faster as HP drops)
local SPEED_BY_HP = {
    [1] = 3.0,
    [2] = 2.0,
    [3] = 1.5,
    [4] = 1.5,
    [5] = 1.0,
    [6] = 1.0,
    [7] = 1.0,
    [8] = 1.0,
}

-- gUnknown_080D5870 (defeat bounce velocities)
local DEFEAT_BOUNCE_VY = { -8.0, -6.0, -4.0, -3.0 }

local LEG_PART_NAMES = {
    "disc_l", "disc_r",
    "ankle_l", "ankle_r",
    "foot_l", "foot_r",
    "screw_l_1", "screw_l_2", "screw_l_3", "screw_l_4",
    "screw_r_1", "screw_r_2", "screw_r_3", "screw_r_4",
}

local function gba_rand32()
    if sa3 and sa3.int and sa3.int.rand32 then
        return sa3.int.rand32()
    end
    return math.random(0, 0x7FFFFFFF)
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

local function set_feet_variant(self, v)
    local fl = self:get_part("foot_l")
    local fr = self:get_part("foot_r")
    if fl then fl:set_anim("boss_3_foot", v) end
    if fr then fr:set_anim("boss_3_foot", v) end
end

local function update_all_parts(self)
    if self.parts_detached then
        -- Defeat debris: all 14 leg parts fly outward and fall with gravity
        self.debris_vy = self.debris_vy + 0.125
        for i = 1, #self.debris do
            local d = self.debris[i]
            d.x = d.x + d.vx
            d.y = d.y + self.debris_vy
            local p = self:get_part(d.name)
            if p then
                p:set_pos(d.x, d.y)
            end
        end
        return
    end

    local ext = self.leg_ext
    local disc_y = 8.0
    local ankle_y = disc_y + ext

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

    -- 4 telescoping screws per leg (matching sub_806D568)
    local y_incr = ((ext - 28.0) / 4.0) + (1.0 / 256.0)
    local sy = disc_y + 12.0
    for i = 1, 4 do
        local sl = self:get_part("screw_l_" .. i)
        local sr = self:get_part("screw_r_" .. i)
        if sl then sl:set_offset(-LEG_OFFSET_X, sy) end
        if sr then sr:set_offset(LEG_OFFSET_X, sy) end
        sy = sy + y_incr
    end
end

local function detach_leg_parts(self)
    self.parts_detached = true
    self.debris = {}
    self.debris_vy = -4.0 -- -0x400 / 256
    local vx_mag = 0.5 -- 0x80 / 256
    for i = 1, #LEG_PART_NAMES do
        local name = LEG_PART_NAMES[i]
        local p = self:get_part(name)
        local px = p and p.x or self.x
        local py = p and p.y or self.y
        local vx
        if (i % 2) == 0 then
            vx = vx_mag
            vx_mag = vx_mag + 0.5
        else
            vx = -vx_mag
        end
        self.debris[i] = { name = name, x = px, y = py, vx = vx }
        if p then
            p:set_box("attack", nil)
        end
    end
end

local function start_ground_shockwaves(self)
    self.wave_active = true
    self.wave_lx = self.x - LEG_OFFSET_X
    self.wave_rx = self.x + LEG_OFFSET_X
    self.wave_l_alive = true
    self.wave_r_alive = true
    self.wave_step_timer = 4
    self:play_sound("se.boss_3.charge")
end

local function tick_ground_shockwaves(self)
    if not self.wave_active then
        return
    end
    if self.wave_l_alive then
        self.wave_lx = self.wave_lx - 3.0
        if self.wave_lx <= self.arena_min_x then
            self.wave_l_alive = false
        end
    end
    if self.wave_r_alive then
        self.wave_rx = self.wave_rx + 3.0
        if self.wave_rx >= self.arena_max_x then
            self.wave_r_alive = false
        end
    end

    self.wave_step_timer = self.wave_step_timer - 1
    if self.wave_step_timer <= 0 then
        self.wave_step_timer = 4
        local proj_y = self.floor_y - 8.0
        if self.wave_l_alive then
            self:spawn_projectile({
                x = self.wave_lx,
                y = proj_y,
                vx = 0,
                vy = 0,
                anim = "boss_3_proj",
                radius = 12,
                life = 20,
            })
        end
        if self.wave_r_alive then
            self:spawn_projectile({
                x = self.wave_rx,
                y = proj_y,
                vx = 0,
                vy = 0,
                anim = "boss_3_proj",
                radius = 12,
                life = 20,
            })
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

    if self.defeat_stage == "wait" then
        if self.hurt_timer > 0 then
            self.hurt_timer = self.hurt_timer - 1
        else
            set_eggman_variant(self, 3) -- defeated face
            self.defeat_bounce_idx = 1
            self.vy = DEFEAT_BOUNCE_VY[1]
            detach_leg_parts(self)
            self:play_sound("se.boss_explosion")
            self.defeat_stage = "bounce"
        end
    elseif self.defeat_stage == "bounce" then
        self.vy = math.min(8.0, self.vy + 0.125)
        self.y = self.y + self.vy
        update_all_parts(self)

        if (self.defeat_timer % 2) == 1 then
            local a = math.random() * TWO_PI
            local r = math.random() * 48.0
            spawn_explosion(self, self.x + math.cos(a) * r, self.y + math.sin(a) * r, 20)
        end
        if (self.defeat_timer % 64) == 0 then
            self:play_sound("se.boss_explosion")
        end

        if (self.y + 16.0) >= self.floor_y then
            self.y = self.floor_y - 16.0
            self:screen_shake(0x800, 0x20, 0x18)
            self:play_sound("se.boss_3.laser")
            self.defeat_bounce_idx = self.defeat_bounce_idx + 1
            if self.defeat_bounce_idx > #DEFEAT_BOUNCE_VY then
                self.defeat_delay = 180 -- 0xB4 in boss_3.c:830
                self.defeat_stage = "explode"
            else
                self.vy = DEFEAT_BOUNCE_VY[self.defeat_bounce_idx]
            end
        end
    elseif self.defeat_stage == "explode" then
        self.defeat_delay = self.defeat_delay - 1
        if (self.defeat_timer % 2) == 1 then
            local a = math.random() * TWO_PI
            local r = math.random() * 64.0
            spawn_explosion(self, self.x + math.cos(a) * r, self.y + math.sin(a) * r, 30)
        end
        if (self.defeat_timer % 64) == 0 then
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
        if self.defeat_delay <= 0 then
            for i = 0, 7 do
                local a = (i / 8.0) * TWO_PI
                spawn_explosion(self, self.x + math.cos(a) * 24.0, self.y + math.sin(a) * 24.0, 30)
            end
            if cockpit then cockpit:set_visible(false) end
            if eggman then eggman:set_visible(false) end
            self:play_sound("se.boss_explosion")
            self.defeat_delay = 10
            self.defeat_stage = "post_blink_1"
        end
    elseif self.defeat_stage == "post_blink_1" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            for i = 0, 7 do
                local a = (i / 8.0) * TWO_PI
                spawn_explosion(self, self.x + math.cos(a) * 24.0, self.y + math.sin(a) * 24.0, 30)
            end
            self.defeat_delay = 10
            self.defeat_stage = "post_blink_2"
        end
    elseif self.defeat_stage == "post_blink_2" then
        self.defeat_delay = self.defeat_delay - 1
        if self.defeat_delay <= 0 then
            self.defeat_stage = "escape"
            escape.start_escape(self, { zone = 3, explode_frames = 20, flee_frames = 90, unlock_add_x = 480 })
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
        self.origin_x = self.x
        self.origin_y = self.y

        -- Arena bounds matching zone_3_act_boss_fg/entities.tmj trigger (1416, 184):
        -- arena [1248..1608], floor ~181 (origin_y - 3), ceiling ~0 (floor_y - 181)
        self.patrol_min_x = self.origin_x - 104.0
        self.patrol_max_x = self.origin_x + 128.0
        self.arena_min_x = self.origin_x - 168.0
        self.arena_max_x = self.origin_x + 192.0
        self.floor_y = self.origin_y - 3.0
        self.ceiling_y = self.floor_y - 181.0

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        -- Start above ceiling like GBA (unk4 = -0xC800 = -200, unk10 = 0x4800)
        self.y = -200.0
        self.vx = 0.0
        self.vy = 0.0
        self.leg_ext = LEG_EXT_MIN
        self.leg_vel = 2.0
        self.patrol_dir = 0 -- toggles 0 (left) / 1 (right)
        self.hurt_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.parts_detached = false
        self.debris = {}
        self.wave_active = false

        self.state = "wait_trigger"
        self.delay = 1

        self:lock_arena(self.arena_min_x, self.arena_max_x)

        -- 16 articulated parts matching gUnknown_080D57CC[0..15]
        -- [0] Cockpit (hurtbox underneath, spiked top attack box)
        self:add_part("cockpit", {
            anim = "boss_3_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 21,
            priority = 1,
            hurtbox = { x1 = -14, y1 = -3, x2 = 14, y2 = 31 },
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
        })
        self:add_part("disc_r", {
            anim = "boss_3_disc",
            variant = 0,
            ox = LEG_OFFSET_X,
            oy = 8,
            flip_h = true,
            oam_order = 20,
            priority = 1,
        })
        -- [4, 5] Left & right ankles
        self:add_part("ankle_l", {
            anim = "boss_3_ankle",
            variant = 0,
            ox = -LEG_OFFSET_X,
            oy = 8 + LEG_EXT_MIN,
            flip_h = false,
            oam_order = 20,
            priority = 1,
        })
        self:add_part("ankle_r", {
            anim = "boss_3_ankle",
            variant = 0,
            ox = LEG_OFFSET_X,
            oy = 8 + LEG_EXT_MIN,
            flip_h = true,
            oam_order = 20,
            priority = 1,
        })
        -- [6, 7] Left & right feet (variant 1 = normal, 0 = shockwave charged)
        self:add_part("foot_l", {
            anim = "boss_3_foot",
            variant = 1,
            ox = -LEG_OFFSET_X,
            oy = 8 + LEG_EXT_MIN,
            flip_h = false,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -22, y1 = -12, x2 = 22, y2 = 16 },
        })
        self:add_part("foot_r", {
            anim = "boss_3_foot",
            variant = 1,
            ox = LEG_OFFSET_X,
            oy = 8 + LEG_EXT_MIN,
            flip_h = true,
            oam_order = 20,
            priority = 1,
            attack = { x1 = -22, y1 = -12, x2 = 22, y2 = 16 },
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
            })
            self:add_part("screw_r_" .. i, {
                anim = "boss_3_screw",
                variant = 0,
                ox = LEG_OFFSET_X,
                oy = 20 + (i - 1) * 11,
                flip_h = true,
                oam_order = 20,
                priority = 1,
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
        local normal_land_y = self.floor_y - 8.0
        local shock_land_y = self.floor_y - 4.0

        -- === WAIT FOR TRIGGER PAN + BOTH PLAYERS IN [1249..1607] (boss_3.c:201) ===
        if st == "wait_trigger" then
            if (self.trigger_phase or 0) == 2 then
                local plist = (sa3 and sa3.players and sa3.players.list) and sa3.players.list(true) or {}
                local all_in = (#plist > 0)
                for i = 1, #plist do
                    local px = math.floor(plist[i].x)
                    if px <= 1248 or px >= 1608 then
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
            -- Match GBA 1f Task_806E950 -> Task_806D268 -> sub_806DD34 case 0 transition
            self.state = "intro_drop"
            update_all_parts(self)
            return

        -- === INTRO SEQUENCE (sub_806DD34) ===
        elseif st == "intro_drop" then
            self.vy = math.min(4.0, self.vy + 0.125)
            self.y = self.y + self.vy
            self.leg_ext = math.min(LEG_EXT_MAX, self.leg_ext + self.leg_vel)
            if (self.y + 8.0 + self.leg_ext) >= self.floor_y then
                self.y = normal_land_y - self.leg_ext
                self:screen_shake(0x800, 0x20, 0x20)
                self:play_sound("se.boss_3.laser")
                self.leg_vel = -2.0
                self.state = "intro_compress"
            end
        elseif st == "intro_compress" then
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext <= LEG_EXT_MIN then
                self.leg_vel = -1.75
                self.state = "intro_spring"
            end
            self.y = normal_land_y - self.leg_ext
        elseif st == "intro_spring" then
            self.leg_vel = self.leg_vel + 0.0625
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext >= LEG_EXT_MIN then
                self.leg_ext = LEG_EXT_MIN
                self.delay = 60
                self.state = "intro_pause_1"
            end
            self.y = normal_land_y - self.leg_ext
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
                self.delay = 2 -- case 0x0 (1f) + case 0x64 (1f) before first jump_coil step
                self.state = "jump_coil_prep"
            end

        elseif st == "jump_coil_prep" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.leg_vel = -1.75
                self.state = "jump_coil"
            end

        -- === SPRING JUMP TO CEILING (states 0x64 -> 0x6E -> 0xC8) ===
        elseif st == "jump_coil" then
            self.leg_vel = self.leg_vel + 0.0625
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext >= LEG_EXT_MAX then
                self.leg_ext = LEG_EXT_MAX
                self.vy = -self.leg_vel
                self.leg_vel = -1.5
                self.state = "jump_rise"
            end
            local anchor_y = self.last_was_shock and shock_land_y or normal_land_y
            self.y = anchor_y - self.leg_ext

        elseif st == "jump_rise" then
            self.vy = self.vy - 0.125
            self.y = self.y + self.vy
            if self.y <= self.ceiling_y then
                self.y = self.ceiling_y
            end
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext <= LEG_EXT_MIN then
                self.leg_ext = LEG_EXT_MIN
            end
            if self.y <= self.ceiling_y and self.leg_ext <= LEG_EXT_MIN then
                set_feet_variant(self, 1) -- reset feet to normal
                self.vy = 0.0
                self.delay = 60
                self.state = "ceiling_wait"
            end

        -- === CEILING PATROL (states 0x12C -> 0x136 -> 0x190) ===
        elseif st == "ceiling_wait" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                local spd = SPEED_BY_HP[self.hp] or 1.0
                self.vx = (self.patrol_dir ~= 0) and spd or -spd
                self.patrol_dir = 1 - self.patrol_dir

                -- Weighted patrol duration matching GBA (10% 60f, 30% 180f, 40% 240f, 20% 300f)
                local r = gba_rand32() % 10000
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
            self.x = self.x + self.vx
            if self.vx < 0 and self.x <= self.patrol_min_x then
                self.x = self.patrol_min_x
                self.vx = -self.vx
            elseif self.vx > 0 and self.x >= self.patrol_max_x then
                self.x = self.patrol_max_x
                self.vx = -self.vx
            end
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.vx = 0.0
                self.delay = 60
                self.state = "stomp_telegraph"
            end

        elseif st == "stomp_telegraph" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                -- Attack selection (0x19A): Phase 1 = 80/20, Pinch Phase 2 = 60/40
                local r = math.floor(gba_rand32() / 2) % 10000
                local normal_thresh = (self.phase >= 2) and 6000 or 8000
                if r < normal_thresh then
                    self.last_was_shock = false
                    self.vy = 0.0
                    self.leg_vel = 2.0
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
            self.vy = math.min(4.0, self.vy + 0.125)
            self.y = self.y + self.vy
            self.leg_ext = math.min(LEG_EXT_MAX, self.leg_ext + self.leg_vel)
            if (self.y + 8.0 + self.leg_ext) >= self.floor_y then
                self.y = normal_land_y - self.leg_ext
                self:screen_shake(0x800, 0x20, 0x20)
                self:play_sound("se.boss_3.laser")
                self.leg_vel = -2.0
                self.state = "normal_compress"
            end
        elseif st == "normal_compress" then
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext <= LEG_EXT_MIN then
                self.leg_vel = -1.75
                self.state = "normal_spring"
            end
            self.y = normal_land_y - self.leg_ext
        elseif st == "normal_spring" then
            self.leg_vel = self.leg_vel + 0.0625
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext >= LEG_EXT_MIN then
                self.leg_ext = LEG_EXT_MIN
                self.delay = 60
                self.state = "normal_rest"
            end
            self.y = normal_land_y - self.leg_ext
        elseif st == "normal_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.delay = 2 -- case 0x0 (1f) + case 0x64 (1f)
                self.state = "jump_coil_prep"
            end

        -- === SHOCKWAVE STOMP (states 0x258..0x294) ===
        elseif st == "shock_charge" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.vy = 0.0
                self.leg_vel = 2.0
                self.state = "shock_drop"
            end
        elseif st == "shock_drop" then
            self.vy = math.min(4.0, self.vy + 0.125)
            self.y = self.y + self.vy
            self.leg_ext = math.min(LEG_EXT_MAX, self.leg_ext + self.leg_vel)
            if (self.y + 8.0 + self.leg_ext) >= (self.floor_y + 4.0) then
                self.y = shock_land_y - self.leg_ext
                self:screen_shake(0x800, 0x20, 0x20)
                self:play_sound("se.boss_3.laser")
                start_ground_shockwaves(self)
                self.leg_vel = -2.0
                self.state = "shock_compress"
            end
        elseif st == "shock_compress" then
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext <= LEG_EXT_MIN then
                self.leg_vel = -1.75
                self.state = "shock_spring"
            end
            self.y = shock_land_y - self.leg_ext
        elseif st == "shock_spring" then
            self.leg_vel = self.leg_vel + 0.0625
            self.leg_ext = self.leg_ext + self.leg_vel
            if self.leg_ext >= LEG_EXT_MIN then
                self.leg_ext = LEG_EXT_MIN
                self.delay = 60
                self.state = "shock_rest"
            end
            self.y = shock_land_y - self.leg_ext
        elseif st == "shock_rest" then
            self.delay = self.delay - 1
            if self.delay <= 0 then
                self.delay = 2 -- case 0x0 (1f) + case 0x64 (1f)
                self.state = "jump_coil_prep"
            end
        end

        update_all_parts(self)
        if st ~= "wait_trigger" and st ~= "intro_drop"
            and st ~= "intro_compress" and st ~= "intro_spring"
            and st ~= "intro_pause_1" and st ~= "intro_taunt" and st ~= "intro_pause_2" then
            self:check_player_hits()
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

    on_phase_change = function(self, phase)
        -- Pinch phase increases shockwave stomp probability from 20% to 40%
    end,

    on_defeat = function(self)
        self.defeat_stage = "wait"
        self.defeat_timer = 0
        self.wave_active = false
        local cockpit = self:get_part("cockpit")
        if cockpit then
            cockpit:set_box("hurtbox", nil)
            cockpit:set_box("attack", nil)
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_3", def)
end

return def
