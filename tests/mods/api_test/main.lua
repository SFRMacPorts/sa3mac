-- Fixture for HEADLESS_TEST_API (scripts/run_checks.sh API).
-- Every check stores its outcome in R; the C side reads it back from this mod's storage and
-- separately verifies what the engine did. The frame numbers are matched by the C harness.

local C = sa3.constants
local R = {}       -- results, written to storage at the end
local F = -1       -- frames since the stage started
local cancel_hurt = false
local states_seen = {} -- state names reported by player_state_change
local trace = {} -- late events with their frame, printed by the harness
local function note(what)
    if F > 700 then
        trace[#trace + 1] = what .. "@" .. F
    end
end
local counts = { ring_gain = 0, ring_loss = 0, life_gain = 0, life_loss = 0, hurt = 0, death = 0, pause = 0, unpause = 0,
                 item_box = 0, enemy = 0, checkpoint = 0, screen = 0, boss_hit = 0, boss_defeated = 0, stage_clear = 0,
                 state_change = 0 }

local function check(name, cond)
    R[name] = cond and true or false
end

-- ---------------------------------------------------------------- events
sa3.on("screen_change", function(name, prev)
    counts.screen = counts.screen + 1
    R.screen_name = name
end)

sa3.on("ring_gain", function(count, total)
    counts.ring_gain = counts.ring_gain + 1
    note("ring_gain" .. count)
    if count == 3 then
        R.ring_gain_total = total
        return 6 -- the pickup becomes worth 6
    end
end)

sa3.on("life_gain", function(count, total)
    counts.life_gain = counts.life_gain + 1
    return false -- cancel every extra life
end)

sa3.on("player_hurt", function(player)
    counts.hurt = counts.hurt + 1
    if cancel_hurt then
        return false
    end
end)

sa3.on("ring_loss", function(player, count)
    counts.ring_loss = counts.ring_loss + 1
    note("ring_loss" .. count)
    R.ring_loss_count = count
end)

sa3.on("player_death", function(player)
    counts.death = counts.death + 1
end)

sa3.on("life_loss", function(player, lives)
    counts.life_loss = counts.life_loss + 1
    R.life_loss_lives = lives
end)

sa3.on("pause", function() counts.pause = counts.pause + 1 end)
sa3.on("unpause", function() counts.unpause = counts.unpause + 1 end)

sa3.on("item_box", function(player, item)
    counts.item_box = counts.item_box + 1
    note("box")
    R.item_box_item = item
    if counts.item_box == 1 then
        return false -- the first box gives nothing
    end
end)

sa3.on("boss_hit", function(hits_left, level)
    counts.boss_hit = counts.boss_hit + 1
    R.boss_hits_left = hits_left
end)

sa3.on("boss_defeated", function(level)
    counts.boss_defeated = counts.boss_defeated + 1
    R.boss_level = level
end)

sa3.on("player_state_change", function(player, new, old)
    counts.state_change = counts.state_change + 1
    states_seen[new or "?"] = true
    if new == "stage_clear_pose_wait" then
        R.state_change_seen = (player.state == new)
    end
end)

sa3.on("enemy_defeated", function(x, y, player)
    counts.enemy = counts.enemy + 1
    note("enemy")
    R.enemy_x, R.enemy_y = x, y
end)

sa3.on("checkpoint", function(player, x, y)
    counts.checkpoint = counts.checkpoint + 1
    note("checkpoint")
    R.checkpoint_x, R.checkpoint_y = x, y
end)

sa3.on("stage_exit", function(level) end)

-- ---------------------------------------------------------------- drawing
local image = sa3.ui.load_image("image.png")
local font = sa3.ui.load_font("font.png", { cell_w = 4, cell_h = 6, chars = "AB " })
check("image_size", image.width == 8 and image.height == 8)
check("font_size", font.height == 6)
check("bad_image", not pcall(sa3.ui.load_image, "missing.png"))
check("bad_path", not pcall(sa3.ui.load_image, "../api_peer/main.lua"))

-- fonts made of game sprites
local gfont = sa3.ui.game_font("ascii")
check("game_font", gfont.height > 0 and gfont:has("A") and not gfont:has(" ") and sa3.ui.text_width("10", gfont) > 0)
local dfont = sa3.ui.sprite_font({ anim = "ascii", chars = "0123456789", first_variant = 16 })
check("sprite_font", dfont:has("7") and not dfont:has("A") and sa3.ui.text_width("7", dfont) == sa3.ui.text_width("7", gfont))
check("bad_game_font", not pcall(sa3.ui.game_font, "nope"))
check("bad_sprite_font", not pcall(sa3.ui.sprite_font, { anim = "ascii", chars = "A", first_variant = 5000 }))

local RED, GREEN, BLUE, WHITE = sa3.rgb(248, 0, 0), sa3.rgb(0, 248, 0), sa3.rgb(0, 0, 248), sa3.rgb(248, 248, 248)
local YELLOW = sa3.rgb(248, 248, 0)

sa3.on("hud_render", function(hud)
    if F < 0 then
        return
    end
    local Y = 70 -- clear of the game's own HUD; the harness looks at the same coordinates
    hud:fill_rect(0, Y, 10, 10, RED)                 -- solid block
    hud:fill_rect(20, Y, 10, 10, BLUE, 128)          -- translucent over nothing
    hud:fill_rect(40, Y, 10, 10, RED)
    hud:fill_rect(40, Y, 10, 10, BLUE, 128)          -- translucent over solid: blended, stays solid
    hud:set_clip(60, Y, 5, 5)
    hud:fill_rect(0, 0, hud.width, hud.height, GREEN) -- only the 5x5 clip gets filled
    hud:clear_clip()
    hud:draw_rect(70, Y, 6, 6, YELLOW)               -- 20 outline pixels
    hud:draw_line(80, Y, 89, Y, YELLOW)              -- 10 pixels
    hud:draw_image(image, 100, Y)                    -- 8x8 as is
    hud:draw_image(image, 120, Y, { scale = 2, src_x = 0, src_y = 0, src_w = 4, src_h = 4 }) -- 8x8 of red
    hud:draw_image(image, 140, Y, { flip_x = true })
    hud:draw_text(0, Y + 20, "AB A", { font = font, color = GREEN })
    local w, h = hud:draw_text(0, Y + 40, "TEXT", WHITE)
    R.text_w, R.text_h = w, h
    hud:draw_sprite("sonic.idle", 0, 205, Y + 30)    -- animation sonic.idle, frame 0
    hud:draw_text(0, Y + 60, "SCORE 10", { font = gfont })              -- the game's own colours
    hud:draw_text(0, Y + 90, "2468", { font = dfont, color = RED })     -- tinted
    hud:draw_sprite("unnamed.0859", 0, 340, Y + 40)  -- an animation with 8bpp tiles
    R.hud_w, R.hud_h = hud.width, hud.height
end)

-- measuring needs no hud object
do
    local w1 = sa3.ui.text_width("AB", font)       -- (3+1) + (1+1)
    local w, h, lines = sa3.ui.measure_text("AAAA AAAA AAAA", { font = font, wrap = 20 })
    check("font_width", w1 == 6)
    check("wrap_lines", lines == 3 and w == 16 and h == 3 * font.line_height)
    local bw, bh, blines = sa3.ui.measure_text("one\ntwo")
    check("newline_lines", blines == 2 and bw > 0)
end

-- ---------------------------------------------------------------- timers and tasks
-- A timer set during frame N runs at the start of frame N + delay, before that frame's
-- frame_update hooks (so this script's own counter F still reads N + delay - 1 inside it).
local every_runs, every_id = 0, nil
local after_fired, task_log = false, {}

-- ---------------------------------------------------------------- mod-to-mod
do
    local peer = sa3.import("apitest.peer")
    check("import", peer ~= nil and peer.add(2, 3) == 5 and peer.name == "peer")
    check("import_missing", sa3.import("apitest.nobody") == nil)
    local ids = {}
    for _, m in ipairs(sa3.mods.list()) do
        ids[m.id] = m
    end
    check("mods_list", ids["apitest.main"] ~= nil and ids["apitest.peer"] ~= nil and ids["apitest.peer"].version == "1.0.0")
    check("mods_is_loaded", sa3.mods.is_loaded("apitest.peer") and not sa3.mods.is_loaded("apitest.nobody"))
end

local finished = false
local function finish()
    if finished then
        return
    end
    finished = true
    R.trace = table.concat(trace, " ")
    for k, v in pairs(counts) do
        R["n_" .. k] = v
    end
    sa3.storage.set("results", R)
    sa3.storage.save()
end

sa3.on("stage_clear", function(level, time, rings)
    counts.stage_clear = counts.stage_clear + 1
    note("clear")
    R.clear_level, R.clear_rings = level, rings
    R.clear_time_ok = type(time) == "number" and time > 0
end)

-- ---------------------------------------------------------------- per-frame script
local input_seen = { a_held = false, jump_pressed = false, raw_while_captured = false, repeated = 0 }
local shake_seen = false
local start_lives

local steps = {
    [5] = function(p)
        check("screen", sa3.screen() == "stage")
        sa3.stage.rings = 5
        sa3.stage.lives = 3
        start_lives = sa3.stage.lives
        -- timers
        local f0 = F
        sa3.after(5, function() after_fired = true end)
        every_id = sa3.every(3, function()
            every_runs = every_runs + 1
            if every_runs == 4 then
                sa3.cancel(every_id)
            end
        end)
        sa3.spawn(function(tag)
            task_log[#task_log + 1] = tag .. (F - f0)
            sa3.wait(7)
            task_log[#task_log + 1] = "b" .. (F - f0)
            sa3.wait(1)
            task_log[#task_log + 1] = "c" .. (F - f0)
        end, "a")
        local dead_timer = sa3.after(1, function() R.cancelled_timer_ran = true end)
        sa3.cancel(dead_timer)
    end,
    [9] = function(p) check("after_not_early", not after_fired) end,
    [10] = function(p) check("after", after_fired) end,
    -- frame 60: the harness calls StageStats_AddRings(3); frame 70: StageStats_AddLives(1); frames 80..84: pause flag
    [100] = function(p)
        R.rings_before_hurt = sa3.stage.rings
        R.hurt_landed = p:hurt()
    end,
    [102] = function(p)
        R.rings_after_hurt = sa3.stage.rings
    end,
    [260] = function(p)
        cancel_hurt = true
        p.invulnerable_frames = 0 -- still flashing from the first hit otherwise
        p.invincible_frames = 0
        local before = counts.hurt
        local landed = p:hurt()
        check("hurt_cancelled", landed == false and counts.hurt == before + 1)
        cancel_hurt = false
    end,
    [262] = function(p)
        p:give_item(C.ITEM_SHIELD)
        check("item_shield", p.shield == "normal")
        p:give_item(C.ITEM_MAGNET_SHIELD)
        check("item_magnet", p.shield == "magnet")
        p.shield = "none"
        check("shield_set", p.shield == "none")
        p:give_item(C.ITEM_INVINCIBILITY)
        check("item_invincible", p.invincible and p.invincible_frames > 0)
        p.invincible_frames = 0
        local rings = sa3.stage.rings
        p:give_item(C.ITEM_RINGS_10)
        check("item_rings", sa3.stage.rings == rings + 10)
        p:give_item(C.ITEM_SPEED_UP)
        check("item_speed", p.speed_up_frames > 0)
        p.speed_up_frames = 0
        check("bad_item", not pcall(p.give_item, p, 99))
    end,
    [264] = function(p)
        -- fields
        check("fields_types", type(p.rotation) == "number" and type(p.on_ground) == "boolean" and type(p.underwater) == "boolean"
            and type(p.screen_x) == "number" and type(p.spindash_charge) == "number" and type(p.sprite_anim) == "string")
        check("partner", p.partner ~= nil and p.partner.index ~= p.index and p.partner.is_partner)
        p.input_locked = true
        check("input_lock", p.input_locked and p:has_state(C.MOVESTATE_IGNORE_INPUT))
        p.input_locked = false
        check("input_unlock", not p.input_locked)
        check("unknown_field", not pcall(function() p.no_such_field = 1 end))
        local x, y = p.x, p.y
        p:teleport(x + 64, y)
        check("teleport", math.abs(p.x - (x + 64)) < 0.01 and math.abs(sa3.camera.center_x - p.x) < 2)
        p:teleport(x, y)
        -- stage
        check("stage_fields", type(sa3.stage.paused) == "boolean" and type(sa3.stage.has_boss) == "boolean"
            and sa3.stage.jump_button ~= 0 and type(sa3.stage.water_ranges()) == "table" and sa3.stage.state ~= nil)
        -- background layer crop: a rectangle in scrolled layer coordinates (x may be negative); false clears it
        local saved_bg = sa3.stage.get_bg_layer_opts(2)
        sa3.stage.set_bg_layer_opts(2, { crop = { x = -8, y = 4, width = 400, height = 288 } })
        local crop = sa3.stage.get_bg_layer_opts(2).crop
        local crop_set = crop ~= nil and crop.x == -8 and crop.y == 4 and crop.width == 400 and crop.height == 288
        sa3.stage.set_bg_layer_opts(2, { crop = false })
        local crop_cleared = sa3.stage.get_bg_layer_opts(2).crop == nil
        local crop_rejects_bad = not pcall(sa3.stage.set_bg_layer_opts, 2, { crop = { width = 8 } })
        sa3.stage.set_bg_layer_opts(2, nil)
        check("bg_layer_crop", saved_bg.crop == nil and crop_set and crop_cleared and crop_rejects_bad)
        -- save: time record round trip (restored afterwards)
        local rec = sa3.save:get_time_record(0, 0, 1)
        sa3.save:set_time_record(0, 0, 1, { time = 1234, character = C.CHARACTER_TAILS, partner = C.CHARACTER_SONIC })
        local got = sa3.save:get_time_record(0, 0, 1)
        check("time_record", got.time == 1234 and got.character == C.CHARACTER_TAILS and got.partner == C.CHARACTER_SONIC)
        sa3.save:set_time_record(0, 0, 1, rec)
        check("time_record_range", not pcall(sa3.save.get_time_record, sa3.save, 0, 0, 9))
        local name = sa3.save:get_name()
        sa3.save:set_name({ 1, 2, 3 })
        check("save_name", #sa3.save:get_name() == 3)
        sa3.save:set_name(name)
        -- camera
        sa3.camera.shake(6, 20)
        local zoom0 = sa3.camera.zoom
        local zoomWriteOk, zoomWriteErr = pcall(function() sa3.camera.zoom = 2.0 end)
        check("camera_fields", type(sa3.camera.center_x) == "number" and type(sa3.camera.shift_x) == "number"
              and type(zoom0) == "number" and not zoomWriteOk
              and tostring(zoomWriteErr):find("zoom", 1, true) ~= nil
              and sa3.camera.zoom == zoom0)
        -- diagnostics
        sa3.console.info("api test info line")
        sa3.console.warn("api test warning")
        local stats = sa3.mods.stats("apitest.main")
        check("stats", stats ~= nil and stats.calls > 0 and stats.errors == 0)
    end,
    [270] = function(p)
        -- animation override: the sprite shows another animation, the player's own state is untouched
        local shown, state = p.sprite_anim, p.anim
        R.anim_target = (shown == "sonic.look_up") and "sonic.look_down" or "sonic.look_up"
        p:set_animation(R.anim_target, 0, 6)
        check("anim_override_set", p.animation_override == R.anim_target and p.anim == state)
        check("anim_bad_id", not pcall(p.set_animation, p, "no.such"))
        check("anim_bad_variant", not pcall(p.set_animation, p, R.anim_target, 5000))
        local info = sa3.sprites.info(R.anim_target)
        check("sprite_info_game", info ~= nil and info.variants >= 1 and sa3.sprites.info("no.such") == nil)
        check("state_name", type(p.state) == "string")
        local states = sa3.moves()
        check("state_list", #states >= 150 and states[1].symbol ~= nil and states[1].name ~= nil)
        local named, unique, seen = true, true, {}
        for _, st in ipairs(states) do
            if st.name == st.symbol or st.about == "" or not st.name:match("^[a-z][a-z0-9_]+$") then named = false end
            if seen[st.name] then unique = false end
            seen[st.name] = true
        end
        check("state_all_named", named)
        check("state_names_unique", unique)
        check("state_unknown", not pcall(p.set_state, p, "nope"))
        -- Vs. records
        local s = sa3.save
        local old = s:get_vs_record(3)
        s:set_vs_record(3, { player_id = 77, name = { 1, 2, 3 }, wins = 3, losses = 2, draws = 1 })
        local g = s:get_vs_record(3)
        check("vs_record", g ~= nil and g.player_id == 77 and g.wins == 3 and g.losses == 2 and g.draws == 1
                  and #g.name == 3 and g.name[2] == 2)
        s:set_vs_record(3, { wins = 9 })
        g = s:get_vs_record(3)
        check("vs_record_partial", g.wins == 9 and g.losses == 2 and g.player_id == 77)
        s:set_vs_record(3, nil)
        check("vs_record_clear", s:get_vs_record(3) == nil)
        s:set_vs_record(3, old)
        check("vs_record_restore", (s:get_vs_record(3) == nil) == (old == nil))
        check("vs_record_range", not pcall(s.get_vs_record, s, 11))
        local l, t, r, b = p:box("hurtbox")
        local c = p.collision
        check("box", l ~= nil and l < r and t < b and l <= p.x and r >= p.x and p:box(0) == l
                  and not pcall(p.box, p, "nosuch") and not pcall(p.hitbox, p, 1))
        check("collision", c ~= nil and c.width == 12 and c.height == 28 and c.shape == "standing"
                  and (c.from == "move" or c.from == "pose") and not pcall(function() p.collision = {} end)
                  and not pcall(function() return p.sprite_offset_x end))
        local inForce = p:set_collision("curled")
        local curled = p.collision
        p:set_collision("standing")
        check("set_collision", type(inForce) == "boolean" and curled.shape == "curled" and curled.width == 12 and curled.height == 18
                  and p.collision.height == 28 and not pcall(p.set_collision, p, "nosuch"))
    end,
    [160] = function(p)
        R.cam_x0 = sa3.camera.x
        check("cam_default_target", sa3.camera.target == "player")
        sa3.camera.set_target(p.x + 400, p.y) -- far enough that the view has to scroll
        check("cam_target_point", sa3.camera.target == "point")
    end,
    [205] = function(p)
        R.cam_x1 = sa3.camera.x
        check("cam_target_moved", sa3.camera.x >= R.cam_x0 + 100)
        sa3.camera.follow(p)
        check("cam_follow", type(sa3.camera.target) ~= "string" and sa3.camera.target.index == p.index)
        sa3.camera.lock_x = true
        check("cam_lock", sa3.camera.lock_x == true and sa3.camera.lock_y == false)
    end,
    [235] = function(p)
        check("cam_locked_stays", sa3.camera.x == R.cam_x1)
        sa3.camera.lock_x = false
        sa3.camera.clear_target()
        sa3.camera.snap()
        check("cam_snap_back", sa3.camera.target == "player" and sa3.camera.x <= R.cam_x1 - 100)
    end,
    [250] = function(p)
        p:set_state("shared.ground")
        check("set_state", p.state == "shared.ground")
    end,
    [272] = function(p)
        check("anim_override_shown", p.sprite_anim == R.anim_target)
    end,
    [282] = function(p)
        check("anim_override_expired", p.animation_override == nil and p.sprite_anim ~= R.anim_target)
        p:set_animation(R.anim_target)
    end,
    [284] = function(p)
        check("anim_override_held", p.sprite_anim == R.anim_target)
        p:clear_animation()
    end,
    [286] = function(p)
        check("anim_override_cleared", p.sprite_anim ~= R.anim_target)
    end,
    [330] = function(p)
        check("capture", sa3.input.capture(true) == true and sa3.input.is_captured())
    end,
    [350] = function(p)
        sa3.input.capture(false)
        check("capture_released", not sa3.input.is_captured())
    end,
    [360] = function(p)
        sa3.input.inject(C.BUTTON_L, 4)
    end,
    [390] = function(p)
        R.killed = p:kill()
    end,
    [392] = function(p)
        check("dead_flag", p.dead)
    end,
    [960] = function(p)
        p:set_state("PlayerState_GoalVictoryPose") -- by engine symbol: the end-of-act state; the harness lets its countdown run out
        check("set_state_symbol", p.state == "stage_clear_pose_wait")
    end,
}

sa3.on("stage_load", function(level)
    if F < 0 then
        F = 0
    end
end)

sa3.on("frame_update", function()
    if F < 0 then
        return
    end
    F = F + 1
    local p = sa3.player()
    if steps[F] then
        steps[F](p)
    end
    -- the harness holds A on frames 300..310 and B on 335..345
    if F >= 295 and F <= 315 then
        if sa3.input.held(C.BUTTON_A) then input_seen.a_held = true end
        if sa3.input.action_pressed("jump") then input_seen.jump_pressed = true end
    end
    if F >= 331 and F <= 349 and sa3.input.held(C.BUTTON_B) and sa3.input.is_captured() then
        input_seen.raw_while_captured = true
        if sa3.input.repeated(C.BUTTON_B) then
            input_seen.repeated = input_seen.repeated + 1
        end
    end
    if F > 264 and F <= 284 and (sa3.camera.shake_x ~= 0 or sa3.camera.shake_y ~= 0) then
        shake_seen = true
    end
    if F == 700 then
        check("state_change", counts.state_change >= 1)
        -- the names must match what the player really did: hurt at 100, a jump at 300, killed at 390
        check("state_seen_hurt", states_seen["shared.hurt_knockback"] == true)
        check("state_seen_jump", states_seen["shared.jump"] == true)
        check("state_seen_death", states_seen["shared.death_update"] == true) -- kill() runs the death entry directly
        check("state_seen_ground", states_seen["shared.ground"] == true or states_seen["shared.stand_idle"] == true)
        check("every", every_runs == 4)
        check("task", table.concat(task_log, ",") == "a0,b6,c7")
        check("timer_cancel", R.cancelled_timer_ran == nil)
        check("input_held", input_seen.a_held)
        check("input_action", input_seen.jump_pressed and sa3.input.action("jump") == sa3.stage.jump_button)
        check("input_capture_raw", input_seen.raw_while_captured)
        check("input_repeat", input_seen.repeated >= 1)
        check("camera_shake", shake_seen)
        check("unknown_action", not pcall(sa3.input.action, "fly"))
        R.lives_start, R.lives_end = start_lives, sa3.stage.lives
    end
    if F == 990 then
        finish()
    end
end)
