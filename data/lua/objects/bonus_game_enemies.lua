-- Bonus Game Enemies UI Manager (IA 083)
-- Full 1:1 GBA port of src/game/sa3/interactables/bonus_game_enemies.c.
--
-- Manages the Enemy Rush bonus minigame UI & rules:
--   - Target enemy count & time limit tunables from `sa3.bonus_games.get("enemies")`
--   - 216f intro lock -> 180f 3-2-1-START! countdown -> live Enemy Rush HUD
--   - 21-sprite MM:SS.cc timer (`bonus_ui_timer_digits`) and 8-segment kill bar
--     (`bonus_ui_bar`, variant 0 -> 1 -> 2 on each defeated enemy)
--   - Tracks enemy defeats via `on_target_defeated` / `enemy_defeated` hook and
--     checks player death ("MISS!") & timeout ("TIME UP!")
--   - Awards tiered 1-UP lives with character life icons (`life_icons`, `bonus_ui_x`)
--     and `se.bonus_1up_counter`, then warps back to the Zone Hub (`ACT_HUB`).

local I = sa3.int
local OBJ = sa3.objects

local MOVESTATE_DEAD         = 0x00000100
local MOVESTATE_IGNORE_INPUT = 0x08000000

local ACT_HUB = 2
local NUM_DEFEATABLE_ENEMIES = 8
local BAR_ELEM_WIDTH = 16 -- ANIM_BONUS_UI_BAR_WIDTH

-- gUnknown_080CF86B[character] -> ANIM_LIFE_ICONS variant.
local LIFE_ICON_VARIANT = {
    [0] = 0, -- Sonic
    [1] = 4, -- Cream
    [2] = 2, -- Tails
    [3] = 1, -- Knuckles
    [4] = 3, -- Amy
}

-- gUnknown_080CF770[0..6]: status / countdown sprite { anim, variant }.
local STATUS_TILES = {
    [0] = { "bonus_ui_exclamation", 0 }, -- START!
    [1] = { "bonus_ui_exclamation", 1 }, -- CLEAR!
    [2] = { "bonus_ui_exclamation", 2 }, -- TIME UP!
    [3] = { "bonus_ui_exclamation", 3 }, -- MISS!
    [4] = { "bonus_ui_countdown",   0 }, -- "1"
    [5] = { "bonus_ui_countdown",   1 }, -- "2"
    [6] = { "bonus_ui_countdown",   2 }, -- "3"
}

-- gUnknown_080CF936[0..59]: frame remainder -> small centisecond digit variants (10..19).
local CENTISECOND_TENS = {
    10,10,10,10,10,10, 11,11,11,11,11,11, 12,12,12,12,12,12, 13,13,13,13,13,13, 14,14,14,14,14,14,
    15,15,15,15,15,15, 16,16,16,16,16,16, 17,17,17,17,17,17, 18,18,18,18,18,18, 19,19,19,19,19,19,
}
local CENTISECOND_ONES = {
    10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18,
    10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,18, 10,12,13,15,17,19,
}

-- Active instance reference so top-level mod hook can forward enemy defeats.
local active_bonus_enemies = nil

if sa3 and sa3.on then
    pcall(sa3.on, "enemy_defeated", function()
        if active_bonus_enemies and active_bonus_enemies.on_target_defeated then
            active_bonus_enemies:on_target_defeated()
        end
    end)
end

local function play_se(name)
    if OBJ and OBJ.play_se then
        OBJ.play_se(name)
    elseif sa3.audio and sa3.audio.play then
        sa3.audio.play(name)
    end
end

