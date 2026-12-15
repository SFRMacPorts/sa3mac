-- Standalone test mod: registers an arbitrary pure-Lua special stage ("custom_demo")
-- on sa3.special_stage and binds Zone 1's special stage entry to it.

if sa3 and sa3.special_stage then
    -- If kDefinitionDirs did not auto-load special_stages/custom_demo.lua yet, register it explicitly.
    if not sa3.special_stage.get or sa3.special_stage.get("custom_demo") == nil then
        local def = require("special_stages.custom_demo")
        if type(def) == "table" and sa3.special_stage.add then
            sa3.special_stage.add("custom_demo", def)
        end
    end

    -- Bind Zone 1 (Route 99) special stage entry to our arbitrary Lua stage.
    if sa3.worlds and sa3.worlds.get and sa3.worlds.overwrite and sa3.worlds.get("zone_1") ~= nil then
        sa3.worlds.overwrite("zone_1", {
            special_stage = "custom_demo",
        })
    end

    if sa3.storage and sa3.storage.set then
        sa3.storage.set("custom_demo_registered", sa3.special_stage.get and sa3.special_stage.get("custom_demo") ~= nil or false)
        if sa3.storage.save then
            sa3.storage.save()
        end
    end
end
