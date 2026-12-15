-- 100% Save mod (Lua-authoritative unified sa3.save API).
-- Unlocks all characters, worlds, stages, medals, Chao, Special Keys, and Chaos Emeralds.

local function apply_complete_save(save)
    local target = save or sa3.save
    if not target then
        return false
    end
    target:complete(true)
    target:set_flag("complete_100", true)
    return true
end

sa3.on("boot_save", apply_complete_save)
sa3.on("new_game", apply_complete_save)
