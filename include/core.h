#ifndef INC_CORE_H
#define INC_CORE_H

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
#include "constants/zones.h" // COURSE_ZONE_COUNT

struct LinkPacketHandshake {
    // id
    u16 packetId;
    // value
    u8 connectedMask;

    u8 slotIndex;
    u32 playerId;
    u16 payloadWords[3];
    u8 reserved0E;
    u8 slot0Character;
    u32 reserved10;
};

struct LinkPacketPosition {
    // id
    u16 packetId;
    // value
    u8 reserved02;

    u8 reserved03;

    u16 worldX;
    u16 worldY;

    u16 reserved08[3];
    u8 reserved0E;
    u8 reserved0F;
    u32 reserved10;
};
struct LinkPacketIdOnly {
    // id
    u8 idLowByte;
    u8 idHighByte;
    // value
    u8 reserved02;

    u8 reserved03;

    u16 reserved04;
    u16 reserved06;

    u16 reserved08[3];
    u8 reserved0E;
    u8 reserved0F;
    u32 reserved10;
};

struct LinkPacketMoveState {
    // id
    u16 packetId;
    // value
    u8 reserved02;

    u8 reserved03;

    u16 reserved04;
    u16 reserved06;

    u32 moveState;
    u16 reserved0C;
    u8 reserved0E;
    u8 reserved0F;
    u32 reserved10;
};

struct LinkPacketPlayerState {
    // id
    u16 packetId;
    // value
    s16 x;
    s16 y;
    u16 reserved06;
    u16 reserved08;
    u8 thirdPlayerWarpId;
    u8 fourthPlayerWarpId;
    u8 reserved0C;
    u8 reserved0D;

    // TODO: all values from unkE onwards appear to be 'RoomEvent' types?
    // This seems to apply to all 'MultiSioData_X_X' types?
    u8 reserved0E;
    u8 ringCount;
    u8 speedOrPauseOwner;
    u8 groundAngle;
    u8 eventHeader;
    u8 eventPayload;
};

struct LinkPacketMatchSetup {
    // id
    u16 packetId;
    // value
    s16 x;
    s16 y;

    u8 matchSetupBytes[0x9];
    u8 sioSlot;
    u8 reserved10;
    u8 reserved11;
    u8 reserved12;
    u8 reserved13;
};

struct LinkPacketMenuChoice {
    u8 headerBytes[0x4];
    u8 cursorCharacter;
    u8 stageChoiceBytes[0xA];
    u8 slotCharacters[4];
    u8 reserved13;
};

struct MultiSioStageOutcomePacket {
    u16 packetId;
    s16 x;
    s16 y;
    u8 reserved06[0x9];
    u8 sioSlot;
    u8 reserved10;
    u8 reserved11;
    u8 outcomeBits;
    u8 reserved13;
    s16 stageTimer;
};

struct LinkPacketSaveShare {
    u16 packetId;
    u8 connectedMask;
    u8 charactersOpen;
    u8 zonesOpen;
    u8 saveByte36;
    u8 stagesOpen[COURSE_ZONE_COUNT];
    u8 progressValid;
    u8 difficulty;
    u8 disableTimeLimit;
    u8 emeraldMask;
    u8 saveByte34;
};

// NOTE: VERY TEMP!!!
struct LinkPacketSaveShareAlt {
    u16 packetId;
    u8 connectedMask;
    u8 charactersOpen;
    u8 zonesOpen;
    u8 playerChoices[7];
    u8 progressValid;
    u8 difficulty;
    u8 disableTimeLimit;
    u8 emeraldMask;
    u8 saveByte34;
};

union LinkPacketBlock {
    struct LinkPacketHandshake handshake;
    struct LinkPacketPosition position;
    struct LinkPacketIdOnly idOnly;
    struct LinkPacketMoveState moveState;
    struct LinkPacketPlayerState playerState;
    struct LinkPacketMatchSetup matchSetup;
    struct LinkPacketMenuChoice menuChoice;
    struct MultiSioStageOutcomePacket stageOutcome;
    struct LinkPacketSaveShare saveShare;
    struct LinkPacketSaveShareAlt saveShareAlt;

