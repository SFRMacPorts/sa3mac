#include "global.h"
#include "color.h"
#include "game/special_stage.h"
#include "platform/shared/mod_special_stage.h"

/*
 * Special Stage C Entry Point & Headless Test Bridge.
 *
 * All special-stage gameplay, physics, course objects, Mode-7 floor rendering, HUD,
 * pause handling, and results/retry transitions are implemented in arbitrary Lua code
 * registered on `sa3.special_stage` (vanilla: `data/lua/special_stages/vanilla_special.lua`;
 * mods: `special_stages/<id>.lua` or `sa3.special_stage.add/replace/overwrite`).
 */

/* Referenced by kNewGameOpeningResultPalettes in data_portable.c (new_game_opening). */
const ColorBits kSpecialStageFlashColors[2] = { RGB16(31, 2, 1), RGB16(0, 0, 0) };

void SpecialStage_Create(s16 character, s16 zone, u8 collectedEmeralds)
{
    (void)ModSpecialStage_LaunchFromC(character, zone, collectedEmeralds);
}

bool8 Test_GetSpecialStageStatus(bool8 *outMode2Active, bool8 *outCanPause,
                                 u16 *outBg2PaNonZeroRows, s16 *outSampleBg2Pa)
{
    return ModSpecialStage_GetTestStatus(outMode2Active, outCanPause, outBg2PaNonZeroRows, outSampleBg2Pa);
}

bool8 Test_TriggerSpecialStageLap1Fail(void)
{
    return ModSpecialStage_TriggerTestCmd("lap1_fail");
}

bool8 Test_HasSpecialStageResultScreen(void)
{
    return ModSpecialStage_InResults();
}
