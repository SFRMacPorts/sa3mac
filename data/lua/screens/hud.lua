-- Stage HUD screen (Single Player, Hub, Chao Playground, Co-op, and Multi-Pak MP).
-- Registered on `sa3.screens` as `"hud"`. Mods can customize layout fields with:
--   sa3.screens.overwrite("hud", { ring_pos = { x = ..., y = ... } })

-- Sprite animation IDs
local ANIMATION_CHAO_EMERALD      = 856
local ANIMATION_CHAO_PROGRESS     = 857
local ANIMATION_ASCII             = 1122
local ANIMATION_UI_CHARACTER_TYPE = 1420
local ANIMATION_UI_TIME_LABEL     = 1421
local ANIMATION_UI_SPECIAL_KEY    = 1422
local ANIMATION_LIFE_ICONS        = 1423
local ANIMATION_ZONE_NAME         = 1424
local ANIMATION_MP_INDICATOR      = 1425
local ANIMATION_MP_GOAL_FLAG      = 1514
local ANIMATION_MP_START_ICON     = 1515

-- OAM ordering & sprite flags
local OAM_ORDER_CHAO_HUD               = 3
local OAM_ORDER_ICON_FRONT             = 5
local OAM_ORDER_HUD_DEFAULT            = 6
local FRAME_BIT_MASK_SKIP_PALETTE_LOAD = 0x40000

-- Audio & stage constants
local SFX_STAGE_TIMER_WARNING    = 0x8B
local LEVEL_CHAO_PLAYGROUND      = 11 -- LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)
local SLIDE_OFFSET_MAX           = 16
local TIME_WARN_START_FRAMES     = 32400 -- 9'00"00
local TIME_WARN_SFX_START_FRAMES = 34799 -- 9'40"00 (SP)
local MP_TIME_WARN_SFX_START     = 34799 -- 0x87EF (MP)
local WARN_BLINK_BIT             = 0x10

-- Game modes
local PLAY_MODE_TIME_TRIAL      = 3
local PLAY_MODE_BOSS_TIME_TRIAL = 4
local GAME_MODE_MP_STORY_COOP   = 5
local GAME_MODE_MP_MULTI_PACK   = 6

-- ASCII glyph variants in ANIMATION_ASCII: '0'..'9' (16..25), '\'' (7), '"' (2)
local GLYPH_APOSTROPHE = 10
local GLYPH_QUOTE      = 11

local ASCII_VARIANTS = {
    [0] = 16, [1] = 17, [2] = 18, [3] = 19, [4] = 20,
    [5] = 21, [6] = 22, [7] = 23, [8] = 24, [9] = 25,
    [GLYPH_APOSTROPHE] = 7,
    [GLYPH_QUOTE]      = 2,
}

local WARN_COLOR_OPTS = { colors = "hud.warning" }

-- ---------------------------------------------------------------------------
-- Helpers
-- ---------------------------------------------------------------------------

local function clamp(val, lo, hi)
    if val < lo then
        return lo
    elseif val > hi then
        return hi
    end
    return val
end

local function is_valid_team_size(ts)
    return ts == 1 or ts == 2
end

local function find_stage_team_size(stage_list, world_team_size, stage_id, level)
    if type(stage_list) ~= "table" then
        return nil
    end
    for i = 1, #stage_list do
        local entry = stage_list[i]
        local matches_id = (stage_id ~= nil) and (entry.stage_id == stage_id)
        local matches_level = (level ~= nil) and (entry.level_id == level or entry.level == level)
        if matches_id or matches_level then
            return entry.team_size or world_team_size
        end
    end
    return nil
end

local function resolve_world_team_size(hud_state)
    if not (sa3.worlds and sa3.worlds.list and sa3.worlds.get) then
        return nil
    end
    local stage_id = sa3.stage and sa3.stage.stage_id or nil
    local level = (hud_state and hud_state.level) or (sa3.stage and sa3.stage.level)
    local world_ids = sa3.worlds.list()

    for i = 1, #world_ids do
        local world = sa3.worlds.get(world_ids[i])
        if world then
            local ts = find_stage_team_size(world.acts, world.team_size, stage_id, level)
                or find_stage_team_size(world.boss_stages, world.team_size, stage_id, level)
                or find_stage_team_size(world.bonus_stages, world.team_size, stage_id, level)

            if not ts then
                local is_hub_id = (stage_id ~= nil) and (world.hub_stage == stage_id)
                local is_hub_lvl = (level ~= nil) and (world.hub_level_id == level or world.hub_level == level)
                if is_hub_id or is_hub_lvl then
                    ts = world.team_size
                end
            end

            if is_valid_team_size(ts) then
                return ts
            end
        end
    end
    return nil
