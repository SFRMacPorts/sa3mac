#include "global.h"
#include "core.h"
#include "color.h"
#include "malloc_ewram.h"
#include "multi_sio.h"
#include "sprite.h"
#include "task.h"
#include "flags.h"
#include "input_recorder.h"
#include "lib/m4a/m4a.h"
#include "lib/agb_flash/agb_flash.h"
#include "game/sa3/stage/stage.h"
#include "platform/shared/controls_bridge.h"
#include "platform/shared/overlay_menu.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/color_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_stage_fx.h"
extern u16 ModInput_Process(u16 keys);

extern void Game_BootInit(void);
extern void Game_StartTitle(void);

// TODO: Better name
#define VBLANK_STAGE_COMPLETE 0xFF

typedef bool32 (*CoreVBlankStageFn)(void);

IrqHandler gIrqVectorTable[] = {};
u32 gIrqDispatcherRamCopy[] = {};
struct TaskNode gTaskSlots[] = {};
u16 gSpriteAffineScaleX ALIGNED(4) = Q(0);
PointS16 gSpriteViewShift ALIGNED(4) = {};
BgLayerState *gBgUploadQueue[] ALIGNED(16) = {};
u32 gCoreFlags = 0;
oam_index_t gOamOrderHeads[] ALIGNED(16) = {};
IrqHandler gVBlankQueue[] = {};
u16 gHeldKeysRaw = 0;

void *gHBlankScrollFront = NULL;

u8 gHBlankQueueCount ALIGNED(4) = 0;
union LinkPacketBlock gLinkSioInbox[4] = {};
u8 *gGbPlayerRumbleScript = 0;
u8 gHBlankActiveCount = 0;
struct BlendRegMirror gBlendRegs ALIGNED(8) = {};
oam_index_t gOamNodeNext = 0;
struct TaskNode gNullTask ALIGNED(16) = {};

// NOTE: gAffineSlotNext introduced in SA3, unused before.
u8 gAffineSlotNext = 0;
BgAffineParams gBgAffineParams[AFFINE_BG_SLOTS] ALIGNED(16) = {};
u16 gSpriteAffineRotation ALIGNED(4) = 0;
u8 gVBlankActiveCount ALIGNED(4) = 0;
s16 gSpriteAffineOriginX ALIGNED(4) = 0;

u8 gGbPlayerRumbleFramesLeft ALIGNED(4) = 0;
u32 gLinkSioStatus = 0;
bool8 gLinkSioActive = FALSE;

struct TaskNode *gTaskSlotOrder[] ALIGNED(16) = {};
int_vcount gHBlankScrollBuffers[2][MAX_DISPLAY_HEIGHT][4] = {}; /* TODO: Find out how this is different from gHBlankScrollFront */
TilemapAsset **gTilemapTable = NULL;
u32 gFrameCounter = 0;
winreg_t gWindowRegs[6] ALIGNED(16) = {};
s32 gTaskCount = 0;
u8 gBgFillRects[4][4] = {};
u16 gHeldKeys = 0;
s32 gCoreInitSentinel = 0;
struct TaskNode *gTaskReapNext = NULL;
u8 gKeyRepeatCountdown[] ALIGNED(16) = {};
void *gHBlankScrollBack = NULL;
u16 gBgControlRegs[] = {};
u16 gKeysAutoRepeat ALIGNED(4) = 0;
struct TaskNode *gTaskIterNext = NULL;
struct GfxCopyDesc gGfxUploadQueue[] = {};

OamData gOamNodePool[OAM_ENTRY_COUNT] ALIGNED(16) = {};

HBlankHandler gHBlankQueue[4] ALIGNED(16) = {};
struct TaskNode *gRunningTask = NULL;
u8 gVBlankResumeStage = 0;
u8 gKeyRepeatInitialDelay[10] ALIGNED(16) = {};

u16 gKeysUp ALIGNED(4) = 0;
oam_index_t gOamOrderScratch[OAM_ENTRY_COUNT] ALIGNED(16) = {};
u32 gCoreFlagsLatched = 0;
/* 0x03002794 */ const SpriteAssetSet *gSpriteTableBase = NULL;

// TODO: Once SA3 works in PORTABLE, it can just use
// the regular gGfxUploadQueue[].
struct GfxCopyDesc gVramGraphicsCopyQueueBuffer[32] = {};
// NOT here in SA3
// struct GfxCopyDesc gGfxUploadQueue[32] = {};

PalettePostCopyFilterFn gPalettePostCopyFilter = NULL;
s16 gSpriteAffineOriginY = 0;
s16 gBgScrollShadow[][2] ALIGNED(16) = {};
u16 gDisplayControl = 0;
u8 gKeyRepeatHoldDelay[10] ALIGNED(16) = {};
union LinkPacketBlock gLinkSioOutbox ALIGNED(8) = {};
u16 gVCountIntrLine = 0;
u16 gVCountCompare = 0;

void *gHBlankDmaDest ALIGNED(4) = NULL;

// Name inferred from KATAM
ColorBits gColorChannelMap[COLOR_CHANNELS_RGB][2 * PAL_BANK_COLORS] __attribute__((aligned(4))) = {};

u8 gBgUploadQueueWrite = 0;
u16 gBgPaletteShadow[] ALIGNED(16) = {};

u8 gHBlankDmaBytes ALIGNED(4) = 0;

u8 gGfxUploadQueueWrite ALIGNED(4) = 0;
u16 gHeldKeysPrev ALIGNED(4) = 0;
u16 gSpriteTransformReservedA ALIGNED(4) = 0;

struct MultiBootParam gMbLoaderParams ALIGNED(8) = {};

