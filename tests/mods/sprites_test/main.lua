-- Check SPRITES: the animation, colour list and look verbs (docs/MODDING_LUA.md chapters 1, 10 and 12)
-- on the folder's own pictures, and the sprite functions while the game runs: poses from files, a sheet
-- cut on a grid, a full-colour picture, steps, a recoloured copy, colour lists, looks, replacing the
-- game's animations and poses, and sprites on the screen.
--
-- The definitions are made here, while content loads; the sprites appear when a stage loads.
-- Pictures are at sprites/<the animation's id as a path>/ (sprites/spritestest/blink/1.png), or in
-- the folder of the animation that `pictures` names.

local results = {
    full_list_err = false,
    bad_rect_err = false,
    missing_err = false,
    info_poses_ok = false,
    find_ok = false,
    info_sheet_ok = false,
    info_rich_ok = false,
    info_full_ok = false,
    info_recolor_ok = false,
    recolor_full_err = false,
    colors_api_ok = false,
    colors_write_ok = false,
    colors_replace_err = false,
    look_ok = false,
    look_err = false,
    replace_desc_ok = false,
    replace_anim_ok = false,
    replace_pose_ok = false,
    spawn_ok = false,
    instance_fields_ok = false,
    map_called = false,
    acmd_frame0_hb_ok = false,
    acmd_frame0_attrs_ok = false,
    acmd_frame0_translate_ok = false,
    acmd_frame1_clear_ok = false,
    acmd_next_anim_ok = false,
    act2_persisted_ok = false,
    hud_drawn = false,
    act2_seen = false,
    tick_count = 0,
}

local function flush_results()
    sa3.storage.set("results", results)
    sa3.storage.save()
end

local function fails_with(text, fn, ...)
    local ok, err = pcall(fn, ...)
    return (not ok) and tostring(err):find(text, 1, true) ~= nil
end

local A = sa3.animations

-- 1. What is refused, with its reason
results.full_list_err = fails_with("full-colour picture", A.add, "spritestest.full_listed",
    { pictures = "spritestest.full", frames = { { picture = "full.png" } }, colors = "spritestest.recolor" })
results.bad_rect_err = fails_with("not inside the sheet", A.add, "spritestest.bad_rect",
    { pictures = "spritestest.sheet", sheet = "sheet.png", frames = { { x = 0, y = 0, w = 4000, h = 8 } } })
results.missing_err = fails_with("no such file", A.add, "spritestest.missing", { frames = { { picture = "nothing.png" } } })

-- 2. Poses from files (sprites/spritestest/blink/1.png and 2.png)
A.add("spritestest.blink", {
    origin = { 16, 16 },
    frames = { { picture = "1.png", time = 12 }, { picture = "2.png", time = 12 } },
})
local i = sa3.sprites.info("spritestest.blink")
results.info_poses_ok = i ~= nil and i.frames == 2 and i.variants == 1 and i.colors == nil and i.full_color == false
    and i.id == "spritestest.blink" and A.info("spritestest.blink").added_by == "spritetest.main"
results.find_ok = sa3.sprites.find("spritestest.blink") == "spritestest.blink" and sa3.sprites.find("sonic.idle") == "sonic.idle"
    and sa3.sprites.find("no.such") == nil

-- 3. A sheet cut on a grid: every cell with something in it
A.add("spritestest.sheet", { sheet = "sheet.png", grid = { w = 32, h = 32, anchor_x = 16, anchor_y = 16 }, time = 10 })
results.info_sheet_ok = sa3.sprites.info("spritestest.sheet").frames == 2

-- 4. Every step: sound, priority, order, move, boxes, and going on with another animation
A.add("spritestest.acmd", {
    pictures = "spritestest.blink",
    origin = { 16, 16 },
    variants = { {
        { sound = "se.jump" },
        { priority = 1 },
        { order = 5 },
        { move = { 4, 2 } },
        { show = "1.png", time = 10, hurtbox = { -10, -12, 10, 12 }, attack = { 4, -8, 18, 8 },
          hitboxes = { ["15"] = { -3, -3, 3, 3 } } },
        { show = "2.png", time = 10, hurtbox = { -10, -12, 10, 12 }, attack = "none", hitboxes = { ["15"] = "none" } },
        { ["goto"] = "spritestest.blink", variant = 0 },
    } },
})

