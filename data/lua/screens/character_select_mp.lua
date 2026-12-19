-- Multiplayer Character Select Screen (sa3.screens id "character_select_mp").
-- Full parity with GBA character_select_mp.c + multiplayer_vs_screens.c while keeping dynamic roster,
-- wheel paging, lock/disable/taken enforcement, voices, and custom team_info support.

local DISPLAY_WIDTH = 240
local DISPLAY_HEIGHT = 160
local DISPLAY_CENTER_X = 120
local DISPLAY_CENTER_Y = 80

local DISPCNT_MODE_0  = 0x0000
local DISPCNT_MODE_1  = 0x0001
local DISPCNT_OBJ_1D  = 0x0040
local DISPCNT_BG0_ON  = 0x0100
local DISPCNT_BG1_ON  = 0x0200
local DISPCNT_BG2_ON  = 0x0400
local DISPCNT_OBJ_ON  = 0x1000
local DISPCNT_WIN0_ON = 0x2000

local BGCNT_BG0     = 0x4E07
local BGCNT_BG1     = 0x030E
local BGCNT_BG2     = 0x1B89
local BGCNT_BG2_TXT = 0x1B09

local TM_BACKDROP   = 359
local TM_AFF_OK     = 370
local TM_AFF_QMARKS = 371

local VANILLA_AFFINE_TM = {
    sonic = 360,
    cream = 361,
    tails = 362,
    knuckles = 363,
    amy = 364,
}

local VANILLA_TXT_TM = {
    sonic = 365,
    cream = 366,
    tails = 367,
    knuckles = 368,
    amy = 369,
}

local ANIMATION_SINGLE_NAMETAG_BG   = 1392
local ANIMATION_HEADER_BG           = 1393
local ANIMATION_COMBINED_NAMETAG_BG = 1394
local ANIMATION_ARROW               = 1395
local ANIMATION_NAMETAG_JP          = 1396
local ANIMATION_CROSS               = 1408
local ANIMATION_NAMETAG_EN          = 1409
local ANIMATION_TEAM_DESC_EN        = 1410
local ANIMATION_HEADER_EN           = 1415

local NAMETAG_PAL_ASSETS = {
    sonic    = { color_id = "charselect.nametag.sonic",    asset = "misc/char_select_pal_0" },
    cream    = { color_id = "charselect.nametag.cream",    asset = "misc/char_select_pal_1" },
    tails    = { color_id = "charselect.nametag.tails",    asset = "misc/char_select_pal_2" },
    knuckles = { color_id = "charselect.nametag.knuckles", asset = "misc/char_select_pal_3" },
    amy      = { color_id = "charselect.nametag.amy",      asset = "misc/char_select_pal_4" },
    locked   = { color_id = "charselect.nametag.locked",   asset = "misc/char_select_locked" },
}

local NAMETAG_PAL_ORDER = { "sonic", "cream", "tails", "knuckles", "amy", "locked" }

local NAMETAG_PAL_READY = {}

local function ensure_nametag_palettes()
    if not (sa3.assets and sa3.assets.get and sa3.colors and sa3.colors.set) then
        return
    end
    for _, key in ipairs(NAMETAG_PAL_ORDER) do
        local spec = NAMETAG_PAL_ASSETS[key]
        local asset = sa3.assets.get(spec.asset)
        if asset and type(asset.colors) == "table" and #asset.colors > 0 then
            local tbl = {}
            for i = 1, #asset.colors do
                local c = asset.colors[i]
                local r5 = c & 0x1F
                local g5 = (c >> 5) & 0x1F
                local b5 = (c >> 10) & 0x1F
                tbl[i - 1] = { (r5 << 3) | (r5 >> 2), (g5 << 3) | (g5 >> 2), (b5 << 3) | (b5 >> 2) }
            end
            if pcall(sa3.colors.set, spec.color_id, tbl) then
                NAMETAG_PAL_READY[spec.color_id] = true
            end
        end
    end
end

local function has_nametag_color(color_id)
    if NAMETAG_PAL_READY[color_id] then
        return true
    end
    if sa3.colors and sa3.colors.get and sa3.colors.get(color_id) then
        NAMETAG_PAL_READY[color_id] = true
        return true
    end
    return false
end

local function get_nametag_backdrop_colors(entry)
    if not entry or not entry.unlocked then
        if has_nametag_color("charselect.nametag.locked") then
            return "charselect.nametag.locked"
        end
        return "charselect_single_nametag_backdrop"
    end
    local ui = entry.def and entry.def.ui
    if ui and type(ui.select_colors) == "string" and ui.select_colors ~= "" then
        return ui.select_colors
    end
    local spec = NAMETAG_PAL_ASSETS[entry.id]
    if spec and has_nametag_color(spec.color_id) then
        return spec.color_id
    end
    return "charselect_single_nametag_backdrop"
end

local i18n_ok, i18n = pcall(require, "lib.i18n")
if not i18n_ok then i18n = nil end

local HEADER_ANIM_BY_LANG = {
    [0] = 1397, -- JP
    [1] = 1415, -- EN
    [2] = 1416, -- DE
    [3] = 1417, -- FR
    [4] = 1418, -- ES
    [5] = 1419, -- IT
}

local HEADER_COLORS_BY_LANG = {
    [0] = "charselect_select_a_character_jp",
    [1] = "charselect_select_a_character_jp",
    [2] = "charselect_select_a_character_de",
    [3] = "charselect_select_a_character_de",
    [4] = "charselect_select_a_character_de",
    [5] = "charselect_select_a_character_de",
}

local TEAM_DESC_ANIM_BY_LANG = {
    [0] = 1398, -- JP (variants 0..4)
    [1] = 1410, -- EN (variants 0..4)
    [2] = 1411, -- DE (variants 0..3 for types 1..4)
    [3] = 1412, -- FR
    [4] = 1413, -- ES
    [5] = 1414, -- IT
}

local TEAM_DESC_COLORS_BY_LANG = {
    [0] = "charselect_select_a_character_jp",
    [1] = "charselect_team_desc_en",
    [2] = "charselect_team_desc_de",
    [3] = "charselect_team_desc_fr",
    [4] = "charselect_team_desc_es",
    [5] = "charselect_team_desc_it",
}

local VANILLA_CHARS = {
    sonic = true,
    tails = true,
    knuckles = true,
    cream = true,
    amy = true,
}

local VANILLA_DEFAULT_TEAM_NAMES = {
    ["sonic:sonic"] = "SONIC", ["sonic:tails"] = "UNBREAKABLE BOND", ["sonic:knuckles"] = "FIGHTING BUDDIES",
    ["sonic:cream"] = "EXTREME DUO", ["sonic:amy"] = "LOVELY COUPLE",
    ["tails:sonic"] = "UNBREAKABLE BOND", ["tails:tails"] = "TAILS", ["tails:knuckles"] = "POWER & TECH",
    ["tails:cream"] = "FLYING DUO", ["tails:amy"] = "SKY & HAMMER",
    ["knuckles:sonic"] = "FIGHTING BUDDIES", ["knuckles:tails"] = "POWER & TECH", ["knuckles:knuckles"] = "KNUCKLES",
    ["knuckles:cream"] = "POWER & GRACE", ["knuckles:amy"] = "CRUSHING FORCE",
    ["cream:sonic"] = "EXTREME DUO", ["cream:tails"] = "FLYING DUO", ["cream:knuckles"] = "POWER & GRACE",
    ["cream:cream"] = "CREAM", ["cream:amy"] = "TEAM JUBILEE",
    ["amy:sonic"] = "LOVELY COUPLE", ["amy:tails"] = "SKY & HAMMER", ["amy:knuckles"] = "CRUSHING FORCE",
    ["amy:cream"] = "TEAM JUBILEE", ["amy:amy"] = "AMY",
}

