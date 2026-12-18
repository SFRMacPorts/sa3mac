#ifndef INC_GAME_SPECIAL_STAGE_H
#define INC_GAME_SPECIAL_STAGE_H

/* NOTE: Many of these declarations and #includes will probably not have to be in this header file, once the module is matched */
#include "global.h"
#include "core.h"
#include "color.h" // ColorBits
#include "game/screen_fade.h"

typedef struct {
    /* 0x000 */ ScreenFadeState screenFader;
    /* 0x00C */ BgLayerState bgGround;
    /* 0x04C */ SpriteInstance sprMsgMiddle;
    /* 0x04C */ SpriteInstance sprMsgLeft;
    /* 0x04C */ SpriteInstance sprMsgRight;
    /* 0x0C4 */ SpriteInstance sprEmeraldCount;
    /* 0x0EC */ SpriteInstance sprMenuLeft;
    /* 0x114 */ SpriteInstance sprMenuRight;
    /* 0x114 */ SpriteInstance sprEmeraldOrbit[8];
    /* 0x27C */ u8 zone;
    /* 0x27D */ u16 character;
    /* 0x27E */ u8 gotEmerald;
    /* 0x27F */ u8 emeraldFlags;
    /* 0x280 */ u8 holdTimer;
    /* 0x281 */ u8 slideFramesLeft;
    /* 0x282 */ u8 menuChoice;
    /* 0x283 */ u8 pad283;
    /* 0x284 */ u16 orbitPhase;
} SpecialStageResultScene; /* 0x288 */

typedef struct {
    s16 pad00;
    s16 pad02;
    s16 pad04;
    s16 pad06;
    s16 pad08;
    s16 pad0A;
    s16 pad0C;
    s16 pad0E;
    s16 pad10;
    s16 pad12;
} SpecialStageSpareProjection;

typedef struct {
    s32 pad00;
    s32 pad04;
    s32 pad08;
    s16 pad0C;
    s16 pad0E;
    s16 pad10;
    s16 pad12;
} SpecialStageSpareWorldPoint;

typedef struct {
    /* 0x000 */ struct TaskNode *groundTask; // -> SpecialStageGroundLayer
    /* 0x004 */ struct TaskNode *objectsTask; // -> SpecialStageObjectLayer
    /* 0x008 */ struct TaskNode *playerTask; // -> SpecialStagePlayerState
    /* 0x00C */ struct TaskNode *cameraTask; // -> SpecialStageCameraState
    /* 0x010 */ struct TaskNode *hudTask; // -> Arg2Task10
    /* 0x014 */ SpriteInstance sprCenterBanner;
    /* 0x03C */ u8 pad3C[0x40];
    /* 0x07C */ ScreenFadeState screenFader;
    /* 0x088 */ SpriteInstance sprZoneEmerald;
    /* 0x0B0 */ PointS32 rowTable[256];
    /* 0x8B0 */ s32 qCamX;
    /* 0x8B4 */ s32 qCamDepth;
    /* 0x8B8 */ s32 reserved8B8;
    /* 0x8BC */ u16 viewAngle;
    /* 0x8BE */ s16 phaseTimer;
    /* 0x8C0 */ s16 ringCount;
    /* 0x8C2 */ s16 ringQuota;
    /* 0x8C4 */ u16 phase;
    /* 0x8C6 */ u16 character;
    /* 0x8C7 */ u8 zone;
    /* 0x8C8 */ u8 frozen;
    /* 0x8C9 */ u8 emeraldFlags;
    /* 0x8CA */ u8 reserved8CA;
    /* 0x8CB */ u8 reserved8CB;
    /* 0x8CC */ u8 reserved8CC;
    /* 0x8CD */ u8 reserved8CD;
    /* 0x8CE */ s8 ringDigitHundreds;
    /* 0x8CF */ s8 ringDigitTens;
    /* 0x8D0 */ s8 ringDigitOnes;
    /* 0x8D1 */ s8 requiredDigitHundreds;
    /* 0x8D2 */ s8 requiredDigitTens;
    /* 0x8D3 */ s8 requiredDigitOnes;
    /* 0x8D4 */ s8 goalReached;
    /* 0x8D5 */ u8 paletteSwapFlag;
    /* 0x8D6 */ u8 reserved8D6;
    /* 0x8D7 */ u8 reserved8D7;
    /* 0x8D8 */ s16 horizonCenterX;
    /* 0x8DA */ s16 horizonY;
    /* 0x8DC */ s16 groundScale;
    /* 0x8DE */ u8 perspectiveOriginRow;
    /* 0x8DF */ u8 firstRow;
    /* 0x8E0 */ u8 searchStep;
    /* 0x8E1 */ u8 searchStart;
    /* 0x8E2 */ u8 pad8E2[2];
    /* 0x8E4 */ void *savedVramCursor; /* unused: was sprite video memory */
} SpecialStageSession; /* 0x8E8 */

