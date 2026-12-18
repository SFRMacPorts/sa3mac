#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/platform_paths.h"

#define BG_MANIFEST_VERSION  3
#define BG_MANIFEST_FILE     ".bg_manifest"
#define ROM_BASE_ADDR        0x08000000U
#define GB_PLAYER_MAP_OFFSET 0x002B9544U
#define GB_PLAYER_MAP_WIDTH  32U
#define GB_PLAYER_MAP_HEIGHT 20U

#define TILED_FLIP_H 0x80000000U
#define TILED_FLIP_V 0x40000000U

typedef struct {
    const char *name;
    const char *collName;
    u32 fg0Off;
    u32 fg1Off;
    u32 collOff;
    u8 fg0SlotCount;
    u16 fg0Slots[8];
    u8 fg1SlotCount;
    u16 fg1Slots[8];
    bool8 singlepak;
} StageDesc;

typedef struct {
    const char *name;
    u32 off;
    u8 slotCount;
    u16 slots[16];
    bool8 singlepak;
} BgDesc;

typedef struct {
    const char *name;
    u32 off;
    u16 slot;
    bool8 isAffine;
    u8 bpp;
    const char *palAlias;
} TilemapDesc;

static const StageDesc kStages[] = {
    { "zone_1_act_hub_fg", "CollHeader_zone_1_act_hub_fg", 0x358960U, 0x358984U, 0x3589A8U, 1, { 8 }, 1, { 9 }, FALSE },
    { "zone_1_act_1_fg", "CollHeader_zone_1_act_1_fg", 0x38B90CU, 0x38B930U, 0x38B954U, 1, { 12 }, 1, { 13 }, FALSE },
    { "zone_1_act_2_fg", "CollHeader_zone_1_act_2_fg", 0x38FD70U, 0x38FD94U, 0x38FDB8U, 1, { 16 }, 1, { 17 }, FALSE },
    { "zone_1_act_3_fg", "CollHeader_zone_1_act_3_fg", 0x3949E0U, 0x394A04U, 0x394A28U, 1, { 20 }, 1, { 21 }, FALSE },
    { "zone_1_act_special_fg", "CollHeader_zone_1_act_special_fg", 0x3AA250U, 0x3AA274U, 0x3AA298U, 1, { 4 }, 1, { 5 }, FALSE },
    { "zone_1_act_bonus_capsule_fg", "CollHeader_zone_1_act_bonus_capsule_fg", 0x3FC9D4U, 0x3FC9F8U, 0x3FCA1CU, 7,
      { 32, 72, 112, 152, 192, 232, 272 }, 7, { 33, 73, 113, 153, 193, 233, 273 }, FALSE },
    { "zone_1_act_bonus_enemy_fg", "CollHeader_zone_1_act_bonus_enemy_fg", 0x3FCBF8U, 0x3FCC1CU, 0x3FCC40U, 1, { 36 }, 1, { 37 }, FALSE },
    { "zone_2_act_hub_fg", "CollHeader_zone_2_act_hub_fg", 0x3FCF94U, 0x3FCFB8U, 0x3FCFDCU, 1, { 48 }, 1, { 49 }, FALSE },
    { "zone_2_act_1_fg", "CollHeader_zone_2_act_1_fg", 0x45338CU, 0x4533B0U, 0x4533D4U, 1, { 52 }, 1, { 53 }, FALSE },
    { "zone_2_act_2_fg", "CollHeader_zone_2_act_2_fg", 0x455BA0U, 0x455BC4U, 0x455BE8U, 1, { 56 }, 1, { 57 }, FALSE },
    { "zone_2_act_3_fg", "CollHeader_zone_2_act_3_fg", 0x458444U, 0x458468U, 0x45848CU, 1, { 60 }, 1, { 61 }, FALSE },
    { "zone_2_act_special_fg", "CollHeader_zone_2_act_special_fg", 0x458504U, 0x458528U, 0x45854CU, 1, { 44 }, 1, { 45 }, FALSE },
    { "zone_2_act_bonus_enemy_fg", "CollHeader_zone_2_act_bonus_enemy_fg", 0x458728U, 0x45874CU, 0x458770U, 1, { 76 }, 1, { 77 }, FALSE },
    { "zone_3_act_hub_fg", "CollHeader_zone_3_act_hub_fg", 0x458BCCU, 0x458BF0U, 0x458C14U, 1, { 88 }, 1, { 89 }, FALSE },
    { "zone_3_act_1_fg", "CollHeader_zone_3_act_1_fg", 0x48AB14U, 0x48AB38U, 0x48AB5CU, 1, { 92 }, 1, { 93 }, FALSE },
    { "zone_3_act_2_fg", "CollHeader_zone_3_act_2_fg", 0x48E870U, 0x48E894U, 0x48E8B8U, 1, { 96 }, 1, { 97 }, FALSE },
    { "zone_3_act_3_fg", "CollHeader_zone_3_act_3_fg", 0x491280U, 0x4912A4U, 0x4912C8U, 1, { 100 }, 1, { 101 }, FALSE },
    { "zone_3_act_bonus_enemy_fg", "CollHeader_zone_3_act_bonus_enemy_fg", 0x49149CU, 0x4914C0U, 0x4914E4U, 1, { 116 }, 1, { 117 }, FALSE },
    { "zone_4_act_hub_fg", "CollHeader_zone_4_act_hub_fg", 0x491948U, 0x49196CU, 0x491990U, 1, { 128 }, 1, { 129 }, FALSE },
    { "zone_4_act_1_fg", "CollHeader_zone_4_act_1_fg", 0x4C540CU, 0x4C5430U, 0x4C5454U, 1, { 132 }, 1, { 133 }, FALSE },
    { "zone_4_act_2_fg", "CollHeader_zone_4_act_2_fg", 0x4CA14CU, 0x4CA170U, 0x4CA194U, 1, { 136 }, 1, { 137 }, FALSE },
    { "zone_4_act_3_fg", "CollHeader_zone_4_act_3_fg", 0x4CC990U, 0x4CC9B4U, 0x4CC9D8U, 1, { 140 }, 1, { 141 }, FALSE },
    { "zone_4_act_bonus_enemy_fg", "CollHeader_zone_4_act_bonus_enemy_fg", 0x4CCB5CU, 0x4CCB80U, 0x4CCBA4U, 1, { 156 }, 1, { 157 }, FALSE },
    { "zone_5_act_hub_fg", "CollHeader_zone_5_act_hub_fg", 0x4CCF48U, 0x4CCF6CU, 0x4CCF90U, 1, { 168 }, 1, { 169 }, FALSE },
    { "zone_5_act_1_fg", "CollHeader_zone_5_act_1_fg", 0x500C8CU, 0x500CB0U, 0x500CD4U, 1, { 172 }, 1, { 173 }, FALSE },
    { "zone_5_act_2_fg", "CollHeader_zone_5_act_2_fg", 0x506560U, 0x506584U, 0x5065A8U, 1, { 176 }, 1, { 177 }, FALSE },
    { "zone_5_act_3_fg", "CollHeader_zone_5_act_3_fg", 0x50C6ACU, 0x50C6D0U, 0x50C6F4U, 1, { 180 }, 1, { 181 }, FALSE },
    { "zone_5_act_bonus_enemy_fg", "CollHeader_zone_5_act_bonus_enemy_fg", 0x50C8B8U, 0x50C8DCU, 0x50C900U, 1, { 196 }, 1, { 197 }, FALSE },
    { "zone_6_act_hub_fg", "CollHeader_zone_6_act_hub_fg", 0x50CDE4U, 0x50CE08U, 0x50CE2CU, 1, { 208 }, 1, { 209 }, FALSE },
    { "zone_6_act_1_fg", "CollHeader_zone_6_act_1_fg", 0x567498U, 0x5674BCU, 0x5674E0U, 1, { 212 }, 1, { 213 }, FALSE },
    { "zone_6_act_2_fg", "CollHeader_zone_6_act_2_fg", 0x56A95CU, 0x56A980U, 0x56A9A4U, 1, { 216 }, 1, { 217 }, FALSE },
    { "zone_6_act_3_fg", "CollHeader_zone_6_act_3_fg", 0x56CDA4U, 0x56CDC8U, 0x56CDECU, 1, { 220 }, 1, { 221 }, FALSE },
    { "zone_6_act_bonus_enemy_fg", "CollHeader_zone_6_act_bonus_enemy_fg", 0x56CFC8U, 0x56CFECU, 0x56D010U, 1, { 236 }, 1, { 237 }, FALSE },
    { "zone_7_act_hub_fg", "CollHeader_zone_7_act_hub_fg", 0x56D534U, 0x56D558U, 0x56D57CU, 1, { 248 }, 1, { 249 }, FALSE },
    { "zone_7_act_1_fg", "CollHeader_zone_7_act_1_fg", 0x5A4834U, 0x5A4858U, 0x5A487CU, 1, { 252 }, 1, { 253 }, FALSE },
    { "zone_7_act_2_fg", "CollHeader_zone_7_act_2_fg", 0x5AE124U, 0x5AE148U, 0x5AE16CU, 1, { 256 }, 1, { 257 }, FALSE },
    { "zone_7_act_3_fg", "CollHeader_zone_7_act_3_fg", 0x5B08A0U, 0x5B08C4U, 0x5B08E8U, 1, { 260 }, 1, { 261 }, FALSE },
    { "zone_7_act_bonus_enemy_fg", "CollHeader_zone_7_act_bonus_enemy_fg", 0x5B0AF0U, 0x5B0B14U, 0x5B0B38U, 1, { 276 }, 1, { 277 }, FALSE },
    { "zone_final_act_altar_emerald_fg", "CollHeader_zone_final_act_altar_emerald_fg", 0x5BD8B8U, 0x5BD8DCU, 0x5BD900U, 1, { 284 }, 1,
      { 285 }, FALSE },
    { "zone_final_act_nonaggression_fg", "CollHeader_zone_final_act_nonaggression_fg", 0x5C82ACU, 0x5C82D0U, 0x5C82F4U, 1, { 288 }, 1,
      { 289 }, FALSE },
    { "zone_1_act_boss_fg", "CollHeader_zone_1_act_boss_fg", 0x5C8444U, 0x5C8468U, 0x5C848CU, 1, { 28 }, 1, { 29 }, FALSE },
    { "zone_2_act_boss_fg", "CollHeader_zone_2_act_boss_fg", 0x5C8668U, 0x5C868CU, 0x5C86B0U, 1, { 68 }, 1, { 69 }, FALSE },
    { "zone_3_act_boss_fg", "CollHeader_zone_3_act_boss_fg", 0x5C87DCU, 0x5C8800U, 0x5C8824U, 1, { 108 }, 1, { 109 }, FALSE },
    { "zone_4_act_boss_fg", "CollHeader_zone_4_act_boss_fg", 0x5C895CU, 0x5C8980U, 0x5C89A4U, 1, { 148 }, 1, { 149 }, FALSE },
    { "zone_5_act_boss_fg", "CollHeader_zone_5_act_boss_fg", 0x5C8F5CU, 0x5C8F80U, 0x5C8FA4U, 1, { 188 }, 1, { 189 }, FALSE },
    { "zone_6_act_boss_fg", "CollHeader_zone_6_act_boss_fg", 0x5C91D0U, 0x5C91F4U, 0x5C9218U, 1, { 228 }, 1, { 229 }, FALSE },
    { "zone_7_act_boss_fg", "CollHeader_zone_7_act_boss_fg", 0x5C9554U, 0x5C9578U, 0x5C959CU, 1, { 268 }, 1, { 269 }, FALSE },
    { "zone_85D8C64_fg", "CollHeader_85D8C64_fg", 0x5D8C1CU, 0x5D8C40U, 0x5D8C64U, 0, { 0 }, 0, { 0 }, TRUE },
};

