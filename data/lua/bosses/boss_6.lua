-- Zone 6 Boss: Egg Pinball (Cyber Track) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_6.c.
--
-- GBA C sprites (CreateEggPinball / sub_8074148 / Task_Ball_807442C / Task_Platform_OuterPlat):
--   - cockpit:         boss_6_cockpit (1248, var 0), ox=0, oy=0, OAM 17, prio 0 (NOT directly hurtable!)
--   - hose:            boss_6_hose (1251, var 0), rotated around cockpit top, OAM 18, prio 0
--   - gemerl:          boss_6_gemerl (1249, var 0), ox=0, oy=0, OAM 15, prio 0
--   - shielding_l, _r: boss_6_shielding (1250, var 0, normal + flip_h, 8f trail), OAM 14, prio 0
--   - eggman:          boss_6_eggman (1253, var 0 idle / 1 laugh / 2 hit), ox=0, oy=0, OAM 13, prio 0
--   - platform_l/r:    platform_boss_6 (937, var 0), OAM 18, prio 1 at (1368, 293) & (1608, 293)
--   - ball_1..4:       boss_6_ball (1252, var 0 enemy / var 1 deflected), OAM 16, prio 1

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local INVULN_FRAMES = 180 -- 0xB4 in boss_6.c:1084
local MAX_BALLS = 4
local BALL_RADIUS = 8
local TRAIL_LEN = 8 -- unk10[8] ring buffer in boss_6.c:25,699,1166

-- GBA Cyber Track arena constants relative to spawn (origin_x = 1492, origin_y = 160)
local WALL_LEFT_OFF = -144.0   -- 1492 - 144 = 1348 (0x544 in boss_6.c:778)
local WALL_RIGHT_OFF = 136.0   -- 1492 + 136 = 1628 (0x65C in boss_6.c:783)
local CEIL_Y_OFF = 24.0        -- 160 + 24 = 184 (0xB8 in boss_6.c:789)
local PIT_Y_OFF = 192.0        -- 160 + 192 = 352 (> 0x15FFF in boss_6.c:800)
local PLAT_L_X_OFF = -124.0    -- 1492 - 124 = 1368 (boss_6.c:281)
local PLAT_R_X_OFF = 116.0     -- 1492 + 116 = 1608 (boss_6.c:282)
local PLAT_Y_OFF = 133.0       -- 160 + 133 = 293 (boss_6.c:281-282)
local BOSS_BASE_Y_OFF = 182.0  -- 160 + 182 = 342 (boss_6.c:154: Q(worldY) + Q(182))
local ARENA_MIN_X_OFF = -172   -- 1492 - 172 = 1320 (trigger 1336 - 0x10, boss_6.c:379)
local ARENA_MAX_X_OFF = 156    -- 1492 + 156 = 1648 (trigger 1632 + 0x10, boss_6.c:380)

-- Exact gUnknown_080D58E0[hp] ball launch cooldown (frames) from baserom_sa3.gba @ 0x0D58E0
local BALL_CD_BY_HP = {
    [0] = 40,
    [1] = 20,
    [2] = 60,
    [3] = 60,
    [4] = 120,
    [5] = 120,
    [6] = 180,
    [7] = 180,
    [8] = 180,
}

-- Parts affected by ANIM_PALETTE_BOSS_6_A (recolors boss_1_hammer_head)
local FLASH_BODY_PARTS = {
    "cockpit", "hose", "gemerl", "shielding_l", "shielding_r",
}

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function get_players()
    if sa3 and sa3.players and sa3.players.list then
        return sa3.players.list(true) or {}
    end
    return {}
end

local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_anim_timer or 0) > 0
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

    local body_col = active and (show_a and "palette_boss_1_hammer_hit" or "boss_1_hammer_head") or nil
    for i = 1, #FLASH_BODY_PARTS do
        local p = self:get_part(FLASH_BODY_PARTS[i])
        if p then
            p:set_colors(body_col)
        end
    end

    local eg = self:get_part("eggman")
    if eg then
        eg:set_colors(active and (show_a and "palette_boss_2_b" or "boss_3_eggman") or nil)
    end
