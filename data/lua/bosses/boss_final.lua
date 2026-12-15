-- Final Boss: Hyper Egg Robo (Altar Emerald) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_final.c.
--
-- GBA C visuals (Task_358_HyperEggRoboInit / Task_358_807BC04 / sub_358_807BCCC):
--   - BG0 body:     TM_HYPER_EGGROBO via boss:init_bg0_hyper_eggrobo / set_bg0_scroll (BG pal rows 14..15)
--   - core_glass:   boss_final_glass (1266, var 0), OAM order 22
--   - eggman:       boss_final_eggman (1267, var 0 idle / 1 laugh / 2 hit / 3 shock), OAM order 22
--   - hand_l:       boss_final_hand (1265, var 0 idle / 1 open / 2 slam / 3 fist / 4 charge / 5 palm), OAM order 20
--   - hand_r:       boss_final_hand (1265, var 6 idle / 7 open / 8 slam / 9 fist / 10 charge / 11 palm), OAM order 20
--   - plat_1..4:    boss_7_wide_platform (959, var 0), OAM order 20 at x=1567+i*59, y=204 (falling to 244)
--   - projectiles:  boss_final_proj (1264, var 0), boss_final_explosion (1270, var 0)
--   - hit flash:    120f (0x78) OBJ palette flash (0x4F4, palette_boss_final_a) + BG0 body palette flash (0x4F5)

local escape = require("bosses/eggman_escape")

local PLATFORM_COUNT    = 4
local PLAT_REST_Y_OFF   = 54.0   -- 150 + 54 = 204 (0xCC; top surface ~184)
local PLAT_FALL_Y_OFF   = 94.0   -- 150 + 94 = 244 (0xF4)
local BODY_TARGET_Y_OFF = 2.0    -- 150 + 2 = 152 (0x98)
local BODY_START_Y_OFF  = 202.0  -- 150 + 202 = 352 (0x160)
local INVULN_FRAMES     = 120    -- 0x78 in boss_final.c:2950 (boss->unk14)
local BG0_PAL_START     = 224    -- TM_HYPER_EGGROBO uses BG palette rows 14 & 15 (224..255)
local BG0_PAL_COUNT     = 32

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function capture_bg0_palettes(self)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.get_bg_color) then
        return
    end
    local saved = {}
    for i = 0, BG0_PAL_COUNT - 1 do
        saved[i] = fx.get_bg_color(BG0_PAL_START + i)
    end
    self.bg0_saved_pal = saved
end

local function set_bg0_flash_state(self, flash_on)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.set_bg_color and self.bg0_saved_pal) then
        return
    end
    if flash_on then
        if fx.apply_bg_color_list and sa3 and sa3.colors and sa3.colors.get and sa3.colors.get("palette_boss_final_a") then
            fx.apply_bg_color_list(BG0_PAL_START, "palette_boss_final_a")
            fx.apply_bg_color_list(BG0_PAL_START + 16, "palette_boss_final_a")
        else
            for i = 0, BG0_PAL_COUNT - 1 do
                if (i % 16) ~= 0 then
                    fx.set_bg_color(BG0_PAL_START + i, 0x7FFF)
                end
            end
        end
    else
        for i = 0, BG0_PAL_COUNT - 1 do
            fx.set_bg_color(BG0_PAL_START + i, self.bg0_saved_pal[i])
        end
    end
end

-- Exact GBA sub_8078DB0(0x4F4 / 0x4F5, 0, 0x78, 0) hit-flash cadence
-- (animSpeed = 10/16 = 160 Q8.8 per frame, 2-frame toggle @ delay 512).
local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_anim_timer or 0) > 0
    local show_flash = true
    if active and step_flash then
        if (self.flash_qdelay or 0) > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        show_flash = self.flash_phase
    elseif active then
        show_flash = self.flash_phase
    end

    local want_state = active and (show_flash and "a" or "b") or "off"
    if self.flash_applied == want_state then
        return
    end
    self.flash_applied = want_state

    local obj_col = active and (show_flash and "palette_boss_final_a" or "boss_final_hand") or nil
    for _, pname in ipairs({ "eggman", "core_glass", "hand_l", "hand_r" }) do
        local p = self:get_part(pname)
        if p then
            p:set_colors(obj_col)
        end
    end
    set_bg0_flash_state(self, active and show_flash)
