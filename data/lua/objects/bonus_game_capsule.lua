-- Bonus Game Capsule (IA 075)
-- Full 1:1 GBA port of src/game/sa3/interactables/bonus_game_capsule.c.
--
-- Manages the Capsule bonus minigame:
--   - Target score & time limit tunables from `sa3.bonus_games.get("capsule")`
--   - Intro banner countdown -> 3-2-1-START! -> interactive 5-switch Capsule gameplay
--   - Exact GBA switch positions, hit/scoring rules (3/2/1 pts + floating popups),
--     top-switch bounce (`bonus_capsule_switch_bounce`) and side-switch knockback,
--     and 2-hitbox solid Capsule body collision
--   - Victory sequence with liberated zone animals, bouncing switches, 1-UP tier
--     reward counter, and return warp to the Zone Hub (`ACT_SLOT_HUB_AREA`).

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_IN_AIR            = 0x00000004
local MOVE_FLAG_ON_ENTITY         = 0x00000020
local MOVE_FLAG_SPINDASH_CHARGING = 0x00000010
local MOVE_FLAG_PUSHING           = 0x00000040
local MOVE_FLAG_DEAD              = 0x00000100
local MOVE_FLAG_IGNORE_INPUT      = 0x08000000

local DPAD_RIGHT = 0x0010
local DPAD_LEFT  = 0x0020

local ACT_SLOT_HUB_AREA = 2

local DEFAULT_TARGET_SCORES = { 5, 8, 12, 15, 18, 22, 25 } -- kBonusCapsuleTargetScores[0..6]

local SWITCH_POSITIONS = {
    { 144,  62 }, -- 0: top
    { 112,  96 }, -- 1: upper-left
    {  90, 128 }, -- 2: lower-left
    { 176,  96 }, -- 3: upper-right
    { 198, 128 }, -- 4: lower-right
}

-- kBonusCapsuleZoneAnimalTileLoads[zone][1..3] animation IDs (variant 0 for all).
local ANIMAL_ANIMS = {
    [0] = { 840, 848, 850 },
    [1] = { 841, 851, 844 },
    [2] = { 840, 846, 850 },
    [3] = { 849, 848, 844 },
    [4] = { 845, 846, 850 },
    [5] = { 851, 840, 844 },
    [6] = { 841, 849, 844 },
}

-- kBonusCapsuleAnimalVelX[0..7] (Q24.8 horizontal velocities for ground-hopping animals).
local ANIMAL_VX = { 256, -256, 320, -320, 384, -384, 448, -448 }

-- kBonusLifeIconVariants[character] -> ANIMATION_LIFE_ICONS variant.
local LIFE_ICON_VARIANT = {
    [0] = 0, -- Sonic
    [1] = 4, -- Cream
    [2] = 2, -- Tails
    [3] = 1, -- Knuckles
    [4] = 3, -- Amy
}

-- kBonusBannerTiles[0..6]: status / countdown sprite { anim, variant }.
local STATUS_TILES = {
    [0] = { "bonus_ui_exclamation", 0 }, -- START!
    [1] = { "bonus_ui_exclamation", 1 }, -- CLEAR!
    [2] = { "bonus_ui_exclamation", 2 }, -- TIME UP!
    [3] = { "bonus_ui_exclamation", 3 }, -- MISS!
    [4] = { "bonus_ui_countdown",   0 }, -- "1"
    [5] = { "bonus_ui_countdown",   1 }, -- "2"
    [6] = { "bonus_ui_countdown",   2 }, -- "3"
}

-- kBonusTimerFrameDigits[0..59]: frame remainder -> small centisecond digit variants (10..19).
local CENTISECOND_TENS = {
    10,10,10,10,10,10, 11,11,11,11,11,11, 12,12,12,12,12,12, 13,13,13,13,13,13, 14,14,14,14,14,14,
    15,15,15,15,15,15, 16,16,16,16,16,16, 17,17,17,17,17,17, 18,18,18,18,18,18, 19,19,19,19,19,19,
}
local CENTISECOND_ONES = {
    10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18,
    10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,19,
}

local function play_se(name)
    if OBJ and OBJ.play_se then
        OBJ.play_se(name)
    elseif sa3.audio and sa3.audio.play then
        sa3.audio.play(name)
    end
end