-- 5. Many colours, and full colour
A.add("spritestest.rich", { frames = { { picture = "rich.png", origin = { 16, 16 }, time = 60 } } })
results.info_rich_ok = sa3.sprites.info("spritestest.rich").frames == 1 and sa3.sprites.info("spritestest.rich").full_color == false
A.add("spritestest.full", { frames = { { picture = "full.png", origin = { 16, 16 } } } })
results.info_full_ok = sa3.sprites.info("spritestest.full").full_color == true

-- 6. A recoloured copy: get the definition, change its colours, add it under a new id (its pictures
--    stay the original's: get names them)
local copy = A.get("spritestest.blink")
copy.colors = "spritestest.recolor" -- colors/spritestest/recolor.pal, a definition file of this folder
A.add("spritestest.blink_red", copy)
local r = sa3.sprites.info("spritestest.blink_red")
results.info_recolor_ok = r ~= nil and r.frames == 2 and r.colors == "spritestest.recolor" and copy.pictures == "spritestest.blink"
local fullCopy = A.get("spritestest.full")
fullCopy.colors = "spritestest.recolor"
results.recolor_full_err = fails_with("full-colour", A.add, "spritestest.full_red", fullCopy)

-- 7. Colour lists: colours by number, [0] the clear one
sa3.colors.add("spritestest.red", { [0] = "#000000", "#f80000", "#00f800", "#ffffff" })
local red = sa3.colors.get("spritestest.red")
local listed = false
for _, id in ipairs(sa3.colors.list()) do
    listed = listed or id == "spritestest.red"
end
results.colors_api_ok = red[0] == "#000000" and red[1] == "#f80000" and red[3] == "#ffffff" and sa3.colors.get("no.such") == nil
    and listed and sa3.colors.get("sonic.normal") ~= nil
results.colors_replace_err = fails_with("there is no colour list 'no.such'", sa3.colors.replace, "no.such", { [0] = "#000000" })

-- 8. Looks
sa3.looks.add("spritestest.blue", { tint = { "#0000ff", 0.5 } })
results.look_ok = sa3.looks.info("spritestest.blue") ~= nil and sa3.looks.info("spritestest.blue").added_by == "spritetest.main"
results.look_err = fails_with("sparkle", sa3.looks.add, "spritestest.sparkle", { sparkle = 1 })
sa3.looks.add("spritestest.swap", {
    map = function(c)
        results.map_called = true
        if c == "#f80000" then
            return "#00ff00"
        end
        return c
    end,
})

-- 9. The game's animations and poses: ring replaced by a definition, then by a copy of another animation;
--    one of Sonic's poses replaced by the file at its path (sprites/sonic/look_up/1.png)
A.add("spritestest.ring_like", { frames = { { picture = "replace_16x16.png", origin = { 8, 8 }, time = 12 } } })
A.replace("ring", { pictures = "spritestest.ring_like", frames = { { picture = "replace_16x16.png", origin = { 8, 8 } } } })
results.replace_desc_ok = A.info("ring").replaced_by == "spritetest.main" and sa3.sprites.info("ring").frames == 1
A.replace("ring", { same_as = "spritestest.ring_like" })
results.replace_anim_ok = A.get("ring").same_as == "spritestest.ring_like"

-- 10. Sprites on the screen, once a stage loads
local initialized = false
local inst8, instRecolor, instAffine, instRing, instAcmd, instLook, instMap
local acmdStartX, acmdStartY = 44, 152

local function setup_sprites()
    if initialized then
        return
    end
    initialized = true
    local pose = sa3.assets.get("sprites/sonic/look_up/1.png")
    results.replace_pose_ok = pose.width == 16 and pose.mod == "spritetest.main"
    -- a live colour list: one colour changes while the game runs
    sa3.colors.set("spritestest.red", { [2] = "#fefefe" })
    results.colors_write_ok = sa3.colors.get("spritestest.red")[2] == "#fefefe"

    inst8 = sa3.sprites.spawn({ anim = "spritestest.rich", x = 44, y = 48, world_space = false, speed = 0 })
    instRecolor = sa3.sprites.spawn({ anim = "spritestest.blink_red", x = 96, y = 48, world_space = false, speed = 0 })
    instAffine = sa3.sprites.spawn({
        anim = "spritestest.blink", x = 156, y = 52, world_space = false, speed = 0,
        rotation = 45, scale = 1.5, flip_h = true,
    })
    instRing = sa3.sprites.spawn({ anim = "ring", x = 204, y = 48, world_space = false, speed = 1.0 })
    instAcmd = sa3.sprites.spawn({ anim = "spritestest.acmd", x = acmdStartX, y = acmdStartY, world_space = false, speed = 1.0 })
    instLook = sa3.sprites.spawn({ anim = "spritestest.blink", x = 120, y = 140, world_space = false, speed = 0,
        look = "spritestest.blue" })
    instMap = sa3.sprites.spawn({ anim = "spritestest.blink", x = 200, y = 140, world_space = false, speed = 0,
        look = "spritestest.swap" })
    results.spawn_ok = inst8.valid and instRecolor.valid and instAffine.valid and instRing.valid and instAcmd.valid
        and instLook.valid and instMap.valid

    instLook.colors = "spritestest.red"
    instLook.underwater = { darken = 0.5 }
    results.instance_fields_ok = instLook.look == "spritestest.blue" and instLook.colors == "spritestest.red"
        and instLook.underwater ~= nil and instAffine.scale_x == 1.5 and instAffine.anim == "spritestest.blink"
    instLook.colors = nil
    flush_results()
end

sa3.on("stage_load", function()
    setup_sprites()
end)

sa3.on("frame_update", function()
    if not initialized then
        return
    end
    results.tick_count = results.tick_count + 1

    if instAcmd and instAcmd.valid then
        if instAcmd.anim == "spritestest.acmd" then
            -- s:box gives world (here screen) pixels: around the sprite's position
            local x, y = instAcmd.x, instAcmd.y
            local function rel(l, t, r, b)
                if l == nil then
                    return nil
                end
                return l - x, t - y, r - x, b - y
            end
            local l1, t1, r1, b1 = rel(instAcmd:box("hurtbox"))
            local l2, t2, r2, b2 = rel(instAcmd:box("attack"))
            local l16, t16, r16, b16 = rel(instAcmd:box(15))
            results.acmd_box_numbers_ok = results.acmd_box_numbers_ok ~= false and (instAcmd:box(0) == instAcmd:box("hurtbox"))
                and (instAcmd:box(1) == instAcmd:box("attack"))
            results.acmd_hitbox_removed = not pcall(instAcmd.hitbox, instAcmd, 1)
            if l2 ~= nil and l16 ~= nil then
                if l1 == -10 and t1 == -12 and r1 == 10 and b1 == 12
                   and l2 == 4 and t2 == -8 and r2 == 18 and b2 == 8
                   and l16 == -3 and t16 == -3 and r16 == 3 and b16 == 3 then
                    results.acmd_frame0_hb_ok = true
                end
                if instAcmd.priority == 1 and instAcmd.order == 5 then
                    results.acmd_frame0_attrs_ok = true
                end
                if math.floor(instAcmd.x + 0.5) == acmdStartX + 4 and math.floor(instAcmd.y + 0.5) == acmdStartY + 2 then
                    results.acmd_frame0_translate_ok = true
                end
            elseif l1 == -10 and l2 == nil and l16 == nil then
                results.acmd_frame1_clear_ok = true
            end
        elseif instAcmd.anim == "spritestest.blink" then
            results.acmd_next_anim_ok = true
        end
    end

    if sa3.stage.act == 4 then
        results.act2_seen = true
        if instAffine and instAffine.valid and instAffine.visible then
            results.act2_persisted_ok = true
        end
    end

    flush_results()
end)

sa3.on("hud_render", function(hud)
    if not initialized then
        return
    end
    -- the same pictures drawn on the HUD
    hud:draw_sprite("spritestest.rich", 0, 44, 112)
    hud:draw_sprite("spritestest.blink_red", 0, 96, 112)
    hud:draw_sprite("ring", 0, 148, 112)
    results.hud_drawn = true
    flush_results()
end)
