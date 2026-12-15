-- Arbitrary pure-Lua Special Stage ("CUSTOM STAR CATCHER") for sa3.special_stage.
-- Proves a mod can build a completely custom minigame with zero hardcoded C rules:
-- custom 2D movement/collision, HUD canvas rendering (widescreen-aware), pause support,
-- win/lose transitions via ss:finish(...), and campaign/mod collectible rewards.

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function persist_flag(key, val)
    if sa3 and sa3.storage and sa3.storage.set then
        sa3.storage.set(key, val)
        if sa3.storage.save then
            sa3.storage.save()
        end
    end
end

local function spawn_entities(st, w, h)
    local stars = {}
    local target = st.target_stars or 5
    for i = 1, target do
        local angle = (i - 1) * (2.0 * math.pi / target)
        local rx = math.floor(w * 0.30)
        local ry = math.floor(h * 0.28)
        stars[i] = {
            x = (w * 0.5) + math.cos(angle) * rx,
            y = (h * 0.52) + math.sin(angle) * ry,
            collected = false,
            phase = i * 0.9,
        }
    end
    st.stars_list = stars

    st.hazards = {
        { x = w * 0.28, y = h * 0.35, vx = 1.4, vy = 1.1 },
        { x = w * 0.72, y = h * 0.68, vx = -1.3, vy = -1.2 },
    }
end

local function award_rewards(st)
    if st.rewarded then
        return
    end
    st.rewarded = true

    local zone = st.zone or 0
    local ns = st.reward_namespace or "custom_stars"

    -- 1. Custom mod collectible in unified sa3.save
    if sa3 and sa3.save and sa3.save.set_collectible then
        sa3.save.set_collectible(ns, "star_zone_" .. tostring(zone), true)
    end

    -- 2. Active campaign emerald via campaign-driven sa3.emeralds API (falls back to sa3.save)
    if sa3 and sa3.emeralds and sa3.emeralds.collect then
        st.emerald_newly_collected = sa3.emeralds.collect(zone)
        if sa3.emeralds.all and sa3.emeralds.all() and sa3.save then
            local flags = tonumber(sa3.save.unlock_flags) or 0
            if (flags & 4) == 0 then
                sa3.save.unlock_flags = flags | 4
                st.unlocked_extra = true
            end
        end
    elseif sa3 and sa3.save and sa3.save.set_collectible then
        sa3.save.set_collectible("chaos_emeralds", "emerald_" .. tostring(zone), true)
    end

    if sa3 and sa3.save and sa3.save.save then
        sa3.save.save()
    end

    persist_flag("custom_demo_won", true)
    persist_flag("custom_demo_stars", st.stars or 0)
end

