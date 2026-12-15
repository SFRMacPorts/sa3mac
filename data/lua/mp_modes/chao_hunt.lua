-- Multiplayer Mode: Chao Hunt (Step 4D; sa3.mp_modes).

return {
    name = "CHAO HUNT",
    min_players = 2,
    max_players = 4,
    shared_lives = false,
    allow_tag_actions = false,
    allow_duplicate_characters = true,
    tunables = {
        target_chao = 5,
        time_limit_frames = 10800, -- 3 minutes
    },

    on_enter = function(st, params)
        st.stage_id = params and params.stage_id or nil
        st.scores = { 0, 0, 0, 0 }
        st.frames_left = 10800
        st.active = true
    end,

    on_update = function(st)
        st.frames_left = st.frames_left - 1
        if st.frames_left <= 0 and sa3.mp_modes and sa3.mp_modes.stop then
            sa3.mp_modes.stop()
        end
    end,

    on_exit = function(st)
        st.active = false
    end,
}
