-- Step 3C4 CHARMOVES contract fixture:
--  (d) charmoves.glider borrows knuckles.glide & tails.fly with its own tuning.knuckles.glide.speed
--  (e) charmoves.dasher binds its own copied/modified air dash move (vanilla Sonic unchanged)
--  Item 7: charmoves.heavy_strike declares no_itembox_bounce = true and break_tier = 3

local function copy_of_sonic(name)
    local d = sa3.characters.get("sonic")
    d.number = nil
    d.name = name
    return d
end

-- (d) Borrowed moves with character-local tuning override
local glider = copy_of_sonic("GLIDER")
for _, owner in ipairs({ "tails", "knuckles" }) do
    local src = sa3.characters.get(owner)
    for slot, anim in pairs(src.animations) do
        if glider.animations[slot] == nil then
            glider.animations[slot] = anim
        end
    end
    for ev, cue in pairs(src.sounds) do
        if glider.sounds[ev] == nil then
            glider.sounds[ev] = cue
        end
    end
end
glider.abilities.attack_air = "knuckles.glide"
glider.abilities.jump_air = "tails.fly"
glider.abilities.can_glide = true
glider.abilities.can_climb = true
glider.abilities.can_fly = true
glider.collision.glide = { 12, 12 }
glider.collision.climb = { 12, 20 }
glider.tuning = {
    knuckles = {
        glide = {
            speed = 6.0,
        },
    },
}
sa3.characters.add("charmoves.glider", glider)

-- (e) Copied & modified sonic.air_dash bound only to charmoves.dasher
sa3.moves.add("charmoves.fast_air_dash", {
    slots = { "jump_dash" },
    sound_events = { "air_dash" },
    tunables = {
        boost_x = 12.0,
    },
    on_enter = function(p)
        local spd = p:tunable("boost_x") or 12.0
        p.speed_x_q = p.facing_left and -sa3.int.q(spd) or sa3.int.q(spd)
        p.speed_y_q = 0
        p:set_anim("jump_dash")
    end,
    on_update = function(p)
        p:move()
        p:collide_air()
    end,
})

local dasher = copy_of_sonic("CMDASH")
dasher.abilities.jump_air = "charmoves.fast_air_dash"
sa3.characters.add("charmoves.dasher", dasher)

-- Item 7: move-driven attack flags
sa3.moves.add("charmoves.heavy_strike", {
    no_itembox_bounce = true,
    break_tier = 3,
    on_update = function(p)
    end,
})
