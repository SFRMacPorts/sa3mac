#!/usr/bin/env python3
"""Cross-check exported C Lua bindings in src/platform/shared/mod_lua*.c against docs/types/*.lua.

Exits 0 iff every exported C function, method, field, constant, and schema key is typed
in docs/types/*.lua and .luarc.json is valid.
"""

from __future__ import annotations

import glob
import json
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHARED = ROOT / "src" / "platform" / "shared"
LUA_SAVE_INIT = ROOT / "data" / "lua" / "save" / "init.lua"
TYPES_DIR = ROOT / "docs" / "types"
LUARC = ROOT / ".luarc.json"


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def read_glob(pattern: str) -> str:
    """Read and concatenate all C source files matching `pattern` in `src/platform/shared/`."""
    paths = sorted(SHARED.glob(pattern))
    if not paths:
        raise RuntimeError(f"Could not find any files matching {SHARED / pattern}")
    return "\n".join(read_text(p) for p in paths)


def extract_lual_reg(text: str, var_name: str) -> set[str]:
    """Extract all non-metamethod entry names from a `static const luaL_Reg <var_name>[] = { ... };`."""
    m = re.search(
        rf"static\s+const\s+luaL_Reg\s+{re.escape(var_name)}\s*\[\s*\]\s*=\s*\{{(.*?)\}};",
        text,
        re.S,
    )
    if not m:
        raise RuntimeError(f"Could not find luaL_Reg {var_name}")
    names = set(re.findall(r'\{\s*"([^"]+)"\s*,\s*\w+\s*\}', m.group(1)))
    return {n for n in names if not n.startswith("__")}


def extract_function_body(text: str, func_name: str) -> str:
    """Extract the body of a C function by matching braces from its definition."""
    m = re.search(
        rf"^(?:static\s+)?(?:int|void|bool32)\s+{re.escape(func_name)}\s*\([^)]*\)\s*\{{",
        text,
        re.M,
    )
    if not m:
        raise RuntimeError(f"Could not find C function {func_name}")
    start = m.end() - 1
    depth = 0
    i = start
    while i < len(text):
        ch = text[i]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[start : i + 1]
        i += 1
    raise RuntimeError(f"Unclosed braces in C function {func_name}")


def extract_strcmp_keys(body: str, var_pattern: str = r"k", allow_empty: bool = False) -> set[str]:
    """Extract string keys compared via `strcmp(<var>, "key") == 0`."""
    keys = set(re.findall(rf'strcmp\s*\(\s*{var_pattern}\s*,\s*"([^"]+)"\s*\)\s*==\s*0', body))
    if not allow_empty and not keys:
        raise RuntimeError(f"Expected strcmp keys for var {var_pattern!r}, found none")
    return keys


def extract_string_array(text: str, var_name: str) -> set[str]:
    """Extract string literals from `static const char *const <var_name>[...] = { ... };`."""
    m = re.search(
        rf"static\s+const\s+char\s+\*const\s+{re.escape(var_name)}\s*\[[^\]]*\]\s*=\s*\{{(.*?)\}};",
        text,
        re.S,
    )
    if not m:
        raise RuntimeError(f"Could not find string array {var_name}")
    return set(re.findall(r'"([^"]+)"', m.group(1)))


def extract_struct_first_strings(text: str, var_name: str) -> set[str]:
    """Extract the first string literal of each brace-enclosed initializer in a static const struct array."""
    m = re.search(
        rf"static\s+const\s+(?:struct\s*\{{[^}}]*\}}|\w+)\s+{re.escape(var_name)}\s*\[[^\]]*\]\s*=\s*\{{(.*?)\n\}};",
        text,
        re.S,
    )
    if not m:
        raise RuntimeError(f"Could not find struct array {var_name}")
    return set(re.findall(r'\{\s*"([^"]+)"\s*,', m.group(1)))


def extract_content_verbs(mod_content_text: str) -> set[str]:
    """Extract the standard content registry verbs installed by Content_InstallVerbs."""
    body = extract_function_body(mod_content_text, "Content_InstallVerbs")
    return set(re.findall(r'\{\s*"([^"]+)"\s*,\s*Verb_\w+\s*\}', body))


