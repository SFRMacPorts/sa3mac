-- Multiplayer Mode: Single-Pak (Step 4D; sa3.mp_modes).
-- Replaces the hardcoded GAME_MODE_MP_SINGLE_PACK physics & 0x42 ability_bits in C.

return {
    name = "SINGLE-PAK",
    min_players = 2,
    max_players = 4,
    shared_lives = false,
    allow_tag_actions = false,
    allow_duplicate_characters = true,
    hide_limbs = true,
    -- Uniform Single-Pak physics & ability flags (spin_dash + spin_roll = 0x42)
    override_ability_bits = { "spin_dash", "spin_roll" },
    override_physics = {
        max_speed = 7.5,
        top_speed_margin = 2.0,
        accel = 12 / 256,
        decel = 0.25,
    },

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
