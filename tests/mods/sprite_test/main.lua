-- Check SPRITEFILES: replaces game sprite files by path and reads what is in force back.
-- sprites/sonic/idle/1.png: one pose (a 16x16 box in colour 14; only that pose changes).
-- sprites/sonic/look_up.lua: one animation (its pose 2.png, looped).
-- Broken files the game refuses, keeping its own: sprites/sonic/look_down.lua (a step the format
-- does not have), sprites/sonic/tag_action_hold.lua (goes on with an animation that does not exist),
-- sprites/sonic/spin_dash/1.png (not a PNG) and colors/sonic/atk_air.pal (too few colours).

local done = false
sa3.on("frame_update", function()
    if done then
        return
    end
    done = true
    local p = sa3.assets.get("sprites/sonic/idle/1.png")
    sa3.storage.set("pose_kind", p.kind)
    sa3.storage.set("pose_mod", p.mod or "game")
    sa3.storage.set("pose_width", p.width)
    sa3.storage.set("pose_pixels", #p.pixels)
    sa3.storage.set("pose_pixel_1", string.byte(p.pixels, 1))
    sa3.storage.set("pose_list", p.list or "none")
    local a = sa3.assets.get("sprites/sonic/look_up") -- the path without its extension also names it
    sa3.storage.set("anim_kind", a.kind)
    sa3.storage.set("anim_mod", a.mod or "game")
    sa3.storage.set("anim_name", a.id)
    sa3.storage.set("anim_variants", #a.variants)
    sa3.storage.set("anim_first_op", a.variants[1][1].op)
    sa3.storage.set("anim_first_time", a.variants[1][1].time)
    sa3.storage.set("anim_second_op", a.variants[1][2].op)
    sa3.storage.set("anim_frame_width", a.frames[1].width)
    sa3.storage.set("anim_colors", a.colors or "none")
    sa3.storage.set("down_mod", sa3.assets.get("sprites/sonic/look_down.lua").mod or "game")
    local c = sa3.assets.get("colors/sonic/normal.pal")
    sa3.storage.set("colors_kind", c.kind)
    sa3.storage.set("colors_15", c.colors[16])
    sa3.storage.set("list_sonic", #sa3.assets.list("sprites/sonic/"))
    sa3.storage.set("list_all", #sa3.assets.list())
    local ok, err = pcall(sa3.assets.replace, "sprites/sonic/idle.lua", "sprites/sonic/look_up.lua")
    sa3.storage.set("late_override_ok", ok)
    sa3.storage.set("late_override_err", tostring(err))
    sa3.storage.save()
end)