def extract_lua_save_bindings(save_init_text: str) -> tuple[set[str], set[str]]:
    """Extract exported Sa3Save and Sa3SaveNamespace symbols from data/lua/save/init.lua."""
    save_syms: set[str] = set()
    save_syms.update(re.findall(r"^function\s+METHODS\.(\w+)\s*\(", save_init_text, re.M))
    save_syms.update(re.findall(r"^METHODS\.(\w+)\s*=", save_init_text, re.M))

    for tbl_name in ("PROP_GET", "PROP_SET"):
        m = re.search(rf"local\s+{tbl_name}\s*=\s*\{{(.*?)\n\}}", save_init_text, re.S)
        if not m:
            raise RuntimeError(f"Could not find {tbl_name} table in {LUA_SAVE_INIT}")
        save_syms.update(re.findall(r"^\s{4}(\w+)\s*=", m.group(1), re.M))

    ns_m = re.search(r"function\s+METHODS\.namespace\s*\(.*?\nend", save_init_text, re.S)
    if not ns_m:
        raise RuntimeError(f"Could not find METHODS.namespace in {LUA_SAVE_INIT}")
    ns_syms = set(re.findall(r"function\s+ns:(\w+)\s*\(", ns_m.group(0)))
    if not save_syms or not ns_syms:
        raise RuntimeError(f"Failed to extract save bindings from {LUA_SAVE_INIT}")
    return save_syms, ns_syms


