#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/notif_text_codec.h"
#include "platform/shared/platform_paths.h"

#define TABLES_MANIFEST_VERSION 1
#define TABLES_MANIFEST_FILE    ".tables_manifest"
#define ROM_BASE_ADDR           0x08000000U

#define ROM_SONG_NAMES_OFF   0x0D7748U /* 882504: 123 * 40 bytes */
#define ROM_SONG_NAMES_COUNT 123U
#define ROM_CREDITS_OFF      0x0DA428U /* 893992: 127 * 40 bytes */
#define ROM_CREDITS_COUNT    127U

#define ROM_NOTIF_FONT_OFF   0x6835B8U /* 337 * 8 bytes */
#define ROM_NOTIF_FONT_COUNT 337U
#define ROM_NOTIF_PTRS_OFF   0xE7D278U /* 6 langs * 256 u32 ptrs */

/* 4 ASCII UI strings in tables/menus.lua */
#define ROM_STR_SELECT_STAGE_OFF 0x0D6F24U /* 16 B */
#define ROM_STR_ZONE_N_ACT_N_OFF 0x0D6F34U /* 16 B */
#define ROM_STR_PRESS_A_BTN_OFF  0x0D6F44U /* 12 B */
#define ROM_STR_PLEASE_WAIT_OFF  0x0D6F50U /* 12 B */

typedef struct {
    const char *name;
    u32 off;
    u32 size;
} TableSpan;

static const TableSpan kBosses0[] = {
    { "gUnknown_080D56DC", 0x0D56DCU, 20U },
    { "gUnknown_080D56F0", 0x0D56F0U, 52U },
    { "gUnknown_080D5724", 0x0D5724U, 8U },
    { "gUnknown_080D572C", 0x0D572CU, 16U },
    { "gUnknown_080D573C", 0x0D573CU, 16U },
    { "gUnknown_080D574C", 0x0D574CU, 16U },
    { "gUnknown_080D575C", 0x0D575CU, 36U },
    { "gUnknown_080D5780", 0x0D5780U, 64U },
    { "gUnknown_080D57C0", 0x0D57C0U, 5U },
    { "gUnknown_080D57C5", 0x0D57C5U, 7U },
};

static const TableSpan kBosses[] = {
    { "gUnknown_080D58CC", 0x0D58CCU, 20U },
    { "gUnknown_080D58E0", 0x0D58E0U, 20U },
    { "sBoss7AnimsCockpit", 0x0D58F4U, 16U },
    { "gUnknown_080D5904", 0x0D5904U, 40U },
    { "gUnknown_080D592C", 0x0D592CU, 20U },
    { "gUnknown_080D5940", 0x0D5940U, 20U },
    { "gUnknown_080D5954", 0x0D5954U, 36U },
    { "gUnknown_080D5978", 0x0D5978U, 32U },
    { "gUnknown_080D5998", 0x0D5998U, 84U },
    { "gUnknown_080D59EC", 0x0D59ECU, 16U },
    { "gUnknown_080D59FC", 0x0D59FCU, 24U },
    { "gUnknown_080D5A14", 0x0D5A14U, 48U },
    { "gUnknown_080D5A44", 0x0D5A44U, 32U },
    { "gUnknown_080D5A64", 0x0D5A64U, 8U },
    { "gUnknown_080D5A6C", 0x0D5A6CU, 120U },
    { "gUnknown_080D5AE4", 0x0D5AE4U, 4U },
    { "gUnknown_080D5AE8", 0x0D5AE8U, 14U },
    { "gUnknown_080D5AF6", 0x0D5AF6U, 10U },
    { "gUnknown_080D5B78", 0x0D5B78U, 16U },
    { "gUnknown_080D5B88", 0x0D5B88U, 40U },
    { "gUnknown_080D5BB0", 0x0D5BB0U, 40U },
    { "gUnknown_080D5BD8", 0x0D5BD8U, 20U },
    { "gUnknown_080D5BEC", 0x0D5BECU, 28U },
    { "sBossFinalAnimsHandsLeft", 0x0D5C08U, 24U },
    { "sBossFinalAnimsHandsRight", 0x0D5C20U, 24U },
    { "gUnknown_080D5C38", 0x0D5C38U, 16U },
    { "gUnknown_080D5C48", 0x0D5C48U, 8U },
    { "gUnknown_080D5C50", 0x0D5C50U, 20U },
    { "gUnknown_080D5C64", 0x0D5C64U, 12U },
    { "gUnknown_080D5C70", 0x0D5C70U, 8U },
    { "gUnknown_080D5C78", 0x0D5C78U, 8U },
    { "gUnknown_080D5C80", 0x0D5C80U, 32U },
    { "gUnknown_080D5CA0", 0x0D5CA0U, 4U },
    { "gUnknown_080D5CA4", 0x0D5CA4U, 4U },
    { "sBossExtraAnimsChaosEmeralds", 0x0D5CA8U, 44U },
    { "gUnknown_080D5CD4", 0x0D5CD4U, 56U },
    { "gAnimPatternBossExtraElectricSpark", 0x0D5D0CU, 12U },
    { "gUnknown_080D5D18", 0x0D5D18U, 8U },
    { "gUnknown_080D5D20", 0x0D5D20U, 16U },
    { "gUnknown_080D5D30", 0x0D5D30U, 32U },
    { "gUnknown_080D5D50", 0x0D5D50U, 20U },
    { "gUnknown_080D5D64", 0x0D5D64U, 128U },
    { "gUnknown_080D5DE4", 0x0D5DE4U, 128U },
    { "gUnknown_080D5E64", 0x0D5E64U, 32U },
    { "gUnknown_080D5E84", 0x0D5E84U, 320U },
    { "gUnknown_080D5FC4", 0x0D5FC4U, 336U },
};