end

local function resolve_team_size(params, hud_state)
    if params and is_valid_team_size(params.team_size) then
        return params.team_size
    end
    if hud_state and is_valid_team_size(hud_state.team_size) then
        return hud_state.team_size
    end
    if sa3.stage and is_valid_team_size(sa3.stage.team_size) then
        return sa3.stage.team_size
    end

    local world_ts = resolve_world_team_size(hud_state)
    if world_ts then
        return world_ts
    end

    if sa3.campaigns and sa3.campaigns.get_chapter then
        local ok, chapter = pcall(sa3.campaigns.get_chapter)
        if ok and type(chapter) == "table" and is_valid_team_size(chapter.team_size) then
            return chapter.team_size
        end
    end

    if sa3.characters and sa3.characters.list then
        local ok, char_ids = pcall(sa3.characters.list)
        if ok and type(char_ids) == "table" and #char_ids <= 1 then
            return 1
        end
    end

    return 2
end

local function create_ascii_sprites()
    local digits = {}
    for glyph, variant in pairs(ASCII_VARIANTS) do
        digits[glyph] = sa3.ui.hud_sprite(ANIMATION_ASCII, variant, { oam_order = OAM_ORDER_HUD_DEFAULT })
    end
    return digits
end

local function reset_sprite_if_present(spr)
    if spr then
        spr:reset()
    end
end

local function reset_stage_sprites(state)
    for i = 0, GLYPH_QUOTE do
        state.digits[i]:reset()
    end
    state.p1_life:reset()
    reset_sprite_if_present(state.p2_life)
    reset_sprite_if_present(state.sp_key)
    reset_sprite_if_present(state.team_type)
    state.time_label:reset()
    reset_sprite_if_present(state.zone_name)
end

local function reset_mp_sprites(state)
    for i = 0, GLYPH_QUOTE do
        state.digits[i]:reset()
    end
    for i = 1, 4 do
        state.mp_life[i]:reset()
    end
    state.mp_arrow_partner:reset()
    state.mp_arrow_other:reset()
    reset_sprite_if_present(state.team_type)
    state.mp_start:reset()
    state.mp_goal:reset()
end

local function resolve_ring_counter_pos(ctx, view_w)
    local custom_pos = ctx.config and ctx.config.ring_pos
    if type(custom_pos) == "table" then
        local rx = custom_pos.x or custom_pos[1] or 48
        local ry = custom_pos.y or custom_pos[2] or 18
        return rx, ry
    end
    local rx = (view_w < 184) and 26 or 48
    return rx, 18
end

local function draw_digit(spr, x, y, use_warning_palette)
    if use_warning_palette then
        spr:draw(x, y, WARN_COLOR_OPTS)
    else
        spr:draw(x, y)
    end
end

local function is_gameplay_act(zone, act)
    -- Zones 1..6: Acts 0..2 are Special/Hub/World Map; Acts 3+ are playable stages, bosses, or bonus games.
    -- Zone 7 (Final) and Zone 8 (Extra) always use the gameplay timer/ring HUD.
    return ((act > 2) and (zone <= 6)) or (zone == 7) or (zone == 8)
end

-- ---------------------------------------------------------------------------
-- Shared HUD Element Renderers
-- ---------------------------------------------------------------------------

local function draw_timer_digits(digits, hud_state, center_x, slide_y, warn)
    local digit_y = 18 - slide_y
    local punct_y = 17 - slide_y

    draw_digit(digits[hud_state.timer_cs_tens],   center_x + 24, digit_y, warn)
    draw_digit(digits[hud_state.timer_cs_ones],   center_x + 32, digit_y, warn)
    digits[GLYPH_QUOTE]:draw(center_x + 17, punct_y)
    draw_digit(digits[hud_state.timer_secs_tens], center_x + 2,  digit_y, warn)
    draw_digit(digits[hud_state.timer_secs_ones], center_x + 10, digit_y, warn)
    digits[GLYPH_APOSTROPHE]:draw(center_x - 3, punct_y)
    draw_digit(digits[hud_state.timer_mins],      center_x - 10, digit_y, warn)
end

