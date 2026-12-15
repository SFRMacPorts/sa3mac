-- Extra Boss: Ultimate Gemerl (Nonaggression) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_extra.c and final_boss_init.c.
-- Rule 12 item 5 & Rule 13 item 7: names "sonic" (Super Sonic) explicitly in Lua,
-- and handles disabled "sonic" cleanly by falling back to the active leader character.
--
-- GBA C sprites (Task_878_8081E74 / sub_878_80824F4 / sub_878_8082794 / sub_878_80851FC):
--   - core (body):      boss_extra_body (1277, var 0 closed / 1 transition / 2 open)
--                       -> gemerl_defeated (1287, var 0) on defeat, OAM order 10
--   - claw_1..4:        boss_extra_claw (1278, var 1 idle / 0 active) at 4 diagonal angles
--                       (45, 135, 225, 315 deg; tf.rotation = (angle - 225) % 360), OAM order 10
--   - arm_1_1..arm_4_6: 4 arms x 6 articulated boss_extra_arm_node (1279, var 0), OAM order 19
--   - spark_top/bot:    boss_extra_electric_spark (1284, var 0/1/2), OAM order 9
--   - hit flash:        120f ANIM_PALETTE_BOSS_EXTRA_A (palette_boss_extra_a / _a_2)
--   - charge flash:     540f (0x21C) ANIM_PALETTE_BOSS_EXTRA_C (palette_boss_extra_c.._c_10)
--   - defeat sequence:  120f flash -> 4 claws explode -> 6x4 arm rings explode (15f each)
--                       -> core radial bursts -> bldY 0..16 whiteout ending (boss_extra.c:2059-2204)
-- Note: Eggman ally is rendered by C gPlayers[PLAYER_2] (no duplicate eggman_assist part).

local LOOP_X0          = 256
local LOOP_X1          = 1280
local SCROLL_P1        = 4.2
local SCROLL_P2        = 5.6
local ARM_COUNT        = 4
local ARM_NODES        = 6
local REST_CLAW_RADIUS = 28.0 -- 0x1C in boss_extra.c:503-506
local INVULN_FRAMES    = 120  -- boss->unk14 = 120 in boss_extra.c:2204
local CHARGE_FLASH_LEN = 540  -- 0x21C in boss_extra.c:1522 (sub_8078DB0(0x505, 0, 0x21C, 1))
local CORE_HURTBOX     = { x1 = -22, y1 = -22, x2 = 22, y2 = 22 }
local CLAW_ATTACK_BOX  = { x1 = -16, y1 = -16, x2 = 16, y2 = 16 }
local DEG_TO_RAD       = math.pi / 180.0

-- 4 diagonal arm rest angles matching GBA sp0 = 0x80, 0x180, 0x280, 0x380
-- (1=bottom-right 45, 2=bottom-left 135, 3=top-left 225, 4=top-right 315).
local BASE_ARM_ANGLES = { 45.0, 135.0, 225.0, 315.0 }

-- 10-frame electric charge palette cycle (ANIM_PALETTE_BOSS_EXTRA_C = 0x505).
local CHARGE_PALETTES = {
    "palette_boss_extra_c",
    "palette_boss_extra_c_2",
    "palette_boss_extra_c_3",
    "palette_boss_extra_c_4",
    "palette_boss_extra_c_5",
    "palette_boss_extra_c_6",
    "palette_boss_extra_c_7",
    "palette_boss_extra_c_8",
    "palette_boss_extra_c_9",
    "palette_boss_extra_c_10",
}

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function is_nonaggression_stage()
    return sa3 and sa3.stage and sa3.stage.zone == 7 and sa3.stage.act == 2
end

local function get_view_size()
    local vw = (sa3 and sa3.camera and sa3.camera.view_width) or 240
    local vh = (sa3 and sa3.camera and sa3.camera.view_height) or 160
    return vw, vh
end

-- Resolve the hero character for the Extra Boss fight without hardcoding Sonic in C.
local function resolve_extra_hero_id()
    if sa3 and sa3.characters and sa3.characters.list then
        local roster = sa3.characters.list()
        for _, cid in ipairs(roster) do
            if cid == "sonic" then
                return "sonic"
            end
        end
        if #roster > 0 then
            return roster[1]
        end
    end
    return nil
end