local function load_tunables(zone)
    local zone_idx = (zone < 7) and zone or 6
    local t = {
        time_limit_frames      = 1800,
        target_score           = DEFAULT_TARGET_SCORES[zone_idx + 1] or 5,
        lives_tier_fast_frames = 900,
        lives_tier_mid_frames  = 300,
        lives_tier_fast        = 5,
        lives_tier_mid         = 2,
        lives_tier_base        = 1,
        return_warp_id         = 6,
        disabled               = false,
    }
    if sa3.bonus_games and sa3.bonus_games.get then
        local ok, def = pcall(sa3.bonus_games.get, "capsule")
        if ok and type(def) == "table" and type(def.tunables) == "table" then
            local src = def.tunables
            if type(src.time_limit_frames) == "number" then t.time_limit_frames = math.floor(src.time_limit_frames) end
            if type(src.target_score) == "number" then
                t.target_score = math.floor(src.target_score)
            elseif type(src.target_scores) == "table" then
                local zs = src.target_scores[zone_idx + 1] or src.target_scores[#src.target_scores]
                if type(zs) == "number" then t.target_score = math.floor(zs) end
            end
            if type(src.lives_tier_fast_frames) == "number" then t.lives_tier_fast_frames = math.floor(src.lives_tier_fast_frames) end
            if type(src.lives_tier_mid_frames) == "number" then t.lives_tier_mid_frames = math.floor(src.lives_tier_mid_frames) end
            if type(src.lives_tier_fast) == "number" then t.lives_tier_fast = math.floor(src.lives_tier_fast) end
            if type(src.lives_tier_mid) == "number" then t.lives_tier_mid = math.floor(src.lives_tier_mid) end
            if type(src.lives_tier_base) == "number" then t.lives_tier_base = math.floor(src.lives_tier_base) end
            if type(src.return_warp_id) == "number" then t.return_warp_id = math.floor(src.return_warp_id) end
            if src.disabled == true then t.disabled = true end
        end
    end
    if t.time_limit_frames < 1 then t.time_limit_frames = 1 end
    if t.time_limit_frames > 3600 then t.time_limit_frames = 3600 end
    if t.target_score < 1 then t.target_score = 1 end
    if t.target_score > 127 then t.target_score = 127 end
    return t
end

local function for_each_sp_player(fn)
    local p1 = sa3.player(0)
    local p2 = sa3.player(1)
    if p1 then fn(p1, 1) end
    if p2 then fn(p2, 2) end
end

local function lock_players_input()
    for_each_sp_player(function(p)
        p.move_state = I.bor(p.move_state, MOVE_FLAG_IGNORE_INPUT)
    end)
end

local function unlock_players_input()
    for_each_sp_player(function(p)
        p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_IGNORE_INPUT))
    end)
end

local function set_status_tile(self, idx, custom_y)
    local spec = STATUS_TILES[idx]
    if not spec or not self.spr_status then return end
    self.spr_status.anim = spec[1]
    self.spr_status.variant = spec[2]
    self.spr_status:reset()
    self.status_custom_y = custom_y
end

local function with_hud_pass(fn)
    local has_ui = sa3.ui and sa3.ui.begin_hud_pass and sa3.ui.end_hud_pass
    if has_ui then sa3.ui.begin_hud_pass() end
    local hud_w = (sa3.camera and sa3.camera.view_width) or 240
    local hud_h = (sa3.camera and sa3.camera.view_height) or 160
    local ox = (hud_w - 240) // 2
    local oy = (hud_h - 160) // 2
    fn(ox, oy, hud_w, hud_h)
    if has_ui then sa3.ui.end_hud_pass() end
end

local function display_digit(self, variant, sx, sy)
    local spr = self.spr_clock_digits[variant + 1]
    if not spr then return end
    spr:update()
    spr:display(sx, sy)
end

local function draw_hud(self)
    with_hud_pass(function(ox, _oy, hud_w, _hud_h)
        local timer = self.timer
        if timer < 0 then timer = 0 end
        local seconds = I.div(timer, 60)
        local minutes = I.div(seconds, 60)
        seconds = seconds - minutes * 60
        local rem_frames = timer - (minutes * 3600 + seconds * 60)
        if rem_frames < 0 then rem_frames = 0 elseif rem_frames > 59 then rem_frames = 59 end
        if seconds < 0 then seconds = 0 elseif seconds > 60 then seconds = 60 end

        local timer_ox = (hud_w < 192) and (ox - 24) or ox
        -- Decimal dot
        display_digit(self, 20, 128 + timer_ox, 22)
        -- Centiseconds
        display_digit(self, CENTISECOND_TENS[rem_frames + 1], 134 + timer_ox, 18)
        display_digit(self, CENTISECOND_ONES[rem_frames + 1], 140 + timer_ox, 18)
        -- Seconds
        local sec_tens = I.div(seconds, 10)
        local sec_ones = seconds - sec_tens * 10
        if sec_tens ~= 0 then
            display_digit(self, sec_tens, 112 + timer_ox, 14)
        end
        display_digit(self, sec_ones, 120 + timer_ox, 14)

        local right_off = hud_w - 240
        -- Score slash backdrop
        if self.spr_score_slash then
            self.spr_score_slash:update()
            self.spr_score_slash:display(200 + right_off, 14)
        end

        -- Smooth score counter roll-up
        if self.shown_score < self.score then
            self.score_anim_tick = self.score_anim_tick - 1
            if self.score_anim_tick == 0 then
                self.score_anim_tick = 8
                self.shown_score = self.shown_score + 1
            end
        end

        -- Current score (i = 0) and target score (i = 1)
        for i = 0, 1 do
            local val = (i ~= 0) and self.target_score or self.shown_score
            if val > 99 then val = 99 end
            local bounce = (i == 0 and self.score_anim_tick ~= 8) and I.asr(self.score_anim_tick, 1) or 0
            local tens = I.div(val, 10)
            local ones = val - tens * 10
            local y = ((i ~= 0) and 17 or 11) - bounce
            if tens ~= 0 then
                display_digit(self, tens, ((i ~= 0) and 210 or 180) + right_off, y)
            end
            local ones_x
            if tens == 0 and i ~= 0 then
                ones_x = 210
            else
                ones_x = (i ~= 0) and 220 or 190
            end
            display_digit(self, ones, ones_x + right_off, y)
        end
    end)
