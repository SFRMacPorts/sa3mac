-- Zone 6 Boss: Egg Pinball (Cyber Track) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_6.c.
--
-- GBA C sprites (Boss6_Create / Boss6_RenderParts / Boss6Ball_TaskFly / Boss6Platform_TaskUpdate):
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
local TRAIL_LEN = 8 -- Boss6Pinball.hoverTrail[8] ring buffer in boss_6.c:25,699,1166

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

-- Exact kBoss6BallLaunchDelays[hp] ball launch cooldown (frames) from baserom_sa3.gba @ 0x0D58E0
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

-- Parts affected by ANIMATION_PALETTE_BOSS_6_A (recolors boss_1_hammer_head)
local FLASH_BODY_PARTS = {
    "cockpit", "hose", "gemerl", "shielding_l", "shielding_r",
}

local MS_IGNORE_INPUT = 0x08000000

local function gba_rand32()
    if sa3 and sa3.int and sa3.int.rand32 then
        return sa3.int.rand32()
    end
    return math.random(0, 0x7FFFFFFF)
end

-- Exact signed angular difference (MathInterp_GetShortestAngleDelta, math.c:793) in 0..1023
local function angle_diff_1024(a, b)
    local d = (b - a) % 1024
    if d > 512 then
        d = d - 1024
    end
    return d
end

local function set_players_ignore_input(players, locked)
    local I = sa3 and sa3.int
    if not I then
        return
    end
    for i = 1, #players do
        local p = players[i]
        if p then
            local ms = p.move_state or 0
            if locked then
                p.move_state = I.bor(ms, MS_IGNORE_INPUT)
            else
                p.move_state = I.band(ms, I.bnot(MS_IGNORE_INPUT))
            end
        end
    end
end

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

-- Sync hose rotation/recoil & 8-frame trailing mirrored shielding (Boss6_RenderParts, boss_6.c:634-688)
local function sync_boss_parts(self)
    local I = sa3 and sa3.int
    local angle_1024 = (math.floor(self.hose_aim + 0.5) - 256) % 1024
    local ox_px, oy_px = 0.0, 0.0
    if self.fire_recoil > 0 then
        local r_ang = (self.fire_recoil * 12) % 1024
        if I and I.sin and I.cos and I.s16 then
            local recoil_px = I.asr(I.s16(I.sin(r_ang)), 11)
            ox_px = -(I.div(recoil_px * I.cos(angle_1024), 0x4000))
            oy_px = -(I.div(recoil_px * I.sin(angle_1024), 0x4000))
        else
            local rad = angle_1024 * TWO_PI / 1024.0
            local recoil = math.sin(r_ang * TWO_PI / 1024.0) * 8.0
            ox_px = -recoil * math.cos(rad)
            oy_px = -recoil * math.sin(rad)
        end
    end

    local hose = self:get_part("hose")
    if hose then
        hose:set_offset(ox_px, oy_px)
        hose:set_rotation(angle_1024 * 360.0 / 1024.0)
    end

    -- The shielding trails the boss's world position (boss_6.c:698-699: qWorldX/qWorldY + hoverTrail). During the
    -- fight that is the arena home point; once defeated the boss falls and bounces from wherever it was hit.
    local slot = self.trail[self.trail_idx]
    local anchor_x = self.defeated and self.x or self.origin_x
    local anchor_y = self.defeated and self.y or self.base_y
    local sx = anchor_x + (slot.x_q / 256.0)
    local sy = anchor_y + (slot.y_q / 256.0)
    local sl = self:get_part("shielding_l")
    local sr = self:get_part("shielding_r")
    if sl then sl:set_pos(sx, sy) end
    if sr then sr:set_pos(sx, sy) end
end

local function push_trail(self)
    self.trail[self.trail_idx].x_q = self.sway_x_q
    self.trail[self.trail_idx].y_q = self.sway_y_q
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