local COMBINED_NT_X_EN = {
    ["sonic:tails"]    = { 0x5C, 0x78, 0x95 },
    ["sonic:knuckles"] = { 0x54, 0x6F, 0x94 },
    ["sonic:cream"]    = { 0x59, 0x75, 0x94 },
    ["sonic:amy"]      = { 0x5F, 0x7C, 0x94 },
    ["tails:sonic"]    = { 0x5C, 0x77, 0x94 },
    ["tails:knuckles"] = { 0x54, 0x6F, 0x94 },
    ["tails:cream"]    = { 0x5A, 0x75, 0x94 },
    ["tails:amy"]      = { 0x5F, 0x7A, 0x93 },
    ["knuckles:sonic"] = { 0x5B, 0x7F, 0x9C },
    ["knuckles:tails"] = { 0x5C, 0x80, 0x9D },
    ["knuckles:cream"] = { 0x5A, 0x7E, 0x9C },
    ["knuckles:amy"]   = { 0x5F, 0x83, 0x9C },
    ["cream:sonic"]    = { 0x5B, 0x79, 0x96 },
    ["cream:tails"]    = { 0x5C, 0x7A, 0x97 },
    ["cream:knuckles"] = { 0x54, 0x72, 0x96 },
    ["cream:amy"]      = { 0x5F, 0x7D, 0x96 },
    ["amy:sonic"]      = { 0x5B, 0x74, 0x91 },
    ["amy:tails"]      = { 0x5B, 0x74, 0x91 },
    ["amy:knuckles"]   = { 0x53, 0x6C, 0x91 },
    ["amy:cream"]      = { 0x59, 0x72, 0x91 },
}

local COMBINED_NT_X_JP = {
    ["sonic:tails"]    = { 0x57, 0x76, 0x95 },
    ["sonic:knuckles"] = { 0x55, 0x74, 0x97 },
    ["sonic:cream"]    = { 0x58, 0x77, 0x96 },
    ["sonic:amy"]      = { 0x5C, 0x7B, 0x96 },
    ["tails:sonic"]    = { 0x58, 0x78, 0x97 },
    ["tails:knuckles"] = { 0x55, 0x75, 0x98 },
    ["tails:cream"]    = { 0x58, 0x78, 0x97 },
    ["tails:amy"]      = { 0x5C, 0x7C, 0x97 },
    ["knuckles:sonic"] = { 0x59, 0x7B, 0x9A },
    ["knuckles:tails"] = { 0x58, 0x7A, 0x97 },
    ["knuckles:cream"] = { 0x59, 0x7B, 0x9A },
    ["knuckles:amy"]   = { 0x5D, 0x7F, 0x9A },
    ["cream:sonic"]    = { 0x58, 0x77, 0x96 },
    ["cream:tails"]    = { 0x57, 0x76, 0x96 },
    ["cream:knuckles"] = { 0x55, 0x74, 0x97 },
    ["cream:amy"]      = { 0x5C, 0x7B, 0x96 },
    ["amy:sonic"]      = { 0x58, 0x73, 0x92 },
    ["amy:tails"]      = { 0x57, 0x72, 0x92 },
    ["amy:knuckles"]   = { 0x55, 0x70, 0x93 },
    ["amy:cream"]      = { 0x59, 0x74, 0x93 },
}

local function get_language()
    local lang = (sa3.save and tonumber(sa3.save.language)) or 1
    if lang < 0 or lang > 5 then lang = 1 end
    return lang
end

local function team_desc_idx(leader, partner)
    local a = leader and leader.id or nil
    local b = partner and partner.id or nil
    if not a or not b or a == b then
        return 0
    end
    if (a == "sonic" and b == "amy") or (a == "amy" and b == "sonic") then
        return 1
    elseif (a == "sonic" and b == "tails") or (a == "tails" and b == "sonic") then
        return 2
    elseif (a == "amy" and b == "cream") or (a == "cream" and b == "amy") then
        return 3
    elseif (a == "sonic" and b == "knuckles") or (a == "knuckles" and b == "sonic") then
        return 4
    end
    return 0
end

local function resolve_custom_team_text(leader, partner, team_info)
    if not leader or not partner or not team_info then
        return false, nil, nil
    end
    local tname = team_info.team_name
    if type(tname) ~= "string" or tname == "" then
        return false, nil, nil
    end
    if VANILLA_CHARS[leader.id] and VANILLA_CHARS[partner.id] then
        local vanilla_name = VANILLA_DEFAULT_TEAM_NAMES[leader.id .. ":" .. partner.id]
        if tname == vanilla_name then
            return false, nil, nil
        end
    end
    local tdesc = (type(team_info.team_description) == "string" and team_info.team_description ~= "")
        and team_info.team_description or nil
    return true, tname, tdesc
end

local function draw_team_desc(ctx, lang, leader, partner, x, y)
    local tidx = team_desc_idx(leader, partner)
    local anim, variant, pal
    if lang == 0 then
        anim = TEAM_DESC_ANIM_BY_LANG[0]
        variant = tidx
        pal = TEAM_DESC_COLORS_BY_LANG[0]
    elseif tidx == 0 then
        anim = ANIMATION_TEAM_DESC_EN
        variant = 0
        pal = "charselect_select_a_character_jp"
    else
        anim = TEAM_DESC_ANIM_BY_LANG[lang] or ANIMATION_TEAM_DESC_EN
        variant = (lang == 1) and tidx or (tidx - 1)
        pal = TEAM_DESC_COLORS_BY_LANG[lang] or TEAM_DESC_COLORS_BY_LANG[1]
    end
    ctx:draw_gba_sprite(anim, variant, x, y, {
        oam_flags = 0,
        key = "hdr_txt",
        static_frame = true,
        colors = pal,
    })
end

local function unpack_anim(ref, fallback_anim, fallback_var)
    if type(ref) == "string" and ref ~= "" then
        return ref, 0
    elseif type(ref) == "table" then
        local a = ref[1] or ref.anim or ref.id
        local v = ref[2] or ref.variant or 0
        if a and a ~= false then
            return a, v
        end
    end
    return fallback_anim, fallback_var or 0
end

local function safe_play_cue(cue)
    if type(cue) == "string" and cue ~= "" and sa3.audio and sa3.audio.play then
        pcall(sa3.audio.play, cue)
    end
end

local function safe_char_sound(char_id, event_name)
    if sa3.characters and sa3.characters.play_sound then
        pcall(sa3.characters.play_sound, char_id, event_name)
        return
    end
    local def = sa3.characters and sa3.characters.get and sa3.characters.get(char_id)
    if def and def.sounds and type(def.sounds[event_name]) == "string" then
        safe_play_cue(def.sounds[event_name])
    end
end

local function is_char_unlocked(char_id, def)
    if sa3.characters and sa3.characters.is_unlocked then
        local ok, res = pcall(sa3.characters.is_unlocked, char_id)
        if ok then
            return res == true
        end
    end
    return not (def and def.unlocked == false)
end

local function get_team_info(leader_id, partner_id)
    if sa3.characters and sa3.characters.team_info then
        local ok, info = pcall(sa3.characters.team_info, leader_id, partner_id)
        if ok and type(info) == "table" then
            return info
        end
    end
    return { team_type = "none", team_name = "", team_description = "" }
end

local function get_char_name(entry)
    if not entry then return "" end
    if i18n and i18n.char_name then
        local s = i18n.char_name(entry.id)
        if type(s) == "string" and s ~= "" then return s end
    elseif sa3.characters and sa3.characters.localized_name then
        local ok, s = pcall(sa3.characters.localized_name, entry.id)
        if ok and type(s) == "string" and s ~= "" then return s end
    end
    return entry.name or entry.id or ""
end

local function get_nametag_ref(entry)
    if not entry or not entry.def then return nil end
    if i18n and i18n.char_nametag then
        local ref = i18n.char_nametag(entry.def)
        if ref ~= nil then return ref end
    end
    local ui = entry.def.ui
    return ui and ui.select_name_tag or nil
end

local function build_roster()
    local ids = (sa3.characters and sa3.characters.list and sa3.characters.list()) or {}
    local entries = {}
    for i = 1, #ids do
        local id = ids[i]
        local def = sa3.characters.get(id)
        if def and not def.disabled then
            entries[#entries + 1] = {
                id = id,
                name = def.name or id,
                select_order = tonumber(def.select_order) or (1000 + i),
                orig_index = i,
                def = def,
                unlocked = is_char_unlocked(id, def),
            }
        end
    end
    table.sort(entries, function(a, b)
        if a.select_order ~= b.select_order then
            return a.select_order < b.select_order
        end
        return a.orig_index < b.orig_index
    end)
    return entries