end

local function draw_status(self, no_blink)
    if self.status_timer > 0 then
        self.status_timer = self.status_timer - 1
        if not no_blink and self.status_timer < 31 then
            if I.band(self.status_timer, 2) == 0 then
                return
            end
        end
        if self.spr_status then
            with_hud_pass(function(ox, oy)
                self.spr_status:update()
                self.spr_status:display(120 + ox, (self.status_custom_y or 80) + oy)
            end)
        end
    end
end

local function pick_next_switch(self)
    if self.next_switch_delay == 0 then return nil end
    self.next_switch_delay = self.next_switch_delay - 1
    if self.next_switch_delay ~= 0 then return nil end

    local r = I.mod(I.lsr(I.rand32(), 8), 8)
    local idx = r
    if r == 5 then idx = 0
    elseif r == 6 then idx = 1
    elseif r == 7 then idx = 2 end

    local sw = self.target_switches[idx + 1]
    sw.state = 1
    sw.timer = 0
    sw.spr.variant = (idx == 0) and 0 or 11
    sw.spr:reset()
    return idx
end

local function update_switches(self)
    for i = 0, 4 do
        local sw = self.target_switches[i + 1]
        if sw.state ~= 0 then
            if sw.timer < 255 then
                sw.timer = sw.timer + 1
            end
            if sw.state == 2 then
                if sw.timer > 19 then
                    sw.spr.variant = (i == 0) and 9 or 20
                    sw.spr:reset()
                    sw.state = 0
                    sw.timer = 0
                end
            elseif sw.timer == 60 then
                sw.spr.variant = (i == 0) and 3 or 14
                sw.spr:reset()
            elseif sw.timer == 120 then
                sw.spr.variant = (i == 0) and 6 or 17
                sw.spr:reset()
            end
        end
    end
end

local function draw_capsule_and_switches(self)
    local s = self.spr_capsule
    s:update()
    s.flip_h = true
    s:display(self.wx, self.wy)
    s.flip_h = false
    s:display(self.wx, self.wy)

    for i = 1, 5 do
        local sw = self.target_switches[i]
        sw.spr:update()
        sw.spr:display(sw.wx, sw.wy)
    end
end

local function spawn_points_popup(self, wx, wy, variant)
    local spr = self:add_sprite({
        anim = "bonus_capsule_points",
        variant = variant,
        priority = 1,
        oam_order = 2,
        world_space = true,
        auto_update = false,
        update_on_spawn = true,
    })
    self.popups[#self.popups + 1] = {
        wx = wx,
        wy = wy,
        timer = 45,
        spr = spr,
    }
end

local function update_popups(self)
    local write_idx = 1
    for i = 1, #self.popups do
        local pop = self.popups[i]
        pop.timer = pop.timer - 1
        if pop.timer <= 0 then
            if pop.spr then pop.spr:destroy() end
        else
            if pop.timer >= 20 or I.band(pop.timer, 2) == 0 then
                local lift = I.asr(I.cos(pop.timer * 4), 9)
                pop.spr:display(pop.wx, pop.wy - lift)
            end
            self.popups[write_idx] = pop
            write_idx = write_idx + 1
        end
    end
    for i = write_idx, #self.popups do
        self.popups[i] = nil
    end
end

local function collide_capsule_body(self, p, pid)
    local s = self.spr_capsule
    local prev = self.player_on_hb[pid]

    local function check_hb(hb_idx, was_on)
        if I.band(p.move_state, MOVE_FLAG_DEAD) ~= 0 then return 0 end
        if was_on then
            p.move_state = I.bor(I.band(p.move_state, I.bnot(MOVE_FLAG_ON_ENTITY)), MOVE_FLAG_IN_AIR)
        end
        return s:collide_rect(p, hb_idx, 0, 0, self.wx, self.wy)
    end

    local res0 = check_hb(0, prev[1])
    local res1 = check_hb(1, prev[2])
    prev[1] = false
    prev[2] = false

    local dx0 = I.s16(I.band(res0, 0xFF00))
    local dx1 = I.s16(I.band(res1, 0xFF00))
    local dy0 = I.s8(I.band(res0, 0xFF)) * 256
    local dy1 = I.s8(I.band(res1, 0xFF)) * 256

    if I.band(res0, 0x10000) ~= 0 then
        p.y_q = p.y_q + dy0
        prev[1] = true
        p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_IN_AIR))
        s:attach_player(p)
    elseif I.band(res1, 0x10000) ~= 0 then
        p.y_q = p.y_q + dy1
        prev[2] = true
        p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_IN_AIR))
        s:attach_player(p)

        if I.band(res0, 0x80000) ~= 0 then
            if I.band(p.keys, DPAD_RIGHT) ~= 0 then
                p.x_q = p.x_q + 256
                p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
            end
            p.x_q = p.x_q + dx0
            p.ground_speed_q = 0
        elseif I.band(res0, 0x40000) ~= 0 then
            if I.band(p.keys, DPAD_LEFT) ~= 0 then
                p.x_q = p.x_q - 256
                p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
            end
            p.x_q = p.x_q + dx0
            p.ground_speed_q = 0
        end
    elseif I.band(res0, 0x80000) ~= 0 then
        if I.band(p.keys, DPAD_RIGHT) ~= 0 and self.target_switches[2].spr:is_player_standing(p) then
            p.x_q = p.x_q + 256
            p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
        end
        p.x_q = p.x_q + dx0
        p.ground_speed_q = 0
    elseif I.band(res0, 0x40000) ~= 0 then
        if I.band(p.keys, DPAD_LEFT) ~= 0 and self.target_switches[4].spr:is_player_standing(p) then
            p.x_q = p.x_q - 256
            p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
        end
        p.x_q = p.x_q + dx0
        p.ground_speed_q = 0
    elseif I.band(res1, 0x80000) ~= 0 then
        if I.band(p.keys, DPAD_RIGHT) ~= 0 then
            p.x_q = p.x_q + 256
            p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
        end
        p.x_q = p.x_q + dx1
        p.ground_speed_q = 0
    elseif I.band(res1, 0x40000) ~= 0 then
        if I.band(p.keys, DPAD_LEFT) ~= 0 then
            p.x_q = p.x_q - 256
            p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
        end
        p.x_q = p.x_q + dx1
        p.ground_speed_q = 0
    end