u16 gKeysDown ALIGNED(4) = 0;
oam_index_t gOamPausedCount ALIGNED(4) = 0;
u8 gBgUploadQueueRead ALIGNED(4) = 0;
HBlankHandler gHBlankActive[4] ALIGNED(16) = {};

u8 gIwramHeapArena[TASK_ARENA_BYTES] = {};

SpriteInstance *gBgSpriteList[] ALIGNED(16) = {};
u8 gVBlankQueueCount ALIGNED(4) = 0;
u16 gSpriteTransformReservedB ALIGNED(4) = 0;
u8 gGfxUploadQueueRead ALIGNED(4) = 0;
u8 gGbPlayerRumbleCommand ALIGNED(4) = 0;
oam_index_t gOamOrderTails[] ALIGNED(16) = {};
u8 gBgFillTiles[] = {};
OamData gOamShadow[] ALIGNED(16) = {};
u8 gBgSpriteListCount ALIGNED(4) = 0;
u16 gSpriteAffineScaleY ALIGNED(4) = Q(0);
s16 gSpriteTransformPositionScale ALIGNED(4) = Q(0);
IrqHandler gVBlankActive[] ALIGNED(16) = {};
const u8 *gInputTapeSource = NULL;
bool8 gSoundTickPending ALIGNED(4) = FALSE;
s32 gRngState = 0;

oam_index_t gOamMallocNext[OAM_ENTRY_COUNT] = {};
s16 gOamMallocExtX[OAM_ENTRY_COUNT] = {};
s16 gOamMallocExtY[OAM_ENTRY_COUNT] = {};
u8 gOamMallocExtFlags[OAM_ENTRY_COUNT] = {};
OamPicture gOamMallocExtPic[OAM_ENTRY_COUNT] = {};

s16 gOamBufferExtX[OAM_ENTRY_COUNT] = {};
s16 gOamBufferExtY[OAM_ENTRY_COUNT] = {};
u8 gOamBufferExtFlags[OAM_ENTRY_COUNT] = {};
OamPicture gOamBufferExtPic[OAM_ENTRY_COUNT] = {};

s16 gOamHwExtX[OAM_ENTRY_COUNT] = {};
s16 gOamHwExtY[OAM_ENTRY_COUNT] = {};
u8 gOamHwExtFlags[OAM_ENTRY_COUNT] = {};
OamPicture gOamHwExtPic[OAM_ENTRY_COUNT] = {};

void OamSetExtXY(OamData *oam, s32 x, s32 y)
{
    ptrdiff_t idx = oam - gOamNodePool;
    if (idx >= 0 && idx < OAM_ENTRY_COUNT) {
        gOamMallocExtX[idx] = (s16)x;
        gOamMallocExtY[idx] = (s16)y;
        gOamMallocExtFlags[idx] |= OAM_EXT_FLAG_HAS_XY | (gHudOamTaggingActive ? OAM_EXT_FLAG_IS_HUD : 0);
    }
}

void OamSetPicture(OamData *oam, u32 picture, u16 colors, u16 look, u16 underwaterColors, u16 underwaterLook, u16 flags)
{
    ptrdiff_t idx = oam - gOamNodePool;
    if (idx >= 0 && idx < OAM_ENTRY_COUNT) {
        gOamMallocExtPic[idx].picture = picture;
        gOamMallocExtPic[idx].colors = colors;
        gOamMallocExtPic[idx].look = look;
        gOamMallocExtPic[idx].underwaterColors = underwaterColors;
        gOamMallocExtPic[idx].underwaterLook = underwaterLook;
        gOamMallocExtPic[idx].flags = flags;
        gOamMallocExtPic[idx].pad = 0;
        gOamMallocExtFlags[idx] |= OAM_EXT_FLAG_PICTURE;
    }
}

void OamCopyExtPicture(OamData *dst, const OamData *src)
{
    ptrdiff_t dIdx = dst - gOamNodePool;
    ptrdiff_t sIdx = src - gOamNodePool;
    if (dIdx >= 0 && dIdx < OAM_ENTRY_COUNT && sIdx >= 0 && sIdx < OAM_ENTRY_COUNT) {
        if (gOamMallocExtFlags[sIdx] & OAM_EXT_FLAG_PICTURE) {
            gOamMallocExtPic[dIdx] = gOamMallocExtPic[sIdx];
            gOamMallocExtFlags[dIdx] |= OAM_EXT_FLAG_PICTURE;
        }
    }
}

static void Core_PushScreenStateDma(void);
static void Core_PushScreenStateCpu(void);
static void Core_ResetFrameStateCpu(void);
static void Core_ResetFrameStateDma(void);
void Core_PollInput(void);
bool32 Core_FlushGraphicsCopyQueue(void);

static void Core_HandleVBlank(void);
static void Core_RunHBlankHandlers(void);
static void Core_AckVCountIrq(void);
static void Core_AckTimer0Irq(void);
static void Core_AckTimer1Irq(void);
static void Core_AckTimer2Irq(void);
static void Core_AckDma0Irq(void);
static void Core_AckDma1Irq(void);
static void Core_AckDma2Irq(void);
void GbPlayer_HandleTimer3Interrupt(void);
static void Core_AckDma3Irq(void);
static void Core_AckKeypadIrq(void);
static void Core_AckGamepakIrq(void);

extern void IntrMain(void);

// Warning: array contains an empty slot which would have
// been used for a Core_AckTimer3Irq function, except for SA3.
// But in SA3, instead of using Core_AckTimer3Irq() below, extern GbPlayer_HandleTimer3Interrupt() gets set.
IrqHandler const kIrqVectorTemplate[] = {
    (void *)gLinkSioIrqRamCopy,
    Core_HandleVBlank,
    Core_RunHBlankHandlers,
    Core_AckVCountIrq,
    Core_AckTimer0Irq,
    Core_AckTimer1Irq,
    Core_AckTimer2Irq,
    GbPlayer_HandleTimer3Interrupt,
    Core_AckDma0Irq,
    Core_AckDma1Irq,
    Core_AckDma2Irq,
    Core_AckDma3Irq,
    Core_AckKeypadIrq,
    Core_AckGamepakIrq,
};

