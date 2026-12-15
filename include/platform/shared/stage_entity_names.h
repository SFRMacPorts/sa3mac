#ifndef GUARD_PLATFORM_SHARED_STAGE_ENTITY_NAMES_H
#define GUARD_PLATFORM_SHARED_STAGE_ENTITY_NAMES_H

#include <string.h>

#include "gba/types.h"

/*
 * Bijective string <-> numeric-id tables for stage entities (Phase 3T Step T4).
 * Shared by c_extractor_stage.c and stage_content_store.c so no numeric entity
 * IDs ever appear in vanilla/stages/<name>/entities.tmj.
 */

#define STAGE_ENTITY_NUM_INTERACTABLES    145
#define STAGE_ENTITY_NUM_MP_INTERACTABLES 25
#define STAGE_ENTITY_NUM_ENEMIES          34
#define STAGE_ENTITY_NUM_ITEMBOXES        8

static const char *const kStageInteractableNames[STAGE_ENTITY_NUM_INTERACTABLES] = {
    /* 000 */ "toggle_player_layer_swap",
    /* 001 */ "toggle_player_layer_front",
    /* 002 */ "toggle_player_layer_back",
    /* 003 */ "zone_warp",
    /* 004 */ "warp",
    /* 005 */ "spring_up",
    /* 006 */ "spring_down",
    /* 007 */ "spring_left",
    /* 008 */ "spring_right",
    /* 009 */ "spring_up_left",
    /* 010 */ "spring_down_left",
    /* 011 */ "spring_up_right",
    /* 012 */ "spring_down_right",
    /* 013 */ "spring_small_up_right",
    /* 014 */ "spring_small_up_left",
    /* 015 */ "interactable_015",
    /* 016 */ "platform_0_0",
    /* 017 */ "platform_0_1",
    /* 018 */ "platform_0_2",
    /* 019 */ "platform_0_3",
    /* 020 */ "platform_1_0",
    /* 021 */ "platform_1_1",
    /* 022 */ "platform_1_2",
    /* 023 */ "platform_1_3",
    /* 024 */ "platform_2_0",
    /* 025 */ "platform_2_1",
    /* 026 */ "platform_2_2",
    /* 027 */ "platform_2_3",
    /* 028 */ "blue_button",
    /* 029 */ "spikes_up",
    /* 030 */ "spikes_down",
    /* 031 */ "spikes_left",
    /* 032 */ "spikes_right",
    /* 033 */ "spikes_hiding_up",
    /* 034 */ "spikes_hiding_down",
    /* 035 */ "booster_default",
    /* 036 */ "booster_tilt_left_small",
    /* 037 */ "booster_tilt_right_small",
    /* 038 */ "booster_tilt_left_big",
    /* 039 */ "booster_tilt_right_big",
    /* 040 */ "booster_wall",
    /* 041 */ "trampoline_a",
    /* 042 */ "trampoline_b",
    /* 043 */ "ramp",
    /* 044 */ "rotating_handle",
    /* 045 */ "lift",
    /* 046 */ "interactable_046",
    /* 047 */ "interactable_047",
    /* 048 */ "interactable_048",
    /* 049 */ "interactable_049",
    /* 050 */ "interactable_050",
    /* 051 */ "interactable_051",
    /* 052 */ "interactable_052",
    /* 053 */ "interactable_053",
    /* 054 */ "checkpoint",
    /* 055 */ "goal_ring",
    /* 056 */ "bouncy_bar",
    /* 057 */ "breakable_wall",
    /* 058 */ "dash_ring_0",
    /* 059 */ "dash_ring_1",
    /* 060 */ "interactable_060",
    /* 061 */ "platform_raising_wheel",
    /* 062 */ "platform_raising_wheel_platform",
    /* 063 */ "seesaw",
    /* 064 */ "deco_rock",
    /* 065 */ "flat_spring",
    /* 066 */ "omochao",
    /* 067 */ "button_platform_a",
    /* 068 */ "button_platform_b",
    /* 069 */ "platform_crumbling_a",
    /* 070 */ "platform_crumbling_b",
    /* 071 */ "red_button",
    /* 072 */ "grind_rail_0",
    /* 073 */ "interactable_073",
    /* 074 */ "interactable_074",
    /* 075 */ "bonus_capsule",
    /* 076 */ "interactable_076",
    /* 077 */ "grind_rail_1",
    /* 078 */ "grind_rail_2",
    /* 079 */ "grind_rail_3",
    /* 080 */ "grind_rail_4",
    /* 081 */ "interactable_081",
    /* 082 */ "interactable_082",
    /* 083 */ "bonus_game_ui",
    /* 084 */ "slow_chaos_lift",
    /* 085 */ "interactable_085",
    /* 086 */ "interactable_086",
    /* 087 */ "trigger_boss_or_goal",
    /* 088 */ "attached_platform",
    /* 089 */ "water_cannon",
    /* 090 */ "interactable_090",
    /* 091 */ "accordion_spring",
    /* 092 */ "bungee_cord",
    /* 093 */ "interactable_093",
    /* 094 */ "pole",
    /* 095 */ "waterfall_resist",
    /* 096 */ "act_ring",
    /* 097 */ "special_spring",
    /* 098 */ "factory_ring",
    /* 099 */ "bonus_ufo",
    /* 100 */ "death_crusher",
    /* 101 */ "platform_on_a_path",
    /* 102 */ "platform_propelled",
    /* 103 */ "platform_maybe_falling",
    /* 104 */ "suction",
    /* 105 */ "air_bubbles",
    /* 106 */ "ice_spike",
    /* 107 */ "platform_square",
    /* 108 */ "sunset_bridge",
    /* 109 */ "platform_spiked",
    /* 110 */ "spring_in_a_box",
    /* 111 */ "rocket",
    /* 112 */ "ferris_wheel",
    /* 113 */ "windup_block",
    /* 114 */ "minecart",
    /* 115 */ "panda_cart",
    /* 116 */ "interactable_116",
    /* 117 */ "interactable_117",
    /* 118 */ "interactable_118",
    /* 119 */ "interactable_119",
    /* 120 */ "gondola",
    /* 121 */ "boulder",
    /* 122 */ "ufo_platform",
    /* 123 */ "closing_wall",
    /* 124 */ "ice_launcher",
    /* 125 */ "interactable_125",
    /* 126 */ "interactable_126",
    /* 127 */ "interactable_127",
    /* 128 */ "interactable_128",
    /* 129 */ "interactable_129",
    /* 130 */ "interactable_130",
    /* 131 */ "pendulum",
    /* 132 */ "spring_platform_a",
    /* 133 */ "spring_platform_b",
    /* 134 */ "interactable_134",
    /* 135 */ "interactable_135",
    /* 136 */ "maze_enter",
    /* 137 */ "maze_corner",
    /* 138 */ "maze_exit",
    /* 139 */ "platform_chaos_angel",
    /* 140 */ "chao_in_stage",
    /* 141 */ "special_key",
    /* 142 */ "final_zone_ring",
    /* 143 */ "chao_in_playground",
    /* 144 */ "emerald_in_playground",
};