end

local function collide_switches_for_player(self, p, hit_this_frame, allow_hit)
    for i = 0, 4 do
        local sw = self.target_switches[i + 1]
        local s = sw.spr
        local wx, wy = sw.wx, sw.wy

        local touching = s:collide_player(p, 0, 1, wx, wy)
        local res = s:collide_solid(p, 0, wx, wy)
        local dx = I.s16(I.band(res, 0xFF00))
        local dy = I.s8(I.band(res, 0xFF)) * 256
        local skip = false

        if i == 0 then
            if I.band(res, 0xC0000) ~= 0 then
                if I.band(res, 0x80000) ~= 0 and I.band(p.keys, DPAD_RIGHT) ~= 0
                    and I.band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                    p.x_q = p.x_q + 256
                    p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
                elseif I.band(res, 0x40000) ~= 0 and I.band(p.keys, DPAD_LEFT) ~= 0
                    and I.band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                    p.x_q = p.x_q - 256
                    p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
                end
                p.x_q = p.x_q + dx
                p.ground_speed_q = 0
                p.speed_x_q = 0
            end
        else
            if I.band(res, 0x10000) ~= 0 then
                p.y_q = p.y_q + dy
                p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_IN_AIR))
                s:attach_player(p)
                skip = true
            end
        end

        if not skip and touching and sw.state ~= 2 and not hit_this_frame[i + 1] and allow_hit then
            local anim0 = p.anim_state or 0
            local special_a = (anim0 == 170 or anim0 == 256 or anim0 == 187 or anim0 == 229)
            local special_b = (anim0 == 255)
            local can_hit = false

            if i == 0 then
                if special_a or special_b then
                    can_hit = true
                elseif p.speed_y_q >= 0 and p.y_q < 72 * 256 then
                    can_hit = true
                end
            else
                can_hit = not special_a
            end

            if can_hit then
                if self.active_switch == i then
                    self.next_switch_delay = 19
                    self.active_switch = -1

                    local pts = 3
                    if sw.timer > 60 then
                        pts = (sw.timer <= 120) and 2 or 1
                    end
                    if I.band(p.move_state, MOVE_FLAG_IGNORE_INPUT) == 0 then
                        self.score = self.score + pts
                    end
                    spawn_points_popup(self, wx, wy, pts - 1)
                end

                hit_this_frame[i + 1] = true
                s.variant = s.variant + 1
                s:reset()
                sw.timer = 0
                sw.state = 2
                play_se("se.bonus_capsule_switch")

                p.move_state = I.bor(I.band(p.move_state, I.bnot(MOVE_FLAG_SPINDASH_CHARGING)), MOVE_FLAG_IN_AIR)
                if i == 0 then
                    p:set_state("bonus_capsule_switch_bounce")
                    p.speed_y_q = -512
                elseif i <= 2 then
                    p.ground_speed_q = 0
                    p.speed_x_q = -128
                else
                    p.ground_speed_q = 0
                    p.speed_x_q = 128
                end
                skip = true
            end
        end

        if not skip then
            if I.band(res, 0x10000) ~= 0 then
                p.y_q = p.y_q + dy
                p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_IN_AIR))
                s:attach_player(p)
            elseif I.band(res, 0x80000) ~= 0 then
                if I.band(p.keys, DPAD_RIGHT) ~= 0 and I.band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                    p.x_q = p.x_q + 256
                    p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
                end
                p.x_q = p.x_q + dx
                p.ground_speed_q = 0
            elseif I.band(res, 0x40000) ~= 0 then
                if I.band(p.keys, DPAD_LEFT) ~= 0 and I.band(p.move_state, MOVE_FLAG_IN_AIR) == 0 then
                    p.x_q = p.x_q - 256
                    p.move_state = I.bor(p.move_state, MOVE_FLAG_PUSHING)
                end
                p.x_q = p.x_q + dx
                p.ground_speed_q = 0
            end
        end
    end
