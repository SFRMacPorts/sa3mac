-- A custom character: Bolt, a small robot.
--
-- A character is built on a template (one of the five original characters), which
-- supplies every animation, voice, ability and physics value the definition does
-- not override. Bolt replaces the sprites for the common states, tweaks physics and
-- swaps Sonic's mid-air move for a double jump.

local SHEET = "sprites/bolt.png"

-- One clip of the sheet: `cells` are grid cells (row-major) of 40x44 pixel frames.
-- anchor_x / anchor_y is the point of the frame that sits on the player's position.
local function clip(cells, duration, loop_frame)
    return {
        sheet = SHEET,
        grid = { w = 40, h = 44, anchor_x = 20, anchor_y = 27, duration = duration },
        frames = cells,
        loop_frame = loop_frame, -- nil: loop from the first frame; false: play once
    }
end

local idle = sa3.sprites.load(clip({ 0, 0, 0, 0, 0, 1 }, 10))
local ball = sa3.sprites.load(clip({ 10, 11, 12, 13 }, 2))

local jumped_twice = {}

local bolt = sa3.characters.register("sa3mac.bolt", {
    name = "BOLT",
    template = "sonic",

    animations = {
        default = idle, -- every state not listed below
        idle = idle,
        run = clip({ 6, 7, 8, 9 }, 3),
        jump = ball,
        roll = ball,
        spindash = ball,
        brake = clip({ 3 }, 4),
        fall = clip({ 7 }, 4),
        hurt = clip({ 14 }, 4),
        dead = clip({ 15 }, 4),
        victory = clip({ 16, 17 }, 12),
    },

    -- Pixels per frame; anything left out keeps the template's value.
    physics = {
        max_speed = 6.5,
        jump_force = 5.25,
    },

    -- Sound. Every entry names one of the game's own cues, or false for none;
    -- anything left out keeps the template's sound (or the game's own cue).
    -- Bolt is a robot: it says nothing, and its jumps sound like springs.
    voices = { hurt = false, death = false, trick = false, victory = false, victory_gold = false },
    sounds = {
        jump = "se.spring",
        spindash_release = "se.dash_ring",
    },

    -- Jump pressed in mid-air. Returning true consumes the press, so the
    -- template's own mid-air move does not start as well.
    on_jump_action = function(player)
        if jumped_twice[player.index] then
            return false
        end
        jumped_twice[player.index] = true
        player.speed_y = -6
        player:play_sound("jump") -- Bolt's own jump sound ("se.spring" above)
        return true
    end,

    on_update = function(player)
        if not player.in_air then
            jumped_twice[player.index] = false
        end
    end,

    on_init = function(player)
        sa3.log("Bolt enters the stage as player " .. player.index)
    end,
})

return { bolt = bolt }
