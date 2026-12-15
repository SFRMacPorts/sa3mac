#ifndef GUARD_CORE_H
#define GUARD_CORE_H

#if !GEN_CTX
#include <string.h> // memcpy
#endif

#include "global.h"
#include "color.h"
#include "sprite.h"
#include "task.h"
#include "tilemap.h"
#include "multi_sio.h" // for MULTI_SIO_BLOCK_SIZE
#include "input_recorder.h"
#include "data/sprite_data.h"
#include "animation_commands.h"
#include "constants/zones.h" // NUM_COURSE_ZONES

struct MultiSioData_0_0 {
    // id
    u16 unk0;
    // value
    u8 unk2;

    u8 unk3;
    u32 unk4;
    u16 unk8[3];
    u8 unkE;
    u8 unkF;
    u32 unk10;
};

struct MultiSioData_0_1 {
    // id
    u16 unk0;
    // value
    u8 unk2;

    u8 unk3;

    u16 unk4;
    u16 unk6;

    u16 unk8[3];
    u8 unkE;
    u8 unkF;
    u32 unk10;
};
struct MultiSioData_0_2 {
    // id
    u8 unk0;
    u8 filler1;
    // value
    u8 unk2;

    u8 unk3;

    u16 unk4;
    u16 unk6;

    u16 unk8[3];
    u8 unkE;
    u8 unkF;
    u32 unk10;
};

struct MultiSioData_0_3 {
    // id
    u16 unk0;
    // value
    u8 unk2;

    u8 unk3;

    u16 unk4;
    u16 unk6;

    u32 unk8;
    u16 unkC;
    u8 unkE;
    u8 unkF;
    u32 unk10;
};

struct MultiSioData_0_4 {
    // id
    u16 unk0;
    // value
    s16 x;
    s16 y;
    u16 unk6;
    u16 unk8;
    u8 unkA;
    u8 unkB;
    u8 unkC;
    u8 unkD;

    // TODO: all values from unkE onwards appear to be 'RoomEvent' types?
    // This seems to apply to all 'MultiSioData_X_X' types?
    u8 unkE;
    u8 numRings;
    u8 unk10;
    u8 unk11;
    u8 unk12;
    u8 unk13;
};

struct MultiSioData_0_5 {
    // id
    u16 unk0;
    // value
    s16 x;
    s16 y;

    u8 filler3[0x9];
    u8 sioId;
    u8 unk10;
    u8 unk11;
    u8 unk12;
    u8 unk13;
};

struct MultiSioData_3_0 {
    u8 filler0[0x4];
    u8 unk4;
    u8 filler5[0xA];
    u8 unkF[4];
    u8 unk13;
};

struct MultiSioData_Unknown {
    u16 unk0;
    s16 x;
    s16 y;
    u8 filler3[0x9];
    u8 sioId;
    u8 unk10;
    u8 unk11;
    u8 unk12;
    u8 unk13;
    s16 levelTimer;
};

struct MultiSioData_Stuff_X {
    u16 unk0;
    u8 unk2;
    u8 unlockedCharacters;
    u8 unlockedZones;
    u8 saveGameUnk36;
    u8 unlockedStages[NUM_COURSE_ZONES];
    u8 unkD;
    u8 difficulty;
    u8 disableTimeLimit;
    u8 collectedEmeralds;
    u8 saveGameUnk34;
};

// NOTE: VERY TEMP!!!
struct MultiSioData_Stuff_X2 {
    u16 unk0;
    u8 unk2;
    u8 unlockedCharacters;
    u8 unlockedZones;
    u8 unk5[7];
    u8 unkD;
    u8 difficulty;
    u8 disableTimeLimit;
    u8 collectedEmeralds;
    u8 saveGameUnk34;
};

union MultiSioData {
    struct MultiSioData_0_0 pat0;
    struct MultiSioData_0_1 pat1;
    struct MultiSioData_0_2 pat2;
    struct MultiSioData_0_3 pat3;
    struct MultiSioData_0_4 pat4;
    struct MultiSioData_0_5 pat5;
    struct MultiSioData_3_0 pat3_0;
    struct MultiSioData_Unknown patU;
    struct MultiSioData_Stuff_X patStuffX;
    struct MultiSioData_Stuff_X2 patStuffX2;

    u8 raw[MULTI_SIO_BLOCK_SIZE];
}; /* TODO: size = MULTI_SIO_BLOCK_SIZE */

