-- Step 3D TEAMUPS targeted overwrites, pair moves/tricks, and no-rebuild tunable edits.

sa3.moves.add("teamups.knux_anyone_tag", {
    on_enter = function(p) end,
    on_update = function(p) p:set_state("shared.ground") end,
})

sa3.moves.add("teamups.pair_trick_up", {
    on_enter = function(p) end,
    on_update = function(p) p:set_state("shared.airborne_keep_anim") end,
})

sa3.moves.add("teamups.pair_atk_air", {
    on_enter = function(p) end,
    on_update = function(p) p:set_state("shared.airborne_keep_anim") end,
})

-- Overwrite Tails' interactions.sonic.as_partner only (Tails+Knuckles must stay vanilla)
sa3.characters.overwrite("tails", {
    interactions = {
        sonic = {
            as_partner = {
                animations = {
                    idle = "tails.await_input_a",
                },
                partner_ai = "vanilla",
            },
        },
    },
})

-- Overwrite Knuckles' anyone tag action (Sonic+Knuckles must stay tag.knuckles_ground)
-- and add pair moves for partner teamups.char_x only (not Tails)
sa3.characters.overwrite("knuckles", {
    interactions = {
        anyone = {
            as_partner = {
                tag_action = {
                    ground = "teamups.knux_anyone_tag",
                },
            },
        },
        ["teamups.char_x"] = {
            as_leader = {
                moves = {
                    trick_up = "teamups.pair_trick_up",
                    attack_air = "teamups.pair_atk_air",
                },
            },
        },
    },
})

-- No-rebuild tunable edits to moves/tag.lua and partner_ai/vanilla.lua
sa3.moves.overwrite("tag.hold_jump", {
    tunables = {
        impulse_q = 0x600,
    },
})

local ai = sa3.partner_ai.get("vanilla")
if ai ~= nil and ai.tunables ~= nil then
    ai.tunables.follow_offset_mask = 0x0FFF
    sa3.partner_ai.replace("vanilla", ai)
end