// Result of these:
// FALSE: Not currently in vblank
// TRUE:  Currently in VBlank /
CoreVBlankStageFn const kVBlankStages[] = {
    Core_FlushGraphicsCopyQueue,
    BgLayer_FillQueuedRects,
    BgLayer_DrawQueuedSprites,
    BgLayer_ProcessCopyQueue,
};

// Multiboot area?
extern u8 gMultiBootAssetBlock[0xA000];
extern void PaletteFilter_ResetRgbMap(void);
extern void GbPlayer_UpdateFrame(void);
void Core_EnterSleepMode(void); // inside core.c in SA3

// TODO: All DMAs are followed by a DmaWait(3) call in SA3... is this global and should be part of the macros?
void Core_BootEngine(void)
{
    s16 i;
    u16 errorIdentifying;

    REG_IME = 0;
    REG_WAITCNT = WAITCNT_PREFETCH_ENABLE | WAITCNT_WS0_S_1 | WAITCNT_WS0_N_3;
    gCoreFlags = 0;
    gCoreFlagsLatched = 0;
    gCoreInitSentinel = ~0;

    if ((REG_RCNT & 0xC000) != 0x8000) {
        gCoreFlags = FLAGS_SIO_ACTIVE_AT_BOOT;

        DmaCopy16(3, BG_SCREEN_ADDR(24), gMultiBootAssetBlock, sizeof(gMultiBootAssetBlock));
        DmaWait(3);
    }

    // Skip the intro if these
    // 4 buttons are pressed
    if (gHeldKeys == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
        gCoreFlags |= SYS_FLAG_BYPASS_INTRO;
    } else {
        gCoreFlags = 0;
    }

    DmaFill32(3, 0, (void *)VRAM, VRAM_SIZE);
    DmaWait(3);
    DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
    DmaWait(3);
    DmaFill32(3, 0, (void *)PLTT, PLTT_SIZE);
    DmaWait(3);

    gVBlankResumeStage = VBLANK_STAGE_COMPLETE;
    gBgUploadQueueRead = 0;
    gBgUploadQueueWrite = 0;
    gBgSpriteListCount = 0;
    gGfxUploadQueueRead = 0;
    gGfxUploadQueueWrite = 0;
    DmaFill32(3, 0, gBgFillRects, sizeof(gBgFillRects));
    DmaWait(3);

    // TODO: sort out this type
    *(u32 *)gBgFillTiles = 0;

    DmaFill32(3, 0, gBgScrollShadow, sizeof(gBgScrollShadow));
    DmaWait(3);

    gSpriteViewShift.x = 0;
    gSpriteViewShift.y = 0;

    gDisplayControl = DISPCNT_FORCED_BLANK;

    DmaFill32(3, 0, gGfxUploadQueue, sizeof(gGfxUploadQueue));
    DmaWait(3);

    gOamNodeNext = 0;
    gOamPausedCount = 0;

    DmaFill16(3, 0x200, gOamShadow, sizeof(gOamShadow));
    DmaWait(3);
    DmaFill16(3, 0x200, gOamNodePool, sizeof(gOamNodePool));
    DmaWait(3);
    DmaFill32(3, ~0, gOamOrderHeads, sizeof(gOamOrderHeads));
    DmaWait(3);
    DmaFill32(3, ~0, gOamOrderTails, sizeof(gOamOrderTails));
    DmaWait(3);
    memset(gOamMallocNext, 0xFF, sizeof(gOamMallocNext));
    memset(gOamMallocExtFlags, 0, sizeof(gOamMallocExtFlags));
    memset(gOamBufferExtFlags, 0, sizeof(gOamBufferExtFlags));
    memset(gOamHwExtFlags, 0, sizeof(gOamHwExtFlags));
    memset(gOamMallocExtPic, 0, sizeof(gOamMallocExtPic));
    memset(gOamBufferExtPic, 0, sizeof(gOamBufferExtPic));
    memset(gOamHwExtPic, 0, sizeof(gOamHwExtPic));
    VideoConfig_SetForceNativeViewport(FALSE);
    VideoConfig_SetInSpecialStage(FALSE);
    DmaWait(3);
    DmaFill32(3, 0, gBgPaletteShadow, sizeof(gBgPaletteShadow));
    DmaWait(3);
    gSpriteUnderwaterNow = FALSE;
    memset(gBgPictureLayers, 0, sizeof(gBgPictureLayers));
    PaletteFilter_ResetRgbMap();

    // BG2
    gBgAffineParams[0].dxPerCol = 0x100;
    gBgAffineParams[0].dxPerRow = 0;
    gBgAffineParams[0].dyPerCol = 0;
    gBgAffineParams[0].pd = 0x100;
    gBgAffineParams[0].x = 0;
    gBgAffineParams[0].y = 0;

    // BG3
    gBgAffineParams[1].dxPerCol = 0x100;
    gBgAffineParams[1].dxPerRow = 0;
    gBgAffineParams[1].dyPerCol = 0;
    gBgAffineParams[1].pd = 0x100;
    gBgAffineParams[1].x = 0;
    gBgAffineParams[1].y = 0;

    gAffineSlotNext = 0;
    gSpriteAffineRotation = 0;
    gSpriteAffineScaleX = Q(1);
    gSpriteAffineScaleY = Q(1);
    gSpriteTransformReservedA = 0;
    gSpriteTransformReservedB = 0;
    gSpriteAffineOriginX = 0;
    gSpriteAffineOriginY = 0;
    gSpriteTransformPositionScale = Q(1);

    gWindowRegs[WINREG_WIN0H] = 0;
    gWindowRegs[WINREG_WIN1H] = 0;
    gWindowRegs[WINREG_WIN0V] = 0;
    gWindowRegs[WINREG_WIN1V] = 0;
    gWindowRegs[WINREG_WININ] = 0;
    gWindowRegs[WINREG_WINOUT] = 0;

    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;

    gRngState = 0;

    for (i = 0; i < 10; i++) {
        gKeyRepeatInitialDelay[i] = 20;
        gKeyRepeatHoldDelay[i] = 8;
    }

    gInputTapeState.mode = INPUT_TAPE_IDLE;
    gHeldKeysRaw = 0;
    gInputTapeSource = NULL;
    gFrameCounter = 0;

    for (i = 0; i < ARRAY_COUNT(kIrqVectorTemplate); i++)
    {
        gIrqVectorTable[i] = (IrqHandler)kIrqVectorTemplate[i];
    }

    DmaFill32(3, 0, &gHBlankScrollBuffers, sizeof(gHBlankScrollBuffers));
    DmaWait(3);

    gHBlankScrollFront = gHBlankScrollBuffers[0];
    gHBlankScrollBack = gHBlankScrollBuffers[1];
    gHBlankDmaDest = NULL;
    gHBlankDmaBytes = 0;
    gHBlankQueueCount = 0;
    gHBlankActiveCount = 0;

    DmaFill32(3, 0, gHBlankQueue, sizeof(gHBlankQueue));
    DmaWait(3);
    DmaFill32(3, 0, gHBlankActive, sizeof(gHBlankQueue));
    DmaWait(3);

    gVBlankQueueCount = 0;
    gVBlankActiveCount = 0;

    DmaFill32(3, 0, gVBlankQueue, sizeof(gVBlankQueue));
    DmaWait(3);
    DmaFill32(3, 0, gVBlankActive, sizeof(gVBlankActive));
    DmaWait(3);

    m4aSoundInit();
    m4aSoundMode(DEFAULT_SOUND_MODE);

    gSoundTickPending = TRUE;

    Tasks_Reset();
    EwramHeap_Setup();

    errorIdentifying = IdentifyFlash();
    if (errorIdentifying) {
        gCoreFlags |= SYS_FLAG_SAVE_UNAVAILABLE;
    } else {
        SetFlashTimerIntr(1, &gIrqVectorTable[5]);
    }

    // Setup interrupt vector
    // On platforms where the whole program is in main RAM anyway, that is not necessary
    INTR_VECTOR = IntrMain;

    REG_IE = INTR_FLAG_VBLANK;
    REG_DISPSTAT = DISPSTAT_HBLANK_INTR | DISPSTAT_VBLANK_INTR;
    REG_IME = INTR_FLAG_VBLANK;

    // Setup multi sio
    DmaFill32(3, 0, &gLinkSioOutbox, sizeof(gLinkSioOutbox));
    DmaWait(3);
    DmaFill32(3, 0, gLinkSioInbox, sizeof(gLinkSioInbox));
    DmaWait(3);
    gLinkSioStatus = 0;
    gLinkSioActive = FALSE;

    LinkSio_Setup(0);

    gGbPlayerRumbleCommand = 0;
    gGbPlayerRumbleScript = 0;
    gGbPlayerRumbleFramesLeft = 0;
}

