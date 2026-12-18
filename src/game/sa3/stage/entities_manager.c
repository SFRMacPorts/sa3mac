#include <string.h>
#include "global.h"
#include "core.h"
#include "task.h"

#include "malloc_ewram.h"

// TODO: Merge with below include-block
#include "game/shared/stage/camera.h"
#include "game/game.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/entities_manager.h"
#include "game/save.h" // for DIFFICULTY_LEVEL_RELAXED
#include "game/sa3/stage/stage.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_enemies.h"

#include "constants/move_states.h"
#include "constants/zones.h"

#include "lib/m4a/m4a.h"

#if 0
#include "game/shared/stage/camera.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/entities_manager.h"
#include "game/shared/stage/enemy_defeat_score.h"
#include "game/sa2/stage/itembox.h"

#include "game/sa2/stage/interactables/platform_thin.h"
#include "game/sa2/stage/interactables/ceiling_slope.h"
#include "game/sa2/stage/interactables/grind_rail.h"
#include "game/sa2/stage/interactables/platform_square.h"
#include "game/sa2/stage/interactables/platform.h"
#include "game/sa2/stage/interactables/ramp.h"
#include "game/sa2/stage/interactables/slidy_ice.h"
#include "game/sa2/stage/interactables/spring.h"
#include "game/sa2/stage/interactables/pipe.h"

#include "game/sa2/stage/interactables/leaf_forest/windmill.h"
#include "game/sa2/stage/interactables/leaf_forest/checkpoint.h"
#include "game/sa2/stage/interactables/leaf_forest/gapped_loop.h"
#include "game/sa2/stage/interactables/leaf_forest/stage_goal.h"
#include "game/sa2/stage/interactables/leaf_forest/corkscrew.h"
#include "game/sa2/stage/interactables/leaf_forest/corkscrew_3d.h"
#include "game/sa2/stage/interactables/leaf_forest/incline_ramp.h"
#include "game/sa2/stage/interactables/leaf_forest/toggle_player_layer.h"
#include "game/sa2/stage/interactables/leaf_forest/bouncy_bar.h"
#include "game/sa2/stage/interactables/leaf_forest/spring_bouncy.h"
#include "game/sa2/stage/interactables/leaf_forest/rotating_handle.h"
#include "game/sa2/stage/interactables/leaf_forest/platform_crumbling.h"
#include "game/sa2/stage/interactables/leaf_forest/spikes.h"
#include "game/sa2/stage/interactables/leaf_forest/booster.h"
#include "game/sa2/stage/interactables/leaf_forest/decoration.h"

#include "game/sa2/stage/interactables/hot_crater/crane.h"
#include "game/sa2/stage/interactables/hot_crater/dash_ring.h"
#include "game/sa2/stage/interactables/hot_crater/windup_stick.h"
#include "game/sa2/stage/interactables/hot_crater/floating_spring.h"
#include "game/sa2/stage/interactables/hot_crater/turnaround_bar.h"
#include "game/sa2/stage/interactables/hot_crater/hook_rail.h"

#include "game/sa2/stage/interactables/music_plant/note_sphere.h"
#include "game/sa2/stage/interactables/music_plant/pipe_horn.h"
#include "game/sa2/stage/interactables/music_plant/french_horn.h"
#include "game/sa2/stage/interactables/music_plant/keyboard.h"
#include "game/sa2/stage/interactables/music_plant/note_block.h"
#include "game/sa2/stage/interactables/music_plant/chord.h"
#include "game/sa2/stage/interactables/music_plant/german_flute.h"

#include "game/sa2/stage/interactables/ice_paradise/big_snowball.h"
#include "game/sa2/stage/interactables/ice_paradise/funnel_sphere.h"
#include "game/sa2/stage/interactables/ice_paradise/half_pipe.h"
#include "game/sa2/stage/interactables/ice_paradise/slowing_snow.h"

#include "game/sa2/stage/interactables/sky_canyon/propeller.h"
#include "game/sa2/stage/interactables/sky_canyon/fan.h"
#include "game/sa2/stage/interactables/sky_canyon/small_windmill.h"
#include "game/sa2/stage/interactables/sky_canyon/whirlwind.h"
#include "game/sa2/stage/interactables/sky_canyon/propeller_spring.h"

#include "game/sa2/stage/interactables/techno_base/light_globe.h"
#include "game/sa2/stage/interactables/techno_base/light_bridge.h"
#include "game/sa2/stage/interactables/techno_base/arrow_platform.h"
#include "game/sa2/stage/interactables/techno_base/spike_platform.h"
#include "game/sa2/stage/interactables/techno_base/bounce_block.h"

#include "game/sa2/stage/interactables/egg_utopia/pole.h"
#include "game/sa2/stage/interactables/egg_utopia/flying_handle.h"
#include "game/sa2/stage/interactables/egg_utopia/gravity_toggle.h"
#include "game/sa2/stage/interactables/egg_utopia/cannon.h"
#include "game/sa2/stage/interactables/egg_utopia/iron_ball.h"
#include "game/sa2/stage/interactables/egg_utopia/speeding_platform.h"
#include "game/sa2/stage/interactables/egg_utopia/launcher.h"

#include "game/sa2/stage/interactables/note_particle.h"
#include "game/sa2/stage/interactables/105.h"
#include "game/sa2/stage/interactables/special_ring.h"
#include "game/sa2/stage/interactables/collect_rings_lap_trigger.h"
#include "game/sa2/stage/interactables/sky_canyon_init.h"

#include "game/sa2/stage/mystery_itembox.h"

#include "game/sa2/stage/enemies/kiki.h"
#include "game/sa2/stage/enemies/kura_kura.h"
#include "game/sa2/stage/enemies/flickey.h"
#include "game/sa2/stage/enemies/kubinaga.h"
#include "game/sa2/stage/enemies/hammerhead.h"
#include "game/sa2/stage/enemies/bullet_buzzer.h"
#include "game/sa2/stage/enemies/circus.h"
#include "game/sa2/stage/enemies/yado.h"
#include "game/sa2/stage/enemies/pen.h"
#include "game/sa2/stage/enemies/gohla.h"
#include "game/sa2/stage/enemies/bell.h"
#include "game/sa2/stage/enemies/straw.h"
#include "game/sa2/stage/enemies/kyura.h"
#include "game/sa2/stage/enemies/balloon.h"
#include "game/sa2/stage/enemies/mouse.h"
#include "game/sa2/stage/enemies/koura.h"
#include "game/sa2/stage/enemies/madillo.h"
#include "game/sa2/stage/enemies/piko_piko.h"
#include "game/sa2/stage/enemies/geji_geji.h"
#include "game/sa2/stage/enemies/star.h"
#include "game/sa2/stage/enemies/mon.h"
#include "game/sa2/stage/enemies/buzzer.h"
#include "game/sa2/stage/enemies/spinner.h"

#include "game/sa2/assets/compressed/entities.h"

#include "constants/sa2/zones.h"
#include "constants/sa2/songs.h"
#endif

#define DEFEAT_SCORE_TIER_COUNT          5
#define REGION_OFFSET_LOOKUP(p, hrc, rx, ry) (*((u32 *)((((u8 *)(p)) + (((hrc) * (ry)) * (sizeof(u32)))) + ((rx) * (sizeof(u32))))))

typedef struct TaskNode *(*StageTaskFactory)(void);

typedef struct SpawnBounds {
    CameraPosInt boundLeft, boundTop;
    CameraPosInt boundRight, boundBottom;
} SpawnBounds;

