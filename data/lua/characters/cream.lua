-- Cream: one of the game's characters, written in the same format as any character (characters/cream.lua,
-- id "cream"). Copy this file to start a character of your own. A content folder with a file at this path
-- replaces it; sa3.characters.overwrite changes single fields of it. Every field is required (except
-- `number`); animations, sounds, colour lists, looks and pictures are named by id, never by number.

return {
    number = 1, -- the engine's character slot (only the game's five characters have one)
    name = "CREAM", -- the name the menus show
    unlocked = false, -- playable once the save unlocks it (sa3.characters.unlock)
    select_order = 3, -- its place in select order (the game's: Sonic, Tails, Knuckles, Cream, Amy); a new game starts with the first two
    limbs = {
        {
            anim = { "cream.spin_neutral", 1 },
            follow = "ground_angle",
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
    companion = "cheese", -- attack companion id in sa3.companions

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
        knockback = { 1.75, 3.5 }, -- the speed a hit throws it back, { x, y }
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
    -- A slot names an animation by id ("cream.idle"), or { id, variant }. Any animation can be named,
    -- another character's included ("knuckles.glide"): that is how one character shows another's poses.
    animations = {
        idle = "cream.idle", -- standing still
        look_up = "cream.look_up", -- looking up
        look_down = "cream.look_down", -- crouching (looking down)
        tag_action_hold = "cream.tag_action_hold", -- holding a tag action charge, standing
        tag_action_hold_look_up = "cream.tag_action_hold_look_up", -- holding a tag charge, looking up
        tag_action_hold_look_down = "cream.tag_action_hold_look_down", -- holding a tag charge, crouching
        await_input_a = "cream.await_input_a", -- idle, waiting (first)
        await_input_b = "cream.await_input_b", -- idle, waiting (second)
        run = "cream.run", -- walking and running (the engine picks the variant by speed)
        tag_action_run = "cream.tag_action_run", -- running while holding a tag charge (variant by speed)
        spin_dash = "cream.spin_dash", -- charging a spin dash
        spin_neutral = "cream.spin_neutral", -- rolling / in a ball
        turn = "cream.turn", -- turning round
        ply_013 = "cream.ply_013", -- standing pose 13
        ply_014 = "cream.ply_014", -- standing pose 14
        brake = "cream.brake", -- braking skid
        brake_sliding = "cream.brake_sliding", -- skid sliding
        brake_tag_action = "cream.brake_tag_action", -- skid while holding a tag charge
        spin_jump_a = "cream.spin_jump_a", -- spin jump, rising
        spin_jump_b = "cream.spin_jump_b", -- spin jump, falling (also the air spin and homing attack)
        jump_tag_action = "cream.jump_tag_action", -- jumping while holding a tag charge
        fall = "cream.fall", -- falling
        push = "cream.push", -- pushing a wall
        edge_forward = "cream.edge_forward", -- teetering on an edge, facing it
        edge_backward = "cream.edge_backward", -- teetering on an edge, back to it
        breathe = "cream.breathe", -- breathing an air bubble
        piggy_back = "cream.piggy_back", -- riding piggyback on a flying partner (Tails' tag action)
        hanging = "cream.hanging", -- hanging from a carrying partner
        hanging_turn = "cream.hanging_turn", -- hanging while the carrying partner turns
        upper_spin = "cream.tag_action_amy_hit", -- spun up by a partner
        hit = "cream.used_102", -- hurt, knocked back
        died = "cream.died", -- dying
        jump = "cream.jump", -- a plain (uncurled) jump
        corkscrew_run = "cream.corkscrew_run", -- running a corkscrew
        dash_ring = "cream.air_dash", -- launched by a dash ring
        grinding_neutral = "cream.grinding_neutral", -- grinding a rail
        rotating_handle_a = "cream.rotating_handle_a", -- swinging on a handle (first)
        rotating_handle_b = "cream.rotating_handle_b", -- swinging on a handle (second)
        handle_hanging = "cream.handle_hanging", -- hanging from a lift handle
        bounce_capsule_top = "cream.bounce_capsule_top", -- bounced off a capsule
        corkscrew_run_2 = "cream.corkscrew_run_2", -- running a corkscrew (second)
        pole_dance = "cream.pole_dance", -- sliding down a pole
        ice_slide = "cream.ice_slide", -- sliding on ice
        unknown_137 = "cream.unknown_137", -- launched (state 137)
        fall_grip = "cream.fall_grip", -- gripping while falling
        hit_2 = "cream.hit_2", -- hurt (second)
        hanging_2 = "cream.hanging_2", -- hanging (second)
        idle_3 = "cream.idle_3", -- standing (third)
        barrel_hang = "cream.barrel_hang", -- hanging from a barrel
        frozen = "cream.frozen", -- frozen in ice
        sp_stage_pilot = "cream.sp_stage_pilot", -- the special stage
        sp_stage_tripping_2 = "cream.sp_stage_tripping_2", -- tripping in the special stage
        stage_clear_neutral = "cream.stage_clear_neutral", -- the act-clear pose
        stage_clear_gold = "cream.stage_clear_gold", -- the act-clear pose after a top-rank clear
        snap = "cream.cry", -- the goal snapshot pose
        omochao_pick_up = "cream.omochao_pick_up", -- picking Omochao up
        omochao_pick_sit_down = { "cream.omochao_pick_up", 1 }, -- sitting down with Omochao
        atk_neutral_a = "cream.atk_neutral_a", -- the first ground attack pose (cream.cheese_attack, cream.cheese_attack_alt, cream.cheese_attack_variant_c)
        atk_neutral_b = "cream.atk_neutral_b", -- the second ground attack pose (cream.cheese_attack, cream.cheese_attack_alt, cream.cheese_attack_variant_c)
        atk_air = "cream.atk_air", -- the air attack (cream.cheese_attack_air, cream.cheese_attack_air_alt, cream.cheese_attack_air_variant_c)
        atk_piko_piko = "cream.atk_piko_piko", -- starting a tag attack
        trick_side = "cream.trick_side", -- the forward / neutral air trick
        trick_up = "cream.trick_up", -- the up air trick
        throw = "cream.throw", -- thrown by a partner (Knuckles' tag action)
        gliding_atop = "cream.gliding_atop", -- riding a gliding partner
        gliding_atop_turn = "cream.gliding_atop_turn", -- riding a gliding partner as it turns
        null_40 = "cream.null_40", -- Cheese attack pose 3 (cream.cheese_attack, cream.cheese_attack_alt, cream.cheese_attack_variant_c)
        null_41 = "cream.null_41", -- Cheese attack pose 4 (cream.cheese_attack, cream.cheese_attack_alt, cream.cheese_attack_variant_c)
        atk_air_2 = "cream.atk_air_2", -- the second air attack pose (cream.cheese_attack_air, cream.cheese_attack_air_alt, cream.cheese_attack_air_variant_c)
        ground_pound = "cream.ground_pound", -- the down trick's follow-up
        fly = "cream.fly", -- flying (cream.fly)
        fly_1 = { "cream.fly", 1 }, -- flying (second variant) (cream.fly)
        fly_exhausted = "cream.fly_exhausted", -- flying, tired (cream.fly)
        fly_cancel = "cream.fly_cancel", -- letting go of flight (cream.fly, cream.umbrella_glide)
        umbrella_glide = "cream.umbrella_glide", -- gliding down (cream.umbrella_glide)
        swim_float = "cream.swim_float", -- floating in water
        swim_float_turn = "cream.swim_float_turn", -- floating, turning
        swim_float_look_up = "cream.swim_float_look_up", -- floating, looking up
        swim_float_move = "cream.swim_float_move", -- floating, moving
        landing_tag_action = "cream.landing_tag_action", -- landing while holding a tag charge
        limbs = { "cream.spin_neutral", 1 }, -- the limb sprite drawn beside the body
        boss_clear = "cream.boss_clear", -- the boss-clear scene (its variants are the scene's four steps)
    },

    -- The sprites the engine starts at it (an animation, { id, variant }, or false for none).
    effects = {
        tag = "unnamed.1378", -- the tag action's charge effect
        hearts = false, -- scattered by its tag-action hammer, neutral air trick and hammer moves
        air_attack = false, -- the sprite beside it in sonic.air_attack
        bound_attack = false, -- the trail sonic.bound_attack leaves
    },

    -- Every player sound event: a cue id, or false for silence.
    sounds = {
        ["voice.hurt"] = "voice.cream.oh", -- voice when a hit with no rings kills it
        ["voice.death"] = "voice.cream.oh", -- voice on any other death
        ["voice.trick"] = "voice.cream.yeah", -- voice when an air trick starts
        ["voice.victory"] = "voice.cream.alright", -- voice at the act-clear pose
        ["voice.victory_gold"] = "voice.cream.alright", -- the same after a top-rank clear
        ["voice.select"] = "voice.cream.here_we_go", -- character select: picked
        ["voice.announcer_1"] = "voice.announcer.cream_low", -- character select: its name as leader
        ["voice.announcer_2"] = "voice.announcer.cream_high", -- character select: its name as partner
        fly = "se.cream.flying", -- flying, kept going while it flies
        trick_down_followup = "se.air_trick_sa2", -- the down trick's follow-up starts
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
        anim_step = {}, -- the cues its animations' steps play, by cue: { ["se.xxx"] = "my.cue" or false }
    },

    abilities = {
        can_fly = true, -- it flies (partner AI, bosses and objects ask)
        can_glide = false, -- it glides
        can_climb = false, -- it climbs walls
        can_air_dash = false, -- it dashes in the air
        can_hammer_bounce = false, -- it bounces on its hammer
        has_attack_companion = true, -- a companion attacks for it (Cheese)
        is_super_capable = false, -- it can turn super
        can_homing_scan = false, -- its air jump looks for a homing target
        can_glide_target_scan = false, -- its glide looks for a target
        can_air_trick = true, -- the trick button does air tricks
        jump_air_allow_underwater = false, -- its air jump works under water
        jump_air_cancels_tag_charge = true, -- jump in the air drops a tag charge even with no air move
        -- The moves it does (a move id, or false for none).
        jump_air = false, -- jump in the air (false: by pair in interactions)
        underwater_action = false, -- jump in the air under water
        underwater_action_alt = false, -- the second underwater move
        attack_ground = false, -- the attack on the ground (false: by pair in interactions)
        attack_ground_down = false, -- the attack on the ground holding down
        attack_air = false, -- the attack in the air (false: by pair in interactions)
        attack_air_up = false, -- the attack in the air holding up
        attack_air_down = "cream.trick_down", -- the attack in the air holding down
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
        trick_down_followup = "ground_pound", -- after the down air trick
        land_reset = { "swim_float", "swim_float_turn", "swim_float_look_up", "swim_float_move" }, -- states it lands from as a plain landing
    },

    -- Its pictures outside its own sprite (an animation, { id, variant }, or false).
    special_stage = {
        hud_icon = "cream.sp_stage_chaos_emerald",
        tornado_anims = {
            "cream.sp_stage_idle", "cream.sp_stage_walk", "cream.sp_stage_walk",
            "cream.sp_stage_jump", "cream.sp_stage_tripping_2", "cream.sp_stage_tripping",
            { "cream.sp_stage_tripping", 1 }, "cream.sp_stage_failure", "cream.sp_stage_failure",
            "cream.sp_stage_idle", "cream.sp_stage_lap_1_success", "cream.sp_stage_lap_1_success",
            "cream.sp_stage_failure", "cream.sp_stage_failure", "cream.sp_stage_idle",
            "cream.sp_stage_lap_1_success", "cream.sp_stage_lap_1_success", "cream.sp_stage_lap_2_success",
            "cream.sp_stage_lap_2_success", "cream.sp_stage_failure", "cream.sp_stage_failure",
        },
    },

    ui = {
        life_icon = { "life_icons", 4 }, -- the stage HUD's life icon
        intro_name = { "character_names", 3, width_left = 20, width_right = 19 }, -- its name on the stage intro
        itembox_icon = { "item_box_type", 1 }, -- its 1-UP item box icon
        omochao = "omochao2", -- Omochao's look when it picks him up
        results_name = { "mp_txt_chars_and_acts", 4 }, -- its name on the results banner
        opening_name = { "unnamed.1465", 4 }, -- its name tag in the opening showcase
        mp_indicator = { "indicator_cream_tails", 0 }, -- its off-screen multiplayer arrow
        select_portrait = { "unnamed.1388", 0 }, -- its showcase art on character select
        select_name_tag = { "charselect_nametag_names", 4 }, -- its nametag on character select
        select_wheel_icon = { "life_icons", 4 }, -- its icon on the character select wheel
        time_record_icon = { "unnamed.1105", 7, width_jp = 40, width_en = 40 }, -- its name on the time record screen
        bonus_icon = { "life_icons", 4 }, -- its icon in bonus games
    },

    -- The colour list its poses are drawn in, and its underwater colours on each zone with water
    -- (colors/cream/...pal).
    colors = {
        normal = "cream.normal",
        underwater = {
            ocean_base = "cream.underwater.ocean_base",
            toy_kingdom = "cream.underwater.toy_kingdom",
            twinkle_snow = "cream.underwater.twinkle_snow",
            cyber_track = "cream.underwater.cyber_track",
            cyber_track_act9 = "cream.underwater.cyber_track",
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
                "boost", "spin_dash", "attack_ground_v1", "spin_roll",
                "jump_air_v2", "attack_air_v2", "water_float_cream",
            },
            moves = {
                jump_air = "cream.fly",
                attack_ground = "cream.cheese_attack_alt",
                attack_ground_down = false,
                attack_air = "cream.cheese_attack_air_alt",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "CREAM & CO.",
                team_description = "Flight and Cheese support led by Cream.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
        sonic = {
            ability_bits = {
                "boost", "spin_dash", "attack_ground_v1", "spin_roll",
                "jump_air_v2", "attack_air_v2", "water_float_cream",
            },
            moves = {
                jump_air = "cream.fly",
                attack_ground = "cream.cheese_attack_alt",
                attack_ground_down = false,
                attack_air = "cream.cheese_attack_air_alt",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "EXTREME DUO",
                team_description = "Cream leads with Sonic's speed and Cheese attacks.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
        cream = {
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = false,
                attack_ground = "cream.cheese_attack",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "none",
                team_name = "CREAM",
                team_description = "Solo flight.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
        tails = {
            ability_bits = { "spin_dash", "spin_roll", "jump_air_v1", "attack_air_v1" },
            moves = {
                jump_air = "cream.umbrella_glide",
                attack_ground = "cream.cheese_attack",
                attack_ground_down = false,
                attack_air = "cream.cheese_attack_air",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "fly",
                team_name = "FLYING DUO",
                team_description = "Double aerial mastery with umbrella glide and flight.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
        knuckles = {
            ability_bits = {
                "spin_dash", "attack_ground_v2", "spin_roll",
                "jump_air_v1", "jump_air_v2", "attack_air_v1", "attack_air_v2",
            },
            moves = {
                jump_air = "cream.fly",
                attack_ground = "cream.cheese_attack_variant_c",
                attack_ground_down = false,
                attack_air = "cream.cheese_attack_air_variant_c",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "power",
                team_name = "POWER & GRACE",
                team_description = "Cheese's heavy strikes backed by Knuckles' strength.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
        amy = {
            ability_bits = {
                "spin_dash", "attack_ground_v1", "attack_ground_v2", "jump_air_v2",
                "hammer_bounce", "attack_air_v1", "attack_air_down", "air_trick",
            },
            moves = {
                jump_air = "cream.fly",
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "cream.cheese_attack_air",
                attack_air_up = false,
                attack_air_down = "cream.trick_down",
            },
            as_leader = {
                team_type = "fly",
                team_name = "TEAM JUBILEE",
                team_description = "Cheerful teamwork with air tricks and Cheese support.",
            },
            as_partner = {
                tag_action = { ground = "tag.cream_ground", air = "tag.cream_air" },
                partner_ai = "vanilla_close",
            },
        },
    },
}