    u8 bytes[MULTI_SIO_BLOCK_SIZE];
}; /* TODO: size = MULTI_SIO_BLOCK_SIZE */

// TODO: Have we defined this somewhere else already?
#define TERRAIN_MAP_LAYERS 2

typedef u32 TerrainDimension;

// Thanks @MainMemory_ for figuring out how collision is stored!
typedef struct {
    /* 0x00 */ const s8 *heightProfiles;
    /* 0x04 */ const u8 *tileAngles;
    /* 0x08 */ const u16 *blockDefs;
    /* 0x0C */ const MetatileIndexType *layerMaps[TERRAIN_MAP_LAYERS];
    /* 0x14 */ const u16 *flags;
    /* 0x18 */ u16 mapColumns, mapRows;
    /* 0x1C */ TerrainDimension widthPx, heightPx;

    // unk20/unk22 are not in SA1
} TerrainCollisionData;

struct SpriteFrameDimsBase {
    u16 oamIndex, numSubframes, width, height;
    s16 offsetX, offsetY;
}; /* size = 0xC */

struct SpriteFrameDimsExt {
    struct SpriteFrameDimsBase base;
    u32 tileRunRef;
}; /* size = 0x10 */

union SpriteFrameDimsRef {
    const struct SpriteFrameDimsBase *baseView;
    const struct SpriteFrameDimsExt *extView;
};

struct SpriteTablesUntyped {
    const union SpriteAnimCmdOpaque *const *animations;
    const union SpriteFrameDimsRef *dimensions;
    const u16 *const *oamData;
    const void *palettes;
    const void *tiles4bpp;
    const void *tiles8bpp;
    const s32 *frameTileIndices;
}; /* size = 0x1C */

/* The animations, the game's and the mods', by number (sprite_store.h). */
typedef struct {
    const AnimOpRecord **const *animations;       /* the variants' commands */
    const SpriteFrame *const *frames;     /* the frames a "show" names */
    const u16 *frameCounts;
    const u16 *variantCounts;
    const u16 *colors;                    /* the colour list the animation's pictures are in */
} SpriteAssetSet;

// No idea why this exists when there is a
// better random number generator in the math
// module
#define LCG_NEXT_U32()                                                                                                                   \
    ({                                                                                                                                     \
        gRngState = (gRngState * 0x196225) + 0x3C6EF35F;                                                                           \
        gRngState;                                                                                                                     \
    })

#define LCG_NEXT_LINK_U32()                                                                                                        \
    ({                                                                                                                                     \
        gMultiplayerPseudoRandom = (gMultiplayerPseudoRandom * 0x196225) + 0x3C6EF35F;                                                     \
        gMultiplayerPseudoRandom;                                                                                                          \
    })
#define LCG_MASKED_RANGE(min, max) ((LCG_NEXT_U32() & ((-min) + (max))) + (min))

extern u32 gCoreFlags;
extern u32 gCoreFlagsLatched;

extern u32 gFrameCounter;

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
extern IrqHandler gIrqVectorTable[16];
extern IrqHandler const kIrqVectorTemplate[14];
extern u32 gIrqDispatcherRamCopy[0x80];

extern struct TaskNode *gRunningTask;
extern struct TaskNode gTaskSlots[TASK_SLOT_LIMIT];
extern struct TaskNode *gTaskSlotOrder[TASK_SLOT_LIMIT];
extern struct TaskNode *gTaskIterNext;
extern struct TaskNode gNullTask;
extern s32 gTaskCount;

extern u16 gHeldKeys;
extern u16 gHeldKeysPrev;
extern u16 gHeldKeysRaw;
extern u16 gKeysUp;
extern u16 gKeysAutoRepeat;
extern u16 gKeysDown;
extern u8 gKeyRepeatInitialDelay[10];
extern u8 gKeyRepeatCountdown[10];
extern u8 gKeyRepeatHoldDelay[10];