end

local function update_platforms(self)
    local rest_y = self.origin_y + PLAT_REST_Y_OFF
    local fall_y = self.origin_y + PLAT_FALL_Y_OFF

    for i = 1, PLATFORM_COUNT do
        local pl = self.platforms[i]
        if self.defeated and (pl.state == "fall" or pl.state == "down") then
            pl.vy = -4.0
            pl.state = "rise"
        end

        pl.y = pl.y + pl.vy
        if pl.state == "fall" then
            if pl.y >= fall_y then
                pl.y = fall_y
                pl.vy = 0.0
                pl.timer = 120
                pl.state = "down"
            end
        elseif pl.state == "down" then
            pl.timer = pl.timer - 1
            if pl.timer <= 0 then
                pl.vy = -1.5
                pl.state = "rise"
            end
        elseif pl.state == "rise" then
            if pl.y <= rest_y then
                pl.y = rest_y
                pl.vy = 0.0
                pl.state = "rest"
            end
        end

        local part = self:get_part(pl.name)
        if part then
            part:set_pos(pl.x, pl.y)
        end
    end
end

local function drop_platforms(self, indices)
    for _, idx in ipairs(indices) do
        local pl = self.platforms[idx]
        if pl and pl.state == "rest" then
            pl.state = "fall"
            pl.vy = 3.0
        end
    end
end