end

-- Sync hose rotation/recoil & 8-frame trailing mirrored shielding (sub_8074148, boss_6.c:653-707)
local function sync_boss_parts(self)
    local angle_1024 = (math.floor(self.hose_aim + 0.5) - 256) % 1024
    local rad = angle_1024 * TWO_PI / 1024.0
    local recoil = 0.0
    if self.fire_recoil > 0 then
        recoil = math.sin(((self.fire_recoil * 12) % 1024) * TWO_PI / 1024.0) * 8.0
    end

    local hose = self:get_part("hose")
    if hose then
        hose:set_offset(-recoil * math.cos(rad), -recoil * math.sin(rad))
        hose:set_rotation(angle_1024 * 360.0 / 1024.0)
    end

    local slot = self.trail[self.trail_idx]
    local sx = self.origin_x + slot.x
    local sy = self.base_y + slot.y
    local sl = self:get_part("shielding_l")
    local sr = self:get_part("shielding_r")
    if sl then sl:set_pos(sx, sy) end
    if sr then sr:set_pos(sx, sy) end
end

local function push_trail(self)
    self.trail[self.trail_idx].x = self.sway_x
    self.trail[self.trail_idx].y = self.sway_y
    self.trail_idx = (self.trail_idx % TRAIL_LEN) + 1
end

local function despawn_ball(self, b)
    b.active = false
    b.deflected = false
    b.dying = false
    local part = self:get_part(b.name)
    if part then
        part:set_visible(false)
    end
end

-- Exact GBA pinball launch (CreateEggPinballBall, boss_6.c:709-746)
local function spawn_ball(self)
    for i = 1, MAX_BALLS do
        local b = self.balls[i]
        if not b.active then
            local angle_1024 = (math.floor(self.hose_aim + 0.5) - 256) % 1024
            local rad = angle_1024 * TWO_PI / 1024.0
            local ca = math.cos(rad)
            local sa = math.sin(rad)
            local spd = 65 - (self.hp or 8)

            b.active = true
            b.deflected = false
            b.dying = false
            b.just_spawned = true
            b.angle = angle_1024
            b.spd = spd
            b.decel_frames = 12 -- 0xC in boss_6.c:728
            b.x = self.x + ca * 32.0
            b.y = self.y + sa * 32.0
            b.vx = (spd * ca) / 4.0
            b.vy = (spd * sa) / 4.0
            b.bounces = 0
            b.hit_cd = 0

            local part = self:get_part(b.name)
            if part then
                part:set_anim("boss_6_ball", 0)
                part:set_pos(b.x, b.y)
                part:set_visible(true)
            end
            return true
        end
    end
    return false
end