extern const u8 *gInputTapeSource;
extern struct InputTapeState gInputTapeState;
extern u16 *gInputTapeBuffer;

extern union LinkPacketBlock gLinkSioOutbox;
extern union LinkPacketBlock gLinkSioInbox[4];
extern u32 gLinkSioStatus;
extern bool8 gLinkSioActive;

extern HBlankHandler gHBlankActive[4];
extern HBlankHandler gHBlankQueue[4];
extern u8 gHBlankQueueCount;
extern u8 gHBlankActiveCount;


extern bool8 gSoundTickPending;

extern u16 gDisplayControl;

// NOTE(Jace): Use WIN_RANGE with WINxH / WINxV !
#define WINREG_WIN0H  0
#define WINREG_WIN1H  1
#define WINREG_WIN0V  2
#define WINREG_WIN1V  3
#define WINREG_WININ  4
#define WINREG_WINOUT 5

// TODO: Use these everywhere in SA3!
#define PAL_BANK_COLORS                                    16u
#define BG_PAL_ENTRY(_paletteId, _colorId)          gBgPaletteShadow[(_paletteId)*PAL_BANK_COLORS + (_colorId)]
#define BG_PAL_STORE(_paletteId, _colorId, _color)  BG_PAL_ENTRY(_paletteId, _colorId) = (_color);

extern winreg_t gWindowRegs[6];
extern struct BlendRegMirror gBlendRegs;
extern BgAffineParams gBgAffineParams[AFFINE_BG_SLOTS];
extern u16 gBgPaletteShadow[BG_PLTT_SIZE / sizeof(u16)];
extern u16 gBgControlRegs[4];

// TODO: Turn this into a struct-array?
//       [4]{s16 x, s16 y}
extern s16 gBgScrollShadow[BG_SLOT_COUNT][2];

extern OamData gOamNodePool[OAM_ENTRY_COUNT];
extern OamData gOamShadow[OAM_ENTRY_COUNT];

// NOTE(Jace): This could be u16[2][DISPLAY_HEIGHT][2] (or unsigned PointS16?)
extern int_vcount gHBlankScrollBuffers[2][MAX_DISPLAY_HEIGHT][4];
extern BgLayerState *gBgUploadQueue[16];

// This is used to buffer the xy-shift for each background scanline
extern void *gHBlankScrollFront;

extern u16 gSpriteAffineScaleX;
extern PointS16 gSpriteViewShift;
extern oam_index_t gOamOrderHeads[32];
extern IrqHandler gVBlankQueue[4];

extern oam_index_t gOamNodeNext;
extern u16 gSpriteAffineRotation;
extern u8 gVBlankActiveCount;
extern s16 gSpriteAffineOriginX;

extern TilemapAsset **gTilemapTable;
extern u8 gBgFillRects[4][4];
extern u8 gBgFillTiles[16];

#define TRACE_VRAM_COPY_QUEUE !TRUE
#if TRACE_VRAM_COPY_QUEUE
#define VRAM_COPY_TRACE_PUSH(gfx)                                                                                                             \
    printf("GFX %d: src 0x%p, dst 0x%p, size 0x%04X\n", gGfxUploadQueueWrite, (gfx)->src,                                           \
           (void *)((intptr_t)(gfx)->dest - (intptr_t)VRAM), (gfx)->size);
#else
#define VRAM_COPY_TRACE_PUSH(gfx)
#endif
extern struct GfxCopyDesc gGfxUploadQueue[32];
extern u8 gGfxUploadQueueWrite;
// Because the graphics in the queue only get copied if
// (gGfxUploadQueueRead != gGfxUploadQueueWrite),
// just making them equal will pause the queue.
#define VRAM_COPY_QUEUE_STALL() gGfxUploadQueueRead = gGfxUploadQueueWrite;