// TODO: Have we defined this somewhere else already?
#define MAP_LAYER_COUNT 2

typedef u32 collPxDim_t;

// Thanks @MainMemory_ for figuring out how collision is stored!
typedef struct {
    /* 0x00 */ const s8 *height_map;
    /* 0x04 */ const u8 *tile_rotation;
    /* 0x08 */ const u16 *metatiles;
    /* 0x0C */ const MetatileIndexType *map[MAP_LAYER_COUNT];
    /* 0x14 */ const u16 *flags;
    /* 0x18 */ u16 levelX, levelY;
    /* 0x1C */ collPxDim_t pxWidth, pxHeight;

    // unk20/unk22 are not in SA1
} Collision;

struct Unk_03003674_1_Sub {
    u16 unk0, unk2, unk4, unk6;
    s16 unk8, unkA;
}; /* size = 0xC */

struct Unk_03003674_1_Full {
    struct Unk_03003674_1_Sub sub;
    u32 unkC;
}; /* size = 0x10 */

union Unk_03003674_1 {
    const struct Unk_03003674_1_Sub *sub;
    const struct Unk_03003674_1_Full *full;
};

struct Unk_03003674 {
    const union Unk_03003674_0 *const *unk0;
    const union Unk_03003674_1 *unk4;
    const u16 *const *unk8;
    const void *unkC;
    const void *unk10;
    const void *unk14;
    const s32 *unk18;
}; /* size = 0x1C */

/* The animations, the game's and the mods', by number (sprite_store.h). */
typedef struct {
    const ACmd **const *animations;       /* the variants' commands */
    const SpriteFrame *const *frames;     /* the frames a "show" names */
    const u16 *frameCounts;
    const u16 *variantCounts;
    const u16 *colors;                    /* the colour list the animation's pictures are in */
} SpriteTables;

// No idea why this exists when there is a
// better random number generator in the math
// module
#define PseudoRandom32()                                                                                                                   \
    ({                                                                                                                                     \
        gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F;                                                                           \
        gPseudoRandom;                                                                                                                     \
    })

#define MultiplayerPseudoRandom32()                                                                                                        \
    ({                                                                                                                                     \
        gMultiplayerPseudoRandom = (gMultiplayerPseudoRandom * 0x196225) + 0x3C6EF35F;                                                     \
        gMultiplayerPseudoRandom;                                                                                                          \
    })
#define PseudoRandBetween(min, max) ((PseudoRandom32() & ((-min) + (max))) + (min))

extern u32 gFlags;
extern u32 gFlagsPreVBlank;

extern u32 gFrameCount;

#define INTR_INDEX_SIO     0
#define INTR_INDEX_VBLANK  1
#define INTR_INDEX_HBLANK  2
#define INTR_INDEX_VCOUNT  3
#define INTR_INDEX_TIMER0  4
#define INTR_INDEX_TIMER1  5
#define INTR_INDEX_TIMER2  6
#define INTR_INDEX_DMA0    7
#define INTR_INDEX_DMA1    8
#define INTR_INDEX_DMA2    9
#define INTR_INDEX_DMA3    10
#define INTR_INDEX_KEYPAD  11
#define INTR_INDEX_GAMEPAK 12
extern IntrFunc gIntrTable[16];
extern IntrFunc const gIntrTableTemplate[14];
extern u32 gIntrMainBuf[0x80];

extern struct Task *gCurTask;
extern struct Task gTasks[MAX_TASK_NUM];
extern struct Task *gTaskPtrs[MAX_TASK_NUM];
extern struct Task *gNextTask;
extern struct Task gEmptyTask;
extern s32 gNumTasks;

extern u16 gInput;
extern u16 gPrevInput;
extern u16 gPhysicalInput;
extern u16 gReleasedKeys;
extern u16 gRepeatedKeys;
extern u16 gPressedKeys;
extern u8 gKeysFirstRepeatIntervals[10];
extern u8 gRepeatedKeysTestCounter[10];
extern u8 gKeysContinuedRepeatIntervals[10];

extern const u8 *gInputPlaybackData;
extern struct InputRecorder gInputRecorder;
extern u16 *gInputRecorderTapeBuffer;

extern union MultiSioData gMultiSioSend;
extern union MultiSioData gMultiSioRecv[4];
extern u32 gMultiSioStatusFlags;
extern bool8 gMultiSioEnabled;

