/*
 * The tables & text store (Phase 3T Step T6, plan/spec/assets.md).
 * Strictly OS-agnostic C99 (ZERO OS or SDL headers).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/notif_text_codec.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/tables_store.h"

/* ======================== Engine Symbols in RAM ======================== */

u8 gUnknown_080D56DC[20] __attribute__((aligned(4)));
u8 gUnknown_080D56F0[52] __attribute__((aligned(4)));
u8 gUnknown_080D5724[8] __attribute__((aligned(4)));
u8 gUnknown_080D572C[16] __attribute__((aligned(4)));
u8 gUnknown_080D573C[16] __attribute__((aligned(4)));
u8 gUnknown_080D574C[16] __attribute__((aligned(4)));
u8 gUnknown_080D575C[36] __attribute__((aligned(4)));
u8 gUnknown_080D5780[64] __attribute__((aligned(4)));
u8 gUnknown_080D57C0[5] __attribute__((aligned(4)));
u8 gUnknown_080D57C5[7] __attribute__((aligned(4)));
u8 gUnknown_080D58CC[20] __attribute__((aligned(4)));
u8 gUnknown_080D58E0[20] __attribute__((aligned(4)));
u8 sBoss7AnimsCockpit[16] __attribute__((aligned(4)));
u8 gUnknown_080D5904[40] __attribute__((aligned(4)));
u8 gUnknown_080D592C[20] __attribute__((aligned(4)));
u8 gUnknown_080D5940[20] __attribute__((aligned(4)));
u8 gUnknown_080D5954[36] __attribute__((aligned(4)));
u8 gUnknown_080D5978[32] __attribute__((aligned(4)));
u8 gUnknown_080D5998[84] __attribute__((aligned(4)));
u8 gUnknown_080D59EC[16] __attribute__((aligned(4)));
u8 gUnknown_080D59FC[24] __attribute__((aligned(4)));
u8 gUnknown_080D5A14[48] __attribute__((aligned(4)));
u8 gUnknown_080D5A44[32] __attribute__((aligned(4)));
u8 gUnknown_080D5A64[8] __attribute__((aligned(4)));
u8 gUnknown_080D5A6C[120] __attribute__((aligned(4)));
u8 gUnknown_080D5AE4[4] __attribute__((aligned(4)));
u8 gUnknown_080D5AE8[14] __attribute__((aligned(4)));
u8 gUnknown_080D5AF6[10] __attribute__((aligned(4)));
u8 gUnknown_080D5B78[16] __attribute__((aligned(4)));
u8 gUnknown_080D5B88[40] __attribute__((aligned(4)));
u8 gUnknown_080D5BB0[40] __attribute__((aligned(4)));
u8 gUnknown_080D5BD8[20] __attribute__((aligned(4)));
u8 gUnknown_080D5BEC[28] __attribute__((aligned(4)));
u8 sBossFinalAnimsHandsLeft[24] __attribute__((aligned(2)));
u8 sBossFinalAnimsHandsRight[24] __attribute__((aligned(2)));
u8 gUnknown_080D5C38[16] __attribute__((aligned(2)));
u8 gUnknown_080D5C48[8] __attribute__((aligned(4)));
u8 gUnknown_080D5C50[20] __attribute__((aligned(4)));
u8 gUnknown_080D5C64[12] __attribute__((aligned(4)));
u8 gUnknown_080D5C70[8] __attribute__((aligned(4)));
u8 gUnknown_080D5C78[8] __attribute__((aligned(4)));
u8 gUnknown_080D5C80[32] __attribute__((aligned(4)));
u8 gUnknown_080D5CA0[4] __attribute__((aligned(4)));
u8 gUnknown_080D5CA4[4] __attribute__((aligned(4)));
u8 sBossExtraAnimsChaosEmeralds[44] __attribute__((aligned(4)));
u8 gUnknown_080D5CD4[56] __attribute__((aligned(4)));
u8 gAnimPatternBossExtraElectricSpark[12] __attribute__((aligned(2)));
u8 gUnknown_080D5D18[8] __attribute__((aligned(4)));
u8 gUnknown_080D5D20[16] __attribute__((aligned(4)));
u8 gUnknown_080D5D30[32] __attribute__((aligned(4)));
u8 gUnknown_080D5D50[20] __attribute__((aligned(4)));
u8 gUnknown_080D5D64[128] __attribute__((aligned(4)));
u8 gUnknown_080D5DE4[128] __attribute__((aligned(4)));
u8 gUnknown_080D5E64[32] __attribute__((aligned(4)));
u8 gUnknown_080D5E84[320] __attribute__((aligned(4)));
u8 gUnknown_080D5FC4[336] __attribute__((aligned(4)));
u8 gUnknown_080CF51C[80] __attribute__((aligned(4)));
u8 gUnknown_080CF56C[24] __attribute__((aligned(4)));
u8 sWindupOffsets[12] __attribute__((aligned(4)));
u8 gUnknown_080CF590[72] __attribute__((aligned(4)));
u8 gUnknown_080CF5D8[96] __attribute__((aligned(4)));
u8 gUnknown_080CF638[72] __attribute__((aligned(4)));
u8 sOamFlags[16] __attribute__((aligned(4)));
u8 gUnknown_080CF690[12] __attribute__((aligned(4)));
u8 sTileInfoBtnPlatforms[44] __attribute__((aligned(4)));
u8 sTileInfoTimerDigits[168] __attribute__((aligned(4)));
u8 gUnknown_080CF770[56] __attribute__((aligned(4)));
u8 gTileInfoAnimals[168] __attribute__((aligned(4)));
u8 sSwitchesPositions[20] __attribute__((aligned(2)));
u8 gUnknown_080CF864[7] __attribute__((aligned(4)));
u8 gUnknown_080CF86B[5];
u8 gUnknown_080CF870[48] __attribute__((aligned(4)));
u8 gUnknown_080CF8A0[4] __attribute__((aligned(4)));
u8 gUnknown_080CF8A4[24] __attribute__((aligned(4)));
u8 gUnknown_080CF8BC[122] __attribute__((aligned(4)));
u8 gUnknown_080CF936[120] __attribute__((aligned(2)));
u8 sFrameCountPerSecond[122] __attribute__((aligned(2)));
u8 gUnknown_080CFA28[22] __attribute__((aligned(4)));
u8 gUnknown_080CFA3E[16] __attribute__((aligned(2)));
u8 gUnknown_080CFA4E[2] __attribute__((aligned(2)));
u8 sBonusLifeIconVariants[8] __attribute__((aligned(4)));
u8 sUfoActs[8] __attribute__((aligned(2)));
u8 gUnknown_080CFBC8[12] __attribute__((aligned(4)));
u8 gUnknown_080CFBD4[36] __attribute__((aligned(4)));
u8 gUnknown_080CFBF8[18] __attribute__((aligned(4)));
u8 gUnknown_080CFC0A[36] __attribute__((aligned(2)));
u8 gUnknown_080CFC2E[18] __attribute__((aligned(2)));
u8 gUnknown_080CFC40[48] __attribute__((aligned(4)));
u8 gUnknown_080CFC70[30] __attribute__((aligned(4)));
u8 gUnknown_080CFC8E[36] __attribute__((aligned(2)));
u8 gUnknown_080CFCB2[30] __attribute__((aligned(2)));
u8 gUnknown_080CFCD0[24] __attribute__((aligned(4)));
u8 gUnknown_080CFCE8[30] __attribute__((aligned(4)));
u8 gUnknown_080CFD06[60] __attribute__((aligned(2)));
u8 gUnknown_080CFD42[30] __attribute__((aligned(2)));
u8 gUnknown_080CFD60[24] __attribute__((aligned(4)));
u8 gUnknown_080CFD78[66] __attribute__((aligned(4)));
u8 gUnknown_080CFDBA[36] __attribute__((aligned(2)));
u8 gUnknown_080CFDDE[18] __attribute__((aligned(2)));
u8 gUnknown_080CFDF0[36] __attribute__((aligned(4)));
u8 gUnknown_080CFE14[18] __attribute__((aligned(4)));
u8 gUnknown_080CFE26[30] __attribute__((aligned(2)));
u8 gUnknown_080CFE44[18] __attribute__((aligned(4)));
u8 gUnknown_080CFE56[24] __attribute__((aligned(2)));
u8 gUnknown_080CFE6E[30] __attribute__((aligned(2)));
u8 gUnknown_080CFE8C[30] __attribute__((aligned(4)));
u8 gUnknown_080CFEAA[30] __attribute__((aligned(2)));
u8 gUnknown_080CFEC8[36] __attribute__((aligned(4)));
u8 gUnknown_080CFEEC[30] __attribute__((aligned(4)));
u8 gUnknown_080CFF0A[24] __attribute__((aligned(2)));
u8 gUnknown_080CFF22[36] __attribute__((aligned(2)));
u8 gUnknown_080CFF46[24] __attribute__((aligned(2)));
u8 gUnknown_080CFF5E[30] __attribute__((aligned(2)));
u8 gUnknown_080CFF7C[18] __attribute__((aligned(4)));
u8 gUnknown_080CFF8E[30] __attribute__((aligned(2)));
u8 gUnknown_080CFFAC[24] __attribute__((aligned(4)));
u8 gUnknown_080CFFC4[18] __attribute__((aligned(4)));
u8 gUnknown_080CFFD6[30] __attribute__((aligned(2)));
u8 gUnknown_080CFFF4[18] __attribute__((aligned(4)));
u8 gUnknown_080D0006[18] __attribute__((aligned(2)));
u8 gUnknown_080D0018[18] __attribute__((aligned(4)));
u8 gUnknown_080D002A[42] __attribute__((aligned(2)));
u8 gUnknown_080D0054[30] __attribute__((aligned(4)));
u8 gUnknown_080D0072[24] __attribute__((aligned(2)));
u8 gUnknown_080D008A[42] __attribute__((aligned(2)));
u8 gUnknown_080D00B4[24] __attribute__((aligned(4)));
u8 gUnknown_080D00CC[18] __attribute__((aligned(4)));
u8 gUnknown_080D00DE[30] __attribute__((aligned(2)));
u8 gUnknown_080D00FC[18] __attribute__((aligned(4)));
u8 gUnknown_080D010E[36] __attribute__((aligned(2)));
u8 gUnknown_080D0132[18] __attribute__((aligned(2)));
u8 gUnknown_080D0144[6] __attribute__((aligned(2)));
u8 gUnknown_080D014C[448] __attribute__((aligned(4)));
u8 gUnknown_080D030C[28] __attribute__((aligned(4)));
u8 gMedalTimes[292] __attribute__((aligned(4)));
u8 gUnknown_080D1B64[12] __attribute__((aligned(4)));
u8 gUnknown_080D1B70[12] __attribute__((aligned(4)));
u8 gUnknown_080D1B7C[12] __attribute__((aligned(4)));
u8 gUnknown_080D1B88[12] __attribute__((aligned(4)));
u8 gUnknown_080D1B94[12] __attribute__((aligned(4)));
u8 gUnknown_080D1BA0[12] __attribute__((aligned(4)));
u8 gUnknown_080D1BAC[12] __attribute__((aligned(4)));
u8 gUnknown_080D1BB8[12] __attribute__((aligned(4)));
u8 gUnknown_080D1BC4[40] __attribute__((aligned(4)));
u8 gUnknown_080D1BEC[10] __attribute__((aligned(4)));
u8 gUnknown_080D1BF6[10] __attribute__((aligned(2)));
u8 gUnknown_080D1E20[16] __attribute__((aligned(4)));
u8 gUnknown_080D1E30[32] __attribute__((aligned(4)));
u8 gUnknown_080D1E50[3] __attribute__((aligned(4)));
u8 gUnknown_080D1E54[48] __attribute__((aligned(4)));
u8 gUnknown_080D1E84[16] __attribute__((aligned(4)));
u8 sTileInfoGekoGeko[24] __attribute__((aligned(4)));
u8 gUnknown_080D1EAC[24] __attribute__((aligned(4)));
u8 gUnknown_080D1EC4[8] __attribute__((aligned(4)));
u8 gUnknown_080D1ECC[24] __attribute__((aligned(4)));
u8 gUnknown_080D1EE4[16] __attribute__((aligned(4)));
u8 gUnknown_080D1EF4[24] __attribute__((aligned(4)));
u8 gUnknown_080D1F0C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F1C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F2C[32] __attribute__((aligned(4)));
u8 gUnknown_080D1F4C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F5C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F6C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F7C[16] __attribute__((aligned(4)));
u8 gUnknown_080D1F8C[32] __attribute__((aligned(4)));
u8 gUnknown_080D1FAC[3] __attribute__((aligned(4)));
u8 gUnknown_080D1FB0[16] __attribute__((aligned(4)));
u8 gUnknown_080D1FC0[16] __attribute__((aligned(4)));
u8 gUnknown_080D1FD0[32] __attribute__((aligned(4)));
u8 gUnknown_080D1FF0[8] __attribute__((aligned(4)));
u8 gUnknown_080D1FF8[12] __attribute__((aligned(4)));
u8 gUnknown_080D2004[16] __attribute__((aligned(4)));
u8 gUnknown_080D2014[16] __attribute__((aligned(4)));
u8 gUnknown_080D2024[16] __attribute__((aligned(4)));
u8 gUnknown_080D2034[16] __attribute__((aligned(4)));
u8 gUnknown_080D2044[40] __attribute__((aligned(4)));
u8 gUnknown_080D20AC[4] __attribute__((aligned(4)));
u8 gUnknown_080D20B0[8] __attribute__((aligned(4)));
u8 gUnknown_080D20B8[12] __attribute__((aligned(4)));
u8 gUnknown_080D20C4[72] __attribute__((aligned(4)));
u8 gUnknown_080D210C[32] __attribute__((aligned(4)));
u8 gUnknown_080D212C[48] __attribute__((aligned(4)));
u8 gUnknown_080D215C[32] __attribute__((aligned(4)));
u8 gUnknown_080D217C[4] __attribute__((aligned(4)));
u8 gUnknown_080D2180[24] __attribute__((aligned(4)));
u8 gUnknown_080D2198[32] __attribute__((aligned(4)));
u8 gUnknown_080D21B8[68] __attribute__((aligned(4)));
u8 gUnknown_080D21FC[68] __attribute__((aligned(4)));
u8 gUnknown_080D2240[68] __attribute__((aligned(4)));
u8 gUnknown_080D2284[68] __attribute__((aligned(4)));
u8 gUnknown_080D22F8[240] __attribute__((aligned(4)));
u8 gUnknown_080D23F4[272] __attribute__((aligned(4)));
u8 gUnknown_080D2504[272] __attribute__((aligned(4)));
u8 gUnknown_080D2614[68] __attribute__((aligned(4)));
u8 gUnknown_080D2658[68] __attribute__((aligned(4)));
u8 gUnknown_080D269C[204] __attribute__((aligned(4)));
u8 gUnknown_080D2768[204] __attribute__((aligned(4)));
u8 gUnknown_080D287C[408] __attribute__((aligned(4)));
u8 gUnknown_080D2A14[408] __attribute__((aligned(4)));
u8 gUnknown_080D2BAC[408] __attribute__((aligned(4)));
u8 gUnknown_080D2D68[544] __attribute__((aligned(4)));
u8 gUnknown_080D2F94[60] __attribute__((aligned(4)));
u8 gUnknown_080D2FD0[12] __attribute__((aligned(4)));
u8 gUnknown_080D2FDC[60] __attribute__((aligned(4)));
u8 gUnknown_080D3018[8] __attribute__((aligned(4)));
u8 gUnknown_080D3020[68] __attribute__((aligned(4)));
u8 gUnknown_080D3064[20] __attribute__((aligned(4)));
u8 gUnknown_080D3078[28] __attribute__((aligned(4)));
u8 gUnknown_080D3094[8] __attribute__((aligned(4)));
u8 gUnknown_080D309C[24] __attribute__((aligned(4)));
u8 gUnknown_080D30B4[144] __attribute__((aligned(4)));
u8 gUnknown_080D3144[576] __attribute__((aligned(4)));
u8 gUnknown_080D3384[576] __attribute__((aligned(4)));
u8 gUnknown_080D35C4[576] __attribute__((aligned(4)));
u8 gUnknown_080D38A0[144] __attribute__((aligned(4)));
u8 gUnknown_080D3930[68] __attribute__((aligned(4)));
u8 gUnknown_080D3974[68] __attribute__((aligned(4)));
u8 gUnknown_080D39B8[1056] __attribute__((aligned(4)));
u8 gUnknown_080D3E08[4508] __attribute__((aligned(4)));
u8 gUnknown_080D4FA4[340] __attribute__((aligned(4)));
u8 gUnknown_080D5110[144] __attribute__((aligned(4)));
u8 gUnknown_080D51AC[144] __attribute__((aligned(4)));
u8 gUnknown_080D5248[52] __attribute__((aligned(2)));
u8 gUnknown_080D6114[96] __attribute__((aligned(4)));
u8 gUnknown_080D6174[96] __attribute__((aligned(4)));
u8 gUnknown_080D61D4[96] __attribute__((aligned(4)));
u8 gUnknown_080D6234[96] __attribute__((aligned(4)));
u8 gUnknown_080D6294[96] __attribute__((aligned(4)));
u8 gUnknown_080D62F4[96] __attribute__((aligned(4)));
u8 gUnknown_080D6354[96] __attribute__((aligned(4)));
u8 gUnknown_080D63B4[96] __attribute__((aligned(4)));
u8 gUnknown_080D6414[96] __attribute__((aligned(4)));
u8 gUnknown_080D6474[96] __attribute__((aligned(4)));
u8 gUnknown_080D64D4[96] __attribute__((aligned(4)));
u8 gUnknown_080D6534[96] __attribute__((aligned(4)));
u8 gUnknown_080D6594[96] __attribute__((aligned(4)));
u8 gUnknown_080D65F4[96] __attribute__((aligned(4)));
u8 gUnknown_080D6654[32] __attribute__((aligned(4)));
u8 gUnknown_080D6674[32] __attribute__((aligned(4)));
u8 gUnknown_080D6694[32] __attribute__((aligned(4)));
u8 sAnimsMenuChao[16] __attribute__((aligned(4)));
u8 gUnknown_080D66C4[8] __attribute__((aligned(4)));
u8 gUnknown_080D66CC[12] __attribute__((aligned(4)));
u8 gUnknown_080D66D8[128] __attribute__((aligned(4)));
u8 gUnknown_080D6770[16] __attribute__((aligned(4)));
u8 gUnknown_080D6780[24] __attribute__((aligned(4)));
u8 gUnknown_080D6798[48] __attribute__((aligned(4)));
u8 gUnknown_080D67C8[48] __attribute__((aligned(4)));
u8 gUnknown_080D67F8[48] __attribute__((aligned(4)));
u8 gUnknown_080D6828[48] __attribute__((aligned(4)));
u8 gUnknown_080D6858[64] __attribute__((aligned(4)));
u8 gTileInfo_PressStart[48] __attribute__((aligned(4)));
u8 gUnknown_080D68C8[8] __attribute__((aligned(4)));
u8 gUnknown_080D68D0[16] __attribute__((aligned(4)));
u8 gUnknown_080D68E0[34] __attribute__((aligned(4)));
u8 gUnknown_080D6902[12] __attribute__((aligned(2)));
u8 gUnknown_080D690E[14] __attribute__((aligned(2)));
u8 gUnknown_080D691C[48] __attribute__((aligned(4)));
u8 gUnknown_080D694C[10] __attribute__((aligned(4)));
u8 gUnknown_080D6956[10] __attribute__((aligned(2)));
u8 gUnknown_080D6960[384] __attribute__((aligned(4)));
u8 gUnknown_080D6AE0[8] __attribute__((aligned(4)));
u8 gUnknown_080D6AE8[96] __attribute__((aligned(4)));
u8 gUnknown_080D6B48[96] __attribute__((aligned(4)));
u8 gUnknown_080D6BA8[48] __attribute__((aligned(4)));
u8 gUnknown_080D6BD8[48] __attribute__((aligned(4)));
u8 gUnknown_080D6C08[20] __attribute__((aligned(4)));
u8 gUnknown_080D6E54[128] __attribute__((aligned(4)));
u8 gUnknown_080D6ED4[12] __attribute__((aligned(4)));
u8 gUnknown_080D6EE0[8] __attribute__((aligned(4)));
u8 gUnknown_080D6EE8[24] __attribute__((aligned(4)));
u8 gUnknown_080D6F00[12] __attribute__((aligned(4)));
u8 gUnknown_080D6F0C[24] __attribute__((aligned(4)));
u8 gStringSelectStage[16] __attribute__((aligned(4)));
u8 gStringZoneNActN[16] __attribute__((aligned(4)));
u8 gStringPressABtn[12] __attribute__((aligned(4)));
u8 gStringPleaseWait[12] __attribute__((aligned(4)));
u8 gUnknown_080D6F5C[192] __attribute__((aligned(4)));
u8 gUnknown_080D701C[8] __attribute__((aligned(4)));
u8 gUnknown_080D7024[48] __attribute__((aligned(4)));
u8 gUnknown_080D7054[48] __attribute__((aligned(4)));
u8 gUnknown_080D7084[48] __attribute__((aligned(4)));
u8 gUnknown_080D70B4[8] __attribute__((aligned(4)));
u8 gUnknown_080D70BC[16] __attribute__((aligned(4)));
u8 gUnknown_080D70CC[48] __attribute__((aligned(4)));
u8 gUnknown_080D70FC[56] __attribute__((aligned(4)));
u8 gUnknown_080D7134[96] __attribute__((aligned(4)));
u8 gUnknown_080D7194[48] __attribute__((aligned(4)));
u8 gUnknown_080D71C4[48] __attribute__((aligned(4)));
u8 gUnknown_080D71F4[8] __attribute__((aligned(4)));
u8 gUnknown_080D71FC[48] __attribute__((aligned(4)));
u8 gUnknown_080D722C[8] __attribute__((aligned(4)));
u8 gUnknown_080D7234[48] __attribute__((aligned(4)));
u8 gUnknown_080D7264[184] __attribute__((aligned(4)));
u8 gUnknown_080D731C[24] __attribute__((aligned(4)));
u8 gUnknown_080D7334[48] __attribute__((aligned(4)));
u8 gUnknown_080D7364[8] __attribute__((aligned(4)));
u8 gUnknown_080D736C[16] __attribute__((aligned(4)));
u8 gUnknown_080D737C[32] __attribute__((aligned(4)));
u8 gUnknown_080D739C[32] __attribute__((aligned(4)));
u8 gUnknown_080D73C0[8] __attribute__((aligned(4)));
u8 gUnknown_080D73C8[8] __attribute__((aligned(4)));
u8 gUnknown_080D73D0[96] __attribute__((aligned(4)));
u8 gUnknown_080D7430[8] __attribute__((aligned(4)));
u8 gUnknown_080D7438[8] __attribute__((aligned(4)));
u8 gUnknown_080D7440[8] __attribute__((aligned(4)));
u8 gUnknown_080D7448[8] __attribute__((aligned(4)));
u8 gUnknown_080D7450[8] __attribute__((aligned(4)));
u8 gUnknown_080D7458[8] __attribute__((aligned(4)));
u8 gUnknown_080D7460[8] __attribute__((aligned(4)));
u8 gUnknown_080D7468[8] __attribute__((aligned(4)));
u8 gUnknown_080D7470[56] __attribute__((aligned(4)));
u8 gUnknown_080D74A8[16] __attribute__((aligned(4)));
u8 gUnknown_080D74B8[22] __attribute__((aligned(4)));
u8 gUnknown_080D74CE[98] __attribute__((aligned(2)));
u8 sSoundTestSongIds[248] __attribute__((aligned(4)));
u8 gUnknown_080D7628[48] __attribute__((aligned(4)));
u8 gUnknown_080D7658[96] __attribute__((aligned(4)));
u8 gUnknown_080D76B8[8] __attribute__((aligned(4)));
u8 gUnknown_080D76C0[48] __attribute__((aligned(4)));
u8 gUnknown_080D76F0[80] __attribute__((aligned(4)));
u8 gUnknown_080D7740[8] __attribute__((aligned(4)));
u8 sSongNames[4920] __attribute__((aligned(4)));
u8 gUnknown_080D8A8C[32] __attribute__((aligned(4)));
u8 gUnknown_080D8AAC[32] __attribute__((aligned(4)));
u8 gUnknown_080D8ACC[16] __attribute__((aligned(4)));
u8 sAnimsTimeAttackDigits[8] __attribute__((aligned(4)));
u8 gUnknown_080D8AE4[8] __attribute__((aligned(4)));
u8 gUnknown_080D8AEC[8] __attribute__((aligned(4)));
u8 gUnknown_080D8AF4[80] __attribute__((aligned(4)));
u8 gUnknown_080D8B44[8] __attribute__((aligned(4)));
u8 gUnknown_080D8B60[60] __attribute__((aligned(4)));
u8 gUnknown_080D8B9C[20] __attribute__((aligned(4)));
u8 gUnknown_080D8BB0[40] __attribute__((aligned(4)));
u8 gUnknown_080D8BD8[10] __attribute__((aligned(4)));
u8 gUnknown_080D8BE2[5] __attribute__((aligned(2)));
u8 gUnknown_080D8BE7[13];
u8 gUnknown_080D8BF4[48] __attribute__((aligned(4)));
u8 gUnknown_080D8C24[48] __attribute__((aligned(4)));
u8 gUnknown_080D8C54[8] __attribute__((aligned(4)));
u8 gUnknown_080D8C5C[8] __attribute__((aligned(4)));
u8 gUnknown_080D8C64[8] __attribute__((aligned(4)));
u8 gUnknown_080D8C6C[8] __attribute__((aligned(4)));
u8 gUnknown_080D8C74[96] __attribute__((aligned(4)));
u8 gUnknown_080D8CD4[8] __attribute__((aligned(4)));
u8 gUnknown_080D902C[40] __attribute__((aligned(4)));
u8 gUnknown_080D9054[40] __attribute__((aligned(4)));
u8 gUnknown_080D907C[72] __attribute__((aligned(4)));
u8 gUnknown_080D90C4[56] __attribute__((aligned(4)));
u8 gUnknown_080D90FC[56] __attribute__((aligned(4)));
u8 gUnknown_080D9134[48] __attribute__((aligned(4)));
u8 gUnknown_080D9164[72] __attribute__((aligned(4)));
u8 gUnknown_080D91AC[32] __attribute__((aligned(4)));
u8 gUnknown_080D91CC[80] __attribute__((aligned(4)));
u8 gUnknown_080D921C[48] __attribute__((aligned(4)));
u8 gUnknown_080D924C[24] __attribute__((aligned(4)));
u8 gUnknown_080D9264[24] __attribute__((aligned(4)));
u8 gUnknown_080D927C[48] __attribute__((aligned(4)));
u8 gUnknown_080D92AC[40] __attribute__((aligned(4)));
u8 gUnknown_080D92D4[56] __attribute__((aligned(4)));
u8 gUnknown_080D930C[24] __attribute__((aligned(4)));
u8 gUnknown_080D9324[24] __attribute__((aligned(4)));
u8 gUnknown_080D933C[40] __attribute__((aligned(4)));
u8 gUnknown_080D9364[48] __attribute__((aligned(4)));
u8 gUnknown_080D9394[24] __attribute__((aligned(4)));
u8 gUnknown_080D93AC[40] __attribute__((aligned(4)));
u8 gUnknown_080D9428[10] __attribute__((aligned(4)));
u8 gUnknown_080D9432[6] __attribute__((aligned(2)));
u8 gUnknown_080D9438[6] __attribute__((aligned(4)));
u8 gUnknown_080D943E[3] __attribute__((aligned(2)));
u8 gUnknown_080D9441[3];
u8 gUnknown_080D9444[4] __attribute__((aligned(4)));
u8 gUnknown_080D9448[32] __attribute__((aligned(4)));
u8 gUnknown_080D9468[5] __attribute__((aligned(4)));
u8 gPlayerUnlockedMasks[5];
u8 gUnknown_080D9474[48] __attribute__((aligned(4)));
u8 gUnknown_080D94A4[64] __attribute__((aligned(4)));
u8 gUnknown_080D94E4[40] __attribute__((aligned(4)));
u8 gUnknown_080D950C[48] __attribute__((aligned(4)));
u8 gUnknown_080D953C[40] __attribute__((aligned(4)));
u8 gUnknown_080D9578[32] __attribute__((aligned(4)));
u8 gUnknown_080D9598[32] __attribute__((aligned(4)));
u8 gUnknown_080D95B8[32] __attribute__((aligned(4)));
u8 gUnknown_080D95D8[32] __attribute__((aligned(4)));
u8 gUnknown_080D95F8[32] __attribute__((aligned(4)));
u8 gUnknown_080D9618[5] __attribute__((aligned(4)));
u8 gUnknown_080D961D[7];
u8 gUnknown_080D9624[16] __attribute__((aligned(4)));
u8 gUnknown_080D9634[12] __attribute__((aligned(4)));
u8 gUnknown_080D9640[40] __attribute__((aligned(4)));
u8 gUnknown_080D9668[16] __attribute__((aligned(4)));
u8 gUnknown_080D9678[192] __attribute__((aligned(4)));
u8 gUnknown_080D9738[192] __attribute__((aligned(4)));
u8 gUnknown_080D97F8[160] __attribute__((aligned(4)));
u8 gUnknown_080D9898[64] __attribute__((aligned(4)));
u8 gUnknown_080D98D8[24] __attribute__((aligned(4)));
u8 gUnknown_080D98F0[24] __attribute__((aligned(4)));
u8 gTilemapIdsConnectionStatus[56] __attribute__((aligned(2)));
u8 gUnknown_080D9940[64] __attribute__((aligned(4)));
u8 sTileInfoOpeningEggman[40] __attribute__((aligned(4)));
u8 sTileInfoOpeningCharacterNameTags[40] __attribute__((aligned(4)));
u8 gUnknown_080D99D0[12] __attribute__((aligned(4)));
u8 gUnknown_080D99DC[64] __attribute__((aligned(4)));
u8 gUnknown_080D9A1C[64] __attribute__((aligned(4)));
u8 gUnknown_080D9A5C[64] __attribute__((aligned(4)));
u8 gUnknown_080D9A9C[64] __attribute__((aligned(4)));
u8 gUnknown_080D9ADC[64] __attribute__((aligned(4)));
u8 gUnknown_080D9B1C[64] __attribute__((aligned(4)));
u8 gCharacterSelectOrderLUT[5] __attribute__((aligned(4)));
u8 gUnknown_080D9B79[5];
u8 gUnknown_080D9B7E[10] __attribute__((aligned(2)));
u8 gUnknown_080D9B88[34] __attribute__((aligned(4)));
u8 gUnknown_080D9BAA[8] __attribute__((aligned(2)));
u8 gUnknown_080D9BB2[14] __attribute__((aligned(2)));
u8 gUnknown_080D9BC0[16] __attribute__((aligned(4)));
u8 gUnknown_080D9BD0[88] __attribute__((aligned(4)));
u8 gUnknown_080D9C28[104] __attribute__((aligned(4)));
u8 gUnknown_080D9C90[120] __attribute__((aligned(4)));
u8 gUnknown_080D9D08[104] __attribute__((aligned(4)));
u8 gUnknown_080D9D70[104] __attribute__((aligned(4)));
u8 gUnknown_080D9DD8[104] __attribute__((aligned(4)));
u8 gUnknown_080D9E58[16] __attribute__((aligned(4)));
u8 gUnknown_080D9E68[24] __attribute__((aligned(4)));
u8 gUnknown_080D9E80[16] __attribute__((aligned(4)));
u8 gUnknown_080D9E90[120] __attribute__((aligned(4)));
u8 gUnknown_080D9F08[80] __attribute__((aligned(4)));
u8 gUnknown_080D9F58[4] __attribute__((aligned(4)));
u8 gUnknown_080D9F5C[33] __attribute__((aligned(4)));
u8 gUnknown_080D9F7D[6];
u8 gUnknown_080D9F83[9];
u8 gUnknown_080D9F8C[24] __attribute__((aligned(4)));
u8 gUnknown_080D9FA4[24] __attribute__((aligned(4)));
u8 gUnknown_080D9FBC[7] __attribute__((aligned(4)));
u8 gUnknown_080D9FC3[7];
u8 gUnknown_080D9FCA[6] __attribute__((aligned(2)));
u8 gUnknown_080D9FD0[20] __attribute__((aligned(4)));
u8 sTrueEndingPlayingGemerl[40] __attribute__((aligned(4)));
u8 sTrueEndingPlayingCream[40] __attribute__((aligned(4)));
u8 gUnknown_080DA034[30] __attribute__((aligned(2)));
u8 gUnknown_080DA054[24] __attribute__((aligned(4)));
u8 gUnknown_080DA06C[24] __attribute__((aligned(4)));
u8 gUnknown_080DA084[512] __attribute__((aligned(4)));
u8 gUnknown_080DA284[8] __attribute__((aligned(4)));
u8 gUnknown_080DA28C[30] __attribute__((aligned(4)));
u8 gUnknown_080DA2AA[15] __attribute__((aligned(2)));
u8 gUnknown_080DA2B9[15];
u8 gUnknown_080DA2C8[32] __attribute__((aligned(4)));
u8 gUnknown_080DA2E8[16] __attribute__((aligned(4)));
u8 gUnknown_080DA2F8[48] __attribute__((aligned(4)));
u8 gUnknown_080DA328[8] __attribute__((aligned(4)));
u8 gUnknown_080DA330[40] __attribute__((aligned(4)));
u8 gUnknown_080DA358[8] __attribute__((aligned(4)));
u8 gUnknown_080DA360[192] __attribute__((aligned(4)));
u8 gUnknown_080DA420[8] __attribute__((aligned(4)));
u8 gUnknown_080DB800[4] __attribute__((aligned(4)));
u8 gUnknown_080DB804[32] __attribute__((aligned(4)));
u8 gUnknown_080DB824[32] __attribute__((aligned(4)));
u8 gUnknown_080DB844[32] __attribute__((aligned(4)));
u8 gUnknown_080DB864[4] __attribute__((aligned(4)));
u8 gUnknown_080DB868[200] __attribute__((aligned(4)));
u8 gUnknown_080DB930[32] __attribute__((aligned(4)));
u8 gUnknown_080DB950[8] __attribute__((aligned(4)));
u8 gUnknown_080DB958[38] __attribute__((aligned(4)));
u8 gUnknown_080DB97E[22] __attribute__((aligned(2)));
u8 gUnknown_080DB994[8] __attribute__((aligned(4)));
u8 gUnknown_080DB99C[24] __attribute__((aligned(4)));
u8 gUnknown_080DB9B4[32] __attribute__((aligned(4)));
u8 gUnknown_080DB9D4[16] __attribute__((aligned(4)));
u8 gUnknown_080DB9E4[8] __attribute__((aligned(4)));
u8 gUnknown_080DB9EC[24] __attribute__((aligned(4)));
u8 gUnknown_080DBA04[32] __attribute__((aligned(4)));
u8 gUnknown_080DBA24[16] __attribute__((aligned(4)));
u8 gUnknown_080DBA34[16] __attribute__((aligned(4)));
u8 gUnknown_080DBA44[16] __attribute__((aligned(4)));
u8 gUnknown_080DBA54[16] __attribute__((aligned(4)));
u8 gUnknown_080DBA64[8] __attribute__((aligned(4)));
u8 gUnknown_080DBA6C[8] __attribute__((aligned(4)));
u8 gUnknown_080DBA74[24] __attribute__((aligned(4)));
u8 gUnknown_080DBA8C[8] __attribute__((aligned(4)));
u8 gUnknown_080DBA94[16] __attribute__((aligned(4)));
u8 gUnknown_080DBAD8[160] __attribute__((aligned(4)));
u8 gUnknown_080DBB78[32] __attribute__((aligned(4)));
u8 gUnknown_080DBB98[32] __attribute__((aligned(4)));
u8 gUnknown_080DBBB8[32] __attribute__((aligned(4)));
u8 gUnknown_080DBBD8[32] __attribute__((aligned(4)));
u8 gUnknown_080DBBF8[32] __attribute__((aligned(4)));
u8 gUnknown_080DBC18[32] __attribute__((aligned(4)));
u8 gUnknown_080DBC38[32] __attribute__((aligned(4)));
u8 gUnknown_080DBC58[32] __attribute__((aligned(4)));
u8 gUnknown_080DBC78[27] __attribute__((aligned(4)));
u8 gUnknown_080DBC93[27];
u8 gUnknown_080DBCAE[4] __attribute__((aligned(2)));
u8 gUnknown_080DBCB2[3] __attribute__((aligned(2)));
u8 gUnknown_080DBCB5[2];
u8 gUnknown_080DBCB7[2];
u8 gUnknown_080DBCB9[2];
u8 gUnknown_080DBCBB[3];
u8 gUnknown_080DBCBE[27] __attribute__((aligned(2)));
u8 gUnknown_080DBCD9[27];
u8 gUnknown_080DBCF4[5] __attribute__((aligned(4)));
u8 gUnknown_080DBCF9[3];
u8 gUnknown_080DBCFC[32] __attribute__((aligned(4)));
u8 gUnknown_080DBD1C[24] __attribute__((aligned(4)));
u8 gUnknown_080DBD34[8] __attribute__((aligned(4)));
u8 gUnknown_080DBD3C[24] __attribute__((aligned(4)));
u8 gUnknown_080DBD54[8] __attribute__((aligned(4)));
u8 gUnknown_080DBD5C[8] __attribute__((aligned(4)));
u8 gUnknown_080DBD64[36] __attribute__((aligned(4)));
u8 gUnknown_080DBD88[8] __attribute__((aligned(4)));
u8 gUnknown_080DBE50[4] __attribute__((aligned(4)));