end

local function collide_all_players(self, allow_hit)
    local hit_this_frame = { false, false, false, false, false }
    for_each_sp_player(function(p, pid)
        if COL.is_player_active(p) then
            collide_switches_for_player(self, p, hit_this_frame, allow_hit)
            collide_capsule_body(self, p, pid)
        end
    end)
end

local function init_victory_switches(self)
    for i = 1, 5 do
        local sw = self.target_switches[i]
        sw.vx_q = 0
        sw.vy_q = 0
        sw.x_q = sw.wx * 256
        sw.y_q = sw.wy * 256
        sw.bounces = 4
        sw.blink = 60
    end
end

local function init_victory_results_ui(self)
    local p1 = sa3.player()
    local p2 = p1 and p1.partner or sa3.player(1)
    local c1 = (p1 and p1.character) or 0
    local c2 = (p2 and p2.character) or 2

    self.result_sprites = {
        { spr = self:add_sprite({ anim = "life_icons", variant = LIFE_ICON_VARIANT[c1] or 0, priority = 0, oam_order = 0, world_space = false, auto_update = false, update_on_spawn = true }), x = 95,  y = 78 },
        { spr = self:add_sprite({ anim = "life_icons", variant = LIFE_ICON_VARIANT[c2] or 2, priority = 0, oam_order = 1, world_space = false, auto_update = false, update_on_spawn = true }), x = 105, y = 78 },
        { spr = self:add_sprite({ anim = "bonus_ui_x", variant = 1, priority = 0, oam_order = 2, world_space = false, auto_update = false, update_on_spawn = true }), x = 108, y = 85 },
        { spr = self:add_sprite({ anim = "bonus_ui_x", variant = 0, priority = 0, oam_order = 1, world_space = false, auto_update = false, update_on_spawn = true }), x = 138, y = 86 },
        { spr = self:add_sprite({ anim = "bonus_ui_timer_digits", variant = 0, priority = 0, oam_order = 1, world_space = false, auto_update = false, update_on_spawn = true }), x = 150, y = 85 },
    }
end

local function update_and_draw_capsule_halves(self)
    if self.halves and self.half_ticks and self.half_ticks > 0 then
        self.half_ticks = self.half_ticks - 1
        local cam_x = sa3.camera.x or 0
        local cam_y = sa3.camera.y or 0
        for i = 1, 2 do
            local h = self.halves_pos[i]
            h.vy_q = h.vy_q + 64 -- +Q(0.25)
            h.x_q = h.x_q + h.vx_q
            h.y_q = h.y_q + h.vy_q
            local sx = I.i(h.x_q) - cam_x
            local sy = I.i(h.y_q) - cam_y
            if (self.half_ticks & 2) ~= 0 and i == 1 then
                self.halves:step_and_draw(0, sx, sy)
            elseif (self.half_ticks & 2) == 0 and i == 2 then
                self.halves:step_and_draw(1, sx, sy)
            end
        end
    end
end

local function update_and_draw_animals(self)
    local max_animals = I.div(self.win_ticks, 4)
    if max_animals > 8 then max_animals = 8 end

    for i = 1, max_animals do
        local a = self.animals[i]
        a.vy_q = a.vy_q + 64 -- +Q(0.25)
        a.x_q = a.x_q + a.vx_q
        a.y_q = a.y_q + a.vy_q

        local res = COL.terrain_scan_v(I.i(a.y_q), I.i(a.x_q), 1, 8, false)
        if res < 0 and a.vy_q > 0 then
            a.y_q = a.y_q + res * 256
            if a.x_q > 200 * 256 and a.vx_q > 0 then
                a.vx_q = -a.vx_q
            elseif a.x_q < 80 * 256 and a.vx_q < 0 then
                a.vx_q = -a.vx_q
            end
            a.vy_q = -1152 - ((i - 1) % 4) * 64
        end
    end

    for i = 1, 3 do
        self.spr_animals[i]:update()
    end

    for i = 1, 8 do
        local a = self.animals[i]
        local spr = (I.band(i - 1, 2) ~= 0) and self.spr_animals[2] or self.spr_animals[1]
        spr.flip_h = (a.vx_q > 0)
        spr:display(I.i(a.x_q), I.i(a.y_q))
    end

    -- Flying birds orbiting above the broken capsule
    local amp_x, amp_y, lift_y
    if self.win_ticks < 60 then
        amp_x = self.win_ticks * 2
        amp_y = I.div(self.win_ticks, 4)
        lift_y = I.asr(self.win_ticks * 5, 3)
    else
        amp_x = 120
        amp_y = 15
        lift_y = 40
    end

    local bird = self.spr_animals[3]
    local t5 = self.win_ticks * 5
    local t13 = self.win_ticks * 13
    for i = 0, 7 do
        local ang = t5 + i * 40
        local sign_x = ((i % 2) == 0) and 1 or -1
        local sign_y = ((I.asr(i, 1) % 2) == 0) and 1 or -1
        local ox = I.i(I.sin24_8(I.band(ang, 1023)) * amp_x) * sign_x
        local oy = I.i(I.cos24_8(I.band(t13 + i * 24, 1023)) * amp_y) * sign_y
        local flip_bit = I.band(ang - 256, 0x200) ~= 0
        bird.flip_h = ((i % 2) ~= 0) and (not flip_bit) or flip_bit
        bird:display(self.wx + ox, (self.wy - lift_y) + oy)
    end
