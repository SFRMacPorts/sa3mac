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
#include "game/save.h" // for DIFFICULTY_EASY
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

#define NUM_ENEMY_DEFEAT_SCORES          5
#define READ_START_INDEX(p, hrc, rx, ry) (*((u32 *)((((u8 *)(p)) + (((hrc) * (ry)) * (sizeof(u32)))) + ((rx) * (sizeof(u32))))))

typedef struct Task *(*StagePreInitFunc)(void);

typedef struct Range {
    CamCoord xLow, yLow;
    CamCoord xHigh, yHigh;
} Range;

typedef struct EntitiesStruct {
    /* 0x00 */ u16 currentRegionX;
    /* 0x02 */ u16 currentRegionY;
    /* 0x04 */ u32 regionsX; // number of regions of current map on X-axis
    /* 0x08 */ u32 regionsY; // number of regions of current map on Y-axis
    /* 0x0C */ MapEntity *me;
    /* 0x10 */ MapEntity *me2;
    /* 0x14 */ MapEntity_Itembox *me3;
    /* 0x18 */ s32 entityIdInRegion;
    /* 0x1C */ s32 worldX;
    /* 0x20 */ s32 worldY;
    /* 0x24 */ Range range1;
    /* 0x34 */ Range range2;

    // NOTE: These point to an offset table in the respective entity data.
    //       The offsets point to each camera region's entities block.
    //       The table size is defined by the decompressed entity data.
    //
    // TODO: Add reference to and improve this explanation!
    /* 0x44 */ u32 *enemies;
    /* 0x48 */ u32 *interactables; // aka "gimmicks"
    /* 0x4C */ u32 *items;
} EntitiesStruct; /* 0x50 */

/* Vanilla MapEntity.index -> Lua enemy id mapping (data/lua/enemies/<id>.lua). */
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

const u8 gUnknown_080CF104[] = { 3, 5, 9, 17, 26, 30, 31, 255, 255 };