/* Contiguous credits table (127 * 40 = 5080 bytes: CreatedBy + SonicTeam + Producer + YN) */
u8 strCredits_CreatedBy[5080] __attribute__((aligned(4)));

/* Internal data-pointer tables pointing into the RAM arrays above */
struct Data122PtrEntry {
    u16 unk0;
    u16 unk2;
    u16 unk4;
    u16 unk6;
    const void *ptr;
};

const struct Data122PtrEntry gUnknown_080D22C8[4] __attribute__((aligned(4))) = {
    { 0x0030, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D21B8 },
    { 0x0090, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D21FC },
    { 0x00A0, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D2240 },
    { 0x00B0, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D2284 },
};

const struct Data122PtrEntry gUnknown_080D23E8[1] __attribute__((aligned(4))) = {
    { 0x0060, 0x0010, 0x0007, 0x0000, (const void *)gUnknown_080D22F8 },
};

const struct Data122PtrEntry gUnknown_080D2834[6] __attribute__((aligned(4))) = {
    { 0x0070, 0x0010, 0x0008, 0x0000, (const void *)gUnknown_080D23F4 },
    { 0x0050, 0x0010, 0x0008, 0x0000, (const void *)gUnknown_080D2504 },
    { 0x0060, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D2614 },
    { 0x0080, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D2658 },
    { 0x00A0, 0x0010, 0x0006, 0x0000, (const void *)gUnknown_080D269C },
    { 0x0090, 0x0010, 0x0006, 0x0000, (const void *)gUnknown_080D2768 },
};