local function load_tunables(props, cfg)
    local t = {
        time_limit_frames      = (props and props.time_limit_frames) or (cfg and cfg.time_limit_frames) or 3600,
        target_enemies         = (props and props.target_count) or (cfg and cfg.target_count) or NUM_DEFEATABLE_ENEMIES,
        lives_tier_fast_frames = 1500,
        lives_tier_mid_frames  = 600,
        lives_tier_fast        = 5,
        lives_tier_mid         = 2,
        lives_tier_base        = 1,
        return_warp_id         = 7,
        disabled               = false,
    }
    if sa3.bonus_games and sa3.bonus_games.get then
        local ok, def = pcall(sa3.bonus_games.get, "enemies")
        if ok and type(def) == "table" and type(def.tunables) == "table" then
            local src = def.tunables
            if type(src.time_limit_frames) == "number" then t.time_limit_frames = math.floor(src.time_limit_frames) end
            if type(src.target_enemies) == "number" then
                t.target_enemies = math.floor(src.target_enemies)
            elseif type(src.target_score) == "number" then
                t.target_enemies = math.floor(src.target_score)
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
    if t.target_enemies < 1 then t.target_enemies = 1 end
    if t.target_enemies > 127 then t.target_enemies = 127 end
    return t
end

local function for_each_sp_player(fn)
    local p1 = sa3.player(0)
    local p2 = sa3.player(1)
    if p1 then fn(p1) end
    if p2 then fn(p2) end
end

local function lock_players_input(zero_vel)
    for_each_sp_player(function(p)
        p.move_state = I.bor(p.move_state, MOVESTATE_IGNORE_INPUT)
        if zero_vel then
            p.speed_x_q = 0
            p.speed_y_q = 0
            p.ground_speed_q = 0
        end
    end)
end

local function unlock_players_input()
    for_each_sp_player(function(p)
        p.move_state = I.band(p.move_state, I.bnot(MOVESTATE_IGNORE_INPUT))
    end)
end

local function set_status_tile(self, idx, custom_y)
    local spec = STATUS_TILES[idx]
    if not spec or not self.spr_status then return end
    self.spr_status.anim = spec[1]
    self.spr_status.variant = spec[2]
    self.spr_status:reset()
    if custom_y then
        self.status_y = custom_y
    end
end

local function display_digit(self, variant, sx, sy)
    local spr = self.spr_timer[variant + 1]
    if not spr then return end
    spr:update()
    spr:display(sx, sy)
end

local function draw_hud(self)
    local timer = self.timer
    if timer < 0 then timer = 0 end
    local seconds = I.div(timer, 60)
    local rem_frames = timer - seconds * 60
    if rem_frames < 0 then rem_frames = 0 elseif rem_frames > 59 then rem_frames = 59 end
    if seconds < 0 then seconds = 0 elseif seconds > 60 then seconds = 60 end

    display_digit(self, 20, 128, 22)
    display_digit(self, CENTISECOND_TENS[rem_frames + 1], 134, 18)
    display_digit(self, CENTISECOND_ONES[rem_frames + 1], 140, 18)

    local sec_tens = I.div(seconds, 10)
    local sec_ones = seconds - sec_tens * 10
    if sec_tens ~= 0 then
        display_digit(self, sec_tens, 112, 14)
    end
    display_digit(self, sec_ones, 120, 14)

    -- 8-segment kill progress bar along bottom edge (sub_803D4C8)
    local bar_count = self.target_enemies
    if bar_count > NUM_DEFEATABLE_ENEMIES then bar_count = NUM_DEFEATABLE_ENEMIES end
    for i = 1, bar_count do
        local bar = self.kill_bars[i]
        local ended = bar.spr:update()
        bar.spr:display(bar.x, bar.y)
        if ended and bar.spr.variant == 1 then
            bar.spr.variant = 2
            bar.spr:reset()
        end
    end
end

local function draw_status(self, no_blink)
    if self.status_timer > 0 then
        self.status_timer = self.status_timer - 1
        if not no_blink and self.status_timer <= 30 then
            if I.band(self.status_timer, 2) == 0 then
                return
            end
        end
        if self.spr_status then
            self.spr_status:update()
            self.spr_status:display(self.status_x, self.status_y)
        end
    end
end

local function setup_victory_ui(self)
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
    self.lives_count_tick = 0
end

local function draw_results_1up_ui(self)
    if not self.result_sprites then return end
    for i = 1, 4 do
        local item = self.result_sprites[i]
        item.spr:update()
        item.spr:display(item.x, item.y)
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
    counter.spr:display(counter.x, counter.y)