-- Exact GBA pinball launch (Boss6Ball_Create, boss_6.c:709-757)
local function spawn_ball(self)
    local I = sa3 and sa3.int
    for i = 1, MAX_BALLS do
        local b = self.balls[i]
        if not b.active then
            local angle_1024 = (math.floor(self.hose_aim + 0.5) - 256) % 1024
            local spd = 65 - (self.hp or 8)

            b.active = true
            b.deflected = false
            b.dying = false
            b.just_spawned = true
            b.angle = angle_1024
            b.spd = spd
            b.decel_frames = 12 -- 0xC in boss_6.c:739

            if I and I.cos and I.sin then
                local ca = I.cos(angle_1024)
                local sa = I.sin(angle_1024)
                b.x_q = I.q(self.origin_x) + self.sway_x_q + I.asr(ca, 1)
                b.y_q = I.q(self.base_y) + self.sway_y_q + I.asr(sa, 1)
                b.vx_q = I.asr(spd * ca, 8)
                b.vy_q = I.asr(spd * sa, 8)
                b.x = b.x_q / 256.0
                b.y = b.y_q / 256.0
                b.vx = b.vx_q / 256.0
                b.vy = b.vy_q / 256.0
            else
                local rad = angle_1024 * TWO_PI / 1024.0
                local ca = math.cos(rad)
                local sa = math.sin(rad)
                b.x = self.x + ca * 32.0
                b.y = self.y + sa * 32.0
                b.vx = (spd * ca) / 4.0
                b.vy = (spd * sa) / 4.0
                b.x_q = math.floor(b.x * 256.0 + 0.5)
                b.y_q = math.floor(b.y * 256.0 + 0.5)
                b.vx_q = math.floor(b.vx * 256.0 + 0.5)
                b.vy_q = math.floor(b.vy * 256.0 + 0.5)
            end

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
    local I = sa3 and sa3.int
    local wall_l = self.origin_x + WALL_LEFT_OFF
    local wall_r = self.origin_x + WALL_RIGHT_OFF
    local ceil_y = self.origin_y + CEIL_Y_OFF
    local pit_y = self.origin_y + PIT_Y_OFF
    local wall_l_q = math.floor(wall_l * 256)
    local wall_r_q = math.floor(wall_r * 256)
    local ceil_y_q = math.floor(ceil_y * 256)
    local pit_y_q = math.floor(pit_y * 256) - 1 -- 0x15FFF when origin_y == 160

    for i = 1, MAX_BALLS do
        local b = self.balls[i]
        if b.active then
            if b.just_spawned then
                -- GBA Boss6Ball_TaskFly (prio 0x2000) steps starting the frame AFTER spawn
                b.just_spawned = false
            elseif b.dying then
                -- Dying bounce-off arc (Boss6Ball_TaskFall, boss_6.c:1242-1258)
                b.vy_q = b.vy_q + 24
                b.x_q = b.x_q + b.vx_q
                b.y_q = b.y_q + b.vy_q
                b.x = b.x_q / 256.0
                b.y = b.y_q / 256.0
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
                    if I and I.cos and I.sin then
                        b.vx_q = I.asr(b.spd * I.cos(b.angle), 8)
                        b.vy_q = I.asr(b.spd * I.sin(b.angle), 8)
                    else
                        local rad = b.angle * TWO_PI / 1024.0
                        b.vx_q = math.floor((b.spd * math.cos(rad) * 64.0) + 0.5)
                        b.vy_q = math.floor((b.spd * math.sin(rad) * 64.0) + 0.5)
                    end
                end

                if b.hit_cd > 0 then
                    b.hit_cd = b.hit_cd - 1
                end

                b.x_q = b.x_q + b.vx_q
                b.y_q = b.y_q + b.vy_q

                -- Bounce off arena walls (0x544..0x65C) and ceiling (0xB8) (boss_6.c:789-810)
                local bounced = false
                if b.x_q <= wall_l_q and b.vx_q < 0 then
                    b.x_q = wall_l_q
                    b.vx_q = -b.vx_q
                    b.bounces = b.bounces + 1
                    bounced = true
                elseif b.x_q >= wall_r_q and b.vx_q > 0 then
                    b.x_q = wall_r_q
                    b.vx_q = -b.vx_q
                    b.bounces = b.bounces + 1
                    bounced = true
                end
                if b.y_q <= ceil_y_q and b.vy_q < 0 then
                    if not bounced then
                        b.bounces = b.bounces + 1
                    end
                    b.y_q = ceil_y_q
                    b.vy_q = -b.vy_q
                    bounced = true
                end
                if bounced then
                    self:play_sound("se.boss_6.shock") -- SFX_BOSS6_BALL_FLY
                end

                b.x = b.x_q / 256.0
                b.y = b.y_q / 256.0
                b.vx = b.vx_q / 256.0
                b.vy = b.vy_q / 256.0

                if b.y_q > pit_y_q then
                    despawn_ball(self, b)
                elseif b.bounces > 9 or self.defeated then
                    b.dying = true
                    b.hit_cd = 30
                else
                    -- Check attacking player (no Cheese!) to deflect pinball (Boss6Ball_CollidePlayer, boss_6.c:840-915)
                    local deflected_now = false
                    if b.hit_cd == 0 and self.check_attack_overlap then
                        local bx_i = I and I.i(b.x_q) or math.floor(b.x)
                        local by_i = I and I.i(b.y_q) or math.floor(b.y)
                        local attacker, is_cheese = self:check_attack_overlap(
                            bx_i - BALL_RADIUS, by_i - BALL_RADIUS,
                            bx_i + BALL_RADIUS, by_i + BALL_RADIUS,
                            false
                        )
                        if attacker and (is_cheese or ((not I or I.band(attacker.move_state or 0, 0x10) == 0) and attacker.anim_state ~= 0xF7)) then
                            b.deflected = true
                            b.hit_cd = 10 -- 0xA in boss_6.c:870
                            b.bounces = b.bounces + 1
                            deflected_now = true

                            local dx_i, dy_i
                            if is_cheese then
                                dx_i = math.floor(b.x - self.x)
                                dy_i = math.floor(b.y - self.y)
                            elseif I and attacker.x_q and attacker.y_q then
                                dx_i = I.i(attacker.x_q - b.x_q)
                                dy_i = I.i(attacker.y_q - b.y_q)
                            else
                                dx_i = math.floor(attacker.x - b.x)
                                dy_i = math.floor(attacker.y - b.y)
                            end

                            local aim_ang
                            if I and I.atan2_1024 and I.cos and I.sin then
                                aim_ang = I.atan2_1024(dy_i, dx_i) % 1024
                                local diff = angle_diff_1024(b.angle, aim_ang)
                                local d0 = b.angle - aim_ang
                                if diff < 0 then
                                    if d0 >= 0 then
                                        b.angle = aim_ang
                                    else
                                        b.angle = (b.angle - (aim_ang - b.angle)) % 1024
                                    end
                                else
                                    if d0 >= 0 then
                                        b.angle = (b.angle + d0) % 1024
                                    else
                                        b.angle = aim_ang
                                    end
                                end
                                b.vx_q = -I.asr(I.cos(b.angle) * b.spd, 8)
                                b.vy_q = -I.asr(I.sin(b.angle) * b.spd, 8)
                            else
                                aim_ang = math.floor((math.atan(dy_i, dx_i) * 1024.0 / TWO_PI) + 0.5) % 1024
                                local diff = angle_diff_1024(b.angle, aim_ang)
                                local d0 = b.angle - aim_ang
                                if diff < 0 then
                                    b.angle = (d0 >= 0) and aim_ang or ((2 * b.angle - aim_ang) % 1024)
                                else
                                    b.angle = (d0 >= 0) and ((2 * b.angle - aim_ang) % 1024) or aim_ang
                                end
                                local rad = b.angle * TWO_PI / 1024.0
                                b.vx_q = -math.floor((b.spd * math.cos(rad) * 64.0) + 0.5)
                                b.vy_q = -math.floor((b.spd * math.sin(rad) * 64.0) + 0.5)
                            end
                            b.vx = b.vx_q / 256.0
                            b.vy = b.vy_q / 256.0

                            if not is_cheese then
                                attacker.speed_x = -(attacker.speed_x or 0) * 0.5
                                attacker.speed_y = -(attacker.speed_y or 0) * 0.5
                                attacker.ground_speed = -(attacker.ground_speed or 0) * 0.5
                                if attacker.anim_state == 0xD4 and attacker.set_state then
                                    attacker:set_state("airborne_spin_ball")
                                end
                            end

                            local part = self:get_part(b.name)
                            if part then
                                part:set_anim("boss_6_ball", 1)
                            end
                            self:play_sound("se.boss_6.missile") -- SFX_BOSS6_BALL_HIT
                        end
                    end

                    -- Non-attacking player touching a ball takes damage (boss_6.c:913)
                    if not deflected_now and b.hit_cd == 0 and self.hurt_player then
                        local bx_i = I and I.i(b.x_q) or math.floor(b.x)
                        local by_i = I and I.i(b.y_q) or math.floor(b.y)
                        for pi = 1, #players do
                            local p = players[pi]
                            if p and not p.dead then
                                local hw = p.half_width or 8
                                local hh = p.half_height or 16
                                local px_i = (I and p.x_q) and I.i(p.x_q) or math.floor(p.x)
                                local py_i = (I and p.y_q) and I.i(p.y_q) or math.floor(p.y)
                                if (px_i + hw) >= (bx_i - BALL_RADIUS) and (px_i - hw) <= (bx_i + BALL_RADIUS)
                                    and (py_i + hh) >= (by_i - BALL_RADIUS) and (py_i - hh) <= (by_i + BALL_RADIUS) then
                                    self:hurt_player(p)
                                    break
                                end
                            end
                        end
                    end

                    -- Deflected ball hitting Egg Pinball cockpit damages the boss (boss_6.c:823-836)
                    if b.active and b.deflected and self.hurt_anim_timer == 0 and not self.defeated then
                        local bx_i = I and I.i(b.x_q) or math.floor(b.x)
                        local by_i = I and I.i(b.y_q) or math.floor(b.y)
                        local cx_i = math.floor(self.x)
                        local cy_i = math.floor(self.y)
                        local dx = bx_i - cx_i
                        local dy = by_i - cy_i
                        if dx >= -32 and dx <= 32 and dy >= -39 and dy <= 31 then
                            escape.spawn_explosion(self, dx, dy)
                            b.dying = true
                            b.vy_q = -0x180
                            b.vx_q = (b.x_q < I.q(self.x)) and -0x180 or 0x180
                            b.vx = b.vx_q / 256.0
                            b.vy = b.vy_q / 256.0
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