void Core_RunFrameLoop(void)
{
    while (TRUE)
    {
        if (Platform_ConsumeSoftResetRequest()) {
            TASKS_DESTROY_EVERY();
            ModBosses_OnStageUnload();
            ModObjects_OnStageUnload();
            ModStageFx_OnStageUnload();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            if (Platform_ConsumeApplyModsRequest()) {
                /* Reset Game: the mods are applied with no stage and no sound running, before the
                 * game starts again (LUA_MOD_PLAN.md 0.0 rule 10). */
                m4aMPlayAllStop();
                ModLoader_Reload();
            }
            OverlayMenu_Init();
            VideoConfig_SetInGameplayStage(FALSE);
            Core_BootEngine();
            Game_BootInit();
            continue;
        }
        if (Platform_ConsumeReturnToTitleRequest()) {
            m4aMPlayAllStop();
            TASKS_DESTROY_EVERY();
            ModBosses_OnStageUnload();
            ModObjects_OnStageUnload();
            ModStageFx_OnStageUnload();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            DmaStop(0);
            DmaStop(1);
            DmaStop(2);
            DmaStop(3);
            gHBlankDmaDest = NULL;
            gHBlankDmaBytes = 0;
            gHBlankQueueCount = 0;
            gHBlankActiveCount = 0;
            gVBlankQueueCount = 0;
            gVBlankActiveCount = 0;
            gVCountCompare = 0;
            gCoreFlags &= ~(SYS_FLAG_HBLANK_BUFFER_COPY | SYS_FLAG_HBLANK_HOOKS_ON | SYS_FLAG_VBLANK_HOOKS_ON | SYS_FLAG_GAME_PAUSED
                        | FLAGS_PALETTE_FILTER_BG | FLAGS_PALETTE_FILTER_OBJ);
            gStageData.paletteMode = COLOR_MODE_GBA;
            PaletteFilter_ResetRgbMap();
            gSpriteUnderwaterNow = FALSE;
            memset(gBgPictureLayers, 0, sizeof(gBgPictureLayers));
            memset(gWindowRegs, 0, sizeof(gWindowRegs));
            memset(&gBlendRegs, 0, sizeof(gBlendRegs));
            gStageData.bossTask = NULL;
            gStageData.taskStageController = NULL;
            gStageData.entitiesTask = NULL;
            gStageData.cheeseTask = NULL;
            gStageData.afterImageTask = NULL;
            gStageData.taskPauseMenu = NULL;
            gStageData.taskStageUi = NULL;
            gStageData.taskVsMosaic = NULL;
            OverlayMenu_Init();
            OverlayMenu_SetPauseMenuActive(FALSE);
            VideoConfig_SetInGameplayStage(FALSE);
            VideoConfig_SetForceNativeViewport(FALSE);
    VideoConfig_SetInSpecialStage(FALSE);
            Game_StartTitle();
            continue;
        }
        gSoundTickPending = FALSE;
        if (gCoreFlags & FLAGS_REQUEST_SLEEP_MODE) {
            Core_EnterSleepMode();
        }

        if (gVBlankResumeStage == VBLANK_STAGE_COMPLETE) {
            Core_PollInput();

            if (gLinkSioActive) {
                gLinkSioStatus = LinkSio_Poll(&gLinkSioOutbox, gLinkSioInbox, 0);
            }
            else if ((gCoreFlags & (SYS_FLAG_GB_PLAYER_HOST | FLAGS_PALETTE_FILTER_BG)) == SYS_FLAG_GB_PLAYER_HOST) {
                GbPlayer_UpdateFrame();
            }

            Tasks_RunAll();
            ModSprite_UpdateInstances();
            ModSprite_AnswerLookMaps();
        }

        gCoreFlagsLatched = gCoreFlags;
        VBlankIntrWait();

        gAffineSlotNext = 0;
        if (gCoreFlags & FLAGS_NO_DMA_NO_SOUND) {
            Core_PushScreenStateCpu();

            if (!(gCoreFlags & SYS_FLAG_GAME_PAUSED)) {
                Core_ResetFrameStateCpu();
            }
        } else
        {
            Core_PushScreenStateDma();

            if (!(gCoreFlags & SYS_FLAG_GAME_PAUSED)) {
                Core_ResetFrameStateDma();
            }
        }

        ModEvent_Pause((gCoreFlags & SYS_FLAG_GAME_PAUSED) != 0);
        if (gCoreFlags & SYS_FLAG_GAME_PAUSED) {
            gCoreFlags |= FLAGS_PAUSE_LATCHED;
        } else {
            gCoreFlags &= ~FLAGS_PAUSE_LATCHED;
        }
        if (!(gCoreFlags & FLAGS_NO_DMA_NO_SOUND)) {
            m4aSoundMain();
        }

        // Wait for vblank to finish
        while (REG_DISPSTAT & DISPSTAT_VBLANK)
            ;
    };
}