static const BgDesc kBackgrounds[] = {
    { "zone_final_act_nonaggression_bg1", 0x5CAF20U, 2, { 291, 468 }, FALSE },
    { "zone_1_act_special_bg0", 0x5D97C8U, 1, { 6 }, FALSE },
    { "zone_1_act_1_bg0", 0x5DC7A4U, 4, { 14, 18, 22, 30 }, FALSE },
    { "zone_1_act_1_bg1", 0x5DEDA0U, 3, { 15, 19, 23 }, FALSE },
    { "zone_2_act_1_bg0", 0x5E211CU, 4, { 54, 58, 62, 70 }, FALSE },
    { "zone_2_act_1_bg1", 0x5E2D18U, 3, { 55, 59, 63 }, FALSE },
    { "zone_3_act_1_bg0", 0x5E5894U, 4, { 94, 98, 102, 110 }, FALSE },
    { "zone_3_act_1_bg1", 0x5E8590U, 3, { 95, 99, 103 }, FALSE },
    { "zone_4_act_1_bg0", 0x5EB7ACU, 4, { 134, 138, 142, 150 }, FALSE },
    { "zone_4_act_1_bg1", 0x5EC4A8U, 3, { 135, 139, 143 }, FALSE },
    { "zone_5_act_1_bg0", 0x5EF384U, 3, { 174, 178, 182 }, FALSE },
    { "zone_5_act_1_bg1", 0x5F1220U, 3, { 175, 179, 183 }, FALSE },
    { "zone_5_act_boss_bg0", 0x5F2E3CU, 1, { 190 }, FALSE },
    { "zone_6_act_1_bg0", 0x5F50B8U, 4, { 214, 218, 222, 230 }, FALSE },
    { "zone_6_act_1_bg1", 0x5F6474U, 3, { 215, 219, 223 }, FALSE },
    { "zone_7_act_1_bg0", 0x5F99D0U, 4, { 254, 258, 262, 270 }, FALSE },
    { "zone_7_act_boss_bg0", 0x5FBA0CU, 3, { 255, 259, 263 }, FALSE },
    { "zone_7_act_boss_bg1", 0x5FDD28U, 1, { 271 }, FALSE },
    { "zone_final_act_altar_emerald_bg0", 0x600E04U, 1, { 286 }, FALSE },
    { "zone_final_act_nonaggression_bg0", 0x606480U, 1, { 290 }, FALSE },
    { "zone_1_act_hub_bg0", 0x60961CU, 1, { 10 }, FALSE },
    { "zone_2_act_hub_bg0", 0x60C7B8U, 1, { 50 }, FALSE },
    { "zone_3_act_hub_bg0", 0x60F954U, 1, { 90 }, FALSE },
    { "zone_4_act_hub_bg0", 0x612AF0U, 1, { 130 }, FALSE },
    { "zone_5_act_hub_bg0", 0x615C8CU, 1, { 170 }, FALSE },
    { "zone_6_act_hub_bg0", 0x618E28U, 1, { 210 }, FALSE },
    { "zone_7_act_hub_bg0", 0x61BFC4U, 1, { 250 }, FALSE },
    { "zone_1_act_bonus_capsule_bg0", 0x625A08U, 14, { 34, 38, 74, 78, 114, 118, 154, 158, 194, 198, 234, 238, 274, 278 }, FALSE },
    { "zone_2_act_special_bg0", 0x631620U, 1, { 46 }, FALSE },
    { "tilemap_08632A9C", 0x632A9CU, 0, { 0 }, TRUE },
};