local function player_on_plat(p, pl_x, top_y, bot_y)
    if not p or p.dead or p.in_air or not p.standing_on_object then
        return false
    end
    local hw = p.half_width or 8
    local hh = p.half_height or 16
    if (p.x + hw) < (pl_x - 24) or (p.x - hw) > (pl_x + 22) then
        return false
    end
    local grav = p.gravity_flipped
    local foot_y = grav and (p.y - hh) or (p.y + hh)
    local surf_y = grav and bot_y or top_y
    return math.abs(foot_y - surf_y) <= 4
end

-- Whether any part of an outer platform (its solid box spans x -24..22, y -12..10) is inside the camera view.
local function platform_in_view(self, x_off, st)
    local cam = sa3.camera
    local x = self.origin_x + x_off
    local y = self.origin_y + PLAT_Y_OFF + st.drop
    return x + 22 >= cam.x and x - 24 <= cam.x + cam.view_width
        and y + 10 >= cam.y and y - 12 <= cam.y + cam.view_height
end

-- Exact GBA outer weight platforms (Boss6Platform_TaskUpdate, boss_6.c:958-1056)
local function update_platforms(self, players)
    local lx = self.origin_x + PLAT_L_X_OFF
    local rx = self.origin_x + PLAT_R_X_OFF
    local base_y = self.origin_y + PLAT_Y_OFF
    local active_combat = (self.state == "combat") and not self.defeated

    local plats = {
        { name = "platform_l", x = lx, st = self.plat_l },
        { name = "platform_r", x = rx, st = self.plat_r },
    }

    for k = 1, 2 do
        local pl = plats[k]
        local st = pl.st
        local was_on = st.occupied
        local top_y = base_y + st.drop - 12
        local bot_y = base_y + st.drop + 10
        local occupied = false
        for i = 1, #players do
            if player_on_plat(players[i], pl.x, top_y, bot_y) then
                occupied = true
                break
            end
        end
        st.occupied = occupied

        local grace = st.elevator_grace or 0
        if grace >= 2 then
            st.elevator_grace = grace - 1
        end

        if st.force_rise then
            -- boss_6.c:1022-1034: Boss6RidePlatform.command == 1000 pulls platforms back to top with standing players
            if st.drop > 0.0 then
                local step = math.min(6.0, st.drop)
                st.drop = st.drop - step
                for i = 1, #players do
                    local p = players[i]
                    if player_on_plat(p, pl.x, top_y, bot_y) then
                        p.y = p.y - step
                    end
                end
            end
        elseif (st.elevator_grace or 0) == 1 then
            -- boss_6.c:1007-1021: post-escape elevator mode (command == 1) lifts standing players up to -96 px
            if occupied then
                if st.drop > -96.0 then
                    local step = math.min(6.0, st.drop + 96.0)
                    st.drop = st.drop - step
                    for i = 1, #players do
                        local p = players[i]
                        if player_on_plat(p, pl.x, top_y, bot_y) then
                            p.y = p.y - step
                        end
                    end
                end
            elseif st.drop ~= 0.0 then
                if st.drop > 0.0 then
                    st.drop = math.max(0.0, st.drop - 6.0)
                else
                    st.drop = math.min(0.0, st.drop + 6.0)
                end
            end
        elseif active_combat then
            if occupied then
                if not was_on and st.drop == 0.0 then
                    st.grace = 60 -- 0x3C in boss_6.c:994
                end
                if st.grace > 0 then
                    st.grace = st.grace - 1
                elseif st.drop < 96.0 then
                    local old_drop = st.drop
                    local step = math.min(6.0, 96.0 - st.drop)
                    st.drop = st.drop + step
                    for i = 1, #players do
                        local p = players[i]
                        if player_on_plat(p, pl.x, base_y + old_drop - 12, base_y + old_drop + 10) then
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