def collect_c_bindings() -> dict[str, set[str]]:
    """Collect all expected LuaLS symbols per class directly from C source files."""
    expected: dict[str, set[str]] = defaultdict(set)

    mod_content = read_text(SHARED / "mod_content.c")
    mod_lua = read_text(SHARED / "mod_lua.c")
    mod_api = read_text(SHARED / "mod_lua_api.c")
    mod_api_ext = read_text(SHARED / "mod_lua_api_ext.c")
    mod_audio = read_glob("mod_lua_audio*.c") + "\n" + read_glob("mod_audio*.c")
    mod_content_lua = read_glob("mod_lua_content*.c")
    mod_events = read_text(SHARED / "mod_lua_events.c")
    mod_moves = read_glob("mod_lua_moves*.c")
    mod_states = read_text(SHARED / "mod_lua_states.c")
    mod_ui = read_text(SHARED / "mod_lua_ui.c")
    mod_sp = read_text(SHARED / "mod_special_stage.c")

    verbs = extract_content_verbs(mod_content)

    # --- Root `sa3` table ---
    expected["Sa3"].update({"on", "log", "mod_id", "api_version"})
    expected["Sa3"].update({"player", "rgb", "stage", "camera", "save", "save_store", "storage", "assets", "constants", "none"})
    expected["Sa3"].update({"ui", "input", "audio", "mods", "console", "moves"})
    expected["Sa3"].update({"sprites", "animations", "colors", "looks", "characters"})
    expected["Sa3"].update({"int", "terrain", "partner_ai", "companions"})
    expected["Sa3"].update({"special_stage", "bonus_games", "mp_modes"})
    expected["Sa3"].update(extract_lual_reg(mod_events, "kTop"))

    # --- `sa3.constants` ---
    api_install = extract_function_body(mod_api, "ModLuaApi_Install")
    expected["Sa3Constants"].update(re.findall(r'SetInt\s*\(\s*L\s*,\s*"([^"]+)"', api_install))

    # --- `sa3.int` & `sa3.terrain` ---
    expected["Sa3Int"].update(extract_lual_reg(mod_moves, "kIntFuncs"))
    expected["Sa3Terrain"].update(extract_lual_reg(mod_moves, "kTerrainFuncs"))

    # --- `sa3.stage` ---
    expected["Sa3Stage"].update(extract_lual_reg(mod_api, "kStageMethods"))
    expected["Sa3Stage"].update(extract_lual_reg(mod_api_ext, "kStageMethods"))
    expected["Sa3Stage"].update(extract_strcmp_keys(extract_function_body(mod_api, "Stage_Index"), "k"))
    expected["Sa3Stage"].update(extract_strcmp_keys(extract_function_body(mod_api, "Stage_NewIndex"), "k"))
    expected["Sa3Stage"].update(extract_strcmp_keys(extract_function_body(mod_api_ext, "ModLuaApiExt_StageGet"), "k"))
    expected["Sa3Stage"].update(extract_strcmp_keys(extract_function_body(mod_api_ext, "ModLuaApiExt_StageSet"), "k"))

    # --- `sa3.camera` ---
    expected["Sa3Camera"].update(extract_lual_reg(mod_api_ext, "kCameraMethods"))
    expected["Sa3Camera"].update(extract_strcmp_keys(extract_function_body(mod_api, "Camera_Index"), "k"))
    expected["Sa3Camera"].update(extract_strcmp_keys(extract_function_body(mod_api, "Camera_NewIndex"), "k"))
    expected["Sa3Camera"].update(extract_strcmp_keys(extract_function_body(mod_api_ext, "ModLuaApiExt_CameraGet"), "k"))
    expected["Sa3Camera"].update(extract_strcmp_keys(extract_function_body(mod_api_ext, "ModLuaApiExt_CameraSet"), "k"))

    # --- `sa3.save` & `sa3.save_store` (Lua-authoritative runtime in data/lua/save/init.lua) ---
    save_init = read_text(LUA_SAVE_INIT)
    save_syms, save_ns_syms = extract_lua_save_bindings(save_init)
    expected["Sa3Save"].update(save_syms)
    expected["Sa3SaveStore"].update(save_syms)
    expected["Sa3SaveNamespace"].update(save_ns_syms)

    # --- `sa3.special_stage`, `sa3.bonus_games`, `sa3.mp_modes`, `Sa3SpecialStageContext`, `Sa3SpSprite` ---
    sp_install = extract_function_body(mod_sp, "ModSpecialStage_Install")
    sp_verbs_m = re.search(r"static\s+const\s+struct\s*\{[^}]*\}\s*kVerbs\s*\[\s*\]\s*=\s*\{(.*?)\};", sp_install, re.S)
    if not sp_verbs_m:
        raise RuntimeError("Could not find kVerbs in ModSpecialStage_Install")
    mode_verbs = set(re.findall(r'\{\s*"([^"]+)"\s*,', sp_verbs_m.group(1)))
    expected["Sa3SpecialStage"].update(mode_verbs)
    expected["Sa3SpecialStage"].update({"project", "floor_affine", "spline_eval"})
    expected["Sa3BonusGames"].update(mode_verbs)
    expected["Sa3BonusGames"].add("finish")
    expected["Sa3MpModes"].update(mode_verbs)
    expected["Sa3SpSprite"].update(extract_lual_reg(mod_sp, "kSprMethods"))
    expected["Sa3SpecialStageContext"].update(extract_lual_reg(mod_sp, "kCtxMethods"))
    expected["Sa3SpecialStageContext"].update(extract_strcmp_keys(extract_function_body(mod_sp, "SpCtx_Index"), "k"))

    # --- `Sa3Hud` ---
    expected["Sa3Hud"].update(extract_lual_reg(mod_api, "kHudMethods"))
    expected["Sa3Hud"].update(extract_lual_reg(mod_ui, "kHudMethods"))
    expected["Sa3Hud"].update(extract_strcmp_keys(extract_function_body(mod_api, "Hud_Index"), "k"))

    # --- `sa3.ui`, `Sa3Image`, `Sa3Font`, `sa3.input` ---
    expected["Sa3Ui"].update(extract_lual_reg(mod_ui, "kUi"))
    expected["Sa3Ui"].add("font_height")
    expected["Sa3Image"].update(extract_strcmp_keys(extract_function_body(mod_ui, "Image_Index"), "k"))
    expected["Sa3Font"].update(extract_strcmp_keys(extract_function_body(mod_ui, "Font_Index"), "k"))
    expected["Sa3Input"].update(extract_lual_reg(mod_ui, "kInput"))

    # --- `sa3.storage`, `sa3.assets`, `sa3.mods`, `sa3.console` ---
    expected["Sa3Storage"].update(extract_lual_reg(mod_api, "kStorage"))
    expected["Sa3Assets"].update(extract_lual_reg(mod_api, "kAssets"))
    expected["Sa3Mods"].update(extract_lual_reg(mod_events, "kMods"))
    expected["Sa3Console"].update(extract_lual_reg(mod_events, "kConsole"))

    # --- `sa3.audio`, `sa3.audio.music`, `Sa3AudioHandle`, `Sa3AudioBus` ---
    expected["Sa3Audio"].update(extract_lual_reg(mod_audio, "kAudio"))
    expected["Sa3Audio"].update(verbs)
    expected["Sa3Audio"].update({"master", "music"})
    expected["Sa3AudioMusic"].update(extract_lual_reg(mod_audio, "kMusic"))
    expected["Sa3AudioMusic"].update(extract_strcmp_keys(extract_function_body(mod_audio, "Music_Index"), "key"))
    expected["Sa3AudioMusic"].update(extract_strcmp_keys(extract_function_body(mod_audio, "Music_NewIndex"), "key"))
    expected["Sa3AudioHandle"].update(extract_strcmp_keys(extract_function_body(mod_audio, "Handle_Index"), "key"))
    expected["Sa3AudioHandle"].update(extract_strcmp_keys(extract_function_body(mod_audio, "HandleParam"), "key"))
    expected["Sa3AudioBus"].update(extract_strcmp_keys(extract_function_body(mod_audio, "Bus_Index"), "key"))

    # --- `sa3.animations`, `sa3.colors`, `sa3.looks`, `sa3.sprites`, `Sa3Sprite` ---
    expected["Sa3Animations"].update(verbs)
    expected["Sa3Colors"].update(verbs)
    expected["Sa3Colors"].add("set")
    expected["Sa3Looks"].update(verbs)
    expected["Sa3Sprites"].update(extract_lual_reg(mod_content_lua, "kSprites"))
    expected["Sa3Sprite"].update(extract_lual_reg(mod_content_lua, "kInstMethods"))
    expected["Sa3Sprite"].update(extract_strcmp_keys(extract_function_body(mod_content_lua, "SpriteInst_Index"), "k"))
    expected["Sa3Sprite"].update(extract_strcmp_keys(extract_function_body(mod_content_lua, "SetSpriteField"), "k"))

    # --- `sa3.characters` & character definition schemas ---
    expected["Sa3Characters"].update(verbs)
    expected["Sa3Characters"].update(extract_lual_reg(mod_content_lua, "kCharacters"))
    expected["Sa3CharacterDef"].update(extract_struct_first_strings(mod_content_lua, "kCharFields"))
    expected["Sa3CharacterDef"].update(extract_string_array(mod_content_lua, "kCharOptional"))
    expected["Sa3CharacterDef"].update(extract_string_array(mod_content_lua, "kCharHookNames"))
    expected["Sa3CharacterPhysics"].update(extract_struct_first_strings(mod_content_lua, "kPhysFields"))
    expected["Sa3CharacterAbilities"].update(extract_struct_first_strings(mod_content_lua, "kAbilityFields"))
    expected["Sa3CharacterUi"].update(extract_struct_first_strings(mod_content_lua, "kUiFields"))
    expected["Sa3CharacterColors"].update(extract_struct_first_strings(mod_content_lua, "kColorFields"))
    expected["Sa3CharacterLooks"].update(extract_string_array(mod_content_lua, "kLookNames"))
    expected["Sa3InteractionEntry"].update(extract_string_array(mod_content_lua, "kEntryFields"))

    # --- `sa3.moves` & `Sa3MoveDef` ---
    expected["Sa3Moves"].update(verbs)
    expected["Sa3Moves"].update(extract_lual_reg(mod_states, "kFuncs"))
    expected["Sa3MoveDef"].update(extract_string_array(mod_states, "kMoveFields"))

    # --- `sa3.partner_ai`, `Sa3PartnerAi`, `sa3.companions`, `Sa3Companion` ---
    expected["Sa3PartnerAiRegistry"].update(verbs)
    expected["Sa3PartnerAi"].update(extract_strcmp_keys(extract_function_body(mod_moves, "PartnerAi_Index"), "k"))
    expected["Sa3PartnerAi"].update(extract_strcmp_keys(extract_function_body(mod_moves, "PartnerAi_NewIndex"), "k"))

    expected["Sa3CompanionsRegistry"].update(verbs)
    expected["Sa3Companion"].update(extract_strcmp_keys(extract_function_body(mod_moves, "Companion_Index"), "k"))
    expected["Sa3Companion"].update(extract_strcmp_keys(extract_function_body(mod_moves, "Companion_NewIndex"), "k"))

    # --- `Sa3Player` ---
    expected["Sa3Player"].update(extract_lual_reg(mod_api, "kPlayerMethods"))
    expected["Sa3Player"].update(extract_lual_reg(mod_api_ext, "kPlayerMethods"))
    expected["Sa3Player"].update(extract_lual_reg(mod_moves, "kPlayerMoveMethods"))
    expected["Sa3Player"].update(extract_strcmp_keys(extract_function_body(mod_api, "Player_Index"), "k"))
    expected["Sa3Player"].update(extract_strcmp_keys(extract_function_body(mod_api, "Player_NewIndex"), "k"))
    expected["Sa3Player"].update(extract_strcmp_keys(extract_function_body(mod_api_ext, "ModLuaApiExt_PlayerGet"), "k"))
    # Exclude shield value literals ("normal", "magnet") from PlayerSet key checks
    player_set_body = extract_function_body(mod_api_ext, "ModLuaApiExt_PlayerSet")
    expected["Sa3Player"].update(extract_strcmp_keys(player_set_body, "k"))
    expected["Sa3Player"].update(extract_strcmp_keys(extract_function_body(mod_moves, "ModLuaMoves_PlayerGet"), "k"))
    expected["Sa3Player"].update(extract_strcmp_keys(extract_function_body(mod_moves, "ModLuaMoves_PlayerSet"), "k"))

    return expected