end

local function wrap_index(idx, count)
    if count <= 0 then return 1 end
    return ((idx - 1) % count) + 1
end

local function next_distinct_index(cur, dir, count, exclude)
    if count <= 1 then return 1 end
    local idx = cur
    for _ = 1, count do
        idx = wrap_index(idx + dir, count)
        if idx ~= exclude then
            return idx
        end
    end
    return cur
end

local function apply_bg2(ctx, entry, pal_row)
    if not entry then return end
    local tm = entry.unlocked and (VANILLA_AFFINE_TM[entry.id] or TM_AFF_OK) or TM_AFF_QMARKS
    ctx:bg_load_tilemap(2, tm, 0x8000, 0xD800, 6, 16, 16)
    local pal = get_nametag_backdrop_colors(entry)
    if pal then
        pcall(ctx.set_palette_row, ctx, true, pal_row or 6, pal)
    end
end

local function apply_leader_bg1(ctx, entry)
    if not entry then return end
    local tm = VANILLA_TXT_TM[entry.id]
    if tm then
        ctx:bg_load_tilemap(1, tm, 0xC000, 0x1800, 1, 16, 16)
    else
        ctx:bg_clear_tilemap(1)
    end
end

local function update_bg2_affine(ctx, angle_u16, scale_q, cx, cy)
    if ctx.bg_set_affine_gba then
        ctx:bg_set_affine_gba(2, (angle_u16 >> 6) & 0x3FF, scale_q, 0x100, 0x40, 0x40, cx, cy)
        return
    end
    local rad = (angle_u16 / 65536.0) * (2.0 * math.pi)
    local c = math.cos(rad)
    local s = math.sin(rad)
    local inv = (scale_q ~= 0) and (256.0 / scale_q) or 1.0
    local pa = math.floor(c * inv * 256.0 + 0.5)
    local pb = math.floor(s * inv * 256.0 + 0.5)
    local pc = math.floor(-s * inv * 256.0 + 0.5)
    local pd = math.floor(c * inv * 256.0 + 0.5)
    local refx = math.floor((64.0 - (pa * cx + pb * cy) / 256.0) * 256.0)
    local refy = math.floor((64.0 - (pc * cx + pd * cy) / 256.0) * 256.0)
    ctx:bg_set_affine(2, pa, pb, pc, pd, refx, refy)
end

local VANILLA_SELECT_PORTRAIT = {
    sonic = "unnamed.1380",
    tails = "unnamed.1382",
    knuckles = "unnamed.1384",
    cream = "unnamed.1388",
    amy = "unnamed.1386",
}

local VANILLA_PORTRAIT_PARTS = {
    ["unnamed.1380"] = { count = 5, selected_anim = "unnamed.1381", selected_count = 5 },
    ["unnamed.1382"] = { count = 9, selected_anim = "unnamed.1383", selected_count = 7 },
    ["unnamed.1384"] = { count = 7, selected_anim = "unnamed.1385", selected_count = 6 },
    ["unnamed.1386"] = { count = 10, selected_anim = "unnamed.1387", selected_count = 6 },
    ["unnamed.1388"] = {
        count = 9, extra_anim = "unnamed.1390", extra_count = 3,
        selected_anim = "unnamed.1389", selected_count = 4,
        selected_extra_anim = "unnamed.1391", selected_extra_count = 3,
    },
}

local VANILLA_PAIR_POSES = {
    ["sonic:tails"] = {
        sonic = { anim = "charselect_character_sonic_n", count = 6 },
        tails = { anim = "charselect_character_tails_n", count = 5 },
    },
    ["sonic:knuckles"] = {
        sonic = { anim = "charselect_character_sonic_k", count = 3 },
        knuckles = { anim = "charselect_character_knuckles_s", count = 5 },
    },
    ["sonic:amy"] = {
        sonic = { anim = "charselect_character_sonic_a", count = 7 },
        amy = { anim = "charselect_character_amy_s", count = 3 },
    },
    ["amy:cream"] = {
        amy = { anim = "charselect_character_amy_c", count = 6 },
        cream = { anim = "charselect_character_cream_a", count = 3, extra_anim = "charselect_character_cheese", extra_count = 5 },
    },
}
VANILLA_PAIR_POSES["tails:sonic"] = VANILLA_PAIR_POSES["sonic:tails"]
VANILLA_PAIR_POSES["knuckles:sonic"] = VANILLA_PAIR_POSES["sonic:knuckles"]
VANILLA_PAIR_POSES["amy:sonic"] = VANILLA_PAIR_POSES["sonic:amy"]
VANILLA_PAIR_POSES["cream:amy"] = VANILLA_PAIR_POSES["amy:cream"]

local function has_vanilla_portrait(entry)
    if not entry or not entry.def then return false end
    local ui = entry.def.ui or {}
    local anim, variant = unpack_anim(ui.select_portrait, nil, 0)
    return anim ~= nil and variant == 0 and anim == VANILLA_SELECT_PORTRAIT[entry.id]
end

local function draw_part_group(ctx, anim, count, ix, iy, oam_order, flip_h, unlocked, key_prefix, tag)
    for v = 0, count - 1 do
        local opts = {
            oam_flags = oam_order,
            flip_h = flip_h or false,
            key = key_prefix and (key_prefix .. tag .. v) or nil,
        }
        if not unlocked then
            opts.look = "grey"
        end
        ctx:draw_gba_sprite(anim, v, ix, iy, opts)
    end
end

local function draw_portrait(ctx, entry, x, y, oam_order, flip_h, selected_pose, key_prefix, pair_part)
    if not entry or not entry.def then return end
    local ix, iy = math.floor(x), math.floor(y)
    if pair_part and entry.unlocked then
        draw_part_group(ctx, pair_part.anim, pair_part.count, ix, iy, oam_order, flip_h, true, key_prefix, "_p")
        if pair_part.extra_anim and pair_part.extra_count then
            draw_part_group(ctx, pair_part.extra_anim, pair_part.extra_count, ix, iy, oam_order, flip_h, true, key_prefix, "_e")
        end
        return
    end
    local ui = entry.def.ui or {}
    local anim, variant
    if not entry.unlocked then
        anim, variant = unpack_anim(ui.select_locked, nil, 0)
        if not anim then anim, variant = unpack_anim(ui.select_portrait, nil, 0) end
    else
        anim, variant = unpack_anim(ui.select_portrait, nil, 0)
    end
    if not anim and entry.def.animations then
        anim, variant = unpack_anim(entry.def.animations.idle, nil, 0)
    end
    if not anim then return end
    local parts = (variant == 0) and VANILLA_PORTRAIT_PARTS[anim] or nil
    if parts then
        local draw_anim = (selected_pose and entry.unlocked and parts.selected_anim) or anim
        local draw_count = (selected_pose and entry.unlocked and parts.selected_count) or parts.count
        draw_part_group(ctx, draw_anim, draw_count, ix, iy, oam_order, flip_h, entry.unlocked, key_prefix, "_p")
        local ex_anim = (selected_pose and entry.unlocked and parts.selected_extra_anim) or parts.extra_anim
        local ex_count = (selected_pose and entry.unlocked and parts.selected_extra_count) or parts.extra_count
        if ex_anim and ex_count then
            draw_part_group(ctx, ex_anim, ex_count, ix, iy, oam_order, flip_h, entry.unlocked, key_prefix, "_e")
        end
    else
        local opts = {
            oam_flags = oam_order,
            flip_h = flip_h or false,
            key = key_prefix and (key_prefix .. "_s") or nil,
        }
        if not entry.unlocked then opts.look = "grey" end
        ctx:draw_gba_sprite(anim, variant, ix, iy, opts)
    end
end