static const TableSpan kInteractables[] = {
    { "gUnknown_080CF51C", 0x0CF51CU, 80U },
    { "gUnknown_080CF56C", 0x0CF56CU, 24U },
    { "sWindupOffsets", 0x0CF584U, 12U },
    { "gUnknown_080CF590", 0x0CF590U, 72U },
    { "gUnknown_080CF5D8", 0x0CF5D8U, 96U },
    { "gUnknown_080CF638", 0x0CF638U, 72U },
    { "sOamFlags", 0x0CF680U, 16U },
    { "gUnknown_080CF690", 0x0CF690U, 12U },
    { "sTileInfoBtnPlatforms", 0x0CF69CU, 44U },
    { "sTileInfoTimerDigits", 0x0CF6C8U, 168U },
    { "gUnknown_080CF770", 0x0CF770U, 56U },
    { "gTileInfoAnimals", 0x0CF7A8U, 168U },
    { "sSwitchesPositions", 0x0CF850U, 20U },
    { "gUnknown_080CF864", 0x0CF864U, 7U },
    { "gUnknown_080CF86B", 0x0CF86BU, 5U },
    { "gUnknown_080CF870", 0x0CF870U, 48U },
    { "gUnknown_080CF8A0", 0x0CF8A0U, 4U },
    { "gUnknown_080CF8A4", 0x0CF8A4U, 24U },
    { "gUnknown_080CF8BC", 0x0CF8BCU, 122U },
    { "gUnknown_080CF936", 0x0CF936U, 120U },
    { "sFrameCountPerSecond", 0x0CF9AEU, 122U },
    { "gUnknown_080CFA28", 0x0CFA28U, 22U },
    { "gUnknown_080CFA3E", 0x0CFA3EU, 16U },
    { "gUnknown_080CFA4E", 0x0CFA4EU, 2U },
    { "sBonusLifeIconVariants", 0x0CFA50U, 8U },
    { "sUfoActs", 0x0CFBC0U, 8U },
    { "gUnknown_080CFBC8", 0x0CFBC8U, 12U },
    { "gUnknown_080CFBD4", 0x0CFBD4U, 36U },
    { "gUnknown_080CFBF8", 0x0CFBF8U, 18U },
    { "gUnknown_080CFC0A", 0x0CFC0AU, 36U },
    { "gUnknown_080CFC2E", 0x0CFC2EU, 18U },
    { "gUnknown_080CFC40", 0x0CFC40U, 48U },
    { "gUnknown_080CFC70", 0x0CFC70U, 30U },
    { "gUnknown_080CFC8E", 0x0CFC8EU, 36U },
    { "gUnknown_080CFCB2", 0x0CFCB2U, 30U },
    { "gUnknown_080CFCD0", 0x0CFCD0U, 24U },
    { "gUnknown_080CFCE8", 0x0CFCE8U, 30U },
    { "gUnknown_080CFD06", 0x0CFD06U, 60U },
    { "gUnknown_080CFD42", 0x0CFD42U, 30U },
    { "gUnknown_080CFD60", 0x0CFD60U, 24U },
    { "gUnknown_080CFD78", 0x0CFD78U, 66U },
    { "gUnknown_080CFDBA", 0x0CFDBAU, 36U },
    { "gUnknown_080CFDDE", 0x0CFDDEU, 18U },
    { "gUnknown_080CFDF0", 0x0CFDF0U, 36U },
    { "gUnknown_080CFE14", 0x0CFE14U, 18U },
    { "gUnknown_080CFE26", 0x0CFE26U, 30U },
    { "gUnknown_080CFE44", 0x0CFE44U, 18U },
    { "gUnknown_080CFE56", 0x0CFE56U, 24U },
    { "gUnknown_080CFE6E", 0x0CFE6EU, 30U },
    { "gUnknown_080CFE8C", 0x0CFE8CU, 30U },
    { "gUnknown_080CFEAA", 0x0CFEAAU, 30U },
    { "gUnknown_080CFEC8", 0x0CFEC8U, 36U },
    { "gUnknown_080CFEEC", 0x0CFEECU, 30U },
    { "gUnknown_080CFF0A", 0x0CFF0AU, 24U },
    { "gUnknown_080CFF22", 0x0CFF22U, 36U },
    { "gUnknown_080CFF46", 0x0CFF46U, 24U },
    { "gUnknown_080CFF5E", 0x0CFF5EU, 30U },
    { "gUnknown_080CFF7C", 0x0CFF7CU, 18U },
    { "gUnknown_080CFF8E", 0x0CFF8EU, 30U },
    { "gUnknown_080CFFAC", 0x0CFFACU, 24U },
    { "gUnknown_080CFFC4", 0x0CFFC4U, 18U },
    { "gUnknown_080CFFD6", 0x0CFFD6U, 30U },
    { "gUnknown_080CFFF4", 0x0CFFF4U, 18U },
    { "gUnknown_080D0006", 0x0D0006U, 18U },
    { "gUnknown_080D0018", 0x0D0018U, 18U },
    { "gUnknown_080D002A", 0x0D002AU, 42U },
    { "gUnknown_080D0054", 0x0D0054U, 30U },
    { "gUnknown_080D0072", 0x0D0072U, 24U },
    { "gUnknown_080D008A", 0x0D008AU, 42U },
    { "gUnknown_080D00B4", 0x0D00B4U, 24U },
    { "gUnknown_080D00CC", 0x0D00CCU, 18U },
    { "gUnknown_080D00DE", 0x0D00DEU, 30U },
    { "gUnknown_080D00FC", 0x0D00FCU, 18U },
    { "gUnknown_080D010E", 0x0D010EU, 36U },
    { "gUnknown_080D0132", 0x0D0132U, 18U },
    { "gUnknown_080D0144", 0x0D0144U, 6U },
    { "gUnknown_080D014C", 0x0D014CU, 448U },
    { "gUnknown_080D030C", 0x0D030CU, 28U },
};

static const TableSpan kStageMisc[] = {
    { "gMedalTimes", 0x0D1A40U, 292U },
    { "gUnknown_080D1B64", 0x0D1B64U, 12U },
    { "gUnknown_080D1B70", 0x0D1B70U, 12U },
    { "gUnknown_080D1B7C", 0x0D1B7CU, 12U },
    { "gUnknown_080D1B88", 0x0D1B88U, 12U },
    { "gUnknown_080D1B94", 0x0D1B94U, 12U },
    { "gUnknown_080D1BA0", 0x0D1BA0U, 12U },
    { "gUnknown_080D1BAC", 0x0D1BACU, 12U },
    { "gUnknown_080D1BB8", 0x0D1BB8U, 12U },
    { "gUnknown_080D1BC4", 0x0D1BC4U, 40U },
    { "gUnknown_080D1BEC", 0x0D1BECU, 10U },
    { "gUnknown_080D1BF6", 0x0D1BF6U, 10U },
};

