-- End-to-end test fixture for multi-language & custom language APIs (#166 / #170).
-- Exercises:
--   - sa3.languages.add ("pt_br" with fallback = "en", vanilla_slot = 1)
--   - sa3.strings.add ("en" and "pt_br") + fallback chain + sync with sa3.languages
--   - sa3.characters.add ("i18n_test.hero") with localized name, interactions["sonic"].as_leader.team_name,
--     team_description, team_banner, and ui.select_name_tag_by_lang
--   - sa3.characters.localized_name, sa3.characters.team_info, sa3.save.language_id, sa3.mods.get("i18n_test").hash

local function copy_table(t)
    if type(t) ~= "table" then
        return t
    end
    local out = {}
    for k, v in pairs(t) do
        out[k] = copy_table(v)
    end
    return out
end

-- 1. Register custom language "pt_br" falling back to English (vanilla slot 1).
sa3.languages.add("pt_br", {
    name = "PORTUGUÊS (BR)",
    fallback = "en",
    vanilla_slot = 1,
    fallback_slot = 1,
})

-- 2. Register localized string tables for "en" and "pt_br".
local en_strings = {
    LANGUAGE = "LANGUAGE",
    ["i18n_test.greeting"] = "Hello!",
    ["i18n_test.fallback_only"] = "English fallback text",
}
if sa3.strings.get("en") ~= nil then
    sa3.strings.overwrite("en", en_strings)
else
    sa3.strings.add("en", en_strings)
end

local pt_br_strings = {
    LANGUAGE = "IDIOMA",
    ["i18n_test.greeting"] = "Olá!",
}
if sa3.strings.get("pt_br") ~= nil then
    sa3.strings.overwrite("pt_br", pt_br_strings)
else
    sa3.strings.add("pt_br", pt_br_strings)
end

-- 3. Register lightweight test character "i18n_test.hero" cloned from Sonic.
local hero = copy_table(sa3.characters.get("sonic"))
hero.number = nil
hero.unlocked = true
hero.select_order = 10
hero.name = {
    en = "Test Hero",
    jp = "テストヒーロー",
    pt_br = "Herói Teste",
}
hero.ui.select_name_tag = { "charselect_nametag_names", 0 }
hero.ui.select_name_tag_by_lang = {
    en = { "charselect_nametag_names", 0 },
    jp = { "charselect_nametag_names", 1 },
    pt_br = { "charselect_nametag_names", 2 },
}

hero.interactions.anyone = hero.interactions.anyone or {}
hero.interactions.anyone.as_leader = hero.interactions.anyone.as_leader or {}
hero.interactions.anyone.as_leader.team_type = "speed"
hero.interactions.anyone.as_leader.team_name = {
    en = "Test Team",
    pt_br = "Equipe Teste",
}
hero.interactions.anyone.as_leader.team_description = {
    en = "Test Hero leads the team.",
    pt_br = "Herói Teste lidera a equipe.",
}

hero.interactions.sonic = hero.interactions.sonic or {}
hero.interactions.sonic.as_leader = hero.interactions.sonic.as_leader or {}
hero.interactions.sonic.as_leader.team_type = "speed"
hero.interactions.sonic.as_leader.team_name = {
    en = "Test Duo",
    pt_br = "Dupla Teste",
}
hero.interactions.sonic.as_leader.team_description = {
    en = "Test Hero and Sonic team up.",
    pt_br = "Herói Teste e Sonic em equipe.",
}
hero.interactions.sonic.as_leader.team_banner = {
    en = { "charselect_team_desc_en", 0 },
    pt_br = { "charselect_team_desc_en", 1 },
}

sa3.characters.add("i18n_test.hero", hero)

-- 4. Post-resolve runtime verification helper (runs once on first frame update).
local function run_checks()
    local results = {}

    local lang_def = sa3.languages.get("pt_br")
    results.lang_added = (type(lang_def) == "table" and lang_def.name == "PORTUGUÊS (BR)" and lang_def.fallback == "en")
    results.fallback_slot = (sa3.languages.fallback_slot("pt_br") == 1)
    results.fallback_code = (sa3.languages.fallback_code("pt_br") == "en")

    local prev_lang = sa3.languages.current()
    sa3.languages.set_current("pt_br")
    results.strings_synced = (sa3.strings.get_language() == "pt_br")
    results.str_pt_br = (sa3.strings.t("i18n_test.greeting") == "Olá!")
    results.str_fallback = (sa3.strings.t("i18n_test.fallback_only") == "English fallback text")
    results.str_missing = (sa3.strings.t("i18n_test.missing_key") == "i18n_test.missing_key")

    results.char_name_en = (sa3.characters.localized_name("i18n_test.hero", "en") == "Test Hero")
    results.char_name_jp = (sa3.characters.localized_name("i18n_test.hero", "jp") == "テストヒーロー")
    results.char_name_pt_br = (sa3.characters.localized_name("i18n_test.hero", "pt_br") == "Herói Teste")
    results.char_name_active = (sa3.characters.localized_name("i18n_test.hero") == "Herói Teste")

    local char_def = sa3.characters.get("i18n_test.hero")
    results.char_name_by_lang = (type(char_def) == "table" and type(char_def.name_by_lang) == "table"
        and char_def.name_by_lang.pt_br == "Herói Teste")

    local team_pt = sa3.characters.team_info("i18n_test.hero", "sonic")
    local team_en = sa3.characters.team_info("i18n_test.hero", "sonic", "en")
    results.team_pt_br = (type(team_pt) == "table" and team_pt.team_name == "Dupla Teste")
    results.team_en = (type(team_en) == "table" and team_en.team_name == "Test Duo")
    results.team_banner_pt_br = (type(team_pt) == "table" and type(team_pt.team_banner) == "table"
        and team_pt.team_banner[1] == "charselect_team_desc_en" and team_pt.team_banner[2] == 1)

    if sa3.save and type(sa3.save.set_language_id) == "function" then
        local ok_set = pcall(sa3.save.set_language_id, "pt_br")
        results.save_language_id = (ok_set and sa3.save.get_language_id() == "pt_br"
            and sa3.save.language_id == "pt_br" and sa3.save.language == 1)
        pcall(sa3.save.set_language_id, prev_lang)
    end

    sa3.languages.set_current(prev_lang)

    local mod_info = sa3.mods.get("i18n_test")
    results.mod_hash = (type(mod_info) == "table" and type(mod_info.hash) == "string" and #mod_info.hash == 64)

    local all_ok = true
    for k, v in pairs(results) do
        sa3.storage.set(k, v)
        if v == false then
            all_ok = false
        end
    end
    sa3.storage.set("all_ok", all_ok)
    sa3.storage.save()
    return all_ok
end

local verified = false
sa3.on("frame_update", function()
    if verified then
        return
    end
    verified = true
    run_checks()
end)
