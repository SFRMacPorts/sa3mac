#include "global.h"
#include "core.h"
#include "flags.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_stage_fx.h"

/*
 * Stage background palette cycling task (Step 4A-2).
 *
 * The hard-coded C palette-cycling loop (kBgPaletteAnimDefCounts / kBgPaletteAnimSets)
 * has been moved into Lua (`data/lua/stage_fx/palettes.lua`) on `sa3.stage_fx`.
 * This thin task simply drives the per-frame Lua callback while the stage runs.
 */

typedef struct BgPaletteAnimState {
    u8 pad00;
    u8 slot;
} BgPaletteAnimState;

void BgPaletteAnim_TaskUpdate(void);
void BgPaletteAnim_OnDestroy(TaskNode *);

void BgPaletteAnim_TaskUpdate(void)
{
    BgPaletteAnimState *mgr = TASK_PAYLOAD(gRunningTask);
    ModStageFx_OnPaletteUpdate(mgr->slot);
}

/* Created when entering any stage (except Sonic Factory & Chao Playground). */
void BgPaletteAnim_Create(u8 animSet)
{
    BgPaletteAnimState *mgr;

    mgr = TASK_PAYLOAD(Tasks_Spawn(BgPaletteAnim_TaskUpdate, sizeof(BgPaletteAnimState), 0x2100U, 0U, BgPaletteAnim_OnDestroy));
    mgr->pad00 = 0;
    mgr->slot = animSet;
    ModStageFx_OnPaletteInit(animSet);
}

void BgPaletteAnim_OnDestroy(TaskNode *t) { (void)t; }