static const char *const kStageMpInteractableNames[STAGE_ENTITY_NUM_MP_INTERACTABLES] = {
    /* 000 */ "toggle_player_layer_swap",
    /* 001 */ "toggle_player_layer_front",
    /* 002 */ "toggle_player_layer_back",
    /* 003 */ "interactable_015",
    /* 004 */ "spring_up",
    /* 005 */ "spring_left",
    /* 006 */ "spring_right",
    /* 007 */ "spring_small_up_right",
    /* 008 */ "platform_0_0",
    /* 009 */ "platform_0_3",
    /* 010 */ "platform_1_0",
    /* 011 */ "platform_1_3",
    /* 012 */ "ramp",
    /* 013 */ "spikes_up",
    /* 014 */ "booster_default",
    /* 015 */ "grind_rail_0",
    /* 016 */ "interactable_073",
    /* 017 */ "interactable_074",
    /* 018 */ "interactable_076",
    /* 019 */ "grind_rail_1",
    /* 020 */ "grind_rail_2",
    /* 021 */ "grind_rail_3",
    /* 022 */ "grind_rail_4",
    /* 023 */ "multiplayer_item_box",
    /* 024 */ "multiplayer_chao",
};

static const char *const kStageEnemyNames[STAGE_ENTITY_NUM_ENEMIES] = {
    /* 000 */ "spinner",
    /* 001 */ "akatento",
    /* 002 */ "aotento",
    /* 003 */ "condor",
    /* 004 */ "geko_geko",
    /* 005 */ "buzzer",
    /* 006 */ "minimole",
    /* 007 */ "ape_0",
    /* 008 */ "ape_1",
    /* 009 */ "takkon",
    /* 010 */ "jousun_right",
    /* 011 */ "jousun_left",
    /* 012 */ "uutsubo_0",
    /* 013 */ "uutsubo_1",
    /* 014 */ "uutsubo_2",
    /* 015 */ "uutsubo_3",
    /* 016 */ "guard",
    /* 017 */ "juggling",
    /* 018 */ "gao_gao",
    /* 019 */ "bu_bu",
    /* 020 */ "ginpe",
    /* 021 */ "yadokk",
    /* 022 */ "yukigasen_right",
    /* 023 */ "yukigasen_left",
    /* 024 */ "yukigasen_right_high_cooldown",
    /* 025 */ "yukigasen_left_high_cooldown",
    /* 026 */ "hariisen",
    /* 027 */ "clam",
    /* 028 */ "kyacchaa",
    /* 029 */ "kamaki",
    /* 030 */ "guru_guru",
    /* 031 */ "marun",
    /* 032 */ "muukaden_0",
    /* 033 */ "muukaden_1",
};

