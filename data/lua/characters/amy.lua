-- Amy: one of the game's characters, written in the same format as any character (characters/amy.lua,
-- id "amy"). Copy this file to start a character of your own. A content folder with a file at this path
-- replaces it; sa3.characters.overwrite changes single fields of it. Every field is required (except
-- `number`); animations, sounds, colour lists, looks and pictures are named by id, never by number.

return {
    number = 4, -- the engine's character slot (only the game's five characters have one)
    name = "AMY", -- the name the menus show
    unlocked = false, -- playable once the save unlocks it (sa3.characters.unlock)
    select_order = 4, -- its place in select order (the game's: Sonic, Tails, Knuckles, Cream, Amy); a new game starts with the first two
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
        knockback = { 1.5, 3.0 }, -- the speed a hit throws it back, { x, y }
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
    },
    boxes_follow_collision = true, -- hurt and attack boxes of another character's animations follow its collision box

    -- Every animation slot it needs: the shared slots, and the slots of every move its abilities bind.
    -- A slot names an animation by id ("amy.idle"), or { id, variant }. Any animation can be named,
    -- another character's included ("knuckles.glide"): that is how one character shows another's poses.
    animations = {
        idle = "amy.idle", -- standing still
        look_up = "amy.look_up", -- looking up
        look_down = "amy.look_down", -- crouching (looking down)
        tag_action_hold = "amy.tag_action_hold", -- holding a tag action charge, standing
        tag_action_hold_look_up = "amy.tag_action_hold_look_up", -- holding a tag charge, looking up
        tag_action_hold_look_down = "amy.tag_action_hold_look_down", -- holding a tag charge, crouching
        await_input_a = "amy.await_input_a", -- idle, waiting (first)
        await_input_b = "amy.await_input_b", -- idle, waiting (second)
        run = "amy.run", -- walking and running (the engine picks the variant by speed)
        tag_action_run = "amy.tag_action_run", -- running while holding a tag charge (variant by speed)
        spin_dash = "amy.spin_dash_charge", -- charging a spin dash
        spin_neutral = "amy.spin_neutral", -- rolling / in a ball
        turn = "amy.turn", -- turning round
        ply_013 = "amy.ply_013", -- standing pose 13
        ply_014 = "amy.ply_014", -- standing pose 14
        brake = "amy.brake", -- braking skid
        brake_sliding = "amy.brake_sliding", -- skid sliding
        brake_tag_action = "amy.brake_tag_action", -- skid while holding a tag charge
        spin_jump_a = "amy.spin_jump_a", -- spin jump, rising
        spin_jump_b = "amy.spin_jump_b", -- spin jump, falling (also the air spin and homing attack)
        jump_tag_action = "amy.jump_tag_action", -- jumping while holding a tag charge
        fall = "amy.fall", -- falling
        push = "amy.push", -- pushing a wall
        edge_forward = "amy.edge_forward", -- teetering on an edge, facing it
        edge_backward = "amy.edge_backward", -- teetering on an edge, back to it
        breathe = "amy.breathe", -- breathing an air bubble
        piggy_back = "amy.piggy_back", -- riding piggyback on a flying partner (Tails' tag action)
        hanging = "amy.hanging", -- hanging from a carrying partner
        hanging_turn = "amy.hanging_turn", -- hanging while the carrying partner turns
        command_cheese = "amy.command_cheese", -- lent Cheese, standing (Cream's tag action) (shared.cheese_lent_ground)
        command_cheese_air = "amy.command_cheese_air", -- lent Cheese, running (shared.cheese_lent_ground)
        command_cheese_air_2 = "amy.command_cheese_air_2", -- lent Cheese, in the air (shared.cheese_lent_air)
        upper_spin = "sonic.upper_spin", -- spun up by a partner (no amy.upper_spin in ROM)
        hit = "amy.hit", -- hurt, knocked back
        died = "amy.died", -- dying
        jump = "amy.jump", -- a plain (uncurled) jump
        corkscrew_run = "amy.corkscrew_run", -- running a corkscrew
        dash_ring = "unnamed.0741", -- launched by a dash ring
        grinding_neutral = "amy.grinding_neutral", -- grinding a rail
        rotating_handle_a = "amy.rotating_handle_a", -- swinging on a handle (first)
        rotating_handle_b = "amy.rotating_handle_b", -- swinging on a handle (second)
        handle_hanging = "amy.handle_hanging", -- hanging from a lift handle
        bounce_capsule_top = "amy.bounce_capsule_top", -- bounced off a capsule
        corkscrew_run_2 = "amy.corkscrew_run_2", -- running a corkscrew (second)
        pole_dance = "amy.pole_dance", -- sliding down a pole
        ice_slide = "amy.ice_slide", -- sliding on ice
        unknown_137 = "amy.unknown_137", -- launched (state 137)
        fall_grip = "amy.fall_grip", -- gripping while falling
        hit_2 = "amy.hit_2", -- hurt (second)
        hanging_2 = "amy.hanging_2", -- hanging (second)
        idle_3 = "amy.idle_3", -- standing (third)
        barrel_hang = "amy.barrel_hang", -- hanging from a barrel
        frozen = "amy.frozen", -- frozen in ice
        sp_stage_pilot = "amy.sp_stage_pilot", -- the special stage
        sp_stage_tripping_2 = "amy.sp_stage_tripping_2", -- tripping in the special stage
        stage_clear_neutral = "amy.stage_clear_neutral", -- the act-clear pose
        stage_clear_gold = "amy.stage_clear_gold", -- the act-clear pose after a top-rank clear
        snap = "amy.sneeze", -- the goal snapshot pose
        omochao_pick_up = "amy.omochao_pick_up", -- picking Omochao up
        omochao_pick_sit_down = { "amy.omochao_pick_up", 1 }, -- sitting down with Omochao
        atk_air = "amy.atk_air", -- the air attack (amy.hammer_attack_air)
        atk_piko_piko = "amy.atk_piko_piko", -- starting a tag attack
        trick_side = "amy.trick_side", -- the forward / neutral air trick
        trick_down = "amy.trick_down", -- the down air trick (amy.hammer_dive)
        trick_up = "amy.trick_up", -- the up air trick
        throw = "amy.throw", -- thrown by a partner (Knuckles' tag action)
        gliding_atop = "amy.gliding_atop", -- riding a gliding partner
        gliding_atop_turn = "amy.gliding_atop_turn", -- riding a gliding partner as it turns
        unnamed_29 = "amy.unnamed_29", -- flight pose 29 (amy.air_hang_jump)
        null_31 = "amy.null_31", -- flight pose 31 (amy.float_fall)
        spin_dash_charge = "amy.spin_dash_charge", -- charging a spin dash (Amy's team-ups)
        leap = "amy.leap", -- the leap
        await_input_amy_hearts = "amy.await_input_amy_hearts", -- idle with hearts
        run_2 = "amy.run_2", -- running (Amy's run state)
        idle_2 = "amy.idle_2", -- standing (second)
        air_dash = "amy.air_dash", -- the air dash (amy.air_dash)
        big_hammer_attack = "amy.big_hammer_attack", -- the big hammer attack (amy.hammer_attack)
        trip_dash = "amy.trip_dash", -- the trip dash
        null_74 = "amy.null_74", -- the hammer jump (amy.hammer_jump)
        atk_piko_piko_air = "amy.atk_piko_piko_air", -- the hammer spin in the air (amy.hammer_spin_air)
        null_86 = "amy.null_86", -- pose 86
        landing_tag_action = "amy.landing_tag_action", -- landing while holding a tag charge
        boss_clear = "amy.boss_clear", -- the boss-clear scene (its variants are the scene's four steps)
    },

    -- The sprites the engine starts at it (an animation, { id, variant }, or false for none).
    effects = {
        tag = "unnamed.1379", -- the tag action's charge effect
        hearts = "heart", -- scattered by its tag-action hammer, neutral air trick and hammer moves
        air_attack = false, -- the sprite beside it in sonic.air_attack
        bound_attack = false, -- the trail sonic.bound_attack leaves
    },

    -- Every player sound event: a cue id, or false for silence.
    sounds = {
        ["voice.hurt"] = "voice.amy.no", -- voice when a hit with no rings kills it
        ["voice.death"] = "voice.amy.no", -- voice on any other death
        ["voice.trick"] = "voice.amy.hey", -- voice when an air trick starts
        ["voice.victory"] = "voice.amy.yeah", -- voice at the act-clear pose
        ["voice.victory_gold"] = "voice.amy.yeah", -- the same after a top-rank clear
        ["voice.select"] = "voice.amy.woohoo", -- character select: picked
        ["voice.announcer_1"] = "voice.announcer.amy_low", -- character select: its name as leader
        ["voice.announcer_2"] = "voice.announcer.amy_high", -- character select: its name as partner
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
        amy_leap = "se.amy.leap", -- leap
        air_dash = "se.air_dash", -- air dash
        ground_slide = "se.ground_slide", -- leap slide
        amy_spindash_charge = "se.amy.spindash", -- spin dash charge
        hammer_big = "se.amy.hammer_big", -- big hammer attack
        hammer_air = "se.amy.piko_piko_neutral_air", -- air hammer attack
        hammer_neutral = "se.amy.piko_piko_neutral", -- hammer jump / neutral
        hammer_bounce = "se.bound_bounce", -- hammer dive bounce
        anim_step = {}, -- the cues its animations' steps play, by cue: { ["se.xxx"] = "my.cue" or false }
    },

    abilities = {
        can_fly = false, -- it flies (partner AI, bosses and objects ask)
        can_glide = false, -- it glides
        can_climb = false, -- it climbs walls
        can_air_dash = false, -- it dashes in the air
        can_hammer_bounce = true, -- it bounces on its hammer
        has_attack_companion = false, -- a companion attacks for it (Cheese)
        is_super_capable = false, -- it can turn super
        can_homing_scan = false, -- its air jump looks for a homing target
        can_glide_target_scan = false, -- its glide looks for a target
        can_air_trick = true, -- the trick button does air tricks
        jump_air_allow_underwater = true, -- its air jump works under water
        jump_air_cancels_tag_charge = true, -- jump in the air drops a tag charge even with no air move
        -- The moves it does (a move id, or false for none).
        jump_air = false, -- jump in the air (false: by pair in interactions)
        underwater_action = false, -- jump in the air under water
        underwater_action_alt = false, -- the second underwater move
        attack_ground = false, -- the attack on the ground (false: by pair in interactions)
        attack_ground_down = "amy.hammer_jump", -- the attack on the ground holding down
        attack_air = false, -- the attack in the air (false: by pair in interactions)
        attack_air_up = false, -- the attack in the air holding up
        attack_air_down = "amy.hammer_dive", -- the attack in the air holding down
        trick_up = "sonic.air_trick_up", -- the up air trick
        trick_down = "amy.hammer_dive", -- the down air trick
        trick_neutral = "sonic.trick_neutral", -- the forward air trick
        -- The slots shared moves show it in (a slot name, or false for none).
        tag_start = "atk_piko_piko", -- shown when it starts a tag attack
        tag_carry_start = "gliding_atop", -- riding a partner who glides off in the tag action
        tag_carry_hold = "gliding_atop_turn", -- the same while the partner turns
        partner_carry = { "gliding_atop", "gliding_atop_turn" }, -- riding a gliding partner, { gliding, turning }
        partner_boost = "trick_up", -- the up air trick's launch
        partner_fly_launch = false, -- the forward air trick's launch
        trick_neutral_slot = "trick_side", -- the neutral air trick
        trick_up_followup = false, -- after the up air trick
        trick_down_followup = false, -- after the down air trick
        land_reset = {  }, -- states it lands from as a plain landing
    },

    -- Its pictures outside its own sprite (an animation, { id, variant }, or false).
    special_stage = {
        hud_icon = "amy.sp_stage_chaos_emerald",
        tornado_anims = {
            "amy.sp_stage_idle", "amy.sp_stage_walk", "amy.sp_stage_walk",
            "amy.sp_stage_jump", "amy.sp_stage_tripping_2", "amy.sp_stage_tripping",
            { "amy.sp_stage_tripping", 1 }, "amy.sp_stage_failure", "amy.sp_stage_failure",
            "amy.sp_stage_idle", "amy.sp_stage_lap_1_success", "amy.sp_stage_lap_1_success",
            "amy.sp_stage_failure", "amy.sp_stage_failure", "amy.sp_stage_idle",
            "amy.sp_stage_lap_1_success", "amy.sp_stage_lap_1_success", "amy.sp_stage_lap_2_success",
            "amy.sp_stage_lap_2_success", "amy.sp_stage_failure", "amy.sp_stage_failure",
        },
    },

    ui = {
        life_icon = { "life_icons", 3 }, -- the stage HUD's life icon
        intro_name = { "character_names", 4, width_left = 14, width_right = 14 }, -- its name on the stage intro
        itembox_icon = { "item_box_type", 4 }, -- its 1-UP item box icon
        omochao = "omochao5", -- Omochao's look when it picks him up
        results_name = { "mp_txt_chars_and_acts", 3 }, -- its name on the results banner
        opening_name = { "unnamed.1465", 3 }, -- its name tag in the opening showcase
        mp_indicator = { "indicator_amy", 0 }, -- its off-screen multiplayer arrow
        select_portrait = { "unnamed.1386", 0 }, -- its showcase art on character select
        select_name_tag = { "charselect_nametag_names", 3 }, -- its nametag on character select
        select_wheel_icon = { "life_icons", 3 }, -- its icon on the character select wheel
        time_record_icon = { "unnamed.1105", 6, width_jp = 32, width_en = 32 }, -- its name on the time record screen
        bonus_icon = { "life_icons", 3 }, -- its icon in bonus games
    },

    -- The colour list its poses are drawn in, and its underwater colours on each zone with water
    -- (colors/amy/...pal).
    colors = {
        normal = "amy.normal",
        underwater = {
            ocean_base = "amy.underwater.ocean_base",
            toy_kingdom = "amy.underwater.toy_kingdom",
            twinkle_snow = "amy.underwater.twinkle_snow",
            cyber_track = "amy.underwater.cyber_track",
            cyber_track_act9 = "amy.underwater.cyber_track",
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
                "boost", "spin_dash", "attack_ground_v1", "attack_ground_v2",
                "spin_roll", "jump_air_v2", "hammer_bounce",
                "attack_air_v1", "attack_air_down",
            },
            moves = {
                jump_air = "amy.air_dash",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "amy.hammer_attack_air",
                attack_air_up = false,
                attack_air_down = "amy.hammer_dive",
            },
            as_leader = {
                team_type = "speed",
                team_name = "AMY & CO.",
                team_description = "Hammer-swinging duo led by Amy.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
            },
        },
        sonic = {
            ability_bits = {
                "boost", "spin_dash", "attack_ground_v1", "attack_ground_v2",
                "spin_roll", "jump_air_v2", "hammer_bounce",
                "attack_air_v1", "attack_air_down",
            },
            moves = {
                jump_air = "amy.air_dash",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "amy.hammer_attack_air",
                attack_air_up = false,
                attack_air_down = "amy.hammer_dive",
            },
            as_leader = {
                team_type = "speed",
                team_name = "LOVELY COUPLE",
                team_description = "Amy leads with Sonic's speed and air dash.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
                animations = {
                    idle = "amy.await_input_amy_hearts",
                    await_input_b = "amy.idle_2",
                    run = "amy.run_2",
                },
            },
        },
        cream = {
            ability_bits = {
                "amy_leap", "attack_ground_v1", "attack_ground_v2",
                "jump_air_v1", "jump_air_v2", "hammer_bounce",
                "attack_air_v1", "air_trick",
            },
            moves = {
                jump_air = "amy.float_fall",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "amy.hammer_attack_air",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "fly",
                team_name = "TEAM JUBILEE",
                team_description = "Floaty hammer acrobatics with Cream and Cheese.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
            },
        },
        tails = {
            ability_bits = {
                "amy_leap", "attack_ground_v1", "attack_ground_v2",
                "jump_air_v1", "jump_air_v2", "hammer_bounce", "attack_air_v2",
            },
            moves = {
                jump_air = "amy.float_fall",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "amy.hammer_spin_air",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "fly",
                team_name = "SKY & HAMMER",
                team_description = "Spinning air hammer with Tails' aerial lift.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
            },
        },
        knuckles = {
            ability_bits = {
                "spin_dash", "amy_leap", "attack_ground_down",
                "hammer_bounce", "attack_air_v1", "attack_air_down",
            },
            moves = {
                jump_air = false,
                attack_ground = "amy.hammer_attack",
                attack_ground_down = "amy.hammer_jump",
                attack_air = "amy.hammer_attack_air",
                attack_air_up = false,
                attack_air_down = "amy.hammer_dive",
            },
            as_leader = {
                team_type = "power",
                team_name = "CRUSHING FORCE",
                team_description = "Heavy hammer swings and high hammer jumps.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
            },
        },
        amy = {
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = false,
                attack_ground = "amy.hammer_attack",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "none",
                team_name = "AMY",
                team_description = "Solo hammer.",
            },
            as_partner = {
                tag_action = { ground = "tag.amy_ground", air = "tag.amy_air" },
                partner_ai = "vanilla",
            },
        },
    },
}