def parse_luals_types() -> dict[str, set[str]]:
    """Parse `docs/types/*.lua` and collect declared fields & methods per class."""
    declared: dict[str, set[str]] = defaultdict(set)
    parents: dict[str, str] = {}

    lua_files = sorted(glob.glob(str(TYPES_DIR / "*.lua")))
    if not lua_files:
        raise RuntimeError(f"No .lua files found in {TYPES_DIR}")

    for file_path in lua_files:
        current_class: str | None = None
        for raw_line in read_text(Path(file_path)).splitlines():
            line = raw_line.strip()
            m_class = re.match(r"^---@class\s+(\w+)(?:\s*:\s*(\w+))?", line)
            if m_class:
                current_class = m_class.group(1)
                declared[current_class]  # ensure key exists
                if m_class.group(2):
                    parents[current_class] = m_class.group(2)
                continue

            m_field = re.match(r"^---@field\s+(?:public\s+|protected\s+|private\s+)?(\w+)\??\s+", line)
            if m_field and current_class:
                declared[current_class].add(m_field.group(1))
                continue

            m_fn = re.match(r"^function\s+(\w+)[:.](\w+)\s*\(", line)
            if m_fn:
                owner, name = m_fn.group(1), m_fn.group(2)
                if owner == "sa3":
                    owner = "Sa3"
                declared[owner].add(name)
                continue

            if line == "" or (not line.startswith("---") and not line.startswith("--")):
                if not line.startswith("local ") and not line.startswith("sa3 ="):
                    current_class = None

    # Resolve class inheritance
    resolved: dict[str, set[str]] = {}
    for cls, members in declared.items():
        all_members = set(members)
        cur = cls
        seen = {cls}
        while cur in parents and parents[cur] not in seen:
            cur = parents[cur]
            seen.add(cur)
            all_members.update(declared.get(cur, set()))
        resolved[cls] = all_members

    return resolved


