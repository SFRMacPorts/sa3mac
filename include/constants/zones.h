#ifndef INC_CONSTANTS_ZONES_H
#define INC_CONSTANTS_ZONES_H

#define ZONE_INDEX_0      0
#define ZONE_INDEX_1      1
#define ZONE_INDEX_2      2
#define ZONE_INDEX_3      3
#define ZONE_INDEX_4      4
#define ZONE_INDEX_5      5
#define ZONE_INDEX_6      6
#define ZONE_INDEX_FINALE 7
#define ZONE_INDEX_EXTRA  8

#define ACT_SLOT_PLACEHOLDER   0
#define ACT_SLOT_SPECIAL_AREA  1
#define ACT_SLOT_FACTORY       1
#define ACT_SLOT_CHAO_GARDEN   1
#define ACT_SLOT_ALTAR         1
#define ACT_SLOT_HUB_AREA      2
#define ACT_SLOT_WORLD_MAP     2
#define ACT_SLOT_EXTRA_STAGE   2
#define ACT_SLOT_STAGE_1       3
#define ACT_SLOT_STAGE_2       4
#define ACT_SLOT_STAGE_3       5
#define ACT_SLOT_STAGE_4       6 // Unused in final game
#define ACT_SLOT_BOSS          7
#define ACT_SLOT_BONUS_CAPSULE 8
#define ACT_SLOT_BONUS_ENEMIES 9

#define ACT_UNLOCK_MASK_INITIAL ((1 << ACT_SLOT_PLACEHOLDER) | (1 << ACT_SLOT_SPECIAL_AREA) | (1 << ACT_SLOT_HUB_AREA))

#define ACT_FINALE_ENTRY_SA2 ACT_SLOT_STAGE_1
#define ACT_FINALE_EXTRA_SA2 ACT_SLOT_STAGE_2

#define COURSE_ZONE_COUNT    7
#define ZONE_ACT_COUNT       10
#define ZONE_ACT_SLOT_STRIDE (ZONE_ACT_COUNT)

#define LEVEL_ID_ALTAR_EMERALD 71
#define LEVEL_ID_EXTRA_STAGE 72

#define LEVEL_ID_OF(zone, act) ((zone)*ZONE_ACT_SLOT_STRIDE) + (act)
#define LEVEL_ACT_SLOT(lvl)         ((lvl) & (ZONE_ACT_SLOT_STRIDE - 1))

/* Legacy vanilla stage slot count kept for tables not yet migrated off static arrays.
 * New code and resolvers MUST use ModLevels_Count() / ModLevel_Resolve* (mod_levels.h). */
#define VANILLA_NUM_LEVEL_IDS 73
#define LEVEL_ID_COUNT        VANILLA_NUM_LEVEL_IDS
#define MAX_STAGE_IDS         65535

#define LEVEL_ZONE_OF(level) ((level) >> 2)
// ((((level) / (ZONE_ACT_COUNT + 1)) * 2) | ((level) & 1))
#define LEVEL_COURSE_SLOT_OF(level)        ((((level) / ZONE_ACT_SLOT_STRIDE) << 0x19 >> 0x18) | ((level)&1))
#define COURSE_LEVEL_SLOT_OF(level) (((level) >> 1) + ((level)&1))

#define COURSE_SLOT_OF(zone, act) (LEVEL_COURSE_SLOT_OF(LEVEL_ID_OF(zone, act)))

#define EMERALD_ZONE_BIT(zone) (1 << (zone))
#define EMERALD_MASK_ALL_ZONES                                                                                                            \
    (EMERALD_ZONE_BIT(ZONE_INDEX_0) | EMERALD_ZONE_BIT(ZONE_INDEX_1) | EMERALD_ZONE_BIT(ZONE_INDEX_2) | EMERALD_ZONE_BIT(ZONE_INDEX_3) | EMERALD_ZONE_BIT(ZONE_INDEX_4)                 \
     | EMERALD_ZONE_BIT(ZONE_INDEX_5) | EMERALD_ZONE_BIT(ZONE_INDEX_6))

#define EMERALD_MASK_FINALE_DONE EMERALD_ZONE_BIT(7)

#define LEVEL_IS_FINALE(lvl) ((lvl) == LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_ALTAR))
#define LEVEL_IS_EXTRA(lvl) ((lvl) == LEVEL_ID_OF(ZONE_INDEX_FINALE, ACT_SLOT_EXTRA_STAGE))
#define LEVEL_IS_BOSS(lvl)  ((LEVEL_ACT_SLOT(lvl) == ACT_SLOT_BOSS) || (LEVEL_IS_FINALE(lvl) && !gFinalBossActive) || LEVEL_IS_EXTRA(lvl))

#define DURATION_FRAMES(minutes, seconds) (int)(((minutes * 60.) + seconds) * NOMINAL_FPS)
#define COURSE_TIME_LIMIT        (DURATION_FRAMES(10, 0))

#endif // INC_CONSTANTS_ZONES_H
