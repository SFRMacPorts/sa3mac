-- Multiplayer Mode: VS Race (Step 4D; sa3.mp_modes).

return {
    name = "VS RACE",
    min_players = 2,
    max_players = 4,
    shared_lives = false,
    allow_tag_actions = false,
    allow_duplicate_characters = true,
    tunables = {
        finish_countdown_frames = 1800, -- 30 seconds after 1st place crosses goal
    },

    on_enter = function(st, params)
        st.stage_id = params and params.stage_id or nil
        st.finish_order = {}
        st.countdown = nil
        st.active = true
    end,

    on_update = function(st)
        st.frames = (st.frames or 0) + 1
        if st.countdown ~= nil then
            st.countdown = st.countdown - 1
            if st.countdown <= 0 and sa3.mp_modes and sa3.mp_modes.stop then
                sa3.mp_modes.stop()
            end
        end
    end,

    on_exit = function(st)
        st.active = false
    end,
}