static const TableSpan kEnemiesPalAnims[] = {
    { "gUnknown_080D1E20", 0x0D1E20U, 16U },
    { "gUnknown_080D1E30", 0x0D1E30U, 32U },
    { "gUnknown_080D1E50", 0x0D1E50U, 3U },
    { "gUnknown_080D1E54", 0x0D1E54U, 48U },
    { "gUnknown_080D1E84", 0x0D1E84U, 16U },
    { "sTileInfoGekoGeko", 0x0D1E94U, 24U },
    { "gUnknown_080D1EAC", 0x0D1EACU, 24U },
    { "gUnknown_080D1EC4", 0x0D1EC4U, 8U },
    { "gUnknown_080D1ECC", 0x0D1ECCU, 24U },
    { "gUnknown_080D1EE4", 0x0D1EE4U, 16U },
    { "gUnknown_080D1EF4", 0x0D1EF4U, 24U },
    { "gUnknown_080D1F0C", 0x0D1F0CU, 16U },
    { "gUnknown_080D1F1C", 0x0D1F1CU, 16U },
    { "gUnknown_080D1F2C", 0x0D1F2CU, 32U },
    { "gUnknown_080D1F4C", 0x0D1F4CU, 16U },
    { "gUnknown_080D1F5C", 0x0D1F5CU, 16U },
    { "gUnknown_080D1F6C", 0x0D1F6CU, 16U },
    { "gUnknown_080D1F7C", 0x0D1F7CU, 16U },
    { "gUnknown_080D1F8C", 0x0D1F8CU, 32U },
    { "gUnknown_080D1FAC", 0x0D1FACU, 3U },
    { "gUnknown_080D1FB0", 0x0D1FB0U, 16U },
    { "gUnknown_080D1FC0", 0x0D1FC0U, 16U },
    { "gUnknown_080D1FD0", 0x0D1FD0U, 32U },
    { "gUnknown_080D1FF0", 0x0D1FF0U, 8U },
    { "gUnknown_080D1FF8", 0x0D1FF8U, 12U },
    { "gUnknown_080D2004", 0x0D2004U, 16U },
    { "gUnknown_080D2014", 0x0D2014U, 16U },
    { "gUnknown_080D2024", 0x0D2024U, 16U },
    { "gUnknown_080D2034", 0x0D2034U, 16U },
    { "gUnknown_080D2044", 0x0D2044U, 40U },
    { "gUnknown_080D20AC", 0x0D20ACU, 4U },
    { "gUnknown_080D20B0", 0x0D20B0U, 8U },
    { "gUnknown_080D20B8", 0x0D20B8U, 12U },
    { "gUnknown_080D20C4", 0x0D20C4U, 72U },
    { "gUnknown_080D210C", 0x0D210CU, 32U },
    { "gUnknown_080D212C", 0x0D212CU, 48U },
    { "gUnknown_080D215C", 0x0D215CU, 32U },
    { "gUnknown_080D217C", 0x0D217CU, 4U },
    { "gUnknown_080D2180", 0x0D2180U, 24U },
    { "gUnknown_080D2198", 0x0D2198U, 32U },
    { "gUnknown_080D21B8", 0x0D21B8U, 68U },
    { "gUnknown_080D21FC", 0x0D21FCU, 68U },
    { "gUnknown_080D2240", 0x0D2240U, 68U },
    { "gUnknown_080D2284", 0x0D2284U, 68U },
    { "gUnknown_080D22F8", 0x0D22F8U, 240U },
    { "gUnknown_080D23F4", 0x0D23F4U, 272U },
    { "gUnknown_080D2504", 0x0D2504U, 272U },
    { "gUnknown_080D2614", 0x0D2614U, 68U },
    { "gUnknown_080D2658", 0x0D2658U, 68U },
    { "gUnknown_080D269C", 0x0D269CU, 204U },
    { "gUnknown_080D2768", 0x0D2768U, 204U },
    { "gUnknown_080D287C", 0x0D287CU, 408U },
    { "gUnknown_080D2A14", 0x0D2A14U, 408U },
    { "gUnknown_080D2BAC", 0x0D2BACU, 408U },
    { "gUnknown_080D2D68", 0x0D2D68U, 544U },
    { "gUnknown_080D2F94", 0x0D2F94U, 60U },
    { "gUnknown_080D2FD0", 0x0D2FD0U, 12U },
    { "gUnknown_080D2FDC", 0x0D2FDCU, 60U },
    { "gUnknown_080D3018", 0x0D3018U, 8U },
    { "gUnknown_080D3020", 0x0D3020U, 68U },
    { "gUnknown_080D3064", 0x0D3064U, 20U },
    { "gUnknown_080D3078", 0x0D3078U, 28U },
    { "gUnknown_080D3094", 0x0D3094U, 8U },
    { "gUnknown_080D309C", 0x0D309CU, 24U },
    { "gUnknown_080D30B4", 0x0D30B4U, 144U },
    { "gUnknown_080D3144", 0x0D3144U, 576U },
    { "gUnknown_080D3384", 0x0D3384U, 576U },
    { "gUnknown_080D35C4", 0x0D35C4U, 576U },
    { "gUnknown_080D38A0", 0x0D38A0U, 144U },
    { "gUnknown_080D3930", 0x0D3930U, 68U },
    { "gUnknown_080D3974", 0x0D3974U, 68U },
    { "gUnknown_080D39B8", 0x0D39B8U, 1056U },
    { "gUnknown_080D3E08", 0x0D3E08U, 4508U },
    { "gUnknown_080D4FA4", 0x0D4FA4U, 340U },
    { "gUnknown_080D5110", 0x0D5110U, 144U },
    { "gUnknown_080D51AC", 0x0D51ACU, 144U },
    { "gUnknown_080D5248", 0x0D5248U, 52U },
};