typedef struct SpawnScanState {
    /* 0x00 */ u16 regionColumn;
    /* 0x02 */ u16 regionRow;
    /* 0x04 */ u32 columnCount; // number of regions of current map on X-axis
    /* 0x08 */ u32 rowCount; // number of regions of current map on Y-axis
    /* 0x0C */ EntityPlacement *entryA;
    /* 0x10 */ EntityPlacement *entryB;
    /* 0x14 */ EntityPlacementIndexed *entryC;
    /* 0x18 */ s32 entityOrdinal;
    /* 0x1C */ s32 worldX;
    /* 0x20 */ s32 worldY;
    /* 0x24 */ SpawnBounds spawnRangeA;
    /* 0x34 */ SpawnBounds spawnRangeB;

    // NOTE: These point to an offset table in the respective entity data.
    //       The offsets point to each camera region's entities block.
    //       The table size is defined by the decompressed entity data.
    //
    // TODO: Add reference to and improve this explanation!
    /* 0x44 */ u32 *enemyOffsets;
    /* 0x48 */ u32 *gimmickOffsets; // aka "gimmicks"
    /* 0x4C */ u32 *itemOffsets;
} SpawnScanState; /* 0x50 */

/* Vanilla EntityPlacement.index -> Lua enemy id mapping (data/lua/enemies/<id>.lua). */
static const char *const kEnemyLuaIds[] = {
    /* 000 */ "spinner",
    /* 001 */ "akatento",
    /* 002 */ "aotento",
    /* 003 */ "condor",
    /* 004 */ "gekogeko",
    /* 005 */ "buzzer",
    /* 006 */ "minimole",
    /* 007 */ "ape",
    /* 008 */ "ape",
    /* 009 */ "takkon",
    /* 010 */ "jousun",
    /* 011 */ "jousun",
    /* 012 */ "uutsubo",
    /* 013 */ "uutsubo",
    /* 014 */ "uutsubo",
    /* 015 */ "uutsubo",
    /* 016 */ "guard",
    /* 017 */ "juggling",
    /* 018 */ "gaogao",
    /* 019 */ "bu_bu",
    /* 020 */ "ginpe",
    /* 021 */ "yadokk",
    /* 022 */ "yukigasen",
    /* 023 */ "yukigasen",
    /* 024 */ "yukigasen",
    /* 025 */ "yukigasen",
    /* 026 */ "hariisen",
    /* 027 */ "clam",
    /* 028 */ "kyacchaa",
    /* 029 */ "kamaki",
    /* 030 */ "guruguru",
    /* 031 */ "marun",
    /* 032 */ "muukaden",
    /* 033 */ "muukaden",
};

const u8 kEntitiesManagerEasyOmittedEnemyByZone[] = { 3, 5, 9, 17, 26, 30, 31, 255, 255 };

/* Explicit EntityPlacement.index -> Lua object id mapping (data/lua/objects/<id>.lua).
 * All 145 SP interactables, 25 MP interactables, and itemboxes dispatch unconditionally to Lua. */
typedef struct {
    const char *id;
    const char *variantKey;
    const char *variantVal;
} InteractableLuaMap;