extern HBlankIntrFunc gHBlankIntrs[4];
extern HBlankIntrFunc gHBlankCallbacks[4];
extern u8 gNumHBlankCallbacks;
extern u8 gNumHBlankIntrs;


extern bool8 gExecSoundMain;

extern u16 gDispCnt;

// NOTE(Jace): Use WIN_RANGE with WINxH / WINxV !
#define WINREG_WIN0H  0
#define WINREG_WIN1H  1
#define WINREG_WIN0V  2
#define WINREG_WIN1V  3
#define WINREG_WININ  4
#define WINREG_WINOUT 5

// TODO: Use these everywhere in SA3!
#define PALETTE_LEN_4BPP                                    16u
#define GET_PALETTE_COLOR_BG(_paletteId, _colorId)          gBgPalette[(_paletteId)*PALETTE_LEN_4BPP + (_colorId)]
#define SET_PALETTE_COLOR_BG(_paletteId, _colorId, _color)  GET_PALETTE_COLOR_BG(_paletteId, _colorId) = (_color);

extern winreg_t gWinRegs[6];
extern struct BlendRegs gBldRegs;
extern BgAffineReg gBgAffineRegs[NUM_AFFINE_BACKGROUNDS];
extern u16 gBgPalette[BG_PLTT_SIZE / sizeof(u16)];
extern u16 gBgCntRegs[4];

// TODO: Turn this into a struct-array?
//       [4]{s16 x, s16 y}
extern s16 gBgScrollRegs[NUM_BACKGROUNDS][2];

extern OamData gOamMallocBuffer[OAM_ENTRY_COUNT];
extern OamData gOamBuffer[OAM_ENTRY_COUNT];

// NOTE(Jace): This could be u16[2][DISPLAY_HEIGHT][2] (or unsigned Vec2_16?)
extern int_vcount gBgOffsetsBuffer[2][MAX_DISPLAY_HEIGHT][4];
extern Background *gBackgroundsCopyQueue[16];

// This is used to buffer the xy-shift for each background scanline
extern void *gBgOffsetsHBlankPrimary;

extern u16 gSpriteTransformScaleX;
extern Vec2_16 gSpriteOffset;
extern oam_index_t gOamMallocOrders_StartIndex[32];
extern IntrFunc gVBlankCallbacks[4];

extern oam_index_t gOamFreeIndex;
extern u16 gSpriteTransformRotation;
extern u8 gNumVBlankIntrs;
extern s16 gSpriteTransformX;

extern Tilemap **gTilemapsRef;
extern u8 gBgSprites_Unknown2[4][4];
extern u8 gBgSprites_Unknown1[16];

#define LOG_GRAPHICS_QUEUE !TRUE
#if LOG_GRAPHICS_QUEUE
#define GFX_QUEUE_LOG_ADD(gfx)                                                                                                             \
    printf("GFX %d: src 0x%p, dst 0x%p, size 0x%04X\n", gVramGraphicsCopyQueueIndex, (gfx)->src,                                           \
           (void *)((intptr_t)(gfx)->dest - (intptr_t)VRAM), (gfx)->size);
#else
#define GFX_QUEUE_LOG_ADD(gfx)
#endif
extern struct GraphicsData gVramGraphicsCopyQueue[32];
extern u8 gVramGraphicsCopyQueueIndex;
// Because the graphics in the queue only get copied if
// (gVramGraphicsCopyCursor != gVramGraphicsCopyQueueIndex),
// just making them equal will pause the queue.
#define PAUSE_GRAPHICS_QUEUE() gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

#define INC_GRAPHICS_QUEUE_CURSOR(cursor) cursor = (cursor + 1) % ARRAY_COUNT(gVramGraphicsCopyQueue);

#define ADD_TO_GRAPHICS_QUEUE(_src, _dest, _size)                                                                                          \
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].src = _src;                                                                        \
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].dest = _dest;                                                                      \
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].size = _size;                                                                      \
    INC_GRAPHICS_QUEUE_CURSOR(gVramGraphicsCopyQueueIndex);

#define PAUSE_BACKGROUNDS_QUEUE() gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;

#define INC_BACKGROUNDS_QUEUE_CURSOR(cursor) cursor = (cursor + 1) % ARRAY_COUNT(gBackgroundsCopyQueue);

#define ADD_TO_BACKGROUNDS_QUEUE(_bg)                                                                                                      \
    gBackgroundsCopyQueue[gBackgroundsCopyQueueIndex] = _bg;                                                                               \
    INC_BACKGROUNDS_QUEUE_CURSOR(gBackgroundsCopyQueueIndex);

