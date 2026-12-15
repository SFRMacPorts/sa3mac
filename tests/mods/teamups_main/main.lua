-- Step 3D TEAMUPS contract fixture (teamups.main):
--   - teamups.char_x: custom char with companion = "cheese", has_attack_companion = true,
--     explicit interactions.sonic (both as_leader and as_partner), unknown interactions.ghost_partner,
--     custom tag actions (move + Lua fn), pair animations, pair sounds, on_pair_init / on_pair_update.
--   - Overwrites sonic.interactions["teamups.char_x"].as_partner.animations so Sonic gets a custom
--     pair animation when char_x leads him.
--   - teamups.char_y: unlisted character with interactions.anyone only.

local function copy_of(base_id, name)
    local d = sa3.characters.get(base_id)
    d.number = nil
    d.name = name
    d.interactions = {}
    return d
end

local x_leader_updates = 0

sa3.moves.add("teamups.x_tag_ground", {
    on_enter = function(p)
        sa3.log("TEAMUPS_X_TAG_GROUND")
    end,
    on_update = function(p)
        p:set_state("shared.ground")
    end,
})

sa3.moves.add("teamups.y_tag_ground", {
    on_enter = function(p)
        sa3.log("TEAMUPS_Y_TAG_GROUND")
    end,
    on_update = function(p)
        p:set_state("shared.ground")
    end,
})

sa3.moves.add("teamups.y_tag_air", {
    on_enter = function(p)
        sa3.log("TEAMUPS_Y_TAG_AIR")
    end,
    on_update = function(p)
        p:set_state("shared.airborne_keep_anim")
    end,
})

-- Custom character X (with Cheese companion + Sonic pairing + unknown partner entry)
local char_x = copy_of("sonic", "CHAR_X")
char_x.companion = "cheese"
char_x.abilities.has_attack_companion = true
char_x.interactions = {
    anyone = {
        as_leader = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            team_type = "speed",
            team_name = "X-ANYONE",
        },
        as_partner = {
            ability_bits = { "boost", "spin_roll", "air_trick" },
            tag_action = { ground = "teamups.x_tag_ground", air = "teamups.x_tag_ground" },
            partner_ai = "vanilla_close",
        },
    },
    sonic = {
        as_leader = {
            ability_bits = { "boost", "spin_roll", "air_trick" },
            team_type = "power",
            team_name = "X-SONIC",
            team_description = "Custom X leading Sonic",
            sounds = {
                tag_ground = "se.spin_release",
            },
            on_pair_init = function(self_p, other_p)
                sa3.log("TEAMUPS_X_LEADER_INIT")
            end,
            on_pair_update = function(self_p, other_p)
                x_leader_updates = x_leader_updates + 1
                if x_leader_updates == 5 then
                    sa3.log("TEAMUPS_X_LEADER_UPDATE_5")
                end
            end,
        },
        as_partner = {
            ability_bits = { "boost", "spin_dash", "air_trick" },
            animations = {
                idle = "sonic.await_input_a",
                run = "sonic.jog",
            },
            tag_action = {
                ground = "teamups.x_tag_ground",
                air = function(leader, partner)
                    sa3.log("TEAMUPS_X_TAG_AIR_FN")
                end,
            },
            partner_ai = "vanilla_close",
            on_pair_init = function(self_p, other_p)
                sa3.log("TEAMUPS_X_PARTNER_INIT")
            end,
            on_pair_update = function(self_p, other_p)
            end,
        },
    },
    nonexistent_ghost_partner = {
        as_leader = {
            ability_bits = { "boost" },
            team_type = "fly",
        },
    },
}
sa3.characters.add("teamups.char_x", char_x)

-- Overwrite Sonic so Sonic gets a custom pair animation when char_x leads him
sa3.characters.overwrite("sonic", {
    interactions = {
        ["teamups.char_x"] = {
            as_partner = {
                animations = {
                    idle = "sonic.await_input_b",
                },
            },
        },
    },
})

-- Unlisted character Y (only interactions.anyone)
local char_y = copy_of("sonic", "CHAR_Y")
char_y.companion = false
char_y.abilities.has_attack_companion = false
char_y.interactions = {
    anyone = {
        as_leader = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            team_type = "speed",
            team_name = "Y-ANYONE",
        },
        as_partner = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            tag_action = { ground = "teamups.y_tag_ground", air = "teamups.y_tag_air" },
            partner_ai = "vanilla",
        },
    },
}
sa3.characters.add("teamups.char_y", char_y)