void Core_PushScreenStateDma(void)
{
    u8 i, j = 0;
    REG_DISPCNT = gDisplayControl;
    DmaCopy32(3, gBgControlRegs, (void *)REG_ADDR_BG0CNT, sizeof(gBgControlRegs));

    if (gCoreFlags & SYS_FLAG_BG_PAL_DIRTY) {
        DmaCopy32(3, gBgPaletteShadow, (void *)BG_PLTT, BG_PLTT_SIZE);
        gCoreFlags ^= SYS_FLAG_BG_PAL_DIRTY;
    }

    if (gCoreFlags & SYS_FLAG_OBJ_PAL_DIRTY) {
        /* the sprites' own colours again above any water line (color_store.h) */
        gSpriteUnderwaterNow = FALSE;
        gCoreFlags ^= SYS_FLAG_OBJ_PAL_DIRTY;
    }

    DmaCopy32(3, gWindowRegs, (void *)REG_ADDR_WIN0H, sizeof(gWindowRegs));
    DmaCopy16(3, &gBlendRegs, (void *)REG_ADDR_BLDCNT, 6);
    DmaCopy16(3, gBgScrollShadow, (void *)REG_ADDR_BG0HOFS, sizeof(gBgScrollShadow));
    DmaCopy32(3, &gBgAffineParams, (void *)REG_ADDR_BG2PA, sizeof(gBgAffineParams));

    if (gCoreFlags & SYS_FLAG_HBLANK_HOOKS_ON) {
        REG_IE |= INTR_FLAG_HBLANK;
        DmaFill32(3, 0, gHBlankActive, sizeof(gHBlankActive));
        if (gHBlankQueueCount != 0) {
            DmaCopy32(3, gHBlankQueue, gHBlankActive, gHBlankQueueCount * sizeof(HBlankHandler));
        }
        gHBlankActiveCount = gHBlankQueueCount;
    } else {
        REG_IE &= ~INTR_FLAG_HBLANK;
        gHBlankActiveCount = 0;
    }

    if (gCoreFlags & SYS_FLAG_HBLANK_BUFFER_COPY) {

        DmaCopy16(3, gHBlankScrollFront, gHBlankDmaDest, gHBlankDmaBytes);
    }

    if (gVBlankResumeStage == VBLANK_STAGE_COMPLETE) {
        SpriteOam_FlushOrdered();
        DmaCopy16(3, gOamShadow + (OAM_ENTRY_COUNT / 4) * 0, (void *)OAM + (OAM_ENTRY_COUNT * (OAM_DATA_SIZE_AFFINE / 4) * 0),
                  OAM_SIZE / 4);
        DmaCopy16(3, gOamShadow + (OAM_ENTRY_COUNT / 4) * 1, (void *)OAM + (OAM_ENTRY_COUNT * (OAM_DATA_SIZE_AFFINE / 4) * 1),
                  OAM_SIZE / 4);
        DmaCopy16(3, gOamShadow + (OAM_ENTRY_COUNT / 4) * 2, (void *)OAM + (OAM_ENTRY_COUNT * (OAM_DATA_SIZE_AFFINE / 4) * 2),
                  OAM_SIZE / 4);
        DmaCopy16(3, gOamShadow + (OAM_ENTRY_COUNT / 4) * 3, (void *)OAM + (OAM_ENTRY_COUNT * (OAM_DATA_SIZE_AFFINE / 4) * 3),
                  OAM_SIZE / 4);
        memcpy(gOamHwExtX, gOamBufferExtX, sizeof(gOamHwExtX));
        memcpy(gOamHwExtY, gOamBufferExtY, sizeof(gOamHwExtY));
        memcpy(gOamHwExtFlags, gOamBufferExtFlags, sizeof(gOamHwExtFlags));
        memcpy(gOamHwExtPic, gOamBufferExtPic, sizeof(gOamHwExtPic));
    }

    for (i = 0; i < gVBlankActiveCount; i++) {
        if (gVBlankActive[i] != NULL)
        {
            gVBlankActive[i]();
        }
    }

    if (gCoreFlags & SYS_FLAG_VBLANK_HOOKS_ON) {
        DmaFill32(3, 0, gVBlankActive, sizeof(gVBlankActive));
        if (gVBlankQueueCount != 0) {
            DmaCopy32(3, gVBlankQueue, gVBlankActive, gVBlankQueueCount * sizeof(IrqHandler));
        }
        gVBlankActiveCount = gVBlankQueueCount;
    } else {
        gVBlankActiveCount = 0;
    }

    j = gVBlankResumeStage;
    if (j == VBLANK_STAGE_COMPLETE) {
        j = 0;
    }

    gVBlankResumeStage = VBLANK_STAGE_COMPLETE;

    // TEMP/HACK: Always call all funcs
    //            Remove #if when all kVBlankStages match
    j = 0;

    for (; j < ARRAY_COUNT(kVBlankStages); j++) {
        // TEMP/HACK
        kVBlankStages[j]();
    }
}