typedef struct {
    /* 0x000 */ SpecialStageSession *ctx;
    /* 0x004 */ SpriteInstance sprRingHundreds;
    /* 0x02C */ SpriteInstance sprRingTens;
    /* 0x054 */ SpriteInstance sprRingOnes;
    /* 0x07C */ SpriteInstance sprSlashDivider;
    /* 0x0A4 */ SpriteInstance sprQuotaHundreds;
    /* 0x0CC */ SpriteInstance sprQuotaTens;
    /* 0x0F4 */ SpriteInstance sprQuotaOnes;
    /* 0x11C */ SpriteInstance sprHudExtra;
    /* 0x144 */ SpriteInstance sprBanner;
    /* 0x16C */ SpriteInstance sprBannerAux;
    /* 0x16C */ SpriteInstance sprBannerDigits[5];
    /* 0x25C */ SpriteInstance sprResultGlyph;
    /* 0x284 */ void *savedVramCursor; /* unused: was sprite video memory */
    /* 0x288 */ s8 startBannerActive;
    /* 0x289 */ s8 paletteSaved;
    /* 0x28A */ s8 goalBannerStage;
    /* 0x28B */ s8 resultBannerStage;
    /* 0x28C */ u16 resultBannerPos;
    /* 0x28E */ u16 startBannerPos;
    /* 0x290 */ u16 goalBannerPos[3];
    /* 0x296 */ u8 pad296[0x2];
    /* 0x298 */ ColorBits palSavedHigh[3];
    /* 0x298 */ ColorBits palSavedLow[3];
} SpecialStageHudLayer; /* 0x2A4 */

typedef struct {
    /* 0x00 */ SpecialStageSession *ctx;
    /* 0x04 */ void *hblankBuffer; // EWRAM, size:0x1000
    /* 0x08 */ void *rowInverseScaleTable; // EWRAM, size:0x400
    /* 0x0C */ s32 *rowScaleTable; // EWRAM, size:0x400
    /* 0x10 */ s32 qScrollY;
    /* 0x14 */ BgLayerState bgGround;
    /* 0x14 */ u8 pad54[0x40];
    /* 0x94 */ SpriteInstance sprGroundTiles[11]; // NOTE: array size not confirmed!
} SpecialStageGroundLayer; /* 0x24C */

typedef struct {
    s32 qX;
    s32 qDepth;
    s32 qHeight;
    s32 qVelX;
    s32 qVelDepth;
    s32 qVelHeight;
    s16 qGravity;
    u8 life;
    s8 age;
} SpecialStageParticle; /* 0x1C */

typedef struct {
    /* 0x000 */ SpecialStageSession *ctx;
    /* 0x004 */ SpriteInstance sprPropA;
    /* 0x02C */ SpriteInstance sprPropB;
    /* 0x054 */ SpriteInstance sprPropC;
    /* 0x07C */ SpriteInstance sprPropD;
    /* 0x0A4 */ SpriteInstance sprPropE;
    /* 0x0CC */ SpriteInstance sprPropF;
    /* 0x0F4 */ SpriteInstance sprPropG;
    /* 0x11C */ SpriteInstance sprEmerald;
    /* 0x144 */ SpriteInstance sprRingSparkle[2];
    /* 0x194 */ SpriteInstance sprWorldPool[28];
    /* 0x5F4 */ SpecialStageParticle scatterRings[8];
    /* 0x6D4 */ SpecialStageParticle missiles[4];
    /* 0x744 */ SpecialStageParticle explosions[4];
    /* 0x7B4 */ s8 entryStates[0x126];
    /* 0x8DA */ u16 reserved8DA;
    /* 0x8DC */ s16 frameParity;
    /* 0x8DE */ s16 firstEntryIndex;
    /* 0x8E0 */ u16 scatterYShift; // TODO: type
    /* 0x8E2 */ u16 spinPhase;
    /* 0x8E4 */ u16 swayAngle;
} SpecialStageObjectLayer; /* 0x8E8 */

typedef enum {
    SPSTAGE_ANIM_FLIP_H = 1,
    SPSTAGE_ANIM_FLIP_V = 2,
} SpecialStagePlayerAnimFlags;

typedef struct {
    /* 0x00 */ AnimIndex animId;
    /* 0x02 */ u16 variant;
    /* 0x04 */ u16 tileCount;
    /* 0x06 */ u8 playbackSpeed;
    /* 0x07 */ u8 flags;
} SpecialStagePlayerAnim;

