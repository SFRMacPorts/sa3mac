#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "lib/m4a/m4a.h"
#include "stage_entry.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/color_store.h"
#include "platform/shared/controls_bridge.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_rules_api.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/sa3_ui_assets.h"
#include "platform/shared/sprite_store.h"

#include "lauxlib.h"

/*
 * Options & Record Screens Lua Bridge (mod_lua_screens_opts.c).
 *
 * Exposes small, read/write engine helpers onto `sa3.ui` for:
 *   - data/lua/screens/options.lua
 *   - data/lua/screens/sound_test.lua
 *   - data/lua/screens/language_select.lua
 *   - data/lua/screens/name_entry.lua
 *   - data/lua/screens/time_record.lua
 *   - data/lua/screens/vs_record.lua
 */

#define SOUND_TEST_GAME_ENTRIES 123
#define SOUND_TEST_MAX_ENTRIES  999

typedef struct {
    u8 nameSize;
    u8 name[32];
    u8 filler21[7];
} OptsSongName;

extern ColorBits kOptionsMenuBackdropPalette[256];
extern ColorBits kSoundTestSongNamePalette[16];
extern u16 kSoundTestTrackIds[124];
extern const OptsSongName kSoundTestTrackTitles[SOUND_TEST_GAME_ENTRIES];

static int SoundTestEntryCount(void)
{
    int count = SOUND_TEST_GAME_ENTRIES + ModAudio_ModCueCount();
    return (count > SOUND_TEST_MAX_ENTRIES) ? SOUND_TEST_MAX_ENTRIES : count;
}

static u16 SoundTestSongId(int index)
{
    s32 cue;
    if (index < 0 || index >= SoundTestEntryCount()) {
        return 0xFFFF;
    }
    if (index < SOUND_TEST_GAME_ENTRIES) {
        cue = ModAudio_FindCueByRomIndex(kSoundTestTrackIds[index]);
    } else {
        cue = ModAudio_ModCueAt(index - SOUND_TEST_GAME_ENTRIES);
    }
    return (cue == MOD_AUDIO_NO_CUE) ? 0xFFFF : (u16)cue;
}

static int Ui_OptionsInitAssets(lua_State *L)
{
    (void)L;
    Colors_FillRows("options", kOptionsMenuBackdropPalette, 0, ARRAY_COUNT(kOptionsMenuBackdropPalette));
    SpriteStore_PictureAnim("options/display_row", gSa3OptionsDisplayPicture, 0, 0, "");
    SpriteStore_PictureAnim("options/mods_row", gSa3OptionsModsPicture, 0, 0, "");
    return 0;
}

static int Ui_OptionsFillSoundTestPal(lua_State *L)
{
    (void)L;
    Colors_FillRows("options", kSoundTestSongNamePalette, 0xF0, 0x10);
    return 0;
}

static int Ui_OptionsOverlay(lua_State *L)
{
    const char *action = luaL_checkstring(L, 1);
    if (strcmp(action, "set_slide_offset") == 0) {
        OverlayMenu_SetEmbeddedSlideOffset((s16)luaL_optinteger(L, 2, 0));
        return 0;
    }
    if (strcmp(action, "button_enter") == 0) {
        OverlayMenu_OnButtonConfigEnter();
        return 0;
    }
    if (strcmp(action, "button_exit") == 0) {
        OverlayMenu_OnButtonConfigExit();
        return 0;
    }
    if (strcmp(action, "button_is_open") == 0) {
        lua_pushboolean(L, OverlayMenu_IsEmbeddedButtonConfig() ? 1 : 0);
        return 1;
    }
    if (strcmp(action, "button_consume_exit") == 0) {
        lua_pushboolean(L, OverlayMenu_ConsumeButtonConfigExitRequest() ? 1 : 0);
        return 1;
    }
    if (strcmp(action, "display_enter") == 0) {
        OverlayMenu_OnDisplayConfigEnter();
        return 0;
    }
    if (strcmp(action, "display_exit") == 0) {
        OverlayMenu_OnDisplayConfigExit();
        return 0;
    }
    if (strcmp(action, "display_consume_exit") == 0) {
        lua_pushboolean(L, OverlayMenu_ConsumeDisplayConfigExitRequest() ? 1 : 0);
        return 1;
    }
    if (strcmp(action, "mods_enter") == 0) {
        OverlayMenu_OnModsConfigEnter();
        return 0;
    }
    if (strcmp(action, "mods_exit") == 0) {
        OverlayMenu_OnModsConfigExit();
        return 0;
    }
    if (strcmp(action, "mods_consume_exit") == 0) {
        lua_pushboolean(L, OverlayMenu_ConsumeModsConfigExitRequest() ? 1 : 0);
        return 1;
    }
    return luaL_error(L, "sa3.ui.options_overlay: unknown action '%s'", action);
}

