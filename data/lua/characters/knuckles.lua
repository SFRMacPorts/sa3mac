-- Knuckles: one of the game's characters, written in the same format as any character (characters/knuckles.lua,
-- id "knuckles"). Copy this file to start a character of your own. A content folder with a file at this path
-- replaces it; sa3.characters.overwrite changes single fields of it. Every field is required (except
-- `number`); animations, sounds, colour lists, looks and pictures are named by id, never by number.

return {
    number = 3, -- the engine's character slot (only the game's five characters have one)
    name = "KNUCKLES", -- the name the menus show
    unlocked = false, -- playable once the save unlocks it (sa3.characters.unlock)
    select_order = 2, -- its place in select order (the game's: Sonic, Tails, Knuckles, Cream, Amy); a new game starts with the first two
    limbs = {}, -- no limb sprites beside its body
    companion = false, -- no attack companion

    -- How it moves (px/frame, px/frame^2).
    physics = {
        max_speed = 7.5, -- top running speed
        boost_speed = 10.0, -- top speed in boost mode
        top_speed_margin = 2.0, -- how far a slope or spring may take it over the top speed
        ring_accel = { 8 / 256, 12 / 256, 14 / 256, 16 / 256, 18 / 256 }, -- ground acceleration at ring-speed levels 0..4
        accel = 12 / 256, -- ground acceleration
        decel = 0.25, -- braking
        air_accel = "twice_accel", -- acceleration in the air: twice the ground acceleration in force
        jump_force = 4.875, -- jump speed
        underwater_jump_force = 2.625, -- jump speed under water
        gravity = 0.1640625, -- gravity
        underwater_gravity = 0.046875, -- gravity under water
        slope_factor = 3 / 32, -- how much slopes speed it up and slow it down
        knockback = { 1.25, 2.5 }, -- the speed a hit throws it back, { x, y }
        death_impulse = 4.875, -- the bounce when it dies
        underwater_death_impulse = 2.625, -- the bounce when it dies under water
        spindash_initial = 2.0, -- spin dash charge when it starts
        spindash_tap_boost = 2.0, -- spin dash charge added by each tap
        spindash_max = 8.0, -- the most spin dash charge
        roll_friction = 8 / 256, -- speed lost each frame while rolling
        spindash_release = { 6.0, 6.375, 6.75, 7.125, 7.5, 7.875, 8.25, 8.625, 9.0 }, -- the speed a spin dash lets go at, by charge level 0..8
        friction = 8 / 256, -- speed lost each frame on the ground with no direction held
        jump_release_cap = 3.0, -- the upward speed a jump is cut to when the jump button is let go
        underwater_jump_release_cap = 1.5, -- the same under water
    },

    -- How big it is against floors, walls, ceilings, slopes and objects: named shapes, { width, height } in
    -- pixels (even, 2 to 1024), centred on its position. Its moves ask for a shape by name; a step of an
    -- animation can give the box of the pose it shows instead.
    collision = {
        standing = { 12, 28 }, -- standing, walking, running and most other moves
        curled = { 12, 18 }, -- in a ball: jumping, rolling, spin dash
        glide = { 12, 12 }, -- gliding and the rising punch (knuckles.glide, knuckles.rising_punch and knuckles.swim ask for it)
        climb = { 12, 20 }, -- holding on to a wall and climbing it (the same moves ask for it)
    },
    boxes_follow_collision = true, -- hurt and attack boxes of another character's animations follow its collision box

    -- Every animation slot it needs: the shared slots, and the slots of every move its abilities bind.
    -- A slot names an animation by id ("knuckles.idle"), or { id, variant }. Any animation can be named,
    -- another character's included ("knuckles.glide"): that is how one character shows another's poses.
    animations = {
        idle = "knuckles.idle", -- standing still
        look_up = "knuckles.look_up", -- looking up
        look_down = "knuckles.look_down", -- crouching (looking down)
        tag_action_hold = "knuckles.tag_action_hold", -- holding a tag action charge, standing
        tag_action_hold_look_up = "knuckles.tag_action_hold_look_up", -- holding a tag charge, looking up
        tag_action_hold_look_down = "knuckles.tag_action_hold_look_down", -- holding a tag charge, crouching
        await_input_a = "knuckles.await_input_a", -- idle, waiting (first)
        await_input_b = "knuckles.await_input_b", -- idle, waiting (second)
        run = "knuckles.run", -- walking and running (the engine picks the variant by speed)
        tag_action_run = "knuckles.tag_action_run", -- running while holding a tag charge (variant by speed)
        spin_dash = "knuckles.spin_dash", -- charging a spin dash
        spin_neutral = "knuckles.spin_neutral", -- rolling / in a ball
        turn = "knuckles.turn", -- turning round
        ply_013 = "knuckles.ply_013", -- standing pose 13
        ply_014 = "knuckles.ply_014", -- standing pose 14
        brake = "knuckles.brake", -- braking skid
        brake_sliding = "knuckles.brake_sliding", -- skid sliding
        brake_tag_action = "knuckles.brake_tag_action", -- skid while holding a tag charge
        spin_jump_a = "knuckles.spin_jump_a", -- spin jump, rising
        spin_jump_b = "knuckles.spin_jump_b", -- spin jump, falling (also the air spin and homing attack)
        jump_tag_action = "knuckles.jump_tag_action", -- jumping while holding a tag charge
        fall = "knuckles.fall", -- falling
        push = "knuckles.push", -- pushing a wall
        edge_forward = "knuckles.edge_forward", -- teetering on an edge, facing it
        edge_backward = "knuckles.edge_backward", -- teetering on an edge, back to it
        breathe = "knuckles.breathe", -- breathing an air bubble
        piggy_back = "knuckles.piggy_back", -- riding piggyback on a flying partner (Tails' tag action)
        hanging = "knuckles.hanging", -- hanging from a carrying partner
        hanging_turn = "knuckles.hanging_turn", -- hanging while the carrying partner turns
        command_cheese = "knuckles.command_cheese", -- lent Cheese, standing (Cream's tag action) (shared.cheese_lent_ground)
        command_cheese_air = "knuckles.command_cheese_air", -- lent Cheese, running (shared.cheese_lent_ground)
        command_cheese_air_2 = "knuckles.command_cheese_air_2", -- lent Cheese, in the air (shared.cheese_lent_air)
        upper_spin = "knuckles.upper_spin", -- spun up by a partner
        hit = "knuckles.hit", -- hurt, knocked back
        died = "knuckles.died", -- dying
        jump = "knuckles.jump", -- a plain (uncurled) jump
        corkscrew_run = "knuckles.corkscrew_run", -- running a corkscrew
        dash_ring = "knuckles.air_dash", -- launched by a dash ring
        grinding_neutral = "knuckles.grinding_neutral", -- grinding a rail
        rotating_handle_a = "knuckles.rotating_handle_a", -- swinging on a handle (first)
        rotating_handle_b = "knuckles.rotating_handle_b", -- swinging on a handle (second)
        handle_hanging = "knuckles.handle_hanging", -- hanging from a lift handle
        bounce_capsule_top = "knuckles.bounce_capsule_top", -- bounced off a capsule
        corkscrew_run_2 = "knuckles.corkscrew_run_2", -- running a corkscrew (second)
        pole_dance = "knuckles.pole_dance", -- sliding down a pole
        ice_slide = "knuckles.ice_slide", -- sliding on ice
        unknown_137 = "knuckles.unknown_137", -- launched (state 137)
        fall_grip = "knuckles.fall_grip", -- gripping while falling
        hit_2 = "knuckles.hit_2", -- hurt (second)
        hanging_2 = "knuckles.hanging_2", -- hanging (second)
        idle_3 = "knuckles.idle_3", -- standing (third)
        barrel_hang = "knuckles.barrel_hang", -- hanging from a barrel
        frozen = "knuckles.frozen", -- frozen in ice
        sp_stage_pilot = "knuckles.sp_stage_pilot", -- the special stage
        sp_stage_tripping_2 = "knuckles.sp_stage_tripping_2", -- tripping in the special stage
        stage_clear_neutral = "knuckles.stage_clear_neutral", -- the act-clear pose
        stage_clear_gold = "knuckles.stage_clear_gold", -- the act-clear pose after a top-rank clear
        snap = "knuckles.sneeze", -- the goal snapshot pose
        omochao_pick_up = "knuckles.omochao_pick_up", -- picking Omochao up
        omochao_pick_sit_down = { "knuckles.omochao_pick_up", 1 }, -- sitting down with Omochao
        atk_neutral_a = "knuckles.atk_neutral_a", -- the first ground attack pose (knuckles.punch)
        atk_neutral_b = "knuckles.atk_neutral_b", -- the second ground attack pose (knuckles.uppercut)
        atk_piko_piko = "knuckles.atk_piko_piko", -- starting a tag attack
        throw = "sonic.throw", -- thrown by a partner (Knuckles' tag action; no knuckles.throw in ROM)
        gliding_atop = "sonic.gliding_atop", -- riding a gliding partner (no knuckles.gliding_atop in ROM)
        gliding_atop_turn = "sonic.gliding_atop_turn", -- riding a gliding partner as it turns (no knuckles.gliding_atop_turn in ROM)
        swim_float = "knuckles.swim_float", -- floating in water
        swim_float_turn = "knuckles.swim_float_turn", -- floating, turning
        swim_float_look_up = "knuckles.swim_float_look_up", -- floating, looking up
        drill_claw = "knuckles.drill_claw", -- the drill claw dive (knuckles.drill_claw)
        glide = "knuckles.glide", -- gliding (knuckles.glide, knuckles.rising_punch)
        glide_turn = "knuckles.glide_turn", -- gliding, turning (knuckles.glide, knuckles.rising_punch, knuckles.swim)
        glide_land = "knuckles.glide_land", -- landing from a glide
        glide_ground_slide = "knuckles.glide_ground_slide", -- sliding along the ground from a glide (knuckles.glide, knuckles.rising_punch, knuckles.swim)
        atk_air_punch_1 = { "knuckles.atk_air_punch", 1 }, -- the rising punch (second variant) (knuckles.rising_punch)
        atk_air_punch = "knuckles.atk_air_punch", -- the rising punch (knuckles.rising_punch)
        knucklehead = "knuckles.knucklehead", -- the knucklehead (knuckles.knucklehead)
        wall_attach = "knuckles.wall_attach", -- grabbing a wall (knuckles.glide, knuckles.rising_punch, knuckles.swim)
        wall_climb_2 = { "knuckles.wall_climb", 2 }, -- climbing a wall
        swim_move = "knuckles.swim_move", -- swimming, moving (knuckles.swim)
        wall_spin_dash = "knuckles.wall_spin_dash", -- spin dash off a wall
        wall_climb_3 = { "knuckles.wall_climb", 3 }, -- climbing over a ledge
        outlier_spin = "knuckles.outlier_spin", -- spin (outlier)
        landing_tag_action = "knuckles.landing_tag_action", -- landing while holding a tag charge
        boss_clear = "knuckles.boss_clear", -- the boss-clear scene (its variants are the scene's four steps)
    },

    -- The sprites the engine starts at it (an animation, { id, variant }, or false for none).
    effects = {
        tag = "unnamed.1377", -- the tag action's charge effect
        hearts = false, -- scattered by its tag-action hammer, neutral air trick and hammer moves
        air_attack = false, -- the sprite beside it in sonic.air_attack
        bound_attack = false, -- the trail sonic.bound_attack leaves
    },

    -- Every player sound event: a cue id, or false for silence.
    sounds = {
        ["voice.hurt"] = "voice.knuckles.huh", -- voice when a hit with no rings kills it
        ["voice.death"] = "voice.knuckles.huh", -- voice on any other death
        ["voice.trick"] = false, -- voice when an air trick starts
        ["voice.victory"] = "voice.knuckles.huargh", -- voice at the act-clear pose
        ["voice.victory_gold"] = "voice.knuckles.alright", -- the same after a top-rank clear
        ["voice.select"] = "voice.knuckles.lets_go", -- character select: picked
        ["voice.announcer_1"] = "voice.announcer.knuckles_low", -- character select: its name as leader
        ["voice.announcer_2"] = "voice.announcer.knuckles_high", -- character select: its name as partner
        fly = false, -- flying, kept going while it flies
        trick_down_followup = false, -- the down trick's follow-up starts
        jump = "se.jump", -- every jump
        spin = "se.spin_attack", -- rolling starts
        spindash_charge = "se.spin_attack", -- spin dash starts and each charge tap
        spindash_release = "se.spin_release", -- spin dash released
        skid = "se.stopping", -- braking skid
        land = false, -- landing
        hurt = false, -- hit with rings (the rings scattering is ring_loss)
        ring_loss = "se.lost_rings", -- the rings scatter after a hit
        death = "se.hit_with_no_rings", -- the death sound
        trick_up = false, -- the up air trick starts (voice.trick plays too)
        trick_down = false, -- the down air trick starts
        trick_neutral = false, -- the forward air trick starts
        tag_ground = false, -- a tag action on the ground starts
        tag_air = false, -- a tag action in the air starts
        tag_charging = "se.tag_action_charging", -- charging a tag action
        tag_charged = "se.tails.swim", -- a tag action fully charged (the sound list names this cue se.tails.swim)
        glide_slide = "se.ground_slide", -- glide ground slide
        wall_climb = "se.knuckles.wall_climbing", -- wall climbing
        knucklehead = "se.air_dash", -- knucklehead
        punch = "se.knuckles.punch", -- punch combo
        uppercut = "se.knuckles.uppercut", -- uppercut
        drill_claw = "se.knuckles.drill_claw", -- drill claw
        anim_step = {}, -- the cues its animations' steps play, by cue: { ["se.xxx"] = "my.cue" or false }
    },

    abilities = {
        can_fly = false, -- it flies (partner AI, bosses and objects ask)
        can_glide = true, -- it glides
        can_climb = true, -- it climbs walls
        can_air_dash = false, -- it dashes in the air
        can_hammer_bounce = false, -- it bounces on its hammer
        has_attack_companion = false, -- a companion attacks for it (Cheese)
        is_super_capable = false, -- it can turn super
        can_homing_scan = false, -- its air jump looks for a homing target
        can_glide_target_scan = true, -- its glide looks for a target
        can_air_trick = false, -- the trick button does air tricks
        jump_air_allow_underwater = true, -- its air jump works under water
        jump_air_cancels_tag_charge = true, -- jump in the air drops a tag charge even with no air move
        -- The moves it does (a move id, or false for none).
        jump_air = false, -- jump in the air (false: by pair in interactions)
        underwater_action = "knuckles.swim", -- jump in the air under water
        underwater_action_alt = false, -- the second underwater move
        attack_ground = false, -- the attack on the ground (false: by pair in interactions)
        attack_ground_down = false, -- the attack on the ground holding down
        attack_air = false, -- the attack in the air (false: by pair in interactions)
        attack_air_up = false, -- the attack in the air holding up
        attack_air_down = "knuckles.drill_claw", -- the attack in the air holding down
        trick_up = false, -- the up air trick
        trick_down = false, -- the down air trick
        trick_neutral = false, -- the forward air trick
        -- The slots shared moves show it in (a slot name, or false for none).
        tag_start = "atk_piko_piko", -- shown when it starts a tag attack
        tag_carry_start = false, -- riding a partner who glides off in the tag action
        tag_carry_hold = false, -- the same while the partner turns
        partner_carry = false, -- riding a gliding partner, { gliding, turning }
        partner_boost = false, -- the up air trick's launch
        partner_fly_launch = false, -- the forward air trick's launch
        trick_neutral_slot = false, -- the neutral air trick
        trick_up_followup = false, -- after the up air trick
        trick_down_followup = false, -- after the down air trick
        land_reset = { "swim_float", "swim_float_turn", "swim_float_look_up" }, -- states it lands from as a plain landing
    },

    -- Its pictures outside its own sprite (an animation, { id, variant }, or false).
    special_stage = {
        hud_icon = "knuckles.sp_stage_chaos_emerald",
        tornado_anims = {
            "knuckles.sp_stage_idle", "knuckles.sp_stage_walk", "knuckles.sp_stage_walk",
            "knuckles.sp_stage_jump", "knuckles.sp_stage_tripping_2", "knuckles.sp_stage_tripping",
            { "knuckles.sp_stage_tripping", 1 }, "sonic.died", "sonic.died",
            "knuckles.sp_stage_idle", "knuckles.sp_stage_lap_1_success", "knuckles.sp_stage_lap_1_success",
            "knuckles.sp_stage_failure", "knuckles.sp_stage_failure", "knuckles.sp_stage_idle",
            "knuckles.sp_stage_lap_1_success", "knuckles.sp_stage_lap_1_success", "knuckles.sp_stage_lap_2_success",
            "knuckles.sp_stage_lap_2_success", "knuckles.sp_stage_failure", "knuckles.sp_stage_failure",
        },
    },

    ui = {
        life_icon = { "life_icons", 1 }, -- the stage HUD's life icon
        intro_name = { "character_names", 2, width_left = 25, width_right = 25 }, -- its name on the stage intro
        itembox_icon = { "item_box_type", 2 }, -- its 1-UP item box icon
        omochao = "omochao4", -- Omochao's look when it picks him up
        results_name = { "mp_txt_chars_and_acts", 2 }, -- its name on the results banner
        opening_name = { "unnamed.1465", 2 }, -- its name tag in the opening showcase
        mp_indicator = { "indicator_knuckles", 0 }, -- its off-screen multiplayer arrow
        select_portrait = { "unnamed.1384", 0 }, -- its showcase art on character select
        select_name_tag = { "charselect_nametag_names", 2 }, -- its nametag on character select
        select_wheel_icon = { "life_icons", 1 }, -- its icon on the character select wheel
        time_record_icon = { "unnamed.1105", 5, width_jp = 48, width_en = 52 }, -- its name on the time record screen
        bonus_icon = { "life_icons", 1 }, -- its icon in bonus games
    },

    -- The colour list its poses are drawn in, and its underwater colours on each zone with water
    -- (colors/knuckles/...pal).
    colors = {
        normal = "knuckles.normal",
        underwater = {
            ocean_base = "knuckles.underwater.ocean_base",
            toy_kingdom = "knuckles.underwater.toy_kingdom",
            twinkle_snow = "knuckles.underwater.twinkle_snow",
            cyber_track = "knuckles.underwater.cyber_track",
            cyber_track_act9 = "knuckles.underwater.cyber_track",
        },
    },

    -- Its look in each state (a look id, a table of effects, or false).
    looks = {
        normal = false, -- its own colours as drawn
        underwater = false, -- the underwater colour lists above
        tag_flash = false, -- the tag action's flash: the look derived from its state colour list
        afterimage = { tint = { "#50a0ff", 96 }, alpha = 128 }, -- its afterimages: a blue tint, half see-through
        super = false, -- super form: the look derived from its state colour list
        hit_flash = false, -- hit flash look (false: none)
    },

    -- How it works with other characters: `anyone` (used for any character not named below), plus
    -- an entry per partner id. Each side defines its own abilities, moves, animations, sounds,
    -- team metadata (`as_leader`), and tag action / partner AI (`as_partner`).
    interactions = {
        anyone = {
            ability_bits = {
                "boost", "spin_dash", "spin_roll",
                "jump_air_v2", "glide_v1", "water_float_knuckles",
            },
            moves = {
                jump_air = "knuckles.knucklehead",
                underwater_action = "knuckles.swim",
                attack_ground = "knuckles.punch",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "KNUCKLES & CO.",
                team_description = "Powerhouse duo led by Knuckles.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
        sonic = {
            ability_bits = {
                "boost", "spin_dash", "spin_roll",
                "jump_air_v2", "glide_v1", "water_float_knuckles",
            },
            moves = {
                jump_air = "knuckles.knucklehead",
                underwater_action = "knuckles.swim",
                attack_ground = "knuckles.punch",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "FIGHTING BUDDIES",
                team_description = "Knuckles leads with Sonic's speed and Knucklehead dash.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
        cream = {
            ability_bits = {
                "spin_dash", "spin_roll", "jump_air_v1",
                "glide_homing", "glide_v1", "water_float_knuckles",
            },
            moves = {
                jump_air = "knuckles.glide",
                underwater_action = "knuckles.swim",
                attack_ground = "knuckles.punch",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "power",
                team_name = "POWER & GRACE",
                team_description = "Target-seeking glide backed by Cream and Cheese.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
        tails = {
            ability_bits = {
                "spin_dash", "attack_ground_v1", "spin_roll",
                "jump_air_v1", "jump_air_v2", "glide_v1", "water_float_knuckles",
            },
            moves = {
                jump_air = "knuckles.rising_punch",
                underwater_action = "knuckles.swim",
                attack_ground = "knuckles.uppercut",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "power",
                team_name = "POWER & TECH",
                team_description = "Rising punch and uppercut mastery with Tails.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
        knuckles = {
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = false,
                underwater_action = "knuckles.swim",
                attack_ground = "knuckles.punch",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "none",
                team_name = "KNUCKLES",
                team_description = "Solo power.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
        amy = {
            ability_bits = {
                "spin_dash", "attack_ground_v1", "attack_ground_v2", "jump_air_v1",
                "glide_v2", "hammer_bounce", "attack_air_v1", "attack_air_down",
                "water_float_knuckles",
            },
            moves = {
                jump_air = "knuckles.glide",
                underwater_action = "knuckles.swim",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "shared.air_spin",
                attack_air_up = false,
                attack_air_down = "knuckles.drill_claw",
            },
            as_leader = {
                team_type = "power",
                team_name = "CRUSHING FORCE",
                team_description = "Drill claw and Piko Piko hammer combo.",
            },
            as_partner = {
                tag_action = { ground = "tag.knuckles_ground", air = "tag.knuckles_air" },
                partner_ai = "vanilla",
            },
        },
    },
}
