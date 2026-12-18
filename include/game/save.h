#ifndef INC_GAME_SAVE_H
#define INC_GAME_SAVE_H

#include "global.h"

#include "game/shared/stage/player.h"
#include "game/player_controls.h"
#include "constants/zones.h"
#include "constants/characters.h"

#define PLAYER_NAME_TERMINATOR 0xFFFF

#define SAVE_SIGNATURE_VALUE 0x47544E4C

#define CHAO_ZONE_QUOTA     10
#define CHAO_FOUND_BIT(num) (1 << (num))
#define CHAO_FOUND_MASK_EMPTY     0
#define CHAO_FOUND_MASK_FULL      (CHAO_FOUND_BIT(CHAO_ZONE_QUOTA) - 1)

#define EMERALD_TOTAL              7
#define EMERALD_FOUND_BIT(num) (1 << (num))
#define EMERALD_FOUND_MASK_EMPTY     0
#define EMERALD_FOUND_MASK_FULL      (EMERALD_FOUND_BIT(EMERALD_TOTAL) - 1)

#define VS_RECORD_SLOTS     10
#define VS_RECORD_COUNT_MAX 99

#define TIME_RECORD_RANKS 5

#define DIFFICULTY_LEVEL_STANDARD 0
#define DIFFICULTY_LEVEL_RELAXED  1

#define UNLOCK_BIT_BOSS_TIME_TRIAL (1 << 1)

enum eLanguage { LANG_JA = 0, LANG_EN = 1, LANG_DE = 2, LANG_FR = 3, LANG_ES = 4, LANG_IT = 5, LANG_COUNT };

#define STAGE_CLEAR_BIT_ACT_1         0x1
#define STAGE_CLEAR_BIT_ACT_2         0x2
#define STAGE_CLEAR_BIT_ACT_3         0x4
#define STAGE_CLEAR_BIT_BOSS          0x8
#define STAGE_CLEAR_BIT_BONUS_CAPSULE 0x10
#define STAGE_CLEAR_BIT_BONUS_ENEMIES 0x20
#define ZONE_ALL_ACTS_CLEARED(zone)                                                                                                      \
    ((ACTIVE_SAVE_PTR->stageClearBits[zone] & (STAGE_CLEAR_BIT_ACT_1 | STAGE_CLEAR_BIT_ACT_2 | STAGE_CLEAR_BIT_ACT_3)) == 0x7)
#define ZONE_ACT_CLEARED(zone, act) (ACTIVE_SAVE_PTR->stageClearBits[zone] & STAGE_CLEAR_BIT_##act)
// TODO: Does using the bitmap match?
typedef struct {
    u8 stage1Cleared : 1;
    u8 stage2Cleared : 1;
    u8 stage3Cleared : 1;
    u8 bossCleared : 1;
    u8 capsuleBonusCleared : 1;
    u8 enemyBonusCleared : 1;
    u8 highBit : 1;
} ZoneClearBits;

// TODO: Does using these match?
typedef struct {
    u8 bronzeEarned : 1;
    u8 silverEarned : 1;
    u8 goldEarned : 1;
} MedalBits;

// Used in struc_30008A0
typedef struct {
    /* 0x00 */ u32 playerId;
    /* 0x04 */ u16 opponentName[PLAYER_NAME_CAPACITY];

    /* 0x10 */ bool8 inUse;

    /* 0x11 */ u8 wins;
    /* 0x12 */ u8 lossCount;
    /* 0x13 */ u8 drawCount;
} VsOpponentRecord;

// Used in struc_3000CF0
typedef struct {
    /* 0x00 */ u8 inUse;
    /* 0x01 */ u8 wins;
    /* 0x02 */ u8 drawCount;
    /* 0x03 */ u8 lossCount;
    /* 0x04 */ u32 playerId;
    /* 0x08 */ u16 opponentName[PLAYER_NAME_CAPACITY];
} VsOpponentRecordPacked;

typedef struct CourseTimeEntry {
    u8 mainCharacter; // 0x00 | Main Character
    u8 partnerCharacter; // 0x01 | Partner Character
    u16 time; // 0x02 | Time; default: 36000 (= 1/60s * 60s * 10m)
} CourseTimeEntry;
typedef struct CourseTimeTable {
    CourseTimeEntry entries[COURSE_ZONE_COUNT][4][5]; // [ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR]
} CourseTimeTable;

// TODO: There are multiple kinds of SaveProfile structs, figure out their use cases
//       Maybe struc_3000CF0 is the equivalent of struct SaveSectorImage ?