static const TilemapDesc kTilemaps[] = {
    { "instructions_bonus_capsule_jp", 0x61D2F0U, 455, FALSE, 4, NULL },
    { "instructions_bonus_capsule_en", 0x61E77CU, 456, FALSE, 4, NULL },
    { "instructions_bonus_capsule_fr", 0x61FD28U, 458, FALSE, 4, NULL },
    { "instructions_bonus_capsule_de", 0x6213B4U, 457, FALSE, 4, NULL },
    { "instructions_bonus_capsule_it", 0x6229A0U, 460, FALSE, 4, NULL },
    { "instructions_bonus_capsule_es", 0x623FECU, 459, FALSE, 4, NULL },
    { "instructions_bonus_enemies_jp", 0x626504U, 461, FALSE, 4, NULL },
    { "instructions_bonus_enemies_en", 0x626F40U, 462, FALSE, 4, NULL },
    { "instructions_bonus_enemies_fr", 0x62799CU, 464, FALSE, 4, NULL },
    { "instructions_bonus_enemies_de", 0x628458U, 463, FALSE, 4, NULL },
    { "instructions_bonus_enemies_it", 0x628DB4U, 466, FALSE, 4, NULL },
    { "instructions_bonus_enemies_es", 0x6298D0U, 465, FALSE, 4, NULL },
    { "unknown_422", 0x62B6ECU, 422, TRUE, 8, NULL },
    { "unknown_423", 0x62E1C8U, 423, FALSE, 4, NULL },
    { "hyper_eggrobo", 0x630384U, 467, FALSE, 4, NULL },
    { "notification_chao_map_jp", 0x633CD8U, 447, FALSE, 4, NULL },
    { "notification_chao_map_en", 0x634F14U, 448, FALSE, 4, NULL },
    { "notification_chao_map_fr", 0x636230U, 450, FALSE, 4, NULL },
    { "notification_chao_map_de", 0x6375ACU, 449, FALSE, 4, NULL },
    { "notification_chao_map_it", 0x6389C8U, 452, FALSE, 4, NULL },
    { "notification_chao_map_es", 0x639CA4U, 451, FALSE, 4, NULL },
    { "unknown_453", 0x63B8E0U, 453, FALSE, 4, NULL },
    { "unknown_454", 0x63C33CU, 454, FALSE, 4, NULL },
    { "unknown_441", 0x63D818U, 441, FALSE, 4, NULL },
    { "unknown_442", 0x63EC14U, 442, FALSE, 4, NULL },
    { "unknown_444", 0x640250U, 444, FALSE, 4, NULL },
    { "unknown_443", 0x64174CU, 443, FALSE, 4, NULL },
    { "unknown_446", 0x642CA8U, 446, FALSE, 4, NULL },
    { "unknown_445", 0x6441C4U, 445, FALSE, 4, NULL },
    { "unknown_434", 0x64C0E0U, 434, TRUE, 8, NULL },
    { "unknown_435", 0x653FFCU, 435, TRUE, 8, NULL },
    { "unknown_436", 0x65BF18U, 436, TRUE, 8, NULL },
    { "unknown_437", 0x663E34U, 437, TRUE, 8, NULL },
    { "unknown_438", 0x66BD50U, 438, TRUE, 8, NULL },
    { "unknown_439", 0x673C6CU, 439, TRUE, 8, NULL },
    { "unknown_440", 0x67BB88U, 440, TRUE, 8, NULL },
    { "unknown_428", 0x67CDE4U, 428, TRUE, 8, NULL },
    { "unknown_429", 0x67E040U, 429, TRUE, 8, NULL },
    { "unknown_430", 0x67F3DCU, 430, TRUE, 8, NULL },
    { "unknown_431", 0x6807F8U, 431, TRUE, 8, NULL },
    { "unknown_432", 0x681B94U, 432, TRUE, 8, NULL },
    { "unknown_433", 0x682EB0U, 433, TRUE, 8, NULL },
    { "unknown_427", 0x68359CU, 427, FALSE, 4, NULL },
    { "unknown_292", 0x68F250U, 292, FALSE, 8, NULL },
    { "unknown_293", 0x691DE0U, 293, FALSE, 8, NULL },
    { "unknown_294", 0x692C8CU, 294, TRUE, 8, NULL },
    { "unknown_295", 0x69645CU, 295, FALSE, 8, NULL },
    { "unknown_296", 0x6990ACU, 296, FALSE, 8, NULL },
    { "unknown_297", 0x699F58U, 297, TRUE, 8, NULL },
    { "unknown_298", 0x69D7A8U, 298, FALSE, 8, NULL },
    { "unknown_343", 0x69E424U, 343, FALSE, 4, NULL },
    { "unknown_344", 0x69F6C0U, 344, FALSE, 4, NULL },
    { "unknown_345", 0x6A0ADCU, 345, TRUE, 8, NULL },
    { "unknown_346", 0x6A1C38U, 346, TRUE, 8, NULL },
    { "unknown_347", 0x6A3294U, 347, TRUE, 8, NULL },
    { "unknown_348", 0x6A47B0U, 348, TRUE, 8, NULL },
    { "unknown_349", 0x6A520CU, 349, FALSE, 4, NULL },
    { "unknown_350", 0x6A5978U, 350, FALSE, 4, NULL },
    { "unknown_351", 0x6A63D4U, 351, FALSE, 4, NULL },
    { "unknown_352", 0x6AAC10U, 352, FALSE, 4, NULL },
    { "unknown_353", 0x6AB66CU, 353, FALSE, 4, NULL },
    { "unknown_354", 0x6ADD88U, 354, FALSE, 4, "Palette_unknown_354" },
    { "unknown_355", 0x6AEDC4U, 355, FALSE, 4, NULL },
    { "unknown_356", 0x6AF4F0U, 356, FALSE, 4, NULL },
    { "unknown_357", 0x6B16FCU, 357, FALSE, 8, NULL },
    { "unknown_358", 0x6B29D8U, 358, TRUE, 8, NULL },
    { "unknown_359", 0x6B34FCU, 359, FALSE, 4, NULL },
    { "unknown_360", 0x6B5098U, 360, TRUE, 8, NULL },
    { "unknown_362", 0x6B6A74U, 362, TRUE, 8, NULL },
    { "unknown_361", 0x6B86D0U, 361, TRUE, 8, NULL },
    { "unknown_363", 0x6BA4ACU, 363, TRUE, 8, NULL },
    { "unknown_364", 0x6BBD08U, 364, TRUE, 8, NULL },
    { "unknown_370", 0x6BD8A4U, 370, TRUE, 8, NULL },
    { "unknown_365", 0x6BE880U, 365, FALSE, 4, NULL },
    { "unknown_367", 0x6BF79CU, 367, FALSE, 4, NULL },
    { "unknown_369", 0x6C0638U, 369, FALSE, 4, NULL },
    { "unknown_366", 0x6C1674U, 366, FALSE, 4, NULL },
    { "unknown_368", 0x6C2790U, 368, FALSE, 4, NULL },
    { "unknown_371", 0x6C3B2CU, 371, TRUE, 8, NULL },
    { "unknown_372", 0x6C4768U, 372, FALSE, 4, NULL },
    { "unknown_373", 0x6C5564U, 373, FALSE, 4, NULL },
    { "unknown_374", 0x6C8CF0U, 374, FALSE, 8, NULL },
    { "notification_unlocked_knuckles_jp", 0x6CA06CU, 403, FALSE, 4, NULL },
    { "notification_unlocked_knuckles_de", 0x6CB248U, 405, FALSE, 4, NULL },
    { "notification_unlocked_knuckles_en", 0x6CC564U, 404, FALSE, 4, NULL },
    { "notification_unlocked_knuckles_fr", 0x6CD920U, 406, FALSE, 4, NULL },
    { "notification_unlocked_knuckles_it", 0x6CEA9CU, 408, FALSE, 4, NULL },
    { "notification_unlocked_knuckles_es", 0x6CFD78U, 407, FALSE, 4, NULL },
    { "notification_unlocked_amy_jp", 0x6D1014U, 415, FALSE, 4, NULL },
    { "notification_unlocked_amy_en", 0x6D21B0U, 416, FALSE, 4, NULL },
    { "notification_unlocked_amy_fr", 0x6D33ECU, 418, FALSE, 4, NULL },
    { "notification_unlocked_amy_es", 0x6D4548U, 419, FALSE, 4, NULL },
    { "notification_unlocked_amy_it", 0x6D5584U, 420, FALSE, 4, NULL },
    { "notification_unlocked_amy_de", 0x6D66C0U, 417, FALSE, 4, NULL },
    { "notification_unlocked_cream_jp", 0x6D799CU, 409, FALSE, 4, NULL },
    { "notification_unlocked_cream_en", 0x6D8BB8U, 410, FALSE, 4, NULL },
    { "notification_unlocked_cream_fr", 0x6D9E74U, 412, FALSE, 4, NULL },
    { "notification_unlocked_cream_es", 0x6DB070U, 413, FALSE, 4, NULL },
    { "notification_unlocked_cream_it", 0x6DC12CU, 414, FALSE, 4, NULL },
    { "notification_unlocked_cream_de", 0x6DD2E8U, 411, FALSE, 4, NULL },
    { "unknown_421", 0x6DDEE4U, 421, FALSE, 4, NULL },
    { "unknown_342", 0x6DEA00U, 342, FALSE, 4, NULL },
    { "unknown_299", 0x6E159CU, 299, FALSE, 8, NULL },
    { "unknown_300", 0x6E4438U, 300, FALSE, 8, NULL },
    { "unknown_301", 0x6E6F94U, 301, FALSE, 8, NULL },
    { "unknown_302", 0x6EAD70U, 302, FALSE, 8, NULL },
    { "unknown_303", 0x6EE08CU, 303, FALSE, 8, NULL },
    { "unknown_424", 0x6EFAA8U, 424, TRUE, 8, "Palette_unknown_424" },
    { "unknown_425", 0x6F1134U, 425, FALSE, 4, NULL },
    { "unknown_426", 0x6F2340U, 426, FALSE, 4, NULL },
    { "unknown_304", 0x6F699CU, 304, FALSE, 8, NULL },
    { "unknown_309", 0x6F9BF8U, 309, FALSE, 8, NULL },
    { "unknown_310", 0x6FCE54U, 310, FALSE, 8, NULL },
    { "unknown_311", 0x700030U, 311, FALSE, 8, NULL },
    { "unknown_312", 0x70328CU, 312, FALSE, 8, NULL },
    { "unknown_313", 0x7064A8U, 313, FALSE, 8, NULL },
    { "unknown_314", 0x709704U, 314, FALSE, 8, NULL },
    { "unknown_315", 0x70C960U, 315, FALSE, 8, NULL },
    { "unknown_316", 0x70FBBCU, 316, FALSE, 8, NULL },
    { "unknown_317", 0x712E18U, 317, FALSE, 8, NULL },
    { "unknown_318", 0x71A7BCU, 318, FALSE, 8, "Palette_unknown_318" },
    { "unknown_319", 0x722160U, 319, FALSE, 8, "Palette_unknown_319" },
    { "unknown_307", 0x729FFCU, 307, FALSE, 8, "Palette_unknown_307" },
    { "unknown_308", 0x731E98U, 308, FALSE, 8, "Palette_unknown_308" },
    { "master_emerald_altar", 0x7341D4U, 305, FALSE, 4, NULL },
    { "altar_emerald_bg_copy", 0x600E04U, 306, FALSE, 4, NULL },
    { "unknown_320", 0x735090U, 320, FALSE, 4, NULL },
    { "unknown_321", 0x73821CU, 321, FALSE, 8, NULL },
    { "unknown_328", 0x7392D8U, 328, FALSE, 4, NULL },
    { "unknown_329", 0x73A2F4U, 329, FALSE, 4, NULL },
    { "unknown_330", 0x73B490U, 330, FALSE, 4, NULL },
    { "unknown_331", 0x73C48CU, 331, FALSE, 4, NULL },
    { "unknown_332", 0x73D728U, 332, FALSE, 4, NULL },
    { "unknown_333", 0x73E764U, 333, FALSE, 4, NULL },
    { "unknown_322", 0x73FBA0U, 322, FALSE, 4, NULL },
    { "unknown_323", 0x740DBCU, 323, FALSE, 4, NULL },
    { "unknown_324", 0x7421F8U, 324, FALSE, 4, NULL },
    { "unknown_325", 0x743634U, 325, FALSE, 4, NULL },
    { "unknown_326", 0x744B30U, 326, FALSE, 4, NULL },
    { "unknown_327", 0x745E0CU, 327, FALSE, 4, NULL },
    { "unknown_334", 0x746AE8U, 334, FALSE, 4, NULL },
    { "unknown_335", 0x747C84U, 335, FALSE, 4, NULL },
    { "unknown_336", 0x749100U, 336, FALSE, 4, NULL },
    { "unknown_337", 0x74A37CU, 337, FALSE, 4, NULL },
    { "unknown_339", 0x74B638U, 339, FALSE, 4, NULL },
    { "unknown_340", 0x74CA54U, 340, FALSE, 4, NULL },
    { "unknown_338", 0x74DDD0U, 338, FALSE, 4, NULL },
    { "unknown_341", 0x74ECACU, 341, FALSE, 4, NULL },
    { "unknown_387", 0x74FBA8U, 387, FALSE, 4, NULL },
    { "unknown_388", 0x750C44U, 388, FALSE, 4, NULL },
    { "unknown_390", 0x751DC0U, 390, FALSE, 4, NULL },
    { "unknown_389", 0x752E7CU, 389, FALSE, 4, NULL },
    { "unknown_392", 0x753FB8U, 392, FALSE, 4, NULL },
    { "unknown_391", 0x754FF4U, 391, FALSE, 4, NULL },
    { "unknown_381", 0x755FB0U, 381, FALSE, 4, NULL },
    { "unknown_382", 0x75716CU, 382, FALSE, 4, NULL },
    { "unknown_384", 0x758268U, 384, FALSE, 4, NULL },
    { "unknown_383", 0x759404U, 383, FALSE, 4, NULL },
    { "unknown_386", 0x75A540U, 386, FALSE, 4, NULL },
    { "unknown_385", 0x75B67CU, 385, FALSE, 4, NULL },
    { "unknown_375", 0x75CC38U, 375, FALSE, 4, NULL },
    { "unknown_376", 0x75E034U, 376, FALSE, 4, NULL },
    { "unknown_378", 0x75F510U, 378, FALSE, 4, NULL },
    { "unknown_377", 0x7609ACU, 377, FALSE, 4, NULL },
    { "unknown_380", 0x761DC8U, 380, FALSE, 4, NULL },
    { "unknown_379", 0x763344U, 379, FALSE, 4, NULL },
    { "unknown_395", 0x764470U, 395, FALSE, 4, NULL },
    { "unknown_394", 0x7650FCU, 394, FALSE, 4, NULL },
    { "unknown_393", 0x765EC8U, 393, FALSE, 4, NULL },
    { "unknown_396", 0x767414U, 396, FALSE, 4, NULL },
    { "notification_please_wait_jp", 0x767A44U, 397, FALSE, 4, NULL },
    { "notification_please_wait_en", 0x767E94U, 398, FALSE, 4, NULL },
    { "notification_please_wait_de", 0x7682E4U, 399, FALSE, 4, NULL },
    { "notification_please_wait_fr", 0x768734U, 400, FALSE, 4, NULL },
    { "notification_please_wait_es", 0x768B84U, 401, FALSE, 4, NULL },
    { "notification_please_wait_it", 0x768F94U, 402, FALSE, 4, NULL },
};