extern void *gBgOffsetsHBlankSecondary;
extern void *sa2__gUnknown_030022C0; // gBgOffsetsSecondary
typedef void (*Func3003C08)(ColorRaw *palette, u8 destObjPaletteOffset, u16 numColors);
extern Func3003C08 gUnknown_03003C08;
extern s16 gSpriteTransformY;
extern u16 SA2_LABEL(gUnknown_03002874); // gVCountSetting
extern u16 gVCountCompare;
extern void *gHBlankCopyTarget;
// Name inferred from KATAM
extern ColorRaw gRgbMap[RGB_CHANNEL_COUNT][2 * PALETTE_LEN_4BPP];
extern u8 gBackgroundsCopyQueueIndex;
extern u8 gHBlankCopySize;
extern u16 SA2_LABEL(gUnknown_03002A8C);
//// When paused, the previously-active OAM elements get moved to the end
//// of the OAM. This is the index of the first currently-inactive element
extern oam_index_t gOamFirstPausedIndex;
extern u8 gBackgroundsCopyQueueCursor;
extern Sprite *gBgSprites[16];
extern u8 gNumVBlankCallbacks;
extern void *gBgOffsetsPrimary;
extern u16 SA2_LABEL(gUnknown_03004D58);
extern u8 gVramGraphicsCopyCursor;
extern oam_index_t gOamMallocOrders_EndIndex[0x20];
extern u8 gBgSpritesCount;
extern u16 gSpriteTransformScaleY;
extern s16 gSpriteTransformScaleUnknown;
extern IntrFunc gVBlankIntrs[4];
extern s32 gPseudoRandom;
extern oam_index_t gOamMallocCopiedOrder[OAM_ENTRY_COUNT];
extern struct MultiBootParam gMultiBootParam;

#define OAM_EXT_FLAG_HAS_XY   (1 << 0)
#define OAM_EXT_FLAG_IS_HUD   (1 << 1)
#define OAM_EXT_FLAG_PICTURE  (1 << 2)

/* What an OAM entry draws: one whole picture (picture_store.h) with a colour list, a look and the
 * sprite's underwater choice (sprite.h). The renderer reads nothing else from sprite memory. */
typedef struct OamPicture {
    u32 picture;
    u16 colors;     /* COLORS_NONE: the picture's own (its list, if it is one of a list) */
    u16 look;
    u16 underwaterColors; /* Sprite.underwaterColors */
    u16 underwaterLook;   /* Sprite.underwaterLook */
    u16 flags;      /* OAM_PICTURE_* */
    u16 pad;
} OamPicture;
/* `colors` is the sprite's own choice (Sprite.colors), not its animation's: it applies to a mod's
 * picture drawn in its own colours too (the renderer's rule, sdl2.c SpriteListFor). */
#define OAM_PICTURE_CHOSEN_COLORS 1

extern oam_index_t gOamMallocNext[OAM_ENTRY_COUNT];
extern s16 gOamMallocExtX[OAM_ENTRY_COUNT];
extern s16 gOamMallocExtY[OAM_ENTRY_COUNT];
extern u8 gOamMallocExtFlags[OAM_ENTRY_COUNT];
extern OamPicture gOamMallocExtPic[OAM_ENTRY_COUNT];

extern s16 gOamBufferExtX[OAM_ENTRY_COUNT];
extern s16 gOamBufferExtY[OAM_ENTRY_COUNT];
extern u8 gOamBufferExtFlags[OAM_ENTRY_COUNT];
extern OamPicture gOamBufferExtPic[OAM_ENTRY_COUNT];

extern s16 gOamHwExtX[OAM_ENTRY_COUNT];
extern s16 gOamHwExtY[OAM_ENTRY_COUNT];
extern u8 gOamHwExtFlags[OAM_ENTRY_COUNT];
extern OamPicture gOamHwExtPic[OAM_ENTRY_COUNT];

extern bool8 gHudOamTaggingActive;
void OamSetExtXY(OamData *oam, s32 x, s32 y);
void OamSetPicture(OamData *oam, u32 picture, u16 colors, u16 look, u16 underwaterColors, u16 underwaterLook, u16 flags);
void OamCopyExtPicture(OamData *dst, const OamData *src);

extern const SpriteTables *gRefSpriteTables;

void EngineInit(void);
void EngineMainLoop(void);

#endif // GUARD_CORE_H