const struct Data122PtrEntry gUnknown_080D2D44[3] __attribute__((aligned(4))) = {
    { 0x0060, 0x0010, 0x000C, 0x0000, (const void *)gUnknown_080D287C },
    { 0x0070, 0x0010, 0x000C, 0x0000, (const void *)gUnknown_080D2A14 },
    { 0x0050, 0x0010, 0x000C, 0x0000, (const void *)gUnknown_080D2BAC },
};

const struct Data122PtrEntry gUnknown_080D2F88[1] __attribute__((aligned(4))) = {
    { 0x00E0, 0x0010, 0x0010, 0x0000, (const void *)gUnknown_080D2D68 },
};

const struct Data122PtrEntry gUnknown_080D3804[13] __attribute__((aligned(4))) = {
    { 0x0009, 0x0004, 0x0006, 0x0000, (const void *)gUnknown_080D2F94 },
    { 0x000D, 0x0002, 0x0002, 0x0000, (const void *)gUnknown_080D2FD0 },
    { 0x002A, 0x0004, 0x0006, 0x0000, (const void *)gUnknown_080D2FDC },
    { 0x002E, 0x0001, 0x0002, 0x0000, (const void *)gUnknown_080D3018 },
    { 0x0050, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D3020 },
    { 0x0061, 0x0004, 0x0002, 0x0000, (const void *)gUnknown_080D3064 },
    { 0x0069, 0x0006, 0x0002, 0x0000, (const void *)gUnknown_080D3078 },
    { 0x0075, 0x0001, 0x0002, 0x0000, (const void *)gUnknown_080D3094 },
    { 0x0097, 0x0002, 0x0004, 0x0000, (const void *)gUnknown_080D309C },
    { 0x00A1, 0x0008, 0x0008, 0x0000, (const void *)gUnknown_080D30B4 },
    { 0x00D1, 0x0008, 0x0020, 0x0000, (const void *)gUnknown_080D3144 },
    { 0x00E1, 0x0008, 0x0020, 0x0000, (const void *)gUnknown_080D3384 },
    { 0x00F1, 0x0008, 0x0020, 0x0000, (const void *)gUnknown_080D35C4 },
};