#define VRAM_COPY_CURSOR_ADVANCE(cursor) cursor = (cursor + 1) % ARRAY_COUNT(gGfxUploadQueue);

#define VRAM_COPY_ENQUEUE(_src, _dest, _size)                                                                                          \
    gGfxUploadQueue[gGfxUploadQueueWrite].src = _src;                                                                        \
    gGfxUploadQueue[gGfxUploadQueueWrite].dstAddr = _dest;                                                                      \
    gGfxUploadQueue[gGfxUploadQueueWrite].byteCount = _size;                                                                      \
    VRAM_COPY_CURSOR_ADVANCE(gGfxUploadQueueWrite);

#define BG_UPDATE_QUEUE_STALL() gBgUploadQueueRead = gBgUploadQueueWrite;

#define BG_UPDATE_CURSOR_ADVANCE(cursor) cursor = (cursor + 1) % ARRAY_COUNT(gBgUploadQueue);

#define BG_UPDATE_ENQUEUE(_bg)                                                                                                      \
    gBgUploadQueue[gBgUploadQueueWrite] = _bg;                                                                               \
    BG_UPDATE_CURSOR_ADVANCE(gBgUploadQueueWrite);

extern void *gHBlankScrollBack;
typedef void (*PalettePostCopyFilterFn)(ColorBits *palette, u8 destObjPaletteOffset, u16 numColors);
extern PalettePostCopyFilterFn gPalettePostCopyFilter;
extern s16 gSpriteAffineOriginY;
extern u16 gVCountIntrLine; // gVCountSetting
extern u16 gVCountCompare;
extern void *gHBlankDmaDest;
// Name inferred from KATAM
extern ColorBits gColorChannelMap[COLOR_CHANNELS_RGB][2 * PAL_BANK_COLORS];
extern u8 gBgUploadQueueWrite;
extern u8 gHBlankDmaBytes;
extern u16 gSpriteTransformReservedA;
//// When paused, the previously-active OAM elements get moved to the end
//// of the OAM. This is the index of the first currently-inactive element
extern oam_index_t gOamPausedCount;
extern u8 gBgUploadQueueRead;
extern SpriteInstance *gBgSpriteList[16];
extern u8 gVBlankQueueCount;
extern void *gBgOffsetsPrimary;
extern u16 gSpriteTransformReservedB;
extern u8 gGfxUploadQueueRead;
extern oam_index_t gOamOrderTails[0x20];
extern u8 gBgSpriteListCount;
extern u16 gSpriteAffineScaleY;
extern s16 gSpriteTransformPositionScale;
extern IrqHandler gVBlankActive[4];
extern s32 gRngState;
extern oam_index_t gOamOrderScratch[OAM_ENTRY_COUNT];
extern struct MultiBootParam gMbLoaderParams;

#define OAM_EXT_FLAG_HAS_XY        (1 << 0)
#define OAM_EXT_FLAG_IS_HUD        (1 << 1)
#define OAM_EXT_FLAG_PICTURE       (1 << 2)
#define OAM_EXT_FLAG_WATER_SURFACE (1 << 3)

/* What an OAM entry draws: one whole picture (picture_store.h) with a colour list, a look and the
 * sprite's underwater choice (sprite.h). The renderer reads nothing else from sprite memory. */
typedef struct OamPicture {
    u32 picture;
    u16 colors;     /* COLORS_NONE: the picture's own (its list, if it is one of a list) */
    u16 look;
    u16 underwaterColors; /* SpriteInstance.underwaterColors */
    u16 underwaterLook;   /* SpriteInstance.underwaterLook */
    u16 flags;      /* OAM_PICTURE_* */
    u16 pad;
} OamPicture;
/* `colors` is the sprite's own choice (SpriteInstance.colors), not its animation's: it applies to a mod's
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

extern const SpriteAssetSet *gSpriteTableBase;

void Core_BootEngine(void);
void Core_RunFrameLoop(void);

#endif // INC_CORE_H