end

local function return_to_hub(self)
    local zone = sa3.stage.zone or 0
    if sa3.stage and sa3.stage.warp then
        sa3.stage.warp(zone * 10 + ACT_HUB, self.tunables.return_warp_id)
    end
    self:despawn(false)
end

return {
    priority = 0x2100,
    auto_cull = false,
    target_count = NUM_DEFEATABLE_ENEMIES,
    time_limit_frames = 3600,
    sound_defeat = "se.bonus_defeated_enemy",
    sound_1up = "se.bonus_1up_counter",

    on_spawn = function(self, props)
        local cfg = self.config or {}
        self.tunables = load_tunables(props, cfg)
        self:set_map_entity_state(-2)
        active_bonus_enemies = self

        if self.tunables.disabled then
            self.phase = "disabled_exit"
            self.exit_wait = 32
            return
        end

        self.phase = "intro"
        self.phase_timer = 216
        self.timer = self.tunables.time_limit_frames
        self.target_enemies = self.tunables.target_enemies
        self.total_targets = self.target_enemies
        self.defeated = 0
        self.prev_defeated = 0
        self.finished = false
        self.status_timer = 60
        self.lives_to_count = 0
        self.lives_count_tick = 0
        self.exit_wait = 0

        local vw = sa3.camera.view_width or 240
        local vh = sa3.camera.view_height or 160
        self.status_x = I.div(vw, 2)
        self.status_y = I.div(vh, 2)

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
        self.spr_timer = {}
        for v = 0, 20 do
            self.spr_timer[v + 1] = self:add_sprite({
                anim = "bonus_ui_timer_digits",
                variant = v,
                priority = 0,
                oam_order = 6,
                world_space = false,
                auto_update = false,
                update_on_spawn = true,
            })
        end

        -- 8-segment kill bar along bottom edge
        local bar_w = NUM_DEFEATABLE_ENEMIES * BAR_ELEM_WIDTH
        local first_x = (I.div(vw, 2) - I.div(bar_w, 2)) + BAR_ELEM_WIDTH
        local bar_y = vh - 10
        self.kill_bars = {}
        for i = 0, NUM_DEFEATABLE_ENEMIES - 1 do
            self.kill_bars[i + 1] = {
                x = first_x + i * BAR_ELEM_WIDTH,
                y = bar_y,
                spr = self:add_sprite({
                    anim = "bonus_ui_bar",
                    variant = 0,
                    priority = 0,
                    oam_order = 0,
                    world_space = false,
                    auto_update = false,
                    update_on_spawn = true,
                }),
            }
        end

        OBJ.set_stage_field("unk4", 2)
    end,

    on_target_defeated = function(self)
        if self.finished then return end
        local p1 = sa3.player()
        if p1 and I.band(p1.move_state, MOVESTATE_IGNORE_INPUT) ~= 0 then
            return
        end
        self.defeated = self.defeated + 1
    end,

    on_update = function(self)
        local phase = self.phase

        if phase == "disabled_exit" then
            lock_players_input(false)
            OBJ.set_stage_field("unk4", 6)
            self.exit_wait = self.exit_wait - 1
            if self.exit_wait <= 0 then
                return_to_hub(self)
            end
            return
        end

        if phase == "intro" then
            OBJ.set_stage_field("unk4", 1)
            lock_players_input(true)
            self.phase_timer = self.phase_timer - 1
            if self.phase_timer <= 0 then
                self.phase = "countdown"
                self.phase_timer = 180
            end
            draw_hud(self)
            return
        end

        if phase == "countdown" then
            lock_players_input(true)
            self.phase_timer = self.phase_timer - 1
            if self.phase_timer <= 0 then
                unlock_players_input()
                set_status_tile(self, 0) -- START!
                self.status_timer = 128
                self.phase = "play"
                OBJ.set_stage_field("unk4", 3)
                OBJ.set_stage_field("unk85", 1)
            elseif self.phase_timer == 120 then
                self.status_timer = 60
                set_status_tile(self, 5) -- "2"
            elseif self.phase_timer == 60 then
                self.status_timer = 60
                set_status_tile(self, 4) -- "1"
            end
            draw_status(self, true)
            draw_hud(self)
            return
        end

        if phase == "play" then
            -- Advance newly filled kill bar segments (variant 0 -> 1 -> 2)
            local cap_bar = self.defeated
            if cap_bar > NUM_DEFEATABLE_ENEMIES then cap_bar = NUM_DEFEATABLE_ENEMIES end
            for i = self.prev_defeated + 1, cap_bar do
                local bar = self.kill_bars[i]
                if bar then
                    bar.spr.variant = 1
                    bar.spr:reset()
                end
            end
            self.prev_defeated = self.defeated

            self.timer = self.timer - 1
            if self.defeated >= self.target_enemies or self.timer <= 0 then
                if self.timer < 0 then self.timer = 0 end
                self.finished = true
                self.status_timer = 128
                lock_players_input(false)
                OBJ.set_stage_field("unk4", 6)

                if self.defeated >= self.target_enemies then
                    set_status_tile(self, 1, 60) -- CLEAR!
                    draw_hud(self)
                    self.phase_timer = 100
                    setup_victory_ui(self)
                    self.phase = "win_wait"
                else
                    set_status_tile(self, 2) -- TIME UP!
                    self.phase_timer = 30
                    draw_hud(self)
                    self.phase = "timeup_wait"
                end
                return
            end

            -- Check player death ("MISS!")
            local p1 = sa3.player()
            if p1 and I.band(p1.move_state, MOVESTATE_DEAD) ~= 0 then
                self.finished = true
                self.status_timer = 128
                self.phase_timer = 60
                lock_players_input(false)
                set_status_tile(self, 3) -- MISS!
                OBJ.set_stage_field("unk4", 6)
                self.phase = "miss_wait"
                draw_hud(self)
                return
            end

            local prev_st = self.status_timer
            draw_status(self, false)
            if prev_st ~= 0 and self.status_timer == 0 then
                OBJ.set_stage_field("unk85", 0)
            end
            draw_hud(self)
            return
        end

        if phase == "miss_wait" then
            self.status_timer = self.status_timer - 1
            if self.status_timer <= 0 then
                self.status_timer = 128
                self.exit_wait = 32
                self.phase = "exit_wait"
            end
            draw_hud(self)
            return
        end

        if phase == "timeup_wait" then
            lock_players_input(false)
            self.status_timer = self.status_timer - 1
            if self.status_timer <= 0 then
                self.status_timer = 128
                self.exit_wait = 32
                self.phase = "exit_wait"
            end
            draw_hud(self)
            return
        end

        if phase == "exit_wait" then
            lock_players_input(false)
            if self.status_timer == 1 then
                self.status_timer = 2
                if self.phase_timer == 0 then
                    self.exit_wait = self.exit_wait - 1
                    if self.exit_wait <= 0 then
                        return_to_hub(self)
                        return
                    end
                else
                    self.phase_timer = self.phase_timer - 1
                end
            end
            draw_status(self, true)
            draw_hud(self)
            return
        end

        if phase == "win_wait" then
            lock_players_input(false)
            self.status_timer = self.status_timer - 1
            if self.status_timer <= 0 then
                self.status_timer = 128
                self.exit_wait = 32
                self.phase = "win_results"
            end
            draw_hud(self)
            return
        end

        if phase == "win_results" then
            lock_players_input(false)
            if self.status_timer == 1 then
                self.status_timer = 2
                if self.phase_timer == 0 then
                    self.exit_wait = self.exit_wait - 1
                    if self.exit_wait <= 0 then
                        return_to_hub(self)
                        return
                    end
                else
                    self.phase_timer = self.phase_timer - 1
                end
            end
            draw_results_1up_ui(self)
            draw_status(self, true)
            draw_hud(self)
        end
    end,

    on_despawn = function(self)
        if active_bonus_enemies == self then
            active_bonus_enemies = nil
        end
    end,
}