local function draw_nametag_text_sprite(ctx, anim, variant, ix, iy, key)
    local opts = { oam_flags = 0, key = key, static_frame = true }
    if anim == "charselect_nametag_names" or anim == "charselect_nametag_names_jp" then
        opts.colors = "charselect_nametag_names_jp"
    end
    ctx:draw_gba_sprite(anim, variant, ix, iy, opts)
end

local function draw_nametag(ctx, entry, x, y, lang, key_prefix)
    local pfx = key_prefix or "nt"
    local ix, iy = math.floor(x), math.floor(y)
    local backdrop_colors = get_nametag_backdrop_colors(entry)
    ctx:draw_gba_sprite(ANIMATION_SINGLE_NAMETAG_BG, 0, ix, iy, {
        oam_flags = 0x40, flip_h = false, key = pfx .. "_l", static_frame = true,
        colors = backdrop_colors,
    })
    ctx:draw_gba_sprite(ANIMATION_SINGLE_NAMETAG_BG, 0, ix, iy, {
        oam_flags = 0x40, flip_h = true, key = pfx .. "_r", static_frame = true,
        colors = backdrop_colors,
    })
    if not entry or not entry.def then return end
    local ui = entry.def.ui or {}
    local is_jp = (lang == 0)
    if not entry.unlocked then
        draw_nametag_text_sprite(ctx, is_jp and ANIMATION_NAMETAG_JP or ANIMATION_NAMETAG_EN, 6, ix, iy, pfx .. "_txt")
        return
    end
    local anim, variant = unpack_anim(get_nametag_ref(entry), nil, 0)
    if anim then
        if is_jp and anim == "charselect_nametag_names" then
            anim = "charselect_nametag_names_jp"
        end
        draw_nametag_text_sprite(ctx, anim, variant, ix, iy, pfx .. "_txt")
    end
end

local function draw_wheel_strip(ctx, st, cfg, active_idx, exclude_idx)
    local roster = st.roster
    local count = #roster
    if count == 0 then return end
    local spacing = tonumber(cfg.wheel_spacing) or 48
    local visible = tonumber(cfg.visible_slots) or 5
    if visible < 1 then visible = 1 end
    local wheel_y = tonumber(cfg.wheel_y) or 122
    if count == 5 and spacing == 48 then return end

    local half = math.floor(visible / 2)
    for rel = -half, half do
        if count >= visible or (rel >= -math.floor((count - 1) / 2) and rel <= math.floor(count / 2)) then
            local idx = wrap_index(active_idx + rel, count)
            local entry = roster[idx]
            if entry and entry.def then
                local sx = DISPLAY_CENTER_X + rel * spacing
                if sx >= -24 and sx <= DISPLAY_WIDTH + 24 then
                    local ui = entry.def.ui or {}
                    local anim, variant = unpack_anim(ui.select_wheel_icon, nil, 0)
                    if not anim then anim, variant = unpack_anim(ui.life_icon, nil, 0) end
                    if anim then
                        local opts = { oam_flags = (rel == 0) and 0x20 or 0x60 }
                        if not entry.unlocked or idx == exclude_idx then opts.look = "grey" end
                        ctx:draw_gba_sprite(anim, variant, math.floor(sx), math.floor(wheel_y), opts)
                    end
                end
            end
        end
    end
end

local function resolve_team_size(params, roster_count)
    if params and (params.team_size == 1 or params.team_size == 2) then
        return params.team_size
    end
    if sa3.stage and (sa3.stage.team_size == 1 or sa3.stage.team_size == 2) then
        return sa3.stage.team_size
    end
    if sa3.campaigns and sa3.campaigns.get_chapter then
        local ok, ch = pcall(sa3.campaigns.get_chapter)
        if ok and type(ch) == "table" and (ch.team_size == 1 or ch.team_size == 2) then
            return ch.team_size
        end
    end
    if (roster_count or 0) <= 1 then
        return 1
    end
    return 2
end

local function input_left()
    return sa3.input and (sa3.input.repeated("left") or sa3.input.pressed("left"))
end

local function input_right()
    return sa3.input and (sa3.input.repeated("right") or sa3.input.pressed("right"))
end

local function input_confirm()
    return sa3.input and (sa3.input.pressed("a") or sa3.input.action_pressed("confirm"))
end

local function input_cancel()
    return sa3.input and (sa3.input.pressed("b") or sa3.input.action_pressed("cancel"))
end

local function input_start()
    return sa3.input and (sa3.input.pressed("start") or sa3.input.action_pressed("start"))
end

