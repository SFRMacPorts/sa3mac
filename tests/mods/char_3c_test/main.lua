-- Step 3C verification fixture:
--  1) sa3.moves(): every state; .moves() the reusable moves; .list()/.get()/.add()
--  2) char3c.hybrid: reused vanilla moves ('tails.fly' + 'knuckles.glide')
--  3) char3c.luastate: a Lua move with its own animation's per-frame attack box
--  4) char3c.tank: custom Lua ground + air movement replacement
--  5) char3c.dasher: spin dash and roll physics fields
-- Every character here is a complete definition: a copy of Sonic's file (as loaded) with its changes.

-- the sheet is in the animation's own folder: sprites/char3c/attack/attack_32x32.png
local attackAnim = "char3c.attack"
sa3.animations.add(attackAnim, {
    sheet = "attack_32x32.png",
    frames = {
        {
            x = 0, y = 0, w = 32, h = 32,
            origin = { 16, 16 },
            hurtbox = { -10, -12, 10, 12 },
            attack = { -8, -16, 44, 16 },
            duration = 4,
        },
    },
    variants = {
        { frames = { { frame = 0, duration = 4 } }, loop_frame = 0 },
    },
})

local hoverTicks = 0
local hoverExited = 0
local attackBoxOk = false
local moveCollideOk = false
local enemiesDefeated = 0
local statesApiOk = false

local function persistResults()
    sa3.storage.set("states_api_ok", statesApiOk)
    sa3.storage.set("hover_ticks", hoverTicks)
    sa3.storage.set("hover_exited", hoverExited)
    sa3.storage.set("attack_box_ok", attackBoxOk)
    sa3.storage.set("move_collide_ok", moveCollideOk)
    sa3.storage.set("enemies_defeated", enemiesDefeated)
    sa3.storage.save()
end

-- the move names its own slot; the character doing it fills it (char3c.luastate: char3c.attack)
sa3.moves.add("char3c.hover_attack", {
    slots = { "hover_attack" },
    on_enter = function(player)
        player.speed_x = 0
        player.speed_y = 0
        player.ground_speed = 0
        player:play("hover_attack")
        persistResults()
    end,
    on_update = function(player)
        hoverTicks = hoverTicks + 1
        local l, t, r, b = player:box("attack")
        if l ~= nil and (r - l) >= 40 and (b - t) >= 24 then
            attackBoxOk = true
        end
        player.speed_x = 0
        player.speed_y = 0
        player.ground_speed = 0
        player:move_and_collide()
        moveCollideOk = true
        -- SELECT (GBA key bit 0x4) leaves the state the normal way; on_exit runs from set_state
        if (player.keys & 0x4) ~= 0 then
            player:set_state("shared.ground")
        end
        persistResults()
    end,
    on_exit = function(player)
        hoverExited = hoverExited + 1
        persistResults()
    end,
})

do
    local all = sa3.moves()
    local moves = sa3.moves.moves()
    local custom = sa3.moves.list()
    local entry = sa3.moves.get("char3c.hover_attack")
    local hasFly = false
    local hasGlide = false
    local hasHover = false
    for i = 1, #custom do
        if custom[i] == "tails.fly" then
            hasFly = true
        elseif custom[i] == "knuckles.glide" then
            hasGlide = true
        elseif custom[i] == "char3c.hover_attack" then
            hasHover = true
        end
    end
    statesApiOk = type(all) == "table" and #all >= 150
        and type(moves) == "table" and #custom >= 160
        and hasFly and hasGlide and hasHover
        and entry ~= nil and type(entry.on_update) == "function"
    persistResults()
end

sa3.on("enemy_defeated", function(player, enemy)
    enemiesDefeated = enemiesDefeated + 1
    persistResults()
end)

local function copy_of_sonic(name)
    local d = sa3.characters.get("sonic")
    d.number = nil
    d.name = name
    if d.interactions ~= nil then
        for _, entry in pairs(d.interactions) do
            if type(entry) == "table" then
                entry.moves = nil
                if type(entry.as_leader) == "table" then
                    entry.as_leader.moves = nil
                end
                if type(entry.as_partner) == "table" then
                    entry.as_partner.moves = nil
                end
            end
        end
    end
    return d