-- Boss6_TaskIntroWaitDrop & co. keep the leader 48 px (0x30) inside the camera's current left and right limits
-- (boss_6.c:300-305). The left limit sweeps in with the trigger's pan, so the leader is pushed along with it; fixed
-- arena coordinates instead would teleport the leader past the rings before the arena the moment the boss spawns.
-- On the GBA the right limit stays at the trigger area's right edge (1632) for the whole entry, because its camera
-- never pans past the arena; a wider view stretches the camera's right limit further, so cap it there.
local ENTRY_CLAMP_INSET = 0x30
local TRIGGER_RIGHT_OFF = 140 -- 1492 + 140 = 1632, the boss trigger area's right edge

local function clamp_entry_players(self, players)
    local I = sa3 and sa3.int
    local cam = sa3.camera
    local min_x = cam.min_x + ENTRY_CLAMP_INSET
    local max_x = math.min(cam.max_x, self.origin_x + TRIGGER_RIGHT_OFF) - ENTRY_CLAMP_INSET
    local lead = players[1]
    if lead and not lead.dead then
        local px_i = (I and lead.x_q) and I.i(lead.x_q) or math.floor(lead.x)
        if px_i <= min_x then
            lead.x = min_x
            lead.speed_x = 0
        elseif px_i >= max_x then
            lead.x = max_x
            lead.speed_x = 0
        end
    end