local function update_balls(self, players)
    local wall_l = self.origin_x + WALL_LEFT_OFF
    local wall_r = self.origin_x + WALL_RIGHT_OFF
    local ceil_y = self.origin_y + CEIL_Y_OFF
    local pit_y = self.origin_y + PIT_Y_OFF

    for i = 1, MAX_BALLS do
        local b = self.balls[i]
        if b.active then
            if b.just_spawned then
                -- GBA Task_Ball_807442C (prio 0x2000) steps starting the frame AFTER spawn
                b.just_spawned = false
            elseif b.dying then
                -- Dying bounce-off arc (Task_Ball_8074DC4, boss_6.c:1209-1225)
                b.vy = b.vy + (24.0 / 256.0)
                b.x = b.x + b.vx
                b.y = b.y + b.vy
                b.hit_cd = b.hit_cd - 1
                if b.hit_cd <= 0 then
                    despawn_ball(self, b)
                else
                    local part = self:get_part(b.name)
                    if part then
                        part:set_pos(b.x, b.y)
                        part:set_visible((b.hit_cd % 4) >= 2)
                    end
                end
            else
                if b.decel_frames > 0 then
                    b.decel_frames = b.decel_frames - 1
                    b.spd = b.spd - 4
                    local rad = b.angle * TWO_PI / 1024.0
                    b.vx = (b.spd * math.cos(rad)) / 4.0
                    b.vy = (b.spd * math.sin(rad)) / 4.0
                end

                if b.hit_cd > 0 then
                    b.hit_cd = b.hit_cd - 1
                end

                b.x = b.x + b.vx
                b.y = b.y + b.vy

                -- Bounce off arena walls (0x544..0x65C) and ceiling (0xB8) (boss_6.c:778-799)
                local bounced = false
                if b.x <= wall_l and b.vx < 0 then
                    b.x = wall_l
                    b.vx = -b.vx
                    b.bounces = b.bounces + 1
                    bounced = true
                elseif b.x >= wall_r and b.vx > 0 then
                    b.x = wall_r
                    b.vx = -b.vx
                    b.bounces = b.bounces + 1
                    bounced = true
                end
                if b.y <= ceil_y and b.vy < 0 then
                    if not bounced then
                        b.bounces = b.bounces + 1
                    end
                    b.y = ceil_y
                    b.vy = -b.vy
                    bounced = true
                end
                if bounced then
                    self:play_sound("se.boss_6.shock") -- SE_562
                end

                if b.y > pit_y then
                    despawn_ball(self, b)
                elseif b.bounces > 9 or self.defeated then
                    b.dying = true
                    b.hit_cd = 30
                else
                    -- Check attacking player / Cheese strike to deflect pinball (sub_807467C, boss_6.c:829-927)
                    local deflected_now = false
                    if b.hit_cd == 0 and self.check_attack_overlap then
                        local attacker, is_cheese = self:check_attack_overlap(
                            b.x - BALL_RADIUS, b.y - BALL_RADIUS,
                            b.x + BALL_RADIUS, b.y + BALL_RADIUS
                        )
                        if attacker then
                            b.deflected = true
                            b.hit_cd = 10 -- 0xA in boss_6.c:859
                            b.bounces = b.bounces + 1
                            b.decel_frames = 0
                            deflected_now = true

                            local dx = b.x - attacker.x
                            local dy = b.y - attacker.y
                            if is_cheese then
                                dx = self.x - b.x
                                dy = self.y - b.y
                            elseif math.abs(dx) < 2 and math.abs(dy) < 2 then
                                dx = self.x - b.x
                                dy = 24
                            end
                            local len = math.sqrt(dx * dx + dy * dy)
                            if len < 0.01 then len = 1.0 end
                            local spd = math.max(b.spd / 4.0, 2.5)
                            b.vx = (dx / len) * spd
                            b.vy = (dy / len) * spd
                            b.angle = math.floor((math.atan(b.vy, b.vx) * 1024.0 / TWO_PI) + 0.5) % 1024

                            if not is_cheese then
                                attacker.speed_x = -(attacker.speed_x or 0) * 0.5
                                attacker.speed_y = -(attacker.speed_y or 0) * 0.5
                                attacker.ground_speed = -(attacker.ground_speed or 0) * 0.5
                            end

                            local part = self:get_part(b.name)
                            if part then
                                part:set_anim("boss_6_ball", 1)
                            end
                            self:play_sound("se.boss_6.missile") -- SE_563
                        end
                    end

                    -- Non-attacking player touching a ball takes damage (boss_6.c:925)
                    if not deflected_now and b.hit_cd == 0 and self.hurt_player then
                        for pi = 1, #players do
                            local p = players[pi]
                            if p and not p.dead then
                                if math.abs(p.x - b.x) <= 14 and math.abs(p.y - b.y) <= 18 then
                                    self:hurt_player(p)
                                    break
                                end
                            end
                        end
                    end

                    -- Deflected ball hitting Egg Pinball cockpit damages the boss (boss_6.c:812-825)
                    if b.active and b.deflected and self.hurt_anim_timer == 0 and not self.defeated then
                        local dx = b.x - self.x
                        local dy = b.y - self.y
                        if dx >= -32 and dx <= 32 and dy >= -39 and dy <= 31 then
                            escape.spawn_explosion(self, dx, dy)
                            b.dying = true
                            b.vy = -1.5 -- -0x180 / 256
                            b.vx = (b.x < self.x) and -1.5 or 1.5
                            b.hit_cd = 30
                            self:damage(1, nil, "pinball")
                        end
                    end

                    if b.active then
                        local part = self:get_part(b.name)
                        if part then
                            part:set_pos(b.x, b.y)
                        end
                    end
                end
            end
        end
    end