local function draw_ring_counter(ctx, digits, hud_state, view_w, slide_y)
    local rings = clamp(hud_state.rings, 0, 999)
    local hundreds = rings // 100
    local tens     = (rings % 100) // 10
    local ones     = rings % 10

    local warn = (hud_state.rings == 0) and ((hud_state.timer & WARN_BLINK_BIT) ~= 0)
    local rx, ry = resolve_ring_counter_pos(ctx, view_w)
    local draw_y = ry - slide_y

    draw_digit(digits[hundreds], rx - 8, draw_y, warn)
    draw_digit(digits[tens],     rx,     draw_y, warn)
    draw_digit(digits[ones],     rx + 8, draw_y, warn)
end

local function draw_lives_counter(digits, lives_raw, y)
    local lives = clamp(lives_raw, 0, 99)
    if lives >= 10 then
        local tens = lives // 10
        local ones = lives % 10
        digits[tens]:draw(36, y)
        digits[ones]:draw(44, y)
    else
        digits[lives]:draw(36, y)
    end
end

local function draw_chao_playground_overlay(state, hud_state, view_w)
    local offset_x = (view_w - 240) // 2
    local zone_x    = (view_w == 240) and 160 or math.max(52, offset_x + 160)
    local count_x   = (view_w == 240) and 180 or clamp(offset_x + 180, 60, view_w - 44)
    local emerald_x = (view_w == 240) and 208 or math.min(view_w - 16, count_x + 28)

    state.chao_zone:draw(zone_x, 40)
    state.chao_count:draw(count_x, 58)
    if hud_state.emerald_collected then
        state.chao_emerald:draw(emerald_x, 58)
    end
end

-- ---------------------------------------------------------------------------
-- Stage / Hub / Co-op HUD & Multi-Pak MP HUD
-- ---------------------------------------------------------------------------