end

-- A reused move shows the poses the character's slots name: the hybrid's file gives the slots of
-- Tails' flight and Knuckles' glide the animations Tails' and Knuckles' files give them.
local hybrid = copy_of_sonic("HYBRID")
for _, owner in ipairs({ "tails", "knuckles" }) do
    local src = sa3.characters.get(owner)
    for slot, anim in pairs(src.animations) do
        if hybrid.animations[slot] == nil then
            hybrid.animations[slot] = anim
        end
    end
    for ev, cue in pairs(src.sounds) do
        if hybrid.sounds[ev] == nil then
            hybrid.sounds[ev] = cue
        end
    end
end
hybrid.abilities.jump_air = "tails.fly"
hybrid.abilities.attack_air = "knuckles.glide"
hybrid.abilities.can_air_trick = false
-- Knuckles' glide asks the character doing it for its own glide and climb shapes (Sonic's file has neither)
hybrid.collision.glide = { 12, 12 }
hybrid.collision.climb = { 12, 20 }
sa3.characters.add("char3c.hybrid", hybrid)

local luastate = copy_of_sonic("LUAST")
luastate.abilities.attack_ground = "char3c.hover_attack"
luastate.animations.hover_attack = attackAnim
sa3.characters.add("char3c.luastate", luastate)

-- Step 3C4 (owner requirement #6): custom ground, slope and air movement as Lua moves
-- built on the physics kernel primitives (no retired movement hooks).
local TANK_SPEED_Q = sa3.int.q(3.0)
local DPAD_RIGHT_BIT = 0x10
local DPAD_LEFT_BIT = 0x20

sa3.moves.add("char3c.tank_ground", {
    on_enter = function(player)
        player:move_shape("standing", "feet")
    end,
    on_update = function(player)
        local keys = player.keys
        if sa3.int.band(keys, DPAD_RIGHT_BIT) ~= 0 then
            player.ground_speed_q = TANK_SPEED_Q
            player.facing_left = false
        elseif sa3.int.band(keys, DPAD_LEFT_BIT) ~= 0 then
            player.ground_speed_q = -TANK_SPEED_Q
            player.facing_left = true
        else
            player.ground_speed_q = 0
        end
        -- Intentionally skips player:apply_slope() so slope gravity does not affect the tank.
        if player:pressed("jump") then
            player.speed_x_q = player.ground_speed_q
            player.speed_y_q = 0
            player:set_state("char3c.tank_air")
            return
        end
        player:ground_to_air_speed()
        player:move()
        player:collide_walls()
        local ev = player:collide_ground()
        if ev == "left_ground" then
            player:set_state("char3c.tank_air")
        end
    end,
})

sa3.moves.add("char3c.tank_air", {
    on_update = function(player)
        local keys = player.keys
        if sa3.int.band(keys, DPAD_RIGHT_BIT) ~= 0 then
            player.speed_x_q = TANK_SPEED_Q
            player.facing_left = false
        elseif sa3.int.band(keys, DPAD_LEFT_BIT) ~= 0 then
            player.speed_x_q = -TANK_SPEED_Q
            player.facing_left = true
        else
            player.speed_x_q = 0
        end
        player.speed_y_q = 0
        player:move()
        local ev = player:collide_air()
        if ev == "land" or ev == "land_rolling" or ev == "land_tag_charged" then
            player:set_state("char3c.tank_ground")
        end
    end,
})

local tank = copy_of_sonic("TANK")
tank.on_update = function(player)
    if player:in_state("shared.ground") or player:in_state("shared.stand_idle")
        or player:in_state("shared.run") or player:in_state("shared.run_update") then
        player:set_state("char3c.tank_ground")
    end
end
sa3.characters.add("char3c.tank", tank)

local dasher = copy_of_sonic("DASHER")
dasher.physics.spindash_initial = 3.0
dasher.physics.spindash_tap_boost = 1.0
dasher.physics.spindash_max = 5.0
dasher.physics.spindash_release = { 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0 }
dasher.physics.roll_friction = 16 / 256
sa3.characters.add("char3c.dasher", dasher)
