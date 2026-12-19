-- Check PALFILES: replaces game palette files by path and reads the colours in force back.
-- colors/sonic/normal.pal is the new definition of Sonic's colour list (it is in force as soon as this
-- folder's definition files are read, before this script runs); stage_ui_singlepak_palettes/char_2.pal
-- has too few colours (reported, the game's are kept); this script puts opening.pal at the path of
-- kNewGameOpeningResultPaletteSlot0 (a palette file of the game's, read once every folder has loaded).

sa3.assets.replace("data_1_4/kNewGameOpeningResultPaletteSlot0.pal", "opening.pal")

local atLoad = sa3.assets.get("colors/sonic/normal.pal")
sa3.storage.set("load_mod", atLoad.mod or "game")

local done = false
sa3.on("frame_update", function()
    if done then
        return
    end
    done = true
    local p = sa3.assets.get("colors/sonic/normal") -- the path without its extension also names it
    sa3.storage.set("sonic_kind", p.kind)
    sa3.storage.set("sonic_path", p.path)
    sa3.storage.set("sonic_color1", p.colors[2])
    sa3.storage.set("sonic_count", #p.colors)
    sa3.storage.set("sonic_mod", p.mod or "game")
    sa3.storage.set("sonic_list", sa3.colors.get("sonic.normal")[1])
    local o = sa3.assets.get("data_1_4/kNewGameOpeningResultPaletteSlot0") -- the path without its extension also names it
    sa3.storage.set("opening_color0", o.colors[1])
    sa3.storage.set("opening_count", #o.colors)
    sa3.storage.set("opening_mod", o.mod or "game")
    local c = sa3.assets.get("stage_ui_singlepak_palettes/char_2.pal")
    sa3.storage.set("char2_mod", c.mod or "game")
    sa3.storage.set("list_sonic", #sa3.assets.list("colors/sonic/"))
    sa3.storage.set("list_all", #sa3.assets.list())
    local l = sa3.assets.list("data_1_4/")
    sa3.storage.set("list_first", l[1] or "")
    sa3.storage.set("missing_is_nil", sa3.assets.get("colors/sonic/nothing.pal") == nil)
    local ok, err = pcall(sa3.assets.replace, "colors/sonic/atk_air.pal", "opening.pal")
    sa3.storage.set("late_override_ok", ok)
    sa3.storage.set("late_override_err", tostring(err))
    sa3.storage.save()
end)
