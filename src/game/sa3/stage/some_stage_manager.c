#include "global.h"
#include "core.h"
#include "flags.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_stage_fx.h"

/*
 * Stage background palette cycling task (Step 4A-2).
 *
 * The hard-coded C palette-cycling loop (gUnknown_080D5248 / gUnknown_08E2EC98)
 * has been moved into Lua (`data/lua/stage_fx/palettes.lua`) on `sa3.stage_fx`.
 * This thin task simply drives the per-frame Lua callback while the stage runs.
 */

typedef struct SomeStageMgr {
    u8 unk0;
    u8 slot;
} SomeStageMgr;

void Task_8065FAC(void);
void sub_806619C(Task *);

void Task_8065FAC(void)
{
    SomeStageMgr *mgr = TASK_DATA(gCurTask);
    ModStageFx_OnPaletteUpdate(mgr->slot);
}

/* Created when entering any stage (except Sonic Factory & Chao Playground). */
void sub_806611C(u8 arg0)
{
    SomeStageMgr *mgr;

    mgr = TASK_DATA(TaskCreate(Task_8065FAC, sizeof(SomeStageMgr), 0x2100U, 0U, sub_806619C));
    mgr->unk0 = 0;
    mgr->slot = arg0;
    ModStageFx_OnPaletteInit(arg0);
}

void sub_806619C(Task *arg0) { (void)arg0; }