end

local function update_and_draw_bouncing_switches(self)
    for i = 1, 5 do
        local sw = self.target_switches[i]
        local active = true
        if sw.bounces == 0 then
            if sw.blink == 0 then
                active = false
            else
                sw.blink = sw.blink - 1
            end
        end
        if active then
            sw.vy_q = sw.vy_q + 24
            sw.x_q = sw.x_q + sw.vx_q
            sw.y_q = sw.y_q + sw.vy_q
            local res = COL.terrain_scan_v(I.i(sw.y_q), I.i(sw.x_q), 1, 8, false)
            if res < 0 and sw.vy_q > 0 then
                sw.vy_q = I.asr(-(sw.vy_q * 13), 4)
                sw.y_q = sw.y_q + res * 256
                if sw.bounces > 0 then
                    sw.bounces = sw.bounces - 1
                end
            end
        end
        if sw.blink ~= 0 and (sw.bounces ~= 0 or I.band(sw.blink, 2) ~= 2) then
            sw.spr:update()
            sw.spr:display(I.i(sw.x_q), I.i(sw.y_q))
        end
    end
end

local function draw_results_1up_ui(self)
    if not self.result_sprites then return end
    with_hud_pass(function(ox, oy)
        for i = 1, 4 do
            local item = self.result_sprites[i]
            item.spr:display(item.x + ox, item.y + oy)
        end
        local counter = self.result_sprites[5]
        if self.lives_to_count > 0 then
            if self.lives_count_tick == 0 then
                self.lives_count_tick = 20
                play_se("se.bonus_1up_counter")
                self.lives_to_count = self.lives_to_count - 1
                counter.spr.variant = counter.spr.variant + 1
                counter.spr:reset()
            else
                self.lives_count_tick = self.lives_count_tick - 1
            end
        end
        counter.spr:update()
        counter.spr:display(counter.x + ox, counter.y + oy)
    end)
end

local function return_to_hub(self, warp_override)
    local zone = sa3.stage.zone or 0
    local warp_id = warp_override or self.tunables.return_warp_id
    if self.halves then
        self.halves:destroy()
        self.halves = nil
    end
    sa3.objects.teardown_stage_for_warp()
    if sa3.stage and sa3.stage.warp then
        sa3.stage.warp(zone * 10 + ACT_SLOT_HUB_AREA, warp_id)
    end
    self:despawn(false)
end