// 0x03000530
typedef struct {
    /* 0x00 */ u32 playerId;
    /* 0x04 */ u16 profileName[PLAYER_NAME_CAPACITY];
    /* 0x10 */ u8 characterUnlockMask; // 0x10 | Bitfield determining access to playable characters
    /* 0x11 */ u8 zoneUnlockCount; // 0x11 | Up to the index of this value all Zones are
                                 // accessible (1 to 9)
    /* 0x12 */ u8 resumeZone; // 0x12 | ZONE_LOOP_VAR the player continues at on startup after
                                // character select (0 to 6)
    /* 0x13 */ u8 pad13;
    /* 0x14 */ u16 chaoFoundMask[COURSE_ZONE_COUNT]; // 0x14 - 0x21 |
    /* 0x22 */ u8 keyCounts[COURSE_ZONE_COUNT]; // 0x22 - 0x28 | Each counter counts for one ZONE_LOOP_VAR
    /* 0x29 */ u8 stageClearBits[9]; // 0x29-0x31 | (struct ZoneClearBits)
    /* 0x32 */ u8 emeraldMask; // 0x32 | Stored bitwise: x7654321b
    /* 0x33 */ u8 featureUnlockBits;
    /* 0x34 */ u16 progressFlags; // Bitfield, if 0x10 is set, all characters are unlocked and all Emeralds collected, the Extra Boss gets enabled
                          // after defeating the Final Boss.
    /* 0x36 */ u8 startingLives; /* Live count? */
    /* 0x37 */ u8 medalBits[9][4]; // 0x37 | (struct MedalBits)
                                         // xxxxxGSBb Medals collected for
                                         // completion time in each [ZONE_LOOP_VAR][ACT_LOOP_VAR]
    /* 0x5B */ u8 reserved5B;
    /* 0x5C */ u8 reserved5C;
    /* 0x5D */ u8 reserved5D;
    /* 0x5E */ u16 pad5E; // Unsure about type

    /* 0x60 */ u8 vsWinTotal;
    /* 0x61 */ u8 vsLossTotal;
    /* 0x62 */ u8 vsDrawTotal;
    /* 0x63 */ u8 reserved63; // Vs???

    /* 0x64 */ VsOpponentRecord opponentRecords[10]; // 0x64 | Records in Multiplayer Matches

    /* 0x12C */ CourseTimeTable bestTimes;
    /* 0x35C */ PadBindings padBindings;

    /* 0x364 */ u8 difficulty; // 0: Normal, 1: Easy
    /* 0x365 */ bool8 disableTimeLimit;
    /* 0x366 */ u8 language;
    /* 0x367 */ u8 reserved367;
} SaveProfile;

extern SaveProfile gLoadedSaveGame;
extern SaveProfile gSaveGameShadow;

// TODO: From SA2. Find out whether the pointer exists in SA3
// extern SaveProfile *gLoadedSaveGame;

typedef struct SaveSectorHead {
    /* 0x000 */ u32 signature; // default: 0x47544E4C ("LNTG")
    /* 0x004 */ u32 sectorIndex;
} SaveSectorHead;

/*        0x03000CF0 | Check out types and sizes for accuracy */
// It seems like this is like STRUCT_3000530, but prepared to be stored in savefile.
// They might've done it for security reasons, but strangely it's not excrypted, even in
// .sav file...
typedef struct {
    SaveSectorHead head;

    // @NOTE This contains mostly the same information as struc_3000530, but
    // some values are missing or in a different order.
    /* 0x008 */ u32 playerId; // | 0x08
    /* 0x00C */ u16 profileName[PLAYER_NAME_CAPACITY];
    /* 0x018 */ u8 reserved18; // Don't know why this byte is here, but it's correct

    /* 0x019 */ u8 characterUnlockMask; // 0x19 |
    /* 0x01A */ u8 zoneUnlockCount; // 0x1A |
    /* 0x01B */ u8 resumeZone; // 0x1B | ZONE_LOOP_VAR the player continues at on startup after character
                                 // select (0 to 6)
    /* 0x01C */ u8 reserved1C;

    /* 0x01D */ u16 chaoFoundMask[7]; // | v1D - 0x2B
    /* 0x02C */ u8 keyCounts[7]; // Each counter counts for 1 ACT_LOOP_VAR | 0x2C - 0x32
    /* 0x033 */ u8 stageClearBits[9]; // | 0x33-0x3B
    /* 0x03C */ u8 emeraldMask; // Stored bitwise: x7654321b | 0x3C

    // NOTE: These are different from
    //       struct struc_3000530, why?
    /* 0x03D */ u8 featureUnlockBits;
    /* 0x03E */ u8 medalBits[9][4];
    /* 0x062 */ u16 progressFlags; // v34?: struc_3000530
    /* 0x064 */ u8 vsWinTotal; // v60?: struc_3000530
    /* 0x065 */ u8 vsDrawTotal;
    /* 0x066 */ u8 vsLossTotal;
    u8 reserved67;

    VsOpponentRecordPacked opponentRecords[10]; // 0x68

    /* 0x130 */ CourseTimeTable bestTimes; // 0x130

    /* 0x360 */ PadBindingsPacked padBindings;
    /* 0x364 */ u8 difficulty;
    /* 0x365 */ bool8 disableTimeLimit;
    /* 0x366 */ u8 language;
    /* 0x367 */ u8 reserved367; // INVESTIGATE: v367 might be unused.

    /* 0x368 */ u32 checksum;
} SaveSectorImage;

extern SaveSectorImage gSaveSectorData;

#define ACTIVE_SAVE_PTR (&gLoadedSaveGame)

#define VS_OUTCOME_WIN  0
#define VS_OUTCOME_LOSS 1
#define VS_OUTCOME_DRAW 2

// extern struct SaveProfile *gLoadedSaveGame;

void InsertMultiplayerProfile(u32 playerId, u16 *name);
void RecordOwnMultiplayerResult(s16 result);
void RecordMultiplayerResult(u32 id, u16 *name, s16 result);

void SaveInit(void);
bool16 SaveGameExists(void);
s16 NewSaveGame(void);
s16 LoadSaveGame(void);
void LoadCompletedSaveGame(void);
bool32 WriteSaveGame(void);

#endif