static const TableSpan kMenus[] = {
    { "gUnknown_080D6114", 0x0D6114U, 96U },
    { "gUnknown_080D6174", 0x0D6174U, 96U },
    { "gUnknown_080D61D4", 0x0D61D4U, 96U },
    { "gUnknown_080D6234", 0x0D6234U, 96U },
    { "gUnknown_080D6294", 0x0D6294U, 96U },
    { "gUnknown_080D62F4", 0x0D62F4U, 96U },
    { "gUnknown_080D6354", 0x0D6354U, 96U },
    { "gUnknown_080D63B4", 0x0D63B4U, 96U },
    { "gUnknown_080D6414", 0x0D6414U, 96U },
    { "gUnknown_080D6474", 0x0D6474U, 96U },
    { "gUnknown_080D64D4", 0x0D64D4U, 96U },
    { "gUnknown_080D6534", 0x0D6534U, 96U },
    { "gUnknown_080D6594", 0x0D6594U, 96U },
    { "gUnknown_080D65F4", 0x0D65F4U, 96U },
    { "gUnknown_080D6654", 0x0D6654U, 32U },
    { "gUnknown_080D6674", 0x0D6674U, 32U },
    { "gUnknown_080D6694", 0x0D6694U, 32U },
    { "sAnimsMenuChao", 0x0D66B4U, 16U },
    { "gUnknown_080D66C4", 0x0D66C4U, 8U },
    { "gUnknown_080D66CC", 0x0D66CCU, 12U },
    { "gUnknown_080D66D8", 0x0D66D8U, 128U },
    { "gUnknown_080D6770", 0x0D6770U, 16U },
    { "gUnknown_080D6780", 0x0D6780U, 24U },
    { "gUnknown_080D6798", 0x0D6798U, 48U },
    { "gUnknown_080D67C8", 0x0D67C8U, 48U },
    { "gUnknown_080D67F8", 0x0D67F8U, 48U },
    { "gUnknown_080D6828", 0x0D6828U, 48U },
    { "gUnknown_080D6858", 0x0D6858U, 64U },
    { "gTileInfo_PressStart", 0x0D6898U, 48U },
    { "gUnknown_080D68C8", 0x0D68C8U, 8U },
    { "gUnknown_080D68D0", 0x0D68D0U, 16U },
    { "gUnknown_080D68E0", 0x0D68E0U, 34U },
    { "gUnknown_080D6902", 0x0D6902U, 12U },
    { "gUnknown_080D690E", 0x0D690EU, 14U },
    { "gUnknown_080D691C", 0x0D691CU, 48U },
    { "gUnknown_080D694C", 0x0D694CU, 10U },
    { "gUnknown_080D6956", 0x0D6956U, 10U },
    { "gUnknown_080D6960", 0x0D6960U, 384U },
    { "gUnknown_080D6AE0", 0x0D6AE0U, 8U },
    { "gUnknown_080D6AE8", 0x0D6AE8U, 96U },
    { "gUnknown_080D6B48", 0x0D6B48U, 96U },
    { "gUnknown_080D6BA8", 0x0D6BA8U, 48U },
    { "gUnknown_080D6BD8", 0x0D6BD8U, 48U },
    { "gUnknown_080D6C08", 0x0D6C08U, 20U },
    { "gUnknown_080D6E54", 0x0D6E54U, 128U },
    { "gUnknown_080D6ED4", 0x0D6ED4U, 12U },
    { "gUnknown_080D6EE0", 0x0D6EE0U, 8U },
    { "gUnknown_080D6EE8", 0x0D6EE8U, 24U },
    { "gUnknown_080D6F00", 0x0D6F00U, 12U },
    { "gUnknown_080D6F0C", 0x0D6F0CU, 24U },
    { "gUnknown_080D6F5C", 0x0D6F5CU, 192U },
    { "gUnknown_080D701C", 0x0D701CU, 8U },
    { "gUnknown_080D7024", 0x0D7024U, 48U },
    { "gUnknown_080D7054", 0x0D7054U, 48U },
    { "gUnknown_080D7084", 0x0D7084U, 48U },
    { "gUnknown_080D70B4", 0x0D70B4U, 8U },
    { "gUnknown_080D70BC", 0x0D70BCU, 16U },
    { "gUnknown_080D70CC", 0x0D70CCU, 48U },
    { "gUnknown_080D70FC", 0x0D70FCU, 56U },
    { "gUnknown_080D7134", 0x0D7134U, 96U },
    { "gUnknown_080D7194", 0x0D7194U, 48U },
    { "gUnknown_080D71C4", 0x0D71C4U, 48U },
    { "gUnknown_080D71F4", 0x0D71F4U, 8U },
    { "gUnknown_080D71FC", 0x0D71FCU, 48U },
    { "gUnknown_080D722C", 0x0D722CU, 8U },
    { "gUnknown_080D7234", 0x0D7234U, 48U },
    { "gUnknown_080D7264", 0x0D7264U, 184U },
    { "gUnknown_080D731C", 0x0D731CU, 24U },
    { "gUnknown_080D7334", 0x0D7334U, 48U },
    { "gUnknown_080D7364", 0x0D7364U, 8U },
    { "gUnknown_080D736C", 0x0D736CU, 16U },
    { "gUnknown_080D737C", 0x0D737CU, 32U },
    { "gUnknown_080D739C", 0x0D739CU, 32U },
};