typedef struct {
    /* 0x00 */ SpecialStageSession *ctx;
    /* 0x04 */ s32 reserved4;
    /* 0x08 */ SpriteInstance sprPlayer; // TODO: Is this SpriteInstanceHb2?
    /* 0x30 */ u8 pad30[0x8];
    /* 0x38 */ SpriteAffineParams playerTransform;
    /* 0x44 */ u8 pad44[0x40];
    /* 0x84 */ void *playerTileBase; /* unused: was sprite video memory */
    /* 0x88 */ s32 qPosX;
    /* 0x8C */ s32 qPosDepth;
    /* 0x90 */ s32 qAltitude;
    /* 0x94 */ s32 qVelX;
    /* 0x98 */ s32 reserved98;
    /* 0x9C */ s32 qVelAltitude;
    /* 0xA0 */ s32 screenX;
    /* 0xA4 */ s32 screenY;
    /* 0xA8 */ s32 qBoostSpeed;
    /* 0xAC */ u16 action;
    /* 0xAE */ u16 lastAction;
    /* 0xB0 */ u16 actionTimer;
    /* 0xB2 */ u8 ringMultiplier;
    /* 0xB3 */ u8 atLateralLimit;
    /* 0xB4 */ u8 hurtTimer;
    /* 0xB5 */ u8 damagePending;
    /* 0xB6 */ u8 boostPending;
    /* 0xB7 */ u8 inputLocked;
    /* 0xB8 */ s8 boostEndTimer;
    /* 0xB9 */ s8 multiplierBadgeTimer;
    /* 0xBC */ const SpecialStagePlayerAnim *animTable;
    SpecialStagePlayerAnim tornadoAnimBuf[22];
    /* 0xC0 */ SpriteInstance sprPlayerFx;
    /* 0xE8 */ SpriteInstance sprMultiplierBadge;
} SpecialStagePlayerState; /* 0x110 */

typedef struct {
    /* 0x00 */ SpecialStageSession *ctx;
    /* 0x04 */ s32 reserved4;
    /* 0x08 */ BgLayerState bgHorizon;
    /* 0x4C */ s32 qScale;
    /* 0x4C */ s32 qLateralPos;
    /* 0x50 */ s32 reserved50;
    /* 0x54 */ s32 qBaseAltitude;
    /* 0x58 */ s32 qRoll;
    /* 0x5C */ s32 qCrashSpeed;
    /* 0x60 */ s32 qBounceOffset;
    /* 0x64 */ s32 qBounceVel;
    /* 0x68 */ u32 boostAnimPhase;
    /* 0x6C */ u16 timer;
    /* 0x6E */ u8 tickPhase;
} SpecialStageCameraState; /* 0x70 */

typedef struct {
    s16 id;
    s16 x;
    s16 depth;
    s16 height;
    s16 swayX;
    s16 swayHeight;
    s8 kind;
    u8 unkD[3];
} SpecialStageObjectEntry;

// Basically identical to SpecialStageObjectEntry, just a couple more bytes (post 0x0C)
typedef struct {
    s16 drawCode;
    s16 screenX;
    s16 screenY;
    s16 heightOffset;
    s16 centerX;
    s16 row;
    s16 affinePA;
    s16 affinePB;
    s16 affinePC;
    s16 affinePD;
} SpecialStageProjectedEntry;

typedef struct {
    /* 0x00 */ s32 qX;
    /* 0x04 */ s32 qDepth;
    /* 0x08 */ s32 qHeight;
    /* 0x0C */ s16 spriteOffsetX;
    /* 0x0E */ s16 spriteOffsetY;
    /* 0x10 */ s16 reserved10;
    /* 0x12 */ s16 heightBias;
} SpecialStageWorldPoint;

typedef void (*SpecialStageProjectFn)(s16, SpecialStageProjectedEntry *);

extern void PauseMenu_Create(void);
extern void TitleScreen_Relaunch(u8 param0);
extern void CreditsEndBg_Create(u8 param0);
extern void SpecialStage_Create(s16 param0, s16 param1, u8 param2);

extern void BgLayer_QueueSprite(SpriteInstance *s);


extern const TileLoadEntryAnimFirst16 kSpecialStageDigitTiles[11];
extern const TileLoadEntryU16AnimFirst kSpecialStageBannerTiles[];
extern const s16 kSpecialStageBannerSlideCurve[22];
extern const s16 kSpecialStageIntroRollCurve[8];
extern const s16 kSpecialStageIntroLateralCurve[8];
extern const s16 kSpecialStageIntroAltitudeCurve[8];
extern const s16 kSpecialStageIntroScaleCurve[8];
extern const s16 kSpecialStageBannerOffsets[][5];
extern const u16 kSpecialStagePauseTiles[6][3];
extern const u16 kSpecialStageBgSpriteCounts[];
extern const u16 kSpecialStageGroundTilemaps[];
extern const s16 kSpecialStageBannerY[];
extern const SpecialStagePlayerAnim sAnimList_SpStageMultiplier;
extern const TileLoadEntryAnimFirst16 kSpecialStageResultEmeraldTiles[5];
extern const TileLoadEntryAnimFirst16 kSpecialStageResultEmeraldSprites[8];
extern const s16 kSpecialStageResultOrbitXInit[12];
extern const s16 kSpecialStageResultOrbitYInit[12];

extern const SpecialStageObjectEntry *kSpecialStageObjectTables[];

#endif // INC_GAME_SPECIAL_STAGE_H
