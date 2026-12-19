-- Bonus Game: Capsule (Step 4D; sa3.bonus_games, id "capsule").
-- Default vanilla mode (`use_vanilla_c = true`) executes SA3's faithful C Capsule
-- minigame while honoring any overwritten `tunables` (`sa3.bonus_games.overwrite`).
-- Mods can run completely arbitrary Lua gameplay by calling `sa3.bonus_games.replace("capsule", ...)`
-- or `sa3.bonus_games.overwrite("capsule", { mode = "lua", on_enter = ..., on_update = ..., on_draw = ... })`.

return {
    name = "CAPSULE BONUS GAME",
    music = "mus.minigame",
    use_vanilla_c = true,
    tunables = {
        time_limit_frames = 1800, -- 30 seconds (DURATION_FRAMES(0, 30))
        target_scores = { 5, 8, 12, 15, 18, 22, 25 }, -- per zone 1..7 (kBonusCapsuleTargetScores)
        lives_tier_fast_frames = 900, -- >= 15s left -> 5 lives
        lives_tier_mid_frames = 300,  -- >= 5s left  -> 2 lives
        lives_tier_fast = 5,
        lives_tier_mid = 2,
        lives_tier_base = 1,
        return_warp_id = 6,
    },

    on_enter = function(st, params)
        local def = (sa3 and sa3.bonus_games and sa3.bonus_games.get) and sa3.bonus_games.get("capsule") or nil
        local t = (def and def.tunables) or {}
        local zone = (params and params.zone) or 0
        local scores = t.target_scores or { 5, 8, 12, 15, 18, 22, 25 }
        st.character = (params and params.character) or "sonic"
        st.partner = (params and params.partner) or "tails"
        st.zone = zone
        st.score = 0
        st.target_score = t.target_score or scores[zone + 1] or scores[#scores] or 5
        st.frames_left = t.time_limit_frames or 1800
        st.return_warp_id = (params and params.return_warp_id) or t.return_warp_id or 6
        st.tunables = t
        st.finished = false
    end,

    on_update = function(st)
        if st.finished then
            return
        end
        st.frames_left = st.frames_left - 1
        local won = (st.score >= st.target_score)
        if won or st.frames_left <= 0 then
            st.finished = true
            local t = st.tunables or {}
            local lives = 0
            if won then
                if st.frames_left >= (t.lives_tier_fast_frames or 900) then
                    lives = t.lives_tier_fast or 5
                elseif st.frames_left >= (t.lives_tier_mid_frames or 300) then
                    lives = t.lives_tier_mid or 2
                else
                    lives = t.lives_tier_base or 1
                end
            end
            if sa3.bonus_games and sa3.bonus_games.finish then
                sa3.bonus_games.finish({ won = won, lives = lives, warp_id = st.return_warp_id })
            elseif sa3.bonus_games and sa3.bonus_games.stop then
                sa3.bonus_games.stop()
            end
        end
    end,

    on_exit = function(st)
        st.finished = true
    end,
}