static const TilemapDesc kSinglePakUiTilemaps[] = {
    { "singlepak_ui_4", 0x769C4CU, 0, FALSE, 4, NULL },
    { "singlepak_ui_5", 0x76CE7CU, 1, FALSE, 4, NULL },
    { "singlepak_ui_6", 0x76C0A4U, 2, FALSE, 4, NULL },
    { "singlepak_ui_7", 0x76C770U, 3, FALSE, 4, NULL },
    { "singlepak_ui_8", 0x76AF18U, 4, FALSE, 4, NULL },
};

#define BG_EXTRACT_NUM_STAGES      ((u32)ARRAY_COUNT(kStages))
#define BG_EXTRACT_NUM_BGS         ((u32)ARRAY_COUNT(kBackgrounds))
#define BG_EXTRACT_NUM_TILEMAPS    ((u32)ARRAY_COUNT(kTilemaps))
#define BG_EXTRACT_NUM_SINGLEPAK   ((u32)ARRAY_COUNT(kSinglePakUiTilemaps))
#define BG_EXTRACT_TOTAL_TILEMAPS  (BG_EXTRACT_NUM_TILEMAPS + BG_EXTRACT_NUM_SINGLEPAK + 1U) /* +1 for gb_player_map */
#define BG_EXTRACT_TOTAL_JOBS      (BG_EXTRACT_NUM_STAGES + BG_EXTRACT_NUM_BGS + BG_EXTRACT_TOTAL_TILEMAPS)

/* ---------- Endian-explicit ROM readers ---------- */

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static bool32 RomPtrToOff(u32 ptr, size_t romSize, u32 *outOff)
{
    if (ptr < ROM_BASE_ADDR) {
        return FALSE;
    }
    u32 off = ptr - ROM_BASE_ADDR;
    if ((size_t)off >= romSize) {
        return FALSE;
    }
    *outOff = off;
    return TRUE;
}

/* ---------- Palette & Indexed PNG writers ---------- */

static u8 Rgb5To8(u16 c5)
{
    return (u8)((c5 * 255U) / 31U);
}

static bool32 WritePalFile(const char *path, const u8 *romPal, u32 count)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }
    fprintf(fp, "JASC-PAL\n0100\n%u\n", (unsigned)count);
    for (u32 i = 0; i < count; i++) {
        u16 c = ReadLe16(romPal + (size_t)i * 2U);
        u8 r = Rgb5To8(c & 0x1FU);
        u8 g = Rgb5To8((c >> 5) & 0x1FU);
        u8 b = Rgb5To8((c >> 10) & 0x1FU);
        fprintf(fp, "%u %u %u\n", (unsigned)r, (unsigned)g, (unsigned)b);
    }
    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

static bool32 WriteIndexedPng(const char *path, const u8 *pixels, u32 width, u32 height, const u8 *romPal, u32 palCount)
{
    FILE *fp = NULL;
    png_structp png = NULL;
    png_infop info = NULL;
    png_bytep *rows = NULL;
    png_color plte[256];
    png_byte trans = 0;
    u32 nPal = (palCount > 256U) ? 256U : palCount;

    if (width == 0 || height == 0) {
        return FALSE;
    }

    memset(plte, 0, sizeof(plte));
    for (u32 i = 0; i < nPal; i++) {
        u16 c = ReadLe16(romPal + (size_t)i * 2U);
        plte[i].red = Rgb5To8(c & 0x1FU);
        plte[i].green = Rgb5To8((c >> 5) & 0x1FU);
        plte[i].blue = Rgb5To8((c >> 10) & 0x1FU);
    }

    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }

    png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (png == NULL) {
        fclose(fp);
        return FALSE;
    }
    info = png_create_info_struct(png);
    if (info == NULL) {
        png_destroy_write_struct(&png, NULL);
        fclose(fp);
        return FALSE;
    }

    rows = (png_bytep *)malloc((size_t)height * sizeof(png_bytep));
    if (rows == NULL) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return FALSE;
    }
    for (u32 y = 0; y < height; y++) {
        rows[y] = (png_bytep)(pixels + (size_t)y * (size_t)width);
    }

    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return FALSE;
    }

    png_init_io(png, fp);
    png_set_compression_level(png, 1);
    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_PALETTE, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_PLTE(png, info, plte, 256);
    png_set_tRNS(png, info, &trans, 1, NULL);
    png_write_info(png, info);
    png_write_image(png, rows);
    png_write_end(png, NULL);

    free(rows);
    png_destroy_write_struct(&png, &info);
    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

/* ---------- Tile decoding helpers ---------- */

static void DecodeTiles4bppToIndexed(const u8 *src, u32 numTiles, u32 cols, const u8 *palRows, u32 palRowCount, u8 *dst)
{
    u32 width = cols * 8U;
    for (u32 t = 0; t < numTiles; t++) {
        u32 tx = (t % cols) * 8U;
        u32 ty = (t / cols) * 8U;
        u8 palRow = (palRows != NULL && t < palRowCount) ? (palRows[t] & 0x0FU) : 0U;
        const u8 *tile = src + (size_t)t * 32U;
        for (u32 py = 0; py < 8U; py++) {
            u8 *row = dst + (size_t)(ty + py) * width + tx;
            for (u32 px = 0; px < 4U; px++) {
                u8 b = tile[py * 4U + px];
                u8 p0 = b & 0x0FU;
                u8 p1 = (u8)(b >> 4);
                row[px * 2U + 0U] = (p0 == 0U) ? 0U : (u8)(palRow * 16U + p0);
                row[px * 2U + 1U] = (p1 == 0U) ? 0U : (u8)(palRow * 16U + p1);
            }
        }
    }
}

static void DecodeTiles8bppToIndexed(const u8 *src, u32 numTiles, u32 cols, u8 *dst)
{
    u32 width = cols * 8U;
    for (u32 t = 0; t < numTiles; t++) {
        u32 tx = (t % cols) * 8U;
        u32 ty = (t / cols) * 8U;
        const u8 *tile = src + (size_t)t * 64U;
        for (u32 py = 0; py < 8U; py++) {
            memcpy(dst + (size_t)(ty + py) * width + tx, tile + py * 8U, 8U);
        }
    }
}

