-- Sonic: one of the game's characters, written in the same format as any character (characters/sonic.lua,
-- id "sonic"). Copy this file to start a character of your own. A content folder with a file at this path
-- replaces it; sa3.characters.overwrite changes single fields of it. Every field is required (except
-- `number`); animations, sounds, colour lists, looks and pictures are named by id, never by number.

return {
    number = 0, -- the engine's character slot (only the game's five characters have one)
    name = "SONIC", -- the name the menus show
    unlocked = true, -- playable from the start
    select_order = 0, -- its place in select order (the game's: Sonic, Tails, Knuckles, Cream, Amy); a new game starts with the first two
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
        knockback = { 1.375, 2.75 }, -- the speed a hit throws it back, { x, y }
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
    -- A slot names an animation by id ("sonic.idle"), or { id, variant }. Any animation can be named,
    -- another character's included ("knuckles.glide"): that is how one character shows another's poses.
    animations = {
        idle = "sonic.idle", -- standing still
        look_up = "sonic.look_up", -- looking up
        look_down = "sonic.look_down", -- crouching (looking down)
        tag_action_hold = "sonic.tag_action_hold", -- holding a tag action charge, standing
        tag_action_hold_look_up = "sonic.tag_action_hold_look_up", -- holding a tag charge, looking up
        tag_action_hold_look_down = "sonic.tag_action_hold_look_down", -- holding a tag charge, crouching
        await_input_a = "sonic.await_input_a", -- idle, waiting (first)
        await_input_b = "sonic.await_input_b", -- idle, waiting (second)
        run = "sonic.run", -- walking and running (the engine picks the variant by speed)
        tag_action_run = "sonic.tag_action_run", -- running while holding a tag charge (variant by speed)
        spin_dash = "sonic.spin_dash", -- charging a spin dash
        spin_neutral = "sonic.spin_neutral", -- rolling / in a ball
        turn = "sonic.turn", -- turning round
        ply_013 = "sonic.ply_013", -- standing pose 13
        ply_014 = "sonic.ply_014", -- standing pose 14
        brake = "sonic.brake", -- braking skid
        brake_sliding = "sonic.brake_sliding", -- skid sliding
        brake_tag_action = "sonic.brake_tag_action", -- skid while holding a tag charge
        spin_jump_a = "sonic.spin_jump_a", -- spin jump, rising
        spin_jump_b = "sonic.spin_jump_b", -- spin jump, falling (also the air spin and homing attack)
        jump_tag_action = "sonic.jump_tag_action", -- jumping while holding a tag charge
        fall = "sonic.fall", -- falling
        push = "sonic.push", -- pushing a wall
        edge_forward = "sonic.edge_forward", -- teetering on an edge, facing it
        edge_backward = "sonic.edge_backward", -- teetering on an edge, back to it
        breathe = "sonic.breathe", -- breathing an air bubble
        piggy_back = "sonic.piggy_back", -- riding piggyback on a flying partner (Tails' tag action)
        hanging = "sonic.hanging", -- hanging from a carrying partner
        hanging_turn = "sonic.hanging_turn", -- hanging while the carrying partner turns
        command_cheese = "sonic.command_cheese", -- lent Cheese, standing (Cream's tag action) (shared.cheese_lent_ground)
        command_cheese_air = "sonic.command_cheese_air", -- lent Cheese, running (shared.cheese_lent_ground)
        command_cheese_air_2 = "sonic.command_cheese_air_2", -- lent Cheese, in the air (shared.cheese_lent_air)
        upper_spin = "sonic.upper_spin", -- spun up by a partner
        hit = "sonic.hit", -- hurt, knocked back
        died = "sonic.died", -- dying
        jump = "sonic.jump", -- a plain (uncurled) jump
        corkscrew_run = "sonic.corkscrew_run", -- running a corkscrew
        dash_ring = "sonic.air_dash", -- launched by a dash ring
        grinding_neutral = "sonic.grinding_neutral", -- grinding a rail
        rotating_handle_a = "sonic.rotating_handle_a", -- swinging on a handle (first)
        rotating_handle_b = "sonic.rotating_handle_b", -- swinging on a handle (second)
        handle_hanging = "sonic.handle_hanging", -- hanging from a lift handle
        bounce_capsule_top = "sonic.bounce_capsule_top", -- bounced off a capsule
        corkscrew_run_2 = "sonic.corkscrew_run_2", -- running a corkscrew (second)
        pole_dance = "sonic.pole_dance", -- sliding down a pole
        ice_slide = "sonic.ice_slide", -- sliding on ice
        unknown_137 = "sonic.unknown_137", -- launched (state 137)
        fall_grip = "sonic.fall_grip", -- gripping while falling
        hit_2 = "sonic.hit_2", -- hurt (second)
        hanging_2 = "sonic.hanging_2", -- hanging (second)
        idle_3 = "sonic.idle_3", -- standing (third)
        barrel_hang = "sonic.barrel_hang", -- hanging from a barrel
        frozen = "sonic.frozen", -- frozen in ice
        sp_stage_pilot = "sonic.sp_stage_pilot", -- the special stage
        sp_stage_tripping_2 = "sonic.sp_stage_tripping_2", -- tripping in the special stage
        stage_clear_neutral = "sonic.stage_clear_neutral", -- the act-clear pose
        stage_clear_gold = "sonic.stage_clear_gold", -- the act-clear pose after a top-rank clear
        snap = "sonic.snap", -- the goal snapshot pose
        omochao_pick_up = "sonic.omochao_pick_up", -- picking Omochao up
        omochao_pick_sit_down = { "sonic.omochao_pick_up", 1 }, -- sitting down with Omochao
        atk_neutral_a = "sonic.atk_neutral_a", -- the first ground attack pose (sonic.skid_attack, sonic.somersault)
        atk_neutral_b = "sonic.atk_neutral_b", -- the second ground attack pose (sonic.skid_attack_strong)
        atk_air = "sonic.atk_air", -- the air attack (sonic.air_attack)
        atk_piko_piko = "sonic.atk_piko_piko", -- starting a tag attack
        trick_side = "sonic.trick_side", -- the forward / neutral air trick
        trick_down = "sonic.trick_down", -- the down air trick (sonic.bound_attack)
        jump_dash = "sonic.jump_dash", -- the air dash (sonic.air_dash)
        upper_dash = "sonic.upper_dash", -- the up dash (sonic.trick_up)
        trick_up = "sonic.trick_up", -- the up air trick
        throw = "sonic.throw", -- thrown by a partner (Knuckles' tag action)
        gliding_atop = "sonic.gliding_atop", -- riding a gliding partner
        gliding_atop_turn = "sonic.gliding_atop_turn", -- riding a gliding partner as it turns
        grinding_2 = "sonic.grinding_2", -- grinding a rail (Sonic's)
        grinding_2_spin = "sonic.grinding_2_spin", -- spinning on a rail
        super_sonic_move_0 = { "super_sonic_moves", 2 }, -- Super Sonic, move pose 0
        super_sonic_move_1 = { "super_sonic_moves", 1 }, -- Super Sonic, move pose 1
        super_sonic_move_2 = { "super_sonic_moves", 3 }, -- Super Sonic, move pose 2
        super_sonic_move_3 = "super_sonic_moves", -- Super Sonic, move pose 3
        super_sonic_move_4 = { "super_sonic_moves", 6 }, -- Super Sonic, move pose 4
        super_sonic_move_5 = { "super_sonic_moves", 14 }, -- Super Sonic, move pose 5
        super_sonic_move_6 = { "super_sonic_moves", 18 }, -- Super Sonic, move pose 6
        super_sonic_move_7 = { "super_sonic_moves", 10 }, -- Super Sonic, move pose 7
        super_sonic_move_8 = { "super_sonic_moves", 4 }, -- Super Sonic, move pose 8
        super_sonic_move_9 = { "super_sonic_moves", 8 }, -- Super Sonic, move pose 9
        super_sonic_move_10 = { "super_sonic_moves", 16 }, -- Super Sonic, move pose 10
        super_sonic_move_11 = { "super_sonic_moves", 12 }, -- Super Sonic, move pose 11
        super_sonic_move_12 = { "super_sonic_moves", 7 }, -- Super Sonic, move pose 12
        super_sonic_move_13 = { "super_sonic_moves", 15 }, -- Super Sonic, move pose 13
        super_sonic_move_14 = { "super_sonic_moves", 19 }, -- Super Sonic, move pose 14
        super_sonic_move_15 = { "super_sonic_moves", 11 }, -- Super Sonic, move pose 15
        super_sonic_move_16 = { "super_sonic_moves", 5 }, -- Super Sonic, move pose 16
        super_sonic_move_17 = { "super_sonic_moves", 9 }, -- Super Sonic, move pose 17
        super_sonic_move_18 = { "super_sonic_moves", 17 }, -- Super Sonic, move pose 18
        super_sonic_move_19 = { "super_sonic_moves", 13 }, -- Super Sonic, move pose 19
        super_sonic_tag_action_0 = "super_sonic_tag_action_hold", -- Super Sonic holding a tag charge
        super_sonic_tag_action_1 = { "super_sonic_tag_action_hold", 1 }, -- Super Sonic holding a tag charge (second)
        super_sonic_paralysed = "super_sonic_paralysed", -- Super Sonic paralysed
        super_sonic_transformation_0 = "sonic_to_super_sonic", -- turning into Super Sonic, step 0
        super_sonic_transformation_1 = { "sonic_to_super_sonic", 1 }, -- turning into Super Sonic, step 1
        super_sonic_transformation_2 = { "sonic_to_super_sonic", 2 }, -- turning into Super Sonic, step 2
        super_sonic_transformation_3 = { "sonic_to_super_sonic", 3 }, -- turning into Super Sonic, step 3
        super_sonic_transformation_4 = { "sonic_to_super_sonic", 4 }, -- turning into Super Sonic, step 4
        super_sonic_transformation_5 = { "sonic_to_super_sonic", 5 }, -- turning into Super Sonic, step 5
        super_sonic_transformation_6 = { "sonic_to_super_sonic", 6 }, -- turning into Super Sonic, step 6
        landing_tag_action = "sonic.landing_tag_action", -- landing while holding a tag charge
        boss_clear = "sonic.boss_clear", -- the boss-clear scene (its variants are the scene's four steps)
    },

    -- The sprites the engine starts at it (an animation, { id, variant }, or false for none).
    effects = {
        tag = "unnamed.1375", -- the tag action's charge effect
        hearts = false, -- scattered by its tag-action hammer, neutral air trick and hammer moves
        air_attack = { "sonic.atk_air", 1 }, -- the sprite beside it in sonic.air_attack
        bound_attack = { "sonic.trick_down", 3 }, -- the trail sonic.bound_attack leaves
    },

    -- Every player sound event: a cue id, or false for silence.
    sounds = {
        ["voice.hurt"] = "voice.sonic.whoa", -- voice when a hit with no rings kills it
        ["voice.death"] = "voice.sonic.whoa", -- voice on any other death
        ["voice.trick"] = "voice.sonic.yeah", -- voice when an air trick starts
        ["voice.victory"] = "voice.sonic.alright", -- voice at the act-clear pose
        ["voice.victory_gold"] = "voice.sonic.alright", -- the same after a top-rank clear
        ["voice.select"] = "voice.sonic.okay", -- character select: picked
        ["voice.announcer_1"] = "voice.announcer.sonic_low", -- character select: its name as leader
        ["voice.announcer_2"] = "voice.announcer.sonic_high", -- character select: its name as partner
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
        air_dash = "se.air_dash", -- air dash
        upper_dash = "se.air_dash", -- up dash / trick up
        air_attack = "se.air_attack", -- air attack
        ground_slide = "se.ground_slide", -- somersault / skid attack slide
        skid_attack_strong = "se.sonic.skid_strong", -- strong skid attack
        bound_bounce = "se.bound_bounce", -- bound attack bounce
        anim_step = {}, -- the cues its animations' steps play, by cue: { ["se.xxx"] = "my.cue" or false }
    },

    abilities = {
        can_fly = false, -- it flies (partner AI, bosses and objects ask)
        can_glide = false, -- it glides
        can_climb = false, -- it climbs walls
        can_air_dash = true, -- it dashes in the air
        can_hammer_bounce = false, -- it bounces on its hammer
        has_attack_companion = false, -- a companion attacks for it (Cheese)
        is_super_capable = true, -- it can turn super
        can_homing_scan = true, -- its air jump looks for a homing target
        can_glide_target_scan = false, -- its glide looks for a target
        can_air_trick = true, -- the trick button does air tricks
        jump_air_allow_underwater = true, -- its air jump works under water
        jump_air_cancels_tag_charge = false, -- jump in the air drops a tag charge even with no air move
        -- The moves it does (a move id, or false for none).
        jump_air = false, -- jump in the air (false: by pair in interactions)
        underwater_action = false, -- jump in the air under water
        underwater_action_alt = false, -- the second underwater move
        attack_ground = false, -- the attack on the ground (false: by pair in interactions)
        attack_ground_down = false, -- the attack on the ground holding down
        attack_air = false, -- the attack in the air (false: by pair in interactions)
        attack_air_up = "sonic.trick_up", -- the attack in the air holding up
        attack_air_down = "sonic.bound_attack", -- the attack in the air holding down
        trick_up = "sonic.air_trick_up", -- the up air trick
        trick_down = "sonic.bound_attack", -- the down air trick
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
        hud_icon = "sonic.sp_stage_chaos_emerald",
        tornado_anims = {
            "sonic.sp_stage_idle", "sonic.sp_stage_walk", "sonic.sp_stage_walk",
            "sonic.sp_stage_jump", "sonic.sp_stage_tripping_2", "sonic.sp_stage_tripping",
            { "sonic.sp_stage_tripping", 1 }, "sonic.died", "sonic.died",
            "sonic.sp_stage_idle", "sonic.sp_stage_lap_1_success", { "sonic.sp_stage_lap_1_success", 1 },
            "sonic.sp_stage_failure", "sonic.sp_stage_failure", "sonic.sp_stage_idle",
            "sonic.sp_stage_lap_1_success", "sonic.sp_stage_lap_1_success", "sonic.sp_stage_lap_2_success",
            "sonic.sp_stage_lap_2_success", "sonic.sp_stage_failure", "sonic.sp_stage_failure",
        },
    },

    ui = {
        life_icon = { "life_icons", 0 }, -- the stage HUD's life icon
        intro_name = { "character_names", 0, width_left = 18, width_right = 18 }, -- its name on the stage intro
        itembox_icon = { "item_box_type", 0 }, -- its 1-UP item box icon
        omochao = "omochao1", -- Omochao's look when it picks him up
        results_name = { "mp_txt_chars_and_acts", 0 }, -- its name on the results banner
        opening_name = { "unnamed.1465", 0 }, -- its name tag in the opening showcase
        mp_indicator = { "indicator_sonic", 0 }, -- its off-screen multiplayer arrow
        select_portrait = { "unnamed.1380", 0 }, -- its showcase art on character select
        select_name_tag = { "charselect_nametag_names", 0 }, -- its nametag on character select
        select_wheel_icon = { "life_icons", 0 }, -- its icon on the character select wheel
        time_record_icon = { "unnamed.1105", 3, width_jp = 40, width_en = 40 }, -- its name on the time record screen
        bonus_icon = { "life_icons", 0 }, -- its icon in bonus games
    },

    -- The colour list its poses are drawn in, and its underwater colours on each zone with water
    -- (colors/sonic/...pal).
    colors = {
        normal = "sonic.normal",
        underwater = {
            ocean_base = "sonic.underwater.ocean_base",
            toy_kingdom = "sonic.underwater.toy_kingdom",
            twinkle_snow = "sonic.underwater.twinkle_snow",
            cyber_track = "sonic.underwater.cyber_track",
            cyber_track_act9 = "sonic.underwater.cyber_track",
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
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = false,
                attack_ground = "sonic.somersault",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "SONIC & CO.",
                team_description = "High-speed duo led by Sonic.",
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
        sonic = {
            ability_bits = { "boost", "spin_dash", "spin_roll" },
            moves = {
                jump_air = false,
                attack_ground = "sonic.somersault",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "none",
                team_name = "SONIC",
                team_description = "Solo speed.",
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
        cream = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "jump_air_v2", "fly_boost", "cream_boost" },
            moves = {
                jump_air = "sonic.air_dash",
                attack_ground = "sonic.somersault",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "EXTREME DUO",
                team_description = "Blazing speed paired with Cheese's aerial support.",
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
        tails = {
            ability_bits = { "boost", "spin_dash", "spin_roll", "air_trick" },
            moves = {
                jump_air = false,
                attack_ground = "sonic.somersault",
                attack_ground_down = false,
                attack_air = false,
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "UNBREAKABLE BOND",
                team_description = "Classic speed and flight teamwork.",
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
        knuckles = {
            ability_bits = {
                "boost", "spin_dash", "attack_ground_v1", "spin_roll",
                "attack_air_v2", "attack_air_up", "attack_air_down",
            },
            moves = {
                jump_air = false,
                attack_ground = "sonic.skid_attack_strong",
                attack_ground_down = false,
                attack_air = "sonic.air_attack",
                attack_air_up = "sonic.trick_up",
                attack_air_down = "sonic.bound_attack",
            },
            as_leader = {
                team_type = "speed",
                team_name = "FIGHTING BUDDIES",
                team_description = "Relentless speed and hard-hitting combos.",
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
        amy = {
            ability_bits = {
                "boost", "spin_dash", "attack_ground_v1", "attack_ground_v2",
                "hammer_bounce", "attack_air_v1",
            },
            moves = {
                jump_air = false,
                attack_ground = "shared.tag_attack",
                attack_ground_down = false,
                attack_air = "shared.air_spin",
                attack_air_up = false,
                attack_air_down = false,
            },
            as_leader = {
                team_type = "speed",
                team_name = "LOVELY COUPLE",
                team_description = "Stylish speed with hammer-boosted tag attacks.",
                animations = {
                    grinding_neutral = "sonic.grinding_2",
                },
            },
            as_partner = {
                tag_action = { ground = "tag.sonic_ground", air = "tag.sonic_air" },
                partner_ai = "vanilla",
            },
        },
    },
}