static int Ui_SoundTest(lua_State *L)
{
    const char *action = luaL_checkstring(L, 1);
    if (strcmp(action, "count") == 0) {
        lua_pushinteger(L, SoundTestEntryCount());
        return 1;
    }
    if (strcmp(action, "meter") == 0) {
        u16 m = ModAudio_SoundTestMeter();
        if (m > 0x80) {
            m = 0x80;
        }
        lua_pushinteger(L, m);
        return 1;
    }
    if (strcmp(action, "name") == 0) {
        int idx = (int)luaL_checkinteger(L, 2);
        if (idx < 0 || idx >= SoundTestEntryCount()) {
            lua_pushstring(L, "");
            lua_pushboolean(L, 0);
            return 2;
        }
        if (idx < SOUND_TEST_GAME_ENTRIES) {
            u8 len = kSoundTestTrackTitles[idx].nameSize;
            if (len > sizeof(kSoundTestTrackTitles[idx].name)) {
                len = (u8)sizeof(kSoundTestTrackTitles[idx].name);
            }
            lua_pushlstring(L, (const char *)kSoundTestTrackTitles[idx].name, (size_t)len);
            lua_pushboolean(L, 0);
            return 2;
        }
        s32 cue = ModAudio_ModCueAt(idx - SOUND_TEST_GAME_ENTRIES);
        const char *name = (cue != MOD_AUDIO_NO_CUE) ? ModAudio_CueName(cue) : "";
        lua_pushstring(L, name ? name : "");
        lua_pushboolean(L, 1);
        return 2;
    }
    if (strcmp(action, "play") == 0) {
        int idx = (int)luaL_checkinteger(L, 2);
        u16 id = SoundTestSongId(idx);
        if (id != 0xFFFF) {
            m4aSongNumStart(id);
        }
        return 0;
    }
    if (strcmp(action, "stop") == 0) {
        int idx = (int)luaL_checkinteger(L, 2);
        u16 id = SoundTestSongId(idx);
        if (id != 0xFFFF) {
            m4aSongNumStop(id);
        }
        return 0;
    }
    if (strcmp(action, "is_playing") == 0) {
        int idx = (int)luaL_checkinteger(L, 2);
        u16 id = SoundTestSongId(idx);
        lua_pushboolean(L, (id != 0xFFFF && ModAudio_IsPlaying(id)) ? 1 : 0);
        return 1;
    }
    return luaL_error(L, "sa3.ui.sound_test: unknown action '%s'", action);
}

static int Ui_OptionsSaveAction(lua_State *L)
{
    const char *action = luaL_checkstring(L, 1);
    ModLua_DenyInAudioScope(L, "sa3.ui.options_save_action");
    if (strcmp(action, "delete_active") == 0) {
        ModSave_DeleteActive(ACTIVE_SAVE_PTR->playerId);
        return 0;
    }
    if (strcmp(action, "commit_name") == 0) {
        if (ACTIVE_SAVE_PTR->playerId == 0) {
            s32 nextRng = (s32)((u32)gRngState * 0x196225u + 0x3C6EF35Fu);
            gRngState = nextRng;
            ACTIVE_SAVE_PTR->playerId = (u32)nextRng;
        }
        SaveGame_WriteIfChanged();
        return 0;
    }
    if (strcmp(action, "sync_save") == 0) {
        SaveGame_WriteIfChanged();
        return 0;
    }
    if (strcmp(action, "has_custom_languages") == 0) {
        lua_pushboolean(L, ModLanguages_HasCustom() ? 1 : 0);
        return 1;
    }
    if (strcmp(action, "sync_lang_from_slot") == 0) {
        u8 slot = (u8)luaL_checkinteger(L, 2);
        ModLanguages_SyncFromSlot(slot);
        return 0;
    }
    if (strcmp(action, "advance_rng") == 0) {
        s32 r = LCG_NEXT_U32();
        for (s16 n = (s16)(r & 0xF); n != 0; n--) {
            r = LCG_NEXT_U32();
        }
        gRngState = r;
        return 0;
    }
    return luaL_error(L, "sa3.ui.options_save_action: unknown action '%s'", action);
}

static int Ui_TimeRecordIcon(lua_State *L)
{
    int charIdx = (int)luaL_checkinteger(L, 1);
    int lang = (int)luaL_optinteger(L, 2, 1);
    int charCount = ModChar_GetCount();
    if (charIdx < 0 || charIdx >= charCount) {
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushinteger(L, 32);
        lua_pushinteger(L, charCount);
        return 4;
    }
    s16 iconAnim = 0;
    u16 iconVar = 0;
    s16 wJp = 32;
    s16 wEn = 32;
    if (!ModChar_TimeRecordIcon(charIdx, &iconAnim, &iconVar, &wJp, &wEn)) {
        ModChar_LifeIcon(charIdx, &iconAnim, &iconVar);
    }
    if (lang == 0 && iconAnim == 1105 && iconVar >= 3 && iconVar <= 7) {
        iconAnim = 1036;
        iconVar = (u16)(iconVar + 7);
    } else if (lang != 0 && iconAnim == 1036 && iconVar >= 10 && iconVar <= 14) {
        iconAnim = 1105;
        iconVar = (u16)(iconVar - 7);
    }
    lua_pushinteger(L, iconAnim);
    lua_pushinteger(L, iconVar);
    lua_pushinteger(L, (lang == 0) ? wJp : wEn);
    lua_pushinteger(L, charCount);
    return 4;
}

static int Ui_GbaBgScrollGet(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 1);
    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "sa3.ui.gba_bg_scroll_get: bg must be 0..3");
    }
    lua_pushinteger(L, (s16)gBgScrollShadow[bg][0]);
    lua_pushinteger(L, (s16)gBgScrollShadow[bg][1]);
    return 2;
}

void ModLuaScreensOpts_Install(lua_State *L)
{
    /* Stack top: plain `sa3` table (before sealing). */
    lua_getfield(L, -1, "ui");
    if (lua_istable(L, -1)) {
        static const luaL_Reg kUiOpts[] = {
            { "options_init_assets", Ui_OptionsInitAssets },
            { "options_fill_sound_test_pal", Ui_OptionsFillSoundTestPal },
            { "options_overlay", Ui_OptionsOverlay },
            { "sound_test", Ui_SoundTest },
            { "options_save_action", Ui_OptionsSaveAction },
            { "time_record_icon", Ui_TimeRecordIcon },
            { "gba_bg_scroll_get", Ui_GbaBgScrollGet },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kUiOpts, 0);
    }
    lua_pop(L, 1);
}