static void WriteJsonU16Array(FILE *fp, const u8 *romBytes, u32 count)
{
    fputc('[', fp);
    for (u32 i = 0; i < count; i++) {
        if (i != 0U) {
            fputc(',', fp);
        }
        fprintf(fp, "%u", (unsigned)ReadLe16(romBytes + (size_t)i * 2U));
    }
    fputc(']', fp);
}

static void WriteJsonU8Array(FILE *fp, const u8 *bytes, u32 count)
{
    fputc('[', fp);
    for (u32 i = 0; i < count; i++) {
        if (i != 0U) {
            fputc(',', fp);
        }
        fprintf(fp, "%u", (unsigned)bytes[i]);
    }
    fputc(']', fp);
}

static void WriteJsonS8Array(FILE *fp, const u8 *bytes, u32 count)
{
    fputc('[', fp);
    for (u32 i = 0; i < count; i++) {
        if (i != 0U) {
            fputc(',', fp);
        }
        fprintf(fp, "%d", (int)(s8)bytes[i]);
    }
    fputc(']', fp);
}

static void WriteJsonGidArrayFromU16(FILE *fp, const u8 *romWords, u32 count)
{
    fputc('[', fp);
    for (u32 i = 0; i < count; i++) {
        u16 w = ReadLe16(romWords + (size_t)i * 2U);
        u32 gid = (u32)(w & 0x03FFU) + 1U;
        if (w & 0x0400U) {
            gid |= TILED_FLIP_H;
        }
        if (w & 0x0800U) {
            gid |= TILED_FLIP_V;
        }
        if (i != 0U) {
            fputc(',', fp);
        }
        fprintf(fp, "%u", (unsigned)gid);
    }
    fputc(']', fp);
}

static void WriteJsonPalRowArrayFromU16(FILE *fp, const u8 *romWords, u32 count)
{
    fputc('[', fp);
    for (u32 i = 0; i < count; i++) {
        u16 w = ReadLe16(romWords + (size_t)i * 2U);
        if (i != 0U) {
            fputc(',', fp);
        }
        fprintf(fp, "%u", (unsigned)((w >> 12) & 0x0FU));
    }
    fputc(']', fp);
}

/* ---------- 1. Stage Foreground Extractor ---------- */

