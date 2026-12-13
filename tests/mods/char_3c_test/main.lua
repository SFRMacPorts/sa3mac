-- Step 3C verification fixture:
--  1) sa3.player_states() callable compatibility + .moves()/.list()/.get()/.register()
--  2) char3c.hybrid: reused vanilla moves ('tails.fly' + 'knuckles.glide')
--  3) char3c.luastate: custom Lua player state with custom ModSprite per-frame attackbox
--  4) char3c.tank: custom Lua ground + air movement replacement
--  5) char3c.dasher: spin dash and roll physics fields

local attackAnim = sa3.sprites.load({
    sheet = "attack_32x32.png",
    bpp = 4,
    frames = {
        {
            x = 0, y = 0, w = 32, h = 32,
            origin = { 16, 16 },
            hitbox = { left = -10, top = -12, right = 10, bottom = 12 },
            attackbox = { left = -8, top = -16, right = 44, bottom = 16 },
            duration = 4,
        },
    },
    variants = {
        { frames = { { frame = 0, duration = 4 } }, loop_frame = 0 },
    },
})

local hoverTicks = 0
local hoverExited = 0
local attackboxOk = false
local moveCollideOk = false
local enemiesDefeated = 0
local statesApiOk = false

local function persistResults()
    sa3.storage.set("states_api_ok", statesApiOk)
    sa3.storage.set("hover_ticks", hoverTicks)
    sa3.storage.set("hover_exited", hoverExited)
    sa3.storage.set("attackbox_ok", attackboxOk)
    sa3.storage.set("move_collide_ok", moveCollideOk)
    sa3.storage.set("enemies_defeated", enemiesDefeated)
    sa3.storage.save()
end

sa3.player_states.register("char3c.hover_attack", {
    on_enter = function(player)
        player.speed_x = 0
        player.speed_y = 0
        player.ground_speed = 0
        player:set_animation(attackAnim, 0)
        persistResults()
    end,
    on_update = function(player)
        hoverTicks = hoverTicks + 1
        local l, t, r, b = player:hitbox(2)
        if l ~= nil and (r - l) >= 40 and (b - t) >= 24 then
            attackboxOk = true
        end
        player.speed_x = 0
        player.speed_y = 0
        player.ground_speed = 0
        player:move_and_collide()
        moveCollideOk = true
        -- SELECT (GBA key bit 0x4) leaves the state the normal way; on_exit runs from set_state
        if (player.keys & 0x4) ~= 0 then
            player:set_state("ground")
        end
        persistResults()
    end,
    on_exit = function(player)
        player:clear_animation()
        hoverExited = hoverExited + 1
        persistResults()
    end,
})

do
    local all = sa3.player_states()
    local moves = sa3.player_states.moves()
    local custom = sa3.player_states.list()
    local entry = sa3.player_states.get("char3c.hover_attack")
    local hasFly = false
    local hasGlide = false
    for i = 1, #moves do
        if moves[i] == "tails.fly" then
            hasFly = true
        elseif moves[i] == "knuckles.glide" then
            hasGlide = true
        end
    end
    local hasHover = false
    for i = 1, #custom do
        if custom[i] == "char3c.hover_attack" then
            hasHover = true
        end
    end
    statesApiOk = type(all) == "table" and #all >= 300
        and hasFly and hasGlide and hasHover
        and entry ~= nil and entry.id == "char3c.hover_attack"
    persistResults()
end

sa3.on("enemy_defeated", function(player, enemy)
    enemiesDefeated = enemiesDefeated + 1
    persistResults()
end)

sa3.characters.register("char3c.hybrid", {
    name = "HYBRID",
    template = "sonic",
    abilities = {
        jump_air = "tails.fly",
        attack_air = "knuckles.glide",
        can_air_trick = false,
    },
})

sa3.characters.register("char3c.luastate", {
    name = "LUAST",
    template = "sonic",
    abilities = {
        attack_ground = "char3c.hover_attack",
    },
})

sa3.characters.register("char3c.tank", {
    name = "TANK",
    template = "sonic",
    movement = {
        -- on the ground the engine moves the player by ground_speed (along the floor);
        -- speed_x / speed_y are the air velocity
        on_ground = function(player, input, dt)
            if input.right then
                player.ground_speed = 3.0
                player.facing_left = false
            elseif input.left then
                player.ground_speed = -3.0
                player.facing_left = true
            else
                player.ground_speed = 0
            end
            return true
        end,
        on_air = function(player, input, dt)
            if input.right then
                player.speed_x = 3.0
                player.facing_left = false
            elseif input.left then
                player.speed_x = -3.0
                player.facing_left = true
            else
                player.speed_x = 0
            end
            player.speed_y = 0
            return true
        end,
    },
})

sa3.characters.register("char3c.dasher", {
    name = "DASHER",
    template = "sonic",
    physics = {
        spindash_initial = 3.0,
        spindash_tap_boost = 1.0,
        spindash_max = 5.0,
        spindash_release = { 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0 },
        roll_friction = 16 / 256,
    },
})