static const char *const kStageItemboxNames[STAGE_ENTITY_NUM_ITEMBOXES] = {
    /* 000 */ "one_up",
    /* 001 */ "five_rings",
    /* 002 */ "ten_rings",
    /* 003 */ "random_rings",
    /* 004 */ "speed_shoes",
    /* 005 */ "invincibility",
    /* 006 */ "shield",
    /* 007 */ "magnet_shield",
};

static inline const char *StageEntity_InteractableName(u8 id)
{
    return (id < STAGE_ENTITY_NUM_INTERACTABLES) ? kStageInteractableNames[id] : NULL;
}

static inline int StageEntity_InteractableId(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < STAGE_ENTITY_NUM_INTERACTABLES; i++) {
        if (strcmp(kStageInteractableNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

static inline const char *StageEntity_MpInteractableName(u8 id)
{
    return (id < STAGE_ENTITY_NUM_MP_INTERACTABLES) ? kStageMpInteractableNames[id] : NULL;
}

static inline int StageEntity_MpInteractableId(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < STAGE_ENTITY_NUM_MP_INTERACTABLES; i++) {
        if (strcmp(kStageMpInteractableNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

static inline const char *StageEntity_EnemyName(u8 id)
{
    return (id < STAGE_ENTITY_NUM_ENEMIES) ? kStageEnemyNames[id] : NULL;
}

static inline int StageEntity_EnemyId(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < STAGE_ENTITY_NUM_ENEMIES; i++) {
        if (strcmp(kStageEnemyNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

static inline const char *StageEntity_ItemboxName(u8 id)
{
    return (id < STAGE_ENTITY_NUM_ITEMBOXES) ? kStageItemboxNames[id] : NULL;
}

static inline int StageEntity_ItemboxId(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (int i = 0; i < STAGE_ENTITY_NUM_ITEMBOXES; i++) {
        if (strcmp(kStageItemboxNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

#endif // GUARD_PLATFORM_SHARED_STAGE_ENTITY_NAMES_H