void Core_ResetFrameStateDma(void)
{
    gHBlankQueueCount = 0;

    gCoreFlags &= ~SYS_FLAG_HBLANK_HOOKS_ON;
    if (!(gCoreFlags & FLAGS_FREEZE_HBLANK_BUFFERS)) {
        if (gHBlankScrollFront == gHBlankScrollBuffers[0]) {
            gHBlankScrollFront = gHBlankScrollBuffers[1];
            gHBlankScrollBack = gHBlankScrollBuffers[0];
        } else {
            gHBlankScrollFront = gHBlankScrollBuffers[0];
            gHBlankScrollBack = gHBlankScrollBuffers[1];
        }
    }
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    DmaFill16(3, 0x200, gOamShadow + (OAM_ENTRY_COUNT / 4) * 0, OAM_SIZE / 4);
    DmaFill16(3, 0x200, gOamShadow + (OAM_ENTRY_COUNT / 4) * 1, OAM_SIZE / 4);
    DmaFill16(3, 0x200, gOamShadow + (OAM_ENTRY_COUNT / 4) * 2, OAM_SIZE / 4);
    DmaFill16(3, 0x200, gOamShadow + (OAM_ENTRY_COUNT / 4) * 3, OAM_SIZE / 4);
    memset(gOamBufferExtFlags, 0, sizeof(gOamBufferExtFlags));

    gVBlankQueueCount = 0;
    gCoreFlags &= ~SYS_FLAG_VBLANK_HOOKS_ON;
}

void Core_PushScreenStateCpu(void)
{
    u8 i, j = 0;
    REG_DISPCNT = gDisplayControl;
    CpuCopy32(gBgControlRegs, (void *)REG_ADDR_BG0CNT, sizeof(gBgControlRegs));

    if (gCoreFlags & SYS_FLAG_BG_PAL_DIRTY) {
        CpuFastCopy(gBgPaletteShadow, (void *)BG_PLTT, BG_PLTT_SIZE);
        gCoreFlags ^= SYS_FLAG_BG_PAL_DIRTY;
    }

    if (gCoreFlags & SYS_FLAG_OBJ_PAL_DIRTY) {
        gSpriteUnderwaterNow = FALSE;
        gCoreFlags ^= SYS_FLAG_OBJ_PAL_DIRTY;
    }

    CpuCopy32(gWindowRegs, (void *)REG_ADDR_WIN0H, sizeof(gWindowRegs));
    CpuCopy16(&gBlendRegs, (void *)REG_ADDR_BLDCNT, 6);
    CpuCopy16(gBgScrollShadow, (void *)REG_ADDR_BG0HOFS, sizeof(gBgScrollShadow));
    CpuCopy32(&gBgAffineParams, (void *)REG_ADDR_BG2PA, sizeof(gBgAffineParams));

    if (gCoreFlags & SYS_FLAG_HBLANK_HOOKS_ON) {
        REG_IE |= INTR_FLAG_HBLANK;
        CpuFastFill(NULL, gHBlankActive, sizeof(gHBlankActive));
        if (gHBlankQueueCount != 0) {
            memcpy(gHBlankActive, gHBlankQueue, (size_t)gHBlankQueueCount * sizeof(gHBlankQueue[0]));
        }
        gHBlankActiveCount = gHBlankQueueCount;
    } else {
        REG_IE &= ~INTR_FLAG_HBLANK;
        gHBlankActiveCount = 0;
    }

    if (gCoreFlags & SYS_FLAG_HBLANK_BUFFER_COPY) {
        CpuCopy16(gHBlankScrollFront, gHBlankDmaDest, gHBlankDmaBytes);
    }

    if (gVBlankResumeStage == VBLANK_STAGE_COMPLETE) {
        SpriteOam_FlushOrdered();
        CpuFastCopy(gOamShadow, (void *)OAM, OAM_SIZE);
        memcpy(gOamHwExtX, gOamBufferExtX, sizeof(gOamHwExtX));
        memcpy(gOamHwExtY, gOamBufferExtY, sizeof(gOamHwExtY));
        memcpy(gOamHwExtFlags, gOamBufferExtFlags, sizeof(gOamHwExtFlags));
        memcpy(gOamHwExtPic, gOamBufferExtPic, sizeof(gOamHwExtPic));
    }

    for (i = 0; i < gVBlankActiveCount; i++) {
        if (gVBlankActive[i] != NULL) {
            gVBlankActive[i]();
        }
    }

    if (gCoreFlags & 0x10) {
        CpuFastFill(NULL, gVBlankActive, sizeof(gVBlankActive));
        if (gVBlankQueueCount != 0) {
            memcpy(gVBlankActive, gVBlankQueue, (size_t)gVBlankQueueCount * sizeof(gVBlankQueue[0]));
        }
        gVBlankActiveCount = gVBlankQueueCount;
    } else {
        gVBlankActiveCount = 0;
    }

    j = gVBlankResumeStage;
    if (j == VBLANK_STAGE_COMPLETE) {
        j = 0;
    }

    gVBlankResumeStage = VBLANK_STAGE_COMPLETE;
    for (; j < ARRAY_COUNT(kVBlankStages); j++) {
        if (kVBlankStages[j]() == FALSE) {
            gVBlankResumeStage = j;
            break;
        }
    }
}

