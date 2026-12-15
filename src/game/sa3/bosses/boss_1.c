#include "global.h"
#include "core.h"
#include "platform/shared/mod_bosses.h"

Task *CreateEggHammerTankIII(u8 *param0, s32 worldX, s32 worldY)
{
    if (ModBosses_Has("boss_1")) {
        return ModBosses_Spawn("boss_1", worldX, worldY, param0);
    }
    return NULL;
}
