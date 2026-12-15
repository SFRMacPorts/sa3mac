-- Shared localization helpers for Lua screens, characters, and mods (Phase 6D / Multi-language).
-- Backwards-compatible with plain strings, single sprite refs, and vanilla 6-language saves.

local M = {}

local VANILLA_LANG_CODES = {
    [0] = "jp",
    [1] = "en",
    [2] = "de",
    [3] = "fr",
    [4] = "es",
    [5] = "it",
}

function M.current_lang()
    if sa3 and sa3.languages and sa3.languages.current then
        local code = sa3.languages.current()
        if type(code) == "string" and code ~= "" then
            return code
        end
    end
    if sa3 and sa3.save then
        if sa3.save.get_language_id then
            local code = sa3.save.get_language_id()
            if type(code) == "string" and code ~= "" then
                return code
            end
        end
        if type(sa3.save.language_id) == "string" and sa3.save.language_id ~= "" then
            return sa3.save.language_id
        end
        if type(sa3.save.language) == "number" then
            return VANILLA_LANG_CODES[sa3.save.language] or "en"
        end
    end
    return "en"
end

local function fallback_for(lang)
    if type(lang) ~= "string" or lang == "" then
        return "en"
    end
    if sa3 and sa3.languages then
        if sa3.languages.fallback_code then
            local ok, fb = pcall(sa3.languages.fallback_code, lang)
            if ok and type(fb) == "string" and fb ~= "" then
                return fb
            end
        end
        if sa3.languages.get then
            local ok, def = pcall(sa3.languages.get, lang)
            if ok and type(def) == "table" and type(def.fallback) == "string" and def.fallback ~= "" then
                return def.fallback
            end
        end
    end
    return "en"
end

local function sorted_first_entry(tbl, accept_fn)
    local best_k = nil
    local best_v = nil
    for k, v in pairs(tbl) do
        if type(k) == "string" and accept_fn(v) then
            if best_k == nil or k < best_k then
                best_k = k
                best_v = v
            end
        end
    end
    return best_v
end

function M.resolve_text(val, lang)
    if type(val) == "string" then
        return val
    end
    if type(val) ~= "table" then
        return nil
    end
    local target = (type(lang) == "string" and lang ~= "") and lang or M.current_lang()
    if type(val[target]) == "string" and val[target] ~= "" then
        return val[target]
    end
    local fb = fallback_for(target)
    if type(fb) == "string" and fb ~= target and type(val[fb]) == "string" and val[fb] ~= "" then
        return val[fb]
    end
    if target ~= "en" and type(val.en) == "string" and val.en ~= "" then
        return val.en
    end
    return sorted_first_entry(val, function(v)
        return type(v) == "string" and v ~= ""
    end)
end

local function is_valid_sprite_ref(v)
    if type(v) == "string" and v ~= "" then
        return true
    end
    if type(v) == "table" then
        if type(v[1]) == "string" and v[1] ~= "" then
            return true
        end
        if type(v.anim) == "string" and v.anim ~= "" then
            return true
        end
    end
    return false
end

function M.resolve_sprite(val, lang)
    if val == nil or val == false then
        return nil
    end
    if is_valid_sprite_ref(val) then
        return val
    end
    if type(val) ~= "table" then
        return nil
    end
    local target = (type(lang) == "string" and lang ~= "") and lang or M.current_lang()
    if is_valid_sprite_ref(val[target]) then
        return val[target]
    end
    local fb = fallback_for(target)
    if type(fb) == "string" and fb ~= target and is_valid_sprite_ref(val[fb]) then
        return val[fb]
    end
    if target ~= "en" and is_valid_sprite_ref(val.en) then
        return val.en
    end
    return sorted_first_entry(val, is_valid_sprite_ref)
end

function M.char_name(def_or_id, lang)
    if type(def_or_id) == "string" then
        if sa3 and sa3.characters and sa3.characters.localized_name then
            local name = sa3.characters.localized_name(def_or_id, lang)
            if type(name) == "string" and name ~= "" then
                return name
            end
        end
        if sa3 and sa3.characters and sa3.characters.get then
            local ok, def = pcall(sa3.characters.get, def_or_id)
            if ok and type(def) == "table" then
                local resolved = M.resolve_text(def.name_by_lang or def.name, lang)
                if type(resolved) == "string" and resolved ~= "" then
                    return resolved
                end
            end
        end
        return def_or_id
    end
    if type(def_or_id) == "table" then
        local resolved = M.resolve_text(def_or_id.name_by_lang or def_or_id.name, lang)
        if type(resolved) == "string" and resolved ~= "" then
            return resolved
        end
        if type(def_or_id.id) == "string" and sa3 and sa3.characters and sa3.characters.localized_name then
            local name = sa3.characters.localized_name(def_or_id.id, lang)
            if type(name) == "string" and name ~= "" then
                return name
            end
        end
        return def_or_id.id
    end
    return nil
end

function M.char_nametag(def, lang)
    local char_def = def
    if type(def) == "string" and sa3 and sa3.characters and sa3.characters.get then
        local ok, got = pcall(sa3.characters.get, def)
        if ok and type(got) == "table" then
            char_def = got
        end
    end
    if type(char_def) ~= "table" or type(char_def.ui) ~= "table" then
        return nil
    end
    if char_def.ui.select_name_tag_by_lang ~= nil then
        local resolved = M.resolve_sprite(char_def.ui.select_name_tag_by_lang, lang)
        if resolved ~= nil then
            return resolved
        end
    end
    return M.resolve_sprite(char_def.ui.select_name_tag, lang)
end

return M