void Core_HandleVBlank(void)
{
    u16 keys;
    DmaStop(0);
    m4aSoundVSync();
    INTR_CHECK |= 1;
    gSoundTickPending = TRUE;

    if (gCoreFlagsLatched & SYS_FLAG_HBLANK_BUFFER_COPY) {
        REG_IE |= INTR_FLAG_HBLANK;
        DmaWait(0);

        DmaCopy16(0, gHBlankScrollFront, gHBlankDmaDest, gHBlankDmaBytes);
        DmaSet(0, gHBlankScrollFront + gHBlankDmaBytes, gHBlankDmaDest,
               ((DMA_ENABLE | DMA_START_HBLANK | DMA_REPEAT | DMA_DEST_RELOAD) << 16) | (gHBlankDmaBytes >> 1));

    } else if (gHBlankDmaDest) {
        REG_IE &= ~INTR_FLAG_HBLANK;
        gHBlankDmaDest = NULL;
    }

    if (gCoreFlagsLatched & FLAGS_ENABLE_VCOUNT_INTR) {
        REG_DISPSTAT |= DISPSTAT_VCOUNT_INTR;
        REG_DISPSTAT &= 0xff;
        REG_DISPSTAT |= (gVCountIntrLine & 0xff) << 8;
        gVCountCompare = gVCountIntrLine;
        REG_DISPSTAT &= ~DISPSTAT_VCOUNT;
        REG_DISPSTAT |= DISPSTAT_VCOUNT_INTR;
        REG_IE |= INTR_FLAG_VCOUNT;
    } else {
        REG_DISPSTAT &= ~DISPSTAT_VCOUNT;
        REG_DISPSTAT &= ~DISPSTAT_VCOUNT_INTR;
        REG_IE &= ~INTR_FLAG_VCOUNT;
        gVCountCompare = 0;
    }

    if (!(gCoreFlagsLatched & FLAGS_BLOCK_SOFT_RESET)) {
        keys = ~REG_KEYINPUT & (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON);
        if (keys == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
            gCoreFlags |= FLAGS_BLOCK_SOFT_RESET;
            REG_IE = 0;
            REG_IME = 0;
            REG_DISPSTAT = DISPCNT_MODE_0;
            gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
            DmaStop(0);
            DmaStop(1);
            DmaStop(2);
            DmaStop(3);
            gHeldKeys = keys;
            SoftReset(0x20);
        }
    }

    gFrameCounter++;
    REG_IF = INTR_FLAG_VBLANK;
}

// TODO: Fix Core_FlushGraphicsCopyQueue so no need to cast
struct CoreCopyJob {
    uintptr_t src;
    uintptr_t dstAddr;
    u16 byteCount;
};

#define GFX_COPY_SLICE_BYTES 1024

bool32 Core_FlushGraphicsCopyQueue(void)
{
    u32 offset;
    struct GfxCopyDesc *graphics;

    while (gGfxUploadQueueRead != gGfxUploadQueueWrite) {
        graphics = (void *)&gGfxUploadQueue[gGfxUploadQueueRead];

        if (graphics->byteCount != 0) {
            if ((void *)graphics->src == NULL || (uintptr_t)graphics->dstAddr < 0x10000u) {
                graphics->byteCount = 0;
            }
            for (offset = 0; graphics->byteCount > 0; offset += GFX_COPY_SLICE_BYTES) {
                if (graphics->byteCount > GFX_COPY_SLICE_BYTES) {
                    if ((graphics->src != 0) && (graphics->dstAddr != 0))
                    {
#if (RENDERER == RENDERER_SOFTWARE)
                        DmaCopy16(3, (void *)(graphics->src + offset), (void *)(graphics->dstAddr + offset), GFX_COPY_SLICE_BYTES);
#endif
                        graphics->byteCount -= GFX_COPY_SLICE_BYTES;
                    }
                    else {
                        graphics->byteCount = 0;
                    }
                } else {
                    if ((graphics->src != 0) && (graphics->dstAddr != 0))
                    {
#if (RENDERER == RENDERER_SOFTWARE)
                        DmaCopy16(3, (void *)(graphics->src + offset), (void *)(graphics->dstAddr + offset), graphics->byteCount);
#endif
                    }
                    graphics->byteCount = 0;
                }
            }
        }

        VRAM_COPY_CURSOR_ADVANCE(gGfxUploadQueueRead);

        // TODO: Once REG_DISPSTAT gets set correctly, and all graphics functions match, remove this #if.
        //       Otherwise graphics will not get copied properly.
    }

    return TRUE;
}

