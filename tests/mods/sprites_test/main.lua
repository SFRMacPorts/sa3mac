-- Step 3A' comprehensive sprite runtime fixture.

local ROM_ANIM_RING = 1333 -- ANIM_RING from include/constants/animations.h
local SE_JUMP = 116        -- SE_JUMP from include/constants/songs.h

local results = {
    bad_rgba_4bpp_err = false,
    bad_idx8_4bpp_err = false,
    info_4bpp_ok = false,
    info_8bpp_ok = false,
    info_recolor_ok = false,
    replace_per_frame_ok = false,
    restore_ok = false,
    replace_wholesale_ok = false,
    spawn_ok = false,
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

local initialized = false
local anim4, animAcmd, anim8, animRecolor, animRep
local inst8, instRecolor, instAffine, instRomRep, instAcmd
local acmdStartX, acmdStartY = 44, 152

local function flush_results()
    sa3.storage.set("results", results)
    sa3.storage.save()
end

local function setup_sprites()
    if initialized then
        return
    end
    initialized = true

    -- 1. Strict 4bpp rejection checks (RGBA > 16 colors, indexed 8bpp > 15 indices)
    local okRgba, errRgba = pcall(sa3.sprites.load, {
        sheet = "sheet_bad_4bpp_rgba.png",
        bpp = 4,
        frames = { { x = 0, y = 0, w = 32, h = 32 } },
    })
    results.bad_rgba_4bpp_err = (not okRgba) and (type(errRgba) == "string") and (#errRgba > 0)

    local okIdx8, errIdx8 = pcall(sa3.sprites.load, {
        sheet = "sheet_8bpp.png",
        bpp = 4,
        frames = { { x = 0, y = 0, w = 32, h = 32 } },
    })
    results.bad_idx8_4bpp_err = (not okIdx8) and (type(errIdx8) == "string") and (#errIdx8 > 0)

    -- 2. Base 4bpp two-frame looping anim (single 32x32 part -> clean affine TransformSprite support)
    anim4 = sa3.sprites.load({
        sheet = "sheet_4bpp.png",
        bpp = 4,
        frames = {
            { x = 0,  y = 0, w = 32, h = 32, origin = { 16, 16 }, duration = 12 },
            { x = 32, y = 0, w = 32, h = 32, origin = { 16, 16 }, duration = 12 },
        },
        variants = {
            { frames = { { frame = 0, duration = 12 }, { frame = 1, duration = 12 } }, loop_frame = 0 },
        },
    })
    local i4 = sa3.sprites.info(anim4)
    results.info_4bpp_ok = i4 ~= nil and i4.bpp == 4 and i4.frames == 2 and i4.variants == 1
        and i4.custom == true and i4.replaced == false and i4.palettes == 1

    -- 3. ACmd anim testing hitboxes (1, 2, 16), sound, priority, oam_order, translate, and next_anim
    animAcmd = sa3.sprites.load({
        sheet = "sheet_4bpp.png",
        bpp = 4,
        frames = {
            {
                x = 0, y = 0, w = 32, h = 32, origin = { 16, 16 },
                hitbox = { left = -10, top = -12, right = 10, bottom = 12 },
                attackbox = { left = 4, top = -8, right = 18, bottom = 8 },
                hitboxes = { ["15"] = { left = -3, top = -3, right = 3, bottom = 3 } },
                sound = SE_JUMP,
                priority = 1,
                oam_order = 5,
                translate = { 4, 2 },
            },
            {
                x = 32, y = 0, w = 32, h = 32, origin = { 16, 16 },
                hitbox = { left = -10, top = -12, right = 10, bottom = 12 },
            },
        },
        variants = {
            {
                frames = {
                    { frame = 0, duration = 10 },
                    { frame = 1, duration = 10 },
                },
                loop_frame = -1,
                next_anim = anim4,
            },
        },
    })

    -- 4. 8bpp (> 32 distinct colors) sprite
    anim8 = sa3.sprites.load({
        sheet = "sheet_8bpp.png",
        bpp = 8,
        frames = {
            { x = 0, y = 0, w = 32, h = 32, origin = { 16, 16 }, duration = 60 },
        },
    })
    local i8 = sa3.sprites.info(anim8)
    results.info_8bpp_ok = i8 ~= nil and i8.bpp == 8 and i8.frames == 1 and i8.custom == true

    -- 5. Palette-only recolor
    animRecolor = sa3.sprites.recolor(anim4, "recolor.pal")
    local ir = sa3.sprites.info(animRecolor)
    results.info_recolor_ok = ir ~= nil and ir.bpp == 4 and ir.frames == 2 and ir.custom == true and animRecolor ~= anim4

    -- 6. ROM animation replacement (per-frame replace + restore, then wholesale replace)
    animRep = sa3.sprites.load({
        sheet = "replace_16x16.png",
        bpp = 4,
        frames = {
            { x = 0, y = 0, w = 16, h = 16, origin = { 8, 8 }, duration = 12 },
        },
    })
    sa3.sprites.replace(ROM_ANIM_RING, {
        sheet = "replace_16x16.png",
        bpp = 4,
        replace_frames = {
            ["0"] = { x = 0, y = 0, w = 16, h = 16, origin = { 8, 8 } },
        },
    })
    local iRepFrame = sa3.sprites.info(ROM_ANIM_RING)
    results.replace_per_frame_ok = iRepFrame ~= nil and iRepFrame.replaced == true

    local restored = sa3.sprites.restore(ROM_ANIM_RING)
    local iRestored = sa3.sprites.info(ROM_ANIM_RING)
    results.restore_ok = restored == true and iRestored ~= nil and iRestored.replaced == false

    sa3.sprites.replace(ROM_ANIM_RING, animRep)
    local iRepWhole = sa3.sprites.info(ROM_ANIM_RING)
    results.replace_wholesale_ok = iRepWhole ~= nil and iRepWhole.replaced == true

    -- 7. Spawn sprite instances
    inst8 = sa3.sprites.spawn({ anim = anim8, x = 44, y = 48, world_space = false, speed = 0 })
    instRecolor = sa3.sprites.spawn({ anim = animRecolor, x = 96, y = 48, world_space = false, speed = 0 })
    instAffine = sa3.sprites.spawn({
        anim = anim4, x = 156, y = 52, world_space = false, speed = 0,
        rotation = 45, scale_x = 1.5, scale_y = 1.5, flip_h = true,
    })
    instRomRep = sa3.sprites.spawn({ anim = ROM_ANIM_RING, x = 204, y = 48, world_space = false, speed = 1.0 })
    instAcmd = sa3.sprites.spawn({ anim = animAcmd, x = acmdStartX, y = acmdStartY, world_space = false, speed = 1.0 })

    results.spawn_ok = inst8.valid and instRecolor.valid and instAffine.valid and instRomRep.valid and instAcmd.valid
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
        local curAnim = instAcmd.anim
        if curAnim == animAcmd then
            local l1, t1, r1, b1 = instAcmd:hitbox(1)
            local l2, t2, r2, b2 = instAcmd:hitbox(2)
            local l16, t16, r16, b16 = instAcmd:hitbox(16)
            if l2 ~= nil and l16 ~= nil then
                if l1 == -10 and t1 == -12 and r1 == 10 and b1 == 12
                   and l2 == 4 and t2 == -8 and r2 == 18 and b2 == 8
                   and l16 == -3 and t16 == -3 and r16 == 3 and b16 == 3 then
                    results.acmd_frame0_hb_ok = true
                end
                if instAcmd.priority == 1 and instAcmd.oam_order == 5 then
                    results.acmd_frame0_attrs_ok = true
                end
                if math.floor(instAcmd.x + 0.5) == acmdStartX + 4 and math.floor(instAcmd.y + 0.5) == acmdStartY + 2 then
                    results.acmd_frame0_translate_ok = true
                end
            elseif l1 == -10 and l2 == nil and l16 == nil then
                results.acmd_frame1_clear_ok = true
            end
        elseif curAnim == anim4 then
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
    -- Render 8bpp, recolored, and replaced-ROM sprites directly via hud:draw_sprite
    hud:draw_sprite(anim8, 0, 44, 112)
    hud:draw_sprite(animRecolor, 0, 96, 112)
    hud:draw_sprite(ROM_ANIM_RING, 0, 148, 112)
    results.hud_drawn = true
    flush_results()
end)