static const InteractableLuaMap kInteractableLuaMapSP[] = {
    /* 000 */ { "toggle_player_layer", "mode", "swap" },
    /* 001 */ { "toggle_player_layer", "mode", "front" },
    /* 002 */ { "toggle_player_layer", "mode", "back" },
    /* 003 */ { "zone_warp", NULL, NULL },
    /* 004 */ { "warp", NULL, NULL },
    /* 005 */ { "spring", "direction", "spring_up" },
    /* 006 */ { "spring", "direction", "spring_down" },
    /* 007 */ { "spring", "direction", "spring_left" },
    /* 008 */ { "spring", "direction", "spring_right" },
    /* 009 */ { "spring", "direction", "spring_up_left" },
    /* 010 */ { "spring", "direction", "spring_down_left" },
    /* 011 */ { "spring", "direction", "spring_up_right" },
    /* 012 */ { "spring", "direction", "spring_down_right" },
    /* 013 */ { "spring", "direction", "spring_small_up_right" },
    /* 014 */ { "spring", "direction", "spring_small_up_left" },
    /* 015 */ { "obj_015", NULL, NULL },
    /* 016 */ { "platform", NULL, NULL },
    /* 017 */ { "platform", NULL, NULL },
    /* 018 */ { "platform", NULL, NULL },
    /* 019 */ { "platform", NULL, NULL },
    /* 020 */ { "platform", NULL, NULL },
    /* 021 */ { "platform", NULL, NULL },
    /* 022 */ { "platform", NULL, NULL },
    /* 023 */ { "platform", NULL, NULL },
    /* 024 */ { "platform", NULL, NULL },
    /* 025 */ { "platform", NULL, NULL },
    /* 026 */ { "platform", NULL, NULL },
    /* 027 */ { "platform", NULL, NULL },
    /* 028 */ { "blue_red_button", "color", "blue" },
    /* 029 */ { "spikes", "kind", "spikes_up" },
    /* 030 */ { "spikes", "kind", "spikes_down" },
    /* 031 */ { "spikes", "kind", "spikes_left" },
    /* 032 */ { "spikes", "kind", "spikes_right" },
    /* 033 */ { "spikes", "kind", "spikes_hiding_up" },
    /* 034 */ { "spikes", "kind", "spikes_hiding_down" },
    /* 035 */ { "booster", "kind", "booster_default" },
    /* 036 */ { "booster", "kind", "booster_tilt_left_small" },
    /* 037 */ { "booster", "kind", "booster_tilt_right_small" },
    /* 038 */ { "booster", "kind", "booster_tilt_left_big" },
    /* 039 */ { "booster", "kind", "booster_tilt_right_big" },
    /* 040 */ { "booster", "kind", "booster_wall" },
    /* 041 */ { "trampoline", "kind", "trampoline_a" },
    /* 042 */ { "trampoline", "kind", "trampoline_b" },
    /* 043 */ { "ramp", NULL, NULL },
    /* 044 */ { "rotating_handle", NULL, NULL },
    /* 045 */ { "lift", NULL, NULL },
    /* 046 */ { "button_spring", NULL, NULL },
    /* 047 */ { "button_spring", NULL, NULL },
    /* 048 */ { "button_spring", NULL, NULL },
    /* 049 */ { "button_spring", NULL, NULL },
    /* 050 */ { "button_spring", NULL, NULL },
    /* 051 */ { "button_spring", NULL, NULL },
    /* 052 */ { "button_spring", NULL, NULL },
    /* 053 */ { "button_spring", NULL, NULL },
    /* 054 */ { "checkpoint", NULL, NULL },
    /* 055 */ { "goal_ring", NULL, NULL },
    /* 056 */ { "bouncy_bar", NULL, NULL },
    /* 057 */ { "breakable_wall", NULL, NULL },
    /* 058 */ { "dash_ring", "kind", "dash_ring_0" },
    /* 059 */ { "dash_ring", "kind", "dash_ring_1" },
    /* 060 */ { "obj_060", NULL, NULL },
    /* 061 */ { "platform_raising_wheel", "kind", "wheel" },
    /* 062 */ { "platform_raising_wheel", "kind", "platform" },
    /* 063 */ { "seesaw", NULL, NULL },
    /* 064 */ { "deco_rock", NULL, NULL },
    /* 065 */ { "flat_spring", NULL, NULL },
    /* 066 */ { "omochao", NULL, NULL },
    /* 067 */ { "platform_enabled_by_button", "kind", "a" },
    /* 068 */ { "platform_enabled_by_button", "kind", "b" },
    /* 069 */ { "platform_crumbling", "kind", "a" },
    /* 070 */ { "platform_crumbling", "kind", "b" },
    /* 071 */ { "blue_red_button", "color", "red" },
    /* 072 */ { "grind_rail", "kind", "start" },
    /* 073 */ { "grind_rail", "kind", "end" },
    /* 074 */ { "grind_rail", "kind", "end" },
    /* 075 */ { "bonus_game_capsule", NULL, NULL },
    /* 076 */ { "grind_rail", "kind", "end" },
    /* 077 */ { "grind_rail", "kind", "segment" },
    /* 078 */ { "grind_rail", "kind", "segment" },
    /* 079 */ { "grind_rail", "kind", "switch" },
    /* 080 */ { "grind_rail", "kind", "switch" },
    /* 081 */ { "obj_081_082", "kind", "81" },
    /* 082 */ { "obj_081_082", "kind", "82" },
    /* 083 */ { "bonus_game_enemies", NULL, NULL },
    /* 084 */ { "slow_chaos_lift", NULL, NULL },
    /* 085 */ { "obj_085", NULL, NULL },
    /* 086 */ { "obj_085", NULL, NULL },
    /* 087 */ { "goal_ring", "kind", "trigger_boss_or_goal" },
    /* 088 */ { "platform_attached", NULL, NULL },
    /* 089 */ { "water_cannon", NULL, NULL },
    /* 090 */ { "obj_090", NULL, NULL },
    /* 091 */ { "accordion_spring", NULL, NULL },
    /* 092 */ { "bungee_cord", NULL, NULL },
    /* 093 */ { "waggle_coil", NULL, NULL },
    /* 094 */ { "pole", NULL, NULL },
    /* 095 */ { "waterfall_resist", NULL, NULL },
    /* 096 */ { "act_ring", NULL, NULL },
    /* 097 */ { "special_spring", NULL, NULL },
    /* 098 */ { "factory_ring", NULL, NULL },
    /* 099 */ { "bonus_ufo", NULL, NULL },
    /* 100 */ { "death_crusher", NULL, NULL },
    /* 101 */ { "platform_on_a_path", NULL, NULL },
    /* 102 */ { "platform_propelled", NULL, NULL },
    /* 103 */ { "platform_3_falling", NULL, NULL },
    /* 104 */ { "suction", NULL, NULL },
    /* 105 */ { "air_bubbles", NULL, NULL },
    /* 106 */ { "ice_spike", NULL, NULL },
    /* 107 */ { "platform_square", NULL, NULL },
    /* 108 */ { "sunset_bridge", NULL, NULL },
    /* 109 */ { "platform_spiked", NULL, NULL },
    /* 110 */ { "spring_in_a_box", NULL, NULL },
    /* 111 */ { "rocket", NULL, NULL },
    /* 112 */ { "ferris_wheel", NULL, NULL },
    /* 113 */ { "windup_block", NULL, NULL },
    /* 114 */ { "minecart", NULL, NULL },
    /* 115 */ { "panda_cart", NULL, NULL },
    /* 116 */ { "obj_116", NULL, NULL },
    /* 117 */ { "toggle_gravity", "mode", "toggle" },
    /* 118 */ { "toggle_gravity", "mode", "invert" },
    /* 119 */ { "toggle_gravity", "mode", "normal" },
    /* 120 */ { "gondola", NULL, NULL },
    /* 121 */ { "boulder", NULL, NULL },
    /* 122 */ { "ufo_platform", NULL, NULL },
    /* 123 */ { "closing_wall", NULL, NULL },
    /* 124 */ { "ice_launcher", NULL, NULL },
    /* 125 */ { "obj_125_126", "kind", "125" },
    /* 126 */ { "obj_125_126", "kind", "126" },
    /* 127 */ { "obj_127_128", "kind", "127" },
    /* 128 */ { "obj_127_128", "kind", "128" },
    /* 129 */ { "toy_balloon", NULL, NULL },
    /* 130 */ { "toy_balloon", NULL, NULL },
    /* 131 */ { "pendulum", NULL, NULL },
    /* 132 */ { "spring_platform", "kind", "spring_platform_a" },
    /* 133 */ { "spring_platform", "kind", "spring_platform_b" },
    /* 134 */ { "obj_134", NULL, NULL },
    /* 135 */ { "obj_135", NULL, NULL },
    /* 136 */ { "maze", "kind", "enter" },
    /* 137 */ { "maze", "kind", "corner" },
    /* 138 */ { "maze", "kind", "exit" },
    /* 139 */ { "platform_chaos_angel", NULL, NULL },
    /* 140 */ { "chao", "kind", "stage" },
    /* 141 */ { "special_key", NULL, NULL },
    /* 142 */ { "final_zone_ring", NULL, NULL },
    /* 143 */ { "chao", "kind", "playground" },
    /* 144 */ { "emerald_in_playground", NULL, NULL },
};

static const InteractableLuaMap kInteractableLuaMapMP[] = {
    /* 000 */ { "toggle_player_layer", "mode", "swap" },
    /* 001 */ { "toggle_player_layer", "mode", "front" },
    /* 002 */ { "toggle_player_layer", "mode", "back" },
    /* 003 */ { "obj_015", NULL, NULL },
    /* 004 */ { "spring", "direction", "spring_up" },
    /* 005 */ { "spring", "direction", "spring_left" },
    /* 006 */ { "spring", "direction", "spring_right" },
    /* 007 */ { "spring", "direction", "spring_small_up_right" },
    /* 008 */ { "platform", NULL, NULL },
    /* 009 */ { "platform", NULL, NULL },
    /* 010 */ { "platform", NULL, NULL },
    /* 011 */ { "platform", NULL, NULL },
    /* 012 */ { "ramp", NULL, NULL },
    /* 013 */ { "spikes", "kind", "spikes_up" },
    /* 014 */ { "booster", "kind", "booster_default" },
    /* 015 */ { "grind_rail", "kind", "start" },
    /* 016 */ { "grind_rail", "kind", "end" },
    /* 017 */ { "grind_rail", "kind", "end" },
    /* 018 */ { "grind_rail", "kind", "end" },
    /* 019 */ { "grind_rail", "kind", "segment" },
    /* 020 */ { "grind_rail", "kind", "segment" },
    /* 021 */ { "grind_rail", "kind", "switch" },
    /* 022 */ { "grind_rail", "kind", "switch" },
    /* 023 */ { "item_box_mp", NULL, NULL },
    /* 024 */ { "mp_chao", NULL, NULL },
};

static void SpawnInteractableEntity(const InteractableLuaMap *map, size_t mapCount, EntityPlacement *me,
                                    u16 regionX, u16 regionY, u8 entityId, bool32 isMp)
{
    u8 idx = me->index;
    if (idx < mapCount) {
        const InteractableLuaMap *entry = &map[idx];
        if (entry->id != NULL) {
            struct TaskNode *t = (entry->variantKey == NULL && !isMp && entityId == 0)
                ? ModObjects_SpawnFromMapEntity(entry->id, me, regionX, regionY, me->x)
                : ModObjects_SpawnFromMapEntityEx(entry->id, me, regionX, regionY, me->x, entityId, entry->variantKey,
                                                  entry->variantVal, isMp);
            if (t == NULL) {
                MARK_PLACEMENT_SPAWNED(me);
            }
        }
    }
}

void EntitiesManager_TaskStreamEntities(void);
void EntitiesManager_LoadInteractableBlock(u16 useRange2, SpawnScanState *es);
void EntitiesManager_LoadEnemyBlock(u16 useRange2, SpawnScanState *es);
void EntitiesManager_LoadItemBlock(u16 useRange2, SpawnScanState *es);
void EntitiesManager_LoadInteractableBlockSinglePak(u16 useRange2, SpawnScanState *es);
void EntitiesManager_SpawnRegionEntities(void);