local function draw_stage_hud(ctx, state, hud_state)
    local slide_y = state.slide_offset
    local view_w  = hud_state.display_width
    local view_h  = hud_state.display_height
    local zone    = hud_state.zone
    local act     = hud_state.act
    local mode    = hud_state.game_mode
    local digits  = state.digits

    local show_special_key = (hud_state.act_sp_key_taken ~= 0)

    if is_gameplay_act(zone, act) then
        local time_warn = false
        if hud_state.disable_time_limit == 0 then
            if (hud_state.level_timer >= TIME_WARN_START_FRAMES) and ((hud_state.timer & WARN_BLINK_BIT) ~= 0) then
                time_warn = true
            end
            if (hud_state.level_timer > TIME_WARN_SFX_START_FRAMES) and (hud_state.timer_rem_frames == 0) then
                sa3.ui.play_sfx_id(SFX_STAGE_TIMER_WARNING)
            end
        end

        -- Shift timer right on narrow zoom viewports (< 184px) so it never collides with the ring counter
        local timer_cx = (view_w < 184) and math.max(view_w // 2, 78) or (view_w // 2)
        draw_timer_digits(digits, hud_state, timer_cx, slide_y, time_warn)
        if view_w >= 140 then
            state.time_label:draw(timer_cx - 32, 7 - slide_y)
        end

        draw_ring_counter(ctx, digits, hud_state, view_w, slide_y)
    else
        -- Hub / Chao Playground HUD
        if mode ~= GAME_MODE_MP_STORY_COOP then
            show_special_key = true
            digits[hud_state.special_keys]:draw(36 - slide_y * 2, 40)
        else
            show_special_key = false
        end

        if state.zone_name and (act < 3) and (zone < 7) then
            local zone_x = (view_w == 240) and 112 or math.max(48, view_w - 128)
            state.zone_name:draw(zone_x, slide_y + view_h - 16)
        end

        if state.is_chao_overview then
            draw_chao_playground_overlay(state, hud_state, view_w)
        end
    end

    -- Lives counter (hidden in Time Attack and Boss Time Attack)
    if (mode ~= PLAY_MODE_TIME_TRIAL) and (mode ~= PLAY_MODE_BOSS_TIME_TRIAL) then
        draw_lives_counter(digits, hud_state.lives, slide_y + view_h - 4)
    end

    -- Player & partner life icons (partner icon & team badge hidden in solo mode)
    local icon_y = slide_y + view_h - 19
    local has_partner = (state.team_size or 2) >= 2
    state.p1_life:draw(5, icon_y)
    if has_partner and state.p2_life then
        state.p2_life:draw(15, icon_y)
    end

    if has_partner and state.team_type then
        state.team_type:draw(8 - slide_y * 2, 0)
    end

    if show_special_key and state.sp_key then
        state.sp_key:draw(11 - slide_y * 2, 24)
    end
end

local function draw_mp_hud(ctx, state, hud_state)
    local slide_y = state.slide_offset
    local view_w  = hud_state.display_width
    local view_h  = hud_state.display_height
    local digits  = state.digits

    local time_warn = (hud_state.level_timer > TIME_WARN_START_FRAMES) and ((hud_state.timer & WARN_BLINK_BIT) ~= 0)
    if (hud_state.level_timer > MP_TIME_WARN_SFX_START) and (hud_state.timer_rem_frames == 0) then
        sa3.ui.play_sfx_id(SFX_STAGE_TIMER_WARNING)
    end

    local timer_cx = (view_w < 184) and math.max(view_w // 2, 78) or (view_w // 2)
    draw_timer_digits(digits, hud_state, timer_cx, slide_y, time_warn)
    draw_ring_counter(ctx, digits, hud_state, view_w, slide_y)

    local mp_players = hud_state.mp_players
    if mp_players then
        local bar_y = slide_y + view_h - 19
        for i = 1, 4 do
            local mp = mp_players[i]
            if mp then
                if mp.show_bar then
                    state.mp_life[i]:draw(mp.bar_x, bar_y)
                end
                if mp.show_arrow then
                    local is_partner = mp.is_partner
                    local arrow = is_partner and state.mp_arrow_partner or state.mp_arrow_other
                    local want_var = is_partner and mp.indicator_variant or (mp.indicator_variant + 1)

                    if state.mp_arrow_anim[is_partner] ~= mp.indicator_anim
                        or state.mp_arrow_var[is_partner] ~= want_var then
                        arrow:set(mp.indicator_anim, want_var)
                        state.mp_arrow_anim[is_partner] = mp.indicator_anim
                        state.mp_arrow_var[is_partner] = want_var
                    end

                    arrow:draw(mp.arrow_x, mp.arrow_y, {
                        rotation = mp.arrow_rot,
                        scale_x  = 256,
                        scale_y  = 256,
                        affine   = true,
                    })
                end
            end
        end
    end

    if state.team_type then
        state.team_type:draw(8 - slide_y * 2, 0)
    end
    state.mp_start:draw(8 - slide_y * 2, view_h - 6)
    state.mp_goal:draw(slide_y * 2 + (view_w - 8), view_h - 10)
end

-- ---------------------------------------------------------------------------
-- Initialization
-- ---------------------------------------------------------------------------

local function create_updated_hud_sprite(anim, variant, opts)
    local spr = sa3.ui.hud_sprite(anim, variant, opts)
    spr:update()
    return spr
end

local function init_mp_hud_sprites(state, hud_state)
    local mp_players = hud_state.mp_players
    state.mp_life = {}

    for i = 1, 4 do
        local mp   = mp_players and mp_players[i]
        local anim = (mp and mp.life_anim) or ANIMATION_LIFE_ICONS
        local var  = (mp and mp.life_variant) or 0
        state.mp_life[i] = create_updated_hud_sprite(anim, var, { oam_order = OAM_ORDER_ICON_FRONT })
    end

    local first_mp = mp_players and mp_players[1]
    local ind_anim = (first_mp and first_mp.indicator_anim) or ANIMATION_MP_INDICATOR
    local ind_var  = (first_mp and first_mp.indicator_variant) or 0

    state.mp_arrow_partner = create_updated_hud_sprite(ind_anim, ind_var, {
        oam_order   = OAM_ORDER_ICON_FRONT,
        frame_flags = FRAME_BIT_MASK_SKIP_PALETTE_LOAD,
    })
    state.mp_arrow_other = create_updated_hud_sprite(ind_anim, ind_var + 1, {
        oam_order   = OAM_ORDER_HUD_DEFAULT,
        frame_flags = FRAME_BIT_MASK_SKIP_PALETTE_LOAD,
    })
    state.mp_arrow_anim = { [true] = ind_anim, [false] = ind_anim }
    state.mp_arrow_var  = { [true] = ind_var,  [false] = ind_var + 1 }

    if hud_state.team_type_variant >= 0 then
        state.team_type = create_updated_hud_sprite(ANIMATION_UI_CHARACTER_TYPE, hud_state.team_type_variant, {
            oam_order = OAM_ORDER_HUD_DEFAULT,
        })
    end

    state.mp_start = create_updated_hud_sprite(ANIMATION_MP_START_ICON, 0, { oam_order = OAM_ORDER_HUD_DEFAULT })
    state.mp_goal  = create_updated_hud_sprite(ANIMATION_MP_GOAL_FLAG, 0, { oam_order = OAM_ORDER_HUD_DEFAULT })
end

local function init_stage_hud_sprites(state, hud_state)
    state.p1_life = create_updated_hud_sprite(hud_state.p1_life_anim, hud_state.p1_life_variant, {
        oam_order = OAM_ORDER_ICON_FRONT,
    })

    if state.team_size >= 2 then
        state.p2_life = create_updated_hud_sprite(hud_state.p2_life_anim, hud_state.p2_life_variant, {
            oam_order = OAM_ORDER_HUD_DEFAULT,
        })
    end

    if hud_state.game_mode ~= GAME_MODE_MP_STORY_COOP then
        state.sp_key = create_updated_hud_sprite(ANIMATION_UI_SPECIAL_KEY, 0, { oam_order = OAM_ORDER_HUD_DEFAULT })
    end

    if state.team_size >= 2 and hud_state.team_type_variant >= 0 then
        state.team_type = create_updated_hud_sprite(ANIMATION_UI_CHARACTER_TYPE, hud_state.team_type_variant, {
            oam_order = OAM_ORDER_HUD_DEFAULT,
        })
    end

    state.time_label = create_updated_hud_sprite(ANIMATION_UI_TIME_LABEL, 0, { oam_order = OAM_ORDER_HUD_DEFAULT })

    if (hud_state.act < 3) and (hud_state.zone < 7) then
        state.zone_name = create_updated_hud_sprite(ANIMATION_ZONE_NAME, hud_state.zone, {
            oam_order = OAM_ORDER_HUD_DEFAULT,
        })
    end

    state.is_chao_overview = (hud_state.level == LEVEL_CHAO_PLAYGROUND)
    if state.is_chao_overview then
        local zone = clamp(hud_state.zone, 0, 6)
        state.chao_zone = create_updated_hud_sprite(ANIMATION_CHAO_PROGRESS, zone, {
            oam_order = OAM_ORDER_CHAO_HUD,
            x = 160,
            y = 40,
        })
        state.chao_count = create_updated_hud_sprite(ANIMATION_CHAO_PROGRESS, 7 + hud_state.chao_count, {
            oam_order = OAM_ORDER_CHAO_HUD,
            x = 180,
            y = 58,
        })
        state.chao_emerald = create_updated_hud_sprite(ANIMATION_CHAO_EMERALD, zone, {
            oam_order = OAM_ORDER_CHAO_HUD,
            x = 208,
            y = 58,
        })
    end
end

local function draw_active_hud(ctx, state, hud_state)
    if state.is_mp then
        draw_mp_hud(ctx, state, hud_state)
    else
        draw_stage_hud(ctx, state, hud_state)
    end
end

local function reset_active_hud_sprites(state)
    if state.is_mp then
        reset_mp_sprites(state)
    else
        reset_stage_sprites(state)
    end
end

-- ---------------------------------------------------------------------------
-- Screen Definition
-- ---------------------------------------------------------------------------

return {
    -- Overridable layout fields (e.g. sa3.screens.overwrite("hud", { ring_pos = { x = 120, y = 40 } })).
    ring_pos = { x = 48, y = 18 },

    init = function(ctx, params)
        local hud_state = sa3.stage.hud_state()
        local state = ctx.state

        state.slide_offset = SLIDE_OFFSET_MAX
        state.phase        = "enter"
        state.is_mp        = (params and params.mode == "mp") or (hud_state.game_mode == GAME_MODE_MP_MULTI_PACK)
        state.team_size    = resolve_team_size(params, hud_state)
        state.digits       = create_ascii_sprites()

        if state.is_mp then
            init_mp_hud_sprites(state, hud_state)
        else
            init_stage_hud_sprites(state, hud_state)
        end
    end,

    update = function(ctx)
        local state = ctx.state
        sa3.ui.begin_hud_pass()
        local hud_state = sa3.stage.hud_state()
        local hide_requested = (hud_state.hud_hidden ~= 0)

        if state.phase == "enter" then
            state.slide_offset = state.slide_offset - 1
            if state.slide_offset == 0 then
                state.phase = "idle"
            end
            draw_active_hud(ctx, state, hud_state)

        elseif state.phase == "idle" then
            draw_active_hud(ctx, state, hud_state)
            if hide_requested then
                state.phase = "exit"
            end

        elseif state.phase == "exit" then
            if state.slide_offset < SLIDE_OFFSET_MAX then
                state.slide_offset = state.slide_offset + 1
                draw_active_hud(ctx, state, hud_state)
            end
            if not hide_requested then
                reset_active_hud_sprites(state)
                state.phase = "enter"
            end
        end

        sa3.ui.end_hud_pass()
    end,
}