static const TableSpan kSoundTestTa[] = {
    { "gUnknown_080D73C0", 0x0D73C0U, 8U },
    { "gUnknown_080D73C8", 0x0D73C8U, 8U },
    { "gUnknown_080D73D0", 0x0D73D0U, 96U },
    { "gUnknown_080D7430", 0x0D7430U, 8U },
    { "gUnknown_080D7438", 0x0D7438U, 8U },
    { "gUnknown_080D7440", 0x0D7440U, 8U },
    { "gUnknown_080D7448", 0x0D7448U, 8U },
    { "gUnknown_080D7450", 0x0D7450U, 8U },
    { "gUnknown_080D7458", 0x0D7458U, 8U },
    { "gUnknown_080D7460", 0x0D7460U, 8U },
    { "gUnknown_080D7468", 0x0D7468U, 8U },
    { "gUnknown_080D7470", 0x0D7470U, 56U },
    { "gUnknown_080D74A8", 0x0D74A8U, 16U },
    { "gUnknown_080D74B8", 0x0D74B8U, 22U },
    { "gUnknown_080D74CE", 0x0D74CEU, 98U },
    { "sSoundTestSongIds", 0x0D7530U, 248U },
    { "gUnknown_080D7628", 0x0D7628U, 48U },
    { "gUnknown_080D7658", 0x0D7658U, 96U },
    { "gUnknown_080D76B8", 0x0D76B8U, 8U },
    { "gUnknown_080D76C0", 0x0D76C0U, 48U },
    { "gUnknown_080D76F0", 0x0D76F0U, 80U },
    { "gUnknown_080D7740", 0x0D7740U, 8U },
    { "gUnknown_080D8A8C", 0x0D8A8CU, 32U },
    { "gUnknown_080D8AAC", 0x0D8AACU, 32U },
    { "gUnknown_080D8ACC", 0x0D8ACCU, 16U },
    { "sAnimsTimeAttackDigits", 0x0D8ADCU, 8U },
    { "gUnknown_080D8AE4", 0x0D8AE4U, 8U },
    { "gUnknown_080D8AEC", 0x0D8AECU, 8U },
    { "gUnknown_080D8AF4", 0x0D8AF4U, 80U },
    { "gUnknown_080D8B44", 0x0D8B44U, 8U },
    { "gUnknown_080D8B60", 0x0D8B60U, 60U },
    { "gUnknown_080D8B9C", 0x0D8B9CU, 20U },
    { "gUnknown_080D8BB0", 0x0D8BB0U, 40U },
    { "gUnknown_080D8BD8", 0x0D8BD8U, 10U },
    { "gUnknown_080D8BE2", 0x0D8BE2U, 5U },
    { "gUnknown_080D8BE7", 0x0D8BE7U, 13U },
    { "gUnknown_080D8BF4", 0x0D8BF4U, 48U },
    { "gUnknown_080D8C24", 0x0D8C24U, 48U },
    { "gUnknown_080D8C54", 0x0D8C54U, 8U },
    { "gUnknown_080D8C5C", 0x0D8C5CU, 8U },
    { "gUnknown_080D8C64", 0x0D8C64U, 8U },
    { "gUnknown_080D8C6C", 0x0D8C6CU, 8U },
    { "gUnknown_080D8C74", 0x0D8C74U, 96U },
    { "gUnknown_080D8CD4", 0x0D8CD4U, 8U },
};