def check_luarc() -> list[str]:
    errors: list[str] = []
    if not LUARC.exists():
        return [f"Missing {LUARC}"]
    try:
        data = json.loads(read_text(LUARC))
    except json.JSONDecodeError as exc:
        return [f"Invalid JSON in {LUARC}: {exc}"]
    if data.get("runtime.version") != "Lua 5.4":
        errors.append(f".luarc.json: expected runtime.version == 'Lua 5.4', got {data.get('runtime.version')!r}")
    libs = data.get("workspace.library")
    if not isinstance(libs, list) or "docs/types" not in libs:
        errors.append(f".luarc.json: expected 'docs/types' in workspace.library, got {libs!r}")
    return errors


def main() -> int:
    errors = check_luarc()
    expected = collect_c_bindings()
    declared = parse_luals_types()

    total_checked = 0
    for cls in sorted(expected):
        exp_syms = expected[cls]
        got_syms = declared.get(cls, set())
        total_checked += len(exp_syms)
        missing = sorted(exp_syms - got_syms)
        if missing:
            errors.append(f"{cls}: missing {len(missing)} C binding(s) in docs/types/*.lua: {', '.join(missing)}")

    if errors:
        print("LuaLS type sync check FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(
        f"LuaLS type sync check PASSED: {len(expected)} classes/namespaces, "
        f"{total_checked} exported C bindings verified against docs/types/*.lua."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