local function sync_body_and_cockpit(self)
    if self.set_bg0_scroll then
        self:set_bg0_scroll(self.x, self.body_y, not self.bg0_hidden)
    end
    local cockpit_oy = (self.body_y - 72.0) - self.y
    local eg = self:get_part("eggman")
    local gl = self:get_part("core_glass")
    if eg then eg:set_offset(0, cockpit_oy) end
    if gl then gl:set_offset(0, cockpit_oy) end
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.final_boss",
    pinch_music = "mus.vs.final_boss_pinch",

    on_intro = function(self)
        self.origin_x = self.x
        self.origin_y = self.y
        self.timer = 0
        self.state_timer = 0
        self.hit_count = 0
        self.hurt_anim_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = "off"
        self.defeat_timer = 0
        self.bg0_hidden = false
        self.body_y = self.origin_y + BODY_START_Y_OFF
        self.body_target_y = self.origin_y + BODY_TARGET_Y_OFF
        self.state = "intro_rise" -- intro_rise -> intro_hands -> sweep -> fist_slam -> beam_charge
        self.hand_l_x = -112
        self.hand_r_x = 112
        self.hand_l_y = 24
        self.hand_r_y = 24
        self.slam_toggle = 0

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        -- Match zone_final_act_altar_emerald_fg trigger [1536..1776] x [0..216]
        self:lock_arena(self.origin_x - 120, self.origin_x + 120, 0, 216)
        self:set_music("mus.vs.final_boss")
        self:stop_sound("se.final_boss.attack_1")
        self:play_sound("se.final_boss.attack_1")
        self:screen_shake(0x800, 4, 100)

        -- Enable Hyper Egg Robo's BG0 robot body (TM_HYPER_EGGROBO, boss_final.c:534-550)
        if self.init_bg0_hyper_eggrobo then
            self:init_bg0_hyper_eggrobo()
        end
        capture_bg0_palettes(self)

        -- 4 Altar Emerald falling floor platforms at exact GBA positions (1567 + i*59, 204)
        self.platforms = {}
        local rest_y = self.origin_y + PLAT_REST_Y_OFF
        for i = 1, PLATFORM_COUNT do
            local name = "plat_" .. i
            local px = (self.origin_x - 89) + (i - 1) * 59
            self.platforms[i] = {
                name = name,
                x = px,
                y = rest_y,
                vy = 0.0,
                timer = 0,
                state = "rest",
            }
            self:add_part(name, {
                anim = "boss_7_wide_platform",
                variant = 0,
                x = px,
                y = rest_y,
                solid = { x1 = -28, y1 = -20, x2 = 28, y2 = 12 },
                oam_order = 20,
                priority = 2,
            })
        end

        -- Eggman inside Hyper Egg Robo core (ANIM_BOSS_FINAL_EGGMAN, OAM order 22)
        self:add_part("eggman", {
            anim = "boss_final_eggman",
            variant = 0,
            ox = 0,
            oy = (self.body_y - 72.0) - self.y,
            oam_order = 22,
            priority = 2,
        })
        -- Glass cockpit dome weak point (ANIM_BOSS_FINAL_GLASS, OAM order 22)
        self:add_part("core_glass", {
            anim = "boss_final_glass",
            variant = 0,
            ox = 0,
            oy = (self.body_y - 72.0) - self.y,
            hurtbox = { x1 = -24, y1 = -24, x2 = 24, y2 = 20 },
            oam_order = 22,
            priority = 2,
        })
        -- Giant articulated robot hands (ANIM_BOSS_FINAL_HAND var 0 left / var 6 right, OAM order 20)
        self:add_part("hand_l", {
            anim = "boss_final_hand",
            variant = 0,
            ox = self.hand_l_x,
            oy = self.hand_l_y,
            attack = { x1 = -22, y1 = -18, x2 = 22, y2 = 18 },
            oam_order = 20,
            priority = 1,
        })
        self:add_part("hand_r", {
            anim = "boss_final_hand",
            variant = 6,
            ox = self.hand_r_x,
            oy = self.hand_r_y,
            attack = { x1 = -22, y1 = -18, x2 = 22, y2 = 18 },
            oam_order = 20,
            priority = 1,
        })

        sync_body_and_cockpit(self)
    end,

    on_update = function(self)
        local eg = self:get_part("eggman")
        local hl = self:get_part("hand_l")
        local hr = self:get_part("hand_r")

        if self.defeated then
            if self.hurt_anim_timer > 0 then
                self.hurt_anim_timer = self.hurt_anim_timer - 1
                apply_hit_flash(self, true)
                if self.hurt_anim_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end

            self.defeat_timer = self.defeat_timer + 1
            self.body_y = self.body_y + 1.25
            update_platforms(self)
            sync_body_and_cockpit(self)

            if self.defeat_timer % 8 == 0 then
                self:play_sound("se.boss_explosion")
                self:screen_shake(0x600, 0x10, 0x12)
                escape.spawn_explosion(self, math.sin(self.defeat_timer * 1.7) * 40, (self.body_y - self.y) - 52 + math.cos(self.defeat_timer * 2.1) * 26)
            end
            if self.defeat_timer >= 96 then
                self.hurt_anim_timer = 0
                apply_hit_flash(self, false)
                self.bg0_hidden = true
                if self.set_bg0_scroll then
                    self:set_bg0_scroll(0, 0, false)
                end
                if self.trigger_final_ending then
                    self:trigger_final_ending()
                end
                self:destroy()
            end
            return
        end

        self.timer = self.timer + 1
        self.state_timer = self.state_timer + 1
        local pinch = (self.phase >= 2)

        -- Step 120f (0x78) hit/invuln palette flash and restore Eggman expression on expiry
        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            if self.hurt_anim_timer > 0 then
                apply_hit_flash(self, true)
            else
                apply_hit_flash(self, false)
                if eg then
                    eg:set_anim("boss_final_eggman", 0)
                end
            end
        end

        update_platforms(self)

        if self.state == "intro_rise" then
            -- Rise BG0 Hyper Egg Robo body from y=352 to y=152 (boss_final.c:421-428)
            self.body_y = math.max(self.body_target_y, self.body_y - 2.0)
            if self.body_y <= self.body_target_y then
                self.body_y = self.body_target_y
                self.state = "intro_hands"
                self.state_timer = 0
            end
            sync_body_and_cockpit(self)
            self:check_player_hits()
            return

        elseif self.state == "intro_hands" then
            -- Slide giant hands inward from arena edges, then pose (boss_final.c:436-468)
            if self.hand_l_x < -68 then
                self.hand_l_x = math.min(-68, self.hand_l_x + 1.5)
                self.hand_r_x = math.max(68, self.hand_r_x - 1.5)
                if hl then hl:set_offset(self.hand_l_x, self.hand_l_y) end
                if hr then hr:set_offset(self.hand_r_x, self.hand_r_y) end
                if self.hand_l_x >= -68 then
                    self:stop_sound("se.final_boss.attack_1")
                    if eg and self.hurt_anim_timer == 0 then
                        eg:set_anim("boss_final_eggman", 1)
                    end
                    self.state_timer = 0
                end
            elseif self.state_timer == 20 then
                if eg and self.hurt_anim_timer == 0 then
                    eg:set_anim("boss_final_eggman", 0)
                end
                if hl then hl:set_anim("boss_final_hand", 4) end
                if hr then hr:set_anim("boss_final_hand", 10) end
            elseif self.state_timer == 44 then
                if hl then hl:set_anim("boss_final_hand", 5) end
                if hr then hr:set_anim("boss_final_hand", 11) end
            elseif self.state_timer >= 68 then
                self.state = "sweep"
                self.state_timer = 0
            end
            sync_body_and_cockpit(self)
            self:check_player_hits()
            return
        end

        -- Subtle vertical hover of BG0 body during combat
        self.body_y = self.body_target_y + math.sin(self.timer * 0.03) * 4.0
        sync_body_and_cockpit(self)

        if self.state == "sweep" then
            local rate = pinch and 0.085 or 0.06
            self.hand_l_y = 6 + math.sin(self.timer * rate) * 28
            self.hand_r_y = 6 + math.cos(self.timer * rate) * 28
            local sway = math.sin(self.timer * 0.04) * 22
            if hl then
                hl:set_anim("boss_final_hand", 0)
                hl:set_offset(-68 + sway, self.hand_l_y)
            end
            if hr then
                hr:set_anim("boss_final_hand", 6)
                hr:set_offset(68 - sway, self.hand_r_y)
            end

            if self.state_timer == 30 or (pinch and self.state_timer == 65) then
                self:play_sound("se.final_boss.attack_2")
                self:spawn_projectile({
                    x = self.x - 68 + sway,
                    y = self.y + self.hand_l_y,
                    vx = 2.6,
                    vy = 1.4,
                    radius = 10,
                    life = 130,
                    anim = "boss_final_proj",
                })
                self:spawn_projectile({
                    x = self.x + 68 - sway,
                    y = self.y + self.hand_r_y,
                    vx = -2.6,
                    vy = 1.4,
                    radius = 10,
                    life = 130,
                    anim = "boss_final_proj",
                })
            end
            if self.state_timer >= (pinch and 85 or 110) then
                self.state = "fist_slam"
                self.state_timer = 0
                if hl then hl:set_anim("boss_final_hand", 1) end
                if hr then hr:set_anim("boss_final_hand", 7) end
            end

        elseif self.state == "fist_slam" then
            if self.state_timer < 28 then
                self.hand_l_y = self.hand_l_y - 1.5
                self.hand_r_y = self.hand_r_y - 1.5
            elseif self.state_timer == 28 then
                if hl then hl:set_anim("boss_final_hand", 2) end
                if hr then hr:set_anim("boss_final_hand", 8) end
                self:stop_sound("se.final_boss.attack_1")
                self:play_sound("se.final_boss.attack_1")
            elseif self.state_timer < 44 then
                self.hand_l_y = math.min(28, self.hand_l_y + 4.8)
                self.hand_r_y = math.min(28, self.hand_r_y + 4.8)
            elseif self.state_timer == 44 then
                self:stop_sound("se.final_boss.attack_1")
                self:screen_shake(0x900, 0x10, 0x24)
                self:play_sound("se.boss_explosion")
                self:play_sound("se.final_boss.shield")
                -- Knock down alternating pairs of floor platforms (boss_final.c:705-710)
                if self.slam_toggle == 0 then
                    drop_platforms(self, { 1, 4 })
                else
                    drop_platforms(self, { 2, 3 })
                end
                self.slam_toggle = 1 - self.slam_toggle
                self:spawn_projectile({
                    x = self.x - 64,
                    y = self.y + self.hand_l_y + 8,
                    vx = 0,
                    vy = 0,
                    radius = 16,
                    life = 28,
                    anim = "boss_final_explosion",
                })
                self:spawn_projectile({
                    x = self.x + 64,
                    y = self.y + self.hand_r_y + 8,
                    vx = 0,
                    vy = 0,
                    radius = 16,
                    life = 28,
                    anim = "boss_final_explosion",
                })
            elseif self.state_timer == 56 then
                if hl then hl:set_anim("boss_final_hand", 3) end
                if hr then hr:set_anim("boss_final_hand", 9) end
            elseif self.state_timer >= (pinch and 70 or 85) then
                self:stop_sound("se.final_boss.attack_1")
                self.state = "beam_charge"
                self.state_timer = 0
                if hl then hl:set_anim("boss_final_hand", 4) end
                if hr then hr:set_anim("boss_final_hand", 10) end
                if eg and self.hurt_anim_timer == 0 then
                    eg:set_anim("boss_final_eggman", 1)
                end
                self:play_sound("se.final_boss.charge")
            end
            if hl then hl:set_offset(-64, self.hand_l_y) end
            if hr then hr:set_offset(64, self.hand_r_y) end

        elseif self.state == "beam_charge" then
            self.hand_l_y = self.hand_l_y + (8 - self.hand_l_y) * 0.12
            self.hand_r_y = self.hand_r_y + (8 - self.hand_r_y) * 0.12
            if hl then hl:set_offset(-76, self.hand_l_y) end
            if hr then hr:set_offset(76, self.hand_r_y) end

            if self.state_timer == 26 then
                self:play_sound("se.final_boss.beam")
                self:screen_shake(0x800, 0x10, 0x24)
                for i = 0, 2 do
                    self:spawn_projectile({
                        x = self.x,
                        y = (self.body_y - 56) + i * 14,
                        vx = 0,
                        vy = 3.8,
                        radius = 14,
                        life = 100,
                        anim = "boss_final_proj",
                    })
                end
                if pinch then
                    self:play_sound("se.final_boss.shockwave")
                    self:spawn_projectile({
                        x = self.x,
                        y = self.origin_y + 24,
                        vx = -3.6,
                        vy = 0,
                        radius = 10,
                        life = 110,
                        anim = "boss_final_proj",
                    })
                    self:spawn_projectile({
                        x = self.x,
                        y = self.origin_y + 24,
                        vx = 3.6,
                        vy = 0,
                        radius = 10,
                        life = 110,
                        anim = "boss_final_proj",
                    })
                end
            elseif self.state_timer == 36 then
                if eg and self.hurt_anim_timer == 0 then
                    eg:set_anim("boss_final_eggman", 0)
                end
            elseif self.state_timer == (pinch and 44 or 56) then
                if hl then hl:set_anim("boss_final_hand", 5) end
                if hr then hr:set_anim("boss_final_hand", 11) end
            elseif self.state_timer >= (pinch and 62 or 78) then
                self.state = "sweep"
                self.state_timer = 0
                if eg and self.hurt_anim_timer == 0 then
                    eg:set_anim("boss_final_eggman", 0)
                end
            end
        end

        self:check_player_hits()

        -- Pit death below falling platforms (boss_final.c:510)
        if sa3 and sa3.stage and sa3.stage.state == 3 then
            local lead = sa3.player()
            if lead and not lead.dead and lead.y >= 218 then
                lead:kill()
            end
        end
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_anim_timer = INVULN_FRAMES -- 0x78 (120f) matching boss_final.c:2950
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        local eg = self:get_part("eggman")
        if eg then eg:set_anim("boss_final_eggman", 2) end
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        if self.hp ~= nil and self.hp > 0 and self.hp <= (self.pinch_hp or 4) and (self.phase or 1) < 2 then
            self:set_phase(2)
            self:set_music("mus.vs.final_boss_pinch")
        end
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.final_boss.phase")
        self:screen_shake(0x900, 0x10, 0x30)
    end,

    on_defeat = function(self)
        self:stop_sound("se.final_boss.attack_1")
        self.defeat_timer = 0
        if self.clear_projectiles then
            self:clear_projectiles()
        end
        local eg = self:get_part("eggman")
        if eg then eg:set_anim("boss_final_eggman", 3) end
        local gl = self:get_part("core_glass")
        if gl then gl:set_box("hurtbox", nil) end
        local hl = self:get_part("hand_l")
        if hl then hl:set_box("attack", nil); hl:set_visible(false) end
        local hr = self:get_part("hand_r")
        if hr then hr:set_box("attack", nil); hr:set_visible(false) end
        self:play_sound("se.boss_explosion")
        self:screen_shake(0x900, 0x10, 0x30)
    end,

    on_despawn = function(self)
        self:stop_sound("se.final_boss.attack_1")
        self.hurt_anim_timer = 0
        set_bg0_flash_state(self, false)
        if self.set_bg0_scroll then
            self:set_bg0_scroll(0, 0, false)
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_final", def)
end

return def