return {
    wheel_spacing = 48,
    visible_slots = 5,
    header_y = 17,
    portrait_y = 80,
    nametag_y = 145,
    arrow_offset = 40,
    arrow_y = 90,
    wheel_y = 122,
    slide_speed = 14,
    confirm_delay = 120,

    init = function(ctx, params)
        local st = ctx.state
        ensure_nametag_palettes()
        local roster = build_roster()

        st.roster = roster
        st.team_size = resolve_team_size(params, #roster)
        st.leader_idx = 1
        st.partner_idx = (st.team_size >= 2 and #roster >= 2) and 2 or 1
        st.next_leader_idx = nil
        st.next_partner_idx = nil
        st.mode_id = (params and params.mode_id) or 0
        st.phase = "select_leader"
        st.timer = 0
        st.fade = 0
        st.angle = 0
        st.arrow_bob = 0
        st.slide_dir = 0
        st.leader_x = DISPLAY_CENTER_X
        st.partner_x = DISPLAY_WIDTH + 60
        st.leader_nt_x = DISPLAY_CENTER_X
        st.leader_nt_y = 145
        st.partner_nt_x = DISPLAY_WIDTH + 60
        st.partner_nt_y = 145
        st.bg0_scroll_x = 0
        st.bg1_scroll_x = 201
        st.bg1_scroll_y = -22
        st.bg2_cx = DISPLAY_CENTER_X
        st.bg2_cy = DISPLAY_CENTER_Y + 5
        st.bg2_text_mode = false
        st.bg2_scroll_x = 142
        st.bg2_scroll_y = -22
        st.taken_ids = (params and params.taken_ids) or {}
        st.leader_id = roster[1] and roster[1].id or nil
        st.partner_id = roster[st.partner_idx] and roster[st.partner_idx].id or st.leader_id
        st.team_info = nil
        st.drew_team_banner = false

        ctx:set_dispcnt(DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D | DISPCNT_MODE_1)
        ctx:set_bgcnt(0, BGCNT_BG0)
        ctx:bg_clear_tilemap(0, 0, 0x40)
        ctx:bg_scroll(0, 0, 0)
        ctx:bg_load_tilemap(0, TM_BACKDROP, 0x4000, 0x7000, 0, 45, 20)

        ctx:set_bgcnt(1, BGCNT_BG1)
        ctx:bg_clear_tilemap(1, 0, 0x40)
        ctx:bg_scroll(1, 0, 0)
        ctx:bg_load_tilemap(1, VANILLA_TXT_TM.tails, 0xC000, 0x1800, 1, 16, 16)

        ctx:set_bgcnt(2, BGCNT_BG2)
        ctx:bg_clear_tilemap(2, 0, 0x40)
        ctx:bg_scroll(2, 0, 0)
        apply_bg2(ctx, roster[st.leader_idx], 6)
        ctx:set_blend(0, 0, 0)
    end,

    update = function(ctx)
        local st = ctx.state
        local cfg = ctx.config or {}
        local roster = st.roster
        local count = #roster

        -- Host abort via CharSelectLinkData::linkPhase == 0x22 / 0x23 (CharSelectMp_TaskInit).
        if st.mode_id == 0x22 or st.mode_id == 0x23 then
            ctx:close()
            return
        end

        for i = 1, count do
            roster[i].unlocked = is_char_unlocked(roster[i].id, roster[i].def)
        end

        local header_y = tonumber(cfg.header_y) or 17
        local portrait_y = tonumber(cfg.portrait_y) or 80
        local nametag_y = tonumber(cfg.nametag_y) or 145
        local arrow_offset = tonumber(cfg.arrow_offset) or 40
        local arrow_y = tonumber(cfg.arrow_y) or 90
        local slide_speed = tonumber(cfg.slide_speed) or 14
        local confirm_delay = tonumber(cfg.confirm_delay) or 120

        -- Rotate affine BG2 on matching GBA tasks (CharSelectMp_UpdateNameAffine).
        if st.phase ~= "confirm_setup" and st.phase ~= "confirm_converge" and st.phase ~= "announce_flash_setup" then
            st.angle = (st.angle + 0xC0) & 0xFFFF
        end

        -- Tick selection arrow bob when arrows are visible (matches GBA CharSelectMp_StepArrowPulse).
        local prev_phase = st.phase
        if st.phase == "select_leader" or st.phase == "select_partner" then
            if st.arrow_bob < 5.0 then
                st.arrow_bob = st.arrow_bob + 0.25
            else
                st.arrow_bob = 0.0
            end
        end

        if st.phase == "select_leader" then
            ctx:set_dispcnt(ctx:get_dispcnt() & (~DISPCNT_BG1_ON))
            if count > 0 then
                if input_right() then
                    safe_play_cue("se.charselect_slide")
                    st.next_leader_idx = wrap_index(st.leader_idx + 1, count)
                    st.slide_dir = 1
                    st.phase = "slide_leader_out"
                elseif input_left() then
                    safe_play_cue("se.charselect_slide")
                    st.next_leader_idx = wrap_index(st.leader_idx - 1, count)
                    st.slide_dir = -1
                    st.phase = "slide_leader_out"
                elseif input_confirm() then
                    local leader = roster[st.leader_idx]
                    if leader and leader.unlocked and not st.taken_ids[leader.id] then
                        safe_char_sound(leader.id, "voice.select")
                        st.leader_id = leader.id
                        apply_leader_bg1(ctx, leader)
                        if count == 1 or st.team_size == 1 then
                            st.partner_idx = st.leader_idx
                            st.partner_id = leader.id
                            st.leader_x = DISPLAY_CENTER_X
                            st.bg2_cx = DISPLAY_CENTER_X
                            st.bg2_cy = DISPLAY_CENTER_Y + 5
                            st.bg2_text_mode = false
                            st.team_info = get_team_info(leader.id, leader.id)
                            st.timer = 0
                            ctx:bg_scroll(2, 0, 0)
                            ctx:set_blend(0, 0, 0)
                            ctx:set_dispcnt(DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D | DISPCNT_MODE_1)
                            ctx:set_bgcnt(2, BGCNT_BG2)
                            ctx:bg_load_tilemap(2, TM_AFF_OK, 0x8000, 0xD800, 6, 16, 16)
                            st.phase = "announce_team"
                        else
                            st.partner_idx = next_distinct_index(0, 1, count, st.leader_idx)
                            st.partner_id = roster[st.partner_idx].id
                            st.leader_x = DISPLAY_CENTER_X
                            st.partner_x = 300
                            st.bg1_scroll_x = 201
                            st.bg1_scroll_y = -22
                            st.bg2_cx = 300
                            st.bg2_cy = DISPLAY_CENTER_Y + 5
                            st.bg2_text_mode = false
                            st.leader_nt_x = DISPLAY_CENTER_X
                            st.leader_nt_y = nametag_y
                            st.partner_nt_x = 300
                            st.partner_nt_y = nametag_y
                            ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_BG1_ON)
                            apply_bg2(ctx, roster[st.partner_idx], 7)
                            st.phase = "slide_to_partner"
                        end
                    else
                        safe_play_cue("se.abort")
                    end
                elseif input_cancel() then
                    safe_play_cue("se.abort")
                    ctx:close()
                    return
                end
            end

        elseif st.phase == "slide_leader_out" then
            -- Matches GBA CharSelectMp_SlideOutRight / CharSelectMp_SlideOutLeft + CharSelectMp_LowerPlayerNameTag.
            if st.leader_nt_y < 180 then
                st.leader_nt_y = math.min(180, st.leader_nt_y + 6)
            end
            local leader_done = false
            local bg2_done = false
            if st.slide_dir > 0 then
                if st.leader_x > -60 then
                    st.leader_x = st.leader_x - slide_speed
                end
                if st.leader_x <= -60 then
                    st.leader_x = 300
                    leader_done = true
                end
                if st.bg2_cx > -90 then
                    st.bg2_cx = st.bg2_cx - slide_speed
                end
                if st.bg2_cx <= -90 then
                    st.bg2_cx = 300
                    bg2_done = true
                end
            else
                if st.leader_x < 300 then
                    st.leader_x = st.leader_x + slide_speed
                end
                if st.leader_x >= 300 then
                    st.leader_x = -60
                    leader_done = true
                end
                if st.bg2_cx < 330 then
                    st.bg2_cx = st.bg2_cx + slide_speed
                end
                if st.bg2_cx >= 330 then
                    st.bg2_cx = -60
                    bg2_done = true
                end
            end
            if leader_done and bg2_done then
                st.leader_idx = st.next_leader_idx or st.leader_idx
                st.leader_id = roster[st.leader_idx].id
                apply_bg2(ctx, roster[st.leader_idx], 6)
                st.phase = "slide_leader_in"
            end

        elseif st.phase == "slide_leader_in" then
            -- Matches GBA CharSelectMp_TaskSlideInFromLeft / CharSelectMp_TaskSlideInFromRight (CharSelectMp_SlideInFromRight / CharSelectMp_SlideInFromLeft + CharSelectMp_RaisePlayerNameTag).
            if st.leader_nt_y > nametag_y then
                st.leader_nt_y = math.max(nametag_y, st.leader_nt_y - 6)
            end
            if st.slide_dir > 0 then
                st.leader_x = math.max(DISPLAY_CENTER_X, st.leader_x - slide_speed)
                st.bg2_cx = math.max(DISPLAY_CENTER_X, st.bg2_cx - slide_speed)
            else
                st.leader_x = math.min(DISPLAY_CENTER_X, st.leader_x + slide_speed)
                st.bg2_cx = math.min(DISPLAY_CENTER_X, st.bg2_cx + slide_speed)
            end
            if st.leader_x == DISPLAY_CENTER_X and st.bg2_cx == DISPLAY_CENTER_X and st.leader_nt_y <= nametag_y then
                st.leader_nt_y = nametag_y
                st.arrow_bob = 0
                st.phase = "select_leader"
            end

        elseif st.phase == "slide_to_partner" then
            -- Matches GBA CharSelectMp_TaskSlideToPartnerPick + CharSelectMp_TaskSettlePartnerPick.
            if st.leader_x > 60 then
                st.leader_x = math.max(60, st.leader_x - 8.75)
            end
            if st.partner_x > 180 then
                st.partner_x = math.max(180, st.partner_x - 8.75)
            end
            if st.bg2_cx > 180 then
                st.bg2_cx = math.max(180, st.bg2_cx - 8.25)
            end
            if st.bg1_scroll_x < 261 then
                st.bg1_scroll_x = math.min(261, st.bg1_scroll_x + 6)
            end
            if st.bg0_scroll_x < 120 then
                st.bg0_scroll_x = math.min(120, st.bg0_scroll_x + 7.875)
            end
            st.leader_nt_x = st.leader_x
            st.partner_nt_x = st.partner_x
            if st.partner_nt_y > nametag_y then
                st.partner_nt_y = math.max(nametag_y, st.partner_nt_y - 6)
            end
            if st.leader_x <= 60 and st.partner_x <= 180 and st.bg2_cx <= 180
               and st.bg1_scroll_x >= 261 and st.bg0_scroll_x >= 120 and st.partner_nt_y <= nametag_y then
                st.leader_x = 60
                st.partner_x = 180
                st.bg2_cx = 180
                st.bg1_scroll_x = 261
                st.bg0_scroll_x = 120
                st.leader_nt_x = 60
                st.partner_nt_x = 180
                st.partner_nt_y = nametag_y
                st.arrow_bob = 0
                st.phase = "select_partner"
            end

        elseif st.phase == "select_partner" then
            if count > 0 then
                if input_cancel() then
                    safe_play_cue("se.abort")
                    st.phase = "back_to_leader"
                elseif input_right() then
                    safe_play_cue("se.charselect_slide")
                    st.next_partner_idx = next_distinct_index(st.partner_idx, 1, count, st.leader_idx)
                    st.phase = "slide_partner_out"
                elseif input_left() then
                    safe_play_cue("se.charselect_slide")
                    st.next_partner_idx = next_distinct_index(st.partner_idx, -1, count, st.leader_idx)
                    st.phase = "slide_partner_out"
                elseif input_confirm() then
                    local leader = roster[st.leader_idx]
                    local partner = roster[st.partner_idx]
                    if partner and partner.unlocked and not st.taken_ids[partner.id]
                       and (count == 1 or st.partner_idx ~= st.leader_idx) then
                        safe_char_sound(partner.id, "voice.select")
                        st.partner_id = partner.id
                        st.team_info = get_team_info(leader.id, partner.id)
                        st.phase = "confirm_setup"
                    else
                        safe_play_cue("se.abort")
                    end
                end
            end

        elseif st.phase == "confirm_setup" then
            -- Matches GBA CharSelectMp_TaskConfirmPartner: 1-frame switch of BG2 to partner text tilemap for converge.
            local partner = roster[st.partner_idx]
            local partner_txt_tm = partner and VANILLA_TXT_TM[partner.id] or nil
            st.bg2_text_mode = true
            st.bg2_scroll_x = 142
            st.bg2_scroll_y = -22
            ctx:set_dispcnt(DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D | DISPCNT_MODE_0)
            ctx:set_bgcnt(2, BGCNT_BG2_TXT)
            ctx:bg_clear_tilemap(2)
            if partner_txt_tm then
                ctx:bg_load_tilemap(2, partner_txt_tm, 0x8000, 0xD800, 2, 16, 16)
            end
            st.phase = "confirm_converge"

        elseif st.phase == "slide_partner_out" then
            -- Matches GBA CharSelectMp_SlideBothOffRight + CharSelectMp_LowerPartnerNameTag.
            if st.partner_x < 300 then
                st.partner_x = math.min(300, st.partner_x + 8.75)
            end
            if st.bg2_cx < 300 then
                st.bg2_cx = math.min(300, st.bg2_cx + 8.25)
            end
            if st.partner_nt_y < 180 then
                st.partner_nt_y = math.min(180, st.partner_nt_y + 6)
            end
            if st.partner_x >= 300 and st.bg2_cx >= 300 and st.partner_nt_y >= 180 then
                st.partner_idx = st.next_partner_idx or st.partner_idx
                st.partner_id = roster[st.partner_idx].id
                st.partner_x = 300
                st.bg2_cx = 300
                apply_bg2(ctx, roster[st.partner_idx], 7)
                st.phase = "slide_partner_in"
            end

        elseif st.phase == "slide_partner_in" then
            -- Matches GBA CharSelectMp_TaskSlidePartnerIn (CharSelectMp_SlideBothToTeamX + CharSelectMp_RaisePartnerNameTag).
            if st.partner_x > 180 then
                st.partner_x = math.max(180, st.partner_x - 8.75)
            end
            if st.bg2_cx > 180 then
                st.bg2_cx = math.max(180, st.bg2_cx - 8.25)
            end
            if st.partner_nt_y > nametag_y then
                st.partner_nt_y = math.max(nametag_y, st.partner_nt_y - 6)
            end
            if st.partner_x <= 180 and st.bg2_cx <= 180 and st.partner_nt_y <= nametag_y then
                st.partner_x = 180
                st.bg2_cx = 180
                st.partner_nt_y = nametag_y
                st.arrow_bob = 0
                st.phase = "select_partner"
            end

        elseif st.phase == "back_to_leader" then
            -- Matches GBA CharSelectMp_TaskSlideOutRestart + CharSelectMp_TaskRestartPick.
            if input_confirm() then
                st.phase = "slide_to_partner"
            else
                if st.partner_x < 300 then st.partner_x = math.min(300, st.partner_x + 8.75) end
                if st.bg2_cx < 300 then st.bg2_cx = math.min(300, st.bg2_cx + 8.25) end
                if st.leader_x < DISPLAY_CENTER_X then
                    st.leader_x = math.min(DISPLAY_CENTER_X, st.leader_x + 6)
                    st.bg1_scroll_x = math.max(201, st.bg1_scroll_x - 6)
                end
                if st.bg0_scroll_x > 0 then st.bg0_scroll_x = math.max(0, st.bg0_scroll_x - 7.875) end
                st.leader_nt_x = st.leader_x
                st.partner_nt_x = st.partner_x
                if st.partner_x >= 300 and st.leader_x >= DISPLAY_CENTER_X and st.bg0_scroll_x <= 0 then
                    st.leader_x = DISPLAY_CENTER_X
                    st.partner_x = 300
                    st.bg1_scroll_x = 201
                    st.bg0_scroll_x = 0
                    st.leader_nt_x = DISPLAY_CENTER_X
                    st.leader_nt_y = nametag_y
                    st.partner_nt_x = 300
                    st.partner_nt_y = nametag_y
                    st.bg2_cx = DISPLAY_CENTER_X
                    st.bg2_cy = DISPLAY_CENTER_Y + 5
                    st.bg2_text_mode = false
                    st.arrow_bob = 0
                    ctx:set_dispcnt(ctx:get_dispcnt() & (~DISPCNT_BG1_ON))
                    apply_bg2(ctx, roster[st.leader_idx], 6)
                    st.phase = "select_leader"
                end
            end

        elseif st.phase == "confirm_converge" then
            -- Matches GBA CharSelectMp_TaskSlideToTeam.
            if st.leader_x < 90 then st.leader_x = math.min(90, st.leader_x + 3) end
            if st.partner_x > 150 then st.partner_x = math.max(150, st.partner_x - 3) end
            if st.bg1_scroll_x > 201 then st.bg1_scroll_x = math.max(201, st.bg1_scroll_x - 3) end
            if st.bg2_scroll_x < 201 then st.bg2_scroll_x = math.min(201, st.bg2_scroll_x + 3) end
            st.leader_nt_x = st.leader_x
            st.partner_nt_x = st.partner_x
            if st.leader_x >= 90 and st.partner_x <= 150 and st.bg1_scroll_x <= 201 and st.bg2_scroll_x >= 201 then
                st.fade = 0
                ctx:set_win(0, 0, DISPLAY_WIDTH, 0, DISPLAY_HEIGHT, 0x3F, 0x1F)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_blend(0x3FBF, 0, 0)
                st.phase = "confirm_flash_out"
            end

        elseif st.phase == "confirm_flash_out" then
            -- Matches GBA CharSelectMp_TaskFadeToTeam -> CharSelectMp_TaskShowTeam.
            if st.fade <= 16 then
                ctx:set_blend(0x3FBF, 0, st.fade)
                st.fade = st.fade + 1
            else
                ctx:set_blend(0x3FBF, 0, 16)
                st.phase = "announce_flash_setup"
            end

        elseif st.phase == "announce_flash_setup" then
            -- Matches GBA CharSelectMp_TaskShowTeam (1-frame MODE_1 + TM_AFF_OK restore; no CharSelectMp_UpdateNameAffine).
            st.bg2_text_mode = false
            st.bg2_cx = DISPLAY_CENTER_X
            st.bg2_cy = DISPLAY_CENTER_Y + 5
            ctx:bg_scroll(2, 0, 0)
            ctx:set_dispcnt(DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_1D | DISPCNT_MODE_1)
            ctx:set_bgcnt(2, BGCNT_BG2)
            ctx:bg_load_tilemap(2, TM_AFF_OK, 0x8000, 0xD800, 6, 16, 16)
            st.fade = 16
            st.flash_in_ready = false
            ctx:set_blend(0x3FBF, 0, 16)
            st.timer = 0
            st.phase = "announce_flash_in"

        elseif st.phase == "announce_flash_in" then
            -- Matches GBA CharSelectMp_TaskFadeInTeam: re-enable WIN0 + BLDCNT=0x3FBF on entry, then fade 16 -> 0.
            if not st.flash_in_ready then
                st.flash_in_ready = true
                st.fade = 16
                ctx:set_win(0, 0, DISPLAY_WIDTH, 0, DISPLAY_HEIGHT, 0x3F, 0x1F)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_blend(0x3FBF, 0, 16)
            elseif st.fade > 0 then
                st.fade = st.fade - 1
                ctx:set_blend(0x3FBF, 0, st.fade)
            else
                ctx:set_blend(0, 0, 0)
                ctx:set_dispcnt(ctx:get_dispcnt() & (~DISPCNT_WIN0_ON))
                st.phase = "announce_team"
            end

        elseif st.phase == "announce_team" then
            -- Matches GBA CharSelectMp_TaskAnnounceTeam.
            local leader = roster[st.leader_idx]
            local partner = roster[st.partner_idx]
            if st.timer == 0 and leader then
                safe_char_sound(leader.id, "voice.announcer_1")
            elseif st.team_size >= 2 then
                if st.timer == 60 then
                    safe_play_cue("voice.announcer.and")
                elseif st.timer == 90 and partner then
                    safe_char_sound(partner.id, "voice.announcer_2")
                end
            end
            st.timer = st.timer + 1
            local wait_frames = (st.team_size == 1) and math.min(confirm_delay, 60) or confirm_delay
            if input_confirm() or input_start() or st.timer >= wait_frames then
                st.fade = 0
                ctx:set_win(0, 0, DISPLAY_WIDTH, 0, DISPLAY_HEIGHT, 0x3F, 0x1F)
                ctx:set_dispcnt(ctx:get_dispcnt() | DISPCNT_WIN0_ON)
                ctx:set_blend(0x3FFF, 0, 0)
                st.phase = "fade_out_confirm"
            end

        elseif st.phase == "fade_out_confirm" then
            -- Matches GBA CharSelectMp_TaskFadeOutTeam.
            if st.fade <= 16 then
                ctx:set_blend(0x3FFF, 0, st.fade)
                st.fade = st.fade + 1
            elseif st.fade == 17 then
                ctx:set_blend(0x3FFF, 0, 16)
                st.fade = 18
            else
                local leader = roster[st.leader_idx]
                local partner = roster[st.partner_idx]
                if leader and partner then
                    ctx:confirm_team(leader.id, partner.id, "mp")
                end
                ctx:close()
                return
            end
        end

        ctx:bg_scroll(0, math.floor(st.bg0_scroll_x), 0)
        ctx:bg_scroll(1, math.floor(st.bg1_scroll_x), st.bg1_scroll_y or -22)
        if st.bg2_text_mode then
            ctx:bg_scroll(2, math.floor(st.bg2_scroll_x), st.bg2_scroll_y or -22)
        else
            update_bg2_affine(ctx, st.angle, 256, math.floor(st.bg2_cx), math.floor(st.bg2_cy))
        end

        local lang = get_language()
        local header_anim = HEADER_ANIM_BY_LANG[lang] or ANIMATION_HEADER_EN
        local header_colors = HEADER_COLORS_BY_LANG[lang] or HEADER_COLORS_BY_LANG[1]
        local leader = roster[st.leader_idx]
        local partner = roster[st.partner_idx]

        local is_leader_phase = (st.phase == "select_leader" or st.phase == "slide_leader_out"
            or st.phase == "slide_leader_in")
        local is_partner_phase = (st.phase == "slide_to_partner" or st.phase == "select_partner"
            or st.phase == "slide_partner_out" or st.phase == "slide_partner_in"
            or st.phase == "back_to_leader" or st.phase == "confirm_setup"
            or st.phase == "confirm_converge" or st.phase == "confirm_flash_out"
            or st.phase == "announce_flash_setup")

        -- Portraits
        if is_leader_phase then
            draw_portrait(ctx, leader, st.leader_x, portrait_y, 0x40, false, false, "p1", nil)
            if st.phase == "select_leader" and leader and st.taken_ids[leader.id] then
                ctx:draw_gba_sprite(ANIMATION_CROSS, 0, math.floor(st.leader_x), portrait_y, {
                    oam_flags = 0, key = "cross", static_frame = true, colors = "charselect_header_backdrop",
                })
            end
            draw_wheel_strip(ctx, st, cfg, st.leader_idx, nil)
        elseif is_partner_phase then
            draw_portrait(ctx, leader, st.leader_x, portrait_y, 0x40, false, false, "p1", nil)
            draw_portrait(ctx, partner, st.partner_x, portrait_y, 0x80, true, false, "p2", nil)
            if st.phase == "select_partner" and partner and st.taken_ids[partner.id] then
                ctx:draw_gba_sprite(ANIMATION_CROSS, 0, math.floor(st.partner_x), portrait_y, {
                    oam_flags = 0, key = "cross", static_frame = true, colors = "charselect_header_backdrop",
                })
            end
            draw_wheel_strip(ctx, st, cfg, st.partner_idx, st.leader_idx)
        else
            if st.team_size == 1 or count <= 1 then
                draw_portrait(ctx, leader, DISPLAY_CENTER_X, portrait_y, 0x40, false, true, "p1", nil)
            else
                local pair_poses = (leader and partner and leader.id ~= partner.id
                    and leader.unlocked and partner.unlocked
                    and has_vanilla_portrait(leader) and has_vanilla_portrait(partner))
                    and VANILLA_PAIR_POSES[leader.id .. ":" .. partner.id] or nil
                if pair_poses then
                    draw_portrait(ctx, leader, DISPLAY_CENTER_X, portrait_y, 0x40, false, true, "p1", pair_poses[leader.id])
                    draw_portrait(ctx, partner, DISPLAY_CENTER_X, portrait_y, 0x80, true, true, "p2", pair_poses[partner.id])
                else
                    draw_portrait(ctx, leader, st.leader_x, portrait_y, 0x40, false, true, "p1", nil)
                    draw_portrait(ctx, partner, st.partner_x, portrait_y, 0x80, true, true, "p2", nil)
                end
            end
        end

        -- Header
        ctx:draw_gba_sprite(ANIMATION_HEADER_BG, 0, DISPLAY_CENTER_X, header_y, {
            oam_flags = 0x40, flip_h = true, key = "hdr_l", static_frame = true,
            colors = "charselect_header_backdrop",
        })
        ctx:draw_gba_sprite(ANIMATION_HEADER_BG, 0, DISPLAY_CENTER_X, header_y, {
            oam_flags = 0x40, flip_h = false, key = "hdr_r", static_frame = true,
            colors = "charselect_header_backdrop",
        })
        if is_leader_phase then
            st.drew_team_banner = false
            ctx:draw_gba_sprite(header_anim, 0, DISPLAY_CENTER_X, header_y, {
                oam_flags = 0, key = "hdr_txt", static_frame = true, colors = header_colors,
            })
        elseif is_partner_phase then
            st.drew_team_banner = false
            ctx:draw_gba_sprite(header_anim, 1, DISPLAY_CENTER_X, header_y, {
                oam_flags = 0, key = "hdr_txt", static_frame = true, colors = header_colors,
            })
        else
            local team_info = st.team_info or (leader and partner and get_team_info(leader.id, partner.id))
            local drew_banner = false
            if team_info and team_info.team_banner then
                local ba, bv = unpack_anim(team_info.team_banner, nil, 0)
                if ba then
                    drew_banner = ctx:draw_gba_sprite(ba, bv, DISPLAY_CENTER_X, header_y, {
                        oam_flags = 0, key = "hdr_txt", static_frame = true,
                    }) == true
                end
            end
            st.drew_team_banner = drew_banner
            if not drew_banner then
                local use_custom_txt = resolve_custom_team_text(leader, partner, team_info)
                if not use_custom_txt then
                    draw_team_desc(ctx, lang, leader, partner, DISPLAY_CENTER_X, header_y)
                end
            end
        end

        -- Nametags
        if is_leader_phase then
            draw_nametag(ctx, leader, st.leader_nt_x, st.leader_nt_y, lang, "p1_nt")
        elseif is_partner_phase then
            draw_nametag(ctx, leader, st.leader_nt_x, st.leader_nt_y, lang, "p1_nt")
            draw_nametag(ctx, partner, st.partner_nt_x, st.partner_nt_y, lang, "p2_nt")
        else
            if st.team_size == 1 or count <= 1 then
                draw_nametag(ctx, leader, DISPLAY_CENTER_X, nametag_y, lang, "p1_nt")
            else
                ctx:draw_gba_sprite(ANIMATION_COMBINED_NAMETAG_BG, 0, DISPLAY_CENTER_X, nametag_y, {
                    oam_flags = 0x40, flip_h = false, key = "cnt_l", static_frame = true,
                    colors = "charselect_header_backdrop",
                })
                ctx:draw_gba_sprite(ANIMATION_COMBINED_NAMETAG_BG, 0, DISPLAY_CENTER_X, nametag_y, {
                    oam_flags = 0x40, flip_h = true, key = "cnt_r", static_frame = true,
                    colors = "charselect_header_backdrop",
                })
                local is_jp = (lang == 0)
                local pair_key = (leader and partner) and (leader.id .. ":" .. partner.id) or ""
                local pos = (is_jp and COMBINED_NT_X_JP[pair_key]) or (not is_jp and COMBINED_NT_X_EN[pair_key])
                local lx = pos and pos[1] or 82
                local ax = pos and pos[2] or DISPLAY_CENTER_X
                local px = pos and pos[3] or 158
                ctx:draw_gba_sprite(ANIMATION_NAMETAG_JP, 5, ax, nametag_y, {
                    oam_flags = 0, key = "cnt_amp", static_frame = true,
                    colors = "charselect_nametag_names_jp",
                })
                if leader and leader.def and leader.def.ui then
                    local la, lv = unpack_anim(get_nametag_ref(leader), nil, 0)
                    if la then
                        if is_jp and la == "charselect_nametag_names" then la = "charselect_nametag_names_jp" end
                        draw_nametag_text_sprite(ctx, la, lv, lx, nametag_y, "cnt_p1")
                    end
                end
                if partner and partner.def and partner.def.ui then
                    local pa, pv = unpack_anim(get_nametag_ref(partner), nil, 0)
                    if pa then
                        if is_jp and pa == "charselect_nametag_names" then pa = "charselect_nametag_names_jp" end
                        draw_nametag_text_sprite(ctx, pa, pv, px, nametag_y, "cnt_p2")
                    end
                end
            end
        end

        -- Selection arrows
        if prev_phase == "select_leader" or prev_phase == "select_partner" then
            local cx = (prev_phase == "select_partner") and 180 or DISPLAY_CENTER_X
            local bob = math.floor(st.arrow_bob)
            ctx:draw_gba_sprite(ANIMATION_ARROW, 0, cx + arrow_offset + bob, arrow_y, {
                oam_flags = 0xFFC0, flip_h = false, key = "arrow_r", static_frame = true,
                colors = "charselect_arrow",
            })
            ctx:draw_gba_sprite(ANIMATION_ARROW, 0, cx - arrow_offset - bob, arrow_y, {
                oam_flags = 0xFFC0, flip_h = true, key = "arrow_l", static_frame = true,
                colors = "charselect_arrow",
            })
        end
    end,

    draw = function(ctx, hud)
        if hud == nil then return end
        local st = ctx.state
        local cfg = ctx.config or {}
        local header_y = tonumber(cfg.header_y) or 17
        local nametag_y = tonumber(cfg.nametag_y) or 145
        local roster = st.roster or {}
        local leader = roster[st.leader_idx]
        local partner = roster[st.partner_idx]

        local w = hud.width or DISPLAY_WIDTH
        local h = hud.height or DISPLAY_HEIGHT
        local pillar = (ctx.menu_pillarbox ~= false)
        local scale_x, scale_y, ox
        if pillar then
            scale_y = (h > DISPLAY_HEIGHT) and (h / DISPLAY_HEIGHT) or 1.0
            scale_x = scale_y
            ox = (w - DISPLAY_WIDTH * scale_x) * 0.5
        else
            scale_x = w / DISPLAY_WIDTH
            scale_y = h / DISPLAY_HEIGHT
            ox = 0.0
        end
        local fh = hud.font_height or 8

        local fade_t = 0
        local white_fade = false
        if st.phase == "announce_flash_in" or st.phase == "confirm_flash_out" or st.phase == "announce_flash_setup" then
            fade_t = math.max(0, math.min(1, (st.fade or 0) / 16.0))
            white_fade = true
        elseif st.phase == "fade_out_confirm" then
            fade_t = math.max(0, math.min(1, (st.fade or 0) / 16.0))
        end
        local function faded_rgb(r, g, b)
            if white_fade then
                return hud:rgb(math.floor(r + (255 - r) * fade_t), math.floor(g + (255 - g) * fade_t), math.floor(b + (255 - b) * fade_t))
            end
            local inv = 1.0 - fade_t
            return hud:rgb(math.floor(r * inv), math.floor(g * inv), math.floor(b * inv))
        end

        local desc_col = faded_rgb(255, 255, 255)
        local out_col = faded_rgb(16, 20, 48)
        local is_leader_phase = (st.phase == "select_leader" or st.phase == "slide_leader_out"
            or st.phase == "slide_leader_in")
        local is_partner_phase = (st.phase == "slide_to_partner" or st.phase == "select_partner"
            or st.phase == "slide_partner_out" or st.phase == "slide_partner_in"
            or st.phase == "back_to_leader" or st.phase == "confirm_setup"
            or st.phase == "confirm_converge" or st.phase == "confirm_flash_out"
            or st.phase == "announce_flash_setup")

        local function draw_missing_nametag_text(entry, gx, gy)
            if not entry or not entry.unlocked or not entry.def then return end
            local anim = unpack_anim(get_nametag_ref(entry), nil, 0)
            if anim then return end
            local label = get_char_name(entry)
            if type(label) ~= "string" or label == "" then return end
            local nw = math.floor(64 * scale_x)
            local nx = math.floor(ox + gx * scale_x - nw * 0.5)
            local ny = math.floor(gy * scale_y - fh * 0.5)
            hud:draw_text(nx, ny, label, { color = desc_col, outline = out_col, align = "center", width = nw })
        end

        if is_leader_phase then
            draw_missing_nametag_text(leader, st.leader_nt_x, st.leader_nt_y)
            return
        elseif is_partner_phase then
            draw_missing_nametag_text(leader, st.leader_nt_x, st.leader_nt_y)
            draw_missing_nametag_text(partner, st.partner_nt_x, st.partner_nt_y)
            return
        elseif st.team_size == 1 or #roster <= 1 then
            draw_missing_nametag_text(leader, DISPLAY_CENTER_X, nametag_y)
        else
            draw_missing_nametag_text(leader, 82, nametag_y)
            draw_missing_nametag_text(partner, 158, nametag_y)
        end

        local team_info = st.team_info or (leader and partner and get_team_info(leader.id, partner.id))
        local use_custom, tname, tdesc = resolve_custom_team_text(leader, partner, team_info)
        if not use_custom then return end

        local title_col = faded_rgb(255, 232, 80)
        local box_w = math.floor(224 * scale_x)
        local bx = math.floor(ox + 8 * scale_x)
        if tname and not st.drew_team_banner then
            local ty = math.floor(header_y * scale_y - fh * 0.5)
            hud:draw_text(bx, ty, tname, { color = title_col, outline = out_col, align = "center", width = box_w })
        end
        if tdesc then
            local _, dh = hud:measure_text(tdesc, { wrap = box_w })
            local dy = math.floor((nametag_y - 13) * scale_y - dh)
            hud:draw_text(bx, dy, tdesc, { color = desc_col, outline = out_col, align = "center", wrap = box_w, width = box_w })
        end
    end,

    destroy = function(ctx)
        if ctx.valid then
            ctx:set_dispcnt(ctx:get_dispcnt() & (~DISPCNT_WIN0_ON))
            ctx:set_blend(0, 0, 0)
        end
    end,
}