static const TableSpan kUiEndings[] = {
    { "gUnknown_080D902C", 0x0D902CU, 40U },
    { "gUnknown_080D9054", 0x0D9054U, 40U },
    { "gUnknown_080D907C", 0x0D907CU, 72U },
    { "gUnknown_080D90C4", 0x0D90C4U, 56U },
    { "gUnknown_080D90FC", 0x0D90FCU, 56U },
    { "gUnknown_080D9134", 0x0D9134U, 48U },
    { "gUnknown_080D9164", 0x0D9164U, 72U },
    { "gUnknown_080D91AC", 0x0D91ACU, 32U },
    { "gUnknown_080D91CC", 0x0D91CCU, 80U },
    { "gUnknown_080D921C", 0x0D921CU, 48U },
    { "gUnknown_080D924C", 0x0D924CU, 24U },
    { "gUnknown_080D9264", 0x0D9264U, 24U },
    { "gUnknown_080D927C", 0x0D927CU, 48U },
    { "gUnknown_080D92AC", 0x0D92ACU, 40U },
    { "gUnknown_080D92D4", 0x0D92D4U, 56U },
    { "gUnknown_080D930C", 0x0D930CU, 24U },
    { "gUnknown_080D9324", 0x0D9324U, 24U },
    { "gUnknown_080D933C", 0x0D933CU, 40U },
    { "gUnknown_080D9364", 0x0D9364U, 48U },
    { "gUnknown_080D9394", 0x0D9394U, 24U },
    { "gUnknown_080D93AC", 0x0D93ACU, 40U },
    { "gUnknown_080D9428", 0x0D9428U, 10U },
    { "gUnknown_080D9432", 0x0D9432U, 6U },
    { "gUnknown_080D9438", 0x0D9438U, 6U },
    { "gUnknown_080D943E", 0x0D943EU, 3U },
    { "gUnknown_080D9441", 0x0D9441U, 3U },
    { "gUnknown_080D9444", 0x0D9444U, 4U },
    { "gUnknown_080D9448", 0x0D9448U, 32U },
    { "gUnknown_080D9468", 0x0D9468U, 5U },
    { "gPlayerUnlockedMasks", 0x0D946DU, 5U },
    { "gUnknown_080D9474", 0x0D9474U, 48U },
    { "gUnknown_080D94A4", 0x0D94A4U, 64U },
    { "gUnknown_080D94E4", 0x0D94E4U, 40U },
    { "gUnknown_080D950C", 0x0D950CU, 48U },
    { "gUnknown_080D953C", 0x0D953CU, 40U },
    { "gUnknown_080D9578", 0x0D9578U, 32U },
    { "gUnknown_080D9598", 0x0D9598U, 32U },
    { "gUnknown_080D95B8", 0x0D95B8U, 32U },
    { "gUnknown_080D95D8", 0x0D95D8U, 32U },
    { "gUnknown_080D95F8", 0x0D95F8U, 32U },
    { "gUnknown_080D9618", 0x0D9618U, 5U },
    { "gUnknown_080D961D", 0x0D961DU, 7U },
    { "gUnknown_080D9624", 0x0D9624U, 16U },
    { "gUnknown_080D9634", 0x0D9634U, 12U },
    { "gUnknown_080D9640", 0x0D9640U, 40U },
    { "gUnknown_080D9668", 0x0D9668U, 16U },
    { "gUnknown_080D9678", 0x0D9678U, 192U },
    { "gUnknown_080D9738", 0x0D9738U, 192U },
    { "gUnknown_080D97F8", 0x0D97F8U, 160U },
    { "gUnknown_080D9898", 0x0D9898U, 64U },
    { "gUnknown_080D98D8", 0x0D98D8U, 24U },
    { "gUnknown_080D98F0", 0x0D98F0U, 24U },
    { "gTilemapIdsConnectionStatus", 0x0D9908U, 56U },
    { "gUnknown_080D9940", 0x0D9940U, 64U },
    { "sTileInfoOpeningEggman", 0x0D9980U, 40U },
    { "sTileInfoOpeningCharacterNameTags", 0x0D99A8U, 40U },
    { "gUnknown_080D99D0", 0x0D99D0U, 12U },
    { "gUnknown_080D99DC", 0x0D99DCU, 64U },
    { "gUnknown_080D9A1C", 0x0D9A1CU, 64U },
    { "gUnknown_080D9A5C", 0x0D9A5CU, 64U },
    { "gUnknown_080D9A9C", 0x0D9A9CU, 64U },
    { "gUnknown_080D9ADC", 0x0D9ADCU, 64U },
    { "gUnknown_080D9B1C", 0x0D9B1CU, 64U },
    { "gCharacterSelectOrderLUT", 0x0D9B74U, 5U },
    { "gUnknown_080D9B79", 0x0D9B79U, 5U },
    { "gUnknown_080D9B7E", 0x0D9B7EU, 10U },
    { "gUnknown_080D9B88", 0x0D9B88U, 34U },
    { "gUnknown_080D9BAA", 0x0D9BAAU, 8U },
    { "gUnknown_080D9BB2", 0x0D9BB2U, 14U },
    { "gUnknown_080D9BC0", 0x0D9BC0U, 16U },
    { "gUnknown_080D9BD0", 0x0D9BD0U, 88U },
    { "gUnknown_080D9C28", 0x0D9C28U, 104U },
    { "gUnknown_080D9C90", 0x0D9C90U, 120U },
    { "gUnknown_080D9D08", 0x0D9D08U, 104U },
    { "gUnknown_080D9D70", 0x0D9D70U, 104U },
    { "gUnknown_080D9DD8", 0x0D9DD8U, 104U },
    { "gUnknown_080D9E58", 0x0D9E58U, 16U },
    { "gUnknown_080D9E68", 0x0D9E68U, 24U },
    { "gUnknown_080D9E80", 0x0D9E80U, 16U },
    { "gUnknown_080D9E90", 0x0D9E90U, 120U },
    { "gUnknown_080D9F08", 0x0D9F08U, 80U },
    { "gUnknown_080D9F58", 0x0D9F58U, 4U },
    { "gUnknown_080D9F5C", 0x0D9F5CU, 33U },
    { "gUnknown_080D9F7D", 0x0D9F7DU, 6U },
    { "gUnknown_080D9F83", 0x0D9F83U, 9U },
    { "gUnknown_080D9F8C", 0x0D9F8CU, 24U },
    { "gUnknown_080D9FA4", 0x0D9FA4U, 24U },
    { "gUnknown_080D9FBC", 0x0D9FBCU, 7U },
    { "gUnknown_080D9FC3", 0x0D9FC3U, 7U },
    { "gUnknown_080D9FCA", 0x0D9FCAU, 6U },
    { "gUnknown_080D9FD0", 0x0D9FD0U, 20U },
    { "sTrueEndingPlayingGemerl", 0x0D9FE4U, 40U },
    { "sTrueEndingPlayingCream", 0x0DA00CU, 40U },
    { "gUnknown_080DA034", 0x0DA034U, 30U },
    { "gUnknown_080DA054", 0x0DA054U, 24U },
    { "gUnknown_080DA06C", 0x0DA06CU, 24U },
    { "gUnknown_080DA084", 0x0DA084U, 512U },
    { "gUnknown_080DA284", 0x0DA284U, 8U },
    { "gUnknown_080DA28C", 0x0DA28CU, 30U },
    { "gUnknown_080DA2AA", 0x0DA2AAU, 15U },
    { "gUnknown_080DA2B9", 0x0DA2B9U, 15U },
    { "gUnknown_080DA2C8", 0x0DA2C8U, 32U },
    { "gUnknown_080DA2E8", 0x0DA2E8U, 16U },
    { "gUnknown_080DA2F8", 0x0DA2F8U, 48U },
    { "gUnknown_080DA328", 0x0DA328U, 8U },
    { "gUnknown_080DA330", 0x0DA330U, 40U },
    { "gUnknown_080DA358", 0x0DA358U, 8U },
    { "gUnknown_080DA360", 0x0DA360U, 192U },
    { "gUnknown_080DA420", 0x0DA420U, 8U },
    { "gUnknown_080DB800", 0x0DB800U, 4U },
    { "gUnknown_080DB804", 0x0DB804U, 32U },
    { "gUnknown_080DB824", 0x0DB824U, 32U },
    { "gUnknown_080DB844", 0x0DB844U, 32U },
    { "gUnknown_080DB864", 0x0DB864U, 4U },
    { "gUnknown_080DB868", 0x0DB868U, 200U },
    { "gUnknown_080DB930", 0x0DB930U, 32U },
    { "gUnknown_080DB950", 0x0DB950U, 8U },
    { "gUnknown_080DB958", 0x0DB958U, 38U },
    { "gUnknown_080DB97E", 0x0DB97EU, 22U },
    { "gUnknown_080DB994", 0x0DB994U, 8U },
    { "gUnknown_080DB99C", 0x0DB99CU, 24U },
    { "gUnknown_080DB9B4", 0x0DB9B4U, 32U },
    { "gUnknown_080DB9D4", 0x0DB9D4U, 16U },
    { "gUnknown_080DB9E4", 0x0DB9E4U, 8U },
    { "gUnknown_080DB9EC", 0x0DB9ECU, 24U },
    { "gUnknown_080DBA04", 0x0DBA04U, 32U },
    { "gUnknown_080DBA24", 0x0DBA24U, 16U },
    { "gUnknown_080DBA34", 0x0DBA34U, 16U },
    { "gUnknown_080DBA44", 0x0DBA44U, 16U },
    { "gUnknown_080DBA54", 0x0DBA54U, 16U },
    { "gUnknown_080DBA64", 0x0DBA64U, 8U },
    { "gUnknown_080DBA6C", 0x0DBA6CU, 8U },
    { "gUnknown_080DBA74", 0x0DBA74U, 24U },
    { "gUnknown_080DBA8C", 0x0DBA8CU, 8U },
    { "gUnknown_080DBA94", 0x0DBA94U, 16U },
    { "gUnknown_080DBAD8", 0x0DBAD8U, 160U },
    { "gUnknown_080DBB78", 0x0DBB78U, 32U },
    { "gUnknown_080DBB98", 0x0DBB98U, 32U },
    { "gUnknown_080DBBB8", 0x0DBBB8U, 32U },
    { "gUnknown_080DBBD8", 0x0DBBD8U, 32U },
    { "gUnknown_080DBBF8", 0x0DBBF8U, 32U },
    { "gUnknown_080DBC18", 0x0DBC18U, 32U },
    { "gUnknown_080DBC38", 0x0DBC38U, 32U },
    { "gUnknown_080DBC58", 0x0DBC58U, 32U },
    { "gUnknown_080DBC78", 0x0DBC78U, 27U },
    { "gUnknown_080DBC93", 0x0DBC93U, 27U },
    { "gUnknown_080DBCAE", 0x0DBCAEU, 4U },
    { "gUnknown_080DBCB2", 0x0DBCB2U, 3U },
    { "gUnknown_080DBCB5", 0x0DBCB5U, 2U },
    { "gUnknown_080DBCB7", 0x0DBCB7U, 2U },
    { "gUnknown_080DBCB9", 0x0DBCB9U, 2U },
    { "gUnknown_080DBCBB", 0x0DBCBBU, 3U },
    { "gUnknown_080DBCBE", 0x0DBCBEU, 27U },
    { "gUnknown_080DBCD9", 0x0DBCD9U, 27U },
    { "gUnknown_080DBCF4", 0x0DBCF4U, 5U },
    { "gUnknown_080DBCF9", 0x0DBCF9U, 3U },
    { "gUnknown_080DBCFC", 0x0DBCFCU, 32U },
    { "gUnknown_080DBD1C", 0x0DBD1CU, 24U },
    { "gUnknown_080DBD34", 0x0DBD34U, 8U },
    { "gUnknown_080DBD3C", 0x0DBD3CU, 24U },
    { "gUnknown_080DBD54", 0x0DBD54U, 8U },
    { "gUnknown_080DBD5C", 0x0DBD5CU, 8U },
    { "gUnknown_080DBD64", 0x0DBD64U, 36U },
    { "gUnknown_080DBD88", 0x0DBD88U, 8U },
    { "gUnknown_080DBE50", 0x0DBE50U, 4U },
};