return {
    priority = 0x2100,
    auto_cull = false,

    on_spawn = function(self)
        local zone = sa3.stage.zone or 0
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.tunables = load_tunables(zone)

        self:set_map_entity_state(-2)
        OBJ.set_stage_field("bonus_capsule_score", 0)

        -- Camera bounds matching GBA 288x160 lock at <=160px height, or full 288x192 map when taller
        sa3.camera.min_x = 0
        sa3.camera.min_y = 0
        sa3.camera.max_x = 288
        sa3.camera.max_y = ((sa3.camera.view_height or 160) <= 160) and 160 or 192

        if sa3.bonus_games and sa3.bonus_games.has_override and sa3.bonus_games.has_override("capsule")
            and sa3.bonus_games.start then
            if sa3.bonus_games.start("capsule", { zone = zone, return_warp_id = self.tunables.return_warp_id }) then
                self.phase = "lua_override"
                return
            end
        end

        if self.tunables.disabled then
            self.phase = "disabled_exit"
            self.exit_wait = 32
            self.exit_fade_q = 0
            return
        end

        self.phase = "intro"
        self.phase_timer = 216
        self.timer = self.tunables.time_limit_frames
        self.score = 0
        self.shown_score = 0
        self.target_score = self.tunables.target_score
        self.score_anim_tick = 8
        self.active_switch = -1
        self.next_switch_delay = 1
        self.status_timer = 60
        self.status_custom_y = nil
        self.win_step = 0
        self.win_ticks = 0
        self.lives_to_count = 0
        self.lives_count_tick = 0
        self.exit_wait = 0
        self.exit_fade_q = 0
        self.exit_started = false
        self.halves = nil
        self.half_ticks = 60
        self.halves_pos = {
            { x_q = self.wx * 256, y_q = self.wy * 256, vx_q = -256, vy_q = -1536 },
            { x_q = self.wx * 256, y_q = self.wy * 256, vx_q = 256,  vy_q = -1536 },
        }
        self.player_on_hb = { { false, false }, { false, false } }
        self.popups = {}

        -- Capsule body sprite
        self.spr_capsule = self:add_sprite({
            anim = "bonus_capsule",
            variant = 0,
            priority = 1,
            oam_order = 21,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })

        -- Score slash sprite
        self.spr_score_slash = self:add_sprite({
            anim = "bonus_ui_score",
            variant = 0,
            priority = 0,
            oam_order = 8,
            world_space = false,
            auto_update = false,
            update_on_spawn = true,
        })

        -- Countdown / status banner sprite (starts at "3")
        self.spr_status = self:add_sprite({
            anim = STATUS_TILES[6][1],
            variant = STATUS_TILES[6][2],
            priority = 0,
            oam_order = 0,
            world_space = false,
            auto_update = false,
            update_on_spawn = true,
        })

        -- 21 timer digit sprites (0..9 big, 10..19 small centiseconds, 20 decimal point)
        self.spr_clock_digits = {}
        for v = 0, 20 do
            self.spr_clock_digits[v + 1] = self:add_sprite({
                anim = "bonus_ui_timer_digits",
                variant = v,
                priority = 0,
                oam_order = 6,
                world_space = false,
                auto_update = false,
                update_on_spawn = true,
            })
        end

        -- 5 interactive switches around the capsule
        self.target_switches = {}
        for i = 0, 4 do
            local pos = SWITCH_POSITIONS[i + 1]
            local spr = self:add_sprite({
                anim = "bonus_capsule_switch",
                variant = (i == 0) and 9 or 20,
                priority = 2,
                oam_order = 22,
                flip_h = (i > 2),
                world_space = true,
                auto_update = false,
                update_on_spawn = true,
            })
            self.target_switches[i + 1] = {
                wx = pos[1],
                wy = pos[2],
                state = 0,
                timer = 0,
                spr = spr,
            }
        end

        -- Pre-initialize liberated animals for victory
        local zone_idx = (zone < 7) and zone or 6
        local anim_ids = ANIMAL_ANIMS[zone_idx] or ANIMAL_ANIMS[0]
        self.spr_animals = {}
        for i = 1, 3 do
            self.spr_animals[i] = self:add_sprite({
                anim = anim_ids[i],
                variant = 0,
                priority = 0,
                oam_order = 2,
                world_space = true,
                auto_update = false,
                update_on_spawn = true,
            })
        end
        self.animals = {}
        for i = 0, 7 do
            local pair = I.div(i, 2)
            local ox = (I.band(i, 1) == 0) and -(pair * 6) or (pair * 6)
            self.animals[i + 1] = {
                vx_q = ANIMAL_VX[i + 1],
                vy_q = (i ~= 0) and -1216 or -1152,
                x_q = (self.wx + ox) * 256,
                y_q = (self.wy + 23) * 256,
            }
        end
    end,

    on_despawn = function(self)
        if self.halves then
            self.halves:destroy()
            self.halves = nil
        end
    end,

    on_update = function(self)
        local phase = self.phase

        if phase == "lua_override" then
            if sa3.bonus_games and sa3.bonus_games.consume_result then
                local ready, lives, warp_id, skip_fade = sa3.bonus_games.consume_result()
                if ready then
                    if lives and lives > 0 and sa3.stage and sa3.stage.add_lives then
                        sa3.stage.add_lives(lives)
                    end
                    if skip_fade then
                        return_to_hub(self, warp_id)
                        return
                    end
                    self.override_warp = warp_id
                    self.exit_fade_q = 0
                    self.phase = "override_exit"
                end
            end
            return
        end

        if phase == "override_exit" then
            self.exit_fade_q = self.exit_fade_q + 128
            sa3.stage_fx.set_blend(0x00BF, 0, math.min(16, I.asr(self.exit_fade_q, 8)))
            if self.exit_fade_q >= 4096 then
                return_to_hub(self, self.override_warp)
            end
            return
        end

        if phase == "disabled_exit" then
            lock_players_input()
            OBJ.set_stage_field("stage_state", 6)
            self.exit_fade_q = self.exit_fade_q + 128
            sa3.stage_fx.set_blend(0x00BF, 0, math.min(16, I.asr(self.exit_fade_q, 8)))
            if self.exit_fade_q >= 4096 then
                return_to_hub(self)
            end
            return
        end

        if phase == "intro" then
            lock_players_input()
            OBJ.set_stage_field("stage_state", 1)
            self.phase_timer = self.phase_timer - 1
            if self.phase_timer <= 0 then
                self.phase = "countdown"
                self.phase_timer = 180
            end
            collide_all_players(self, false)
            update_switches(self)
            draw_hud(self)
            draw_capsule_and_switches(self)
            return
        end

        if phase == "countdown" then
            lock_players_input()
            self.phase_timer = self.phase_timer - 1
            if self.phase_timer <= 0 then
                unlock_players_input()
                set_status_tile(self, 0) -- START!
                self.status_timer = 128
                self.phase = "play"
                local picked = pick_next_switch(self)
                if picked ~= nil then self.active_switch = picked end
                OBJ.set_stage_field("stage_state", 3)
                OBJ.set_stage_field("hud_hidden", 1)
            elseif self.phase_timer == 120 then
                self.status_timer = 60
                set_status_tile(self, 5) -- "2"
            elseif self.phase_timer == 60 then
                self.status_timer = 60
                set_status_tile(self, 4) -- "1"
            end

            draw_status(self, true)
            collide_all_players(self, false)
            update_switches(self)
            draw_hud(self)
            draw_capsule_and_switches(self)
            return
        end

        if phase == "play" then
            self.score = OBJ.get_stage_field("bonus_capsule_score")
            self.timer = self.timer - 1

            if self.score >= self.target_score or self.timer <= 0 then
                if self.timer < 0 then self.timer = 0 end
                self.status_timer = 128
                OBJ.set_stage_field("stage_state", 6)

                if self.score >= self.target_score then
                    collide_all_players(self, true)
                    update_switches(self)
                    draw_hud(self)
                    init_victory_switches(self)
                    lock_players_input()
                    self.status_custom_y = 60
                    set_status_tile(self, 1, 60) -- CLEAR!
                    self.phase_timer = 100
                    self.win_step = 0
                    self.phase = "win_init"
                else
                    lock_players_input()
                    self.phase_timer = 30
                    self.status_custom_y = nil
                    set_status_tile(self, 2) -- TIME UP!
                    collide_all_players(self, true)
                    update_switches(self)
                    draw_hud(self)
                    draw_capsule_and_switches(self)
                    self.phase = "timeup_wait"
                end
                update_popups(self)
                return
            end

            local picked = pick_next_switch(self)
            if picked ~= nil then
                self.active_switch = picked
            end

            local prev_st = self.status_timer
            draw_status(self, false)
            if prev_st ~= 0 and self.status_timer == 0 then
                OBJ.set_stage_field("hud_hidden", 0)
            end

            collide_all_players(self, true)
            update_switches(self)
            draw_hud(self)
            draw_capsule_and_switches(self)
            update_popups(self)
            OBJ.set_stage_field("bonus_capsule_score", self.score)
            return
        end

        if phase == "timeup_wait" then
            lock_players_input()
            self.status_timer = self.status_timer - 1
            if self.status_timer <= 0 then
                self.status_timer = 128
                self.exit_wait = 32
                self.phase = "timeup_exit"
            end
            collide_all_players(self, false)
            update_switches(self)
            draw_hud(self)
            draw_capsule_and_switches(self)
            update_popups(self)
            return
        end

        if phase == "timeup_exit" then
            lock_players_input()
            if self.status_timer == 1 then
                self.status_timer = 2
                if self.phase_timer == 0 then
                    self.exit_fade_q = self.exit_fade_q + 128
                    sa3.stage_fx.set_blend(0x00BF, 0, math.min(16, I.asr(self.exit_fade_q, 8)))
                    if self.exit_fade_q >= 4096 then
                        return_to_hub(self)
                        return
                    end
                else
                    self.phase_timer = self.phase_timer - 1
                end
            end
            draw_status(self, true)
            collide_all_players(self, false)
            update_switches(self)
            draw_hud(self)
            draw_capsule_and_switches(self)
            update_popups(self)
            return
        end

        if phase == "win_init" then
            lock_players_input()
            if self.win_step == 1 then
                init_victory_results_ui(self)
            elseif self.win_step == 2 then
                if self.spr_capsule then
                    self.spr_capsule:destroy()
                    self.spr_capsule = nil
                end
                self.halves = sa3.objects.bonus_capsule_halves_new()
            elseif self.win_step >= 4 then
                local t = self.tunables
                local lives
                if self.timer >= t.lives_tier_fast_frames then
                    lives = t.lives_tier_fast
                elseif self.timer >= t.lives_tier_mid_frames then
                    lives = t.lives_tier_mid
                else
                    lives = t.lives_tier_base
                end
                if sa3.stage and sa3.stage.add_lives then
                    sa3.stage.add_lives(lives)
                end
                self.lives_to_count = lives
                for_each_sp_player(function(p)
                    if I.band(p.move_state, MOVE_FLAG_ON_ENTITY) ~= 0 and p.y_q < 129 * 256 then
                        p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_ON_ENTITY))
                    end
                end)
                play_se("se.capsule_destroy")
                self.phase = "win_celebrate"
            end
            self.win_step = self.win_step + 1

            update_and_draw_animals(self)
            update_and_draw_bouncing_switches(self)
            draw_hud(self)
            update_popups(self)
            return
        end

        if phase == "win_celebrate" then
            lock_players_input()
            self.win_ticks = self.win_ticks + 1
            self.status_timer = self.status_timer - 1
            if self.status_timer <= 0 then
                self.status_timer = 128
                self.lives_count_tick = 0
                self.exit_wait = 32
                self.exit_fade_q = 0
                self.phase = "win_results"
            end
            update_and_draw_animals(self)
            update_and_draw_bouncing_switches(self)
            draw_hud(self)
            update_popups(self)
            update_and_draw_capsule_halves(self)
            return
        end

        if phase == "win_results" then
            lock_players_input()
            self.win_ticks = self.win_ticks + 1
            if self.status_timer == 1 then
                self.status_timer = 2
                if self.phase_timer == 0 then
                    self.exit_fade_q = self.exit_fade_q + 128
                    sa3.stage_fx.set_blend(0x00BF, 0, math.min(16, I.asr(self.exit_fade_q, 8)))
                    if self.exit_fade_q >= 4096 then
                        return_to_hub(self)
                        return
                    end
                else
                    self.phase_timer = self.phase_timer - 1
                end
            end
            draw_results_1up_ui(self)
            update_and_draw_animals(self)
            update_and_draw_bouncing_switches(self)
            draw_status(self, true)
            draw_hud(self)
            update_popups(self)
            update_and_draw_capsule_halves(self)
        end
    end,
}