extern const RunLengthBlob *const kEntitiesInteractablePlacementsByLevel[LEVEL_ID_COUNT];
extern const RunLengthBlob *const kEntitiesItemBoxPlacementsByLevel[LEVEL_ID_COUNT];
extern const RunLengthBlob *const kEntitiesEnemyPlacementsByLevel[LEVEL_ID_COUNT];
extern const RunLengthBlob kEntitiesManagerSinglePakLayout[];
extern const u8 gEntitiesManagerDecompBuf[];

#if 0
static void TaskDestructor_EntitiesManager(struct TaskNode *);

const RunLengthBlob *const kEntitiesInteractablePlacementsByLevel[LEVEL_ID_COUNT] = {
    (void *)&zone1_act1_interactables,
    (void *)&zone1_act2_interactables,
    (void *)&zone1_boss_interactables,
    (void *)&zone1_act2_interactables,

    (void *)&zone2_act1_interactables,
    (void *)&zone2_act2_interactables,
    (void *)&zone2_boss_interactables,
    (void *)&zone2_act2_interactables,

    (void *)&zone3_act1_interactables,
    (void *)&zone3_act2_interactables,
    (void *)&zone3_boss_interactables,
    (void *)&zone3_act2_interactables,

    (void *)&zone4_act1_interactables,
    (void *)&zone4_act2_interactables,
    (void *)&zone4_boss_interactables,
    (void *)&zone4_act2_interactables,

    (void *)&zone5_act1_interactables,
    (void *)&zone5_act2_interactables,
    (void *)&zone5_boss_interactables,
    (void *)&zone5_act2_interactables,

    (void *)&zone6_act1_interactables,
    (void *)&zone6_act2_interactables,
    (void *)&zone6_boss_interactables,
    (void *)&zone6_act2_interactables,

    (void *)&zone7_act1_interactables,
    (void *)&zone7_act2_interactables,
    (void *)&zone7_boss_interactables,
    (void *)&zone7_act2_interactables,

    (void *)&zone8_act1_interactables,
    (void *)&zone8_act2_interactables,
    (void *)&zone8_boss_interactables,
    NULL,
    NULL,
    NULL,
};

const RunLengthBlob *const kEntitiesItemBoxPlacementsByLevel[] = {
    (void *)&zone1_act1_itemboxes,
    (void *)&zone1_act2_itemboxes,
    (void *)&zone1_boss_itemboxes,
    (void *)&zone1_act2_itemboxes,

    (void *)&zone2_act1_itemboxes,
    (void *)&zone2_act2_itemboxes,
    (void *)&zone2_boss_itemboxes,
    (void *)&zone2_act2_itemboxes,

    (void *)&zone3_act1_itemboxes,
    (void *)&zone3_act2_itemboxes,
    (void *)&zone3_boss_itemboxes,
    (void *)&zone3_act2_itemboxes,

    (void *)&zone4_act1_itemboxes,
    (void *)&zone4_act2_itemboxes,
    (void *)&zone4_boss_itemboxes,
    (void *)&zone4_act2_itemboxes,

    (void *)&zone5_act1_itemboxes,
    (void *)&zone5_act2_itemboxes,
    (void *)&zone5_boss_itemboxes,
    (void *)&zone5_act2_itemboxes,

    (void *)&zone6_act1_itemboxes,
    (void *)&zone6_act2_itemboxes,
    (void *)&zone6_boss_itemboxes,
    (void *)&zone6_act2_itemboxes,

    (void *)&zone7_act1_itemboxes,
    (void *)&zone7_act2_itemboxes,
    (void *)&zone7_boss_itemboxes,
    (void *)&zone7_act2_itemboxes,

    (void *)&zone8_act1_itemboxes,
    (void *)&zone8_act2_itemboxes,
    (void *)&zone8_boss_itemboxes,
    NULL,
    NULL,
    NULL,
};
const RunLengthBlob *const kEntitiesEnemyPlacementsByLevel[] = {
    (void *)&zone1_act1_enemies,
    (void *)&zone1_act2_enemies,
    (void *)&zone1_boss_enemies,
    (void *)&zone1_act2_enemies,

    (void *)&zone2_act1_enemies,
    (void *)&zone2_act2_enemies,
    (void *)&zone2_boss_enemies,
    (void *)&zone2_act2_enemies,

    (void *)&zone3_act1_enemies,
    (void *)&zone3_act2_enemies,
    (void *)&zone3_boss_enemies,
    (void *)&zone3_act2_enemies,

    (void *)&zone4_act1_enemies,
    (void *)&zone4_act2_enemies,
    (void *)&zone4_boss_enemies,
    (void *)&zone4_act2_enemies,

    (void *)&zone5_act1_enemies,
    (void *)&zone5_act2_enemies,
    (void *)&zone5_boss_enemies,
    (void *)&zone5_act2_enemies,

    (void *)&zone6_act1_enemies,
    (void *)&zone6_act2_enemies,
    (void *)&zone6_boss_enemies,
    (void *)&zone6_act2_enemies,

    (void *)&zone7_act1_enemies,
    (void *)&zone7_act2_enemies,
    (void *)&zone7_boss_enemies,
    (void *)&zone7_act2_enemies,

    (void *)&zone8_act1_enemies,
    (void *)&zone8_act2_enemies,
    (void *)&zone8_boss_enemies,
    NULL,
    NULL,
    NULL,
};

