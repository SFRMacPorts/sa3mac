-- All Chao mod (Lua-authoritative unified sa3.save API).
-- Unlocks all Chao across all 7 vanilla zones and any custom worlds declaring Chao.

local VANILLA_WORLDS = {
    "route_99",
    "sunset_hill",
    "ocean_base",
    "toy_kingdom",
    "twinkle_snow",
    "cyber_track",
    "chaos_angel",
}

local function make_full_chao_set(count)
    local set = {}
    for c = 0, count - 1 do
        set[c] = true
    end
    return set
end

local function grant_all_chao(target)
    local chao_all = (sa3.constants and sa3.constants.CHAO_ALL) or 0x3FF
    local changed = false
    local seen = {}

    for z = 1, #VANILLA_WORLDS do
        local wid = VANILLA_WORLDS[z]
        seen[wid] = true
        if target:get_chao(z - 1) ~= chao_all then
            target:set_collectible("chao", wid, chao_all)
            changed = true
        end
    end

    if sa3.worlds and sa3.worlds.list and sa3.worlds.get then
        local ok, worlds = pcall(sa3.worlds.list)
        if ok and type(worlds) == "table" then
            for i = 1, #worlds do
                local wid = worlds[i]
                if type(wid) == "string" and wid ~= "" and not seen[wid] then
                    local wok, wdef = pcall(sa3.worlds.get, wid)
                    if wok and type(wdef) == "table" and type(wdef.collectibles) == "table" then
                        local chao_n = math.floor(tonumber(wdef.collectibles.chao) or 0)
                        if chao_n > 0 and target:get_chao_count(wid) < chao_n then
                            target:set_collectible("chao", wid, make_full_chao_set(chao_n))
                            changed = true
                        end
                    end
                end
            end
        end
    end

    if changed then
        target:set_flag("all_chao_unlocked", true)
    end
    return changed
end

local function apply_all_chao_new_game(save)
    local target = save or sa3.save
    if not target then
        return
    end
    grant_all_chao(target)
    target:set_flag("all_chao_unlocked", true)
end

local function apply_all_chao_boot_save(save)
    local target = save or sa3.save
    if not target then
        return false
    end
    return grant_all_chao(target)
end

sa3.on("boot_save", apply_all_chao_boot_save)
sa3.on("new_game", apply_all_chao_new_game)