void Core_PollInput(void)
{
    s8 i;
    u8 *repeatKeyCounters = gKeyRepeatCountdown, *firstIntervals = gKeyRepeatInitialDelay,
       *continuedHoldIntervals = gKeyRepeatHoldDelay;

    gHeldKeys = (~REG_KEYINPUT & KEYS_MASK);

    // My guess is that whilst the input recorder
    // is running we still want to know the actual
    // input. For example; to be able to know when
    // to exit the demo
    gHeldKeysRaw = gHeldKeys;

    if (gInputTapeState.mode == INPUT_TAPE_WRITING) {
        InputTape_Append(gHeldKeys);
    } else if (gInputTapeState.mode == INPUT_TAPE_READING) {
        gHeldKeys = InputTape_ReadNext();
    }

    gHeldKeys = ModInput_Process(gHeldKeys);

    gKeysDown = (gHeldKeys ^ gHeldKeysPrev) & gHeldKeys;
    gKeysUp = (gHeldKeys ^ gHeldKeysPrev) & gHeldKeysPrev;
    gHeldKeysPrev = gHeldKeys;

    // Repeated keys will be the currently pressed keys
    gKeysAutoRepeat = gKeysDown;

    // Calculate the next repeated state for every key
    for (i = 0; i < 10; i++) {
        if (!BIT_EXTRACT(gHeldKeys, i)) {
            // If a key is not pressed, reset its counter
            // to the settings for that key's
            // first repeat interval
            repeatKeyCounters[i] = firstIntervals[i];
        } else if (repeatKeyCounters[i] > 0) {
            // If the key is not yet ready to be repeated
            // continue to wait
            repeatKeyCounters[i]--;
        } else {
            // If the key is ready to be repeated,
            // add the key to the repeated keys
            gKeysAutoRepeat |= 1 << i;
            // And reset its counter to the settings
            // for continued hold interval
            repeatKeyCounters[i] = continuedHoldIntervals[i];
        }
    }
}

void Core_EnterSleepMode(void)
{
    volatile u16 savedDispCnt;
    volatile u16 savedIe;
    volatile u32 savedFlagsPreVBlank;
    volatile u16 savedDispStat;

    m4aMPlayAllStop();
    m4aSoundVSyncOff();
    savedFlagsPreVBlank = gCoreFlagsLatched;
    gCoreFlagsLatched |= 0x8000;
    savedDispCnt = REG_DISPCNT;
    savedDispStat = REG_DISPSTAT;
    REG_DISPCNT = 0x80U;
    REG_KEYCNT = 0x8304;
    REG_IME = 0;
    REG_DISPSTAT = 0;
    savedIe = REG_IE;
    REG_IE = INTR_FLAG_KEYPAD;
    REG_IE |= INTR_FLAG_GAMEPAK;
    REG_IME = 1;
    SoundBiasReset();
    Stop();
    SoundBiasSet();
    REG_IME = 0;
    REG_IE = savedIe;
    REG_IME = 1;
    REG_DISPSTAT = savedDispStat;
    VBlankIntrWait();
    REG_DISPCNT = savedDispCnt;
    gCoreFlagsLatched = savedFlagsPreVBlank;
    gCoreFlags &= ~FLAGS_REQUEST_SLEEP_MODE;
    m4aSoundVSyncOn();
}

static void Core_RunHBlankHandlers(void)
{
    u8 i;
    int_vcount vcount = *(volatile int_vcount *)&REG_VCOUNT;

    if (vcount < DISPLAY_HEIGHT) {
        for (i = 0; i < gHBlankActiveCount; i++) {
            gHBlankActive[i](vcount);
        }
    }

    REG_IF = INTR_FLAG_HBLANK;
}

static void Core_AckVCountIrq(void) { REG_IF = INTR_FLAG_VCOUNT; }
static void Core_AckDma0Irq(void) { REG_IF = INTR_FLAG_DMA0; }
static void Core_AckDma1Irq(void) { REG_IF = INTR_FLAG_DMA1; }
static void Core_AckDma2Irq(void) { REG_IF = INTR_FLAG_DMA2; }
static void Core_AckDma3Irq(void) { REG_IF = INTR_FLAG_DMA3; }
static void Core_AckTimer0Irq(void) { REG_IF = INTR_FLAG_TIMER0; }
static void Core_AckTimer1Irq(void) { REG_IF = INTR_FLAG_TIMER1; }
static void Core_AckTimer2Irq(void) { REG_IF = INTR_FLAG_TIMER2; }
static void Core_AckTimer3Irq(void) { REG_IF = INTR_FLAG_TIMER3; }
static void Core_AckKeypadIrq(void) { REG_IF = INTR_FLAG_KEYPAD; }
static void Core_AckGamepakIrq(void) { REG_IF = INTR_FLAG_GAMEPAK; }
static void Core_NoOp(void) { }

static void Core_ResetFrameStateCpu(void)
{
    gHBlankQueueCount = 0;

    gCoreFlags &= ~SYS_FLAG_HBLANK_HOOKS_ON;
    if (!(gCoreFlags & FLAGS_FREEZE_HBLANK_BUFFERS)) {
        if (gHBlankScrollFront == gHBlankScrollBuffers) {
            gHBlankScrollFront = &gHBlankScrollBuffers[1];
            gHBlankScrollBack = &gHBlankScrollBuffers[0];
        } else {
            gHBlankScrollFront = &gHBlankScrollBuffers[0];
            gHBlankScrollBack = &gHBlankScrollBuffers[1];
        }
    }
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    CpuFastFill(0x200, gOamShadow, sizeof(gOamShadow));
    memset(gOamBufferExtFlags, 0, sizeof(gOamBufferExtFlags));
    gVBlankQueueCount = 0;
    gCoreFlags &= ~SYS_FLAG_VBLANK_HOOKS_ON;
}
