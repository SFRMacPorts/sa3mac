#ifndef GUARD_PLATFORM_SHARED_MOD_SAVE_STORE_H
#define GUARD_PLATFORM_SHARED_MOD_SAVE_STORE_H

/*
 * Deprecated forwarding header: `mod_save_store` has been unified into the
 * Lua-authoritative save system in `mod_save.h` (`data/lua/save/`).
 */

#include "platform/shared/mod_save.h"

#define ModSaveStore_Select          ModSave_Select
#define ModSaveStore_CurrentCampaign ModSave_CurrentCampaign
#define ModSaveStore_CurrentSlot     ModSave_CurrentSlot
#define ModSaveStore_Load            ModSave_Load
#define ModSaveStore_Save            ModSave_Save
#define ModSaveStore_Reset           ModSave_Reset
#define ModSaveStore_GetBookmark     ModSave_GetBookmark
#define ModSaveStore_SetBookmark     ModSave_SetBookmark

#endif /* GUARD_PLATFORM_SHARED_MOD_SAVE_STORE_H */