static bool32 ExtractStage(const u8 *rom, size_t romSize, const char *vanillaDir, const StageDesc *st)
{
    char dir[1536];
    char path[1600];
    u16 xTiles, yTiles, animTileSize, palOffset, palLength, mapWidth, mapHeight;
    u8 animFrameCount, animDelay;
    u32 tilesPtr, tilesSize, palPtr, mtPtr, m0Ptr, m1Ptr;
    u32 hmPtr, trPtr, flPtr;
    u16 levelX, levelY;
    u32 pxWidth, pxHeight;
    u32 tilesOff, palOff, mtOff, m0Off, m1Off, hmOff, trOff, flOff;
    u32 mapCells, chunkCount = 0;
    u32 numTiles, cols, rows;
    u8 *primaryPalRow = NULL;
    u8 *palRowSeen = NULL;
    u8 *pixels = NULL;
    FILE *fp = NULL;

    if ((size_t)st->fg0Off + 0x24U > romSize || (size_t)st->fg1Off + 0x24U > romSize
        || (size_t)st->collOff + 0x24U > romSize) {
        return FALSE;
    }

    xTiles = ReadLe16(rom + st->fg0Off + 0x00U);
    yTiles = ReadLe16(rom + st->fg0Off + 0x02U);
    animTileSize = ReadLe16(rom + st->fg0Off + 0x04U);
    animFrameCount = rom[st->fg0Off + 0x06U];
    animDelay = rom[st->fg0Off + 0x07U];
    tilesPtr = ReadLe32(rom + st->fg0Off + 0x08U);
    tilesSize = ReadLe32(rom + st->fg0Off + 0x0CU);
    palPtr = ReadLe32(rom + st->fg0Off + 0x10U);
    palOffset = ReadLe16(rom + st->fg0Off + 0x14U);
    palLength = ReadLe16(rom + st->fg0Off + 0x16U);
    mtPtr = ReadLe32(rom + st->fg0Off + 0x18U);
    m0Ptr = ReadLe32(rom + st->fg0Off + 0x1CU);
    mapWidth = ReadLe16(rom + st->fg0Off + 0x20U);
    mapHeight = ReadLe16(rom + st->fg0Off + 0x22U);

    m1Ptr = ReadLe32(rom + st->fg1Off + 0x1CU);

    hmPtr = ReadLe32(rom + st->collOff + 0x00U);
    trPtr = ReadLe32(rom + st->collOff + 0x04U);
    flPtr = ReadLe32(rom + st->collOff + 0x14U);
    levelX = ReadLe16(rom + st->collOff + 0x18U);
    levelY = ReadLe16(rom + st->collOff + 0x1AU);
    pxWidth = ReadLe32(rom + st->collOff + 0x1CU);
    pxHeight = ReadLe32(rom + st->collOff + 0x20U);

    if (!RomPtrToOff(tilesPtr, romSize, &tilesOff) || !RomPtrToOff(palPtr, romSize, &palOff)
        || !RomPtrToOff(mtPtr, romSize, &mtOff) || !RomPtrToOff(m0Ptr, romSize, &m0Off)
        || !RomPtrToOff(m1Ptr, romSize, &m1Off) || !RomPtrToOff(hmPtr, romSize, &hmOff)
        || !RomPtrToOff(trPtr, romSize, &trOff) || !RomPtrToOff(flPtr, romSize, &flOff)) {
        return FALSE;
    }
    if (!(hmOff < trOff && trOff < flOff && flOff < mtOff)) {
        return FALSE;
    }

    mapCells = (u32)mapWidth * (u32)mapHeight;
    if ((size_t)m0Off + (size_t)mapCells * 2U > romSize || (size_t)m1Off + (size_t)mapCells * 2U > romSize
        || (size_t)palOff + (size_t)palLength * 2U > romSize || (size_t)tilesOff + tilesSize > romSize) {
        return FALSE;
    }

    for (u32 i = 0; i < mapCells; i++) {
        u16 c0 = ReadLe16(rom + m0Off + (size_t)i * 2U);
        u16 c1 = ReadLe16(rom + m1Off + (size_t)i * 2U);
        if ((u32)c0 >= chunkCount) {
            chunkCount = (u32)c0 + 1U;
        }
        if ((u32)c1 >= chunkCount) {
            chunkCount = (u32)c1 + 1U;
        }
    }
    if (chunkCount == 0U) {
        chunkCount = 1U;
    }
    u32 chunkTileCount = chunkCount * (u32)xTiles * (u32)yTiles;
    if ((size_t)mtOff + (size_t)chunkTileCount * 2U > romSize) {
        return FALSE;
    }

    numTiles = tilesSize / 32U;
    if (numTiles == 0U) {
        return FALSE;
    }

    primaryPalRow = (u8 *)calloc(numTiles, 1);
    palRowSeen = (u8 *)calloc(numTiles, 1);
    if (primaryPalRow == NULL || palRowSeen == NULL) {
        free(primaryPalRow);
        free(palRowSeen);
        return FALSE;
    }
    for (u32 i = 0; i < chunkTileCount; i++) {
        u16 w = ReadLe16(rom + mtOff + (size_t)i * 2U);
        u32 idx = w & 0x03FFU;
        if (idx < numTiles && !palRowSeen[idx]) {
            primaryPalRow[idx] = (u8)((w >> 12) & 0x0FU);
            palRowSeen[idx] = 1U;
        }
    }
    free(palRowSeen);

    snprintf(dir, sizeof(dir), "%s/stages/%s", vanillaDir, st->name);
    if (!Platform_EnsureDir(dir)) {
        free(primaryPalRow);
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/palette.pal", dir);
    if (!WritePalFile(path, rom + palOff, palLength)) {
        free(primaryPalRow);
        return FALSE;
    }

    cols = (numTiles >= 16U) ? 16U : numTiles;
    rows = (numTiles + cols - 1U) / cols;
    pixels = (u8 *)calloc((size_t)(cols * 8U) * (size_t)(rows * 8U), 1);
    if (pixels == NULL) {
        free(primaryPalRow);
        return FALSE;
    }
    DecodeTiles4bppToIndexed(rom + tilesOff, numTiles, cols, primaryPalRow, numTiles, pixels);
    snprintf(path, sizeof(path), "%s/tiles.png", dir);
    if (!WriteIndexedPng(path, pixels, cols * 8U, rows * 8U, rom + palOff, palLength)) {
        free(pixels);
        free(primaryPalRow);
        return FALSE;
    }
    free(pixels);

    if (animFrameCount > 1U && animTileSize > 0U) {
        u32 animTilesPerFrame = animTileSize / 32U;
        u32 numAnimFrames = (u32)animFrameCount - 1U;
        size_t animBytes = (size_t)numAnimFrames * (size_t)animTileSize;
        if ((size_t)tilesOff + tilesSize + animBytes > romSize || animTilesPerFrame == 0U) {
            free(primaryPalRow);
            return FALSE;
        }
        u32 animW = animTilesPerFrame * 8U;
        u32 animH = numAnimFrames * 8U;
        u8 *animPixels = (u8 *)calloc((size_t)animW * (size_t)animH, 1);
        if (animPixels == NULL) {
            free(primaryPalRow);
            return FALSE;
        }
        for (u32 f = 0; f < numAnimFrames; f++) {
            const u8 *frameSrc = rom + tilesOff + tilesSize + (size_t)f * animTileSize;
            u8 *frameDst = animPixels + (size_t)f * 8U * animW;
            DecodeTiles4bppToIndexed(frameSrc, animTilesPerFrame, animTilesPerFrame, primaryPalRow, numTiles, frameDst);
        }
        snprintf(path, sizeof(path), "%s/anim.png", dir);
        bool32 animOk = WriteIndexedPng(path, animPixels, animW, animH, rom + palOff, palLength);
        free(animPixels);
        if (!animOk) {
            free(primaryPalRow);
            return FALSE;
        }
    }
    free(primaryPalRow);

    snprintf(path, sizeof(path), "%s/map.tmj", dir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    u32 hmBytes = trOff - hmOff;
    u32 trBytes = flOff - trOff;
    u32 flU16s = (mtOff - flOff) / 2U;

    fprintf(fp,
            "{\"type\":\"map\",\"version\":\"1.10\",\"tiledversion\":\"1.10.2\","
            "\"orientation\":\"orthogonal\",\"renderorder\":\"right-down\","
            "\"tilewidth\":8,\"tileheight\":8,\"width\":%u,\"height\":%u,\"infinite\":false,"
            "\"tilesets\":[{\"firstgid\":1,\"name\":\"tiles\",\"image\":\"tiles.png\","
            "\"imagewidth\":%u,\"imageheight\":%u,\"tilewidth\":8,\"tileheight\":8,"
            "\"tilecount\":%u,\"columns\":%u}],"
            "\"layers\":[],"
            "\"sa3\":{\"xTiles\":%u,\"yTiles\":%u,\"mapWidth\":%u,\"mapHeight\":%u,"
            "\"tilesSize\":%u,\"animTileSize\":%u,\"animFrameCount\":%u,\"animDelay\":%u,"
            "\"palOffset\":%u,\"palLength\":%u,\"chunk_count\":%u,",
            (unsigned)(mapWidth * xTiles), (unsigned)(mapHeight * yTiles), (unsigned)(cols * 8U), (unsigned)(rows * 8U),
            (unsigned)numTiles, (unsigned)cols, (unsigned)xTiles, (unsigned)yTiles, (unsigned)mapWidth, (unsigned)mapHeight,
            (unsigned)tilesSize, (unsigned)animTileSize, (unsigned)animFrameCount, (unsigned)animDelay,
            (unsigned)palOffset, (unsigned)palLength, (unsigned)chunkCount);

    fputs("\"fg0\":", fp);
    WriteJsonU16Array(fp, rom + m0Off, mapCells);
    fputs(",\"fg1\":", fp);
    WriteJsonU16Array(fp, rom + m1Off, mapCells);
    fputs(",\"chunk_gids\":", fp);
    WriteJsonGidArrayFromU16(fp, rom + mtOff, chunkTileCount);
    fputs(",\"chunk_palrows\":", fp);
    WriteJsonPalRowArrayFromU16(fp, rom + mtOff, chunkTileCount);
    fprintf(fp, ",\"collision\":{\"levelX\":%u,\"levelY\":%u,\"pxWidth\":%u,\"pxHeight\":%u,\"heightmaps\":",
            (unsigned)levelX, (unsigned)levelY, (unsigned)pxWidth, (unsigned)pxHeight);
    WriteJsonS8Array(fp, rom + hmOff, hmBytes);
    fputs(",\"rotations\":", fp);
    WriteJsonU8Array(fp, rom + trOff, trBytes);
    fputs(",\"flags\":", fp);
    WriteJsonU16Array(fp, rom + flOff, flU16s);
    fputs(",\"map0_same_as_fg0\":true,\"map1_same_as_fg1\":true}}}\n", fp);

    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

/* ---------- 2. Stage Background Whole-Picture Extractor ---------- */

static bool32 ExtractBackground(const u8 *rom, size_t romSize, const char *vanillaDir, const BgDesc *bg)
{
    char dir[1536];
    char path[1600];
    u16 xTiles, yTiles, animTileSize, palOffset, palLength;
    u8 animFrameCount, animDelay;
    u32 tilesPtr, tilesSize, palPtr, mapPtr;
    u32 tilesOff, palOff, mapOff;
    u32 width, height, frames;
    u8 *pixels = NULL;
    FILE *fp = NULL;

    if ((size_t)bg->off + 0x1CU > romSize) {
        return FALSE;
    }

    xTiles = ReadLe16(rom + bg->off + 0x00U);
    yTiles = ReadLe16(rom + bg->off + 0x02U);
    animTileSize = ReadLe16(rom + bg->off + 0x04U);
    animFrameCount = rom[bg->off + 0x06U];
    animDelay = rom[bg->off + 0x07U];
    tilesPtr = ReadLe32(rom + bg->off + 0x08U);
    tilesSize = ReadLe32(rom + bg->off + 0x0CU);
    palPtr = ReadLe32(rom + bg->off + 0x10U);
    palOffset = ReadLe16(rom + bg->off + 0x14U);
    palLength = ReadLe16(rom + bg->off + 0x16U);
    mapPtr = ReadLe32(rom + bg->off + 0x18U);

    if (!RomPtrToOff(tilesPtr, romSize, &tilesOff) || !RomPtrToOff(palPtr, romSize, &palOff)
        || !RomPtrToOff(mapPtr, romSize, &mapOff)) {
        return FALSE;
    }
    frames = (animFrameCount > 1U) ? (u32)animFrameCount : 1U;
    size_t totalTileBytes = (size_t)tilesSize + (size_t)(frames - 1U) * (size_t)animTileSize;
    if ((size_t)tilesOff + totalTileBytes > romSize || (size_t)palOff + (size_t)palLength * 2U > romSize
        || (size_t)mapOff + (size_t)xTiles * (size_t)yTiles * 2U > romSize) {
        return FALSE;
    }

    snprintf(dir, sizeof(dir), "%s/backgrounds/%s", vanillaDir, bg->name);
    if (!Platform_EnsureDir(dir)) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/palette.pal", dir);
    if (!WritePalFile(path, rom + palOff, palLength)) {
        return FALSE;
    }

    width = (u32)xTiles * 8U;
    height = (u32)yTiles * 8U;
    pixels = (u8 *)malloc((size_t)width * (size_t)height);
    if (pixels == NULL) {
        return FALSE;
    }

    for (u32 f = 0; f < frames; f++) {
        memset(pixels, 0, (size_t)width * (size_t)height);
        for (u32 ty = 0; ty < yTiles; ty++) {
            for (u32 tx = 0; tx < xTiles; tx++) {
                u16 entry = ReadLe16(rom + mapOff + ((size_t)ty * xTiles + tx) * 2U);
                u32 tileIdx = entry & 0x03FFU;
                bool32 xFlip = (entry & 0x0400U) != 0U;
                bool32 yFlip = (entry & 0x0800U) != 0U;
                u8 palRow = (u8)((entry >> 12) & 0x0FU);
                u32 tileByteOff = tileIdx * 32U;
                const u8 *tileBytes;

                if (f > 0U && tileByteOff + 32U <= animTileSize) {
                    tileBytes = rom + tilesOff + tilesSize + (size_t)(f - 1U) * animTileSize + tileByteOff;
                } else if (tileByteOff + 32U <= tilesSize) {
                    tileBytes = rom + tilesOff + tileByteOff;
                } else {
                    continue;
                }

                for (u32 py = 0; py < 8U; py++) {
                    u32 sy = yFlip ? (7U - py) : py;
                    u8 *dstRow = pixels + (size_t)(ty * 8U + py) * width + (tx * 8U);
                    for (u32 px = 0; px < 8U; px++) {
                        u32 sx = xFlip ? (7U - px) : px;
                        u8 b = tileBytes[sy * 4U + (sx >> 1)];
                        u8 pix4 = (sx & 1U) ? (u8)(b >> 4) : (u8)(b & 0x0FU);
                        dstRow[px] = (pix4 == 0U) ? 0U : (u8)(palRow * 16U + pix4);
                    }
                }
            }
        }

        if (frames == 1U) {
            snprintf(path, sizeof(path), "%s/layer.png", dir);
        } else {
            snprintf(path, sizeof(path), "%s/frame_%u.png", dir, (unsigned)f);
        }
        if (!WriteIndexedPng(path, pixels, width, height, rom + palOff, palLength)) {
            free(pixels);
            return FALSE;
        }
    }
    free(pixels);

    snprintf(path, sizeof(path), "%s/layer.lua", dir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp,
            "return {\n"
            "    width = %u,\n"
            "    height = %u,\n"
            "    x_tiles = %u,\n"
            "    y_tiles = %u,\n"
            "    frames = %u,\n"
            "    anim_delay = %u,\n"
            "    pal_offset = %u,\n"
            "    pal_length = %u,\n"
            "}\n",
            (unsigned)width, (unsigned)height, (unsigned)xTiles, (unsigned)yTiles, (unsigned)frames,
            (unsigned)animDelay, (unsigned)palOffset, (unsigned)palLength);
    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

/* ---------- 3. Menu / Title / Cutscene Tilemap Extractor ---------- */

static bool32 ExtractTilemap(const u8 *rom, size_t romSize, const char *vanillaDir, const TilemapDesc *tm)
{
    char dir[1536];
    char path[1600];
    u16 xTiles, yTiles, animTileSize, palOffset, palLength;
    u8 animFrameCount, animDelay;
    u32 tilesPtr, tilesSize, palPtr, mapPtr;
    u32 tilesOff, palOff, mapOff;
    u32 bytesPerTile, numTiles, cols, rows, mapCells;
    u8 *primaryPalRow = NULL;
    u8 *pixels = NULL;
    FILE *fp = NULL;

    if ((size_t)tm->off + 0x1CU > romSize) {
        return FALSE;
    }

    xTiles = ReadLe16(rom + tm->off + 0x00U);
    yTiles = ReadLe16(rom + tm->off + 0x02U);
    animTileSize = ReadLe16(rom + tm->off + 0x04U);
    animFrameCount = rom[tm->off + 0x06U];
    animDelay = rom[tm->off + 0x07U];
    tilesPtr = ReadLe32(rom + tm->off + 0x08U);
    tilesSize = ReadLe32(rom + tm->off + 0x0CU);
    palPtr = ReadLe32(rom + tm->off + 0x10U);
    palOffset = ReadLe16(rom + tm->off + 0x14U);
    palLength = ReadLe16(rom + tm->off + 0x16U);
    mapPtr = ReadLe32(rom + tm->off + 0x18U);

    if (!RomPtrToOff(tilesPtr, romSize, &tilesOff) || !RomPtrToOff(palPtr, romSize, &palOff)
        || !RomPtrToOff(mapPtr, romSize, &mapOff)) {
        return FALSE;
    }

    mapCells = (u32)xTiles * (u32)yTiles;
    size_t mapBytes = tm->isAffine ? (size_t)mapCells : (size_t)mapCells * 2U;
    if ((size_t)tilesOff + tilesSize > romSize || (size_t)palOff + (size_t)palLength * 2U > romSize
        || (size_t)mapOff + mapBytes > romSize) {
        return FALSE;
    }

    bytesPerTile = (tm->bpp == 8U) ? 64U : 32U;
    numTiles = tilesSize / bytesPerTile;
    if (numTiles == 0U) {
        return FALSE;
    }

    snprintf(dir, sizeof(dir), "%s/tilemaps/%s", vanillaDir, tm->name);
    if (!Platform_EnsureDir(dir)) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/palette.pal", dir);
    if (!WritePalFile(path, rom + palOff, palLength)) {
        return FALSE;
    }

    if (tm->bpp == 4U) {
        u8 *seen = (u8 *)calloc(numTiles, 1);
        primaryPalRow = (u8 *)calloc(numTiles, 1);
        if (seen == NULL || primaryPalRow == NULL) {
            free(seen);
            free(primaryPalRow);
            return FALSE;
        }
        for (u32 i = 0; i < mapCells; i++) {
            u16 w = ReadLe16(rom + mapOff + (size_t)i * 2U);
            u32 idx = w & 0x03FFU;
            if (idx < numTiles && !seen[idx]) {
                primaryPalRow[idx] = (u8)((w >> 12) & 0x0FU);
                seen[idx] = 1U;
            }
        }
        free(seen);
    }

    cols = (numTiles >= 16U) ? 16U : numTiles;
    rows = (numTiles + cols - 1U) / cols;
    pixels = (u8 *)calloc((size_t)(cols * 8U) * (size_t)(rows * 8U), 1);
    if (pixels == NULL) {
        free(primaryPalRow);
        return FALSE;
    }
    if (tm->bpp == 8U) {
        DecodeTiles8bppToIndexed(rom + tilesOff, numTiles, cols, pixels);
    } else {
        DecodeTiles4bppToIndexed(rom + tilesOff, numTiles, cols, primaryPalRow, numTiles, pixels);
    }
    snprintf(path, sizeof(path), "%s/tiles.png", dir);
    if (!WriteIndexedPng(path, pixels, cols * 8U, rows * 8U, rom + palOff, palLength)) {
        free(pixels);
        free(primaryPalRow);
        return FALSE;
    }
    free(pixels);

    if (animFrameCount > 1U && animTileSize > 0U) {
        u32 animTilesPerFrame = animTileSize / bytesPerTile;
        u32 numAnimFrames = (u32)animFrameCount - 1U;
        size_t animBytes = (size_t)numAnimFrames * (size_t)animTileSize;
        if ((size_t)tilesOff + tilesSize + animBytes > romSize || animTilesPerFrame == 0U) {
            free(primaryPalRow);
            return FALSE;
        }
        u32 animW = animTilesPerFrame * 8U;
        u32 animH = numAnimFrames * 8U;
        u8 *animPixels = (u8 *)calloc((size_t)animW * (size_t)animH, 1);
        if (animPixels == NULL) {
            free(primaryPalRow);
            return FALSE;
        }
        for (u32 f = 0; f < numAnimFrames; f++) {
            const u8 *frameSrc = rom + tilesOff + tilesSize + (size_t)f * animTileSize;
            u8 *frameDst = animPixels + (size_t)f * 8U * animW;
            if (tm->bpp == 8U) {
                DecodeTiles8bppToIndexed(frameSrc, animTilesPerFrame, animTilesPerFrame, frameDst);
            } else {
                DecodeTiles4bppToIndexed(frameSrc, animTilesPerFrame, animTilesPerFrame, primaryPalRow, numTiles, frameDst);
            }
        }
        snprintf(path, sizeof(path), "%s/anim.png", dir);
        bool32 animOk = WriteIndexedPng(path, animPixels, animW, animH, rom + palOff, palLength);
        free(animPixels);
        if (!animOk) {
            free(primaryPalRow);
            return FALSE;
        }
    }
    free(primaryPalRow);

    snprintf(path, sizeof(path), "%s/map.tmj", dir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    fprintf(fp,
            "{\"type\":\"map\",\"version\":\"1.10\",\"tiledversion\":\"1.10.2\","
            "\"orientation\":\"orthogonal\",\"renderorder\":\"right-down\","
            "\"tilewidth\":8,\"tileheight\":8,\"width\":%u,\"height\":%u,\"infinite\":false,"
            "\"tilesets\":[{\"firstgid\":1,\"name\":\"tiles\",\"image\":\"tiles.png\","
            "\"imagewidth\":%u,\"imageheight\":%u,\"tilewidth\":8,\"tileheight\":8,"
            "\"tilecount\":%u,\"columns\":%u}],"
            "\"layers\":[{\"name\":\"tiles\",\"type\":\"tilelayer\",\"width\":%u,\"height\":%u,\"data\":",
            (unsigned)xTiles, (unsigned)yTiles, (unsigned)(cols * 8U), (unsigned)(rows * 8U),
            (unsigned)numTiles, (unsigned)cols, (unsigned)xTiles, (unsigned)yTiles);

    if (tm->isAffine) {
        fputc('[', fp);
        for (u32 i = 0; i < mapCells; i++) {
            if (i != 0U) {
                fputc(',', fp);
            }
            fprintf(fp, "%u", (unsigned)rom[mapOff + i] + 1U);
        }
        fputc(']', fp);
    } else {
        WriteJsonGidArrayFromU16(fp, rom + mapOff, mapCells);
    }

    fprintf(fp,
            "}],\"sa3\":{\"affine\":%s,\"bpp\":%u,\"tilesSize\":%u,\"animTileSize\":%u,"
            "\"animFrameCount\":%u,\"animDelay\":%u,\"palOffset\":%u,\"palLength\":%u",
            tm->isAffine ? "true" : "false", (unsigned)tm->bpp, (unsigned)tilesSize, (unsigned)animTileSize,
            (unsigned)animFrameCount, (unsigned)animDelay, (unsigned)palOffset, (unsigned)palLength);

    if (!tm->isAffine) {
        fputs(",\"palrows\":", fp);
        WriteJsonPalRowArrayFromU16(fp, rom + mapOff, mapCells);
    }
    fputs("}}\n", fp);

    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

/* ---------- 4. GB Player Map Extractor (kGbPlayerLogoTilemap) ---------- */

static bool32 ExtractGbPlayerMap(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char dir[1536];
    char path[1600];
    FILE *fp;
    u32 cells = GB_PLAYER_MAP_WIDTH * GB_PLAYER_MAP_HEIGHT;

    if ((size_t)GB_PLAYER_MAP_OFFSET + (size_t)cells * 2U > romSize) {
        return FALSE;
    }

    snprintf(dir, sizeof(dir), "%s/tilemaps/gb_player_map", vanillaDir);
    if (!Platform_EnsureDir(dir)) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/map.tmj", dir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    fprintf(fp,
            "{\"type\":\"map\",\"version\":\"1.10\",\"tiledversion\":\"1.10.2\","
            "\"orientation\":\"orthogonal\",\"renderorder\":\"right-down\","
            "\"tilewidth\":8,\"tileheight\":8,\"width\":%u,\"height\":%u,\"infinite\":false,"
            "\"tilesets\":[],"
            "\"layers\":[{\"name\":\"tiles\",\"type\":\"tilelayer\",\"width\":%u,\"height\":%u,\"data\":",
            (unsigned)GB_PLAYER_MAP_WIDTH, (unsigned)GB_PLAYER_MAP_HEIGHT,
            (unsigned)GB_PLAYER_MAP_WIDTH, (unsigned)GB_PLAYER_MAP_HEIGHT);
    WriteJsonGidArrayFromU16(fp, rom + GB_PLAYER_MAP_OFFSET, cells);
    fputs("}],\"sa3\":{\"affine\":false,\"bpp\":8,\"tilesSize\":0,\"animTileSize\":0,"
          "\"animFrameCount\":0,\"animDelay\":0,\"palOffset\":0,\"palLength\":0,\"palrows\":",
          fp);
    WriteJsonPalRowArrayFromU16(fp, rom + GB_PLAYER_MAP_OFFSET, cells);
    fputs("}}\n", fp);

    return (fclose(fp) == 0) ? TRUE : FALSE;
}

/* ---------- 5. Index Lua & Manifest ---------- */

static bool32 WriteIndexLua(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/tilemaps/index.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }

    fputs("return {\n    stages = {\n", fp);
    for (u32 i = 0; i < BG_EXTRACT_NUM_STAGES; i++) {
        const StageDesc *st = &kStages[i];
        fprintf(fp, "        { name = \"%s\", coll = \"%s\", fg0_slots = { ", st->name, st->collName);
        for (u8 s = 0; s < st->fg0SlotCount; s++) {
            if (s != 0U) {
                fputs(", ", fp);
            }
            fprintf(fp, "%u", (unsigned)st->fg0Slots[s]);
        }
        fputs(" }, fg1_slots = { ", fp);
        for (u8 s = 0; s < st->fg1SlotCount; s++) {
            if (s != 0U) {
                fputs(", ", fp);
            }
            fprintf(fp, "%u", (unsigned)st->fg1Slots[s]);
        }
        if (st->singlepak) {
            fputs(" }, singlepak = true },\n", fp);
        } else {
            fputs(" } },\n", fp);
        }
    }

    fputs("    },\n    backgrounds = {\n", fp);
    for (u32 i = 0; i < BG_EXTRACT_NUM_BGS; i++) {
        const BgDesc *bg = &kBackgrounds[i];
        fprintf(fp, "        { name = \"%s\", slots = { ", bg->name);
        for (u8 s = 0; s < bg->slotCount; s++) {
            if (s != 0U) {
                fputs(", ", fp);
            }
            fprintf(fp, "%u", (unsigned)bg->slots[s]);
        }
        if (bg->singlepak) {
            fputs(" }, singlepak = true },\n", fp);
        } else {
            fputs(" } },\n", fp);
        }
    }

    fputs("    },\n    tilemaps = {\n", fp);
    for (u32 i = 0; i < BG_EXTRACT_NUM_TILEMAPS; i++) {
        const TilemapDesc *tm = &kTilemaps[i];
        fprintf(fp, "        { name = \"%s\", slots = { %u }", tm->name, (unsigned)tm->slot);
        if (tm->palAlias != NULL) {
            fprintf(fp, ", pal_alias = \"%s\"", tm->palAlias);
        }
        fputs(" },\n", fp);
    }
    for (u32 i = 0; i < BG_EXTRACT_NUM_SINGLEPAK; i++) {
        const TilemapDesc *tm = &kSinglePakUiTilemaps[i];
        fprintf(fp, "        { name = \"%s\", slots = {}, singlepak_ui = %u },\n", tm->name, (unsigned)tm->slot);
    }
    fputs("        { name = \"gb_player_map\", slots = {}, gb_player = true },\n", fp);
    fputs("    },\n}\n", fp);

    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 WriteBgManifest(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, BG_MANIFEST_FILE);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp,
            "version=%d\n"
            "rom_title=SONIC ADVANC\n"
            "rom_code=B3SP\n"
            "stages=%u\n"
            "backgrounds=%u\n"
            "tilemaps=%u\n",
            BG_MANIFEST_VERSION, (unsigned)BG_EXTRACT_NUM_STAGES, (unsigned)BG_EXTRACT_NUM_BGS,
            (unsigned)BG_EXTRACT_TOTAL_TILEMAPS);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

bool32 CExtractor_NeedsBgExtract(void)
{
    char vanillaDir[1024];
    char path[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    int stages = -1;
    int backgrounds = -1;
    int tilemaps = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(path, sizeof(path), "%s/%s", vanillaDir, BG_MANIFEST_FILE);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/tilemaps/index.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/stages/zone_1_act_1_fg/map.tmj", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/backgrounds/zone_1_act_1_bg0/layer.png", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, BG_MANIFEST_FILE);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (sscanf(line, "stages=%d", &val) == 1) {
            stages = val;
        } else if (sscanf(line, "backgrounds=%d", &val) == 1) {
            backgrounds = val;
        } else if (sscanf(line, "tilemaps=%d", &val) == 1) {
            tilemaps = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == BG_MANIFEST_VERSION && stages == (int)BG_EXTRACT_NUM_STAGES && backgrounds == (int)BG_EXTRACT_NUM_BGS
            && tilemaps == (int)BG_EXTRACT_TOTAL_TILEMAPS && hasRomCode)
        ? FALSE
        : TRUE;
}

/* ---------- Parallel Extraction Entry Point ---------- */

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 failedFlags[BG_EXTRACT_TOTAL_JOBS];
} BgExtractCtx;

static void ExtractBgJobWorker(u32 jobIdx, void *user)
{
    BgExtractCtx *ctx = (BgExtractCtx *)user;
    bool32 ok = FALSE;

    if (jobIdx < BG_EXTRACT_NUM_STAGES) {
        ok = ExtractStage(ctx->rom, ctx->romSize, ctx->vanillaDir, &kStages[jobIdx]);
        if (!ok) {
            fprintf(stderr, "[EXTRACTOR] Failed to extract stage '%s'\n", kStages[jobIdx].name);
        }
    } else if (jobIdx < BG_EXTRACT_NUM_STAGES + BG_EXTRACT_NUM_BGS) {
        u32 idx = jobIdx - BG_EXTRACT_NUM_STAGES;
        ok = ExtractBackground(ctx->rom, ctx->romSize, ctx->vanillaDir, &kBackgrounds[idx]);
        if (!ok) {
            fprintf(stderr, "[EXTRACTOR] Failed to extract background '%s'\n", kBackgrounds[idx].name);
        }
    } else if (jobIdx < BG_EXTRACT_NUM_STAGES + BG_EXTRACT_NUM_BGS + BG_EXTRACT_NUM_TILEMAPS) {
        u32 idx = jobIdx - BG_EXTRACT_NUM_STAGES - BG_EXTRACT_NUM_BGS;
        ok = ExtractTilemap(ctx->rom, ctx->romSize, ctx->vanillaDir, &kTilemaps[idx]);
        if (!ok) {
            fprintf(stderr, "[EXTRACTOR] Failed to extract tilemap '%s'\n", kTilemaps[idx].name);
        }
    } else if (jobIdx < BG_EXTRACT_NUM_STAGES + BG_EXTRACT_NUM_BGS + BG_EXTRACT_NUM_TILEMAPS + BG_EXTRACT_NUM_SINGLEPAK) {
        u32 idx = jobIdx - BG_EXTRACT_NUM_STAGES - BG_EXTRACT_NUM_BGS - BG_EXTRACT_NUM_TILEMAPS;
        ok = ExtractTilemap(ctx->rom, ctx->romSize, ctx->vanillaDir, &kSinglePakUiTilemaps[idx]);
        if (!ok) {
            fprintf(stderr, "[EXTRACTOR] Failed to extract singlepak UI tilemap '%s'\n", kSinglePakUiTilemaps[idx].name);
        }
    } else {
        ok = ExtractGbPlayerMap(ctx->rom, ctx->romSize, ctx->vanillaDir);
        if (!ok) {
            fprintf(stderr, "[EXTRACTOR] Failed to extract gb_player_map\n");
        }
    }

    if (!ok) {
        ctx->failedFlags[jobIdx] = 1U;
    }
}

bool32 CExtractorBg_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char subDir[1536];
    BgExtractCtx *ctx;
    bool32 ok = TRUE;

    fprintf(stderr, "[EXTRACTOR] Extracting vanilla stages, backgrounds, and tilemaps into '%s/'...\n", vanillaDir);

    snprintf(subDir, sizeof(subDir), "%s/stages", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }
    snprintf(subDir, sizeof(subDir), "%s/backgrounds", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }
    snprintf(subDir, sizeof(subDir), "%s/tilemaps", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }

    ctx = (BgExtractCtx *)calloc(1, sizeof(BgExtractCtx));
    if (ctx == NULL) {
        return FALSE;
    }
    ctx->rom = rom;
    ctx->romSize = romSize;
    ctx->vanillaDir = vanillaDir;

    Platform_RunParallel(BG_EXTRACT_TOTAL_JOBS, ExtractBgJobWorker, ctx);

    for (u32 i = 0; i < BG_EXTRACT_TOTAL_JOBS; i++) {
        if (ctx->failedFlags[i]) {
            ok = FALSE;
        }
    }
    free(ctx);

    if (ok) {
        ok = WriteIndexLua(vanillaDir);
    }
    if (ok) {
        ok = WriteBgManifest(vanillaDir);
        fprintf(stderr, "[EXTRACTOR] Extracted %u stages, %u backgrounds, %u tilemaps into '%s/'\n",
                (unsigned)BG_EXTRACT_NUM_STAGES, (unsigned)BG_EXTRACT_NUM_BGS, (unsigned)BG_EXTRACT_TOTAL_TILEMAPS,
                vanillaDir);
    }
    return ok;
}