end

-- Exact GBA outer weight platforms (Task_Platform_OuterPlat, boss_6.c:960-1062)
local function update_platforms(self, players)
    local lx = self.origin_x + PLAT_L_X_OFF
    local rx = self.origin_x + PLAT_R_X_OFF
    local base_y = self.origin_y + PLAT_Y_OFF
    local active_combat = (self.state == "combat")

    local plats = {
        { name = "platform_l", x = lx, st = self.plat_l },
        { name = "platform_r", x = rx, st = self.plat_r },
    }

    for k = 1, 2 do
        local pl = plats[k]
        local st = pl.st
        local was_on = st.occupied
        local occupied = false
        for i = 1, #players do
            local p = players[i]
            if p and not p.dead and not p.in_air then
                if math.abs(p.x - pl.x) <= 28 and p.y >= (base_y + st.drop) - 32 and p.y <= (base_y + st.drop) + 8 then
                    occupied = true
                    break
                end
            end
        end
        st.occupied = occupied

        if active_combat then
            if occupied then
                if not was_on and st.drop == 0.0 then
                    st.grace = 60 -- 0x3C in boss_6.c:1000
                end
                if st.grace > 0 then
                    st.grace = st.grace - 1
                elseif st.drop < 96.0 then
                    local step = math.min(6.0, 96.0 - st.drop)
                    st.drop = st.drop + step
                    for i = 1, #players do
                        local p = players[i]
                        if p and not p.dead and not p.in_air and math.abs(p.x - pl.x) <= 28 then
                            p.y = p.y + step
                        end
                    end
                end
            else
                if st.drop > 0.0 then
                    st.drop = math.max(0.0, st.drop - 6.0)
                end
                st.grace = 0
            end
        end

        local part = self:get_part(pl.name)
        if part then
            part:set_pos(pl.x, base_y + st.drop)
        end
    end
end