local function set_all_boss_colors(self, pal_name)
    local core = self:get_part("core")
    if core then core:set_colors(pal_name) end
    for i = 1, ARM_COUNT do
        local claw = self:get_part("claw_" .. i)
        if claw then claw:set_colors(pal_name) end
        for j = 1, ARM_NODES do
            local node = self:get_part("arm_" .. i .. "_" .. j)
            if node then node:set_colors(pal_name) end
        end
    end
end

-- Exact GBA sub_8078DB0 flash engine:
--   - Hit/invuln flash (120f): toggles palette_boss_extra_a / palette_boss_extra_a_2
--   - Electric charge flash (540f): cycles palette_boss_extra_c.._c_10
local function update_palette_flashes(self, step_timers)
    local pal = nil
    local key = "off"

    if (self.hit_flash_timer or 0) > 0 then
        if step_timers then
            self.hit_flash_timer = self.hit_flash_timer - 1
            if (self.flash_qdelay or 0) > 0 then
                self.flash_qdelay = self.flash_qdelay - 160
            else
                self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
                self.flash_phase = not self.flash_phase
            end
        end
        if self.hit_flash_timer > 0 then
            pal = self.flash_phase and "palette_boss_extra_a" or "palette_boss_extra_a_2"
            key = self.flash_phase and "hit_a" or "hit_b"
        end
    end

    if (self.charge_flash_timer or 0) > 0 then
        if step_timers then
            self.charge_flash_timer = self.charge_flash_timer - 1
            self.charge_flash_idx = ((self.charge_flash_idx or 0) + 1)
        end
        if pal == nil and self.charge_flash_timer > 0 then
            local frame = (math.floor((self.charge_flash_idx or 0) / 3) % #CHARGE_PALETTES) + 1
            pal = CHARGE_PALETTES[frame]
            key = "chg_" .. frame
        end
    end

    if self.flash_applied ~= key then
        self.flash_applied = key
        set_all_boss_colors(self, pal)
    end
end

-- Place claw i and its 6 articulated arm nodes along a diagonal/curved segment.
-- Matching GBA boss_extra.c:526-552, 816-956:
--   tf->rotation = (angle - 0x280) & 0x3FF -> (angle_deg - 225) % 360.
local function pose_arm(self, i, angle_deg, radius, curve_deg, claw_rot_deg)
    local arm = self.arms[i]
    local rad = angle_deg * DEG_TO_RAD
    local cx = math.cos(rad) * radius
    local cy = math.sin(rad) * radius

    arm.angle = angle_deg
    arm.radius = radius
    arm.cx = cx
    arm.cy = cy

    -- Articulate the 6 arm nodes between the core shoulder and the claw tip
    local bend = curve_deg or 0.0
    local extend = math.max(0.0, radius - REST_CLAW_RADIUS)
    for j = 1, ARM_NODES do
        local t = j / (ARM_NODES + 1)
        local nx, ny
        if extend <= 1.0 then
            -- Retracted against shell: tuck nodes neatly inside shoulder radius
            nx = cx * (t * 0.65)
            ny = cy * (t * 0.65)
        else
            local seg_angle = (angle_deg + bend * math.sin(t * math.pi)) * DEG_TO_RAD
            local seg_r = (REST_CLAW_RADIUS * 0.45) + (radius - REST_CLAW_RADIUS * 0.45) * t
            nx = math.cos(seg_angle) * seg_r
            ny = math.sin(seg_angle) * seg_r
        end
        arm.nodes[j].ox = nx
        arm.nodes[j].oy = ny
        local np = self:get_part("arm_" .. i .. "_" .. j)
        if np then
            np:set_offset(nx, ny)
        end
    end

    local claw = self:get_part("claw_" .. i)
    if claw then
        local rot_deg = ((claw_rot_deg or angle_deg) - 225.0) % 360.0
        claw:set_offset(cx, cy)
        claw:set_rotation(rot_deg)
    end
end

local function set_all_claw_anim(self, variant)
    for i = 1, ARM_COUNT do
        local claw = self:get_part("claw_" .. i)
        if claw then
            claw:set_anim("boss_extra_claw", variant)
        end
    end
end

local function set_sparks_visible(self, visible, variant)
    local st = self:get_part("spark_top")
    local sb = self:get_part("spark_bot")
    local arm_tl = self.arms and self.arms[3]
    local arm_bl = self.arms and self.arms[2]
    if st then
        if variant ~= nil then st:set_anim("boss_extra_electric_spark", variant) end
        if arm_tl then st:set_offset(arm_tl.cx - 14, arm_tl.cy + 4) end
        st:set_visible(visible)
    end
    if sb then
        if variant ~= nil then sb:set_anim("boss_extra_electric_spark", variant) end
        if arm_bl then sb:set_offset(arm_bl.cx - 14, arm_bl.cy - 4) end
        sb:set_visible(visible)
    end
end

local function set_core_vulnerable(self, open)
    self.core_open = open
    local core = self:get_part("core")
    if core then
        core:set_box("hurtbox", open and CORE_HURTBOX or nil)
    end
end

local function stop_shield_sound(self)
    self:stop_sound("se.extra_boss.shield")
end

local function start_shield_sound(self)
    self:stop_sound("se.extra_boss.shield")
    self:play_sound("se.extra_boss.shield")
end

local function open_shell(self)
    self.state = "open"
    self.state_timer = 0
    stop_shield_sound(self)
    set_core_vulnerable(self, true)
    self:play_sound("se.extra_boss_open")
    local core = self:get_part("core")
    if core then core:set_anim("boss_extra_body", 1) end
    set_sparks_visible(self, false)
end

local function spawn_defeat_blast(self, ox, oy, anim_name, life)
    self:spawn_projectile({
        screen_relative = true,
        x = self.screen_x + ox,
        y = self.screen_y + oy,
        vx = 0,
        vy = 0,
        radius = 0,
        life = life or 24,
        damage = false,
        anim = anim_name or "boss_extra_missile_explosion",
    })
end

local def = {
    style = "autorun",
    hp = 12, -- 12 Normal / 10 Easy (boss_extra.c:103-107)
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.ex_boss",
    pinch_music = "mus.vs.ex_boss_pinch",
    track = { loop_x0 = LOOP_X0, loop_x1 = LOOP_X1 },

    on_intro = function(self)
        local vw, vh = get_view_size()
        self.timer = 0
        self.state_timer = 0
        self.hit_count = 0
        self.defeat_timer = 0
        self.defeat_stage = nil
        self.defeat_ring = ARM_NODES
        self.hit_flash_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.charge_flash_timer = 0
        self.charge_flash_idx = 0
        self.flash_applied = "off"
        self.ring_countdown = 60 -- 1 ring per second (TIME(0, 1))
        self.cam_unfrozen = false
        self.hero_id = resolve_extra_hero_id()
        self.core_open = false
        self.close_trans_timer = 0
        self.core_rot = 0.0
        self.lunge_arm = 3
        self.phase2_entered = false
        self.state = "closed" -- closed -> open / arm_lunge -> electric -> (phase 2: center_core) -> closed
        self.is_nonaggression = is_nonaggression_stage()

        self.pinch_hp = is_easy_mode() and 5 or 6
        if is_easy_mode() and self.hp == 12 then
            self.hp = 10
        end

        -- On vanilla ACT_NONAGGRESSION, C camera.c scrolls & wraps at 0xA50 once unk50 bit 0 clears.
        -- On custom mod stages, drive scrolling & looping via mod_bosses autorun primitives.
        if not self.is_nonaggression then
            sa3.bosses.set_loop_region(LOOP_X0, LOOP_X1)
            self:set_scroll(SCROLL_P1)
            self:set_autorun({
                scroll_speed = SCROLL_P1,
                min_screen_x = 20,
                max_screen_x = math.max(120, vw - 60),
                fall_behind_x = -16,
                fly = true,
            })
        end

        -- Right-side placement (DISPLAY_WIDTH - 40, DISPLAY_CENTER_Y; boss_extra.c:255)
        self.cur_sx = vw - 44
        self.cur_sy = math.floor(vh * 0.5)
        self:set_screen_pos(self.cur_sx, self.cur_sy)
        self:set_music("mus.vs.ex_boss")

        -- 4 diagonal articulated arms (strc10C[4] + strc16C[4][6], boss_extra.c:503-560)
        self.arms = {}
        for i = 1, ARM_COUNT do
            local ang = BASE_ARM_ANGLES[i]
            self.arms[i] = {
                angle = ang,
                radius = REST_CLAW_RADIUS,
                cx = 0,
                cy = 0,
                nodes = {},
            }
            for j = 1, ARM_NODES do
                self.arms[i].nodes[j] = { ox = 0, oy = 0 }
                self:add_part("arm_" .. i .. "_" .. j, {
                    anim = "boss_extra_arm_node",
                    variant = 0,
                    ox = 0,
                    oy = 0,
                    oam_order = 19,
                    priority = 1,
                })
            end
        end

        -- Ultimate Gemerl central body/core (hurtbox GATED on shell-open state)
        self:add_part("core", {
            anim = "boss_extra_body",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 10,
            priority = 1,
        })

        -- 4 diagonal claws (ANIM_BOSS_EXTRA_CLAW, OAM order 10, rotated by (angle - 225) deg)
        for i = 1, ARM_COUNT do
            self:add_part("claw_" .. i, {
                anim = "boss_extra_claw",
                variant = 1,
                ox = 0,
                oy = 0,
                attack = CLAW_ATTACK_BOX,
                oam_order = 10,
                priority = 1,
            })
            pose_arm(self, i, BASE_ARM_ANGLES[i], REST_CLAW_RADIUS, 0.0, BASE_ARM_ANGLES[i])
        end

        -- Dual electric plasma spark fields (ANIM_BOSS_EXTRA_ELECTRIC_SPARK, OAM order 9)
        self:add_part("spark_top", {
            anim = "boss_extra_electric_spark",
            variant = 0,
            ox = -32,
            oy = -16,
            visible = false,
            oam_order = 9,
            priority = 1,
        })
        self:add_part("spark_bot", {
            anim = "boss_extra_electric_spark",
            variant = 0,
            ox = -32,
            oy = 16,
            flip_v = true,
            visible = false,
            oam_order = 9,
            priority = 1,
        })

        -- Feed rings ahead on custom stages (Nonaggression stage provides rings via stage/Eggman)
        if not self.is_nonaggression then
            self:spawn_rings({
                every = 85,
                pattern = "wave",
                count = 5,
                spacing = 24,
                y = math.floor(vh * 0.5),
                ahead = 28,
                anim = "ring",
            })
        end
    end,

    on_update = function(self)
        local vw, vh = get_view_size()

        -- Clear gCamera.unk50 &= ~1 once StageIntro finishes (sa3.stage.state == 3, boss_extra.c:160-163)
        if not self.cam_unfrozen then
            if sa3 and sa3.stage and sa3.stage.state == 3 then
                if self.clear_camera_freeze then
                    self:clear_camera_freeze()
                end
                self.cam_unfrozen = true
                self.ring_countdown = 60
            else
                self.cur_sx = vw - 44
                self.cur_sy = math.floor(vh * 0.5)
                self:set_screen_pos(self.cur_sx, self.cur_sy)
                return
            end
        end

        self.timer = self.timer + 1
        self.state_timer = self.state_timer + 1

        -- GBA 4-arm sequential defeat explosion + bldY whiteout ending (boss_extra.c:2010-2140)
        if self.defeated then
            update_palette_flashes(self, true)
            self.defeat_timer = self.defeat_timer + 1

            -- Drift smoothly toward upper-right while exploding
            self.cur_sx = self.cur_sx + ((vw * 0.68) - self.cur_sx) * 0.03
            self.cur_sy = self.cur_sy + ((vh * 0.48) - self.cur_sy) * 0.03
            self:set_screen_pos(self.cur_sx, self.cur_sy)

            if self.defeat_stage == "invuln" then
                if self.defeat_timer >= 60 then
                    self.defeat_stage = "explode_claws"
                    self.defeat_timer = 0
                end
            elseif self.defeat_stage == "explode_claws" then
                -- sub_878_80851FC(boss, 1): explode all 4 claws simultaneously
                self:play_sound("se.boss_explosion")
                self:screen_shake(0x800, 0x10, 0x20)
                for i = 1, ARM_COUNT do
                    local arm = self.arms[i]
                    spawn_defeat_blast(self, arm.cx, arm.cy, "boss_extra_missile_explosion", 24)
                    local claw = self:get_part("claw_" .. i)
                    if claw then claw:set_visible(false) end
                end
                self.defeat_stage = "explode_arms"
                self.defeat_ring = ARM_NODES
                self.defeat_timer = 0
            elseif self.defeat_stage == "explode_arms" then
                -- sub_878_80851FC(boss, 10 + ring): explode all 4 arms ring-by-ring every 15f
                if self.defeat_timer >= 15 then
                    self.defeat_timer = 0
                    local ring = self.defeat_ring
                    self:play_sound("se.boss_explosion")
                    self:screen_shake(0x600, 0x10, 0x14)
                    for i = 1, ARM_COUNT do
                        local arm = self.arms[i]
                        local node = arm.nodes[ring]
                        local bx = (node and node.ox) or (math.cos(BASE_ARM_ANGLES[i] * DEG_TO_RAD) * 24)
                        local by = (node and node.oy) or (math.sin(BASE_ARM_ANGLES[i] * DEG_TO_RAD) * 24)
                        spawn_defeat_blast(self, bx, by, "boss_extra_missile_explosion", 22)
                        local np = self:get_part("arm_" .. i .. "_" .. ring)
                        if np then np:set_visible(false) end
                    end
                    self.defeat_ring = ring - 1
                    if self.defeat_ring < 1 then
                        self.defeat_stage = "core_burst"
                        self.defeat_timer = 0
                    end
                end
            elseif self.defeat_stage == "core_burst" then
                -- case 1020 -> 2000: rapid radial core explosions before bldY whiteout
                if self.defeat_timer % 4 == 0 then
                    local ang = (self.defeat_timer * 1.9)
                    local dist = 10 + ((self.defeat_timer * 13) % 34)
                    spawn_defeat_blast(self, math.cos(ang) * dist, math.sin(ang) * dist, "explosion_1273", 30)
                end
                if self.defeat_timer % 32 == 0 then
                    self:play_sound("se.boss_explosion")
                    self:screen_shake(0x700, 0x10, 0x18)
                end
                if self.defeat_timer >= 96 then
                    self.hit_flash_timer = 0
                    self.charge_flash_timer = 0
                    update_palette_flashes(self, false)
                    if self.trigger_extra_ending then
                        self:trigger_extra_ending()
                    end
                    self:destroy()
                end
            end
            return
        end

        -- 1-ring/second Super Sonic drain & 0-ring death (sub_878_8081EFC, boss_extra.c:183-222)
        if self.is_nonaggression and sa3 and sa3.stage and sa3.stage.state == 3 then
            local p1 = sa3.player(0)
            if p1 and not p1.dead then
                if (sa3.stage.rings or 0) <= 0 then
                    if self.kill_nonaggression_players then
                        self:kill_nonaggression_players()
                    end
                    return
                end
                self.ring_countdown = self.ring_countdown - 1
                if self.ring_countdown <= 0 then
                    self.ring_countdown = 60
                    sa3.stage.rings = math.max(0, sa3.stage.rings - 1)
                    if sa3.stage.rings <= 0 then
                        if self.kill_nonaggression_players then
                            self:kill_nonaggression_players()
                        end
                        return
                    end
                end
            end
        end

        update_palette_flashes(self, true)

        local pinch = (self.phase >= 2)
        local core = self:get_part("core")

        -- Target screen-space hover position:
        -- Phase 1 / normal states hover on right side; Phase 2 center_core moves to screen center (unk1[0] == 6)!
        local target_sx, target_sy
        if self.state == "center_core" then
            target_sx = math.floor(vw * 0.52) + math.sin(self.state_timer * 0.04) * 14
            target_sy = math.floor(vh * 0.5) + math.cos(self.state_timer * 0.05) * 12
        else
            local base_sx = math.max(140, vw - 44)
            local base_sy = math.floor(vh * 0.5)
            local amp_y = math.min(26, math.max(16, math.floor(vh * 0.16)))
            target_sx = base_sx + math.sin(self.timer * (pinch and 0.055 or 0.038)) * 16
            target_sy = base_sy + math.cos(self.timer * (pinch and 0.07 or 0.05)) * amp_y
        end
        self.cur_sx = self.cur_sx + (target_sx - self.cur_sx) * 0.12
        self.cur_sy = self.cur_sy + (target_sy - self.cur_sy) * 0.12
        self:set_screen_pos(self.cur_sx, self.cur_sy)
        local sx, sy = self.cur_sx, self.cur_sy

        -- Default 4 diagonal arms gently breathing at 45/135/225/315 deg
        local breath = math.sin(self.timer * 0.08) * 3.0
        local arm_angles = { 45.0, 135.0, 225.0, 315.0 }
        local arm_radii  = {
            REST_CLAW_RADIUS + breath,
            REST_CLAW_RADIUS + breath,
            REST_CLAW_RADIUS + breath,
            REST_CLAW_RADIUS + breath,
        }
        local arm_curves = { 0.0, 0.0, 0.0, 0.0 }
        local arm_rots   = { 45.0, 135.0, 225.0, 315.0 }

        if self.state == "closed" then
            -- Shell closed: core hurtbox disabled! Throwing Eggman cracks the shell open immediately.
            if self.state_timer == 1 then
                start_shield_sound(self)
                set_core_vulnerable(self, false)
                if core then
                    core:set_anim("boss_extra_body", (self.close_trans_timer > 0) and 1 or 0)
                    core:set_rotation(0)
                end
                set_all_claw_anim(self, 1)
                set_sparks_visible(self, false)
            end
            if self.close_trans_timer > 0 then
                self.close_trans_timer = self.close_trans_timer - 1
                if self.close_trans_timer == 0 and core then
                    core:set_anim("boss_extra_body", 0)
                end
            end

            -- Eggman-throw shell-break mechanic (sub_878_80867FC(boss, 0))
            if self.check_extra_eggman_hit and self:check_extra_eggman_hit("core") then
                open_shell(self)
            elseif self.state_timer == 28 or (pinch and self.state_timer == 56) then
                self:play_sound("se.extra_boss.missile")
                self:spawn_projectile({
                    screen_relative = true,
                    x = sx - 24,
                    y = sy - 18,
                    vx = -3.4,
                    vy = -0.55,
                    radius = 9,
                    life = 120,
                    anim = "boss_extra_missile",
                })
                self:spawn_projectile({
                    screen_relative = true,
                    x = sx - 24,
                    y = sy + 18,
                    vx = -3.4,
                    vy = 0.55,
                    radius = 9,
                    life = 120,
                    anim = "boss_extra_missile",
                })
                if pinch then
                    self:spawn_projectile({
                        screen_relative = true,
                        x = sx - 26,
                        y = sy,
                        vx = -4.0,
                        vy = 0,
                        radius = 9,
                        life = 120,
                        anim = "boss_extra_missile",
                    })
                end
            elseif self.state_timer >= (pinch and 90 or 115) then
                if not self.is_nonaggression then
                    open_shell(self)
                elseif pinch and not self.phase2_entered then
                    -- First cycle in Phase 2 transitions into GBA center-core star form (unk1[0] == 6)
                    self.phase2_entered = true
                    self.state = "center_core"
                    self.state_timer = 0
                    stop_shield_sound(self)
                    set_all_claw_anim(self, 0)
                    self:play_sound("se.extra_boss.attack_1")
                else
                    self.state = "arm_lunge"
                    self.state_timer = 0
                    self.lunge_arm = (self.lunge_arm == 3) and 2 or 3
                    stop_shield_sound(self)
                    set_all_claw_anim(self, 0)
                    self:play_sound("se.extra_boss.attack_1")
                end
            end

        elseif self.state == "arm_lunge" then
            -- Extend one forward diagonal arm with all 6 articulated segments toward Super Sonic (boss_extra.c:1140-1240)
            local li = self.lunge_arm
            local t = self.state_timer
            local ext = 0.0
            if t < 24 then
                ext = (t / 24.0) * 84.0
            elseif t < 50 then
                ext = 84.0
            elseif t < 74 then
                ext = ((74 - t) / 24.0) * 84.0
            end
            local lunge_ang = (li == 3) and 195.0 or 165.0
            arm_angles[li] = lunge_ang
            arm_radii[li] = REST_CLAW_RADIUS + ext
            arm_curves[li] = (li == 3) and -16.0 or 16.0
            arm_rots[li] = 180.0

            if self.check_extra_eggman_hit and self:check_extra_eggman_hit("core") then
                open_shell(self)
            elseif t == 32 then
                self:play_sound("se.extra_boss.laser")
                local ax = sx + math.cos(lunge_ang * DEG_TO_RAD) * (REST_CLAW_RADIUS + ext)
                local ay = sy + math.sin(lunge_ang * DEG_TO_RAD) * (REST_CLAW_RADIUS + ext)
                self:spawn_projectile({
                    screen_relative = true,
                    x = ax - 10,
                    y = ay,
                    vx = pinch and -4.8 or -3.8,
                    vy = 0,
                    radius = 10,
                    life = 100,
                    anim = "boss_extra_electric_spark",
                })
            elseif t >= 76 then
                self.state = "electric"
                self.state_timer = 0
                set_core_vulnerable(self, false)
                self.charge_flash_timer = CHARGE_FLASH_LEN -- 540f (0x21C) palette_boss_extra_c flash
                self:play_sound("se.extra_boss.charge")
                set_sparks_visible(self, true, 0)
            end

        elseif self.state == "open" then
            -- Shell open: core hurtbox is active so Super Sonic's dash attack can strike it!
            local spread = math.sin(self.state_timer * 0.14) * 14.0
            for i = 1, ARM_COUNT do
                arm_radii[i] = REST_CLAW_RADIUS + 14.0 + spread
                arm_curves[i] = (i == 1 or i == 3) and 10.0 or -10.0
            end
            if self.state_timer == 6 then
                if core then core:set_anim("boss_extra_body", 2) end
                set_all_claw_anim(self, 0)
            elseif self.state_timer >= (pinch and 80 or 100) then
                self.state = "electric"
                self.state_timer = 0
                set_core_vulnerable(self, false)
                self.charge_flash_timer = CHARGE_FLASH_LEN
                self:play_sound("se.extra_boss.charge")
                if core then core:set_anim("boss_extra_body", 1) end
                set_sparks_visible(self, true, 0)
            end

        elseif self.state == "electric" then
            -- Electric spark charge (540f 0x505 palette flash) -> plasma laser sweep (boss_extra.c:1443-1527)
            set_core_vulnerable(self, false)
            arm_angles[2] = 152.0
            arm_angles[3] = 208.0
            arm_radii[2] = REST_CLAW_RADIUS + 18.0
            arm_radii[3] = REST_CLAW_RADIUS + 18.0
            arm_rots[2] = 180.0
            arm_rots[3] = 180.0

            if self.state_timer == 6 then
                if core then core:set_anim("boss_extra_body", 0) end
            elseif self.state_timer == 16 then
                set_sparks_visible(self, true, 1)
            elseif self.state_timer == 30 then
                set_sparks_visible(self, true, 2)
                set_all_claw_anim(self, 0)
                self:play_sound("se.extra_boss.laser")
                self:screen_shake(0x500, 0x10, 0x14)
                local beam_v = pinch and -5.0 or -4.0
                self:spawn_projectile({
                    screen_relative = true,
                    x = sx - 28,
                    y = sy,
                    vx = beam_v,
                    vy = 0,
                    radius = 12,
                    life = 100,
                    anim = "boss_extra_electric_spark",
                })
                if pinch then
                    for _, vy in ipairs({ -1.35, 1.35 }) do
                        self:spawn_projectile({
                            screen_relative = true,
                            x = sx - 28,
                            y = sy,
                            vx = beam_v * 0.85,
                            vy = vy,
                            radius = 10,
                            life = 100,
                            anim = "boss_extra_electric_spark",
                        })
                    end
                end
            elseif self.state_timer >= (pinch and 58 or 72) then
                set_sparks_visible(self, false)
                if pinch then
                    self.state = "center_core"
                    self.state_timer = 0
                    self:play_sound("se.extra_boss.attack_1")
                else
                    self.state = "closed"
                    self.state_timer = 0
                end
            end

        elseif self.state == "center_core" then
            -- GBA Phase 2 center-core star form (unk1[0] == 6, boss_extra.c:262-270, 960-1035):
            -- Moves to center of viewport, spins core & extends all 4 articulated diagonal arms!
            local t = self.state_timer
            self.core_rot = (self.core_rot + 3.0) % 360.0
            if core then
                core:set_rotation(self.core_rot)
            end
            local ext
            if t < 30 then
                ext = (t / 30.0) * 44.0
            elseif t < 110 then
                ext = 44.0 + math.sin((t - 30) * 0.12) * 8.0
            else
                ext = math.max(0.0, ((140 - t) / 30.0) * 44.0)
            end
            for i = 1, ARM_COUNT do
                local ang = (BASE_ARM_ANGLES[i] + self.core_rot) % 360.0
                arm_angles[i] = ang
                arm_radii[i] = REST_CLAW_RADIUS + ext
                arm_curves[i] = 18.0
                arm_rots[i] = ang
            end

            -- Eggman throw can still crack the shell during Phase 2 center-core form!
            if self.check_extra_eggman_hit and self:check_extra_eggman_hit("core") then
                if core then core:set_rotation(0) end
                open_shell(self)
            elseif t == 40 or t == 80 then
                self:play_sound("se.extra_boss.missile")
                for i = 1, ARM_COUNT do
                    local rad = arm_angles[i] * DEG_TO_RAD
                    local r = arm_radii[i]
                    self:spawn_projectile({
                        screen_relative = true,
                        x = sx + math.cos(rad) * r,
                        y = sy + math.sin(rad) * r,
                        vx = math.cos(rad) * 2.8 - 1.2,
                        vy = math.sin(rad) * 2.4,
                        radius = 9,
                        life = 110,
                        anim = "boss_extra_missile",
                    })
                end
            elseif t >= 140 then
                if core then core:set_rotation(0) end
                self.state = "closed"
                self.state_timer = 0
            end
        end

        for i = 1, ARM_COUNT do
            pose_arm(self, i, arm_angles[i], arm_radii[i], arm_curves[i], arm_rots[i])
        end
        if self.state == "electric" then
            set_sparks_visible(self, true, nil)
        end

        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hit_flash_timer = INVULN_FRAMES -- 120f white hit flash (boss_extra.c:2204)
        self.flash_qdelay = 0
        self.flash_phase = false
        update_palette_flashes(self, true)
        self:play_sound("se.super_attack")
        self:screen_shake(0x700, 0x10, 0x18)
        -- Shell closes after taking a core hit (6-frame var 1 transition -> var 0, boss_extra.c:461-473)
        if not self.defeated then
            self.state = "closed"
            self.state_timer = 0
            self.close_trans_timer = 6
            set_core_vulnerable(self, false)
        end
        if self.hp ~= nil and self.hp > 0 and self.hp <= (self.pinch_hp or 6) and (self.phase or 1) < 2 then
            self:set_phase(2)
            if not self.is_nonaggression then
                self:set_scroll(SCROLL_P2, 0.05, SCROLL_P2)
            end
            self:set_music("mus.vs.ex_boss_pinch")
        end
    end,

    on_mp_sync = function(self, cmd, val)
        if (cmd == 5 or cmd == 6) and self.state == "closed" then
            open_shell(self)
        end
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.extra_boss.attack_1")
    end,

    on_fall_behind = function(self, player)
        if player and player.set_state then
            player:set_state("autorun_hurt")
        end
    end,

    on_defeat = function(self)
        stop_shield_sound(self)
        if self.clear_projectiles then
            self:clear_projectiles()
        end
        set_core_vulnerable(self, false)
        set_sparks_visible(self, false)

        self.defeat_stage = "invuln"
        self.defeat_timer = 0
        self.defeat_ring = ARM_NODES
        self.charge_flash_timer = 0
        self.hit_flash_timer = INVULN_FRAMES

        local core = self:get_part("core")
        if core then
            core:set_rotation(0)
            core:set_anim("gemerl_defeated", 0)
            core:set_box("hurtbox", nil)
        end
        -- Keep all 4 claws and 24 arm nodes visible for sequential GBA defeat explosions (boss_extra.c:2111-2140)
        for i = 1, ARM_COUNT do
            local claw = self:get_part("claw_" .. i)
            if claw then
                claw:set_box("attack", nil)
                claw:set_visible(true)
            end
            for j = 1, ARM_NODES do
                local np = self:get_part("arm_" .. i .. "_" .. j)
                if np then np:set_visible(true) end
            end
        end
        self:play_sound("se.boss_explosion")
        self:screen_shake(0xA00, 0x10, 0x40)
    end,

    on_despawn = function(self)
        stop_shield_sound(self)
        self.hit_flash_timer = 0
        self.charge_flash_timer = 0
        if sa3 and sa3.bosses and sa3.bosses.clear_loop_region then
            sa3.bosses.clear_loop_region()
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_extra", def)
end

return def