end

-- y = 240 in Q24.8: the line both players must drop below before the arena locks (boss_6.c:335,353).
local DROP_LINE_Y_Q = 0xF000

local function has_dropped_into_arena(p)
    local y_q = p.y_q or math.floor(p.y * 256)
    return y_q > DROP_LINE_Y_Q
end

-- Boss6_TaskIntroWaitBothPlayers (boss_6.c:336-356): the camera locks only once the partner has
-- dropped into the arena too. Locking raises the camera's top limit to 184 (0xB8), and the engine's
-- player bounds clamp would pull a partner still up on the entry ledge (y ~129) straight down into
-- the solid wall block left of the drop shaft, where it is stuck for the whole fight.
local function partner_has_dropped(lead)
    local partner = lead.partner
    if partner == nil or partner.role == 0 then
        return true
    end
    return has_dropped_into_arena(partner)
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        self.origin_x = math.floor(self.x + 0.5) -- 1492 (worldX + 4)
        self.origin_y = math.floor(self.y + 0.5) -- 160 (worldY)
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
        self.sway_angle = 0 -- hoverPhase
        self.sway_x = 0.0
        self.sway_y = 0.0
        self.sway_x_q = 0
        self.sway_y_q = 0
        self.aim_angle = 0 -- hosePhase
        self.hose_aim = 0.0 -- hoseAngle
        self.fire_recoil = 0 -- ballRecoilTimer
        self.fire_cd = 0 -- ballLaunchTimer
        self.plat_l = { drop = 0.0, grace = 0, occupied = false, force_rise = false }
        self.plat_r = { drop = 0.0, grace = 0, occupied = false, force_rise = false }
        self.state = "wait_drop" -- wait_drop -> wait_partner -> intro (180f) -> combat

        self.trail = {}
        for i = 1, TRAIL_LEN do
            self.trail[i] = { x_q = 0, y_q = 0 }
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
                x_q = math.floor(self.x * 256),
                y_q = math.floor(self.y * 256),
                vx_q = 0,
                vy_q = 0,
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
                x_q = math.floor(self.x * 256),
                y_q = math.floor(self.y * 256),
                vx_q = 0,
                vy_q = 0,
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
        local players = get_players()
        local lead = players[1]
        local I = sa3 and sa3.int

        if self.defeated then
            apply_hit_flash(self, false)
            update_balls(self, players)
            update_platforms(self, players)
            -- The outer platforms stay solid through the whole defeat (Boss6Platform_TaskUpdate collides every
            -- frame, boss_6.c:960-1061), so players standing on one at the killing blow are carried back up
            -- instead of falling into the pit. After defeat this runs only the solid pass, never damage.
            self:check_player_hits()

            local st = self.defeat_stage
            if st == "bounce" then
                set_players_ignore_input(players, true)
                self.defeat_vy = self.defeat_vy + 0.125
                self.x = self.x + self.defeat_vx
                self.y = self.y + self.defeat_vy
                if self.x <= (self.origin_x - 92.0) and self.defeat_vx < 0 then
                    self.x = self.origin_x - 92.0
                    self.defeat_vx = -self.defeat_vx
                elseif self.x >= (self.origin_x + 78.0) and self.defeat_vx > 0 then
                    self.x = self.origin_x + 78.0
                    self.defeat_vx = -self.defeat_vx
                end

                local idx_start = ((self.defeat_timer % 2) == 1) and 1 or 2
                for k = idx_start, 4, 2 do
                    local delta = (k % 2 == 0) and -0x3E or 0x3E
                    self.defeat_angles[k] = (self.defeat_angles[k] + delta) % 1024
                    local ang = self.defeat_angles[k]
                    local ex = (I and I.cos) and I.asr(I.cos(ang) * 5, 12) or (math.cos(ang * TWO_PI / 1024.0) * 1.25)
                    local ey = (I and I.sin) and I.asr(I.sin(ang) * 5, 12) or (math.sin(ang * TWO_PI / 1024.0) * 1.25)
                    escape.spawn_effect_particle(self, 7, self.x + ex, self.y + ey, 0x200, ang, 0x14, 0)
                end
                if (self.defeat_timer % 64) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end

                push_trail(self)
                sync_boss_parts(self)

                self.defeat_timer = self.defeat_timer - 1
                if self.defeat_timer <= 0 or math.floor(self.y) > 460 then -- > 0x1CC
                    for _, name in ipairs({ "cockpit", "hose", "gemerl", "shielding_l", "shielding_r", "eggman" }) do
                        local pt = self:get_part(name)
                        if pt then pt:set_visible(false) end
                    end
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                    self.defeat_timer = 300 -- 0x12C
                    self.defeat_stage = "post_explode"
                end
            elseif st == "post_explode" then
                set_players_ignore_input(players, true)
                if self.defeat_timer > 0 then
                    self.defeat_timer = self.defeat_timer - 1
                    if self.defeat_timer == 240 then
                        self:screen_shake(0x800, 8, 0, -1, 0x91)
                        self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                    end
                    if self.defeat_timer <= 239 then
                        if (self.defeat_timer % 2) == 1 then
                            local ang = (gba_rand32() % 256) + 0x280
                            local rad = gba_rand32() % 48
                            local ex = (I and I.cos) and I.asr(I.cos(ang) * rad, 14) or (math.cos(ang * TWO_PI / 1024.0) * rad)
                            local ey = (I and I.sin) and I.asr(I.sin(ang) * rad, 14) or (math.sin(ang * TWO_PI / 1024.0) * rad)
                            local spd_q = ((rad % 4) * 256) + 0x400
                            escape.spawn_effect_particle(self, 7, (self.origin_x - 4) + ex, (self.origin_y + 208) + ey, spd_q, ang, 0x14, 0)
                        end
                        if (self.defeat_timer % 64) == 0 then
                            self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                        end
                    end
                else
                    self.defeat_stage = "escape"
                    self.y = self.y - 32.0
                    escape.start_escape(self, {
                        zone = 6,
                        exact_c = true,
                        explode_frames = 150,
                        rise_frames = 400,
                        flee_vx = 1.0,
                        flee_vy = 0.0,
                        use_world_exit = true,
                        gemerl_ox = 0,
                        gemerl_oy = 32,
                        unlock_add_x = 480,
                        unlock_max_y = 480,
                        unlock_min_y = 0,
                    })
                    -- Keep Cyber Track outer platforms visible while Eggman & Gemerl rise
                    for _, name in ipairs({ "platform_l", "platform_r" }) do
                        local pt = self:get_part(name)
                        if pt then
                            pt:set_visible(true)
                            pt:set_box("solid", { x1 = -24, y1 = -12, x2 = 22, y2 = 10, one_way = true })
                        end
                    end
                end
            elseif st == "escape" then
                if escape.tick_escape(self) then
                    set_players_ignore_input(players, false)
                    for _, name in ipairs({ "egg_mobile", "eggman", "gemerl" }) do
                        local pt = self:get_part(name)
                        if pt then pt:set_visible(false) end
                    end
                    self.plat_l.force_rise = false
                    self.plat_r.force_rise = false
                    self.plat_l.elevator_grace = 10
                    self.plat_r.elevator_grace = 10
                    -- Boss6_TaskDefeatRelease (boss_6.c:627-631): once the players are released the boss reports
                    -- the fight over (*bossPhase = 0) and the trigger opens the rest of the stage at once.
                    self.players_released = true
                    self:set_trigger_phase(0)
                    self.defeat_stage = "post_escape"
                end
            elseif st == "post_escape" then
                -- On the GBA the outer platforms are tasks of their own that outlive the boss. Here they are boss
                -- parts, so keep the boss until neither platform is on screen, at any view size.
                if not platform_in_view(self, PLAT_L_X_OFF, self.plat_l)
                    and not platform_in_view(self, PLAT_R_X_OFF, self.plat_r) then
                    self:destroy()
                end
            end
            return
        end

        local eg = self:get_part("eggman")

        -- Wait for the leader to drop into the arena (y > 240), then for the partner, before locking
        -- the camera & starting the intro
        -- (Boss6_TaskIntroWaitDrop -> Boss6_TaskIntroWaitBothPlayers -> Boss6_TaskIntroLockCamera,
        --  boss_6.c:313-382)
        if self.state == "wait_drop" or self.state == "wait_partner" then
            clamp_entry_players(self, players)
            update_platforms(self, players)
            self:check_player_hits()
            sync_boss_parts(self)

            if self.state == "wait_drop" then
                local trig_ready = (self.trigger_phase == nil or self.trigger_phase == 2)
                if trig_ready and lead and not lead.dead and has_dropped_into_arena(lead) then
                    self.state = "wait_partner"
                end
            end
            if self.state == "wait_partner" and lead and has_dropped_into_arena(lead)
                and partner_has_dropped(lead) then
                self:lock_arena(self.min_x, self.max_x, self.cam_min_y, self.cam_max_y)
                self:set_music("mus.vs.boss")
                self.state = "intro"
                self.state_timer = 0
            end
            return
        end

        -- GBA 180f intro taunt sequence (Boss6_TaskIntroTaunt, boss_6.c:400-424)
        if self.state == "intro" then
            self.state_timer = self.state_timer + 1
            if self.state_timer == 60 and eg then
                eg:set_anim("boss_6_eggman", 1)
            elseif self.state_timer == 120 and eg then
                eg:set_anim("boss_6_eggman", 0)
            elseif self.state_timer >= 180 then
                self.state = "combat"
                self.state_timer = 0
                -- GBA boss_6.c never calls Boss6_CollidePlayerWithCockpit during combat (no cockpit contact damage)
            end
            update_platforms(self, players)
            self:check_player_hits()
            sync_boss_parts(self)
            return
        end

        -- Active combat (Boss6_TaskFight, boss_6.c:413-460)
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
            self:play_sound("se.boss_6.beam") -- SFX_BOSS6_FIGHT
        end

        -- Pause movement for first 30f of the 180f hit timer (boss_6.c:453: invincibilityTimer < 0x96)
        if self.hurt_anim_timer < 150 then
            if self.fire_recoil == 0 then
                -- Aim hose back and forth (Boss6_UpdateHoseSway, boss_6.c:1191-1198)
                self.aim_angle = (self.aim_angle + 7) % 1024
                if I and I.sin and I.asr then
                    self.hose_aim = I.asr(I.sin(self.aim_angle), 7)
                    self.sway_angle = (self.sway_angle + 3) % 1024
                    self.sway_x_q = I.asr(I.sin(self.sway_angle) * 0x1F, 5)
                else
                    self.hose_aim = math.sin(self.aim_angle * TWO_PI / 1024.0) * 128.0
                    self.sway_angle = (self.sway_angle + 3) % 1024
                    self.sway_x_q = math.floor(math.sin(self.sway_angle * TWO_PI / 1024.0) * 62.0 * 256.0)
                end
                self.sway_y_q = 0
            else
                -- Firing recoil bob (Boss6_UpdateHover, boss_6.c:630-631)
                if I and I.sin and I.asr then
                    local bob1 = I.asr(I.sin((self.sway_angle * 4) % 1024) * 5, 6)
                    local bob2 = I.asr(I.sin((self.fire_recoil * 12) % 1024), 4)
                    self.sway_y_q = bob1 + bob2
                else
                    local bob1 = math.sin(((self.sway_angle * 4) % 1024) * TWO_PI / 1024.0) * 5.0
                    local bob2 = math.sin(((self.fire_recoil * 12) % 1024) * TWO_PI / 1024.0) * 4.0
                    self.sway_y_q = math.floor((bob1 + bob2) * 256.0)
                end
            end
            self.sway_x = self.sway_x_q / 256.0
            self.sway_y = self.sway_y_q / 256.0
        end

        self.x = self.origin_x + (self.sway_x_q / 256.0)
        self.y = self.base_y + (self.sway_y_q / 256.0)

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

    on_defeat = function(self)
        self.hurt_anim_timer = 0
        apply_hit_flash(self, false)
        set_players_ignore_input(get_players(), true)
        self.plat_l.force_rise = true
        self.plat_r.force_rise = true

        local prev_idx = ((self.trail_idx - 2) % TRAIL_LEN) + 1
        local curr_slot = self.trail[self.trail_idx]
        local prev_slot = self.trail[prev_idx]
        local I = sa3 and sa3.int
        if I and I.asr then
            self.defeat_vx = -(I.asr(curr_slot.x_q - prev_slot.x_q, 2)) / 256.0
        else
            self.defeat_vx = -((curr_slot.x_q - prev_slot.x_q) / 1024.0)
        end
        self.defeat_vy = -8.0

        self.x = self.origin_x + (self.sway_x_q / 256.0)
        self.y = self.base_y + (self.sway_y_q / 256.0)
        self.sway_x_q = 0
        self.sway_y_q = 0
        self.sway_x = 0.0
        self.sway_y = 0.0
        self.defeat_timer = 180 -- 0xB4
        self.defeat_angles = { 0, 0, 512, 512 }
        self.defeat_stage = "bounce"
        self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION

        if sa3 and sa3.camera then
            sa3.camera.max_y = self.cam_max_y
        end
    end,

    on_despawn = function(self)
        -- Only a boss removed mid-fight still holds the players; once released they may already be in the goal
        -- sequence, which sets its own input lock.
        if not self.players_released then
            set_players_ignore_input(get_players(), false)
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_6", def)
end

return def