const struct Data122PtrEntry gUnknown_080D3DD8[4] __attribute__((aligned(4))) = {
    { 0x0071, 0x0008, 0x0008, 0x0000, (const void *)gUnknown_080D38A0 },
    { 0x0090, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D3930 },
    { 0x00A0, 0x0010, 0x0002, 0x0000, (const void *)gUnknown_080D3974 },
    { 0x00F0, 0x0010, 0x001F, 0x0000, (const void *)gUnknown_080D39B8 },
};

const struct Data122PtrEntry gUnknown_080D50F8[2] __attribute__((aligned(4))) = {
    { 0x0000, 0x00A0, 0x000E, 0x0000, (const void *)gUnknown_080D3E08 },
    { 0x00F0, 0x0010, 0x000A, 0x0000, (const void *)gUnknown_080D4FA4 },
};

const struct Data122PtrEntry gUnknown_080D51A0[1] __attribute__((aligned(4))) = {
    { 0x0091, 0x0008, 0x0008, 0x0000, (const void *)gUnknown_080D5110 },
};

const struct Data122PtrEntry gUnknown_080D523C[1] __attribute__((aligned(4))) = {
    { 0x0091, 0x0008, 0x0008, 0x0000, (const void *)gUnknown_080D51AC },
};

struct Unk_080D8A84 {
    u16 unk0;
    u8 pad[2];
    const void *ptr;
};

const struct Unk_080D8A84 gUnknown_080D8A84 __attribute__((aligned(4))) = {
    0x0462, { 0, 0 }, NULL
};

const void *const gUnknown_080D93D4[6] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D902C, (const void *)gUnknown_080D9164, (const void *)gUnknown_080D907C,
    (const void *)gUnknown_080D90FC, (const void *)gUnknown_080D91CC, (const void *)gUnknown_080D924C,
};
const void *const gUnknown_080D93EC[6] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D9054, (const void *)gUnknown_080D91AC, (const void *)gUnknown_080D90C4,
    (const void *)gUnknown_080D9134, (const void *)gUnknown_080D921C, (const void *)gUnknown_080D9264,
};
const void *const gUnknown_080D9404[9] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D927C, (const void *)gUnknown_080D92AC, (const void *)gUnknown_080D92D4,
    (const void *)gUnknown_080D930C, (const void *)gUnknown_080D9324, (const void *)gUnknown_080D933C,
    (const void *)gUnknown_080D9364, (const void *)gUnknown_080D9394, (const void *)gUnknown_080D93AC,
};
const void *const gUnknown_080D9564[5] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D9474, (const void *)gUnknown_080D94A4, (const void *)gUnknown_080D94E4,
    (const void *)gUnknown_080D950C, (const void *)gUnknown_080D953C,
};
const void *const gUnknown_080D9B5C[6] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D99DC, (const void *)gUnknown_080D9A1C, (const void *)gUnknown_080D9A5C,
    (const void *)gUnknown_080D9A9C, (const void *)gUnknown_080D9ADC, (const void *)gUnknown_080D9B1C,
};
const void *const gUnknown_080D9E40[6] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D9BD0, (const void *)gUnknown_080D9C28, (const void *)gUnknown_080D9C90,
    (const void *)gUnknown_080D9D08, (const void *)gUnknown_080D9D70, (const void *)gUnknown_080D9DD8,
};
const void *const gUnknown_080DBAA4[4] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DB99C, (const void *)gUnknown_080DB9B4,
    (const void *)gUnknown_080DB9D4, (const void *)gUnknown_080DB9E4,
};
const void *const gUnknown_080DBAB4[3] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DBA44, (const void *)gUnknown_080DBA54, (const void *)gUnknown_080DBA54,
};
const void *const gUnknown_080DBAC0[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DB9EC, (const void *)gUnknown_080DBA04,
};
const void *const gUnknown_080DBAC8[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DBA24, (const void *)gUnknown_080DBA34,
};
const void *const gUnknown_080DBAD0[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DBA64, (const void *)gUnknown_080DBA6C,
};

