-- Multiplayer Mode: Co-op Story (Step 4D; sa3.mp_modes).

return {
    name = "CO-OP STORY",
    min_players = 2,
    max_players = 2,
    shared_lives = true,
    allow_tag_actions = true,
    allow_duplicate_characters = false,

    on_enter = function(st, params)
        st.stage_id = params and params.stage_id or nil
        st.active = true
    end,

    on_update = function(st)
        st.frames = (st.frames or 0) + 1
    end,

    on_exit = function(st)
        st.active = false
    end,
}