local function clamp_entry_players(players)
    if not (sa3 and sa3.camera) then
        return
    end
    local min_x = (sa3.camera.min_x or 1336) + 48 -- 0x30 in boss_6.c:300,323,370
    local max_x = (sa3.camera.max_x or 1632) - 48
    if min_x >= max_x then
        return
    end
    local lead = players[1]
    if lead and not lead.dead then
        if lead.x <= min_x then
            lead.x = min_x
            lead.speed_x = 0
        elseif lead.x >= max_x then
            lead.x = max_x
            lead.speed_x = 0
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
        self.origin_x = self.x -- 1492 (worldX + 4)
        self.origin_y = self.y -- 160 (worldY)
        self.base_y = self.origin_y + BOSS_BASE_Y_OFF -- 342 (160 + 182)
        self.min_x = self.origin_x + ARENA_MIN_X_OFF -- 1320 (1336 - 0x10)
        self.max_x = self.origin_x + ARENA_MAX_X_OFF -- 1648 (1632 + 0x10)
        self.cam_min_y = 0xB8 -- 184
        self.cam_max_y = 0x158 -- 344
        self.timer = 0
        self.state_timer = 0
        self.hit_count = 0
        self.hurt_anim_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.sway_angle = 0 -- unk4A
        self.sway_x = 0.0
        self.sway_y = 0.0
        self.aim_angle = 0 -- unk58
        self.hose_aim = 0.0 -- unk5A
        self.fire_recoil = 0 -- unk46
        self.fire_cd = 0 -- unk48
        self.plat_l = { drop = 0.0, grace = 0, occupied = false }
        self.plat_r = { drop = 0.0, grace = 0, occupied = false }
        self.state = "wait_drop" -- wait_drop -> intro (180f) -> combat

        self.trail = {}
        for i = 1, TRAIL_LEN do
            self.trail[i] = { x = 0.0, y = 0.0 }
        end
        self.trail_idx = 1

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        self.x = self.origin_x
        self.y = self.base_y

        -- Hose (OAM 18, prio 0; rotated -90 deg to point straight up out the top of cockpit)
        self:add_part("hose", {
            anim = "boss_6_hose",
            variant = 0,
            ox = 0,
            oy = 0,
            rotation = 270.0,
            oam_order = 18,
            priority = 0,
        })
        -- Main cockpit (OAM 17, prio 0; NOT directly hurtable — deflect pinballs into cockpit!)
        self:add_part("cockpit", {
            anim = "boss_6_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 17,
            priority = 0,
        })
        -- Gemerl head (OAM 15, prio 0; sprite origin {16,43} already places it atop cockpit)
        self:add_part("gemerl", {
            anim = "boss_6_gemerl",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 15,
            priority = 0,
        })
        -- Always-visible mirrored bumper shielding trailing 8 frames behind (boss_6.c:698-706)
        self:add_part("shielding_l", {
            anim = "boss_6_shielding",
            variant = 0,
            x = self.origin_x,
            y = self.base_y,
            flip_h = false,
            oam_order = 14,
            priority = 0,
        })
        self:add_part("shielding_r", {
            anim = "boss_6_shielding",
            variant = 0,
            x = self.origin_x,
            y = self.base_y,
            flip_h = true,
            oam_order = 14,
            priority = 0,
        })
        -- Eggman pilot (OAM 13, prio 0; sprite origin {16,16} already centers inside dome)
        self:add_part("eggman", {
            anim = "boss_6_eggman",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 13,
            priority = 0,
        })

        -- Flanking Cyber Track outer platforms at exact GBA coords (1368, 293) & (1608, 293)
        self:add_part("platform_l", {
            anim = "platform_boss_6",
            variant = 0,
            x = self.origin_x + PLAT_L_X_OFF,
            y = self.origin_y + PLAT_Y_OFF,
            solid = { x1 = -24, y1 = -12, x2 = 22, y2 = 10, one_way = true },
            oam_order = 18,
            priority = 1,
        })
        self:add_part("platform_r", {
            anim = "platform_boss_6",
            variant = 0,
            x = self.origin_x + PLAT_R_X_OFF,
            y = self.origin_y + PLAT_Y_OFF,
            solid = { x1 = -24, y1 = -12, x2 = 22, y2 = 10, one_way = true },
            oam_order = 18,
            priority = 1,
        })

        -- Deflectable pinball pool (boss_6_ball var 0 -> var 1 on player deflection)
        self.balls = {}
        for i = 1, MAX_BALLS do
            local name = "ball_" .. i
            self.balls[i] = {
                name = name,
                active = false,
                deflected = false,
                dying = false,
                angle = 768,
                spd = 0,
                decel_frames = 0,
                x = self.x,
                y = self.y,
                vx = 0,
                vy = 0,
                bounces = 0,
                hit_cd = 0,
            }
            self:add_part(name, {
                anim = "boss_6_ball",
                variant = 0,
                x = self.x,
                y = self.y,
                visible = false,
                oam_order = 16,
                priority = 1,
            })
        end

        sync_boss_parts(self)
    end,

    on_update = function(self)
        if self.defeated then
            apply_hit_flash(self, false)
            update_balls(self, get_players())
            if escape.tick_escape(self) then
                self:destroy()
            end
            return
        end

        local players = get_players()
        local lead = players[1]
        local eg = self:get_part("eggman")

        -- Wait for player to drop into the arena (y > 240) before locking camera & starting intro
        -- (Task_Boss_80739AC -> Task_Boss_8073ACC, boss_6.c:314-385)
        if self.state == "wait_drop" then
            clamp_entry_players(players)
            update_platforms(self, players)
            self:check_player_hits()
            sync_boss_parts(self)

            local trig_ready = (self.trigger_phase == nil or self.trigger_phase == 2)
            if trig_ready and lead and not lead.dead and lead.y > 240 then
                self:lock_arena(self.min_x, self.max_x, self.cam_min_y, self.cam_max_y)
                self:set_music("mus.vs.boss")
                self.state = "intro"
                self.state_timer = 0
            end
            return
        end

        -- GBA 180f intro taunt sequence (Task_Boss_8073B5C, boss_6.c:387-411)
        if self.state == "intro" then
            self.state_timer = self.state_timer + 1
            if self.state_timer == 60 and eg then
                eg:set_anim("boss_6_eggman", 1)
            elseif self.state_timer == 120 and eg then
                eg:set_anim("boss_6_eggman", 0)
            elseif self.state_timer >= 180 then
                self.state = "combat"
                self.state_timer = 0
                local cp = self:get_part("cockpit")
                if cp then
                    cp:set_box("attack", { x1 = -24, y1 = -31, x2 = 24, y2 = 23 })
                end
            end
            update_platforms(self, players)
            self:check_player_hits()
            sync_boss_parts(self)
            return
        end

        -- Active combat (Task_Boss_8073BE0, boss_6.c:413-460)
        self.timer = self.timer + 1

        -- Hit invuln / palette flash countdown (0xB4 = 180f, boss_6.c:420-425)
        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            apply_hit_flash(self, true)
            if self.hurt_anim_timer == 0 then
                apply_hit_flash(self, false)
                if eg then eg:set_anim("boss_6_eggman", 0) end
            end
        end

        -- Pinball launch timer (boss_6.c:427-438)
        if self.fire_recoil > 0 then
            self.fire_recoil = self.fire_recoil - 1
        elseif self.fire_cd > 0 then
            self.fire_cd = self.fire_cd - 1
        end
        if self.fire_cd == 0 then
            spawn_ball(self)
            self.fire_recoil = 20 -- 0x14
            self.fire_cd = BALL_CD_BY_HP[self.hp] or 180
            self:play_sound("se.boss_6.beam") -- SE_561
        end

        -- Pause movement for first 30f of the 180f hit timer (boss_6.c:440: unk3E < 0x96)
        if self.hurt_anim_timer < 150 then
            if self.fire_recoil == 0 then
                -- Aim hose back and forth (sub_8074D1C, boss_6.c:1175-1182)
                self.aim_angle = (self.aim_angle + 7) % 1024
                self.hose_aim = math.sin(self.aim_angle * TWO_PI / 1024.0) * 128.0
                -- Sinusoidal horizontal sway +/-62px (sub_80740CC, boss_6.c:643-645)
                self.sway_angle = (self.sway_angle + 3) % 1024
                self.sway_x = math.sin(self.sway_angle * TWO_PI / 1024.0) * 62.0
                self.sway_y = 0.0
            else
                -- Firing recoil bob (sub_80740CC, boss_6.c:649-650)
                local bob1 = math.sin(((self.sway_angle * 4) % 1024) * TWO_PI / 1024.0) * 5.0
                local bob2 = math.sin(((self.fire_recoil * 12) % 1024) * TWO_PI / 1024.0) * 4.0
                self.sway_y = bob1 + bob2
            end
        end

        self.x = self.origin_x + self.sway_x
        self.y = self.base_y + self.sway_y

        push_trail(self)
        sync_boss_parts(self)
        update_platforms(self, players)
        update_balls(self, players)
        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_anim_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        local eg = self:get_part("eggman")
        if eg then eg:set_anim("boss_6_eggman", 2) end
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.boss_pinch")
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.boss_6.shock")
        self:screen_shake(0x600, 0x10, 0x18)
    end,

    on_defeat = function(self)
        self.hurt_anim_timer = 0
        apply_hit_flash(self, false)
        for i = 1, MAX_BALLS do
            despawn_ball(self, self.balls[i])
        end
        escape.start_escape(self, {
            zone = 6,
            explode_frames = 90,
            flee_frames = 120,
            unlock_add_x = 480,
            unlock_max_y = 480,
            unlock_min_y = 0,
        })
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_6", def)
end

return def
