-- Tails: one of the game's characters, written in the same format as any character (characters/tails.lua,
-- id "tails"). Copy this file to start a character of your own. A content folder with a file at this path
-- replaces it; sa3.characters.overwrite changes single fields of it. Every field is required (except
-- `number`); animations, sounds, colour lists, looks and pictures are named by id, never by number.

return {
    number = 2, -- the engine's character slot (only the game's five characters have one)
    name = "TAILS", -- the name the menus show
    unlocked = true, -- playable from the start
    select_order = 1, -- its place in select order (the game's: Sonic, Tails, Knuckles, Cream, Amy); a new game starts with the first two
    limbs = {
        {
            anim = { "tails.spin_neutral", 1 },
            follow = "velocity",
            offset_x = 0,
            offset_y = 0,
            oam_order_offset = 0,
            show_on = {
                { slot = "spin_jump_a", state = 1 },
                { slot = "spin_jump_b", state = 1 },
                { slot = "spin_neutral", state = 0 },
                { slot = "spin_attack_3", state = 0 },
            },
        },
    },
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
        knockback = { 1.625, 3.25 }, -- the speed a hit throws it back, { x, y }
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
    -- A slot names an animation by id ("tails.idle"), or { id, variant }. Any animation can be named,
    -- another character's included ("knuckles.glide"): that is how one character shows another's poses.
    animations = {
        idle = "tails.idle", -- standing still
        look_up = "tails.look_up", -- looking up
        look_down = "tails.look_down", -- crouching (looking down)
        tag_action_hold = "tails.tag_action_hold", -- holding a tag action charge, standing
        tag_action_hold_look_up = "tails.tag_action_hold_look_up", -- holding a tag charge, looking up
        tag_action_hold_look_down = "tails.tag_action_hold_look_down", -- holding a tag charge, crouching
        await_input_a = "tails.await_input_a", -- idle, waiting (first)
        await_input_b = "tails.await_input_b", -- idle, waiting (second)
        run = "tails.run", -- walking and running (the engine picks the variant by speed)
        tag_action_run = "tails.tag_action_run", -- running while holding a tag charge (variant by speed)
        spin_dash = "tails.spin_dash", -- charging a spin dash
        spin_neutral = "tails.spin_neutral", -- rolling / in a ball
        turn = "tails.turn", -- turning round
        ply_013 = "tails.ply_013", -- standing pose 13
        ply_014 = "tails.ply_014", -- standing pose 14
        brake = "tails.brake", -- braking skid
        brake_sliding = "tails.brake_sliding", -- skid sliding
        brake_tag_action = "tails.brake_tag_action", -- skid while holding a tag charge
        spin_jump_a = "tails.spin_jump_a", -- spin jump, rising
        spin_jump_b = "tails.spin_jump_b", -- spin jump, falling (also the air spin and homing attack)
        jump_tag_action = "tails.jump_tag_action", -- jumping while holding a tag charge
        fall = "tails.fall", -- falling
        push = "tails.push", -- pushing a wall
        edge_forward = "tails.edge_forward", -- teetering on an edge, facing it
        edge_backward = "tails.edge_backward", -- teetering on an edge, back to it
        breathe = "tails.breathe", -- breathing an air bubble
        piggy_back = "sonic.piggy_back", -- riding piggyback on a flying partner (Tails' tag action; no tails.piggy_back in ROM)
        hanging = "sonic.hanging", -- hanging from a carrying partner (no tails.hanging in ROM)
        hanging_turn = "sonic.hanging_turn", -- hanging while the carrying partner turns (no tails.hanging_turn in ROM)
        command_cheese = "tails.command_cheese", -- lent Cheese, standing (Cream's tag action) (shared.cheese_lent_ground)
        command_cheese_air = "tails.command_cheese_air", -- lent Cheese, running (shared.cheese_lent_ground)
        command_cheese_air_2 = "tails.command_cheese_air_2", -- lent Cheese, in the air (shared.cheese_lent_air)
        upper_spin = "tails.upper_spin", -- spun up by a partner
        hit = "tails.hit", -- hurt, knocked back
        died = "tails.died", -- dying
        jump = "tails.jump", -- a plain (uncurled) jump
        corkscrew_run = "tails.corkscrew_run", -- running a corkscrew
        dash_ring = "tails.air_dash", -- launched by a dash ring
        grinding_neutral = "tails.grinding_neutral", -- grinding a rail
        rotating_handle_a = "tails.rotating_handle_a", -- swinging on a handle (first)
        rotating_handle_b = "tails.rotating_handle_b", -- swinging on a handle (second)
        handle_hanging = "tails.handle_hanging", -- hanging from a lift handle
        bounce_capsule_top = "tails.bounce_capsule_top", -- bounced off a capsule
        corkscrew_run_2 = "tails.corkscrew_run_2", -- running a corkscrew (second)
        pole_dance = "tails.pole_dance", -- sliding down a pole
        ice_slide = "tails.ice_slide", -- sliding on ice
        unknown_137 = "tails.unknown_137", -- launched (state 137)
        fall_grip = "tails.fall_grip", -- gripping while falling
        hit_2 = "tails.hit_2", -- hurt (second)
        hanging_2 = "tails.hanging_2", -- hanging (second)
        idle_3 = "tails.idle_3", -- standing (third)
        barrel_hang = "tails.barrel_hang", -- hanging from a barrel
        frozen = "tails.frozen", -- frozen in ice
        sp_stage_pilot = "tails.sp_stage_pilot", -- the special stage
        sp_stage_tripping_2 = "tails.sp_stage_tripping_2", -- tripping in the special stage
        stage_clear_neutral = "tails.stage_clear_neutral", -- the act-clear pose
        stage_clear_gold = "tails.stage_clear_gold", -- the act-clear pose after a top-rank clear
        snap = "tails.sneeze", -- the goal snapshot pose
        omochao_pick_up = "tails.omochao_pick_up", -- picking Omochao up
        omochao_pick_sit_down = { "tails.omochao_pick_up", 1 }, -- sitting down with Omochao
        atk_neutral_a = "tails.atk_neutral_a", -- the first ground attack pose (tails.tail_swipe)
        atk_neutral_b = "tails.atk_neutral_b", -- the second ground attack pose (tails.tail_spin)
        atk_air = "tails.atk_air", -- the air attack (tails.air_attack)
        atk_piko_piko = "tails.atk_piko_piko", -- starting a tag attack
        trick_side = "tails.trick_side", -- the forward / neutral air trick
        trick_down = "tails.trick_down", -- the down air trick
        trick_up = "tails.trick_up", -- the up air trick
        throw = "tails.throw", -- thrown by a partner (Knuckles' tag action)
        gliding_atop = "tails.gliding_atop", -- riding a gliding partner
        gliding_atop_turn = "tails.gliding_atop_turn", -- riding a gliding partner as it turns
        fly = "tails.fly", -- flying
        fly_exhausted = "tails.fly_exhausted", -- flying, tired
        fly_turn = "tails.fly_turn", -- flying, turning
        unnamed_29 = "tails.unnamed_29", -- flight pose 29
        unnamed_29_1 = { "tails.unnamed_29", 1 }, -- flight pose 29, second variant
        null_30 = "tails.null_30", -- flight pose 30
        null_31 = "tails.null_31", -- flight pose 31
        null_32 = "tails.null_32", -- flight pose 32
        swim = "tails.swim", -- swimming
        fly_change_dir = "tails.fly_change_dir", -- flying, changing direction
        fly_exhausted_2 = "tails.fly_exhausted_2", -- flying, tired (second)
        swim_dash = "tails.swim_dash", -- swim dash
        swim_turn = "tails.swim_turn", -- swimming, turning
        null_85 = "tails.null_85", -- pose 85
        neo_eggmobile_a = "neo_eggmobile", -- the Neo Eggmobile (the final battle, Tails' slot), pose a
        neo_eggmobile_b = { "neo_eggmobile", 2 }, -- the Neo Eggmobile (the final battle, Tails' slot), pose b
        neo_eggmobile_c = { "neo_eggmobile", 3 }, -- the Neo Eggmobile (the final battle, Tails' slot), pose c
        neo_eggmobile_e = { "neo_eggmobile", 4 }, -- the Neo Eggmobile (the final battle, Tails' slot), pose e
        neo_eggmobile_f = "neo_eggmobile", -- the Neo Eggmobile (the final battle, Tails' slot), pose f
        neo_eggmobile_h = "neo_eggmobile", -- the Neo Eggmobile (the final battle, Tails' slot), pose h
        landing_tag_action = "tails.landing_tag_action", -- landing while holding a tag charge
        limbs = { "tails.spin_neutral", 1 }, -- the limb sprite drawn beside the body
        boss_clear = "tails.boss_clear", -- the boss-clear scene (its variants are the scene's four steps)
    },

    -- The sprites the engine starts at it (an animation, { id, variant }, or false for none).
    effects = {
        tag = "unnamed.1376", -- the tag action's charge effect
        hearts = false, -- scattered by its tag-action hammer, neutral air trick and hammer moves
        air_attack = false, -- the sprite beside it in sonic.air_attack
        bound_attack = false, -- the trail sonic.bound_attack leaves
    },

    -- Every player sound event: a cue id, or false for silence.
    sounds = {
        ["voice.hurt"] = "voice.tails.uargh", -- voice when a hit with no rings kills it
        ["voice.death"] = "voice.tails.uargh", -- voice on any other death
        ["voice.trick"] = "voice.tails.yeah", -- voice when an air trick starts
        ["voice.victory"] = "voice.tails.hehehe", -- voice at the act-clear pose
        ["voice.victory_gold"] = "voice.tails.alright", -- the same after a top-rank clear
        ["voice.select"] = "voice.tails.okay", -- character select: picked
        ["voice.announcer_1"] = "voice.announcer.tails_low", -- character select: its name as leader
        ["voice.announcer_2"] = "voice.announcer.tails_high", -- character select: its name as partner
        fly = "se.tails.flying", -- flying, kept going while it flies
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
        tail_swipe = "se.tails.tail_hit", -- tail swipe
        tail_spin = "se.tails.tail_spin", -- tail spin
        air_attack = "se.air_attack", -- air attack
        swim = "se.swim", -- swimming
        anim_step = {}, -- the cues its animations' steps play, by cue: { ["se.xxx"] = "my.cue" or false }
    },

    abilities = {
        can_fly = true, -- it flies (partner AI, bosses and objects ask)
        can_glide = false, -- it glides
        can_climb = false, -- it climbs walls
        can_air_dash = false, -- it dashes in the air
        can_hammer_bounce = false, -- it bounces on its hammer
        has_attack_companion = false, -- a companion attacks for it (Cheese)
        is_super_capable = false, -- it can turn super
        can_homing_scan = true, -- its air jump looks for a homing target
        can_glide_target_scan = false, -- its glide looks for a target
        can_air_trick = true, -- the trick button does air tricks
        jump_air_allow_underwater = true, -- its air jump works under water
        jump_air_cancels_tag_charge = false, -- jump in the air drops a tag charge even with no air move
        -- The moves it does (a move id, or false for none).
        jump_air = false, -- jump in the air (false: by pair in interactions)
        underwater_action = "tails.swim", -- jump in the air under water
        underwater_action_alt = "tails.swim_dash", -- the second underwater move
        attack_ground = false, -- the attack on the ground (false: by pair in interactions)
        attack_ground_down = false, -- the attack on the ground holding down
        attack_air = false, -- the attack in the air (false: by pair in interactions)
        attack_air_up = false, -- the attack in the air holding up
        attack_air_down = false, -- the attack in the air holding down
        trick_up = "cream.trick_up", -- the up air trick
        trick_down = "cream.trick_down", -- the down air trick
        trick_neutral = "cream.trick_forward", -- the forward air trick
        -- The slots shared moves show it in (a slot name, or false for none).
        tag_start = "atk_piko_piko", -- shown when it starts a tag attack
        tag_carry_start = "gliding_atop", -- riding a partner who glides off in the tag action
        tag_carry_hold = "gliding_atop_turn", -- the same while the partner turns
        partner_carry = { "gliding_atop", "gliding_atop_turn" }, -- riding a gliding partner, { gliding, turning }
        partner_boost = false, -- the up air trick's launch
        partner_fly_launch = "trick_side", -- the forward air trick's launch
        trick_neutral_slot = false, -- the neutral air trick
        trick_up_followup = "trick_up", -- after the up air trick
        trick_down_followup = "trick_down", -- after the down air trick
        land_reset = {  }, -- states it lands from as a plain landing
    },

    -- Its pictures outside its own sprite (an animation, { id, variant }, or false).
    special_stage = {
        hud_icon = "tails.sp_stage_chaos_emerald",
        tornado_anims = {
            "tails.sp_stage_idle", "tails.sp_stage_walk", "tails.sp_stage_walk",
            "tails.sp_stage_jump", "tails.sp_stage_tripping_2", "tails.sp_stage_tripping",
            { "tails.sp_stage_tripping", 1 }, "tails.sp_stage_failure", "tails.sp_stage_failure",
            "tails.sp_stage_idle", "tails.sp_stage_lap_1_success", "tails.sp_stage_lap_1_success",
            "tails.sp_stage_failure", "tails.sp_stage_failure", "tails.sp_stage_idle",
            "tails.sp_stage_lap_1_success", "tails.sp_stage_lap_1_success", "tails.sp_stage_lap_2_success",
            "tails.sp_stage_lap_2_success", "tails.sp_stage_failure", "tails.sp_stage_failure",
        },
    },

    ui = {
        life_icon = { "life_icons", 2 }, -- the stage HUD's life icon
        intro_name = { "character_names", 1, width_left = 18, width_right = 17 }, -- its name on the stage intro
        itembox_icon = { "item_box_type", 3 }, -- its 1-UP item box icon
        omochao = "omochao3", -- Omochao's look when it picks him up
        results_name = { "mp_txt_chars_and_acts", 1 }, -- its name on the results banner
        opening_name = { "unnamed.1465", 1 }, -- its name tag in the opening showcase
        mp_indicator = { "indicator_tails", 0 }, -- its off-screen multiplayer arrow
        select_portrait = { "unnamed.1382", 0 }, -- its showcase art on character select
        select_name_tag = { "charselect_nametag_names", 1 }, -- its nametag on character select
        select_wheel_icon = { "life_icons", 2 }, -- its icon on the character select wheel
        time_record_icon = { "unnamed.1105", 4, width_jp = 40, width_en = 40 }, -- its name on the time record screen
        bonus_icon = { "life_icons", 2 }, -- its icon in bonus games
    },

    -- The colour list its poses are drawn in, and its underwater colours on each zone with water
    -- (colors/tails/...pal).
    colors = {
        normal = "tails.normal",
        underwater = {
            ocean_base = "tails.underwater.ocean_base",
            toy_kingdom = "tails.underwater.toy_kingdom",
            twinkle_snow = "tails.underwater.twinkle_snow",
            cyber_track = "tails.underwater.cyber_track",
            cyber_track_act9 = "tails.underwater.cyber_track",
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
            ability_bits = { "boost", "spin_dash", "spin_roll", "underwater_swim", "air_trick" },
            moves = {
                jump_air = "tails.fly",
                underwater_action = "tails.swim",
                attack_ground = "tails.tail_swipe",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "TAILS & CO.",
                team_description = "Aerial support duo led by Tails.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla",
            },
        },
        sonic = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "underwater_swim", "air_trick" },
            moves = {
                jump_air = "tails.fly",
                underwater_action = "tails.swim",
                attack_ground = "tails.tail_swipe",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "UNBREAKABLE BOND",
                team_description = "Tails takes the lead with Sonic's speed boost.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla_close",
            },
        },
        cream = {
            ability_bits = { "spin_dash", "spin_roll", "jump_air_v2", "fly_boost", "underwater_swim" },
            moves = {
                jump_air = "tails.high_fly",
                underwater_action = "tails.swim",
                attack_ground = "tails.tail_swipe",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "fly",
                team_name = "FLYING DUO",
                team_description = "High-altitude flight with Cream's boost.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla",
            },
        },
        tails = {
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = "tails.fly",
                underwater_action = false,
                attack_ground = "tails.tail_swipe",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "none",
                team_name = "TAILS",
                team_description = "Solo flight.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla",
            },
        },
        knuckles = {
            ability_bits = {
                "spin_dash", "attack_ground_v1", "spin_roll",
                "jump_air_v1", "attack_air_v2", "underwater_swim_alt",
            },
            moves = {
                jump_air = "tails.hover",
                underwater_action = "tails.swim_dash",
                attack_ground = "tails.tail_spin",
                attack_ground_down = false,
                attack_air = "tails.air_attack",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "power",
                team_name = "POWER & TECH",
                team_description = "Hover flight and spinning strikes backed by Knuckles.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla",
            },
        },
        amy = {
            ability_bits = {
                "spin_dash", "attack_ground_v1", "attack_ground_v2",
                "jump_air_v1", "jump_air_v2", "hammer_bounce",
                "attack_air_v1", "underwater_swim",
            },
            moves = {
                jump_air = "tails.attack_fly",
                underwater_action = "tails.swim",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "shared.air_spin",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "fly",
                team_name = "SKY & HAMMER",
                team_description = "Attack flight and hammer-powered teamwork.",
            },
            as_partner = {
                tag_action = { ground = "tag.tails_ground", air = "tag.tails_air" },
                partner_ai = "vanilla",
            },
        },
    },
}