static const char *const kNotifLangNames[6] = { "jp", "en", "de", "fr", "es", "it" };

/* 16 parallel jobs:
 *   0..7   : the 8 bundle files (+ 6 .pal files)
 *   8      : tables/credits.lua
 *   9      : tables/notifications/font.lua
 *   10..15 : tables/notifications/{jp,en,de,fr,es,it}.lua
 */
#define TABLES_TOTAL_JOBS 16U

/* ---------- Endian-explicit ROM readers & formatters ---------- */

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static s16 ReadLeS16(const u8 *p)
{
    return (s16)ReadLe16(p);
}

static u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void WriteLuaEscapedString(FILE *fp, const char *s, size_t len)
{
    fputc('"', fp);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\\') {
            fputs("\\\\", fp);
        } else if (c == '"') {
            fputs("\\\"", fp);
        } else if (c == '\n') {
            fputs("\\n", fp);
        } else if (c == '\f') {
            fputs("\\f", fp);
        } else if (c == '\r') {
            fputs("\\r", fp);
        } else if (c >= 0x20U && c < 0x7FU) {
            fputc((int)c, fp);
        } else {
            fprintf(fp, "\\x%02X", (unsigned)c);
        }
    }
    fputc('"', fp);
}

static bool32 WriteTableSpans(FILE *fp, const u8 *rom, size_t romSize, const TableSpan *spans, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const TableSpan *sp = &spans[i];
        if ((size_t)sp->off + sp->size > romSize) {
            return FALSE;
        }
        fprintf(fp, "    %s = { ", sp->name);
        for (u32 b = 0; b < sp->size; b++) {
            if (b != 0U) {
                fputc(',', fp);
            }
            fprintf(fp, "%u", (unsigned)rom[sp->off + b]);
        }
        fputs(" },\n", fp);
    }
    return TRUE;
}

static bool32 WriteTextEntry40Array(FILE *fp, const char *fieldName, const u8 *rom, size_t romSize, u32 off, u32 count,
                                    bool32 zeroToSpace)
{
    if ((size_t)off + (size_t)count * 40U > romSize) {
        return FALSE;
    }
    fprintf(fp, "    %s = {\n", fieldName);
    for (u32 i = 0; i < count; i++) {
        const u8 *e = rom + off + (size_t)i * 40U;
        u8 len = e[0];
        char txt[33];
        if (len > 32U) {
            len = 32U;
        }
        for (u8 j = 0; j < len; j++) {
            char c = (char)e[1U + j];
            txt[j] = (zeroToSpace && c == '0') ? ' ' : c;
        }
        txt[len] = '\0';

        fputs("        { text = ", fp);
        WriteLuaEscapedString(fp, txt, len);
        fprintf(fp, ", unk22 = %u, unk24 = %d, data26 = { %u, %u } },\n", (unsigned)ReadLe16(e + 34U),
                (int)ReadLeS16(e + 36U), (unsigned)e[38], (unsigned)e[39]);
    }
    fputs("    },\n", fp);
    return TRUE;
}

/* ---------- Individual Jobs ---------- */