const MapEntitySpawner kEntitiesManagerGimmickSpawners[] = {
    CreateEntity_Toggle_PlayerLayer,
    CreateEntity_Toggle_PlayerLayer,
    MovingPlatform_Create,
    CreateEntity_Spring_Normal_Up,
    CreateEntity_Spring_Normal_Down,
    CreateEntity_Spring_Normal_Right,
    CreateEntity_Spring_Normal_Left,
    CreateEntity_Spring_Big_UpLeft,
    CreateEntity_Spring_Big_UpRight,
    CreateEntity_Spring_Big_DownRight,
    CreateEntity_Spring_Big_DownLeft,
    Spring_CreateSmallUpRight,
    Spring_CreateSmallUpLeft,
    CreateEntity_PlatformThin,
    CreateEntity_Decoration,
    Ramp_Create,
    Booster_Create,
    CreateEntity_InclineRamp,
    CreateEntity_BouncySpring,
    PlatformCrumbling_Create,
    RotatingHandle_Create,
    CreateEntity_GappedLoop_Start,
    CreateEntity_GappedLoop_End,
    Spikes_CreateUp,
    Spikes_CreateDown,
    CreateEntity_Spikes_LeftRight,
    CreateEntity_Spikes_LeftRight,
    Spikes_CreateHidingUp,
    Spikes_CreateHidingDown,
    CreateEntity_Corkscrew_Start,
    CreateEntity_Corkscrew_End,
    BouncyBar_Create,
    CreateEntity_GrindRail_Start,
    CreateEntity_GrindRail_StartAir,
    CreateEntity_GrindRail_EndGround,
    CreateEntity_GrindRail_End_ForcedJump,
    CreateEntity_GrindRail_EndAlternate,
    CreateEntity_GrindRail_EndAir,
    CreateEntity_GrindRail_EndGround_Left,
    CreateEntity_GrindRail_EndAir_Left,
    CreateEntity_Corkscrew3D_Start,
    CreateEntity_Corkscrew3D_End,
    CreateEntity_StageGoal,
    Checkpoint_Create,
    CreateEntity_CeilingSlope,
    CreateEntity_Toggle_Checkpoint,
    CreateEntity_Toggle_StageGoal,
    CreateEntity_WindUpStick,
    CreateEntity_HookRail_Unused,
    CreateEntity_HookRail_Start,
    CreateEntity_HookRail_End,
    CreateEntity_Windmill,
    CreateEntity_TurnAroundBar,
    CreateEntity_Crane,
    CreateEntity_DashRing,
    CreateEntity_FloatingSpring_Up,
    CreateEntity_NoteSphere,
    CreateEntity_NoteBlock,
    CreateEntity_Chord,
    CreateEntity_Keyboard_Vertical,
    CreateEntity_Keyboard_Horizontal_PushLeft,
    CreateEntity_Keyboard_Horizontal_PushRight,
    CreateEntity_GermanFlute,
    CreateEntity_FrenchHorn_Entry,
    CreateEntity_PipeInstrument_Entry,
    CreateEntity_SlowingSnow,
    CreateEntity_FunnelSphere,
    CreateEntity_HalfPipe_End,
    CreateEntity_HalfPipe_Start,
    CreateEntity_BigSnowball,
    CreateEntity_BounceBlock,
    CreateEntity_CeilingSlope,
    CreateEntity_Pipe_Start,
    CreateEntity_Pipe_End,
    CreateEntity_LightBridge,
    CreateEntity_ArrowPlatform_Left,
    CreateEntity_ArrowPlatform_Right,
    CreateEntity_ArrowPlatform_Up,
    CreateEntity_SpikePlatform,
    CreateEntity_FallingPlatform,
    CreateEntity_LightGlobe,
    CreateEntity_Platform_Square,
    CreateEntity_Propeller,
    CreateEntity_SlidyIce,
    CreateEntity_SmallWindmill,
    CreateEntity_PropellerSpring,
    CreateEntity_Whirlwind_A,
    CreateEntity_Fan_Left,
    CreateEntity_Fan_Right,
    CreateEntity_Fan_Left_Periodic,
    CreateEntity_Fan_Right_Periodic,
    CreateEntity_Launcher_Left_GDown,
    CreateEntity_Launcher_Right_GDown,
    CreateEntity_Cannon,
    Pole_Create,
    CreateEntity_IronBall,
    CreateEntity_FlyingHandle,
    CreateEntity_SpeedingPlatform,
    CreateEntity_Toggle_Gravity__Down,
    CreateEntity_Toggle_Gravity__Up,
    CreateEntity_Toggle_Gravity__Toggle,
    CreateEntity_Launcher_Left_GUp,
    CreateEntity_Launcher_Right_GUp,
    CreateEntity_SpecialRing,
    CreateEntity_Whirlwind_B,
    CreateEntity_Interactable105,
};

const MapEntitySpawner kEntitiesManagerEnemySpawners[] = {
    CreateEntity_Mon,      CreateEntity_Kiki,     Buzzer_Create,       CreateEntity_Gohla,      CreateEntity_KuraKura,
    CreateEntity_Kubinaga, CreateEntity_PikoPiko, CreateEntity_Bell,         CreateEntity_Yado,       CreateEntity_Circus,
    CreateEntity_Koura,    CreateEntity_Madillo,  CreateEntity_Straw,        CreateEntity_Hammerhead, Spinner_Create,
    CreateEntity_Mouse,    CreateEntity_Pen,      CreateEntity_GejiGeji,     CreateEntity_Balloon,    CreateEntity_Flickey,
    CreateEntity_Kyura,    CreateEntity_Star,     CreateEntity_BulletBuzzer,
};

const u16 enemyDefeatScores[DEFEAT_SCORE_TIER_COUNT] = {
    100, 200, 400, 800, 1000,
};

const MapEntitySpawner gSpriteInits_CollectRingsInteractables[] = {
    CreateEntity_Toggle_PlayerLayer,
    CreateEntity_Toggle_PlayerLayer,
    CreateEntity_Spring_Normal_Up,
    CreateEntity_Spring_Normal_Down,
    CreateEntity_Spring_Normal_Right,
    CreateEntity_Spring_Normal_Left,
    CreateEntity_Spring_Big_UpLeft,
    CreateEntity_Spring_Big_UpRight,
    CreateEntity_Spring_Big_DownLeft,
    CreateEntity_Spring_Big_DownRight,
    Spring_CreateSmallUpLeft,
    Spring_CreateSmallUpRight,
    Ramp_Create,
    Spikes_CreateUp,
    Spikes_CreateUp,
    Spikes_CreateUp,
    Spikes_CreateUp,
    Spikes_CreateUp,
    Spikes_CreateUp,
    CreateEntity_GrindRail_Start,
    CreateEntity_GrindRail_StartAir,
    CreateEntity_GrindRail_EndGround,
    CreateEntity_GrindRail_End_ForcedJump,
    CreateEntity_GrindRail_EndAlternate,
    CreateEntity_GrindRail_EndAir,
    CreateEntity_GrindRail_EndGround_Left,
    CreateEntity_GrindRail_EndAir_Left,
    CreateEntity_MysteryItemBox,
    CreateEntity_CollectRingsLapTrigger,
};
#endif

static void TaskDestructor_EntitiesManager(struct TaskNode *t)
{
    EntitiesStreamState *em = TASK_PAYLOAD(t);
    if (em->interactableMap != NULL) {
        EwramHeap_Release(em->interactableMap);
        em->interactableMap = NULL;
    }
    if (em->itemMap != NULL) {
        EwramHeap_Release(em->itemMap);
        em->itemMap = NULL;
    }
    if (em->enemyMap != NULL) {
        EwramHeap_Release(em->enemyMap);
        em->enemyMap = NULL;
    }
    if (gStageData.entitiesTask == t) {
        gStageData.entitiesTask = NULL;
    }
}

void EntitiesManager_Spawn(void)
{
    void *decompBuf;
    struct TaskNode *t;
    EntitiesStreamState *em;
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        t = Tasks_Spawn(EntitiesManager_TaskStreamEntities, sizeof(EntitiesStreamState), 0x2000, 0, TaskDestructor_EntitiesManager);
    } else
    {
        t = Tasks_Spawn(EntitiesManager_TaskStreamEntities, sizeof(EntitiesStreamState), 0x2000, 0, NULL);
    }

    em = TASK_PAYLOAD(t);

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        s16 level = ACTIVE_LEVEL_ID;
        const RunLengthBlob *interactables = (const RunLengthBlob *)ModLevel_ResolveInteractables(level);
        const RunLengthBlob *itemboxes = (const RunLengthBlob *)ModLevel_ResolveItemboxes(level);
        const RunLengthBlob *enemies = (const RunLengthBlob *)ModLevel_ResolveEnemies(level);

        if (interactables != NULL) {
            decompBuf = EwramHeap_Acquire(interactables->byteCount);
            memcpy(decompBuf, (const u8 *)interactables + 4, interactables->byteCount);
            em->interactableMap = decompBuf;
        } else {
            em->interactableMap = NULL;
        }

        if (itemboxes != NULL) {
            decompBuf = EwramHeap_Acquire(itemboxes->byteCount);
            memcpy(decompBuf, (const u8 *)itemboxes + 4, itemboxes->byteCount);
            em->itemMap = decompBuf;
        } else {
            em->itemMap = NULL;
        }

        if (enemies != NULL) {
            decompBuf = EwramHeap_Acquire(enemies->byteCount);
            memcpy(decompBuf, (const u8 *)enemies + 4, enemies->byteCount);
            em->enemyMap = decompBuf;
        } else {
            em->enemyMap = NULL;
        }

        em->setupTask = NULL;

    } else {
        const u8 *src = (const u8 *)kEntitiesManagerSinglePakLayout;
        u32 spSize = (u32)(src[1] | (src[2] << 8) | (src[3] << 16));
        decompBuf = (void *)gEntitiesManagerDecompBuf;
        memcpy(decompBuf, src + 4, spSize);
        em->interactableMap = decompBuf;
    }

    em->lastCamX = gCameraState.x;
    em->lastCamY = gCameraState.y;
    em->prevDisplayWidth = DISPLAY_WIDTH;
    em->prevDisplayHeight = DISPLAY_HEIGHT;
    em->needsFullSpawn = 1;
    ENTITIES_MANAGER_REF = t;
}