return {
    name = "CUSTOM STAR CATCHER",
    music = "mus.special_stage",
    tunables = {
        target_stars = 5,
        time_limit_frames = 600, -- 10 seconds
        player_speed = 2.5,
        boost_speed = 4.2,
        reward_namespace = "custom_stars",
    },

    on_enter = function(st, ss, params)
        local cfg = (ss and ss.config and ss.config.tunables) or {}
        local w, h, cx, cy = 240, 160, 120, 80
        if ss and ss.viewport then
            w, h, cx, cy = ss:viewport()
        end

        st.zone = (params and params.zone) or 0
        st.emerald_index = (params and params.emerald_index) or (st.zone + 1)
        st.character_index = (params and params.character_index) or 0
        st.character_id = (params and (params.character_id or params.character)) or "sonic"
        st.select_mode = (params and params.select_mode) and true or false
        st.target_stars = tonumber(cfg.target_stars) or 5
        st.player_speed = tonumber(cfg.player_speed) or 2.5
        st.boost_speed = tonumber(cfg.boost_speed) or 4.2
        st.reward_namespace = cfg.reward_namespace or "custom_stars"

        st.px = cx
        st.py = cy
        st.stars = 0
        st.invuln = 0
        st.frame = 0
        st.draw_frames = 0
        st.frames_left = tonumber(cfg.time_limit_frames) or 600
        st.outcome = "playing" -- "playing" | "won" | "lost"
        st.result_timer = 0
        st.rewarded = false
        st.unlocked_extra = false
        st.drew_logged = false

        spawn_entities(st, w, h)

        if ss then
            if ss.set_mode then
                -- OBJ_ON | OBJ_1D_MAP (pure 2D HUD canvas minigame, no stale BGs)
                ss:set_mode(0x1040)
            end
            if ss.clear_floor_hblank then
                ss:clear_floor_hblank()
            end
            if ss.set_blend then
                ss:set_blend(0, 0, 0)
            end
            if ss.set_status then
                ss:set_status({
                    mode2_active = false,
                    can_pause = true,
                    in_results = false,
                    stage_state = 3,
                })
            end
            if ss.play_music then
                ss:play_music("mus.special_stage")
            end
        end

        persist_flag("custom_demo_entered", true)
    end,

    on_update = function(st, ss)
        st.frame = (st.frame or 0) + 1

        local w, h = 240, 160
        if ss and ss.viewport then
            w, h = ss:viewport()
        end

        local inp = (ss and ss.input and ss:input()) or {}

        -- Result screen wait & clean exit via ss:finish(...)
        if st.outcome ~= "playing" then
            st.result_timer = (st.result_timer or 0) + 1
            local dismiss = inp.a_pressed or inp.start_pressed or (st.result_timer >= 90)
            if dismiss and ss and ss.finish then
                local action
                if st.outcome == "won" then
                    if st.unlocked_extra and not st.select_mode then
                        action = "extra_unlock"
                    elseif st.select_mode then
                        action = "title"
                    else
                        action = "hub"
                    end
                else
                    action = st.select_mode and "retry" or "hub"
                end
                ss:finish({
                    action = action,
                    zone = st.zone,
                    character = st.character_index,
                    save = (st.outcome == "won"),
                })
            end
            return
        end

        -- Pause support
        if inp.start_pressed and ss and ss.open_pause and not (ss.is_paused and ss:is_paused()) then
            ss:open_pause()
            return
        end

        -- Player movement (with A/jump boost)
        local spd = (inp.a or inp.jump_held) and st.boost_speed or st.player_speed
        if inp.left then st.px = st.px - spd end
        if inp.right then st.px = st.px + spd end
        if inp.up then st.py = st.py - spd end
        if inp.down then st.py = st.py + spd end
        st.px = clamp(st.px, 12, w - 12)
        st.py = clamp(st.py, 24, h - 12)

        if st.invuln > 0 then
            st.invuln = st.invuln - 1
        end

        -- Collect stars
        local list = st.stars_list or {}
        for i = 1, #list do
            local star = list[i]
            if not star.collected then
                local dx = st.px - star.x
                local dy = st.py - star.y
                if (dx * dx + dy * dy) <= 144 then
                    star.collected = true
                    st.stars = st.stars + 1
                    if ss and ss.play_sound then
                        ss:play_sound("se.ring_old_2")
                    end
                end
            end
        end

        -- Move hazards & knock back player on hit
        local hazards = st.hazards or {}
        for i = 1, #hazards do
            local hz = hazards[i]
            hz.x = hz.x + hz.vx
            hz.y = hz.y + hz.vy
            if hz.x < 10 or hz.x > (w - 10) then hz.vx = -hz.vx end
            if hz.y < 24 or hz.y > (h - 10) then hz.vy = -hz.vy end
            if st.invuln == 0 then
                local dx = st.px - hz.x
                local dy = st.py - hz.y
                if (dx * dx + dy * dy) <= 100 then
                    st.invuln = 45
                    st.frames_left = math.max(1, st.frames_left - 60)
                    if ss and ss.play_sound then
                        ss:play_sound("se.abort")
                    end
                end
            end
        end

        -- Win check
        if st.stars >= st.target_stars then
            st.outcome = "won"
            st.result_timer = 0
            award_rewards(st)
            if ss and ss.play_music then
                ss:play_music("mus.special_stage_clear")
            end
            if ss and ss.set_status then
                ss:set_status({
                    mode2_active = false,
                    can_pause = false,
                    in_results = true,
                    stage_state = 6,
                })
            end
            return
        end

        -- Lose check (time expired)
        st.frames_left = st.frames_left - 1
        if st.frames_left <= 0 then
            st.outcome = "lost"
            st.result_timer = 0
            persist_flag("custom_demo_lost", true)
            if ss and ss.play_music then
                ss:play_music("mus.special_stage_result_no_emerald")
            end
            if ss and ss.set_status then
                ss:set_status({
                    mode2_active = false,
                    can_pause = false,
                    in_results = true,
                    stage_state = 6,
                })
            end
        end
    end,

    on_draw = function(st, ss, hud)
        if hud == nil then
            return
        end
        st.draw_frames = (st.draw_frames or 0) + 1
        if not st.drew_logged then
            st.drew_logged = true
            persist_flag("custom_demo_drew", true)
        end

        local w = hud.width or 240
        local h = hud.height or 160

        -- Deep space backdrop + subtle grid
        hud:fill_rect(0, 0, w, h, hud:rgb(12, 16, 40))
        hud:fill_rect(0, 0, w, 18, hud:rgb(24, 32, 72))

        -- Stars to collect
        local list = st.stars_list or {}
        local star_col = hud:rgb(255, 224, 64)
        local star_hi = hud:rgb(255, 255, 200)
        for i = 1, #list do
            local star = list[i]
            if not star.collected then
                local bob = math.floor(math.sin((st.frame or 0) * 0.12 + (star.phase or 0)) * 2.0)
                local sx = math.floor(star.x)
                local sy = math.floor(star.y) + bob
                hud:fill_rect(sx - 4, sy - 4, 8, 8, star_col)
                hud:fill_rect(sx - 2, sy - 2, 4, 4, star_hi)
            end
        end

        -- Hazards
        local hazards = st.hazards or {}
        local haz_col = hud:rgb(232, 48, 64)
        for i = 1, #hazards do
            local hz = hazards[i]
            hud:fill_rect(math.floor(hz.x) - 4, math.floor(hz.y) - 4, 8, 8, haz_col)
        end

        -- Player marker (blinks while invulnerable)
        if (st.invuln or 0) == 0 or ((st.invuln & 4) == 0) then
            local px = math.floor(st.px or (w * 0.5))
            local py = math.floor(st.py or (h * 0.5))
            hud:fill_rect(px - 5, py - 5, 10, 10, hud:rgb(64, 176, 255))
            hud:draw_rect(px - 6, py - 6, 12, 12, hud:rgb(255, 255, 255))
        end

        -- Top HUD bar
        local secs = math.max(0, math.floor(((st.frames_left or 0) + 59) / 60))
        hud:draw_text(6, 5, "STAR CATCHER", hud:rgb(255, 224, 96))
        hud:draw_text(w - 116, 5, string.format("STARS %d/%d", st.stars or 0, st.target_stars or 5), hud:rgb(255, 255, 255))
        hud:draw_text(w - 42, 5, string.format("T:%02d", secs), hud:rgb(144, 224, 255))

        -- Outcome overlay banner
        if st.outcome == "won" then
            local bx = math.floor((w - 176) * 0.5)
            local by = math.floor((h - 44) * 0.5)
            hud:fill_rect(bx, by, 176, 44, hud:rgb(16, 56, 32))
            hud:draw_rect(bx, by, 176, 44, hud:rgb(128, 255, 160))
            hud:draw_text(bx + 24, by + 10, "STAGE CLEAR!", hud:rgb(255, 240, 112))
            hud:draw_text(bx + 18, by + 24, "EMERALD AWARDED", hud:rgb(255, 255, 255))
        elseif st.outcome == "lost" then
            local bx = math.floor((w - 160) * 0.5)
            local by = math.floor((h - 44) * 0.5)
            hud:fill_rect(bx, by, 160, 44, hud:rgb(64, 16, 24))
            hud:draw_rect(bx, by, 160, 44, hud:rgb(255, 112, 112))
            hud:draw_text(bx + 36, by + 10, "TIME OVER", hud:rgb(255, 160, 160))
            hud:draw_text(bx + 26, by + 24, "TRY AGAIN...", hud:rgb(255, 255, 255))
        end
    end,

    on_test_trigger = function(st, ss, cmd)
        if cmd == "force_win" then
            local list = st.stars_list or {}
            for i = 1, #list do
                list[i].collected = true
            end
            st.stars = st.target_stars or 5
            return true
        elseif cmd == "force_lose" or cmd == "lap1_fail" then
            st.frames_left = 1
            return true
        end
        return false
    end,

    on_exit = function(st, ss)
        persist_flag("custom_demo_exited", true)
    end,
}