/* Stage notification font (337 entries = 0x151) and 6-language string pointer tables */
typedef struct {
    u16 anim;
    u8 pattern;
    u8 unk3;
    u8 unk4;
    u8 pad;
} StoreNotifChar; /* matches StageNotifChar (6 bytes) */

#define NOTIF_FONT_COUNT 0x151
#define NOTIF_LANG_COUNT 6
#define NOTIF_STR_COUNT  256

StoreNotifChar gNotificationTextFont[NOTIF_FONT_COUNT] __attribute__((aligned(4)));
static const u16 *sNotificationTexts[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
const u16 *(*gNotificationTexts[NOTIF_LANG_COUNT])[NOTIF_STR_COUNT] = {
    &sNotificationTexts[0], &sNotificationTexts[1], &sNotificationTexts[2],
    &sNotificationTexts[3], &sNotificationTexts[4], &sNotificationTexts[5],
};

/* ======================== Table Descriptor Registry ======================== */

typedef enum {
    TB_KIND_BYTES = 0,
    TB_KIND_ASCII,
    TB_KIND_SONG_NAMES,
} TableSymKind;

typedef struct {
    u8 bundle;
    const char *name;
    u8 *ram;
    u32 byteSize;
    TableSymKind kind;
} TableSymDesc;

static const TableSymDesc kTableSyms[] = {

    { 0, "gUnknown_080D56DC", gUnknown_080D56DC, 20u, TB_KIND_BYTES },
    { 0, "gUnknown_080D56F0", gUnknown_080D56F0, 52u, TB_KIND_BYTES },
    { 0, "gUnknown_080D5724", gUnknown_080D5724, 8u, TB_KIND_BYTES },
    { 0, "gUnknown_080D572C", gUnknown_080D572C, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D573C", gUnknown_080D573C, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D574C", gUnknown_080D574C, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D575C", gUnknown_080D575C, 36u, TB_KIND_BYTES },
    { 0, "gUnknown_080D5780", gUnknown_080D5780, 64u, TB_KIND_BYTES },
    { 0, "gUnknown_080D57C0", gUnknown_080D57C0, 5u, TB_KIND_BYTES },
    { 0, "gUnknown_080D57C5", gUnknown_080D57C5, 7u, TB_KIND_BYTES },
    { 1, "gUnknown_080D58CC", gUnknown_080D58CC, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D58E0", gUnknown_080D58E0, 20u, TB_KIND_BYTES },
    { 1, "sBoss7AnimsCockpit", sBoss7AnimsCockpit, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5904", gUnknown_080D5904, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D592C", gUnknown_080D592C, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5940", gUnknown_080D5940, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5954", gUnknown_080D5954, 36u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5978", gUnknown_080D5978, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5998", gUnknown_080D5998, 84u, TB_KIND_BYTES },
    { 1, "gUnknown_080D59EC", gUnknown_080D59EC, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D59FC", gUnknown_080D59FC, 24u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A14", gUnknown_080D5A14, 48u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A44", gUnknown_080D5A44, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A64", gUnknown_080D5A64, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A6C", gUnknown_080D5A6C, 120u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AE4", gUnknown_080D5AE4, 4u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AE8", gUnknown_080D5AE8, 14u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AF6", gUnknown_080D5AF6, 10u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5B78", gUnknown_080D5B78, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5B88", gUnknown_080D5B88, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BB0", gUnknown_080D5BB0, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BD8", gUnknown_080D5BD8, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BEC", gUnknown_080D5BEC, 28u, TB_KIND_BYTES },
    { 1, "sBossFinalAnimsHandsLeft", sBossFinalAnimsHandsLeft, 24u, TB_KIND_BYTES },
    { 1, "sBossFinalAnimsHandsRight", sBossFinalAnimsHandsRight, 24u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C38", gUnknown_080D5C38, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C48", gUnknown_080D5C48, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C50", gUnknown_080D5C50, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C64", gUnknown_080D5C64, 12u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C70", gUnknown_080D5C70, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C78", gUnknown_080D5C78, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C80", gUnknown_080D5C80, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CA0", gUnknown_080D5CA0, 4u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CA4", gUnknown_080D5CA4, 4u, TB_KIND_BYTES },
    { 1, "sBossExtraAnimsChaosEmeralds", sBossExtraAnimsChaosEmeralds, 44u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CD4", gUnknown_080D5CD4, 56u, TB_KIND_BYTES },
    { 1, "gAnimPatternBossExtraElectricSpark", gAnimPatternBossExtraElectricSpark, 12u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D18", gUnknown_080D5D18, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D20", gUnknown_080D5D20, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D30", gUnknown_080D5D30, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D50", gUnknown_080D5D50, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D64", gUnknown_080D5D64, 128u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5DE4", gUnknown_080D5DE4, 128u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5E64", gUnknown_080D5E64, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5E84", gUnknown_080D5E84, 320u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5FC4", gUnknown_080D5FC4, 336u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF51C", gUnknown_080CF51C, 80u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF56C", gUnknown_080CF56C, 24u, TB_KIND_BYTES },
    { 2, "sWindupOffsets", sWindupOffsets, 12u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF590", gUnknown_080CF590, 72u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF5D8", gUnknown_080CF5D8, 96u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF638", gUnknown_080CF638, 72u, TB_KIND_BYTES },
    { 2, "sOamFlags", sOamFlags, 16u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF690", gUnknown_080CF690, 12u, TB_KIND_BYTES },
    { 2, "sTileInfoBtnPlatforms", sTileInfoBtnPlatforms, 44u, TB_KIND_BYTES },
    { 2, "sTileInfoTimerDigits", sTileInfoTimerDigits, 168u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF770", gUnknown_080CF770, 56u, TB_KIND_BYTES },
    { 2, "gTileInfoAnimals", gTileInfoAnimals, 168u, TB_KIND_BYTES },
    { 2, "sSwitchesPositions", sSwitchesPositions, 20u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF864", gUnknown_080CF864, 7u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF86B", gUnknown_080CF86B, 5u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF870", gUnknown_080CF870, 48u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8A0", gUnknown_080CF8A0, 4u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8A4", gUnknown_080CF8A4, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8BC", gUnknown_080CF8BC, 122u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF936", gUnknown_080CF936, 120u, TB_KIND_BYTES },
    { 2, "sFrameCountPerSecond", sFrameCountPerSecond, 122u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA28", gUnknown_080CFA28, 22u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA3E", gUnknown_080CFA3E, 16u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA4E", gUnknown_080CFA4E, 2u, TB_KIND_BYTES },
    { 2, "sBonusLifeIconVariants", sBonusLifeIconVariants, 8u, TB_KIND_BYTES },
    { 2, "sUfoActs", sUfoActs, 8u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBC8", gUnknown_080CFBC8, 12u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBD4", gUnknown_080CFBD4, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBF8", gUnknown_080CFBF8, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC0A", gUnknown_080CFC0A, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC2E", gUnknown_080CFC2E, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC40", gUnknown_080CFC40, 48u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC70", gUnknown_080CFC70, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC8E", gUnknown_080CFC8E, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCB2", gUnknown_080CFCB2, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCD0", gUnknown_080CFCD0, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCE8", gUnknown_080CFCE8, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD06", gUnknown_080CFD06, 60u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD42", gUnknown_080CFD42, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD60", gUnknown_080CFD60, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD78", gUnknown_080CFD78, 66u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDBA", gUnknown_080CFDBA, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDDE", gUnknown_080CFDDE, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDF0", gUnknown_080CFDF0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE14", gUnknown_080CFE14, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE26", gUnknown_080CFE26, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE44", gUnknown_080CFE44, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE56", gUnknown_080CFE56, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE6E", gUnknown_080CFE6E, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE8C", gUnknown_080CFE8C, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEAA", gUnknown_080CFEAA, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEC8", gUnknown_080CFEC8, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEEC", gUnknown_080CFEEC, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF0A", gUnknown_080CFF0A, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF22", gUnknown_080CFF22, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF46", gUnknown_080CFF46, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF5E", gUnknown_080CFF5E, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF7C", gUnknown_080CFF7C, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF8E", gUnknown_080CFF8E, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFAC", gUnknown_080CFFAC, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFC4", gUnknown_080CFFC4, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFD6", gUnknown_080CFFD6, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFF4", gUnknown_080CFFF4, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0006", gUnknown_080D0006, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0018", gUnknown_080D0018, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D002A", gUnknown_080D002A, 42u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0054", gUnknown_080D0054, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0072", gUnknown_080D0072, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080D008A", gUnknown_080D008A, 42u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00B4", gUnknown_080D00B4, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00CC", gUnknown_080D00CC, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00DE", gUnknown_080D00DE, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00FC", gUnknown_080D00FC, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D010E", gUnknown_080D010E, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0132", gUnknown_080D0132, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0144", gUnknown_080D0144, 6u, TB_KIND_BYTES },
    { 2, "gUnknown_080D014C", gUnknown_080D014C, 448u, TB_KIND_BYTES },
    { 2, "gUnknown_080D030C", gUnknown_080D030C, 28u, TB_KIND_BYTES },
    { 3, "gMedalTimes", gMedalTimes, 292u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B64", gUnknown_080D1B64, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B70", gUnknown_080D1B70, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B7C", gUnknown_080D1B7C, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B88", gUnknown_080D1B88, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B94", gUnknown_080D1B94, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BA0", gUnknown_080D1BA0, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BAC", gUnknown_080D1BAC, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BB8", gUnknown_080D1BB8, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BC4", gUnknown_080D1BC4, 40u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BEC", gUnknown_080D1BEC, 10u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BF6", gUnknown_080D1BF6, 10u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E20", gUnknown_080D1E20, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E30", gUnknown_080D1E30, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E50", gUnknown_080D1E50, 3u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E54", gUnknown_080D1E54, 48u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E84", gUnknown_080D1E84, 16u, TB_KIND_BYTES },
    { 4, "sTileInfoGekoGeko", sTileInfoGekoGeko, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EAC", gUnknown_080D1EAC, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EC4", gUnknown_080D1EC4, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1ECC", gUnknown_080D1ECC, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EE4", gUnknown_080D1EE4, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EF4", gUnknown_080D1EF4, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F0C", gUnknown_080D1F0C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F1C", gUnknown_080D1F1C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F2C", gUnknown_080D1F2C, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F4C", gUnknown_080D1F4C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F5C", gUnknown_080D1F5C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F6C", gUnknown_080D1F6C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F7C", gUnknown_080D1F7C, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F8C", gUnknown_080D1F8C, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FAC", gUnknown_080D1FAC, 3u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FB0", gUnknown_080D1FB0, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FC0", gUnknown_080D1FC0, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FD0", gUnknown_080D1FD0, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FF0", gUnknown_080D1FF0, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FF8", gUnknown_080D1FF8, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2004", gUnknown_080D2004, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2014", gUnknown_080D2014, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2024", gUnknown_080D2024, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2034", gUnknown_080D2034, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2044", gUnknown_080D2044, 40u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20AC", gUnknown_080D20AC, 4u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20B0", gUnknown_080D20B0, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20B8", gUnknown_080D20B8, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20C4", gUnknown_080D20C4, 72u, TB_KIND_BYTES },
    { 4, "gUnknown_080D210C", gUnknown_080D210C, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D212C", gUnknown_080D212C, 48u, TB_KIND_BYTES },
    { 4, "gUnknown_080D215C", gUnknown_080D215C, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D217C", gUnknown_080D217C, 4u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2180", gUnknown_080D2180, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2198", gUnknown_080D2198, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D21B8", gUnknown_080D21B8, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D21FC", gUnknown_080D21FC, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2240", gUnknown_080D2240, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2284", gUnknown_080D2284, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D22F8", gUnknown_080D22F8, 240u, TB_KIND_BYTES },
    { 4, "gUnknown_080D23F4", gUnknown_080D23F4, 272u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2504", gUnknown_080D2504, 272u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2614", gUnknown_080D2614, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2658", gUnknown_080D2658, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D269C", gUnknown_080D269C, 204u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2768", gUnknown_080D2768, 204u, TB_KIND_BYTES },
    { 4, "gUnknown_080D287C", gUnknown_080D287C, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2A14", gUnknown_080D2A14, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2BAC", gUnknown_080D2BAC, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2D68", gUnknown_080D2D68, 544u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2F94", gUnknown_080D2F94, 60u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2FD0", gUnknown_080D2FD0, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2FDC", gUnknown_080D2FDC, 60u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3018", gUnknown_080D3018, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3020", gUnknown_080D3020, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3064", gUnknown_080D3064, 20u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3078", gUnknown_080D3078, 28u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3094", gUnknown_080D3094, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D309C", gUnknown_080D309C, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D30B4", gUnknown_080D30B4, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3144", gUnknown_080D3144, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3384", gUnknown_080D3384, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D35C4", gUnknown_080D35C4, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D38A0", gUnknown_080D38A0, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3930", gUnknown_080D3930, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3974", gUnknown_080D3974, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D39B8", gUnknown_080D39B8, 1056u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3E08", gUnknown_080D3E08, 4508u, TB_KIND_BYTES },
    { 4, "gUnknown_080D4FA4", gUnknown_080D4FA4, 340u, TB_KIND_BYTES },
    { 4, "gUnknown_080D5110", gUnknown_080D5110, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D51AC", gUnknown_080D51AC, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D5248", gUnknown_080D5248, 52u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6114", gUnknown_080D6114, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6174", gUnknown_080D6174, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D61D4", gUnknown_080D61D4, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6234", gUnknown_080D6234, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6294", gUnknown_080D6294, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D62F4", gUnknown_080D62F4, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6354", gUnknown_080D6354, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D63B4", gUnknown_080D63B4, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6414", gUnknown_080D6414, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6474", gUnknown_080D6474, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D64D4", gUnknown_080D64D4, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6534", gUnknown_080D6534, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6594", gUnknown_080D6594, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D65F4", gUnknown_080D65F4, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6654", gUnknown_080D6654, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6674", gUnknown_080D6674, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6694", gUnknown_080D6694, 32u, TB_KIND_BYTES },
    { 5, "sAnimsMenuChao", sAnimsMenuChao, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66C4", gUnknown_080D66C4, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66CC", gUnknown_080D66CC, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66D8", gUnknown_080D66D8, 128u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6770", gUnknown_080D6770, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6780", gUnknown_080D6780, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6798", gUnknown_080D6798, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D67C8", gUnknown_080D67C8, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D67F8", gUnknown_080D67F8, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6828", gUnknown_080D6828, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6858", gUnknown_080D6858, 64u, TB_KIND_BYTES },
    { 5, "gTileInfo_PressStart", gTileInfo_PressStart, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68C8", gUnknown_080D68C8, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68D0", gUnknown_080D68D0, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68E0", gUnknown_080D68E0, 34u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6902", gUnknown_080D6902, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D690E", gUnknown_080D690E, 14u, TB_KIND_BYTES },
    { 5, "gUnknown_080D691C", gUnknown_080D691C, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D694C", gUnknown_080D694C, 10u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6956", gUnknown_080D6956, 10u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6960", gUnknown_080D6960, 384u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6AE0", gUnknown_080D6AE0, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6AE8", gUnknown_080D6AE8, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6B48", gUnknown_080D6B48, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6BA8", gUnknown_080D6BA8, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6BD8", gUnknown_080D6BD8, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6C08", gUnknown_080D6C08, 20u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6E54", gUnknown_080D6E54, 128u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6ED4", gUnknown_080D6ED4, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6EE0", gUnknown_080D6EE0, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6EE8", gUnknown_080D6EE8, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6F00", gUnknown_080D6F00, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6F0C", gUnknown_080D6F0C, 24u, TB_KIND_BYTES },
    { 5, "gStringSelectStage", gStringSelectStage, 16u, TB_KIND_ASCII },
    { 5, "gStringZoneNActN", gStringZoneNActN, 16u, TB_KIND_ASCII },
    { 5, "gStringPressABtn", gStringPressABtn, 12u, TB_KIND_ASCII },
    { 5, "gStringPleaseWait", gStringPleaseWait, 12u, TB_KIND_ASCII },
    { 5, "gUnknown_080D6F5C", gUnknown_080D6F5C, 192u, TB_KIND_BYTES },
    { 5, "gUnknown_080D701C", gUnknown_080D701C, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7024", gUnknown_080D7024, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7054", gUnknown_080D7054, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7084", gUnknown_080D7084, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70B4", gUnknown_080D70B4, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70BC", gUnknown_080D70BC, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70CC", gUnknown_080D70CC, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70FC", gUnknown_080D70FC, 56u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7134", gUnknown_080D7134, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7194", gUnknown_080D7194, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71C4", gUnknown_080D71C4, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71F4", gUnknown_080D71F4, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71FC", gUnknown_080D71FC, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D722C", gUnknown_080D722C, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7234", gUnknown_080D7234, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7264", gUnknown_080D7264, 184u, TB_KIND_BYTES },
    { 5, "gUnknown_080D731C", gUnknown_080D731C, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7334", gUnknown_080D7334, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7364", gUnknown_080D7364, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D736C", gUnknown_080D736C, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D737C", gUnknown_080D737C, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D739C", gUnknown_080D739C, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73C0", gUnknown_080D73C0, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73C8", gUnknown_080D73C8, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73D0", gUnknown_080D73D0, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7430", gUnknown_080D7430, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7438", gUnknown_080D7438, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7440", gUnknown_080D7440, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7448", gUnknown_080D7448, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7450", gUnknown_080D7450, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7458", gUnknown_080D7458, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7460", gUnknown_080D7460, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7468", gUnknown_080D7468, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7470", gUnknown_080D7470, 56u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74A8", gUnknown_080D74A8, 16u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74B8", gUnknown_080D74B8, 22u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74CE", gUnknown_080D74CE, 98u, TB_KIND_BYTES },
    { 6, "sSoundTestSongIds", sSoundTestSongIds, 248u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7628", gUnknown_080D7628, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7658", gUnknown_080D7658, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76B8", gUnknown_080D76B8, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76C0", gUnknown_080D76C0, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76F0", gUnknown_080D76F0, 80u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7740", gUnknown_080D7740, 8u, TB_KIND_BYTES },
    { 6, "sSongNames", sSongNames, 4920u, TB_KIND_SONG_NAMES },
    { 6, "gUnknown_080D8A8C", gUnknown_080D8A8C, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AAC", gUnknown_080D8AAC, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8ACC", gUnknown_080D8ACC, 16u, TB_KIND_BYTES },
    { 6, "sAnimsTimeAttackDigits", sAnimsTimeAttackDigits, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AE4", gUnknown_080D8AE4, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AEC", gUnknown_080D8AEC, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AF4", gUnknown_080D8AF4, 80u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B44", gUnknown_080D8B44, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B60", gUnknown_080D8B60, 60u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B9C", gUnknown_080D8B9C, 20u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BB0", gUnknown_080D8BB0, 40u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BD8", gUnknown_080D8BD8, 10u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BE2", gUnknown_080D8BE2, 5u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BE7", gUnknown_080D8BE7, 13u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BF4", gUnknown_080D8BF4, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C24", gUnknown_080D8C24, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C54", gUnknown_080D8C54, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C5C", gUnknown_080D8C5C, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C64", gUnknown_080D8C64, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C6C", gUnknown_080D8C6C, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C74", gUnknown_080D8C74, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8CD4", gUnknown_080D8CD4, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080D902C", gUnknown_080D902C, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9054", gUnknown_080D9054, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D907C", gUnknown_080D907C, 72u, TB_KIND_BYTES },
    { 7, "gUnknown_080D90C4", gUnknown_080D90C4, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D90FC", gUnknown_080D90FC, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9134", gUnknown_080D9134, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9164", gUnknown_080D9164, 72u, TB_KIND_BYTES },
    { 7, "gUnknown_080D91AC", gUnknown_080D91AC, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D91CC", gUnknown_080D91CC, 80u, TB_KIND_BYTES },
    { 7, "gUnknown_080D921C", gUnknown_080D921C, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D924C", gUnknown_080D924C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9264", gUnknown_080D9264, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D927C", gUnknown_080D927C, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D92AC", gUnknown_080D92AC, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D92D4", gUnknown_080D92D4, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D930C", gUnknown_080D930C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9324", gUnknown_080D9324, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D933C", gUnknown_080D933C, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9364", gUnknown_080D9364, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9394", gUnknown_080D9394, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D93AC", gUnknown_080D93AC, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9428", gUnknown_080D9428, 10u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9432", gUnknown_080D9432, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9438", gUnknown_080D9438, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D943E", gUnknown_080D943E, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9441", gUnknown_080D9441, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9444", gUnknown_080D9444, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9448", gUnknown_080D9448, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9468", gUnknown_080D9468, 5u, TB_KIND_BYTES },
    { 7, "gPlayerUnlockedMasks", gPlayerUnlockedMasks, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9474", gUnknown_080D9474, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D94A4", gUnknown_080D94A4, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D94E4", gUnknown_080D94E4, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D950C", gUnknown_080D950C, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D953C", gUnknown_080D953C, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9578", gUnknown_080D9578, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9598", gUnknown_080D9598, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95B8", gUnknown_080D95B8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95D8", gUnknown_080D95D8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95F8", gUnknown_080D95F8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9618", gUnknown_080D9618, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D961D", gUnknown_080D961D, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9624", gUnknown_080D9624, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9634", gUnknown_080D9634, 12u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9640", gUnknown_080D9640, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9668", gUnknown_080D9668, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9678", gUnknown_080D9678, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9738", gUnknown_080D9738, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080D97F8", gUnknown_080D97F8, 160u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9898", gUnknown_080D9898, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D98D8", gUnknown_080D98D8, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D98F0", gUnknown_080D98F0, 24u, TB_KIND_BYTES },
    { 7, "gTilemapIdsConnectionStatus", gTilemapIdsConnectionStatus, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9940", gUnknown_080D9940, 64u, TB_KIND_BYTES },
    { 7, "sTileInfoOpeningEggman", sTileInfoOpeningEggman, 40u, TB_KIND_BYTES },
    { 7, "sTileInfoOpeningCharacterNameTags", sTileInfoOpeningCharacterNameTags, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D99D0", gUnknown_080D99D0, 12u, TB_KIND_BYTES },
    { 7, "gUnknown_080D99DC", gUnknown_080D99DC, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A1C", gUnknown_080D9A1C, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A5C", gUnknown_080D9A5C, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A9C", gUnknown_080D9A9C, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9ADC", gUnknown_080D9ADC, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B1C", gUnknown_080D9B1C, 64u, TB_KIND_BYTES },
    { 7, "gCharacterSelectOrderLUT", gCharacterSelectOrderLUT, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B79", gUnknown_080D9B79, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B7E", gUnknown_080D9B7E, 10u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B88", gUnknown_080D9B88, 34u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BAA", gUnknown_080D9BAA, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BB2", gUnknown_080D9BB2, 14u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BC0", gUnknown_080D9BC0, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BD0", gUnknown_080D9BD0, 88u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9C28", gUnknown_080D9C28, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9C90", gUnknown_080D9C90, 120u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9D08", gUnknown_080D9D08, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9D70", gUnknown_080D9D70, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9DD8", gUnknown_080D9DD8, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E58", gUnknown_080D9E58, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E68", gUnknown_080D9E68, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E80", gUnknown_080D9E80, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E90", gUnknown_080D9E90, 120u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F08", gUnknown_080D9F08, 80u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F58", gUnknown_080D9F58, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F5C", gUnknown_080D9F5C, 33u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F7D", gUnknown_080D9F7D, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F83", gUnknown_080D9F83, 9u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F8C", gUnknown_080D9F8C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FA4", gUnknown_080D9FA4, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FBC", gUnknown_080D9FBC, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FC3", gUnknown_080D9FC3, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FCA", gUnknown_080D9FCA, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FD0", gUnknown_080D9FD0, 20u, TB_KIND_BYTES },
    { 7, "sTrueEndingPlayingGemerl", sTrueEndingPlayingGemerl, 40u, TB_KIND_BYTES },
    { 7, "sTrueEndingPlayingCream", sTrueEndingPlayingCream, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA034", gUnknown_080DA034, 30u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA054", gUnknown_080DA054, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA06C", gUnknown_080DA06C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA084", gUnknown_080DA084, 512u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA284", gUnknown_080DA284, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA28C", gUnknown_080DA28C, 30u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2AA", gUnknown_080DA2AA, 15u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2B9", gUnknown_080DA2B9, 15u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2C8", gUnknown_080DA2C8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2E8", gUnknown_080DA2E8, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2F8", gUnknown_080DA2F8, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA328", gUnknown_080DA328, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA330", gUnknown_080DA330, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA358", gUnknown_080DA358, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA360", gUnknown_080DA360, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA420", gUnknown_080DA420, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB800", gUnknown_080DB800, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB804", gUnknown_080DB804, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB824", gUnknown_080DB824, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB844", gUnknown_080DB844, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB864", gUnknown_080DB864, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB868", gUnknown_080DB868, 200u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB930", gUnknown_080DB930, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB950", gUnknown_080DB950, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB958", gUnknown_080DB958, 38u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB97E", gUnknown_080DB97E, 22u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB994", gUnknown_080DB994, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB99C", gUnknown_080DB99C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9B4", gUnknown_080DB9B4, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9D4", gUnknown_080DB9D4, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9E4", gUnknown_080DB9E4, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9EC", gUnknown_080DB9EC, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA04", gUnknown_080DBA04, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA24", gUnknown_080DBA24, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA34", gUnknown_080DBA34, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA44", gUnknown_080DBA44, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA54", gUnknown_080DBA54, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA64", gUnknown_080DBA64, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA6C", gUnknown_080DBA6C, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA74", gUnknown_080DBA74, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA8C", gUnknown_080DBA8C, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA94", gUnknown_080DBA94, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBAD8", gUnknown_080DBAD8, 160u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBB78", gUnknown_080DBB78, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBB98", gUnknown_080DBB98, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBB8", gUnknown_080DBBB8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBD8", gUnknown_080DBBD8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBF8", gUnknown_080DBBF8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC18", gUnknown_080DBC18, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC38", gUnknown_080DBC38, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC58", gUnknown_080DBC58, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC78", gUnknown_080DBC78, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC93", gUnknown_080DBC93, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCAE", gUnknown_080DBCAE, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB2", gUnknown_080DBCB2, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB5", gUnknown_080DBCB5, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB7", gUnknown_080DBCB7, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB9", gUnknown_080DBCB9, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCBB", gUnknown_080DBCBB, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCBE", gUnknown_080DBCBE, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCD9", gUnknown_080DBCD9, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCF4", gUnknown_080DBCF4, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCF9", gUnknown_080DBCF9, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCFC", gUnknown_080DBCFC, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD1C", gUnknown_080DBD1C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD34", gUnknown_080DBD34, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD3C", gUnknown_080DBD3C, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD54", gUnknown_080DBD54, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD5C", gUnknown_080DBD5C, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD64", gUnknown_080DBD64, 36u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD88", gUnknown_080DBD88, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBE50", gUnknown_080DBE50, 4u, TB_KIND_BYTES },
};

#define TABLE_SYM_COUNT ((int)ARRAY_COUNT(kTableSyms))

static const char *const kFilePaths[TABLES_STORE_FILE_COUNT] = {
    "tables/bosses_0.lua",
    "tables/bosses.lua",
    "tables/interactables.lua",
    "tables/stage_misc.lua",
    "tables/enemies_and_pal_anims.lua",
    "tables/menus.lua",
    "tables/sound_test_and_ta.lua",
    "tables/ui_and_endings.lua",
    "tables/credits.lua",
    "tables/notifications/font.lua",
    "tables/notifications/jp.lua",
    "tables/notifications/en.lua",
    "tables/notifications/de.lua",
    "tables/notifications/fr.lua",
    "tables/notifications/es.lua",
    "tables/notifications/it.lua",
};

static const TablesFileKind kFileKinds[TABLES_STORE_FILE_COUNT] = {
    TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE,
    TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE,
    TABLES_FILE_CREDITS,
    TABLES_FILE_NOTIF_FONT,
    TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS,
    TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS,
};

/* ======================== Vanilla & Mod Snapshots ======================== */

static u8 *sVanillaBundleBuf = NULL;
static u32 *sSymVanillaOffsets = NULL;
static u32 sTotalBundleBytes = 0;

static u8 sVanillaCredits[sizeof(strCredits_CreatedBy)];
static StoreNotifChar sVanillaFont[NOTIF_FONT_COUNT];

static u16 *sVanillaNotifBufs[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
static u16 *sModNotifBufs[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
static const u16 sEmptyNotif[1] = { 0x0155u };

static char sFileKeys[TABLES_STORE_FILE_COUNT][64];
static char sFileModIds[TABLES_STORE_FILE_COUNT][128];
static u32 sFileTableCounts[TABLES_STORE_FILE_COUNT];
static u32 sFileByteSizes[TABLES_STORE_FILE_COUNT];
static NameIndex sFileIndex;
static bool8 sFileIndexReady = FALSE;
static bool8 sInitialized = FALSE;

/* ======================== Packing Helpers ======================== */

static void PackEntry40(const JsonValue *obj, u8 dst[40], bool32 spaceToZero)
{
    const char *text = Json_GetString(obj, "text", "");
    size_t len = strlen(text);
    u16 unk22 = (u16)Json_GetInt(obj, "unk22", 0);
    s16 unk24 = (s16)Json_GetInt(obj, "unk24", 0);
    const JsonValue *d26 = Json_Get(obj, "data26");

    memset(dst, 0, 40);
    if (len > 32) {
        len = 32;
    }
    dst[0] = (u8)len;
    for (size_t i = 0; i < len; i++) {
        u8 ch = (u8)text[i];
        if (spaceToZero && ch == ' ') {
            ch = '0';
        }
        dst[1 + i] = ch;
    }
    dst[0x22] = (u8)(unk22 & 0xFFu);
    dst[0x23] = (u8)((unk22 >> 8) & 0xFFu);
    dst[0x24] = (u8)((u16)unk24 & 0xFFu);
    dst[0x25] = (u8)(((u16)unk24 >> 8) & 0xFFu);
    if (d26 != NULL && d26->type == JSON_ARRAY) {
        if (d26->count >= 1) dst[0x26] = (u8)((int)d26->items[0]->numVal & 0xFF);
        if (d26->count >= 2) dst[0x27] = (u8)((int)d26->items[1]->numVal & 0xFF);
    }
}

static bool32 ApplyBundleJson(int bidx, const JsonValue *root, bool32 strict, char *err, size_t errSize)
{
    if (root == NULL || root->type != JSON_OBJECT) {
        snprintf(err, errSize, "expected Lua table");
        return FALSE;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        const TableSymDesc *d = &kTableSyms[i];
        if (d->bundle != (u8)bidx) {
            continue;
        }
        const JsonValue *v = Json_Get(root, d->name);
        if (v == NULL) {
            if (strict) {
                snprintf(err, errSize, "missing symbol '%s'", d->name);
                return FALSE;
            }
            continue;
        }
        if (d->kind == TB_KIND_ASCII) {
            if (v->type != JSON_STRING) {
                snprintf(err, errSize, "'%s' must be a string", d->name);
                return FALSE;
            }
            memset(d->ram, 0, d->byteSize);
            size_t len = strlen(v->strVal);
            if (d->byteSize > 0) {
                if (len >= d->byteSize) len = d->byteSize - 1;
                memcpy(d->ram, v->strVal, len);
            }
        } else if (d->kind == TB_KIND_SONG_NAMES) {
            if (v->type != JSON_ARRAY || v->count * 40u != d->byteSize) {
                snprintf(err, errSize, "'%s' must have %u entries", d->name, (unsigned)(d->byteSize / 40u));
                return FALSE;
            }
            for (size_t k = 0; k < v->count; k++) {
                PackEntry40(v->items[k], d->ram + k * 40u, FALSE);
            }
        } else {
            if (v->type != JSON_ARRAY || v->count != d->byteSize) {
                snprintf(err, errSize, "'%s' has %zu bytes, expected %u", d->name, v->type == JSON_ARRAY ? v->count : 0u,
                         (unsigned)d->byteSize);
                return FALSE;
            }
            for (size_t k = 0; k < d->byteSize; k++) {
                d->ram[k] = (u8)((int)v->items[k]->numVal & 0xFF);
            }
        }
    }
    return TRUE;
}

static bool32 ApplyCreditsJson(const JsonValue *root, char *err, size_t errSize)
{
    const JsonValue *entries = (root != NULL) ? Json_Get(root, "entries") : NULL;
    if (entries == NULL || entries->type != JSON_ARRAY || entries->count * 40u != sizeof(strCredits_CreatedBy)) {
        snprintf(err, errSize, "expected %u credit entries", (unsigned)(sizeof(strCredits_CreatedBy) / 40u));
        return FALSE;
    }
    for (size_t i = 0; i < entries->count; i++) {
        PackEntry40(entries->items[i], strCredits_CreatedBy + i * 40u, TRUE);
    }
    return TRUE;
}

static bool32 ApplyNotifFontJson(const JsonValue *root, char *err, size_t errSize)
{
    const JsonValue *glyphs = (root != NULL) ? Json_Get(root, "glyphs") : NULL;
    if (glyphs == NULL || glyphs->type != JSON_ARRAY || glyphs->count != NOTIF_FONT_COUNT) {
        snprintf(err, errSize, "expected %d font glyphs", NOTIF_FONT_COUNT);
        return FALSE;
    }
    for (size_t i = 0; i < NOTIF_FONT_COUNT; i++) {
        const JsonValue *g = glyphs->items[i];
        gNotificationTextFont[i].anim = (u16)Json_GetInt(g, "anim", 0);
        gNotificationTextFont[i].pattern = (u8)Json_GetInt(g, "pattern", 0);
        gNotificationTextFont[i].unk3 = (u8)Json_GetInt(g, "unk3", 0);
        gNotificationTextFont[i].unk4 = (u8)Json_GetInt(g, "unk4", 0);
        gNotificationTextFont[i].pad = 0;
    }
    return TRUE;
}

static bool32 ApplyNotifStringsJson(int lang, const JsonValue *root, u16 *dstBufs[NOTIF_STR_COUNT], char *err, size_t errSize)
{
    const JsonValue *strs = (root != NULL) ? Json_Get(root, "strings") : NULL;
    u16 tmp[512];
    if (strs == NULL || strs->type != JSON_ARRAY) {
        snprintf(err, errSize, "missing 'strings' array");
        return FALSE;
    }
    for (int i = 0; i < NOTIF_STR_COUNT; i++) {
        free(dstBufs[i]);
        dstBufs[i] = NULL;
        sNotificationTexts[lang][i] = sEmptyNotif;
    }
    for (size_t i = 0; i < strs->count && i < NOTIF_STR_COUNT; i++) {
        const JsonValue *v = strs->items[i];
        if (v == NULL || v->type != JSON_STRING || v->strVal[0] == '\0') {
            continue;
        }
        size_t n = NotifText_DecodeUtf8(v->strVal, tmp, ARRAY_COUNT(tmp));
        if (n > 0) {
            u16 *buf = (u16 *)malloc(n * sizeof(u16));
            if (buf == NULL) {
                snprintf(err, errSize, "out of memory");
                return FALSE;
            }
            memcpy(buf, tmp, n * sizeof(u16));
            dstBufs[i] = buf;
            sNotificationTexts[lang][i] = buf;
        }
    }
    return TRUE;
}

/* ======================== File Registry ======================== */

static void StripExtension(const char *path, char *key, size_t keySize)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot != NULL && (slash == NULL || dot > slash)) {
        size_t len = (size_t)(dot - path);
        if (len >= keySize) len = keySize - 1;
        memcpy(key, path, len);
        key[len] = '\0';
    } else {
        snprintf(key, keySize, "%s", path);
    }
}

static const char *FileKeyAt(void *ud, u32 index)
{
    (void)ud;
    return sFileKeys[index];
}

/* ======================== Parallel Init Worker ======================== */

typedef struct {
    bool8 ok[TABLES_STORE_FILE_COUNT];
} LoadCtx;

static void LoadFileWorker(u32 index, void *user)
{
    LoadCtx *ctx = (LoadCtx *)user;
    char full[1400], err[256];
    JsonValue *root;

    err[0] = '\0';
    if (!AssetFiles_Locate(kFilePaths[index], full, sizeof(full))) {
        fprintf(stderr, "[TABLES] %s: missing\n", kFilePaths[index]);
        return;
    }
    root = LuaData_ParseFile(full, err, sizeof(err));
    if (root == NULL) {
        fprintf(stderr, "[TABLES] %s: %s\n", kFilePaths[index], err);
        return;
    }

    bool32 ok = FALSE;
    if (index < 8u) {
        ok = ApplyBundleJson((int)index, root, TRUE, err, sizeof(err));
    } else if (index == 8u) {
        ok = ApplyCreditsJson(root, err, sizeof(err));
    } else if (index == 9u) {
        ok = ApplyNotifFontJson(root, err, sizeof(err));
    } else {
        ok = ApplyNotifStringsJson((int)(index - 10u), root, sVanillaNotifBufs[index - 10u], err, sizeof(err));
    }
    Json_Free(root);
    if (!ok) {
        fprintf(stderr, "[TABLES] %s: %s\n", kFilePaths[index], err);
        return;
    }
    ctx->ok[index] = TRUE;
}

/* ======================== Public Lifecycle API ======================== */

bool32 TablesStore_Init(void)
{
    LoadCtx ctx;
    u32 offset = 0;

    if (sInitialized) {
        return TRUE;
    }

    memset(&ctx, 0, sizeof(ctx));
    memset(sFileTableCounts, 0, sizeof(sFileTableCounts));
    memset(sFileByteSizes, 0, sizeof(sFileByteSizes));

    sSymVanillaOffsets = (u32 *)calloc((size_t)TABLE_SYM_COUNT, sizeof(u32));
    if (sSymVanillaOffsets == NULL) {
        return FALSE;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        sSymVanillaOffsets[i] = offset;
        offset += kTableSyms[i].byteSize;
        sFileTableCounts[kTableSyms[i].bundle]++;
        sFileByteSizes[kTableSyms[i].bundle] += kTableSyms[i].byteSize;
    }
    sTotalBundleBytes = offset;
    sVanillaBundleBuf = (u8 *)calloc(1, sTotalBundleBytes > 0 ? sTotalBundleBytes : 1u);
    if (sVanillaBundleBuf == NULL) {
        TablesStore_Shutdown();
        return FALSE;
    }

    sFileTableCounts[8] = 127u;
    sFileByteSizes[8] = (u32)sizeof(strCredits_CreatedBy);
    sFileTableCounts[9] = NOTIF_FONT_COUNT;
    sFileByteSizes[9] = (u32)sizeof(gNotificationTextFont);
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        sFileTableCounts[10 + l] = NOTIF_STR_COUNT;
        sFileByteSizes[10 + l] = 0;
    }

    Platform_RunParallel(TABLES_STORE_FILE_COUNT, LoadFileWorker, &ctx);

    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        if (!ctx.ok[i]) {
            TablesStore_Shutdown();
            return FALSE;
        }
    }

    /* Snapshot vanilla RAM state for fast zero-leak reset */
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        memcpy(sVanillaBundleBuf + sSymVanillaOffsets[i], kTableSyms[i].ram, kTableSyms[i].byteSize);
    }
    memcpy(sVanillaCredits, strCredits_CreatedBy, sizeof(strCredits_CreatedBy));
    memcpy(sVanillaFont, gNotificationTextFont, sizeof(gNotificationTextFont));

    NameIndex_Init(&sFileIndex);
    sFileIndexReady = TRUE;
    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        StripExtension(kFilePaths[i], sFileKeys[i], sizeof(sFileKeys[i]));
        sFileModIds[i][0] = '\0';
        NameIndex_Put(&sFileIndex, sFileKeys[i], (u32)i, FileKeyAt, NULL);
    }

    sInitialized = TRUE;
    return TRUE;
}

void TablesStore_Reset(void)
{
    if (!sInitialized) {
        return;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        memcpy(kTableSyms[i].ram, sVanillaBundleBuf + sSymVanillaOffsets[i], kTableSyms[i].byteSize);
    }
    memcpy(strCredits_CreatedBy, sVanillaCredits, sizeof(strCredits_CreatedBy));
    memcpy(gNotificationTextFont, sVanillaFont, sizeof(gNotificationTextFont));
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        for (int s = 0; s < NOTIF_STR_COUNT; s++) {
            free(sModNotifBufs[l][s]);
            sModNotifBufs[l][s] = NULL;
            sNotificationTexts[l][s] = (sVanillaNotifBufs[l][s] != NULL) ? sVanillaNotifBufs[l][s] : sEmptyNotif;
        }
    }
    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        sFileModIds[i][0] = '\0';
    }
}

static void LogModTablesError(const char *modId, const char *gamePath, const char *modPath, const char *reason)
{
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: %s; the game's file is kept", gamePath, reason);
    fprintf(stderr, "[MOD] %s: %s (in place of %s): %s; the game's file is kept\n", (modId != NULL) ? modId : "?", modPath, gamePath,
            reason);
    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
}

void TablesStore_ApplyMods(void)
{
    if (!sInitialized) {
        return;
    }
    TablesStore_Reset();

    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        const char *modId = NULL;
        const char *path = ModAsset_FilePath(sFileKeys[i], &modId);
        char err[256];
        JsonValue *root;
        bool32 ok = FALSE;
        if (path == NULL) {
            continue;
        }
        err[0] = '\0';
        root = LuaData_ParseFile(path, err, sizeof(err));
        if (root == NULL) {
            LogModTablesError(modId, kFilePaths[i], path, err);
            continue;
        }
        if (i < 8) {
            ok = ApplyBundleJson(i, root, FALSE, err, sizeof(err));
        } else if (i == 8) {
            ok = ApplyCreditsJson(root, err, sizeof(err));
        } else if (i == 9) {
            ok = ApplyNotifFontJson(root, err, sizeof(err));
        } else {
            ok = ApplyNotifStringsJson(i - 10, root, sModNotifBufs[i - 10], err, sizeof(err));
        }
        Json_Free(root);
        if (!ok) {
            if (i < 8) {
                for (int s = 0; s < TABLE_SYM_COUNT; s++) {
                    if (kTableSyms[s].bundle == (u8)i) {
                        memcpy(kTableSyms[s].ram, sVanillaBundleBuf + sSymVanillaOffsets[s], kTableSyms[s].byteSize);
                    }
                }
            } else if (i >= 10) {
                int lang = i - 10;
                for (int s = 0; s < NOTIF_STR_COUNT; s++) {
                    free(sModNotifBufs[lang][s]);
                    sModNotifBufs[lang][s] = NULL;
                    sNotificationTexts[lang][s] = (sVanillaNotifBufs[lang][s] != NULL) ? sVanillaNotifBufs[lang][s] : sEmptyNotif;
                }
            }
            LogModTablesError(modId, kFilePaths[i], path, err);
        } else {
            snprintf(sFileModIds[i], sizeof(sFileModIds[i]), "%s", (modId != NULL) ? modId : "");
        }
    }
}

void TablesStore_Shutdown(void)
{
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        for (int s = 0; s < NOTIF_STR_COUNT; s++) {
            free(sModNotifBufs[l][s]);
            sModNotifBufs[l][s] = NULL;
            free(sVanillaNotifBufs[l][s]);
            sVanillaNotifBufs[l][s] = NULL;
            sNotificationTexts[l][s] = sEmptyNotif;
        }
    }
    free(sVanillaBundleBuf);
    sVanillaBundleBuf = NULL;
    free(sSymVanillaOffsets);
    sSymVanillaOffsets = NULL;
    sTotalBundleBytes = 0;

    if (sFileIndexReady) {
        NameIndex_Free(&sFileIndex);
        sFileIndexReady = FALSE;
    }
    sInitialized = FALSE;
}

/* ======================== sa3.assets Inspection API ======================== */

int TablesStore_FileCount(void) { return sInitialized ? TABLES_STORE_FILE_COUNT : 0; }

const char *TablesStore_FilePath(int index)
{
    return (index >= 0 && index < TABLES_STORE_FILE_COUNT) ? kFilePaths[index] : NULL;
}

int TablesStore_Find(const char *path)
{
    char key[64];
    if (!sFileIndexReady || path == NULL || path[0] == '\0' || strlen(path) >= sizeof(key)) {
        return -1;
    }
    StripExtension(path, key, sizeof(key));
    return NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
}

bool32 TablesStore_Get(int index, TablesFileInfo *out)
{
    if (index < 0 || index >= TABLES_STORE_FILE_COUNT || out == NULL) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    out->kind = kFileKinds[index];
    out->path = kFilePaths[index];
    out->modId = (sFileModIds[index][0] != '\0') ? sFileModIds[index] : NULL;
    out->tableCount = sFileTableCounts[index];
    out->byteSize = sFileByteSizes[index];
    return TRUE;
}