static bool32 ExtractBundleFile(const u8 *rom, size_t romSize, const char *vanillaDir, const char *relPath,
                               const TableSpan *spans, size_t count)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, relPath);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, spans, count);
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractMenusBundle(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    static const struct {
        const char *name;
        u32 off;
        u32 maxLen;
    } kMenuStrings[4] = {
        { "gStringSelectStage", ROM_STR_SELECT_STAGE_OFF, 16U },
        { "gStringZoneNActN", ROM_STR_ZONE_N_ACT_N_OFF, 16U },
        { "gStringPressABtn", ROM_STR_PRESS_A_BTN_OFF, 12U },
        { "gStringPleaseWait", ROM_STR_PLEASE_WAIT_OFF, 12U },
    };
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/menus.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, kMenus, ARRAY_COUNT(kMenus));
    if (ok) {
        for (size_t i = 0; i < 4U; i++) {
            const char *s = (const char *)(rom + kMenuStrings[i].off);
            size_t len = 0;
            while (len < kMenuStrings[i].maxLen && s[len] != '\0') {
                len++;
            }
            fprintf(fp, "    %s = ", kMenuStrings[i].name);
            WriteLuaEscapedString(fp, s, len);
            fputs(",\n", fp);
        }
    }
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractSoundTestTaBundle(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/sound_test_and_ta.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, kSoundTestTa, ARRAY_COUNT(kSoundTestTa));
    if (ok) {
        ok = WriteTextEntry40Array(fp, "sSongNames", rom, romSize, ROM_SONG_NAMES_OFF, ROM_SONG_NAMES_COUNT, FALSE);
    }
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractCreditsFile(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/credits.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTextEntry40Array(fp, "entries", rom, romSize, ROM_CREDITS_OFF, ROM_CREDITS_COUNT, TRUE);
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractNotifFont(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    if ((size_t)ROM_NOTIF_FONT_OFF + (size_t)ROM_NOTIF_FONT_COUNT * 8U > romSize) {
        return FALSE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/font.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n    glyphs = {\n", fp);
    for (u32 i = 0; i < ROM_NOTIF_FONT_COUNT; i++) {
        const u8 *e = rom + ROM_NOTIF_FONT_OFF + (size_t)i * 8U;
        fprintf(fp, "        { anim = %u, pattern = %u, unk3 = %u, unk4 = %u },\n", (unsigned)ReadLe16(e + 0U),
                (unsigned)e[2], (unsigned)e[3], (unsigned)e[4]);
    }
    fputs("    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractNotifLang(const u8 *rom, size_t romSize, const char *vanillaDir, u32 lang)
{
    char path[1600];
    u16 glyphs[1024];
    char utf8[4096];
    FILE *fp;
    u32 tblOff = ROM_NOTIF_PTRS_OFF + lang * 0x400U;

    if ((size_t)tblOff + 0x400U > romSize) {
        return FALSE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/%s.lua", vanillaDir, kNotifLangNames[lang]);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n    strings = {\n", fp);
    for (u32 i = 0; i < 256U; i++) {
        u32 ptr = ReadLe32(rom + tblOff + i * 4U);
        u32 strOff;
        size_t gLen = 0;

        if (ptr < ROM_BASE_ADDR) {
            fclose(fp);
            return FALSE;
        }
        strOff = ptr - ROM_BASE_ADDR;
        while (gLen < ARRAY_COUNT(glyphs) - 1U) {
            u16 w;
            if ((size_t)strOff + gLen * 2U + 2U > romSize) {
                fclose(fp);
                return FALSE;
            }
            w = ReadLe16(rom + strOff + gLen * 2U);
            glyphs[gLen++] = w;
            if (w == NOTIF_CTRL_END) {
                break;
            }
        }
        if (gLen == 0 || glyphs[gLen - 1U] != NOTIF_CTRL_END) {
            fclose(fp);
            return FALSE;
        }
        if (!NotifText_EncodeUtf8(glyphs, utf8, sizeof(utf8))) {
            fclose(fp);
            return FALSE;
        }
        fputs("        ", fp);
        WriteLuaEscapedString(fp, utf8, strlen(utf8));
        fputs(",\n", fp);
    }
    fputs("    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

/* ---------- Manifest & Parallel Entry Point ---------- */

static bool32 WriteTablesManifest(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp, "version=%d\nrom_title=SONIC ADVANC\nrom_code=B3SP\n", TABLES_MANIFEST_VERSION);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

bool32 CExtractor_NeedsTablesExtract(void)
{
    char vanillaDir[1024];
    char path[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/tables/credits.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/en.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == TABLES_MANIFEST_VERSION && hasRomCode) ? FALSE : TRUE;
}

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 failedFlags[TABLES_TOTAL_JOBS];
} TablesExtractCtx;

static void ExtractTablesJobWorker(u32 jobIdx, void *user)
{
    TablesExtractCtx *ctx = (TablesExtractCtx *)user;
    bool32 ok = FALSE;

    switch (jobIdx) {
        case 0:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/bosses_0.lua", kBosses0,
                                   ARRAY_COUNT(kBosses0));
            break;
        case 1:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/bosses.lua", kBosses,
                                   ARRAY_COUNT(kBosses));
            break;
        case 2:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/interactables.lua", kInteractables,
                                   ARRAY_COUNT(kInteractables));
            break;
        case 3:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/stage_misc.lua", kStageMisc,
                                   ARRAY_COUNT(kStageMisc));
            break;
        case 4:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/enemies_and_pal_anims.lua",
                                   kEnemiesPalAnims, ARRAY_COUNT(kEnemiesPalAnims));
            break;
        case 5:
            ok = ExtractMenusBundle(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 6:
            ok = ExtractSoundTestTaBundle(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 7:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/ui_and_endings.lua", kUiEndings,
                                   ARRAY_COUNT(kUiEndings));
            break;
        case 8:
            ok = ExtractCreditsFile(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 9:
            ok = ExtractNotifFont(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        default:
            ok = ExtractNotifLang(ctx->rom, ctx->romSize, ctx->vanillaDir, jobIdx - 10U);
            break;
    }

    if (!ok) {
        fprintf(stderr, "[EXTRACTOR] Failed tables job %u\n", (unsigned)jobIdx);
        ctx->failedFlags[jobIdx] = 1U;
    }
}

bool32 CExtractorTables_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    static const char *const kDirs[] = {
        "tables", "tables/notifications",
    };
    char subDir[1536];
    TablesExtractCtx *ctx;
    bool32 ok = TRUE;

    fprintf(stderr, "[EXTRACTOR] Extracting vanilla tables and text into '%s/tables/'...\n", vanillaDir);

    for (size_t i = 0; i < ARRAY_COUNT(kDirs); i++) {
        snprintf(subDir, sizeof(subDir), "%s/%s", vanillaDir, kDirs[i]);
        if (!Platform_EnsureDir(subDir)) {
            return FALSE;
        }
    }

    ctx = (TablesExtractCtx *)calloc(1, sizeof(TablesExtractCtx));
    if (ctx == NULL) {
        return FALSE;
    }
    ctx->rom = rom;
    ctx->romSize = romSize;
    ctx->vanillaDir = vanillaDir;

    Platform_RunParallel(TABLES_TOTAL_JOBS, ExtractTablesJobWorker, ctx);

    for (u32 i = 0; i < TABLES_TOTAL_JOBS; i++) {
        if (ctx->failedFlags[i]) {
            ok = FALSE;
        }
    }
    free(ctx);

    if (ok) {
        ok = WriteTablesManifest(vanillaDir);
        fprintf(stderr, "[EXTRACTOR] Extracted 16 vanilla table/text files into '%s/'\n", vanillaDir);
    }
    return ok;
}