void EntitiesManager_TaskStreamEntities(void)
{

    if (!(0x1 & gStageData.stageStatusBits)) {
        EntitiesStreamState *em = TASK_PAYLOAD(gRunningTask);
        SpawnScanState es;

        if (em->needsFullSpawn == 0) {
            if (DISPLAY_WIDTH > em->prevDisplayWidth || DISPLAY_HEIGHT > em->prevDisplayHeight) {
                EntitiesManager_SpawnRegionEntities();
                return;
            }
            if (ABS(gCameraState.x - em->lastCamX) > 248) {
                EntitiesManager_SpawnRegionEntities();
                return;
            }

            if (ABS(gCameraState.y - em->lastCamY) > 208) {
                EntitiesManager_SpawnRegionEntities();
                return;
            }

            const u32 *header = (em->interactableMap != NULL) ? (const u32 *)em->interactableMap
                              : (em->enemyMap != NULL)       ? (const u32 *)em->enemyMap
                                                            : (const u32 *)em->itemMap;
            if (header == NULL) {
                em->lastCamX = gCameraState.x;
                em->lastCamY = gCameraState.y;
                em->prevDisplayWidth = DISPLAY_WIDTH;
                em->prevDisplayHeight = DISPLAY_HEIGHT;
                return;
            }
            es.columnCount = (u16)header[1];
            es.rowCount = (u16)header[2];
            es.gimmickOffsets = (em->interactableMap != NULL) ? ((u32 *)em->interactableMap + 3) : NULL;
            es.enemyOffsets = (em->enemyMap != NULL) ? ((u32 *)em->enemyMap + 3) : NULL;
            es.itemOffsets = (em->itemMap != NULL) ? ((u32 *)em->itemMap + 3) : NULL;

            if (gCameraState.x > em->lastCamX) {
                es.spawnRangeA.boundLeft = em->lastCamX + (DISPLAY_WIDTH + 128);
                es.spawnRangeA.boundRight = gCameraState.x + (DISPLAY_WIDTH + 128);
            } else {
                es.spawnRangeA.boundLeft = gCameraState.x - 128;
                es.spawnRangeA.boundRight = em->lastCamX - 128;
            }
        }

        if (em->needsFullSpawn != 0) {
            EntitiesManager_SpawnRegionEntities();
        } else {
            es.spawnRangeA.boundTop = gCameraState.y - 128;
            es.spawnRangeA.boundBottom = gCameraState.y + (DISPLAY_HEIGHT + 128);
            if (gCameraState.y > em->lastCamY) {
                es.spawnRangeB.boundTop = em->lastCamY + (DISPLAY_HEIGHT + 128);
                es.spawnRangeB.boundBottom = gCameraState.y + (DISPLAY_HEIGHT + 128);
            } else {
                es.spawnRangeB.boundTop = gCameraState.y - 128;
                es.spawnRangeB.boundBottom = em->lastCamY - 128;
            }
            es.spawnRangeB.boundLeft = gCameraState.x - 128;
            es.spawnRangeB.boundRight = gCameraState.x + (DISPLAY_WIDTH + 128);
            if (es.spawnRangeA.boundLeft < 0) {
                es.spawnRangeA.boundLeft = 0;
            }
            if (es.spawnRangeA.boundTop < 0) {
                es.spawnRangeA.boundTop = 0;
            }
            if (es.spawnRangeA.boundRight < 0) {
                es.spawnRangeA.boundRight = 0;
            }
            if (es.spawnRangeA.boundBottom < 0) {
                es.spawnRangeA.boundBottom = 0;
            }
            if ((unsigned)es.spawnRangeA.boundLeft >= (es.columnCount << 8)) {
                es.spawnRangeA.boundLeft = (es.columnCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeA.boundTop >= (es.rowCount << 8)) {
                es.spawnRangeA.boundTop = (es.rowCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeA.boundRight >= (es.columnCount << 8)) {
                es.spawnRangeA.boundRight = (es.columnCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeA.boundBottom >= (es.rowCount << 8)) {
                es.spawnRangeA.boundBottom = (es.rowCount << 8) - 1;
            }

            if (es.spawnRangeB.boundLeft < 0) {
                es.spawnRangeB.boundLeft = 0;
            }
            if (es.spawnRangeB.boundTop < 0) {
                es.spawnRangeB.boundTop = 0;
            }
            if (es.spawnRangeB.boundRight < 0) {
                es.spawnRangeB.boundRight = 0;
            }
            if (es.spawnRangeB.boundBottom < 0) {
                es.spawnRangeB.boundBottom = 0;
            }
            if ((unsigned)es.spawnRangeB.boundLeft >= (es.columnCount << 8)) {
                es.spawnRangeB.boundLeft = (es.columnCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeB.boundTop >= (es.rowCount << 8)) {
                es.spawnRangeB.boundTop = (es.rowCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeB.boundRight >= (es.columnCount << 8)) {
                es.spawnRangeB.boundRight = (es.columnCount << 8) - 1;
            }
            if ((unsigned)es.spawnRangeB.boundBottom >= (es.rowCount << 8)) {
                es.spawnRangeB.boundBottom = (es.rowCount << 8) - 1;
            }
            if ((gCameraState.x != em->lastCamX) && (es.spawnRangeA.boundLeft != es.spawnRangeA.boundRight) && (es.spawnRangeA.boundTop != es.spawnRangeA.boundBottom)) {
                es.regionRow = (u16)I(es.spawnRangeA.boundTop);
                while ((Q(es.regionRow) < es.spawnRangeA.boundBottom) && (es.regionRow < es.rowCount)) {
                    es.regionColumn = (u16)I(es.spawnRangeA.boundLeft);
                    while ((Q(es.regionColumn) < es.spawnRangeA.boundRight) && (es.regionColumn < es.columnCount)) {
                        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                            if (es.gimmickOffsets != NULL)
                                EntitiesManager_LoadInteractableBlock(0, &es);
                            if (es.enemyOffsets != NULL)
                                EntitiesManager_LoadEnemyBlock(0, &es);
                            if (es.itemOffsets != NULL)
                                EntitiesManager_LoadItemBlock(0, &es);
                        } else if (es.gimmickOffsets != NULL) {
                            EntitiesManager_LoadInteractableBlockSinglePak(0, &es);
                        }
                        es.regionColumn++;
                    }
                    es.regionRow++;
                }
            }
            if ((gCameraState.y != em->lastCamY) && (es.spawnRangeB.boundTop != es.spawnRangeB.boundBottom) && (es.spawnRangeB.boundLeft != es.spawnRangeB.boundRight)) {
                es.regionRow = (u16)I(es.spawnRangeB.boundTop);
                while ((Q(es.regionRow) < es.spawnRangeB.boundBottom) && (es.regionRow < es.rowCount)) {
                    es.regionColumn = (u16)I(es.spawnRangeB.boundLeft);
                    while ((Q(es.regionColumn) < es.spawnRangeB.boundRight) && (es.regionColumn < es.columnCount)) {
                        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                            if (es.gimmickOffsets != NULL)
                                EntitiesManager_LoadInteractableBlock(1, &es);
                            if (es.enemyOffsets != NULL)
                                EntitiesManager_LoadEnemyBlock(1, &es);
                            if (es.itemOffsets != NULL)
                                EntitiesManager_LoadItemBlock(1, &es);
                        } else if (es.gimmickOffsets != NULL) {
                            EntitiesManager_LoadInteractableBlockSinglePak(1, &es);
                        }
                        es.regionColumn++;
                    }
                    es.regionRow++;
                }
            }
            em->lastCamX = gCameraState.x;
            em->lastCamY = gCameraState.y;
            em->prevDisplayWidth = DISPLAY_WIDTH;
            em->prevDisplayHeight = DISPLAY_HEIGHT;
        }
    }
}

void EntitiesManager_SpawnRegionEntities()
{
    SpawnScanState es;

    if (!(1 & gStageData.stageStatusBits)) {
        EntitiesStreamState *em = TASK_PAYLOAD(gRunningTask);
        const u32 *header = (em->interactableMap != NULL) ? (const u32 *)em->interactableMap
                          : (em->enemyMap != NULL)       ? (const u32 *)em->enemyMap
                                                        : (const u32 *)em->itemMap;
        if (header == NULL) {
            em->lastCamX = gCameraState.x;
            em->lastCamY = gCameraState.y;
            em->prevDisplayWidth = DISPLAY_WIDTH;
            em->prevDisplayHeight = DISPLAY_HEIGHT;
            em->needsFullSpawn = 0;
            gRunningTask->entryFn = EntitiesManager_TaskStreamEntities;
            return;
        }
        es.columnCount = (u16)header[1];
        es.rowCount = (u16)header[2];
        es.gimmickOffsets = (em->interactableMap != NULL) ? ((u32 *)em->interactableMap + 3) : NULL;
        es.enemyOffsets = (em->enemyMap != NULL) ? ((u32 *)em->enemyMap + 3) : NULL;
        es.itemOffsets = (em->itemMap != NULL) ? ((u32 *)em->itemMap + 3) : NULL;

        es.spawnRangeB.boundLeft = gCameraState.x - 128;
        es.spawnRangeB.boundRight = gCameraState.x + (DISPLAY_WIDTH + 128);
        es.spawnRangeB.boundTop = gCameraState.y - 128;
        es.spawnRangeB.boundBottom = gCameraState.y + (DISPLAY_HEIGHT + 128);
        if (es.spawnRangeB.boundLeft < 0) {
            es.spawnRangeB.boundLeft = 0;
        }
        if (es.spawnRangeB.boundTop < 0) {
            es.spawnRangeB.boundTop = 0;
        }
        if (es.spawnRangeB.boundRight < 0) {
            es.spawnRangeB.boundRight = 0;
        }
        if (es.spawnRangeB.boundBottom < 0) {
            es.spawnRangeB.boundBottom = 0;
        }

        if (es.spawnRangeB.boundLeft >= (es.columnCount << 8)) {
            es.spawnRangeB.boundLeft = (es.columnCount << 8) - 1;
        }
        if (es.spawnRangeB.boundTop >= (es.rowCount << 8)) {
            es.spawnRangeB.boundTop = (es.rowCount << 8) - 1;
        }
        if (es.spawnRangeB.boundRight >= (es.columnCount << 8)) {
            es.spawnRangeB.boundRight = (es.columnCount << 8) - 1;
        }
        if (es.spawnRangeB.boundBottom >= (es.rowCount << 8)) {
            es.spawnRangeB.boundBottom = (es.rowCount << 8) - 1;
        }

        es.regionRow = I(es.spawnRangeB.boundTop);
        while ((Q(es.regionRow) < es.spawnRangeB.boundBottom) && (es.regionRow < es.rowCount)) {
            es.regionColumn = I(es.spawnRangeB.boundLeft);
            while ((Q(es.regionColumn) < es.spawnRangeB.boundRight) && (es.regionColumn < es.columnCount)) {
                if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
                    if (es.gimmickOffsets != NULL)
                        EntitiesManager_LoadInteractableBlock(1, (void *)&es);
                    if (es.enemyOffsets != NULL)
                        EntitiesManager_LoadEnemyBlock(1, &es);
                    if (es.itemOffsets != NULL)
                        EntitiesManager_LoadItemBlock(1, &es);
                } else if (es.gimmickOffsets != NULL) {
                    EntitiesManager_LoadInteractableBlockSinglePak(1, &es);
                }
                es.regionColumn++;
            }
            es.regionRow++;
        }
        em->lastCamX = gCameraState.x;
        em->lastCamY = gCameraState.y;
        em->prevDisplayWidth = DISPLAY_WIDTH;
        em->prevDisplayHeight = DISPLAY_HEIGHT;
        em->needsFullSpawn = 0;
        gRunningTask->entryFn = EntitiesManager_TaskStreamEntities;
    }
}

void EntitiesManager_LoadInteractableBlock(u16 useRange2, SpawnScanState *es)
{
    s32 worldX, worldY;
    EntityPlacement *me;
    SpawnBounds *range;
    u32 i;

    range = &es->spawnRangeB;
    if (useRange2 == 0) {
        range = &es->spawnRangeA;
    }

    es->entityOrdinal = REGION_OFFSET_LOOKUP(es->gimmickOffsets, es->columnCount, es->regionColumn, es->regionRow);
    if (es->entityOrdinal != 0) {
        es->entryA = (EntityPlacement *)(((u8 *)es->gimmickOffsets) + (es->entityOrdinal - 8));

        for (es->entityOrdinal = 0; (s8)es->entryA->x != -1; es->entityOrdinal++) {
            if ((s8)es->entryA->x < -2) {
                es->entryA++;
                continue;
            }
            es->worldX = WORLD_FROM_REGION_TILE(es->entryA->x, es->regionColumn);
            es->worldY = WORLD_FROM_REGION_TILE(es->entryA->y, es->regionRow);
            if ((es->worldX >= range->boundLeft) && (es->worldX <= range->boundRight) && (es->worldY >= range->boundTop)
                && (es->worldY <= range->boundBottom)) {
                SpawnInteractableEntity(kInteractableLuaMapSP, ARRAY_COUNT(kInteractableLuaMapSP), es->entryA,
                                        es->regionColumn, es->regionRow, (u8)es->entityOrdinal, FALSE);
            }

            es->entryA++;
        }
    }
}

void EntitiesManager_LoadEnemyBlock(u16 useRange2, SpawnScanState *es)
{
    s32 worldX, worldY;
    EntityPlacement *me;
    SpawnBounds *range;
    u32 i;

    if (ACTIVE_PLAY_MODE == GAME_MODE_CREDITS_DEMO) {
        return;
    }

    range = &es->spawnRangeB;
    if (useRange2 == 0) {
        range = &es->spawnRangeA;
    }

    es->entityOrdinal = REGION_OFFSET_LOOKUP(es->enemyOffsets, es->columnCount, es->regionColumn, es->regionRow);
    if (es->entityOrdinal != 0) {
        es->entryB = (EntityPlacement *)(((u8 *)es->enemyOffsets) + (es->entityOrdinal - 8));

        for (es->entityOrdinal = 0; (s8)es->entryB->x != -1;) {
            if ((s8)es->entryB->x < -2) {
                es->entryB++;
                es->entityOrdinal++;
                continue;
            }
            es->worldX = WORLD_FROM_REGION_TILE(es->entryB->x, es->regionColumn);
            es->worldY = WORLD_FROM_REGION_TILE(es->entryB->y, es->regionRow);
            if ((es->worldX >= range->boundLeft) && (es->worldX <= range->boundRight) && (es->worldY >= range->boundTop)
                && (es->worldY <= range->boundBottom)) {

                // TODO: Use difficulty macros!
                if ((ACTIVE_PLAY_MODE == PLAY_MODE_SOLO || ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP)
                    && (gStageData.act == ACT_SLOT_STAGE_1 || gStageData.act == ACT_SLOT_STAGE_2 || gStageData.act == ACT_SLOT_STAGE_3)
                    && (gStageData.difficulty == DIFFICULTY_LEVEL_RELAXED) && (kEntitiesManagerEasyOmittedEnemyByZone[gStageData.zone] == es->entryB->index)) {
                    MARK_PLACEMENT_SPAWNED(es->entryB);
                    es->entryB++;
                    es->entityOrdinal++;
                    continue;
                } else {
                    u8 eidx = es->entryB->index;
                    if (eidx < ARRAY_COUNT(kEnemyLuaIds)) {
                        if (ModEnemies_Spawn(kEnemyLuaIds[eidx], es->entryB, es->regionColumn, es->regionRow,
                                             (u8)es->entityOrdinal)
                            == NULL) {
                            MARK_PLACEMENT_SPAWNED(es->entryB);
                        }
                    }
                }
            }

            es->entryB++;
            es->entityOrdinal++;
        }
    }
}

void EntitiesManager_LoadItemBlock(u16 useRange2, SpawnScanState *es)
{
    s32 worldX, worldY;
    EntityPlacement *me;
    SpawnBounds *range;
    u32 i;

    range = &es->spawnRangeB;
    if (useRange2 == 0) {
        range = &es->spawnRangeA;
    }

    es->entityOrdinal = REGION_OFFSET_LOOKUP(es->itemOffsets, es->columnCount, es->regionColumn, es->regionRow);
    if (es->entityOrdinal != 0) {
        es->entryC = (EntityPlacementIndexed *)(((u8 *)es->itemOffsets) + (es->entityOrdinal - 8));

        for (es->entityOrdinal = 0; (s8)es->entryC->x != -1; es->entityOrdinal++) {
            if ((s8)es->entryC->x < -2) {
                es->entryC++;
                continue;
            }
            es->worldX = WORLD_FROM_REGION_TILE(es->entryC->x, es->regionColumn);
            es->worldY = WORLD_FROM_REGION_TILE(es->entryC->y, es->regionRow);
            if ((es->worldX >= range->boundLeft) && (es->worldX <= range->boundRight) && (es->worldY >= range->boundTop)
                && (es->worldY <= range->boundBottom)) {
                if (ModObjects_SpawnFromItemBox("itembox", es->entryC, es->regionColumn, es->regionRow, es->entryC->x,
                                                (u8)es->entityOrdinal)
                    == NULL) {
                    MARK_PLACEMENT_SPAWNED(es->entryC);
                }
            }

            es->entryC++;
        }
    }
}

void EntitiesManager_LoadInteractableBlockSinglePak(u16 useRange2, SpawnScanState *es)
{
    s32 worldX, worldY;
    EntityPlacement *me;
    SpawnBounds *range;
    u32 i;

    range = &es->spawnRangeB;
    if (useRange2 == 0) {
        range = &es->spawnRangeA;
    }

    es->entityOrdinal = REGION_OFFSET_LOOKUP(es->gimmickOffsets, es->columnCount, es->regionColumn, es->regionRow);
    if (es->entityOrdinal != 0) {
        es->entryA = (EntityPlacement *)(((u8 *)es->gimmickOffsets) + (es->entityOrdinal - 8));

        for (es->entityOrdinal = 0; (s8)es->entryA->x != -1; es->entityOrdinal++) {
            if ((s8)es->entryA->x < -2) {
                es->entryA++;
                continue;
            }
            es->worldX = WORLD_FROM_REGION_TILE(es->entryA->x, es->regionColumn);
            es->worldY = WORLD_FROM_REGION_TILE(es->entryA->y, es->regionRow);
            if ((es->worldX >= range->boundLeft) && (es->worldX <= range->boundRight) && (es->worldY >= range->boundTop)
                && (es->worldY <= range->boundBottom)) {
                SpawnInteractableEntity(kInteractableLuaMapMP, ARRAY_COUNT(kInteractableLuaMapMP),
                                        es->entryA, es->regionColumn, es->regionRow, (u8)es->entityOrdinal, TRUE);
            }

            es->entryA++;
        }
    }
}

bool32 EntitiesManager_IsPlayerOutOfLocalPlay(PlayerActor *p)
{
    s32 unusedScratch;

    if (!(p->moveState & (MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT | MOVE_FLAG_DEAD))
        && (gStageData.stageState != STAGE_STATE_RESULTS && gStageData.stageState != STAGE_STATE_GAME_OVER && gStageData.stageState != STAGE_STATE_WARPING)
        && ((p->identityBits.inputSource == 1) || (p->identityBits.inputSource == 2) || (p->identityBits.inputSource == 4))
        && (p->stateFn != PlayerState_GoalVictoryPose)) {
        return FALSE;
    }
    return TRUE;
}

bool32 EntitiesManager_IsPlayerIntangible(PlayerActor *p)
{
    if (!(p->moveState & (MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_DEAD)) && (p->stateFn != PlayerState_GoalVictoryPose)) {
        return FALSE;
    }
    return TRUE;
}

void EntitiesManager_Teardown(void)
{
    if (gStageData.entitiesTask) {
        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            EntitiesStreamState *em = TASK_PAYLOAD(gStageData.entitiesTask);
            EwramHeap_Release(em->interactableMap);
            EwramHeap_Release(em->itemMap);
            EwramHeap_Release(em->enemyMap);
            em->interactableMap = NULL;
            em->itemMap = NULL;
            em->enemyMap = NULL;
            Tasks_Kill(gStageData.entitiesTask);
            gStageData.entitiesTask = NULL;

            //            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
        } else {
            gStageData.entitiesTask = NULL;
        }
    }
}

bool32 EntitiesManager_IsWorldOrScreenPtActive(s32 worldX, s32 worldY, s32 screenX, s32 screenY)
{
    worldX = worldX - gCameraState.x;
    worldY = worldY - gCameraState.y;

    // NOTE: worldX/worldY are screen-coordinates now!

    if (OFFSCREEN_RADII_XY_LOWBIAS(worldX, worldY, 128, 128) && OFFSCREEN_RADII_XY_LOWBIAS(screenX, screenY, 128, 128)) {
        return FALSE;
    }
    return TRUE;
}

bool32 EntitiesManager_IsWorldPosInRange(s32 worldX, s32 worldY)
{
    worldX = worldX - gCameraState.x;
    worldY = worldY - gCameraState.y;

    // NOTE: worldX/worldY are screen-coordinates now!

    if (OFFSCREEN_RADII_XY_LOWBIAS(worldX, worldY, 128, 128)) {
        return FALSE;
    }
    return TRUE;
}

bool32 EntitiesManager_IsScreenPosInWideMargin(s32 screenX, s32 screenY)
{
    if (OFFSCREEN_RADII_XY_LOWBIAS(screenX, screenY, 128, 128)) {
        return FALSE;
    }

    return TRUE;
}

u32 EntitiesManager_IsScreenPosInNarrowMargin(s32 screenX, s32 screenY)
{
    if (OFFSCREEN_RADII_XY_LOWBIAS(screenX, screenY, 32, 32)) {
        return FALSE;
    }

    return TRUE;
}