/* Explicit MapEntity.index -> Lua object id mapping (data/lua/objects/<id>.lua).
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

static void SpawnInteractableEntity(const InteractableLuaMap *map, size_t mapCount, MapEntity *me,
                                    u16 regionX, u16 regionY, u8 entityId, bool32 isMp)
{
    u8 idx = me->index;
    if (idx < mapCount) {
        const InteractableLuaMap *entry = &map[idx];
        if (entry->id != NULL) {
            struct Task *t = (entry->variantKey == NULL && !isMp && entityId == 0)
                ? ModObjects_SpawnFromMapEntity(entry->id, me, regionX, regionY, me->x)
                : ModObjects_SpawnFromMapEntityEx(entry->id, me, regionX, regionY, me->x, entityId, entry->variantKey,
                                                  entry->variantVal, isMp);
            if (t == NULL) {
                SET_MAP_ENTITY_INITIALIZED(me);
            }
        }
    }
}

void Task_EntitiesManagerInit(void);
void InitEntityBlock_Interactables(u16 param0, EntitiesStruct *es);
void InitEntityBlock_Enemies(u16 param0, EntitiesStruct *es);
void InitEntityBlock_Items(u16 param0, EntitiesStruct *es);
void InitEntityBlock_InteractablesSinglePakMP(u16 param0, EntitiesStruct *es);
void SpawnMapEntities(void);

extern const RLCompressed *const gSpritePosData_interactables[NUM_LEVEL_IDS];
extern const RLCompressed *const gSpritePosData_itemboxes[NUM_LEVEL_IDS];
extern const RLCompressed *const gSpritePosData_enemies[NUM_LEVEL_IDS];
extern const RLCompressed gUnk_singlepak_rl_data[];
extern const u8 gUnknown_0203F000[];

#if 0
static void TaskDestructor_EntitiesManager(struct Task *);

const RLCompressed *const gSpritePosData_interactables[NUM_LEVEL_IDS] = {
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

const RLCompressed *const gSpritePosData_itemboxes[] = {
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
const RLCompressed *const gSpritePosData_enemies[] = {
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

const MapEntityInit gSpriteInits_Interactables[] = {
    CreateEntity_Toggle_PlayerLayer,
    CreateEntity_Toggle_PlayerLayer,
    CreateEntity_Platform,
    CreateEntity_Spring_Normal_Up,
    CreateEntity_Spring_Normal_Down,
    CreateEntity_Spring_Normal_Right,
    CreateEntity_Spring_Normal_Left,
    CreateEntity_Spring_Big_UpLeft,
    CreateEntity_Spring_Big_UpRight,
    CreateEntity_Spring_Big_DownRight,
    CreateEntity_Spring_Big_DownLeft,
    CreateEntity_Spring_Small_UpRight,
    CreateEntity_Spring_Small_UpLeft,
    CreateEntity_PlatformThin,
    CreateEntity_Decoration,
    CreateEntity_Ramp,
    CreateEntity_Booster,
    CreateEntity_InclineRamp,
    CreateEntity_BouncySpring,
    CreateEntity_PlatformCrumbling,
    CreateEntity_RotatingHandle,
    CreateEntity_GappedLoop_Start,
    CreateEntity_GappedLoop_End,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Down,
    CreateEntity_Spikes_LeftRight,
    CreateEntity_Spikes_LeftRight,
    CreateEntity_Spikes_HidingUp,
    CreateEntity_Spikes_HidingDown,
    CreateEntity_Corkscrew_Start,
    CreateEntity_Corkscrew_End,
    CreateEntity_BouncyBar,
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
    CreateEntity_Checkpoint,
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
    CreateEntity_Pole,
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

const MapEntityInit gSpriteInits_Enemies[] = {
    CreateEntity_Mon,      CreateEntity_Kiki,     CreateEntity_Buzzer,       CreateEntity_Gohla,      CreateEntity_KuraKura,
    CreateEntity_Kubinaga, CreateEntity_PikoPiko, CreateEntity_Bell,         CreateEntity_Yado,       CreateEntity_Circus,
    CreateEntity_Koura,    CreateEntity_Madillo,  CreateEntity_Straw,        CreateEntity_Hammerhead, CreateEntity_Spinner,
    CreateEntity_Mouse,    CreateEntity_Pen,      CreateEntity_GejiGeji,     CreateEntity_Balloon,    CreateEntity_Flickey,
    CreateEntity_Kyura,    CreateEntity_Star,     CreateEntity_BulletBuzzer,
};

const u16 enemyDefeatScores[NUM_ENEMY_DEFEAT_SCORES] = {
    100, 200, 400, 800, 1000,
};

const MapEntityInit gSpriteInits_CollectRingsInteractables[] = {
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
    CreateEntity_Spring_Small_UpLeft,
    CreateEntity_Spring_Small_UpRight,
    CreateEntity_Ramp,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Up,
    CreateEntity_Spikes_Up,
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

static void TaskDestructor_EntitiesManager(struct Task *t)
{
    EntitiesManager *em = TASK_DATA(t);
    if (em->interactables != NULL) {
        EwramFree(em->interactables);
        em->interactables = NULL;
    }
    if (em->items != NULL) {
        EwramFree(em->items);
        em->items = NULL;
    }
    if (em->enemies != NULL) {
        EwramFree(em->enemies);
        em->enemies = NULL;
    }
    if (gStageData.taskEntitiesManager == t) {
        gStageData.taskEntitiesManager = NULL;
    }
}

void CreateStageEntitiesManager(void)
{
    void *decompBuf;
    struct Task *t;
    EntitiesManager *em;
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        t = TaskCreate(Task_EntitiesManagerInit, sizeof(EntitiesManager), 0x2000, 0, TaskDestructor_EntitiesManager);
    } else
    {
        t = TaskCreate(Task_EntitiesManagerInit, sizeof(EntitiesManager), 0x2000, 0, NULL);
    }

    em = TASK_DATA(t);

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        s16 level = CURRENT_LEVEL;
        const RLCompressed *interactables = (const RLCompressed *)ModLevel_ResolveInteractables(level);
        const RLCompressed *itemboxes = (const RLCompressed *)ModLevel_ResolveItemboxes(level);
        const RLCompressed *enemies = (const RLCompressed *)ModLevel_ResolveEnemies(level);

        if (interactables != NULL) {
            decompBuf = EwramMalloc(interactables->size);
            memcpy(decompBuf, (const u8 *)interactables + 4, interactables->size);
            em->interactables = decompBuf;
        } else {
            em->interactables = NULL;
        }

        if (itemboxes != NULL) {
            decompBuf = EwramMalloc(itemboxes->size);
            memcpy(decompBuf, (const u8 *)itemboxes + 4, itemboxes->size);
            em->items = decompBuf;
        } else {
            em->items = NULL;
        }

        if (enemies != NULL) {
            decompBuf = EwramMalloc(enemies->size);
            memcpy(decompBuf, (const u8 *)enemies + 4, enemies->size);
            em->enemies = decompBuf;
        } else {
            em->enemies = NULL;
        }

        em->preInit = NULL;

    } else {
        const u8 *src = (const u8 *)gUnk_singlepak_rl_data;
        u32 spSize = (u32)(src[1] | (src[2] << 8) | (src[3] << 16));
        decompBuf = (void *)gUnknown_0203F000;
        memcpy(decompBuf, src + 4, spSize);
        em->interactables = decompBuf;
    }

    em->prevCamX = gCamera.x;
    em->prevCamY = gCamera.y;
    em->prevDisplayWidth = DISPLAY_WIDTH;
    em->prevDisplayHeight = DISPLAY_HEIGHT;
    em->SA2_LABEL(unk14) = 1;
    ENT_MGR_TASK = t;
}

void Task_EntitiesManagerInit(void)
{

    if (!(0x1 & gStageData.stageFlags)) {
        EntitiesManager *em = TASK_DATA(gCurTask);
        EntitiesStruct es;

        if (em->SA2_LABEL(unk14) == 0) {
            if (DISPLAY_WIDTH > em->prevDisplayWidth || DISPLAY_HEIGHT > em->prevDisplayHeight) {
                SpawnMapEntities();
                return;
            }
            if (ABS(gCamera.x - em->prevCamX) > 248) {
                SpawnMapEntities();
                return;
            }

            if (ABS(gCamera.y - em->prevCamY) > 208) {
                SpawnMapEntities();
                return;
            }

            const u32 *header = (em->interactables != NULL) ? (const u32 *)em->interactables
                              : (em->enemies != NULL)       ? (const u32 *)em->enemies
                                                            : (const u32 *)em->items;
            if (header == NULL) {
                em->prevCamX = gCamera.x;
                em->prevCamY = gCamera.y;
                em->prevDisplayWidth = DISPLAY_WIDTH;
                em->prevDisplayHeight = DISPLAY_HEIGHT;
                return;
            }
            es.regionsX = (u16)header[1];
            es.regionsY = (u16)header[2];
            es.interactables = (em->interactables != NULL) ? ((u32 *)em->interactables + 3) : NULL;
            es.enemies = (em->enemies != NULL) ? ((u32 *)em->enemies + 3) : NULL;
            es.items = (em->items != NULL) ? ((u32 *)em->items + 3) : NULL;

            if (gCamera.x > em->prevCamX) {
                es.range1.xLow = em->prevCamX + (DISPLAY_WIDTH + 128);
                es.range1.xHigh = gCamera.x + (DISPLAY_WIDTH + 128);
            } else {
                es.range1.xLow = gCamera.x - 128;
                es.range1.xHigh = em->prevCamX - 128;
            }
        }

        if (em->SA2_LABEL(unk14) != 0) {
            SpawnMapEntities();
        } else {
            es.range1.yLow = gCamera.y - 128;
            es.range1.yHigh = gCamera.y + (DISPLAY_HEIGHT + 128);
            if (gCamera.y > em->prevCamY) {
                es.range2.yLow = em->prevCamY + (DISPLAY_HEIGHT + 128);
                es.range2.yHigh = gCamera.y + (DISPLAY_HEIGHT + 128);
            } else {
                es.range2.yLow = gCamera.y - 128;
                es.range2.yHigh = em->prevCamY - 128;
            }
            es.range2.xLow = gCamera.x - 128;
            es.range2.xHigh = gCamera.x + (DISPLAY_WIDTH + 128);
            if (es.range1.xLow < 0) {
                es.range1.xLow = 0;
            }
            if (es.range1.yLow < 0) {
                es.range1.yLow = 0;
            }
            if (es.range1.xHigh < 0) {
                es.range1.xHigh = 0;
            }
            if (es.range1.yHigh < 0) {
                es.range1.yHigh = 0;
            }
            if ((unsigned)es.range1.xLow >= (es.regionsX << 8)) {
                es.range1.xLow = (es.regionsX << 8) - 1;
            }
            if ((unsigned)es.range1.yLow >= (es.regionsY << 8)) {
                es.range1.yLow = (es.regionsY << 8) - 1;
            }
            if ((unsigned)es.range1.xHigh >= (es.regionsX << 8)) {
                es.range1.xHigh = (es.regionsX << 8) - 1;
            }
            if ((unsigned)es.range1.yHigh >= (es.regionsY << 8)) {
                es.range1.yHigh = (es.regionsY << 8) - 1;
            }

            if (es.range2.xLow < 0) {
                es.range2.xLow = 0;
            }
            if (es.range2.yLow < 0) {
                es.range2.yLow = 0;
            }
            if (es.range2.xHigh < 0) {
                es.range2.xHigh = 0;
            }
            if (es.range2.yHigh < 0) {
                es.range2.yHigh = 0;
            }
            if ((unsigned)es.range2.xLow >= (es.regionsX << 8)) {
                es.range2.xLow = (es.regionsX << 8) - 1;
            }
            if ((unsigned)es.range2.yLow >= (es.regionsY << 8)) {
                es.range2.yLow = (es.regionsY << 8) - 1;
            }
            if ((unsigned)es.range2.xHigh >= (es.regionsX << 8)) {
                es.range2.xHigh = (es.regionsX << 8) - 1;
            }
            if ((unsigned)es.range2.yHigh >= (es.regionsY << 8)) {
                es.range2.yHigh = (es.regionsY << 8) - 1;
            }
            if ((gCamera.x != em->prevCamX) && (es.range1.xLow != es.range1.xHigh) && (es.range1.yLow != es.range1.yHigh)) {
                es.currentRegionY = (u16)I(es.range1.yLow);
                while ((Q(es.currentRegionY) < es.range1.yHigh) && (es.currentRegionY < es.regionsY)) {
                    es.currentRegionX = (u16)I(es.range1.xLow);
                    while ((Q(es.currentRegionX) < es.range1.xHigh) && (es.currentRegionX < es.regionsX)) {
                        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                            if (es.interactables != NULL)
                                InitEntityBlock_Interactables(0, &es);
                            if (es.enemies != NULL)
                                InitEntityBlock_Enemies(0, &es);
                            if (es.items != NULL)
                                InitEntityBlock_Items(0, &es);
                        } else if (es.interactables != NULL) {
                            InitEntityBlock_InteractablesSinglePakMP(0, &es);
                        }
                        es.currentRegionX++;
                    }
                    es.currentRegionY++;
                }
            }
            if ((gCamera.y != em->prevCamY) && (es.range2.yLow != es.range2.yHigh) && (es.range2.xLow != es.range2.xHigh)) {
                es.currentRegionY = (u16)I(es.range2.yLow);
                while ((Q(es.currentRegionY) < es.range2.yHigh) && (es.currentRegionY < es.regionsY)) {
                    es.currentRegionX = (u16)I(es.range2.xLow);
                    while ((Q(es.currentRegionX) < es.range2.xHigh) && (es.currentRegionX < es.regionsX)) {
                        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                            if (es.interactables != NULL)
                                InitEntityBlock_Interactables(1, &es);
                            if (es.enemies != NULL)
                                InitEntityBlock_Enemies(1, &es);
                            if (es.items != NULL)
                                InitEntityBlock_Items(1, &es);
                        } else if (es.interactables != NULL) {
                            InitEntityBlock_InteractablesSinglePakMP(1, &es);
                        }
                        es.currentRegionX++;
                    }
                    es.currentRegionY++;
                }
            }
            em->prevCamX = gCamera.x;
            em->prevCamY = gCamera.y;
            em->prevDisplayWidth = DISPLAY_WIDTH;
            em->prevDisplayHeight = DISPLAY_HEIGHT;
        }
    }
}

void SpawnMapEntities()
{
    EntitiesStruct es;

    if (!(1 & gStageData.stageFlags)) {
        EntitiesManager *em = TASK_DATA(gCurTask);
        const u32 *header = (em->interactables != NULL) ? (const u32 *)em->interactables
                          : (em->enemies != NULL)       ? (const u32 *)em->enemies
                                                        : (const u32 *)em->items;
        if (header == NULL) {
            em->prevCamX = gCamera.x;
            em->prevCamY = gCamera.y;
            em->prevDisplayWidth = DISPLAY_WIDTH;
            em->prevDisplayHeight = DISPLAY_HEIGHT;
            em->SA2_LABEL(unk14) = 0;
            gCurTask->main = Task_EntitiesManagerInit;
            return;
        }
        es.regionsX = (u16)header[1];
        es.regionsY = (u16)header[2];
        es.interactables = (em->interactables != NULL) ? ((u32 *)em->interactables + 3) : NULL;
        es.enemies = (em->enemies != NULL) ? ((u32 *)em->enemies + 3) : NULL;
        es.items = (em->items != NULL) ? ((u32 *)em->items + 3) : NULL;

        es.range2.xLow = gCamera.x - 128;
        es.range2.xHigh = gCamera.x + (DISPLAY_WIDTH + 128);
        es.range2.yLow = gCamera.y - 128;
        es.range2.yHigh = gCamera.y + (DISPLAY_HEIGHT + 128);
        if (es.range2.xLow < 0) {
            es.range2.xLow = 0;
        }
        if (es.range2.yLow < 0) {
            es.range2.yLow = 0;
        }
        if (es.range2.xHigh < 0) {
            es.range2.xHigh = 0;
        }
        if (es.range2.yHigh < 0) {
            es.range2.yHigh = 0;
        }

        if (es.range2.xLow >= (es.regionsX << 8)) {
            es.range2.xLow = (es.regionsX << 8) - 1;
        }
        if (es.range2.yLow >= (es.regionsY << 8)) {
            es.range2.yLow = (es.regionsY << 8) - 1;
        }
        if (es.range2.xHigh >= (es.regionsX << 8)) {
            es.range2.xHigh = (es.regionsX << 8) - 1;
        }
        if (es.range2.yHigh >= (es.regionsY << 8)) {
            es.range2.yHigh = (es.regionsY << 8) - 1;
        }

        es.currentRegionY = I(es.range2.yLow);
        while ((Q(es.currentRegionY) < es.range2.yHigh) && (es.currentRegionY < es.regionsY)) {
            es.currentRegionX = I(es.range2.xLow);
            while ((Q(es.currentRegionX) < es.range2.xHigh) && (es.currentRegionX < es.regionsX)) {
                if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                    if (es.interactables != NULL)
                        InitEntityBlock_Interactables(1, (void *)&es);
                    if (es.enemies != NULL)
                        InitEntityBlock_Enemies(1, &es);
                    if (es.items != NULL)
                        InitEntityBlock_Items(1, &es);
                } else if (es.interactables != NULL) {
                    InitEntityBlock_InteractablesSinglePakMP(1, &es);
                }
                es.currentRegionX++;
            }
            es.currentRegionY++;
        }
        em->prevCamX = gCamera.x;
        em->prevCamY = gCamera.y;
        em->prevDisplayWidth = DISPLAY_WIDTH;
        em->prevDisplayHeight = DISPLAY_HEIGHT;
        em->SA2_LABEL(unk14) = 0;
        gCurTask->main = Task_EntitiesManagerInit;
    }
}

void InitEntityBlock_Interactables(u16 param0, EntitiesStruct *es)
{
    s32 worldX, worldY;
    MapEntity *me;
    Range *range;
    u32 i;

    range = &es->range2;
    if (param0 == 0) {
        range = &es->range1;
    }

    es->entityIdInRegion = READ_START_INDEX(es->interactables, es->regionsX, es->currentRegionX, es->currentRegionY);
    if (es->entityIdInRegion != 0) {
        es->me = (MapEntity *)(((u8 *)es->interactables) + (es->entityIdInRegion - 8));

        for (es->entityIdInRegion = 0; (s8)es->me->x != -1; es->entityIdInRegion++) {
            if ((s8)es->me->x < -2) {
                es->me++;
                continue;
            }
            es->worldX = TO_WORLD_POS(es->me->x, es->currentRegionX);
            es->worldY = TO_WORLD_POS(es->me->y, es->currentRegionY);
            if ((es->worldX >= range->xLow) && (es->worldX <= range->xHigh) && (es->worldY >= range->yLow)
                && (es->worldY <= range->yHigh)) {
                SpawnInteractableEntity(kInteractableLuaMapSP, ARRAY_COUNT(kInteractableLuaMapSP), es->me,
                                        es->currentRegionX, es->currentRegionY, (u8)es->entityIdInRegion, FALSE);
            }

            es->me++;
        }
    }
}

void InitEntityBlock_Enemies(u16 param0, EntitiesStruct *es)
{
    s32 worldX, worldY;
    MapEntity *me;
    Range *range;
    u32 i;

    if (CURRENT_GAME_MODE == GAME_MODE_CREDITS_DEMO) {
        return;
    }

    range = &es->range2;
    if (param0 == 0) {
        range = &es->range1;
    }

    es->entityIdInRegion = READ_START_INDEX(es->enemies, es->regionsX, es->currentRegionX, es->currentRegionY);
    if (es->entityIdInRegion != 0) {
        es->me2 = (MapEntity *)(((u8 *)es->enemies) + (es->entityIdInRegion - 8));

        for (es->entityIdInRegion = 0; (s8)es->me2->x != -1;) {
            if ((s8)es->me2->x < -2) {
                es->me2++;
                es->entityIdInRegion++;
                continue;
            }
            es->worldX = TO_WORLD_POS(es->me2->x, es->currentRegionX);
            es->worldY = TO_WORLD_POS(es->me2->y, es->currentRegionY);
            if ((es->worldX >= range->xLow) && (es->worldX <= range->xHigh) && (es->worldY >= range->yLow)
                && (es->worldY <= range->yHigh)) {

                // TODO: Use difficulty macros!
                if ((CURRENT_GAME_MODE == GAME_MODE_SINGLE_PLAYER || CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP)
                    && (gStageData.act == ACT_1 || gStageData.act == ACT_2 || gStageData.act == ACT_3)
                    && (gStageData.difficulty == DIFFICULTY_EASY) && (gUnknown_080CF104[gStageData.zone] == es->me2->index)) {
                    SET_MAP_ENTITY_INITIALIZED(es->me2);
                    es->me2++;
                    es->entityIdInRegion++;
                    continue;
                } else {
                    u8 eidx = es->me2->index;
                    if (eidx < ARRAY_COUNT(kEnemyLuaIds)) {
                        if (ModEnemies_Spawn(kEnemyLuaIds[eidx], es->me2, es->currentRegionX, es->currentRegionY,
                                             (u8)es->entityIdInRegion)
                            == NULL) {
                            SET_MAP_ENTITY_INITIALIZED(es->me2);
                        }
                    }
                }
            }

            es->me2++;
            es->entityIdInRegion++;
        }
    }
}

void InitEntityBlock_Items(u16 param0, EntitiesStruct *es)
{
    s32 worldX, worldY;
    MapEntity *me;
    Range *range;
    u32 i;

    range = &es->range2;
    if (param0 == 0) {
        range = &es->range1;
    }

    es->entityIdInRegion = READ_START_INDEX(es->items, es->regionsX, es->currentRegionX, es->currentRegionY);
    if (es->entityIdInRegion != 0) {
        es->me3 = (MapEntity_Itembox *)(((u8 *)es->items) + (es->entityIdInRegion - 8));

        for (es->entityIdInRegion = 0; (s8)es->me3->x != -1; es->entityIdInRegion++) {
            if ((s8)es->me3->x < -2) {
                es->me3++;
                continue;
            }
            es->worldX = TO_WORLD_POS(es->me3->x, es->currentRegionX);
            es->worldY = TO_WORLD_POS(es->me3->y, es->currentRegionY);
            if ((es->worldX >= range->xLow) && (es->worldX <= range->xHigh) && (es->worldY >= range->yLow)
                && (es->worldY <= range->yHigh)) {
                if (ModObjects_SpawnFromItemBox("itembox", es->me3, es->currentRegionX, es->currentRegionY, es->me3->x,
                                                (u8)es->entityIdInRegion)
                    == NULL) {
                    SET_MAP_ENTITY_INITIALIZED(es->me3);
                }
            }

            es->me3++;
        }
    }
}

void InitEntityBlock_InteractablesSinglePakMP(u16 param0, EntitiesStruct *es)
{
    s32 worldX, worldY;
    MapEntity *me;
    Range *range;
    u32 i;

    range = &es->range2;
    if (param0 == 0) {
        range = &es->range1;
    }

    es->entityIdInRegion = READ_START_INDEX(es->interactables, es->regionsX, es->currentRegionX, es->currentRegionY);
    if (es->entityIdInRegion != 0) {
        es->me = (MapEntity *)(((u8 *)es->interactables) + (es->entityIdInRegion - 8));

        for (es->entityIdInRegion = 0; (s8)es->me->x != -1; es->entityIdInRegion++) {
            if ((s8)es->me->x < -2) {
                es->me++;
                continue;
            }
            es->worldX = TO_WORLD_POS(es->me->x, es->currentRegionX);
            es->worldY = TO_WORLD_POS(es->me->y, es->currentRegionY);
            if ((es->worldX >= range->xLow) && (es->worldX <= range->xHigh) && (es->worldY >= range->yLow)
                && (es->worldY <= range->yHigh)) {
                SpawnInteractableEntity(kInteractableLuaMapMP, ARRAY_COUNT(kInteractableLuaMapMP),
                                        es->me, es->currentRegionX, es->currentRegionY, (u8)es->entityIdInRegion, TRUE);
            }

            es->me++;
        }
    }
}

bool32 sub_802C080(Player *p)
{
    s32 temp_r1;

    if (!(p->moveState & (MOVESTATE_10000000 | MOVESTATE_1000000 | MOVESTATE_200 | MOVESTATE_DEAD))
        && (gStageData.unk4 != 6 && gStageData.unk4 != 7 && gStageData.unk4 != 8)
        && ((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 4))
        && (p->callback != Player_800D944)) {
        return FALSE;
    }
    return TRUE;
}

bool32 sub_802C0D4(Player *p)
{
    if (!(p->moveState & (MOVESTATE_10000000 | MOVESTATE_1000000 | MOVESTATE_DEAD)) && (p->callback != Player_800D944)) {
        return FALSE;
    }
    return TRUE;
}

void DestroyStageEntitiesManager(void)
{
    if (gStageData.taskEntitiesManager) {
        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            EntitiesManager *em = TASK_DATA(gStageData.taskEntitiesManager);
            EwramFree(em->interactables);
            EwramFree(em->items);
            EwramFree(em->enemies);
            em->interactables = NULL;
            em->items = NULL;
            em->enemies = NULL;
            TaskDestroy(gStageData.taskEntitiesManager);
            gStageData.taskEntitiesManager = NULL;

            //            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
        } else {
            gStageData.taskEntitiesManager = NULL;
        }
    }
}

bool32 sub_802C140(s32 worldX, s32 worldY, s32 screenX, s32 screenY)
{
    worldX = worldX - gCamera.x;
    worldY = worldY - gCamera.y;

    // NOTE: worldX/worldY are screen-coordinates now!

    if (IS_OUT_OF_RANGE_3(worldX, worldY, 128, 128) && IS_OUT_OF_RANGE_3(screenX, screenY, 128, 128)) {
        return FALSE;
    }
    return TRUE;
}

bool32 IsWorldPtActive(s32 worldX, s32 worldY)
{
    worldX = worldX - gCamera.x;
    worldY = worldY - gCamera.y;

    // NOTE: worldX/worldY are screen-coordinates now!

    if (IS_OUT_OF_RANGE_3(worldX, worldY, 128, 128)) {
        return FALSE;
    }
    return TRUE;
}

bool32 IsScreenPtActive128px(s32 screenX, s32 screenY)
{
    if (IS_OUT_OF_RANGE_3(screenX, screenY, 128, 128)) {
        return FALSE;
    }

    return TRUE;
}

u32 IsScreenPtActive32px(s32 screenX, s32 screenY)
{
    if (IS_OUT_OF_RANGE_3(screenX, screenY, 32, 32)) {
        return FALSE;
    }

    return TRUE;
}
