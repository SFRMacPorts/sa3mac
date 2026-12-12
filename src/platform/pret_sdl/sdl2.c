#include <assert.h>
#include <dlfcn.h>
#include <png.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
#endif

#include <SDL.h>

#include "global.h"
#include "core.h"
#include "code_0_1.h"
#include "malloc_vram.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "constants/zones.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/water_effects.h"
#include "game/special_stage.h"
#include "game/sa3/bosses/gemerl.h"
#include "task.h"
#include "multi_sio.h"
#include "gba/defines.h"
#include "gba/io_reg.h"
#include "gba/types.h"
#include "lib/agb_flash/flash_internal.h"
#include "platform/shared/dma.h"
#include "platform/shared/input.h"
#include "platform/shared/input_config.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/overlay_menu.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/settings.h"
#include "platform/shared/video_config.h"

#if ENABLE_AUDIO
#include "platform/shared/audio/cgb_audio.h"
#endif

#ifndef TILE_WIDTH
#define TILE_WIDTH 8
#endif

extern IntrFunc gIntrTable[16];
extern void Player_800D944(Player *);

#if 0
extern u16 INTR_CHECK;
extern void *INTR_VECTOR;
extern unsigned char REG_BASE[0x400];
extern unsigned char PLTT[PLTT_SIZE];
extern unsigned char VRAM_[VRAM_SIZE];
extern unsigned char OAM[OAM_SIZE];
extern unsigned char FLASH_BASE[131072];
#endif
extern uint8_t EWRAM_START[EWRAM_SIZE];
extern uint8_t IWRAM_START[IWRAM_SIZE];
// TODO: REG_BASE needs to be u8, because of the address macro definitions
extern uint8_t REG_BASE[IO_SIZE];
extern uint16_t PLTT[PLTT_SIZE / sizeof(uint16_t)];
extern uint8_t VRAM[VRAM_SIZE];
extern uint8_t OAM[OAM_SIZE];
extern uint8_t FLASH_BASE[FLASH_ROM_SIZE_1M * SECTORS_PER_BANK];
ALIGNED(256) uint16_t gameImage[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint16_t hudImage[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint16_t bgImage[BG_NATIVE_WIDTH * BG_NATIVE_HEIGHT];
static ALIGNED(256) uint32_t sWorldRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sHudRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sBgRgba[BG_NATIVE_WIDTH * BG_NATIVE_HEIGHT];
static uint16_t sWorldAdditiveColor[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static uint16_t sWorldAdditiveBldAlpha[MAX_DISPLAY_HEIGHT];
#if ENABLE_VRAM_VIEW
#define VRAM_VIEW_WIDTH  (32 * TILE_WIDTH)
#define VRAM_VIEW_HEIGHT (((VRAM_SIZE / TILE_SIZE_4BPP) / 32) * TILE_WIDTH)
uint16_t vramBuffer[VRAM_VIEW_WIDTH * VRAM_VIEW_HEIGHT];
uint8_t vramPalIdBuffer[(VRAM_VIEW_WIDTH / TILE_WIDTH) * (VRAM_VIEW_HEIGHT / TILE_WIDTH)];
#endif

struct scanlineData {
    uint16_t layers[4][MAX_DISPLAY_WIDTH];
    uint16_t spriteLayers[4][MAX_DISPLAY_WIDTH];
    uint8_t spriteAlpha[4][MAX_DISPLAY_WIDTH];
    uint16_t bgcnts[4];
    uint16_t winMask[MAX_DISPLAY_WIDTH];
    // priority bookkeeping
    char bgtoprio[4]; // background to priority
    char prioritySortedBgs[4][4];
    char prioritySortedBgsCount[4];
};

struct bgPriority {
    char priority;
    char subPriority;
};

SDL_Window *sdlWindow;
SDL_Renderer *sdlRenderer;
SDL_Texture *sdlTexture;
static SDL_Texture *sdlHudTexture = NULL;
static SDL_Texture *sdlBgTexture = NULL;
static bool sHasSeparateBg = false;
#if ENABLE_VRAM_VIEW
SDL_Window *vramWindow;
SDL_Renderer *vramRenderer;
SDL_Texture *vramTexture;
#endif
#define INITIAL_VIDEO_SCALE 2
unsigned int videoScale = INITIAL_VIDEO_SCALE;
unsigned int preFullscreenVideoScale = INITIAL_VIDEO_SCALE;

static SDL_AudioDeviceID sAudioDevice = 0;
extern u32 fullScreenFlags;

bool speedUp = false;
bool videoScaleChanged = false;
bool isRunning = true;
bool paused = false;
bool stepOneFrame = false;
bool headless = false;
static bool sHeadlessRender = false;
static bool sHeadlessTestVideo = false;
static bool sHeadlessTestZoom = false;
static bool sHeadlessTestFixes = false;
static bool sHeadlessTestInput = false;
static bool sHeadlessTestMods = false;
static bool sHeadlessTestBosses = false;
static bool sHeadlessTestSpecial = false;
static int sLastVCountWaterLine = -1;
static bool sHeadlessDiag = false;
static int sHeadlessScript = 0;
static int sHeadlessDumpEvery = 0;
static const char *sHeadlessDumpDir = NULL;
static int sHeadlessMaxFrames = 0;
static int sHeadlessFrameCount = 0;

static u16 sTexWidth = 0;
static u16 sTexHeight = 0;
static u16 sHudTexWidth = 0;
static u16 sHudTexHeight = 0;
static u16 sLogicalW = 0;
static u16 sLogicalH = 0;
static bool sHasHudOverlay = false;

double lastGameTime = 0;
double curGameTime = 0;
double fixedTimestep = 1.0 / 60.0; // 16.666667ms
double timeScale = 1.0;
double accumulator = 0.0;

static FILE *sSaveFile = NULL;

static void ReadSaveFile(const char *path);
static void StoreSaveFile(void);
static void CloseSaveFile(void);

extern void AgbMain(void);
static volatile bool32 sSoftResetRequested = FALSE;

void Platform_RequestSoftReset(void) { sSoftResetRequested = TRUE; }

bool32 Platform_ConsumeSoftResetRequest(void)
{
    if (!sSoftResetRequested) {
        return FALSE;
    }
    sSoftResetRequested = FALSE;
    if (sAudioDevice != 0) {
        SDL_ClearQueuedAudio(sAudioDevice);
    }
    StoreSaveFile();
    Input_ClearTransientState();
    gInput = 0;
    gPrevInput = 0;
    gPressedKeys = 0;
    gReleasedKeys = 0;
    gRepeatedKeys = 0;
    REG_KEYINPUT = KEYS_MASK;
    REG_RCNT = 0x8000;
    return TRUE;
}

static volatile bool32 sReturnToTitleRequested = FALSE;

void Platform_RequestReturnToTitle(void)
{
    paused = false;
    stepOneFrame = false;
    sReturnToTitleRequested = TRUE;
}

bool32 Platform_ConsumeReturnToTitleRequest(void)
{
    if (!sReturnToTitleRequested) {
        return FALSE;
    }
    sReturnToTitleRequested = FALSE;
    paused = false;
    stepOneFrame = false;
    if (sAudioDevice != 0) {
        SDL_ClearQueuedAudio(sAudioDevice);
    }
    StoreSaveFile();
    Input_ClearTransientState();
    Input_SuppressButtonsUntilReleased(A_BUTTON | B_BUTTON | START_BUTTON | SELECT_BUTTON);
    gInput = 0;
    gPrevInput = 0;
    gPressedKeys = 0;
    gReleasedKeys = 0;
    gRepeatedKeys = 0;
    REG_KEYINPUT = KEYS_MASK;
    return TRUE;
}

void DoSoftReset(void) { Platform_RequestSoftReset(); }

void ProcessSDLEvents(void);
void VDraw(SDL_Texture *texture);
void VramDraw(SDL_Texture *texture);

static void UpdateInternalClock(void);

u16 Platform_GetKeyInput(void);

#ifdef _WIN32
void *Platform_malloc(size_t numBytes) { return HeapAlloc(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS | HEAP_ZERO_MEMORY, numBytes); }
void Platform_free(void *ptr) { HeapFree(GetProcessHeap(), 0, ptr); }
void *Platform_realloc(void *ptr, size_t numBytes)
{
    return HeapReAlloc(GetProcessHeap(), HEAP_GENERATE_EXCEPTIONS | HEAP_ZERO_MEMORY, ptr, numBytes);
}
#endif

static void Platform_SyncVideoSurface(void)
{
    if (sdlRenderer == NULL) {
        return;
    }

    if (sdlTexture == NULL || sTexWidth != gDisplayWidth || sTexHeight != gDisplayHeight) {
        if (sdlTexture != NULL) {
            SDL_DestroyTexture(sdlTexture);
        }
        sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, gDisplayWidth,
                                       gDisplayHeight);
        if (sdlTexture == NULL) {
            fprintf(stderr, "Texture could not be created! SDL_Error: %s\n", SDL_GetError());
            exit(1);
        }
        SDL_SetTextureBlendMode(sdlTexture, sHasSeparateBg ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(sdlTexture, SDL_ScaleModeNearest);
#endif
        sTexWidth = gDisplayWidth;
        sTexHeight = gDisplayHeight;
    }

    if (sLogicalW != gBaseDisplayWidth || sLogicalH != gBaseDisplayHeight) {
        SDL_RenderSetLogicalSize(sdlRenderer, gBaseDisplayWidth, gBaseDisplayHeight);
        sLogicalW = gBaseDisplayWidth;
        sLogicalH = gBaseDisplayHeight;
    }

    if (sdlHudTexture == NULL || sHudTexWidth != gBaseDisplayWidth || sHudTexHeight != gBaseDisplayHeight) {
        if (sdlHudTexture != NULL) {
            SDL_DestroyTexture(sdlHudTexture);
        }
        sdlHudTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, gBaseDisplayWidth,
                                          gBaseDisplayHeight);
        if (sdlHudTexture != NULL) {
            SDL_SetTextureBlendMode(sdlHudTexture, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
            SDL_SetTextureScaleMode(sdlHudTexture, SDL_ScaleModeNearest);
#endif
            sHudTexWidth = gBaseDisplayWidth;
            sHudTexHeight = gBaseDisplayHeight;
        }
    }

    if (sdlBgTexture == NULL) {
        sdlBgTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, BG_NATIVE_WIDTH,
                                         BG_NATIVE_HEIGHT);
        if (sdlBgTexture == NULL) {
            fprintf(stderr, "BG Texture could not be created! SDL_Error: %s\n", SDL_GetError());
            exit(1);
        }
        SDL_SetTextureBlendMode(sdlBgTexture, SDL_BLENDMODE_NONE);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(sdlBgTexture, SDL_ScaleModeNearest);
#endif
    }

    gVideoConfigDirty = FALSE;
}

static void Platform_GetWorldDstRect(SDL_Rect *outRect)
{
    if (!gInGameplayStage && gMenuPillarbox && (gBaseDisplayWidth != gDisplayWidth || gBaseDisplayHeight != gDisplayHeight)
        && gDisplayHeight > 0) {
        int dstH = gBaseDisplayHeight;
        int dstW = (int)(((long long)dstH * (long long)gDisplayWidth + (gDisplayHeight / 2)) / gDisplayHeight);
        if (dstW > gBaseDisplayWidth) {
            dstW = gBaseDisplayWidth;
            dstH = (int)(((long long)dstW * (long long)gDisplayHeight + (gDisplayWidth / 2)) / gDisplayWidth);
        }
        outRect->x = (gBaseDisplayWidth - dstW) / 2;
        outRect->y = (gBaseDisplayHeight - dstH) / 2;
        outRect->w = dstW;
        outRect->h = dstH;
    } else {
        outRect->x = 0;
        outRect->y = 0;
        outRect->w = gBaseDisplayWidth;
        outRect->h = gBaseDisplayHeight;
    }
}

int main(int argc, char **argv)
{
    const char *headlessEnv = getenv("HEADLESS");

    if (headlessEnv && strcmp(headlessEnv, "true") == 0) {
        headless = true;
    }

    const char *headlessRenderEnv = getenv("HEADLESS_RENDER");
    if (headlessRenderEnv && strcmp(headlessRenderEnv, "true") == 0) {
        sHeadlessRender = true;
    }

    const char *headlessFramesEnv = getenv("HEADLESS_FRAMES");
    if (headlessFramesEnv && headlessFramesEnv[0] != '\0') {
        sHeadlessMaxFrames = atoi(headlessFramesEnv);
    }

    const char *headlessVideoEnv = getenv("HEADLESS_TEST_VIDEO");
    if (headlessVideoEnv && strcmp(headlessVideoEnv, "1") == 0) {
        sHeadlessTestVideo = true;
    }

    const char *headlessZoomEnv = getenv("HEADLESS_TEST_ZOOM");
    if (headlessZoomEnv && strcmp(headlessZoomEnv, "1") == 0) {
        sHeadlessTestZoom = true;
    }

    const char *headlessFixesEnv = getenv("HEADLESS_TEST_FIXES");
    if (headlessFixesEnv && strcmp(headlessFixesEnv, "1") == 0) {
        sHeadlessTestFixes = true;
    }

    const char *headlessInputEnv = getenv("HEADLESS_TEST_INPUT");
    if (headlessInputEnv && strcmp(headlessInputEnv, "1") == 0) {
        sHeadlessTestInput = true;
    }

    const char *headlessModsEnv = getenv("HEADLESS_TEST_MODS");
    if (headlessModsEnv && strcmp(headlessModsEnv, "1") == 0) {
        sHeadlessTestMods = true;
    }

    const char *headlessBossesEnv = getenv("HEADLESS_TEST_BOSSES");
    if (headlessBossesEnv && strcmp(headlessBossesEnv, "1") == 0) {
        sHeadlessTestBosses = true;
    }

    const char *headlessSpecialEnv = getenv("HEADLESS_TEST_SPECIAL");
    if (headlessSpecialEnv && strcmp(headlessSpecialEnv, "1") == 0) {
        sHeadlessTestSpecial = true;
    }

    const char *headlessDiagEnv = getenv("HEADLESS_DIAG");
    if (headlessDiagEnv && strcmp(headlessDiagEnv, "1") == 0) {
        sHeadlessDiag = true;
    }

    const char *headlessScriptEnv = getenv("HEADLESS_SCRIPT");
    if (headlessScriptEnv && headlessScriptEnv[0] != '\0') {
        sHeadlessScript = atoi(headlessScriptEnv);
    }

    const char *headlessDumpEveryEnv = getenv("HEADLESS_DUMP_EVERY");
    if (headlessDumpEveryEnv && headlessDumpEveryEnv[0] != '\0') {
        sHeadlessDumpEvery = atoi(headlessDumpEveryEnv);
    }

    sHeadlessDumpDir = getenv("HEADLESS_DUMP_DIR");
    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
        mkdir(sHeadlessDumpDir, 0755);
        sHeadlessRender = true;
    }

    VideoConfig_Init();

    const char *parentEnv = getenv("SIO_PARENT");

    if (parentEnv && strcmp(parentEnv, "true") == 0) {
        SIO_MULTI_CNT->id = 0;
        SIO_MULTI_CNT->si = 1;
        SIO_MULTI_CNT->sd = 1;
        SIO_MULTI_CNT->enable = false;
    }

    // Open an output console on Windows
#if (defined _WIN32) && (DEBUG != 0)
    AllocConsole();
    AttachConsole(GetCurrentProcessId());
    freopen("CON", "w", stdout);
#endif

    bool portableSave = headless;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--portable-save") == 0) {
            portableSave = true;
            break;
        }
    }
    Platform_SetPortableMode(portableSave ? TRUE : FALSE);

    if (!RomLoader_Init(argc, argv)) {
        return 1;
    }

    Settings_Load();
    OverlayMenu_Init();
    ModLoader_Init();

    char savePath[1088];
    Platform_BuildPrefFilePath(savePath, sizeof(savePath), "sa3.sav");
    ReadSaveFile(savePath);

    // Prevent the multiplayer screen from being drawn ( see core.c:EngineInit() )
    REG_RCNT = 0x8000;
    REG_KEYINPUT = KEYS_MASK ^ Platform_GetKeyInput();

    if (headless) {
        // Required or it makes an infinite loop
        cgb_audio_init(48000);
        AgbMain();
        Settings_Save();
        ModLoader_Shutdown();
        StoreSaveFile();
        CloseSaveFile();
        RomLoader_Shutdown();
        return 1;
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "1");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) < 0) {
        fprintf(stderr, "SDL could not initialize! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    Input_Init();

    const char *title = "Sonic Advance 3";

    const char *winHideEnv = getenv("SA3_HIDDEN_WINDOW");
    bool hideWin = (winHideEnv && strcmp(winHideEnv, "1") == 0);
    fullScreenFlags = gUserSettings.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
    sdlWindow = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, gBaseDisplayWidth * videoScale,
                                 gBaseDisplayHeight * videoScale,
                                 (hideWin ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | SDL_WINDOW_RESIZABLE
                                     | SDL_WINDOW_ALLOW_HIGHDPI | fullScreenFlags);
    if (sdlWindow == NULL) {
        fprintf(stderr, "Window could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

#if ENABLE_VRAM_VIEW
    int mainWindowX;
    int mainWindowWidth;
    SDL_GetWindowPosition(sdlWindow, &mainWindowX, NULL);
    SDL_GetWindowSize(sdlWindow, &mainWindowWidth, NULL);
    int vramWindowX = mainWindowX + mainWindowWidth;
    u16 vramWindowWidth = VRAM_VIEW_WIDTH;
    u16 vramWindowHeight = VRAM_VIEW_HEIGHT;
    vramWindow = SDL_CreateWindow("VRAM View", vramWindowX, SDL_WINDOWPOS_CENTERED, vramWindowWidth, vramWindowHeight,
                                  SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (vramWindow == NULL) {
        fprintf(stderr, "VRAM Window could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }
#endif

    sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, gUserSettings.vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
    if (sdlRenderer == NULL) {
        fprintf(stderr, "Renderer could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

#if ENABLE_VRAM_VIEW
    vramRenderer = SDL_CreateRenderer(vramWindow, -1, SDL_RENDERER_PRESENTVSYNC);
    if (vramRenderer == NULL) {
        fprintf(stderr, "VRAM Renderer could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }
#endif

    SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);
    SDL_RenderClear(sdlRenderer);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
#if ENABLE_VRAM_VIEW
    SDL_SetRenderDrawColor(vramRenderer, 0, 0, 0, 255);
    SDL_RenderClear(vramRenderer);
    SDL_RenderSetLogicalSize(vramRenderer, vramWindowWidth, vramWindowHeight);
#endif

    Platform_SyncVideoSurface();

#if ENABLE_VRAM_VIEW
    vramTexture = SDL_CreateTexture(vramRenderer, SDL_PIXELFORMAT_ABGR1555, SDL_TEXTUREACCESS_STREAMING, vramWindowWidth, vramWindowHeight);
    if (vramTexture == NULL) {
        fprintf(stderr, "Texture could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }
#endif

#if ENABLE_AUDIO
    SDL_AudioSpec want, have;

    SDL_memset(&want, 0, sizeof(want)); /* or SDL_zero(want) */
    want.freq = 48000;
    want.format = AUDIO_F32;
    want.channels = 2;
    want.samples = 1024;
    cgb_audio_init(want.freq);

    sAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (sAudioDevice == 0) {
        SDL_Log("Failed to open audio: %s", SDL_GetError());
    } else {
        if (have.format != AUDIO_F32) /* we let this one thing change. */
            SDL_Log("We didn't get Float32 audio format.");
        SDL_PauseAudioDevice(sAudioDevice, 0);
    }
#endif

    lastGameTime = (double)SDL_GetPerformanceCounter();
    VDraw(sdlTexture);
#if ENABLE_VRAM_VIEW
    VramDraw(vramTexture);
#endif
    AgbMain();

    RomLoader_Shutdown();
    return 0;
}

bool newFrameRequested = FALSE;

// Every GBA frame we process the SDL events and render the number of times
// SDL requires us to for vsync. When we need another frame we break out of
// the loop via a return
static void DrawFrame(uint16_t *pixels);
static bool DrawHudOverlay(uint16_t *pixels, u16 hudW, u16 hudH);
static void RenderBGScanline(int bgNum, uint16_t control, uint16_t hoffs, uint16_t voffs, int lineNum, uint16_t *line,
                             unsigned int viewWidth, const uint16_t *pal);
extern u16 VramGetTotalAllocatedTiles(void);

static void RunHeadlessOam512StressCheck(void)
{
    u16 savedFree = gOamFreeIndex;
    u16 savedPaused = gOamFirstPausedIndex;
    u8 savedHwFlags[OAM_ENTRY_COUNT];
    u16 savedHwTiles[OAM_ENTRY_COUNT];
    memcpy(savedHwFlags, gOamHwExtFlags, sizeof(savedHwFlags));
    memcpy(savedHwTiles, gOamHwExtTileNum, sizeof(savedHwTiles));

    gOamFreeIndex = 0;
    DmaFill32(3, ~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DmaFill32(3, ~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));

    int allocated = 0;
    for (int k = 0; k < 300; k++) {
        OamData *slot = OamMalloc((u8)(k % 32));
        if (slot == (OamData *)iwram_end) {
            fprintf(stderr, "[OAM_TEST] OamMalloc failed unexpectedly at k=%d\n", k);
            exit(1);
        }
        slot->all.attr0 = 0;
        slot->all.attr1 = 0;
        slot->all.attr2 = 0;
        OamSetExtXY(slot, 10 + k, 20 + (k % 100));
        allocated++;
    }

    ProcessOamBuffers();
    memcpy(gOamHwExtX, gOamBufferExtX, sizeof(gOamHwExtX));
    memcpy(gOamHwExtY, gOamBufferExtY, sizeof(gOamHwExtY));
    memcpy(gOamHwExtFlags, gOamBufferExtFlags, sizeof(gOamHwExtFlags));
    memcpy(gOamHwExtTileNum, gOamBufferExtTileNum, sizeof(gOamHwExtTileNum));

    int activeCount = 0;
    for (int k = 0; k < OAM_ENTRY_COUNT; k++) {
        if (gOamHwExtFlags[k] & OAM_EXT_FLAG_HAS_XY) {
            activeCount++;
        }
    }
    if (activeCount != 300) {
        fprintf(stderr, "[OAM_TEST] Expected 300 OAM entries, got %d\n", activeCount);
        exit(1);
    }
    printf("[OAM_TEST] 512-entry sidecar OAM stress passed (allocated=%d, copied=%d)\n", allocated, activeCount);

    /* Verify expanded 4096-tile OBJ_VRAM & sidecar 16-bit OAM tileNum (>1024 tiles) */
    {
        void *vram1 = VramMalloc(600);
        void *vram2 = VramMalloc(600);
        if (vram1 == ewram_end || vram2 == ewram_end) {
            fprintf(stderr, "[VRAM_TEST] FAIL: VramMalloc exhausted early (%p, %p)\n", vram1, vram2);
            exit(1);
        }
        uintptr_t tile2 = GET_TILE_NUM(vram2);
        if (tile2 < 1024 || tile2 >= OBJ_VRAM_EXT_TILES) {
            fprintf(stderr, "[VRAM_TEST] FAIL: unexpected tile2=%lu\n", (unsigned long)tile2);
            exit(1);
        }
        OamData *slot = OamMalloc(0);
        if (slot == (OamData *)iwram_end) {
            fprintf(stderr, "[VRAM_TEST] FAIL: OamMalloc failed\n");
            exit(1);
        }
        slot->all.attr0 = 0;
        slot->all.attr1 = 0;
        slot->all.attr2 = 0x5C02; /* palette=5, priority=3, localTile=2 */
        OamSetExtXY(slot, 42, 84);
        OamAddTileOffset(slot, vram2);
        if (slot->split.paletteNum != 5 || slot->split.priority != 3) {
            fprintf(stderr, "[VRAM_TEST] FAIL: attr2 overflowed pal=%u prio=%u\n", (unsigned)slot->split.paletteNum,
                    (unsigned)slot->split.priority);
            exit(1);
        }
        ProcessOamBuffers();
        memcpy(gOamHwExtFlags, gOamBufferExtFlags, sizeof(gOamHwExtFlags));
        memcpy(gOamHwExtTileNum, gOamBufferExtTileNum, sizeof(gOamHwExtTileNum));
        if (!(gOamHwExtFlags[0] & OAM_EXT_FLAG_HAS_TILE) || !(gOamHwExtFlags[0] & OAM_EXT_FLAG_HAS_XY)
            || gOamHwExtTileNum[0] != (u16)(2u + (u32)tile2)) {
            fprintf(stderr, "[VRAM_TEST] FAIL: sidecar tile mismatch flags=0x%x tile=%u expected=%u\n", (unsigned)gOamHwExtFlags[0],
                    (unsigned)gOamHwExtTileNum[0], (unsigned)(2u + (u32)tile2));
            exit(1);
        }
        VramFree(vram2);
        VramFree(vram1);
        printf("[VRAM_TEST] 4096-tile OBJ_VRAM & sidecar OAM tileNum passed (tile2=%lu, extTile=%u)\n", (unsigned long)tile2,
               (unsigned)gOamHwExtTileNum[0]);
    }

    gOamFreeIndex = savedFree;
    gOamFirstPausedIndex = savedPaused;
    memcpy(gOamHwExtFlags, savedHwFlags, sizeof(savedHwFlags));
    memcpy(gOamHwExtTileNum, savedHwTiles, sizeof(savedHwTiles));
    memset(gOamMallocExtFlags, 0, sizeof(gOamMallocExtFlags));
    memset(gOamBufferExtFlags, 0, sizeof(gOamBufferExtFlags));
    memset(gOamMallocExtTileNum, 0, sizeof(gOamMallocExtTileNum));
    memset(gOamBufferExtTileNum, 0, sizeof(gOamBufferExtTileNum));
    DmaFill32(3, ~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DmaFill32(3, ~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
}

static inline uint32_t Bgr555ToAbgr8888(uint16_t c, uint8_t a);

static void DumpCompositeRgbaPng(const char *path, u16 w, u16 h, bool hasHudOverlay)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[DIAG] Failed to open %s\n", path);
        return;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    png_write_info(png, info);

    int bx, by, bw, bh;
    VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);

    u8 *row = (u8 *)malloc((size_t)w * 3);
    for (u16 y = 0; y < h; y++) {
        int bgY = by + (int)(((long long)y * bh) / h);
        int hudY = (gBaseDisplayHeight > 0) ? (int)(((long long)y * gBaseDisplayHeight) / h) : 0;
        if (bgY < 0)
            bgY = 0;
        if (bgY >= BG_NATIVE_HEIGHT)
            bgY = BG_NATIVE_HEIGHT - 1;
        if (hudY >= gBaseDisplayHeight)
            hudY = gBaseDisplayHeight - 1;
        for (u16 x = 0; x < w; x++) {
            if (hasHudOverlay && gBaseDisplayWidth > 0 && gBaseDisplayHeight > 0) {
                int hudX = (int)(((long long)x * gBaseDisplayWidth) / w);
                if (hudX >= gBaseDisplayWidth)
                    hudX = gBaseDisplayWidth - 1;
                uint16_t hc = hudImage[hudY * gBaseDisplayWidth + hudX];
                if (hc & 0x8000u) {
                    uint32_t r5 = hc & 0x1Fu;
                    uint32_t g5 = (hc >> 5) & 0x1Fu;
                    uint32_t b5 = (hc >> 10) & 0x1Fu;
                    row[x * 3 + 0] = (u8)((r5 << 3) | (r5 >> 2));
                    row[x * 3 + 1] = (u8)((g5 << 3) | (g5 >> 2));
                    row[x * 3 + 2] = (u8)((b5 << 3) | (b5 >> 2));
                    continue;
                }
            }
            int bgX = bx + (int)(((long long)x * bw) / w);
            if (bgX < 0)
                bgX = 0;
            if (bgX >= BG_NATIVE_WIDTH)
                bgX = BG_NATIVE_WIDTH - 1;
            uint32_t bg = sBgRgba[bgY * BG_NATIVE_WIDTH + bgX];
            uint32_t fg = sWorldRgba[y * w + x];
            uint32_t a = (fg >> 24) & 0xFFu;
            uint32_t invA = 255u - a;
            row[x * 3 + 0] = (u8)(((fg & 0xFFu) * a + (bg & 0xFFu) * invA + 127u) / 255u);
            row[x * 3 + 1] = (u8)((((fg >> 8) & 0xFFu) * a + ((bg >> 8) & 0xFFu) * invA + 127u) / 255u);
            row[x * 3 + 2] = (u8)((((fg >> 16) & 0xFFu) * a + ((bg >> 16) & 0xFFu) * invA + 127u) / 255u);
        }
        png_write_row(png, row);
    }
    free(row);
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
}

static void DumpFramePng(const char *path, const uint16_t *fb, u16 w, u16 h, bool hasHudOverlay)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[DIAG] Failed to open %s\n", path);
        return;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    png_write_info(png, info);

    u8 *row = (u8 *)malloc((size_t)w * 3);
    for (u16 y = 0; y < h; y++) {
        int hudY = (gBaseDisplayHeight > 0) ? (int)(((long long)y * gBaseDisplayHeight) / h) : 0;
        if (hudY >= gBaseDisplayHeight)
            hudY = gBaseDisplayHeight - 1;
        for (u16 x = 0; x < w; x++) {
            uint16_t c = fb[y * w + x];
            if (hasHudOverlay && gBaseDisplayWidth > 0 && gBaseDisplayHeight > 0) {
                int hudX = (int)(((long long)x * gBaseDisplayWidth) / w);
                if (hudX >= gBaseDisplayWidth)
                    hudX = gBaseDisplayWidth - 1;
                uint16_t hc = hudImage[hudY * gBaseDisplayWidth + hudX];
                if (hc & 0x8000u) {
                    c = hc;
                }
            }
            row[x * 3 + 0] = (u8)((c & 0x1F) << 3);
            row[x * 3 + 1] = (u8)(((c >> 5) & 0x1F) << 3);
            row[x * 3 + 2] = (u8)(((c >> 10) & 0x1F) << 3);
        }
        png_write_row(png, row);
    }
    free(row);
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
}

static void StepHeadlessScanlines(void)
{
    for (int i = 0; i < DISPLAY_HEIGHT; i++) {
        REG_VCOUNT = i;
        {
            u16 vcountTarget = ((REG_DISPSTAT & DISPSTAT_VCOUNT_INTR) || gVCountCompare != 0) ? gVCountCompare : ((REG_DISPSTAT >> 8) & 0xFF);
            if (vcountTarget == REG_VCOUNT) {
                REG_DISPSTAT |= DISPSTAT_VCOUNT;
                if ((REG_IME & 1) && (REG_IE & INTR_FLAG_VCOUNT) && (REG_DISPSTAT & DISPSTAT_VCOUNT_INTR)) {
                    gIntrTable[INTR_INDEX_VCOUNT]();
                }
            }
        }
        REG_DISPSTAT |= DISPSTAT_HBLANK;
        if (i + 1 < DISPLAY_HEIGHT) {
            RunDMAs(DMA_HBLANK);
        }
        if ((REG_IME & 1) && (REG_IE & INTR_FLAG_HBLANK) && (REG_DISPSTAT & DISPSTAT_HBLANK_INTR)) {
            gIntrTable[INTR_INDEX_HBLANK]();
        }
        REG_DISPSTAT &= ~DISPSTAT_HBLANK;
        REG_DISPSTAT &= ~DISPSTAT_VCOUNT;
    }
}

static void LogHeadlessDiagnostics(int frame)
{
    int nonZeroVram = 0;
    for (size_t i = 0; i < sizeof(VRAM); i++) {
        if (VRAM[i] != 0)
            nonZeroVram++;
    }
    int activeOam = 0;
    for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
        OamData *o = &((OamData *)OAM)[i];
        if (((o->split.affineMode >> 1) & 1) && !(o->split.affineMode & 1))
            continue;
        activeOam++;
    }
    fprintf(stderr,
            "[DIAG f=%d] %ux%u DISPCNT=0x%04X BGCNT=[%04X,%04X,%04X,%04X] BG0=(%d,%d) BG1=(%d,%d) BG2=(%d,%d) WIN0H=%08X WIN0V=%08X WININ=%08X WINOUT=%08X BLD=%04X/%04X/%04X VRAM_nz=%d OAM_act=%d\n",
            frame, gDisplayWidth, gDisplayHeight, (unsigned)REG_DISPCNT, (unsigned)REG_BG0CNT, (unsigned)REG_BG1CNT,
            (unsigned)REG_BG2CNT, (unsigned)REG_BG3CNT, (int)(s16)REG_BG0HOFS, (int)(s16)REG_BG0VOFS, (int)(s16)REG_BG1HOFS,
            (int)(s16)REG_BG1VOFS, (int)(s16)REG_BG2HOFS, (int)(s16)REG_BG2VOFS, (unsigned)REG_WIN0H, (unsigned)REG_WIN0V,
            (unsigned)REG_WININ, (unsigned)REG_WINOUT, (unsigned)REG_BLDCNT, (unsigned)REG_BLDALPHA, (unsigned)REG_BLDY,
            nonZeroVram, activeOam);
    fprintf(stderr, "[DIAG f=%d] BG2PA..PD=(%d,%d,%d,%d) BG2XY=(0x%X,0x%X) gInput=0x%04X REG_KEYINPUT=0x%04X\n", frame,
            (int)(s16)REG_BG2PA, (int)(s16)REG_BG2PB, (int)(s16)REG_BG2PC, (int)(s16)REG_BG2PD, (unsigned)REG_BG2X,
            (unsigned)REG_BG2Y, (unsigned)gInput, (unsigned)REG_KEYINPUT);

    for (int t = 0; t < gNumTasks && t < 8; t++) {
        struct Task *task = gTaskPtrs[t];
        if (task != NULL && task->main != NULL) {
            Dl_info dli;
            const char *sym = (dladdr((void *)task->main, &dli) && dli.dli_sname) ? dli.dli_sname : "?";
            fprintf(stderr, "  Task[%d]: main=%s pri=%u flags=%u\n", t, sym, (unsigned)task->priority, (unsigned)task->flags);
        }
    }

    int printed = 0;
    for (int i = 0; i < OAM_ENTRY_COUNT && printed < 8; i++) {
        OamData *o = &((OamData *)OAM)[i];
        if (((o->split.affineMode >> 1) & 1) && !(o->split.affineMode & 1))
            continue;
        fprintf(stderr, "  OAM[%d]: raw(%d,%d) ext(%d,%d flags=%u) sh=%u sz=%u aff=%u tile=%u pal=%u\n", i, (int)o->split.x,
                (int)o->split.y, (int)gOamHwExtX[i], (int)gOamHwExtY[i], (unsigned)gOamHwExtFlags[i], (unsigned)o->split.shape,
                (unsigned)o->split.size, (unsigned)o->split.affineMode, (unsigned)o->split.tileNum, (unsigned)o->split.paletteNum);
        printed++;
    }
}

static u16 GetScriptedKeysForFrame(int mode, int frame)
{
    u16 simKeys = 0;
    if (mode == 1) {
        if ((frame >= 90 && frame < 96) || (frame >= 270 && frame < 276)) {
            simKeys |= A_BUTTON;
        }
        if ((frame >= 180 && frame < 186) || (frame >= 240 && frame < 246)) {
            simKeys |= START_BUTTON;
        }
    } else if (mode == 2) {
        if ((frame >= 40 && frame < 45) || (frame >= 120 && frame < 125) || (frame >= 180 && frame < 185)
            || (frame >= 650 && frame < 655) || (frame >= 690 && frame < 695) || (frame >= 760 && frame < 765)
            || (frame >= 810 && frame < 815) || (frame >= 1100 && frame < 1105) || (frame >= 1250 && frame < 1255)) {
            simKeys |= A_BUTTON;
        }
        if ((frame >= 150 && frame < 155) || (frame >= 460 && frame < 465) || (frame >= 580 && frame < 585)
            || (frame >= 1000 && frame < 1005) || (frame >= 1180 && frame < 1185) || (frame >= 1320 && frame < 1325)) {
            simKeys |= START_BUTTON;
        }
    } else if (mode == 3) {
        if ((frame >= 450 && frame < 455) || (frame >= 790 && frame < 795) || (frame >= 920 && frame < 925)
            || (frame >= 990 && frame < 995) || (frame >= 1040 && frame < 1045) || (frame >= 1220 && frame < 1225)
            || (frame >= 1400 && frame < 1405) || (frame >= 1650 && frame < 1655) || (frame >= 1820 && frame < 1825)
            || (frame >= 1900 && frame < 1905) || (frame >= 2200 && frame < 2205) || (frame >= 2450 && frame < 2455)
            || (frame >= 2650 && frame < 2655)) {
            simKeys |= A_BUTTON;
        }
        if ((frame >= 260 && frame < 265) || (frame >= 740 && frame < 745) || (frame >= 1140 && frame < 1145)
            || (frame >= 1320 && frame < 1325) || (frame >= 1500 && frame < 1505) || (frame >= 2050 && frame < 2055)
            || (frame >= 2300 && frame < 2305)) {
            simKeys |= START_BUTTON;
        }
    } else if (mode == 4) {
        if ((frame >= 450 && frame < 455) || (frame >= 790 && frame < 795) || (frame >= 920 && frame < 925)
            || (frame >= 990 && frame < 995) || (frame >= 1040 && frame < 1045) || (frame >= 1270 && frame < 1275)
            || (frame >= 1500 && frame < 1505) || (frame >= 1980 && frame < 1985) || (frame >= 2245 && frame < 2250)) {
            simKeys |= A_BUTTON;
        }
        if ((frame >= 260 && frame < 265) || (frame >= 740 && frame < 745) || (frame >= 1140 && frame < 1145)) {
            simKeys |= START_BUTTON;
        }
        if (frame >= 1230 && frame < 1233) {
            simKeys |= DPAD_UP;
        }
        if ((frame >= 1380 && frame < 1383) || (frame >= 1410 && frame < 1413) || (frame >= 1440 && frame < 1443)
            || (frame >= 1470 && frame < 1473) || (frame >= 1880 && frame < 1883) || (frame >= 2225 && frame < 2228)) {
            simKeys |= DPAD_DOWN;
        }
    } else if (mode == 5) {
        if ((frame >= 450 && frame < 455) || (frame >= 790 && frame < 795) || (frame >= 920 && frame < 925)
            || (frame >= 990 && frame < 995) || (frame >= 1040 && frame < 1045) || (frame >= 1220 && frame < 1225)
            || (frame >= 1400 && frame < 1405) || (frame >= 1650 && frame < 1655) || (frame >= 1820 && frame < 1825)
            || (frame >= 1900 && frame < 1905) || (frame >= 2200 && frame < 2205) || (frame >= 2450 && frame < 2455)
            || (frame >= 2650 && frame < 2655)) {
            simKeys |= A_BUTTON;
        }
        if ((frame >= 260 && frame < 265) || (frame >= 740 && frame < 745) || (frame >= 1140 && frame < 1145)
            || (frame >= 1320 && frame < 1325) || (frame >= 1500 && frame < 1505) || (frame >= 2050 && frame < 2055)
            || (frame >= 2300 && frame < 2305) || (frame >= 2545 && frame < 2549)) {
            simKeys |= START_BUTTON;
        }
        if (frame >= 2360 && frame < 2364) {
            simKeys |= SELECT_BUTTON;
        }
    } else if (mode == 6) {
        if (frame >= 400 && frame < 404) {
            simKeys |= START_BUTTON;
        }
        if (frame >= 420 && frame < 424) {
            simKeys |= SELECT_BUTTON;
        }
    }
    return simKeys;
}

static bool8 sOptTestEntered = FALSE;
static bool8 sOptTestExited = FALSE;
static bool8 sDispTestEntered = FALSE;
static bool8 sDispTestExited = FALSE;
static bool8 sModsTestEntered = FALSE;
static bool8 sModsTestExited = FALSE;
static bool8 sSoftResetTestDone = FALSE;
static bool8 sPauseCfgEntered = FALSE;
static bool8 sPauseCfgExited = FALSE;

extern void ClearSave(SaveGame *save, u32 playerId);

static bool32 RunHeadlessModsSelfTest(void)
{
    ModLoader_Init();
    int count = ModLoader_GetModCount();
    int idx100 = -1;
    int idxChao = -1;
    for (int i = 0; i < count; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m == NULL)
            continue;
        if (strcmp(m->id, "100_percent_save") == 0)
            idx100 = i;
        if (strcmp(m->id, "all_chao") == 0)
            idxChao = i;
    }
    if (idx100 < 0 || idxChao < 0) {
        fprintf(stderr, "[MOD_TEST] FAIL: missing default mods (count=%d idx100=%d idxChao=%d)\n", count, idx100, idxChao);
        return FALSE;
    }
    if (!ModLoader_GetMod(idx100)->isZip || !ModLoader_GetMod(idxChao)->isZip) {
        fprintf(stderr, "[MOD_TEST] FAIL: expected default mods to be .zip archives\n");
        return FALSE;
    }

    /* 1. Test All Chao mod on new game */
    ModLoader_SetModEnabled(idx100, FALSE);
    ModLoader_SetModEnabled(idxChao, TRUE);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    SaveGame saveTest;
    memset(&saveTest, 0, sizeof(saveTest));
    ClearSave(&saveTest, 0x11223344u);
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        if (saveTest.chaoCount[z] != 0x3FF) {
            fprintf(stderr, "[MOD_TEST] FAIL: all_chao chaoCount[%d]=0x%x\n", z, (unsigned)saveTest.chaoCount[z]);
            return FALSE;
        }
    }
    if (saveTest.unlockedZones != 1 || saveTest.collectedEmeralds != 0) {
        fprintf(stderr, "[MOD_TEST] FAIL: all_chao modified zones/emeralds unexpectedly\n");
        return FALSE;
    }

    /* 2. Test 100% Save mod on boot/load */
    ModLoader_SetModEnabled(idxChao, FALSE);
    ModLoader_SetModEnabled(idx100, TRUE);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    memset(&saveTest, 0, sizeof(saveTest));
    ClearSave(&saveTest, 0);
    if (!ModLoader_ApplySavePatchesOnBoot(&saveTest)) {
        fprintf(stderr, "[MOD_TEST] FAIL: 100_percent_save ApplySavePatchesOnBoot returned FALSE\n");
        return FALSE;
    }
    if (saveTest.unlockedCharacters != ALL_CHARACTERS || saveTest.unlockedZones != 9 || saveTest.collectedEmeralds != EMERALD_COLLECTED_ALL
        || !(saveTest.unlockFlags & 1) || saveTest.collectedMedals[0][0] != 0x07) {
        fprintf(stderr, "[MOD_TEST] FAIL: 100_percent_save incomplete chars=0x%x zones=%u emeralds=0x%x flags=0x%x\n",
                (unsigned)saveTest.unlockedCharacters, (unsigned)saveTest.unlockedZones, (unsigned)saveTest.collectedEmeralds,
                (unsigned)saveTest.unlockFlags);
        return FALSE;
    }

    /* Restore default disabled state cleanly */
    ModLoader_SetModEnabled(idxChao, FALSE);
    ModLoader_SetModEnabled(idx100, FALSE);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    printf("[MOD_TEST] PASS (count=%d, zip=TRUE, all_chao=OK, 100_percent_save=OK)\n", count);
    return TRUE;
}

static void RunScriptedFrameHooks(int mode, int frame)
{
    if (mode == 4) {
        if (frame == 1560) {
            sOptTestEntered = OverlayMenu_IsEmbeddedButtonConfig() ? TRUE : FALSE;
            OverlayMenu_SetEmbeddedTabForTest(0);
            printf("[OPT_TEST] frame=%d entered=%d tab=0\n", frame, (int)sOptTestEntered);
        } else if (frame == 1620) {
            OverlayMenu_SetEmbeddedTabForTest(1);
            printf("[OPT_TEST] frame=%d tab=1\n", frame);
        } else if (frame == 1680) {
            OverlayMenu_SetEmbeddedTabForTest(2);
            printf("[OPT_TEST] frame=%d tab=2\n", frame);
        } else if (frame == 1740) {
            OverlayMenu_RequestEmbeddedExitForTest();
            printf("[OPT_TEST] frame=%d exit_requested\n", frame);
        } else if (frame == 1860) {
            sOptTestExited = !OverlayMenu_IsEmbeddedButtonConfig() ? TRUE : FALSE;
            printf("[OPT_TEST] frame=%d exited=%d\n", frame, (int)sOptTestExited);
        } else if (frame == 2060) {
            sDispTestEntered = OverlayMenu_IsEmbeddedDisplayConfig() ? TRUE : FALSE;
            OverlayMenu_SetDisplayTabForTest(0);
            printf("[DISP_TEST] frame=%d entered=%d\n", frame, (int)sDispTestEntered);
        } else if (frame == 2120) {
            OverlayMenu_RequestDisplayExitForTest();
            printf("[DISP_TEST] frame=%d exit_requested\n", frame);
        } else if (frame == 2200) {
            sDispTestExited = !OverlayMenu_IsEmbeddedDisplayConfig() ? TRUE : FALSE;
            printf("[DISP_TEST] frame=%d exited=%d\n", frame, (int)sDispTestExited);
        } else if (frame == 2320) {
            sModsTestEntered = OverlayMenu_IsEmbeddedModsConfig() ? TRUE : FALSE;
            printf("[MODS_TEST] frame=%d entered=%d\n", frame, (int)sModsTestEntered);
        } else if (frame == 2380) {
            OverlayMenu_RequestModsExitForTest();
            printf("[MODS_TEST] frame=%d exit_requested\n", frame);
        } else if (frame == 2460) {
            sModsTestExited = !OverlayMenu_IsEmbeddedModsConfig() ? TRUE : FALSE;
            printf("[MODS_TEST] frame=%d exited=%d -> calling DoSoftReset()\n", frame, (int)sModsTestExited);
            DoSoftReset();
            sSoftResetTestDone = TRUE;
        }
    } else if (mode == 5) {
        if (frame == 2375) {
            sPauseCfgEntered = OverlayMenu_IsPauseConfigOpen() ? TRUE : FALSE;
            OverlayMenu_SetPauseConfigTabForTest(0);
            printf("[PAUSE_TEST] frame=%d entered=%d tab=0\n", frame, (int)sPauseCfgEntered);
        } else if (frame == 2405) {
            OverlayMenu_SetPauseConfigTabForTest(1);
            printf("[PAUSE_TEST] frame=%d tab=1\n", frame);
        } else if (frame == 2435) {
            OverlayMenu_SetPauseConfigTabForTest(2);
            printf("[PAUSE_TEST] frame=%d tab=2\n", frame);
        } else if (frame == 2465) {
            OverlayMenu_SetPauseConfigTabForTest(3);
            printf("[PAUSE_TEST] frame=%d tab=3\n", frame);
        } else if (frame == 2495) {
            Input_HandleKeyEvent(SDLK_RSHIFT, TRUE);
            OverlayMenu_HandleKeyDown(SDLK_RSHIFT, FALSE, NULL, NULL, NULL);
            printf("[PAUSE_TEST] frame=%d sent_select_dismiss\n", frame);
        } else if (frame == 2500) {
            Input_HandleKeyEvent(SDLK_RSHIFT, FALSE);
        } else if (frame == 2525) {
            sPauseCfgExited = (!OverlayMenu_IsPauseConfigOpen() && gStageData.taskA0 != NULL) ? TRUE : FALSE;
            printf("[PAUSE_TEST] frame=%d exited=%d paused=%d\n", frame, (int)sPauseCfgExited,
                   (gStageData.taskA0 != NULL) ? 1 : 0);
        }
    }
}

static void DrawFrame(uint16_t *pixels);
static bool DrawHudOverlay(uint16_t *pixels, u16 hudW, u16 hudH);

extern bool8 Test_GetBossTriggerState(u8 *outUnk2F, s32 *outMinX, s32 *outMaxX, s32 *outMinY, s32 *outMaxY);
extern bool8 Test_InspectEggChaser(s32 *outBossY, s32 *outMaceY, s32 outChainY[8], s32 *outPlatCount, s32 *outMinPlatY, s32 *outMaxPlatY,
                                    u8 *outUnk1B, bool8 *outInCombat);
extern bool8 Test_GetSpecialStageStatus(bool8 *outMode2Active, bool8 *outCanPause, u16 *outBg2PaNonZeroRows, s16 *outSampleBg2Pa);
extern bool8 Test_TriggerSpecialStageLap1Fail(void);
extern bool8 Test_HasSpecialStageResultScreen(void);
extern struct Task *CreateGemerl(u8 *param0, s32 worldX, s32 worldY);
extern void Gemerl_SwitchState(Gemerl *gemerl, s32 state);
extern const s16 gCameraMaxCoords[][2];

static void DumpHeadlessNamedPng(const char *fileName)
{
    if (sHeadlessDumpDir == NULL || sHeadlessDumpDir[0] == '\0' || fileName == NULL) {
        return;
    }
    bool hasHudOverlay = false;
    DrawFrame(gameImage);
    if (VideoConfig_IsHudOverlayActive()) {
        hasHudOverlay = DrawHudOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
    }
    char pngPath[512];
    snprintf(pngPath, sizeof(pngPath), "%s/%s", sHeadlessDumpDir, fileName);
    if (sHasSeparateBg) {
        DumpCompositeRgbaPng(pngPath, gDisplayWidth, gDisplayHeight, hasHudOverlay);
    } else {
        DumpFramePng(pngPath, gameImage, gDisplayWidth, gDisplayHeight, hasHudOverlay);
    }
    printf("[DUMP] Saved %s (%ux%u, separateBg=%d, hud=%d)\n", pngPath, gDisplayWidth, gDisplayHeight, (int)sHasSeparateBg,
           (int)hasHudOverlay);
}

static void PrepareSinglePlayerTestStage(u16 level, AspectRatioMode aspect, f32 zoom)
{
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
    gStageData.playerIndex = PLAYER_1;
    gStageData.taskBoss = NULL;
    gStageData.taskA0 = NULL;
    gPlayers[PLAYER_1].charFlags.character = SONIC;
    gPlayers[PLAYER_1].charFlags.playerIndex = PLAYER_1;
    gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
    gPlayers[PLAYER_1].charFlags.someIndex = 1;
    gPlayers[PLAYER_2].charFlags.character = TAILS;
    gPlayers[PLAYER_2].charFlags.playerIndex = PLAYER_2;
    gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
    gPlayers[PLAYER_2].charFlags.someIndex = 2;
    gPlayers[PLAYER_3].charFlags.someIndex = 0;
    gPlayers[PLAYER_4].charFlags.someIndex = 0;
    VideoConfig_SetAspectRatio(aspect);
    VideoConfig_SetHudScaleMode(HUD_SCALE_FIXED_1X);
    WarpToMap(level, 0);
    VideoConfig_SetCameraZoom(zoom);
    gCameraZoomCurrent = gCameraZoomTarget;
    VideoConfig_RecalculateViewport();
}

static void RunHeadlessBossesStep(int frame, u16 *outKeys)
{
    static int sPhase = -1;
    static int sSub = 0;
    static int sTimer = 0;
    if (sPhase < 0) {
        const char *startEnv = getenv("HEADLESS_BOSS_START_PHASE");
        sPhase = (startEnv && startEnv[0] != '\0') ? atoi(startEnv) : 0;
    }
    static s32 sPrevBossY = 0;
    static int sWrapCount = 0;
    static bool sPausedOnce = false;
    static bool sUnpausedOnce = false;
    static u16 sPrePauseTiles[OAM_ENTRY_COUNT];
    static bool sHasValidPreTile[OAM_ENTRY_COUNT];
    static const u16 kMatrixLevels[] = {
        LEVEL_INDEX(ZONE_1, ACT_BOSS),
        LEVEL_INDEX(ZONE_2, ACT_BOSS),
        LEVEL_INDEX(ZONE_3, ACT_BOSS),
        LEVEL_INDEX(ZONE_4, ACT_BOSS),
        LEVEL_INDEX(ZONE_6, ACT_BOSS),
        LEVEL_INDEX(ZONE_7, ACT_BOSS),
        LEVEL_INDEX(ZONE_FINAL, ACT_ALTAR_EMERALD),
        LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION),
    };
    *outKeys = 0;
    if (frame < 30) {
        return;
    }

    if (sPhase == 0) {
        /* Phase 0: Twinkle Snow Boss (ZONE_5 ACT_BOSS) */
        if (sSub == 0) {
            PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_5, ACT_BOSS), ASPECT_16_9, 0.50f);
            sSub = 1;
            sTimer = 0;
            sWrapCount = 0;
            sPrevBossY = 0;
            printf("[BOSS_TEST] Warped to ZONE_5 ACT_BOSS (0.50x 16:9 %ux%u)\n", gDisplayWidth, gDisplayHeight);
            return;
        }
        sTimer++;
        if (sSub == 1) {
            if (gParallaxBgMask != 0) {
                fprintf(stderr, "[BOSS_TEST] FAIL: ZONE_5 ACT_BOSS gParallaxBgMask=0x%x expected 0\n", (unsigned)gParallaxBgMask);
                exit(1);
            }
            if (gStageData.unk4 == 3) {
                s32 px = I(gPlayers[0].qWorldX);
                if (px < 1240) {
                    *outKeys = DPAD_RIGHT;
                } else if (px > 1360) {
                    *outKeys = DPAD_LEFT;
                }
                if ((sTimer % 45) == 0 && px < 1240) {
                    *outKeys |= A_BUTTON;
                }
            }
            u8 unk2F = 0;
            s32 minX = 0, maxX = 0;
            Test_GetBossTriggerState(&unk2F, &minX, &maxX, NULL, NULL);
            if (gStageData.taskBoss != NULL && unk2F == 2) {
                sSub = 2;
                sTimer = 0;
                printf("[BOSS_TEST] Boss5 triggered at frame=%d player=(%ld,%ld) cam=(%ld,%ld)\n", frame,
                       (long)I(gPlayers[0].qWorldX), (long)I(gPlayers[0].qWorldY), (long)gCamera.x, (long)gCamera.y);
            } else if (sTimer > 900) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not trigger within 900 frames (playerX=%ld, taskBoss=%p, unk2F=%u)\n",
                        (long)I(gPlayers[0].qWorldX), (void *)gStageData.taskBoss, (unsigned)unk2F);
                exit(1);
            }
        } else if (sSub == 2) {
            s32 px = I(gPlayers[0].qWorldX);
            if (px < 1240) {
                *outKeys = DPAD_RIGHT;
            } else if (px > 1360) {
                *outKeys = DPAD_LEFT;
            }
            s32 bossY = 0, maceY = 0, chains[8] = { 0 }, platCount = 0, minPlatY = 0, maxPlatY = 0;
            u8 unk1B = 0;
            bool8 inCombat = FALSE;
            if (!Test_InspectEggChaser(&bossY, &maceY, chains, &platCount, &minPlatY, &maxPlatY, &unk1B, &inCombat)) {
                fprintf(stderr,
                        "[BOSS_TEST] FAIL: Boss5 taskBoss became NULL during combat (t=%d player=%ld,%ld unk4=%u cam=(%ld..%ld,%ld..%ld))\n",
                        sTimer, (long)I(gPlayers[0].qWorldX), (long)I(gPlayers[0].qWorldY), (unsigned)gStageData.unk4, (long)gCamera.minX,
                        (long)gCamera.maxX, (long)gCamera.minY, (long)gCamera.maxY);
                exit(1);
            }
            s32 levelMaxY = gCameraMaxCoords[gStageData.currentLevel][1];
            if (inCombat) {
                gStageData.rings = 20;
                gPlayers[0].framesInvulnerable = 10;
                if (I(gPlayers[0].qWorldY) > gCamera.maxY - 40 || I(gPlayers[0].qWorldY) > bossY + 60) {
                    gPlayers[0].qWorldY = Q(bossY);
                    gPlayers[0].qSpeedAirY = 0;
                    gPlayers[1].qWorldY = Q(bossY);
                    gPlayers[1].qSpeedAirY = 0;
                }
                if (unk1B == 1 || (sPrevBossY > 0 && sPrevBossY < 900 && bossY > sPrevBossY + 256)) {
                    sWrapCount++;
                    printf("[BOSS_TEST] Boss5 vertical wrap #%d: bossY=%ld->%ld playerY=%ld maceY=%ld plats=%ld (%ld..%ld) cam=(%ld..%ld)\n",
                           sWrapCount, (long)sPrevBossY, (long)bossY, (long)I(gPlayers[0].qWorldY), (long)maceY, (long)platCount,
                           (long)minPlatY, (long)maxPlatY, (long)gCamera.minY, (long)gCamera.maxY);
                }
                sPrevBossY = bossY;
                if (bossY < -200 || bossY > levelMaxY + 300 || I(gPlayers[0].qWorldY) < -200 || I(gPlayers[0].qWorldY) > levelMaxY + 300) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 Y OOB bossY=%ld playerY=%ld\n", (long)bossY, (long)I(gPlayers[0].qWorldY));
                    exit(1);
                }
                if (maceY < -400 || maceY > levelMaxY + 600) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 maceY=%ld OOB\n", (long)maceY);
                    exit(1);
                }
                for (int k = 0; k < 8; k++) {
                    if (chains[k] < -400 || chains[k] > levelMaxY + 600) {
                        fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 chain[%d].y=%ld OOB\n", k, (long)chains[k]);
                        exit(1);
                    }
                }
            }
            if (sWrapCount >= 2 && sTimer >= 20 && !sPausedOnce) {
                DumpHeadlessNamedPng("boss5_050x.png");
                for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
                    bool isWorldObj = (gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) && !(gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD);
                    sPrePauseTiles[i] = gOamHwExtTileNum[i];
                    sHasValidPreTile[i] = (isWorldObj && gOamHwExtTileNum[i] != 0);
                }
                sSub = 3;
                sTimer = 0;
            } else if (sTimer > 4500) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not complete 2 vertical wraps (wraps=%d bossY=%ld inCombat=%d)\n", sWrapCount,
                        (long)bossY, (int)inCombat);
                exit(1);
            }
        } else if (sSub == 3) {
            /* Pause/Unpause OAM tile preservation check on Boss5 */
            if (sTimer <= 2) {
                *outKeys = START_BUTTON;
            } else if (sTimer == 12) {
                if (gStageData.taskA0 == NULL) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not enter Pause (taskA0 == NULL)\n");
                    exit(1);
                }
                sPausedOnce = true;
                DumpHeadlessNamedPng("boss5_paused.png");
            } else if (sTimer >= 16 && sTimer <= 18) {
                *outKeys = START_BUTTON;
            } else if (sTimer == 28) {
                if (gStageData.taskA0 != NULL) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not exit Pause\n");
                    exit(1);
                }
                int nonZeroPost = 0;
                for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
                    if (sHasValidPreTile[i] && gOamHwExtTileNum[i] != 0) {
                        nonZeroPost++;
                    }
                }
                if (nonZeroPost == 0) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 lost all active world OAM tile numbers across pause\n");
                    exit(1);
                }
                sUnpausedOnce = true;
                VideoConfig_SetAspectRatio(ASPECT_16_9);
                VideoConfig_SetCameraZoom(1.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer == 40) {
                DumpHeadlessNamedPng("boss5_100x.png");
                VideoConfig_SetCameraZoom(2.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer == 52) {
                DumpHeadlessNamedPng("boss5_200x.png");
                VideoConfig_SetAspectRatio(ASPECT_21_9);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer == 64) {
                DumpHeadlessNamedPng("boss5_21_9_050x.png");
                printf("[BOSS_TEST] Boss5 2 wraps + Pause/Unpause + 0.50x/1.00x/2.00x/21:9 PASSED\n");
                sPhase = 1;
                sSub = 0;
                sTimer = 0;
            }
        }
        return;
    }

    if (sPhase >= 1 && sPhase <= (int)ARRAY_COUNT(kMatrixLevels)) {
        u16 lvl = kMatrixLevels[sPhase - 1];
        if (sSub == 0) {
            PrepareSinglePlayerTestStage(lvl, ASPECT_16_9, 0.50f);
            sSub = 1;
            sTimer = 0;
            printf("[BOSS_TEST] Matrix step %d: level=%u (0.50x 16:9)\n", sPhase, (unsigned)lvl);
            return;
        }
        sTimer++;
        if (sSub == 1) {
            if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION)) {
                gStageData.unkBA = 1;
            }
            if (gStageData.unk4 == 3) {
                s32 px = I(gPlayers[0].qWorldX);
                if (px < 1240) {
                    *outKeys = DPAD_RIGHT;
                } else if (px > 1360) {
                    *outKeys = DPAD_LEFT;
                }
                if ((sTimer % 45) == 0 && px < 1240) {
                    *outKeys |= A_BUTTON;
                }
            } else if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION) && (sTimer % 4) == 0) {
                *outKeys |= A_BUTTON;
            }
            if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_ALTAR_EMERALD) && (gParallaxBgMask & 1)) {
                fprintf(stderr, "[BOSS_TEST] FAIL: ACT_ALTAR_EMERALD gParallaxBgMask bit 0 set (0x%x)\n", (unsigned)gParallaxBgMask);
                exit(1);
            }
            if (gStageData.taskBoss != NULL) {
                if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION)) {
                    /* Wait for StageIntro (gStageData.unk4 == 3) to finish before running gameplay & laser checks */
                    if (gStageData.unk4 == 3 && sTimer > 20) {
                        /* Verify Super Sonic right boundary & non-teleport at screen y=160 */
                        gPlayers[0].qWorldX = Q(gCamera.x + DISPLAY_WIDTH - 2);
                        gPlayers[0].qWorldY = Q(gCamera.y + 160);
                        sSub = 2;
                        sTimer = 0;
                    }
                } else {
                    sSub = 2;
                    sTimer = 0;
                }
            } else if (sTimer > 900) {
                fprintf(stderr, "[BOSS_TEST] FAIL: level=%u boss did not spawn in 900 frames\n", (unsigned)lvl);
                exit(1);
            }
        } else if (sSub == 2) {
            if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION)) {
                static bool sDumpedLaser = false;
                static int sOrigTimer = 0;
                if (sTimer == 1) {
                    sDumpedLaser = false;
                    sOrigTimer = 0;
                }
                if (sTimer == 2) {
                    if (I(gPlayers[0].qWorldX) > gCamera.x + (s32)DISPLAY_WIDTH - 8) {
                        fprintf(stderr, "[BOSS_TEST] FAIL: Super Sonic right wall clamp broken (%ld > %ld)\n",
                                (long)I(gPlayers[0].qWorldX), (long)(gCamera.x + DISPLAY_WIDTH - 8));
                        exit(1);
                    }
                    if (I(gPlayers[0].qWorldY) >= gCamera.y + (s32)DISPLAY_HEIGHT - 16) {
                        fprintf(stderr, "[BOSS_TEST] FAIL: Super Sonic teleported at y=160 to y=%ld (DISPLAY_HEIGHT=%u)\n",
                                (long)I(gPlayers[0].qWorldY), (unsigned)DISPLAY_HEIGHT);
                        exit(1);
                    }
                    gPlayers[0].qWorldY = Q(gCamera.y + 48);
                }
                if (sTimer == 30) {
                    DumpHeadlessNamedPng("nonaggression_050x.png");
                }
                if (!sDumpedLaser) {
                    static int sLaserWaitFrames = 0;
                    if (sTimer == 1) {
                        sLaserWaitFrames = 0;
                    }
                    gStageData.rings = 50;
                    sOrigTimer++;
                    if (gDispCnt & DISPCNT_WIN0_ON) {
                        sLaserWaitFrames++;
                        if (sLaserWaitFrames == 12) {
                            DumpHeadlessNamedPng("nonaggression_laser.png");
                            printf("[BOSS_TEST] ACT_NONAGGRESSION laser captured (WIN0=0x%X, DISPCNT=0x%X, hblankSize=%u)\n",
                                   (unsigned)REG_WIN0H, (unsigned)gDispCnt, (unsigned)gHBlankCopySize);
                            sDumpedLaser = true;
                            sTimer = 35;
                        } else if (sTimer >= 34 && sOrigTimer < 900) {
                            sTimer = 34;
                            return;
                        }
                    } else if (sTimer >= 34 && sOrigTimer < 900) {
                        /* Hold sTimer at 34 while still at 0.50x until laser fires */
                        sLaserWaitFrames = 0;
                        sTimer = 34;
                        return;
                    }
                }
            }
            if (sTimer == 35) {
                if (lvl == LEVEL_INDEX(ZONE_2, ACT_BOSS)) {
                    DumpHeadlessNamedPng("boss2_050x.png");
                } else if (lvl == LEVEL_INDEX(ZONE_FINAL, ACT_ALTAR_EMERALD)) {
                    DumpHeadlessNamedPng("altar_050x.png");
                }
                VideoConfig_SetAspectRatio(ASPECT_16_9);
                VideoConfig_SetCameraZoom(1.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer == 65) {
                VideoConfig_SetCameraZoom(2.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer == 85) {
                if (lvl == LEVEL_INDEX(ZONE_6, ACT_BOSS) && gCamera.maxY < 0x158) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss6 2.00x gCamera.maxY=%ld < 344\n", (long)gCamera.maxY);
                    exit(1);
                }
                if (lvl == LEVEL_INDEX(ZONE_6, ACT_BOSS)) {
                    DumpHeadlessNamedPng("boss6_200x.png");
                }
                VideoConfig_SetAspectRatio(ASPECT_21_9);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sTimer >= 105) {
                printf("[BOSS_TEST] Matrix step %d (level=%u) PASSED across 0.50x/1.00x/2.00x & 21:9\n", sPhase, (unsigned)lvl);
                sPhase++;
                sSub = 0;
                sTimer = 0;
            }
        }
        return;
    }

    if (sPhase == (int)ARRAY_COUNT(kMatrixLevels) + 1) {
        /* Gemerl_State_35 overflow & exit test at 426x240 and 1024x480 + 2.00x activation */
        static Task *sGemerlTask = NULL;
        static u8 sDummyPhase = 2;
        if (sSub == 0) {
            PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_BOSS), ASPECT_16_9, 1.00f);
            sSub = 1;
            sTimer = 0;
            return;
        }
        sTimer++;
        if (sSub == 1 && sTimer == 10) {
            gCamera.minX = 0;
            gCamera.maxX = 426;
            gCamera.minY = 0;
            gCamera.maxY = 240;
            gPlayers[0].qWorldX = Q(1280);
            gPlayers[1].qWorldX = Q(1280);
            sGemerlTask = CreateGemerl(&sDummyPhase, 120, 120);
            Gemerl *g = TASK_DATA(sGemerlTask);
            g->qSomeX = Q(40);
            g->qSomeY = Q(80);
            g->unk14 = Q(4);
            g->unk16 = 0;
            g->unk30 = 0;
            g->spr3C.frameFlags |= 0x400;
            g->unk2F = 0;
            Gemerl_SwitchState(g, 0x23);
            sSub = 2;
            sTimer = 0;
        } else if (sSub == 2) {
            Gemerl *g = TASK_DATA(sGemerlTask);
            gPlayers[0].qWorldX = Q(1280);
            gPlayers[1].qWorldX = Q(1280);
            if (g->unk2F >= ARRAY_COUNT(g->unk24)) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 unk2F=%u overflowed at 426x240\n", (unsigned)g->unk2F);
                exit(1);
            }
            if (g->callback != Gemerl_State_35 || sTimer > 200) {
                if (g->callback == Gemerl_State_35) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 softlocked at 426x240 (unk2F=%u)\n", (unsigned)g->unk2F);
                    exit(1);
                }
                /* Now repeat right-to-left at 21:9 0.50x (1024x480) */
                VideoConfig_SetAspectRatio(ASPECT_21_9);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
                gCamera.minX = 0;
                gCamera.maxX = 1024;
                gCamera.minY = 0;
                gCamera.maxY = 480;
                gPlayers[0].qWorldX = Q(1280);
                gPlayers[1].qWorldX = Q(1280);
                g->qSomeX = Q(984);
                g->qSomeY = Q(80);
                g->unk14 = -Q(6);
                g->unk16 = 0;
                g->unk30 = 0;
                g->spr3C.frameFlags &= ~0x400;
                g->unk2F = 0;
                Gemerl_SwitchState(g, 0x23);
                sSub = 3;
                sTimer = 0;
            }
        } else if (sSub == 3) {
            Gemerl *g = TASK_DATA(sGemerlTask);
            gPlayers[0].qWorldX = Q(1280);
            gPlayers[1].qWorldX = Q(1280);
            if (g->unk2F >= ARRAY_COUNT(g->unk24)) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 unk2F=%u overflowed at 1024x480\n", (unsigned)g->unk2F);
                exit(1);
            }
            if (sTimer == 30) {
                DumpHeadlessNamedPng("gemerl_state35.png");
            }
            if (g->callback != Gemerl_State_35 || sTimer > 300) {
                if (g->callback == Gemerl_State_35) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 softlocked at 1024x480 (unk2F=%u)\n", (unsigned)g->unk2F);
                    exit(1);
                }
                printf("[BOSS_TEST] Gemerl_State_35 426x240 & 1024x480 PASSED (unk2F=%u)\n", (unsigned)g->unk2F);
                sPhase++;
                sSub = 0;
                sTimer = 0;
            }
        }
        return;
    }

    if (sPhase == (int)ARRAY_COUNT(kMatrixLevels) + 2) {
        /* Water test: ZONE_3 ACT_1 (Ocean Base) at 0.50x FOV (852x480) with waterline y = 320 > 256 */
        if (sSub == 0) {
            PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_3, ACT_2), ASPECT_16_9, 0.50f);
            sSub = 1;
            sTimer = 0;
            return;
        }
        sTimer++;
        if (sSub == 1 && gStageData.unk4 == 3 && gBldRegs.bldY == 0 && gStageData.waterRangesCount > 0) {
            const WaterRange *chosen = &gStageData.waterRanges[0];
            for (u8 w = 0; w < gStageData.waterRangesCount; w++) {
                if (gStageData.waterRanges[w].minY >= 320) {
                    chosen = &gStageData.waterRanges[w];
                    break;
                }
            }
            s32 targetCamX = (s32)chosen->minX;
            s32 targetCamY = (s32)chosen->minY - 320;
            if (targetCamY < 0)
                targetCamY = 0;
            gCamera.x = gCamera.SA2_LABEL(unk10) = gCamera.minX = targetCamX;
            gCamera.maxX = targetCamX + DISPLAY_WIDTH;
            gCamera.y = gCamera.SA2_LABEL(unk14) = gCamera.minY = targetCamY;
            gCamera.maxY = targetCamY + DISPLAY_HEIGHT;
            gPlayers[0].qWorldX = Q(targetCamX + DISPLAY_CENTER_X);
            gPlayers[0].qWorldY = Q(chosen->minY - 64);
            sSub = 2;
            sTimer = 0;
        } else if (sSub == 2 && sTimer == 5) {
            const Water *water = (gCamera.task54 != NULL) ? (const Water *)TASK_DATA(gCamera.task54) : NULL;
            s32 expectedY = (water != NULL) ? (water->currentWaterLevel - gCamera.y) : -1;
            DumpHeadlessNamedPng("water_oceanbase_050x.png");
            if (water == NULL || !water->isActive || expectedY <= 255 || sa2__gUnknown_03002874 != (u16)(expectedY - 1)
                || gVCountCompare != (u16)(expectedY - 1) || (sHeadlessRender && sLastVCountWaterLine != expectedY - 1)) {
                fprintf(stderr, "[WATER_TEST] FAIL: water=%p active=%d waterY=%ld unk2=%u cmp=%u vcountHit=%d\n", (const void *)water,
                        water ? (int)water->isActive : 0, (long)expectedY, (unsigned)sa2__gUnknown_03002874, (unsigned)gVCountCompare,
                        sLastVCountWaterLine);
                exit(1);
            }
            printf("[WATER_TEST] Ocean Base 0.50x water at y=%ld (>256) VCount line=%d PASSED\n", (long)expectedY,
                   sLastVCountWaterLine);
            printf("[BOSS_TEST] ALL BOSS & WATER PLAYTHROUGH CHECKS PASSED\n");
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(0);
        } else if (sTimer > 600) {
            fprintf(stderr, "[WATER_TEST] FAIL: timed out in Ocean Base (waterRangesCount=%u unk4=%u DISPCNT=0x%X bldY=%u)\n",
                    (unsigned)gStageData.waterRangesCount, (unsigned)gStageData.unk4, (unsigned)gDispCnt, (unsigned)gBldRegs.bldY);
            exit(1);
        }
    }
}

static void RunHeadlessSpecialStep(int frame, u16 *outKeys)
{
    static int sPhase = -1;
    static int sSub = 0;
    static int sTimer = 0;
    if (sPhase < 0) {
        const char *startEnv = getenv("HEADLESS_BOSS_START_PHASE");
        sPhase = (startEnv && startEnv[0] != '\0') ? atoi(startEnv) : 0;
    }
    static u16 sPrePauseTiles[OAM_ENTRY_COUNT];
    static bool sHasPreTile[OAM_ENTRY_COUNT];
    *outKeys = 0;
    if (frame < 30) {
        return;
    }

    if (sPhase == 0 || sPhase == 1) {
        s16 zone = (sPhase == 0) ? ZONE_1 : ZONE_5;
        AspectRatioMode aspect = (sPhase == 0) ? ASPECT_16_9 : ASPECT_21_9;
        u16 expW = (sPhase == 0) ? 426 : 560;
        u16 expH = 240;
        if (sSub == 0) {
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
            VideoConfig_SetAspectRatio(aspect);
            sub_80B1AF4(SONIC, zone, 0);
            sSub = 1;
            sTimer = 0;
            printf("[SPECIAL_TEST] Entered Special Stage zone=%d aspect=%s (view=%ux%u)\n", (int)zone,
                   VideoConfig_GetAspectRatioId(aspect), gDisplayWidth, gDisplayHeight);
            return;
        }
        if (sSub != 2 || sTimer < 40) {
            if (gDisplayWidth != expW || gDisplayHeight != expH || gForceNativeViewport || !gInSpecialStage) {
                fprintf(stderr, "[SPECIAL_TEST] FAIL: expected %ux%u aspect viewport, got %ux%u force=%d inSp=%d\n", expW, expH,
                        gDisplayWidth, gDisplayHeight, (int)gForceNativeViewport, (int)gInSpecialStage);
                exit(1);
            }
        }
        sTimer++;
        bool8 mode2Active = FALSE;
        bool8 canPause = FALSE;
        u16 nonZeroRows = 0;
        s16 samplePa = 0;
        Test_GetSpecialStageStatus(&mode2Active, &canPause, &nonZeroRows, &samplePa);
        if (sSub == 1) {
            if (mode2Active && canPause) {
                sSub = 2;
                sTimer = 0;
                printf("[SPECIAL_TEST] Zone=%d Mode 2 3D active run (nonZeroRows=%u samplePa=%d)\n", (int)zone, (unsigned)nonZeroRows,
                       (int)samplePa);
            } else if (sTimer > 600) {
                fprintf(stderr, "[SPECIAL_TEST] FAIL: Zone=%d Mode 2 active run never started (mode2=%d canPause=%d)\n", (int)zone,
                        (int)mode2Active, (int)canPause);
                exit(1);
            }
        } else if (sSub == 2) {
            *outKeys = DPAD_RIGHT;
            if (sTimer == 120) {
                if (gHBlankCopySize != 16 || nonZeroRows < DISPLAY_HEIGHT || samplePa == 0) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: HBlank DMA invalid (size=%u nonZero=%u/%u samplePa=%d)\n",
                            (unsigned)gHBlankCopySize, (unsigned)nonZeroRows, (unsigned)DISPLAY_HEIGHT, (int)samplePa);
                    exit(1);
                }
                if (sPhase == 0) {
                    DumpHeadlessNamedPng("spstage_active.png");
                    for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
                        sPrePauseTiles[i] = gOamHwExtTileNum[i];
                        sHasPreTile[i] = ((gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) && gOamHwExtTileNum[i] != 0);
                    }
                    sSub = 3;
                    sTimer = 0;
                } else {
                    DumpHeadlessNamedPng("spstage_zone5_21_9.png");
                    VideoConfig_SetAspectRatio(ASPECT_4_3);
                    if (gDisplayWidth != 320 || gDisplayHeight != 240) {
                        fprintf(stderr, "[SPECIAL_TEST] FAIL: live 4:3 switch failed (%ux%u)\n", gDisplayWidth, gDisplayHeight);
                        exit(1);
                    }
                }
            } else if (sPhase == 1 && sTimer == 123) {
                DumpHeadlessNamedPng("spstage_4_3.png");
                VideoConfig_SetAspectRatio(ASPECT_3_2);
                if (gDisplayWidth != 240 || gDisplayHeight != 160) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: live 3:2 switch failed (%ux%u)\n", gDisplayWidth, gDisplayHeight);
                    exit(1);
                }
            } else if (sPhase == 1 && sTimer == 126) {
                for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
                    sPrePauseTiles[i] = gOamHwExtTileNum[i];
                    sHasPreTile[i] = ((gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) && gOamHwExtTileNum[i] != 0);
                }
                VideoConfig_SetAspectRatio(ASPECT_21_9);
                sSub = 3;
                sTimer = 0;
            }
        } else if (sSub == 3) {
            if (sTimer <= 2) {
                *outKeys = START_BUTTON;
            } else if (sTimer == 10) {
                if (gStageData.taskA0 == NULL) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Special Stage Pause did not activate\n");
                    exit(1);
                }
                if (sPhase == 0) {
                    DumpHeadlessNamedPng("spstage_paused.png");
                }
            } else if (sTimer >= 14 && sTimer <= 16) {
                *outKeys = START_BUTTON;
            } else if (sTimer == 26) {
                if (gStageData.taskA0 != NULL) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Special Stage Pause did not dismiss\n");
                    exit(1);
                }
                int nonZeroPost = 0;
                for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
                    if (sHasPreTile[i] && gOamHwExtTileNum[i] != 0) {
                        nonZeroPost++;
                    }
                }
                if (nonZeroPost == 0) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Special Stage OAM tiles corrupted after Pause\n");
                    exit(1);
                }
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                if (gForceNativeViewport || gInSpecialStage) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: viewport flags leaked after TaskDestructor (force=%d inSp=%d)\n",
                            (int)gForceNativeViewport, (int)gInSpecialStage);
                    exit(1);
                }
                printf("[SPECIAL_TEST] Zone=%d Pause/Unpause & cleanup PASSED\n", (int)zone);
                sPhase++;
                sSub = 0;
                sTimer = 0;
            }
        }
        return;
    } else if (sPhase == 2) {
        if (sSub == 0) {
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
            VideoConfig_SetAspectRatio(ASPECT_16_9);
            gStageData.unkD = 0;
            sub_80B1AF4(SONIC, ZONE_1, 0x05);
            sSub = 1;
            sTimer = 0;
        } else {
            sTimer++;
            if (sSub == 1) {
                bool8 mode2Active = FALSE;
                bool8 canPause = FALSE;
                Test_GetSpecialStageStatus(&mode2Active, &canPause, NULL, NULL);
                if (mode2Active && canPause) {
                    sSub = 2;
                    sTimer = 0;
                } else if (sTimer > 600) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Fail-flow stage did not start\n");
                    exit(1);
                }
            } else if (sSub == 2) {
                *outKeys = DPAD_LEFT;
                if (Test_HasSpecialStageResultScreen()) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Instant fail bug! Entered result screen at frame %d\n", sTimer);
                    exit(1);
                }
                if (sTimer == 90) {
                    if (!Test_TriggerSpecialStageLap1Fail()) {
                        fprintf(stderr, "[SPECIAL_TEST] FAIL: Could not trigger Lap 1 fail check\n");
                        exit(1);
                    }
                    sSub = 3;
                    sTimer = 0;
                }
            } else if (sSub == 3) {
                if (sTimer == 25) {
                    DumpHeadlessNamedPng("spstage_fail_anim.png");
                }
                if (Test_HasSpecialStageResultScreen()) {
                    sSub = 4;
                    sTimer = 0;
                } else if (sTimer > 800) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Timed out waiting for fail result screen (numTasks=%d unk4=%u)\n", gNumTasks,
                            (unsigned)gStageData.unk4);
                    exit(1);
                }
            } else if (sSub == 4 && sTimer == 30) {
                if (gDisplayWidth != 426 || gDisplayHeight != 240) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: result screen expected 426x240, got %ux%u\n", gDisplayWidth, gDisplayHeight);
                    exit(1);
                }
                DumpHeadlessNamedPng("spstage_fail_result.png");
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                if (gInSpecialStage) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: gInSpecialStage leaked after result screen\n");
                    exit(1);
                }
                printf("[SPECIAL_TEST] Zone=0 Lap 1 fail animation & Emerald result screen PASSED\n");
                sPhase++;
            }
        }
        return;
    }

    printf("[SPECIAL_TEST] ALL SPECIAL STAGE CHECKS PASSED\n");
    Settings_Save();
    ModLoader_Shutdown();
    StoreSaveFile();
    CloseSaveFile();
    RomLoader_Shutdown();
    exit(0);
}

void VBlankIntrWait(void)
{
    // ((struct MultiSioPacket *)gMultiSioArea.nextSendBufp)
#define HANDLE_VBLANK_INTRS()                                                                                                              \
    ({                                                                                                                                     \
        REG_DISPSTAT |= INTR_FLAG_VBLANK;                                                                                                  \
        RunDMAs(DMA_VBLANK);                                                                                                               \
        if ((REG_IME & 1) && (REG_IE & INTR_FLAG_VBLANK) && (REG_DISPSTAT & DISPSTAT_VBLANK_INTR))                                           \
            gIntrTable[INTR_INDEX_VBLANK]();                                                                                               \
        REG_DISPSTAT &= ~INTR_FLAG_VBLANK;                                                                                                 \
    })

    if (headless) {
        if (sHeadlessTestVideo) {
            if (sHeadlessFrameCount % 20 == 0) {
                int step = (sHeadlessFrameCount / 20);
                AspectRatioMode mode = (AspectRatioMode)(step % ASPECT_COUNT);
                if (mode == ASPECT_AUTO) {
                    VideoConfig_OnWindowResized(1280, 720);
                }
                VideoConfig_SetInGameplayStage((step >= ASPECT_COUNT) ? TRUE : FALSE);
                VideoConfig_SetAspectRatio(mode);
                printf("[VIDEO_TEST] step=%d mode=%s inStage=%d base=%ux%u active=%ux%u\n", step,
                       VideoConfig_GetAspectRatioId(mode), (int)gInGameplayStage, gBaseDisplayWidth, gBaseDisplayHeight,
                       gDisplayWidth, gDisplayHeight);
            }
        }
        if (sHeadlessTestZoom) {
            static const f32 kZooms[7] = { 0.50f, 0.65f, 0.75f, 1.00f, 1.25f, 1.50f, 2.00f };
            if (sHeadlessFrameCount == 0) {
                RunHeadlessOam512StressCheck();
            }
            if (sHeadlessFrameCount % 20 == 0) {
                int step = sHeadlessFrameCount / 20;
                AspectRatioMode aspect = ((step / 7) % 2 == 0) ? ASPECT_16_9 : ASPECT_21_9;
                f32 z = kZooms[step % 7];
                HudScaleMode hudMode = (step % 2 == 0) ? HUD_SCALE_FIXED_1X : HUD_SCALE_WITH_ZOOM;
                VideoConfig_SetInGameplayStage(TRUE);
                VideoConfig_SetAspectRatio(aspect);
                VideoConfig_SetHudScaleMode(hudMode);
                VideoConfig_SetCameraZoom(z);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
                printf("[ZOOM_TEST] step=%d aspect=%s zoom=%.2f hud=%d active=%ux%u\n", step,
                       VideoConfig_GetAspectRatioId(aspect), z, (int)hudMode, gDisplayWidth, gDisplayHeight);
            }
        }
        if (sHeadlessTestInput && sHeadlessFrameCount == 0) {
            bool32 ok = InputConfig_RunSelfTest();
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestMods && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessModsSelfTest();
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestFixes) {
            static int sBossSpawnFrame = -1;
            if (sHeadlessFrameCount == 30) {
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
                gStageData.playerIndex = PLAYER_1;
                gStageData.taskBoss = NULL;
                gPlayers[PLAYER_1].charFlags.character = SONIC;
                gPlayers[PLAYER_1].charFlags.playerIndex = PLAYER_1;
                gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
                gPlayers[PLAYER_1].charFlags.someIndex = 1;
                gPlayers[PLAYER_2].charFlags.character = TAILS;
                gPlayers[PLAYER_2].charFlags.playerIndex = PLAYER_2;
                gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
                gPlayers[PLAYER_2].charFlags.someIndex = 2;
                gPlayers[PLAYER_3].charFlags.someIndex = 0;
                gPlayers[PLAYER_4].charFlags.someIndex = 0;
                VideoConfig_SetAspectRatio(ASPECT_16_9);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                WarpToMap(LEVEL_INDEX(ZONE_1, ACT_BOSS), 0);
                printf("[FIXES_TEST] Warped to ZONE_1 ACT_BOSS at 0.50x FOV\n");
            } else if (sHeadlessFrameCount > 30 && sHeadlessFrameCount < 650) {
                /* Hold Right to walk into the boss trigger and spawn Egg Hammer Tank III */
                REG_KEYINPUT = KEYS_MASK ^ DPAD_RIGHT;
                if (sBossSpawnFrame < 0 && gStageData.taskBoss != NULL) {
                    sBossSpawnFrame = sHeadlessFrameCount;
                    printf("[FIXES_TEST] Boss1 spawned at frame=%d (playerX=%ld, vramUsed=%u/%u)\n", sHeadlessFrameCount,
                           (long)I(gPlayers[0].qWorldX), (unsigned)VramGetTotalAllocatedTiles(), (unsigned)gVramHeapMaxTileSlots);
                }
                if (sBossSpawnFrame > 0 && sHeadlessFrameCount == sBossSpawnFrame + 30) {
                    VideoConfig_SetCameraZoom(2.00f);
                    gCameraZoomCurrent = gCameraZoomTarget;
                    VideoConfig_RecalculateViewport();
                    printf("[FIXES_TEST] Switched Boss1 to 2.00x FOV (%ux%u)\n", gDisplayWidth, gDisplayHeight);
                }
            } else if (sHeadlessFrameCount == 650) {
                if (gStageData.currentLevel != LEVEL_INDEX(ZONE_1, ACT_BOSS) || gStageData.taskBoss == NULL
                    || VramGetTotalAllocatedTiles() == 0) {
                    fprintf(stderr, "[FIXES_TEST] FAIL: Boss1 state level=%u taskBoss=%p playerX=%ld vramUsed=%u\n",
                            (unsigned)gStageData.currentLevel, (void *)gStageData.taskBoss, (long)I(gPlayers[0].qWorldX),
                            (unsigned)VramGetTotalAllocatedTiles());
                    exit(1);
                }
                printf("[FIXES_TEST] ZONE_1 ACT_BOSS spawned & survived (taskBoss=%p, size=%ux%u, vramUsed=%u/%u)\n",
                       (void *)gStageData.taskBoss, gDisplayWidth, gDisplayHeight, (unsigned)VramGetTotalAllocatedTiles(),
                       (unsigned)gVramHeapMaxTileSlots);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                WarpToMap(LEVEL_INDEX(ZONE_1, ACT_BONUS_CAPSULE), 0);
                printf("[FIXES_TEST] Warped to ZONE_1 ACT_BONUS_CAPSULE at 0.50x FOV\n");
            } else if (sHeadlessFrameCount == 750 || sHeadlessFrameCount == 850) {
                int uiOffX = 0, uiOffY = 0;
                uint16_t testLine[MAX_DISPLAY_WIDTH];
                VideoConfig_GetUiOverlayOffset(&uiOffX, &uiOffY);
                if (gUiOverlayBgMask != (1 << 0) || !gUiOverlayCenterY || (gBgCntRegs[3] & 0xC000) != BGCNT_TXT256x256) {
                    fprintf(stderr, "[FIXES_TEST] FAIL: Minigame overlay cfg mask=0x%x centerY=%d bg3cnt=0x%x\n", (unsigned)gUiOverlayBgMask,
                            (int)gUiOverlayCenterY, (unsigned)gBgCntRegs[3]);
                    exit(1);
                }
                /* Verify RenderBGScanline leaves outside-of-240x160 region completely transparent */
                for (int y = 0; y < (int)gDisplayHeight; y += 19) {
                    memset(testLine, 0, gDisplayWidth * sizeof(uint16_t));
                    RenderBGScanline(0, gBgCntRegs[0], 0, 0, y, testLine, gDisplayWidth, (const uint16_t *)PLTT);
                    bool outsideY = (y < uiOffY || y >= uiOffY + BG_NATIVE_HEIGHT);
                    for (int x = 0; x < (int)gDisplayWidth; x++) {
                        bool outsideX = (x < uiOffX || x >= uiOffX + BG_NATIVE_WIDTH);
                        if ((outsideY || outsideX) && testLine[x] != 0) {
                            fprintf(stderr, "[FIXES_TEST] FAIL: BG0 repeated at (%d,%d) off=(%d,%d)\n", x, y, uiOffX, uiOffY);
                            exit(1);
                        }
                    }
                }
                printf("[FIXES_TEST] Minigame level=%u non-repeating UI passed (off=%d,%d size=%ux%u)\n",
                       (unsigned)gStageData.currentLevel, uiOffX, uiOffY, gDisplayWidth, gDisplayHeight);
                if (sHeadlessFrameCount == 750) {
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    WarpToMap(LEVEL_INDEX(ZONE_1, ACT_BONUS_ENEMIES), 0);
                    printf("[FIXES_TEST] Warped to ZONE_1 ACT_BONUS_ENEMIES at 0.50x FOV\n");
                } else if (sHeadlessFrameCount == 850) {
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    VideoConfig_SetAspectRatio(ASPECT_16_9);
                    VideoConfig_SetCameraZoom(0.50f);
                    gCameraZoomCurrent = gCameraZoomTarget;
                    VideoConfig_RecalculateViewport();
                    WarpToMap(LEVEL_INDEX(ZONE_1, ACT_SPECIAL), 0);
                    printf("[FIXES_TEST] Warped to ZONE_1 ACT_SPECIAL (World Select) at 0.50x FOV\n");
                }
            } else if (sHeadlessFrameCount == 900 || sHeadlessFrameCount == 940 || sHeadlessFrameCount == 980 || sHeadlessFrameCount == 995) {
                int bx = 0, by = 0, bw = 0, bh = 0;
                VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
                if (gStageData.currentLevel != LEVEL_INDEX(ZONE_1, ACT_SPECIAL) || gParallaxBgMask != ((1 << 3) | (1 << 0))) {
                    fprintf(stderr, "[FIXES_TEST] FAIL: WorldSelect state level=%u parallaxMask=0x%x\n",
                            (unsigned)gStageData.currentLevel, (unsigned)gParallaxBgMask);
                    exit(1);
                }
                if (sHeadlessFrameCount <= 980 && (bx != 0 || by != 12 || bw != 240 || bh != 135)) {
                    fprintf(stderr, "[FIXES_TEST] FAIL: BG crop coupled to zoom at frame=%d rect=(%d,%d,%d,%d)\n", sHeadlessFrameCount, bx,
                            by, bw, bh);
                    exit(1);
                }
                if (sHeadlessFrameCount == 900 || sHeadlessFrameCount == 995) {
                    uint16_t testLine[MAX_DISPLAY_WIDTH];
                    for (int bg = 1; bg <= 2; bg++) {
                        uint16_t bgcnt = *(uint16_t *)(REG_ADDR_BG0CNT + bg * 2);
                        uint16_t hoffs = *(uint16_t *)(REG_ADDR_BG0HOFS + bg * 4);
                        uint16_t voffs = *(uint16_t *)(REG_ADDR_BG0VOFS + bg * 4);
                        for (int y = 0; y < (int)gDisplayHeight; y += 7) {
                            memset(testLine, 0, gDisplayWidth * sizeof(uint16_t));
                            RenderBGScanline(bg, bgcnt, hoffs, voffs, y, testLine, gDisplayWidth, (const uint16_t *)PLTT);
                            bool outY = (y + gCamera.y >= 288);
                            for (int x = 0; x < (int)gDisplayWidth; x++) {
                                bool outX = (x + gCamera.x >= 576);
                                if ((outX || outY) && testLine[x] != 0) {
                                    fprintf(stderr, "[FIXES_TEST] FAIL: WorldSelect BG%d leaked OOB tile at (%d,%d) cam=(%ld,%ld)\n", bg, x,
                                            y, (long)gCamera.x, (long)gCamera.y);
                                    exit(1);
                                }
                            }
                        }
                    }
                }
                printf("[FIXES_TEST] WorldSelect frame=%d size=%ux%u bgSrc=(%d,%d,%d,%d) passed\n", sHeadlessFrameCount, gDisplayWidth,
                       gDisplayHeight, bx, by, bw, bh);
            } else if (sHeadlessFrameCount == 901) {
                VideoConfig_SetCameraZoom(1.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sHeadlessFrameCount == 941) {
                VideoConfig_SetCameraZoom(2.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sHeadlessFrameCount == 981) {
                VideoConfig_SetAspectRatio(ASPECT_21_9);
                VideoConfig_SetCameraZoom(0.50f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
            } else if (sHeadlessFrameCount == 1005) {
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                VideoConfig_SetAspectRatio(ASPECT_16_9);
                VideoConfig_SetCameraZoom(1.00f);
                gCameraZoomCurrent = gCameraZoomTarget;
                VideoConfig_RecalculateViewport();
                gPlayers[PLAYER_1].charFlags.character = CREAM;
                gPlayers[PLAYER_1].charFlags.someIndex = 1;
                gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
                gPlayers[PLAYER_2].charFlags.character = SONIC;
                gPlayers[PLAYER_2].charFlags.someIndex = 2;
                gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
                WarpToMap(LEVEL_INDEX(ZONE_2, ACT_1), 0);
                printf("[FIXES_TEST] Warped to ZONE_2 ACT_1 for GoalRing test (CREAM & SONIC)\n");
            } else if (sHeadlessFrameCount > 1005) {
                static u8 sGoalPhase = 0;
                static u32 sGoalWalkStart = 0;
                static u32 sGoalTouchFrame = 0;
                Player *p1 = &gPlayers[PLAYER_1];
                Player *p2 = &gPlayers[PLAYER_2];

                if (sGoalPhase == 0 && sHeadlessFrameCount > 1030 && gStageData.unk4 == 3 && !(p1->moveState & MOVESTATE_IGNORE_INPUT)) {
                    p1->qWorldX = Q(14732);
                    p1->qWorldY = Q(1744);
                    p2->qWorldX = Q(14692);
                    p2->qWorldY = Q(1744);
                    gCamera.x = 14450;
                    gCamera.y = 1608;
                    sGoalPhase = 1;
                    sGoalWalkStart = sHeadlessFrameCount;
                } else if (sGoalPhase == 1) {
                    if (gStageData.unk4 >= 5) {
                        sGoalPhase = 2;
                        sGoalTouchFrame = sHeadlessFrameCount;
                        printf("[FIXES_TEST] Touched GoalRing at frame %u\n", sGoalTouchFrame);
                    } else {
                        u16 keys = DPAD_RIGHT;
                        if (sHeadlessFrameCount > sGoalWalkStart + 30 && ((sHeadlessFrameCount - sGoalWalkStart) % 30) < 6) {
                            keys |= A_BUTTON;
                        }
                        REG_KEYINPUT = KEYS_MASK ^ keys;
                        if (sHeadlessFrameCount > sGoalWalkStart + 200) {
                            fprintf(stderr, "[FIXES_TEST] FAIL: Timed out reaching GoalRing unk4=%u p1=(%ld,%ld)\n",
                                    (unsigned)gStageData.unk4, (long)I(p1->qWorldX), (long)I(p1->qWorldY));
                            exit(1);
                        }
                    }
                } else if (sGoalPhase == 2 && sHeadlessFrameCount == sGoalTouchFrame + 185) {
                    s32 dx = (s32)I(p1->qWorldX) - (s32)I(p2->qWorldX);
                    s32 dy = (s32)I(p2->qWorldY) - (s32)I(p1->qWorldY);
                    if (dx < 0)
                        dx = -dx;
                    if (dy < 0)
                        dy = -dy;
                    if (gStageData.unk4 < 5 || p1->callback != Player_800D944 || p2->callback != Player_800D944 || dx < 16 || dx > 64
                        || dy > 16) {
                        fprintf(stderr,
                                "[FIXES_TEST] FAIL: GoalRing victory partner mismatch unk4=%u p1=(%ld,%ld) p2=(%ld,%ld) camY=%ld\n",
                                (unsigned)gStageData.unk4, (long)I(p1->qWorldX), (long)I(p1->qWorldY), (long)I(p2->qWorldX),
                                (long)I(p2->qWorldY), (long)gCamera.y);
                        exit(1);
                    }
                    printf("[FIXES_TEST] GoalRing victory partner ground check passed p1=(%ld,%ld) p2=(%ld,%ld) camY=%ld\n",
                           (long)I(p1->qWorldX), (long)I(p1->qWorldY), (long)I(p2->qWorldX), (long)I(p2->qWorldY), (long)gCamera.y);
                    sGoalPhase = 3;
                }
            }
        }
        if (sHeadlessTestBosses) {
            u16 bossKeys = 0;
            RunHeadlessBossesStep(sHeadlessFrameCount, &bossKeys);
            REG_KEYINPUT = KEYS_MASK ^ bossKeys;
        }
        if (sHeadlessTestSpecial) {
            u16 specialKeys = 0;
            RunHeadlessSpecialStep(sHeadlessFrameCount, &specialKeys);
            REG_KEYINPUT = KEYS_MASK ^ specialKeys;
        }
        if (sHeadlessScript > 0) {
            if (sHeadlessScript == 5 && sHeadlessFrameCount >= 2495 && sHeadlessFrameCount < 2525) {
                RunScriptedFrameHooks(sHeadlessScript, sHeadlessFrameCount);
                REG_KEYINPUT = KEYS_MASK ^ Platform_GetKeyInput();
            } else {
                REG_KEYINPUT = KEYS_MASK ^ GetScriptedKeysForFrame(sHeadlessScript, sHeadlessFrameCount);
                RunScriptedFrameHooks(sHeadlessScript, sHeadlessFrameCount);
            }
        }
        VideoConfig_TickCameraZoom();
        Input_TickFrame();
        ModLoader_FireOnFrameUpdate();
        if (sHeadlessRender) {
            bool hasHudOverlay = false;
            DrawFrame(gameImage);
            if (VideoConfig_IsHudOverlayActive()) {
                hasHudOverlay = DrawHudOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
            }
            if (sHasSeparateBg && (OverlayMenu_IsEmbeddedButtonConfig() || OverlayMenu_IsEmbeddedDisplayConfig() || OverlayMenu_IsEmbeddedModsConfig())) {
                uint16_t overlayBuf[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
                size_t pxCount = (size_t)gDisplayWidth * gDisplayHeight;
                memset(overlayBuf, 0, pxCount * sizeof(uint16_t));
                OverlayMenu_RenderInEngine(overlayBuf, gDisplayWidth, gDisplayHeight);
                for (size_t idx = 0; idx < pxCount; idx++) {
                    if (overlayBuf[idx] != 0) {
                        sWorldRgba[idx] = Bgr555ToAbgr8888(overlayBuf[idx], 255);
                    }
                }
            }
            if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0'
                && ((sHeadlessDumpEvery > 0 && (sHeadlessFrameCount % sHeadlessDumpEvery) == 0)
                    || sHeadlessFrameCount == 2 || sHeadlessFrameCount == 30 || sHeadlessFrameCount == 80
                    || sHeadlessFrameCount == 120 || sHeadlessFrameCount == 200 || sHeadlessFrameCount == 260
                    || sHeadlessFrameCount == 295 || sHeadlessFrameCount == 700 || sHeadlessFrameCount == 800
                    || sHeadlessFrameCount == 900 || sHeadlessFrameCount == 940 || sHeadlessFrameCount == 980
                    || sHeadlessFrameCount == 995 || sHeadlessFrameCount == 1100)) {
                char pngPath[512];
                snprintf(pngPath, sizeof(pngPath), "%s/frame_%04d.png", sHeadlessDumpDir, sHeadlessFrameCount);
                if (sHasSeparateBg) {
                    DumpCompositeRgbaPng(pngPath, gDisplayWidth, gDisplayHeight, hasHudOverlay);
                } else {
                    DumpFramePng(pngPath, gameImage, gDisplayWidth, gDisplayHeight, hasHudOverlay);
                }
            }
        } else {
            StepHeadlessScanlines();
        }
        if (sHeadlessDiag
            && ((sHeadlessDumpEvery > 0 && (sHeadlessFrameCount % sHeadlessDumpEvery) == 0)
                || sHeadlessFrameCount == 2 || sHeadlessFrameCount == 30 || sHeadlessFrameCount == 80 || sHeadlessFrameCount == 120
                || sHeadlessFrameCount == 200 || sHeadlessFrameCount == 260 || sHeadlessFrameCount == 295
                || sHeadlessFrameCount == 700 || sHeadlessFrameCount == 800)) {
            LogHeadlessDiagnostics(sHeadlessFrameCount);
        }
        REG_VCOUNT = DISPLAY_HEIGHT + 1;
        HANDLE_VBLANK_INTRS();
        sHeadlessFrameCount++;
        if (sHeadlessMaxFrames > 0 && sHeadlessFrameCount >= sHeadlessMaxFrames) {
            int exitCode = 0;
            if (sHeadlessScript == 4
                && (!sOptTestEntered || !sOptTestExited || !sDispTestEntered || !sDispTestExited || !sModsTestEntered || !sModsTestExited
                    || !sSoftResetTestDone)) {
                fprintf(stderr, "[OPT_TEST] FAIL: opt=(%d,%d) disp=(%d,%d) mods=(%d,%d) reset=%d\n", (int)sOptTestEntered,
                        (int)sOptTestExited, (int)sDispTestEntered, (int)sDispTestExited, (int)sModsTestEntered, (int)sModsTestExited,
                        (int)sSoftResetTestDone);
                exitCode = 1;
            }
            if (sHeadlessScript == 5 && (!sPauseCfgEntered || !sPauseCfgExited)) {
                fprintf(stderr, "[PAUSE_TEST] FAIL: pause=(%d,%d)\n", (int)sPauseCfgEntered, (int)sPauseCfgExited);
                exitCode = 1;
            }
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(exitCode);
        }
        return;
    }

    bool frameAvailable = TRUE;
    static bool sAudioPaused = false;

    while (isRunning) {
        bool didStep = false;
        ProcessSDLEvents();
        OverlayMenu_PollGamepad(sdlWindow, sdlRenderer, &fullScreenFlags);

        bool wantFastForward
            = !(OverlayMenu_IsOpen() || OverlayMenu_IsEmbeddedCapturingInput() || OverlayMenu_IsPauseConfigOpen())
              && Input_IsFastForwardActive();
        if (wantFastForward != speedUp) {
            speedUp = wantFastForward;
            timeScale = speedUp ? SPEEDUP_SCALE : 1.0;
        }
        {
            bool wantAudioPaused = speedUp || paused || OverlayMenu_IsOpen();
            if (sAudioDevice != 0 && wantAudioPaused != sAudioPaused) {
                sAudioPaused = wantAudioPaused;
                if (!sAudioPaused) {
                    SDL_ClearQueuedAudio(sAudioDevice);
                }
                SDL_PauseAudioDevice(sAudioDevice, sAudioPaused ? 1 : 0);
            }
        }

        if (!OverlayMenu_IsOpen() && (!paused || stepOneFrame)) {
            double dt = fixedTimestep / timeScale; // TODO: Fix speedup

            // Hack to emulate the behaviour of threaded sdl
            // it will not add any new values to the accumulator
            // when a new frame was requested within a frame cycle
            if (!newFrameRequested) {
                double deltaTime = 0;

                curGameTime = SDL_GetPerformanceCounter();
                if (stepOneFrame) {
                    deltaTime = dt;
                } else {
                    deltaTime = (double)((curGameTime - lastGameTime) / (double)SDL_GetPerformanceFrequency());
                    if (deltaTime > (dt * 5))
                        deltaTime = dt * 5;
                }
                lastGameTime = curGameTime;

                accumulator += deltaTime;
            } else {
                newFrameRequested = FALSE;
            }

            while (accumulator >= dt) {
                if (sHeadlessTestBosses) {
            u16 bossKeys = 0;
            RunHeadlessBossesStep(sHeadlessFrameCount, &bossKeys);
            REG_KEYINPUT = KEYS_MASK ^ bossKeys;
        }
        if (sHeadlessTestSpecial) {
            u16 specialKeys = 0;
            RunHeadlessSpecialStep(sHeadlessFrameCount, &specialKeys);
            REG_KEYINPUT = KEYS_MASK ^ specialKeys;
        }
        if (sHeadlessScript > 0) {
                    REG_KEYINPUT = KEYS_MASK ^ GetScriptedKeysForFrame(sHeadlessScript, sHeadlessFrameCount);
                    RunScriptedFrameHooks(sHeadlessScript, sHeadlessFrameCount);
                } else {
                    REG_KEYINPUT = KEYS_MASK ^ Platform_GetKeyInput();
                }
                VideoConfig_TickCameraZoom();
                ModLoader_FireOnFrameUpdate();
                if (frameAvailable) {
                    Platform_SyncVideoSurface();
                    VDraw(sdlTexture);
                    frameAvailable = FALSE;
                    didStep = true;

                    HANDLE_VBLANK_INTRS();
                    Input_TickFrame();
                    sHeadlessFrameCount++;

                    accumulator -= dt;
                } else {
                    newFrameRequested = TRUE;
                    return;
                }
            }

            if (paused && stepOneFrame) {
                stepOneFrame = false;
            }
        } else {
            lastGameTime = (double)SDL_GetPerformanceCounter();
            accumulator = 0.0;
        }

        Platform_SyncVideoSurface();
        SDL_Rect worldDstRect;
        Platform_GetWorldDstRect(&worldDstRect);
        SDL_RenderClear(sdlRenderer);
        if (sHasSeparateBg && sdlBgTexture != NULL) {
            SDL_Rect bgSrcRect;
            VideoConfig_GetBgSrcRect(worldDstRect.w, worldDstRect.h, &bgSrcRect.x, &bgSrcRect.y, &bgSrcRect.w, &bgSrcRect.h);
            SDL_RenderCopy(sdlRenderer, sdlBgTexture, &bgSrcRect, &worldDstRect);
        }
        SDL_RenderCopy(sdlRenderer, sdlTexture, NULL, &worldDstRect);
        if (sHasHudOverlay && sdlHudTexture != NULL) {
            SDL_RenderCopy(sdlRenderer, sdlHudTexture, NULL, NULL);
        }
        ModLoader_FireOnHUDRender(sdlRenderer, (u16)gBaseDisplayWidth, (u16)gBaseDisplayHeight);
        OverlayMenu_Render(sdlRenderer, gBaseDisplayWidth, gBaseDisplayHeight, &worldDstRect);
        SDL_SetRenderDrawBlendMode(sdlRenderer, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);

        {
            static int sRetTestStage = 0;
            static int sRetQuickTicks = 0;
            bool shouldDumpWindowPng = false;
            char windowPngPath[512] = "";

            if (sHeadlessScript == 6) {
                if (sHeadlessFrameCount == 30 && sRetTestStage == 0) {
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
                    gStageData.playerIndex = PLAYER_1;
                    gStageData.taskBoss = NULL;
                    gPlayers[PLAYER_1].charFlags.character = SONIC;
                    gPlayers[PLAYER_1].charFlags.playerIndex = PLAYER_1;
                    gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
                    gPlayers[PLAYER_1].charFlags.someIndex = 1;
                    gPlayers[PLAYER_2].charFlags.character = TAILS;
                    gPlayers[PLAYER_2].charFlags.playerIndex = PLAYER_2;
                    gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
                    gPlayers[PLAYER_2].charFlags.someIndex = 2;
                    gPlayers[PLAYER_3].charFlags.someIndex = 0;
                    gPlayers[PLAYER_4].charFlags.someIndex = 0;
                    VideoConfig_SetAspectRatio(ASPECT_16_9);
                    VideoConfig_SetCameraZoom(0.50f);
                    gCameraZoomCurrent = gCameraZoomTarget;
                    WarpToMap(LEVEL_INDEX(ZONE_1, ACT_1), 0);
                    sRetTestStage = 1;
                } else if (sHeadlessFrameCount == 90 && sRetTestStage == 1) {
                    if (!gInGameplayStage) {
                        fprintf(stderr, "[RETURN_TITLE_TEST] FAIL: expected gInGameplayStage=TRUE before Quick Menu\n");
                        exit(1);
                    }
                    OverlayMenu_HandleKeyDown(SDLK_F1, FALSE, sdlWindow, sdlRenderer, &fullScreenFlags);
                    for (int d = 0; d < 7; d++) {
                        OverlayMenu_HandleKeyDown(SDLK_DOWN, FALSE, sdlWindow, sdlRenderer, &fullScreenFlags);
                    }
                    sRetTestStage = 2;
                    sRetQuickTicks = 0;
                } else if (sRetTestStage == 2) {
                    sRetQuickTicks++;
                    if (sRetQuickTicks == 2 && sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
                        shouldDumpWindowPng = true;
                        snprintf(windowPngPath, sizeof(windowPngPath), "%s/quick_menu.png", sHeadlessDumpDir);
                    } else if (sRetQuickTicks >= 3) {
                        OverlayMenu_HandleKeyDown(SDLK_RETURN, FALSE, sdlWindow, sdlRenderer, &fullScreenFlags);
                        sRetTestStage = 3;
                    }
                } else if (sHeadlessFrameCount == 150 && sRetTestStage == 3) {
                    if (OverlayMenu_IsOpen() || paused || gInGameplayStage || gDisplayWidth != 240 || gDisplayHeight != 160) {
                        fprintf(stderr, "[RETURN_TITLE_TEST] FAIL after Quick->Title: open=%d paused=%d inStage=%d size=%ux%u\n",
                                (int)OverlayMenu_IsOpen(), (int)paused, (int)gInGameplayStage, gDisplayWidth, gDisplayHeight);
                        exit(1);
                    }
                    printf("[RETURN_TITLE_TEST] QuickMenu -> Title PASSED (%ux%u, inStage=%d)\n", gDisplayWidth, gDisplayHeight,
                           (int)gInGameplayStage);
                    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
                        shouldDumpWindowPng = true;
                        snprintf(windowPngPath, sizeof(windowPngPath), "%s/after_quick_title.png", sHeadlessDumpDir);
                    }
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    WarpToMap(LEVEL_INDEX(ZONE_1, ACT_1), 0);
                    sRetTestStage = 4;
                } else if (sHeadlessFrameCount == 440 && sRetTestStage == 4) {
                    if (!OverlayMenu_IsPauseConfigOpen()) {
                        fprintf(stderr, "[RETURN_TITLE_TEST] FAIL: Pause->Select menu did not open\n");
                        exit(1);
                    }
                    for (int d = 0; d < 7; d++) {
                        OverlayMenu_HandleKeyDown(SDLK_DOWN, FALSE, sdlWindow, sdlRenderer, &fullScreenFlags);
                    }
                    sRetTestStage = 5;
                } else if (sHeadlessFrameCount == 445 && sRetTestStage == 5) {
                    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
                        shouldDumpWindowPng = true;
                        snprintf(windowPngPath, sizeof(windowPngPath), "%s/pause_menu.png", sHeadlessDumpDir);
                    }
                    OverlayMenu_HandleKeyDown(SDLK_RETURN, FALSE, sdlWindow, sdlRenderer, &fullScreenFlags);
                    sRetTestStage = 6;
                } else if (sHeadlessFrameCount == 505 && sRetTestStage == 6) {
                    if (OverlayMenu_IsPauseConfigOpen() || OverlayMenu_IsOpen() || paused || gInGameplayStage || gDisplayWidth != 240
                        || gDisplayHeight != 160) {
                        fprintf(stderr, "[RETURN_TITLE_TEST] FAIL after Pause->Title: pauseCfg=%d open=%d paused=%d inStage=%d size=%ux%u\n",
                                (int)OverlayMenu_IsPauseConfigOpen(), (int)OverlayMenu_IsOpen(), (int)paused, (int)gInGameplayStage,
                                gDisplayWidth, gDisplayHeight);
                        exit(1);
                    }
                    printf("[RETURN_TITLE_TEST] PauseConfig -> Title PASSED (%ux%u, inStage=%d)\n", gDisplayWidth, gDisplayHeight,
                           (int)gInGameplayStage);
                    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
                        shouldDumpWindowPng = true;
                        snprintf(windowPngPath, sizeof(windowPngPath), "%s/after_pause_title.png", sHeadlessDumpDir);
                    }
                    printf("[RETURN_TITLE_TEST] ALL CHECKS PASSED\n");
                    sRetTestStage = 7;
                    isRunning = false;
                }
            }

            if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0' && !shouldDumpWindowPng
                && ((sHeadlessDumpEvery > 0 && (sHeadlessFrameCount % sHeadlessDumpEvery) == 0)
                    || sHeadlessFrameCount == 30 || sHeadlessFrameCount == 80 || sHeadlessFrameCount == 120 || sHeadlessFrameCount == 200
                    || sHeadlessFrameCount == 260 || sHeadlessFrameCount == 295 || sHeadlessFrameCount == 340
                    || (sHeadlessScript == 4
                        && (sHeadlessFrameCount == 1245 || sHeadlessFrameCount == 1485 || sHeadlessFrameCount == 1580
                            || sHeadlessFrameCount == 1640 || sHeadlessFrameCount == 1700 || sHeadlessFrameCount == 1860
                            || sHeadlessFrameCount == 1950 || sHeadlessFrameCount == 2080 || sHeadlessFrameCount == 2210
                            || sHeadlessFrameCount == 2340 || sHeadlessFrameCount == 2460 || sHeadlessFrameCount == 2560))
                    || (sHeadlessScript == 5
                        && (sHeadlessFrameCount == 2340 || sHeadlessFrameCount == 2390 || sHeadlessFrameCount == 2420
                            || sHeadlessFrameCount == 2450 || sHeadlessFrameCount == 2480 || sHeadlessFrameCount == 2525
                            || sHeadlessFrameCount == 2580)))) {
                shouldDumpWindowPng = true;
                snprintf(windowPngPath, sizeof(windowPngPath), "%s/win_%03d.png", sHeadlessDumpDir, sHeadlessFrameCount);
            }

            if (shouldDumpWindowPng) {
                int rw = 0, rh = 0;
                SDL_GetRendererOutputSize(sdlRenderer, &rw, &rh);
                if (rw > 0 && rh > 0) {
                    u8 *rgba = (u8 *)malloc((size_t)rw * rh * 4);
                    if (rgba != NULL && SDL_RenderReadPixels(sdlRenderer, NULL, SDL_PIXELFORMAT_ABGR8888, rgba, rw * 4) == 0) {
                        FILE *fp = fopen(windowPngPath, "wb");
                        if (fp) {
                            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
                            png_infop info = png_create_info_struct(png);
                            png_init_io(png, fp);
                            png_set_IHDR(png, info, rw, rh, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE,
                                         PNG_FILTER_TYPE_BASE);
                            png_write_info(png, info);
                            u8 *row = (u8 *)malloc((size_t)rw * 3);
                            for (int y = 0; y < rh; y++) {
                                for (int x = 0; x < rw; x++) {
                                    row[x * 3 + 0] = rgba[(y * rw + x) * 4 + 0];
                                    row[x * 3 + 1] = rgba[(y * rw + x) * 4 + 1];
                                    row[x * 3 + 2] = rgba[(y * rw + x) * 4 + 2];
                                }
                                png_write_row(png, row);
                            }
                            free(row);
                            png_write_end(png, NULL);
                            png_destroy_write_struct(&png, &info);
                            fclose(fp);
                        }
                    }
                    free(rgba);
                }
            }
            if (sHeadlessMaxFrames > 0 && sHeadlessFrameCount >= sHeadlessMaxFrames) {
                if (sHeadlessScript == 6 && sRetTestStage != 7) {
                    fprintf(stderr, "[RETURN_TITLE_TEST] FAIL: timed out at stage=%d frame=%d\n", sRetTestStage, sHeadlessFrameCount);
                    exit(1);
                }
                isRunning = false;
            }
        }

#if ENABLE_VRAM_VIEW
        VramDraw(vramTexture);
        SDL_RenderClear(vramRenderer);
        SDL_RenderCopy(vramRenderer, vramTexture, NULL, NULL);
#endif
        if (videoScaleChanged) {
            SDL_SetWindowSize(sdlWindow, gBaseDisplayWidth * videoScale, gBaseDisplayHeight * videoScale);
            videoScaleChanged = false;
        }

        SDL_RenderPresent(sdlRenderer);
#if ENABLE_VRAM_VIEW
        SDL_RenderPresent(vramRenderer);
#endif
        if (!didStep && !gUserSettings.vsync) {
            SDL_Delay(1);
        }
    }

    Settings_Save();
    ModLoader_Shutdown();
    StoreSaveFile();
    CloseSaveFile();
    RomLoader_Shutdown();
    Input_Shutdown();
    if (sAudioDevice != 0) {
        SDL_CloseAudioDevice(sAudioDevice);
        sAudioDevice = 0;
    }

    if (sdlBgTexture != NULL) {
        SDL_DestroyTexture(sdlBgTexture);
    }
    if (sdlHudTexture != NULL) {
        SDL_DestroyTexture(sdlHudTexture);
    }
    if (sdlTexture != NULL) {
        SDL_DestroyTexture(sdlTexture);
    }
    if (sdlRenderer != NULL) {
        SDL_DestroyRenderer(sdlRenderer);
    }
    SDL_DestroyWindow(sdlWindow);
    SDL_Quit();
    exit(0);
#undef RUN_VBLANK_INTRS
}

static void ReadSaveFile(const char *path)
{
    int bytesRead = 0;

    // Check whether the saveFile exists, and create it if not
    sSaveFile = fopen(path, "r+b");
    if (sSaveFile == NULL) {
        sSaveFile = fopen(path, "w+b");
    }

    if (sSaveFile != NULL) {
        fseek(sSaveFile, 0, SEEK_END);
        long fileSize = ftell(sSaveFile);
        fseek(sSaveFile, 0, SEEK_SET);

        if (fileSize > 0) {
            size_t bytesToRead = ((size_t)fileSize < sizeof(FLASH_BASE)) ? (size_t)fileSize : sizeof(FLASH_BASE);
            bytesRead = (int)fread(FLASH_BASE, 1, bytesToRead, sSaveFile);
        }
    } else {
        fprintf(stderr, "Warning: Could not open save file at '%s'. Save writes will be in-memory only.\n", path);
    }

    // Fill the buffer if the savefile was just created or smaller than the buffer itself
    for (int i = bytesRead; i < (int)sizeof(FLASH_BASE); i++) {
        FLASH_BASE[i] = 0xFF;
    }
}

static void StoreSaveFile(void)
{
    if (sSaveFile != NULL) {
        fseek(sSaveFile, 0, SEEK_SET);
        fwrite(FLASH_BASE, 1, sizeof(FLASH_BASE), sSaveFile);
        fflush(sSaveFile);
    }
}

void Platform_StoreSaveFile(void) { StoreSaveFile(); }

static void CloseSaveFile()
{
    if (sSaveFile != NULL) {
        fclose(sSaveFile);
        sSaveFile = NULL;
    }
}

u32 fullScreenFlags = 0;
static SDL_DisplayMode sdlDispMode = { 0 };

void Platform_QueueAudio(const void *data, uint32_t bytesCount)
{
    if (headless || sAudioDevice == 0) {
        return;
    }
    // Reset the audio buffer if we are 10 frames out of sync
    // If this happens it suggests there was some OS level lag
    // in playing audio. The queue length should remain stable at < 10 otherwise
    if (SDL_GetQueuedAudioSize(sAudioDevice) > (bytesCount * 10)) {
        SDL_ClearQueuedAudio(sAudioDevice);
    }

    SDL_QueueAudio(sAudioDevice, data, bytesCount);
    // printf("Queueing %d\n, QueueSize %d\n", bytesCount, SDL_GetQueuedAudioSize(sAudioDevice));
}

void ProcessSDLEvents(void)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        SDL_Keycode keyCode = event.key.keysym.sym;
        Uint16 keyMod = event.key.keysym.mod;

        switch (event.type) {
            case SDL_QUIT:
                isRunning = false;
                break;
            case SDL_CONTROLLERDEVICEADDED:
            case SDL_CONTROLLERDEVICEREMOVED:
            case SDL_JOYDEVICEADDED:
            case SDL_JOYDEVICEREMOVED:
                Input_HandleDeviceEvent(&event);
                break;
            case SDL_KEYUP:
                Input_HandleKeyEvent(event.key.keysym.sym, FALSE);
                break;
            case SDL_KEYDOWN:
                if (keyCode == SDLK_RETURN && (keyMod & KMOD_ALT)) {
                    fullScreenFlags ^= SDL_WINDOW_FULLSCREEN_DESKTOP;
                    if (fullScreenFlags & SDL_WINDOW_FULLSCREEN_DESKTOP) {
                        preFullscreenVideoScale = videoScale;
                    } else {
                        videoScale = preFullscreenVideoScale;
                    }
                    SDL_SetWindowFullscreen(sdlWindow, fullScreenFlags);
                    gUserSettings.fullscreen = (fullScreenFlags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? TRUE : FALSE;
                    Settings_Save();
                } else if (keyCode == SDLK_r && (keyMod & (KMOD_LCTRL | KMOD_RCTRL))) {
                    paused = false;
                    stepOneFrame = false;
                    DoSoftReset();
                } else if (OverlayMenu_HandleKeyDown(keyCode, event.key.repeat != 0, sdlWindow, sdlRenderer, &fullScreenFlags)) {
                    break;
                } else {
                    Input_HandleKeyEvent(keyCode, TRUE);
                    if (keyCode == SDLK_p && (keyMod & (KMOD_LCTRL | KMOD_RCTRL))) {
                        paused = !paused;
                    } else if (!Input_IsKeyBoundToAction(keyCode)) {
                        switch (keyCode) {
                            case SDLK_F2:
                                VideoConfig_CycleAspectRatio();
                                break;
                            case SDLK_LEFTBRACKET:
                            case SDLK_MINUS:
                                VideoConfig_StepCameraZoom(-1);
                                break;
                            case SDLK_RIGHTBRACKET:
                            case SDLK_EQUALS:
                                VideoConfig_StepCameraZoom(+1);
                                break;
                            case SDLK_0:
                                VideoConfig_ResetCameraZoom();
                                break;
                            case SDLK_F10:
                                paused = true;
                                stepOneFrame = true;
                                break;
                        }
                    }
                }
                break;
            case SDL_MOUSEBUTTONDOWN: {
                float lx = 0.0f;
                float ly = 0.0f;
                SDL_Rect worldDstRect;
                Platform_GetWorldDstRect(&worldDstRect);
                if (sdlRenderer != NULL) {
                    SDL_RenderWindowToLogical(sdlRenderer, event.button.x, event.button.y, &lx, &ly);
                }
                if (!OverlayMenu_HandleMouseButtonDown(event.button.button, (int)lx, (int)ly, gBaseDisplayWidth, gBaseDisplayHeight,
                                                      &worldDstRect, sdlWindow, sdlRenderer, &fullScreenFlags)) {
                    Input_HandleMouseButtonEvent(event.button.button, TRUE);
                }
                break;
            }
            case SDL_MOUSEBUTTONUP:
                Input_HandleMouseButtonEvent(event.button.button, FALSE);
                break;
            case SDL_MOUSEWHEEL:
                if (!OverlayMenu_HandleMouseWheel(event.wheel.y)) {
                    if (!Input_HandleMouseWheelEvent(event.wheel.y)) {
                        if (event.wheel.y > 0) {
                            VideoConfig_StepCameraZoom(+1);
                        } else if (event.wheel.y < 0) {
                            VideoConfig_StepCameraZoom(-1);
                        }
                    }
                }
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    VideoConfig_OnWindowResized(event.window.data1, event.window.data2);
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST || event.window.event == SDL_WINDOWEVENT_MINIMIZED) {
                    Input_ClearTransientState();
                }
                break;
        }
    }
}

u16 Platform_GetKeyInput(void)
{
    if (OverlayMenu_IsOpen() || OverlayMenu_IsEmbeddedCapturingInput() || OverlayMenu_IsPauseConfigOpen()) {
        return 0;
    }

    u16 combined = Input_GetGbaKeyMask();

#ifdef _WIN32
    SharedKeys gamepadKeys = GetXInputKeys();

    speedUp = (gamepadKeys & KEY_SPEEDUP) ? true : false;

    if (speedUp) {
        timeScale = SPEEDUP_SCALE;
        if (sAudioDevice != 0)
            SDL_PauseAudioDevice(sAudioDevice, 1);
    } else {
        timeScale = 1.0f;
        if (sAudioDevice != 0)
            SDL_PauseAudioDevice(sAudioDevice, 0);
    }

    return (gamepadKeys != 0) ? gamepadKeys : combined;
#endif

    return combined;
}

// BIOS function implementations are based on the VBA-M source code.

static uint32_t CPUReadMemory(const void *src) { return *(uint32_t *)src; }

static void CPUWriteMemory(void *dest, uint32_t val) { *(uint32_t *)dest = val; }

static uint16_t CPUReadHalfWord(const void *src) { return *(uint16_t *)src; }

static void CPUWriteHalfWord(void *dest, uint16_t val) { *(uint16_t *)dest = val; }

static uint8_t CPUReadByte(const void *src) { return *(uint8_t *)src; }

static void CPUWriteByte(void *dest, uint8_t val) { *(uint8_t *)dest = val; }

void CpuSet(const void *src, void *dst, u32 cnt)
{
    if (dst == NULL) {
        puts("Attempted to CpuSet to NULL\n");
        return;
    }

    int count = cnt & 0x1FFFFF;

    const u8 *source = src;
    u8 *dest = dst;

    // 32-bit ?
    if ((cnt >> 26) & 1) {
        // assert(((uintptr_t)src & ~3) == (uintptr_t)src);
        // assert(((uintptr_t)dst & ~3) == (uintptr_t)dst);

        // needed for 32-bit mode!
        // source = (u8 *)((uint32_t )source & ~3);
        // dest = (u8 *)((uint32_t )dest & ~3);

        // fill ?
        if ((cnt >> 24) & 1) {
            uint32_t value = CPUReadMemory(source);
            while (count) {
                CPUWriteMemory(dest, value);
                dest += 4;
                count--;
            }
        } else {
            // copy
            while (count) {
                CPUWriteMemory(dest, CPUReadMemory(source));
                source += 4;
                dest += 4;
                count--;
            }
        }
    } else {
        // No align on 16-bit fill?
        // assert(((uintptr_t)src & ~1) == (uintptr_t)src);
        // assert(((uintptr_t)dst & ~1) == (uintptr_t)dst);

        // 16-bit fill?
        if ((cnt >> 24) & 1) {
            uint16_t value = CPUReadHalfWord(source);
            while (count) {
                CPUWriteHalfWord(dest, value);
                dest += 2;
                count--;
            }
        } else {
            // copy
            while (count) {
                CPUWriteHalfWord(dest, CPUReadHalfWord(source));
                source += 2;
                dest += 2;
                count--;
            }
        }
    }
}

void CpuFastSet(const void *src, void *dst, u32 cnt)
{
    if (dst == NULL) {
        puts("Attempted to CpuFastSet to NULL\n");
        return;
    }

    int count = cnt & 0x1FFFFF;

    const u8 *source = src;
    u8 *dest = dst;

    // source = (u8 *)((uint32_t )source & ~3);
    // dest = (u8 *)((uint32_t )dest & ~3);

    // fill?
    if ((cnt >> 24) & 1) {
        uint32_t value = CPUReadMemory(source);
        while (count > 0) {
            // BIOS always transfers 32 bytes at a time
            for (int i = 0; i < 8; i++) {
                CPUWriteMemory(dest, value);
                dest += 4;
            }
            count -= 8;
        }
    } else {
        // copy
        while (count > 0) {
            // BIOS always transfers 32 bytes at a time
            for (int i = 0; i < 8; i++) {
                uint32_t value = CPUReadMemory(source);
                CPUWriteMemory(dest, value);
                source += 4;
                dest += 4;
            }
            count -= 8;
        }
    }
}

void LZ77UnCompVram(const void *src_, void *dest_)
{
    const u8 *src = (const u8 *)src_;
    u8 *dest = dest_;
    int destSize = (src[3] << 16) | (src[2] << 8) | src[1];
    int srcPos = 4;
    int destPos = 0;

    for (;;) {
        unsigned char flags = src[srcPos++];

        for (int i = 0; i < 8; i++) {
            if (flags & 0x80) {
                int blockSize = (src[srcPos] >> 4) + 3;
                int blockDistance = (((src[srcPos] & 0xF) << 8) | src[srcPos + 1]) + 1;

                srcPos += 2;

                int blockPos = destPos - blockDistance;

                // Some Ruby/Sapphire tilesets overflow.
                if (destPos + blockSize > destSize) {
                    blockSize = destSize - destPos;
                    // fprintf(stderr, "Destination buffer overflow.\n");
                    puts("Destination buffer overflow.\n");
                }

                if (blockPos < 0)
                    goto fail;

                for (int j = 0; j < blockSize; j++)
                    dest[destPos++] = dest[blockPos + j];
            } else {
                if (destPos >= destSize)
                    goto fail;

                dest[destPos++] = src[srcPos++];
            }

            if (destPos == destSize) {
                return;
            }

            flags <<= 1;
        }
    }

fail:
    puts("Fatal error while decompressing LZ file.\n");
}

void LZ77UnCompWram(const void *src, void *dst)
{
    const uint8_t *source = src;
    uint8_t *dest = dst;

    uint32_t header = CPUReadMemory(source);
    source += 4;

    int len = header >> 8;

    while (len > 0) {
        uint8_t d = CPUReadByte(source++);

        if (d) {
            for (int i = 0; i < 8; i++) {
                if (d & 0x80) {
                    uint16_t data = CPUReadByte(source++) << 8;
                    data |= CPUReadByte(source++);
                    int length = (data >> 12) + 3;
                    int offset = (data & 0x0FFF);
                    uint8_t *windowOffset = dest - offset - 1;
                    for (int i2 = 0; i2 < length; i2++) {
                        CPUWriteByte(dest++, CPUReadByte(windowOffset++));
                        len--;
                        if (len == 0)
                            return;
                    }
                } else {
                    CPUWriteByte(dest++, CPUReadByte(source++));
                    len--;
                    if (len == 0)
                        return;
                }
                d <<= 1;
            }
        } else {
            for (int i = 0; i < 8; i++) {
                CPUWriteByte(dest++, CPUReadByte(source++));
                len--;
                if (len == 0)
                    return;
            }
        }
    }
}

void RLUnCompWram(const void *src, void *dest)
{
    int remaining = CPUReadMemory(src) >> 8;
    int blockHeader;
    int block;
    src += 4;
    while (remaining > 0) {
        blockHeader = CPUReadByte(src);
        src++;
        if (blockHeader & 0x80) // Compressed?
        {
            blockHeader &= 0x7F;
            blockHeader += 3;
            block = CPUReadByte(src);
            src++;
            while (blockHeader-- && remaining) {
                remaining--;
                CPUWriteByte(dest, block);
                dest++;
            }
        } else // Uncompressed
        {
            blockHeader++;
            while (blockHeader-- && remaining) {
                remaining--;
                u8 byte = CPUReadByte(src);
                src++;
                CPUWriteByte(dest, byte);
                dest++;
            }
        }
    }
}

void RLUnCompVram(const void *src, void *dest)
{
    int remaining = CPUReadMemory(src) >> 8;
    int padding = (4 - remaining) & 0x3;
    int blockHeader;
    int block;
    int halfWord = 0;
    src += 4;
    while (remaining > 0) {
        blockHeader = CPUReadByte(src);
        src++;
        if (blockHeader & 0x80) // Compressed?
        {
            blockHeader &= 0x7F;
            blockHeader += 3;
            block = CPUReadByte(src);
            src++;
            while (blockHeader-- && remaining) {
                remaining--;
                if ((uintptr_t)dest & 1) {
                    halfWord |= block << 8;
                    CPUWriteHalfWord((void *)((uintptr_t)dest ^ 1), halfWord);
                } else
                    halfWord = block;
                dest++;
            }
        } else // Uncompressed
        {
            blockHeader++;
            while (blockHeader-- && remaining) {
                remaining--;
                u8 byte = CPUReadByte(src);
                src++;
                if ((uintptr_t)dest & 1) {
                    halfWord |= byte << 8;
                    CPUWriteHalfWord((void *)((uintptr_t)dest ^ 1), halfWord);
                } else
                    halfWord = byte;
                dest++;
            }
        }
    }
    if ((uintptr_t)dest & 1) {
        padding--;
        dest++;
    }
    for (; padding > 0; padding -= 2, dest += 2)
        CPUWriteHalfWord(dest, 0);
}

const s16 sineTable[256]
    = { (s16)0x0000, (s16)0x0192, (s16)0x0323, (s16)0x04B5, (s16)0x0645, (s16)0x07D5, (s16)0x0964, (s16)0x0AF1, (s16)0x0C7C, (s16)0x0E05,
        (s16)0x0F8C, (s16)0x1111, (s16)0x1294, (s16)0x1413, (s16)0x158F, (s16)0x1708, (s16)0x187D, (s16)0x19EF, (s16)0x1B5D, (s16)0x1CC6,
        (s16)0x1E2B, (s16)0x1F8B, (s16)0x20E7, (s16)0x223D, (s16)0x238E, (s16)0x24DA, (s16)0x261F, (s16)0x275F, (s16)0x2899, (s16)0x29CD,
        (s16)0x2AFA, (s16)0x2C21, (s16)0x2D41, (s16)0x2E5A, (s16)0x2F6B, (s16)0x3076, (s16)0x3179, (s16)0x3274, (s16)0x3367, (s16)0x3453,
        (s16)0x3536, (s16)0x3612, (s16)0x36E5, (s16)0x37AF, (s16)0x3871, (s16)0x392A, (s16)0x39DA, (s16)0x3A82, (s16)0x3B20, (s16)0x3BB6,
        (s16)0x3C42, (s16)0x3CC5, (s16)0x3D3E, (s16)0x3DAE, (s16)0x3E14, (s16)0x3E71, (s16)0x3EC5, (s16)0x3F0E, (s16)0x3F4E, (s16)0x3F84,
        (s16)0x3FB1, (s16)0x3FD3, (s16)0x3FEC, (s16)0x3FFB, (s16)0x4000, (s16)0x3FFB, (s16)0x3FEC, (s16)0x3FD3, (s16)0x3FB1, (s16)0x3F84,
        (s16)0x3F4E, (s16)0x3F0E, (s16)0x3EC5, (s16)0x3E71, (s16)0x3E14, (s16)0x3DAE, (s16)0x3D3E, (s16)0x3CC5, (s16)0x3C42, (s16)0x3BB6,
        (s16)0x3B20, (s16)0x3A82, (s16)0x39DA, (s16)0x392A, (s16)0x3871, (s16)0x37AF, (s16)0x36E5, (s16)0x3612, (s16)0x3536, (s16)0x3453,
        (s16)0x3367, (s16)0x3274, (s16)0x3179, (s16)0x3076, (s16)0x2F6B, (s16)0x2E5A, (s16)0x2D41, (s16)0x2C21, (s16)0x2AFA, (s16)0x29CD,
        (s16)0x2899, (s16)0x275F, (s16)0x261F, (s16)0x24DA, (s16)0x238E, (s16)0x223D, (s16)0x20E7, (s16)0x1F8B, (s16)0x1E2B, (s16)0x1CC6,
        (s16)0x1B5D, (s16)0x19EF, (s16)0x187D, (s16)0x1708, (s16)0x158F, (s16)0x1413, (s16)0x1294, (s16)0x1111, (s16)0x0F8C, (s16)0x0E05,
        (s16)0x0C7C, (s16)0x0AF1, (s16)0x0964, (s16)0x07D5, (s16)0x0645, (s16)0x04B5, (s16)0x0323, (s16)0x0192, (s16)0x0000, (s16)0xFE6E,
        (s16)0xFCDD, (s16)0xFB4B, (s16)0xF9BB, (s16)0xF82B, (s16)0xF69C, (s16)0xF50F, (s16)0xF384, (s16)0xF1FB, (s16)0xF074, (s16)0xEEEF,
        (s16)0xED6C, (s16)0xEBED, (s16)0xEA71, (s16)0xE8F8, (s16)0xE783, (s16)0xE611, (s16)0xE4A3, (s16)0xE33A, (s16)0xE1D5, (s16)0xE075,
        (s16)0xDF19, (s16)0xDDC3, (s16)0xDC72, (s16)0xDB26, (s16)0xD9E1, (s16)0xD8A1, (s16)0xD767, (s16)0xD633, (s16)0xD506, (s16)0xD3DF,
        (s16)0xD2BF, (s16)0xD1A6, (s16)0xD095, (s16)0xCF8A, (s16)0xCE87, (s16)0xCD8C, (s16)0xCC99, (s16)0xCBAD, (s16)0xCACA, (s16)0xC9EE,
        (s16)0xC91B, (s16)0xC851, (s16)0xC78F, (s16)0xC6D6, (s16)0xC626, (s16)0xC57E, (s16)0xC4E0, (s16)0xC44A, (s16)0xC3BE, (s16)0xC33B,
        (s16)0xC2C2, (s16)0xC252, (s16)0xC1EC, (s16)0xC18F, (s16)0xC13B, (s16)0xC0F2, (s16)0xC0B2, (s16)0xC07C, (s16)0xC04F, (s16)0xC02D,
        (s16)0xC014, (s16)0xC005, (s16)0xC000, (s16)0xC005, (s16)0xC014, (s16)0xC02D, (s16)0xC04F, (s16)0xC07C, (s16)0xC0B2, (s16)0xC0F2,
        (s16)0xC13B, (s16)0xC18F, (s16)0xC1EC, (s16)0xC252, (s16)0xC2C2, (s16)0xC33B, (s16)0xC3BE, (s16)0xC44A, (s16)0xC4E0, (s16)0xC57E,
        (s16)0xC626, (s16)0xC6D6, (s16)0xC78F, (s16)0xC851, (s16)0xC91B, (s16)0xC9EE, (s16)0xCACA, (s16)0xCBAD, (s16)0xCC99, (s16)0xCD8C,
        (s16)0xCE87, (s16)0xCF8A, (s16)0xD095, (s16)0xD1A6, (s16)0xD2BF, (s16)0xD3DF, (s16)0xD506, (s16)0xD633, (s16)0xD767, (s16)0xD8A1,
        (s16)0xD9E1, (s16)0xDB26, (s16)0xDC72, (s16)0xDDC3, (s16)0xDF19, (s16)0xE075, (s16)0xE1D5, (s16)0xE33A, (s16)0xE4A3, (s16)0xE611,
        (s16)0xE783, (s16)0xE8F8, (s16)0xEA71, (s16)0xEBED, (s16)0xED6C, (s16)0xEEEF, (s16)0xF074, (s16)0xF1FB, (s16)0xF384, (s16)0xF50F,
        (s16)0xF69C, (s16)0xF82B, (s16)0xF9BB, (s16)0xFB4B, (s16)0xFCDD, (s16)0xFE6E };

void BgAffineSet(struct BgAffineSrcData *src, struct BgAffineDstData *dest, s32 count)
{
    for (s32 i = 0; i < count; i++) {
        s32 cx = src[i].texX;
        s32 cy = src[i].texY;
        s16 dispx = src[i].scrX;
        s16 dispy = src[i].scrY;
        s16 rx = src[i].sx;
        s16 ry = src[i].sy;
        u16 theta = src[i].alpha >> 8;
        s32 a = sineTable[(theta + 0x40) & 255];
        s32 b = sineTable[theta];

        s16 dx = (rx * a) >> 14;
        s16 dmx = (rx * b) >> 14;
        s16 dy = (ry * b) >> 14;
        s16 dmy = (ry * a) >> 14;

        dest[i].pa = dx;
        dest[i].pb = -dmx;
        dest[i].pc = dy;
        dest[i].pd = dmy;

        s32 startx = cx - dx * dispx + dmx * dispy;
        s32 starty = cy - dy * dispx - dmy * dispy;

        dest[i].dx = startx;
        dest[i].dy = starty;
    }
}

void ObjAffineSet(struct ObjAffineSrcData *src, void *dest, s32 count, s32 offset)
{
    for (s32 i = 0; i < count; i++) {
        s16 rx = src[i].xScale;
        s16 ry = src[i].yScale;
        u16 theta = src[i].rotation >> 8;

        s32 a = (s32)sineTable[(theta + 64) & 255];
        s32 b = (s32)sineTable[theta];

        s16 dx = ((s32)rx * a) >> 14;
        s16 dmx = ((s32)rx * b) >> 14;
        s16 dy = ((s32)ry * b) >> 14;
        s16 dmy = ((s32)ry * a) >> 14;

        CPUWriteHalfWord(dest, dx);
        dest += offset;
        CPUWriteHalfWord(dest, -dmx);
        dest += offset;
        CPUWriteHalfWord(dest, dy);
        dest += offset;
        CPUWriteHalfWord(dest, dmy);
        dest += offset;
    }
}

void SoftReset(u32 resetFlags) { }

void SoftResetExram(u32 resetFlags) { }

static const uint16_t bgMapSizes[][2] = {
    { 32, 32 },
    { 64, 32 },
    { 32, 64 },
    { 64, 64 },
};

#define mosaicBGEffectX                      (REG_MOSAIC & 0xF)
#define mosaicBGEffectY                      ((REG_MOSAIC >> 4) & 0xF)
#define mosaicSpriteEffectX                  ((REG_MOSAIC >> 8) & 0xF)
#define mosaicSpriteEffectY                  ((REG_MOSAIC >> 12) & 0xF)
#define applyBGHorizontalMosaicEffect(x)     (x - (x % (mosaicBGEffectX + 1)))
#define applyBGVerticalMosaicEffect(y)       (y - (y % (mosaicBGEffectY + 1)))
#define applySpriteHorizontalMosaicEffect(x) (x - (x % (mosaicSpriteEffectX + 1)))
#define applySpriteVerticalMosaicEffect(y)   (y - (y % (mosaicSpriteEffectY + 1)))

static inline uint32_t Bgr555ToAbgr8888(uint16_t c, uint8_t a)
{
    uint32_t r5 = c & 0x1Fu;
    uint32_t g5 = (c >> 5) & 0x1Fu;
    uint32_t b5 = (c >> 10) & 0x1Fu;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g5 << 3) | (g5 >> 2);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);
    return ((uint32_t)a << 24) | (b8 << 16) | (g8 << 8) | r8;
}

typedef struct {
    bool active;
    const uint8_t *src;
    uintptr_t dst;
    u32 size;
    u16 control;
} BgHdmaSnapshot;

// NOTE: This is the corrected function.
static void RenderBGScanline(int bgNum, uint16_t control, uint16_t hoffs, uint16_t voffs, int lineNum, uint16_t *line,
                             unsigned int viewWidth, const uint16_t *pal)
{
    unsigned int charBaseBlock = (control >> 2) & 3;
    unsigned int screenBaseBlock = (control & BGCNT_SCREENBASE_MASK) >> 8;
    unsigned int bitsPerPixel = ((control >> 7) & 1) ? 8 : 4;

    // Determine background dimensions from the control register
    unsigned int mapWidth = bgMapSizes[control >> 14][0]; // in tiles
    unsigned int mapHeight = bgMapSizes[control >> 14][1]; // in tiles
    unsigned int mapPixelWidth = mapWidth * TILE_WIDTH;
    unsigned int mapPixelHeight = mapHeight * TILE_WIDTH;

    uint8_t *bgtiles = (uint8_t *)BG_CHAR_ADDR(charBaseBlock);
    uint16_t *bgmap = (uint16_t *)BG_SCREEN_ADDR(screenBaseBlock);
    u16 *extMap = Platform_GetExtendedStageMapByScreenBase(screenBaseBlock);
    const u8 *extMapValid = (extMap != NULL) ? Platform_GetExtendedStageMapValidByScreenBase(screenBaseBlock) : NULL;
    bool isUiOverlay = (gInGameplayStage && extMap == NULL && (gUiOverlayBgMask & (1 << bgNum)) != 0);
    int uiOffX = 0;
    int uiOffY = 0;

    // Apply vertical mosaic effect to the entire scanline if enabled
    if (control & BGCNT_MOSAIC) {
        lineNum = applyBGVerticalMosaicEffect(lineNum);
    }

    if (isUiOverlay) {
        VideoConfig_GetUiOverlayOffset(&uiOffX, &uiOffY);
        int localY = lineNum - uiOffY;
        if (localY < 0 || localY >= BG_NATIVE_HEIGHT) {
            return;
        }
        lineNum = localY;
    }

    if (extMap != NULL) {
        bgmap = extMap;
        mapWidth = EXTENDED_BG_MAP_TILES_W;
        mapHeight = EXTENDED_BG_MAP_TILES_H;
        mapPixelWidth = mapWidth * TILE_WIDTH;
        mapPixelHeight = mapHeight * TILE_WIDTH;
        hoffs &= (mapPixelWidth - 1);
        voffs &= (mapPixelHeight - 1);
    } else {
        // GBA hardware masks scroll registers to 9 bits (0-511)
        hoffs &= 0x1FF;
        voffs &= 0x1FF;
    }

    for (unsigned int x = 0; x < viewWidth; x++) {
        unsigned int xx, yy;

        if (isUiOverlay) {
            int localX = (int)x - uiOffX;
            if (localX < 0 || localX >= BG_NATIVE_WIDTH) {
                continue;
            }
            if (control & BGCNT_MOSAIC) {
                xx = applyBGHorizontalMosaicEffect((unsigned int)localX) + hoffs;
            } else {
                xx = (unsigned int)localX + hoffs;
            }
        } else {
            // Calculate the source coordinate in the background map, applying scroll and mosaic
            if (control & BGCNT_MOSAIC) {
                xx = applyBGHorizontalMosaicEffect(x) + hoffs;
            } else {
                xx = x + hoffs;
            }
        }
        yy = lineNum + voffs;

        // Wrap the coordinates based on the background's actual pixel dimensions.
        // This fixes issues with backgrounds that are not 256x256.
        xx &= (mapPixelWidth - 1);
        yy &= (mapPixelHeight - 1);

        // Convert pixel coordinates to tile coordinates
        unsigned int mapX = xx / TILE_WIDTH;
        unsigned int mapY = yy / TILE_WIDTH;

        // Calculate the 1D index into the tilemap. This was the primary source of bugs,
        // as the original code used a hardcoded map width of 32 tiles.
        unsigned int mapIndex = mapY * mapWidth + mapX;

        if (extMapValid != NULL && !extMapValid[mapIndex]) {
            continue;
        }

        uint16_t entry = bgmap[mapIndex];
        unsigned int tileNum = entry & 0x3FF;
        unsigned int paletteNum = (entry >> 12) & 0xF;

#if ENABLE_VRAM_VIEW
        vramPalIdBuffer[tileNum] = paletteNum;
#endif

        // Get the coordinate within the specific tile
        unsigned int tileX = xx % TILE_WIDTH;
        unsigned int tileY = yy % TILE_WIDTH;

        // Handle horizontal and vertical tile flipping
        if (entry & (1 << 10))
            tileX = (TILE_WIDTH - 1) - tileX; // H-flip
        if (entry & (1 << 11))
            tileY = (TILE_WIDTH - 1) - tileY; // V-flip

        // Calculate address of the pixel data and extract the color
        if (bitsPerPixel == 4) {
            uint32_t tileDataOffset = tileNum * TILE_SIZE_4BPP;
            uint32_t pixelByteOffset = (tileY * TILE_WIDTH + tileX) / 2;
            uint8_t pixelPair = bgtiles[tileDataOffset + pixelByteOffset];

            uint8_t pixel;
            if (tileX & 1) {
                pixel = pixelPair >> 4;
            } else {
                pixel = pixelPair & 0xF;
            }

            if (pixel != 0) {
                line[x] = pal[16 * paletteNum + pixel] | 0x8000;
            }
        } else { // 8 bits per pixel
            uint32_t tileDataOffset = tileNum * TILE_SIZE_8BPP;
            uint32_t pixelByteOffset = tileY * TILE_WIDTH + tileX;
            uint8_t pixel = bgtiles[tileDataOffset + pixelByteOffset];

            if (pixel != 0) {
                // For 8bpp tiles, the palette number in the tile entry is ignored.
                // The pixel value is a direct index into the 256-color palette.
                line[x] = pal[pixel] | 0x8000;
            }
        }
    }
}

static inline uint32_t getBgX(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2X;
    } else if (bgNumber == 3) {
        return REG_BG3X;
    }

    return 0;
}

static inline uint32_t getBgY(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2Y;
    } else if (bgNumber == 3) {
        return REG_BG3Y;
    }

    return 0;
}

static inline uint16_t getBgPA(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2PA;
    } else if (bgNumber == 3) {
        return REG_BG3PA;
    }
    return 0;
}

static inline uint16_t getBgPB(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2PB;
    } else if (bgNumber == 3) {
        return REG_BG3PB;
    }

    return 0;
}

static inline uint16_t getBgPC(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2PC;
    } else if (bgNumber == 3) {
        return REG_BG3PC;
    }

    return 0;
}

static inline uint16_t getBgPD(int bgNumber)
{
    if (bgNumber == 2) {
        return REG_BG2PD;
    } else if (bgNumber == 3) {
        return REG_BG3PD;
    }

    return 0;
}

static inline s32 SignExtend28(uint32_t v)
{
    return (v & (1u << 27)) ? (s32)(v | 0xF0000000u) : (s32)(v & 0x0FFFFFFFu);
}

static void RenderRotScaleBGScanline(int bgNum, uint16_t control, s32 currentX, s32 currentY, int lineNum, uint16_t *line)
{
    vBgCnt *bgcnt = (vBgCnt *)&control;
    unsigned int charBaseBlock = bgcnt->charBaseBlock;
    unsigned int screenBaseBlock = bgcnt->screenBaseBlock;
    unsigned int mapWidth = 1 << (4 + (bgcnt->screenSize)); // number of tiles

    uint8_t *bgtiles = (uint8_t *)(VRAM + charBaseBlock * 0x4000);
    uint8_t *bgmap = (uint8_t *)(VRAM + screenBaseBlock * 0x800);
    uint16_t *pal = (uint16_t *)PLTT;

    if (control & BGCNT_MOSAIC)
        lineNum = applyBGVerticalMosaicEffect(lineNum);

    s16 pa = getBgPA(bgNum);
    s16 pb = getBgPB(bgNum);
    s16 pc = getBgPC(bgNum);
    s16 pd = getBgPD(bgNum);

    int sizeX = 128;
    int sizeY = 128;

    switch (bgcnt->screenSize) {
        case 0:
            break;
        case 1:
            sizeX = sizeY = 256;
            break;
        case 2:
            sizeX = sizeY = 512;
            break;
        case 3:
            sizeX = sizeY = 1024;
            break;
    }

    int maskX = sizeX - 1;
    int maskY = sizeY - 1;

    int yshift = ((control >> 14) & 3) + 4;

    /*int dx = pa & 0x7FFF;
    if (pa & 0x8000)
        dx |= 0xFFFF8000;
    int dmx = pb & 0x7FFF;
    if (pb & 0x8000)
        dmx |= 0xFFFF8000;
    int dy = pc & 0x7FFF;
    if (pc & 0x8000)
        dy |= 0xFFFF8000;
    int dmy = pd & 0x7FFF;
    if (pd & 0x8000)
        dmy |= 0xFFFF8000;*/

    int realX = currentX;
    int realY = currentY;
    if (control & BGCNT_MOSAIC) {
        int deltaY = applyBGVerticalMosaicEffect(lineNum) - lineNum;
        realX += (s32)pb * deltaY;
        realY += (s32)pd * deltaY;
    }

    if (bgcnt->areaOverflowMode) {
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            int xxx = (realX >> 8) & maskX;
            int yyy = (realY >> 8) & maskY;

            int tile = bgmap[(xxx >> 3) + ((yyy >> 3) << yshift)];

            int tileX = xxx & 7;
            int tileY = yyy & 7;

            uint8_t pixel = bgtiles[(tile << 6) + (tileY << 3) + tileX];

            if (pixel != 0) {
                line[x] = pal[pixel] | 0x8000;
            }

            realX += pa;
            realY += pc;
        }
    } else {
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            int xxx = (realX >> 8);
            int yyy = (realY >> 8);

            if (xxx < 0 || yyy < 0 || xxx >= sizeX || yyy >= sizeY) {
                // line[x] = 0x80000000;
            } else {
                int tile = bgmap[(xxx >> 3) + ((yyy >> 3) << yshift)];

                int tileX = xxx & 7;
                int tileY = yyy & 7;

                uint8_t pixel = bgtiles[(tile << 6) + (tileY << 3) + tileX];

                if (pixel != 0) {
                    line[x] = pal[pixel] | 0x8000;
                }
            }
            realX += pa;
            realY += pc;
        }
    }
    // the only way i could figure out how to get accurate mosaic on affine bgs
    // luckily i dont think pokemon emerald uses mosaic on affine bgs
    if (control & BGCNT_MOSAIC && mosaicBGEffectX > 0) {
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t color = line[applyBGHorizontalMosaicEffect(x)];
            line[x] = color;
        }
    }
}

const u8 spriteSizes[][2] = {
    { 8, 16 },
    { 8, 32 },
    { 16, 32 },
    { 32, 64 },
};

#define getAlphaBit(x)     ((x >> 15) & 1)
#define getRedChannel(x)   ((x >> 0) & 0x1F)
#define getGreenChannel(x) ((x >> 5) & 0x1F)
#define getBlueChannel(x)  ((x >> 10) & 0x1F)
#define isbgEnabled(x)     ((REG_DISPCNT >> 8) & 0xF) & (1 << x)

static uint16_t alphaBlendColorWithAlpha(uint16_t targetA, uint16_t targetB, uint16_t bldAlpha)
{
    unsigned int eva = bldAlpha & 0x1F;
    unsigned int evb = (bldAlpha >> 8) & 0x1F;
    // shift right by 4 = division by 16
    unsigned int r = ((getRedChannel(targetA) * eva) + (getRedChannel(targetB) * evb)) >> 4;
    unsigned int g = ((getGreenChannel(targetA) * eva) + (getGreenChannel(targetB) * evb)) >> 4;
    unsigned int b = ((getBlueChannel(targetA) * eva) + (getBlueChannel(targetB) * evb)) >> 4;

    if (r > 31)
        r = 31;
    if (g > 31)
        g = 31;
    if (b > 31)
        b = 31;

    return r | (g << 5) | (b << 10) | (1 << 15);
}

static uint16_t alphaBlendColor(uint16_t targetA, uint16_t targetB)
{
    return alphaBlendColorWithAlpha(targetA, targetB, REG_BLDALPHA);
}

static uint16_t alphaBrightnessIncrease(uint16_t targetA)
{
    unsigned int evy = (REG_BLDY & 0x1F);
    unsigned int r = getRedChannel(targetA) + (31 - getRedChannel(targetA)) * evy / 16;
    unsigned int g = getGreenChannel(targetA) + (31 - getGreenChannel(targetA)) * evy / 16;
    unsigned int b = getBlueChannel(targetA) + (31 - getBlueChannel(targetA)) * evy / 16;

    if (r > 31)
        r = 31;
    if (g > 31)
        g = 31;
    if (b > 31)
        b = 31;

    return r | (g << 5) | (b << 10) | (1 << 15);
}

static uint16_t alphaBrightnessDecrease(uint16_t targetA)
{
    unsigned int evy = (REG_BLDY & 0x1F);
    unsigned int r = getRedChannel(targetA) - getRedChannel(targetA) * evy / 16;
    unsigned int g = getGreenChannel(targetA) - getGreenChannel(targetA) * evy / 16;
    unsigned int b = getBlueChannel(targetA) - getBlueChannel(targetA) * evy / 16;

    if (r > 31)
        r = 31;
    if (g > 31)
        g = 31;
    if (b > 31)
        b = 31;

    return r | (g << 5) | (b << 10) | (1 << 15);
}

static bool IsParallaxBgOrBackdropTargetB(u8 activeParallaxMask)
{
    return (REG_BLDCNT & (((uint16_t)activeParallaxMask << 8) | BLDCNT_TGT2_BD)) != 0;
}

static int AlphaBlendWorldSelectTargetB(struct scanlineData *scanline, uint16_t *colorOutput, char prnum, char prsub, int pixelpos,
                                        bool spriteBlendEnabled, u8 activeParallaxMask, bool separateBg)
{
    for (unsigned int blndprnum = prnum; blndprnum <= 3; blndprnum++) {
        if (spriteBlendEnabled == true && getAlphaBit(scanline->spriteLayers[blndprnum][pixelpos]) == 1) {
            *colorOutput = scanline->spriteLayers[blndprnum][pixelpos];
            return 1;
        }

        for (unsigned int blndprsub = prsub; blndprsub < scanline->prioritySortedBgsCount[blndprnum]; blndprsub++) {
            char currLayer = scanline->prioritySortedBgs[blndprnum][blndprsub];
            if (separateBg && (activeParallaxMask & (1 << currLayer)))
                continue;
            if (getAlphaBit(scanline->layers[currLayer][pixelpos]) == 1 && (REG_BLDCNT & (1 << (8 + currLayer))) && isbgEnabled(currLayer)) {
                *colorOutput = scanline->layers[currLayer][pixelpos];
                return 1;
            }
            if (getAlphaBit(scanline->layers[currLayer][pixelpos]) == 1 && isbgEnabled(currLayer) && (separateBg || prnum != blndprnum)) {
                return -1;
            }
        }
        prsub = 0;
    }
    if (!separateBg) {
        if (REG_BLDCNT & BLDCNT_TGT2_BD) {
            *colorOutput = *(uint16_t *)PLTT;
            return 1;
        }
        return -1;
    }
    return 0;
}

#define WINMASK_BG0    (1 << 0)
#define WINMASK_BG1    (1 << 1)
#define WINMASK_BG2    (1 << 2)
#define WINMASK_BG3    (1 << 3)
#define WINMASK_OBJ    (1 << 4)
#define WINMASK_CLR    (1 << 5)
#define WINMASK_WINOUT (1 << 6)

// checks if window horizontal is in bounds and takes account WIN wraparound
static bool winCheckHorizontalBounds(u16 left, u16 right, u16 xpos)
{
    if (left > right)
        return (xpos >= left || xpos < right);
    else
        return (xpos >= left && xpos < right);
}

extern const u8 gOamShapesSizes[12][2];

enum {
    OAM_PASS_WORLD = 0,
    OAM_PASS_OBJWIN = 1,
    OAM_PASS_HUD = 2,
};

// Parts of this code heavily borrowed from NanoboyAdvance.
static void DrawOamSprites(struct scanlineData *scanline, uint16_t vcount, bool windowsEnabled, int pass, u16 viewWidth,
                           u16 viewHeight, u8 activeParallaxMask, bool separateBg)
{
    int i;
    void *objtiles = OBJ_VRAM0;
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    bool winShouldBlendPixel = true;
    bool separateHud = VideoConfig_IsHudOverlayActive();

    int16_t matrix[2][2] = {};

    if (!(REG_DISPCNT & (1 << 6))) {
        puts("2-D OBJ Character mapping not supported.");
    }

    for (i = OAM_ENTRY_COUNT - 1; i >= 0; i--) {
        OamData *oam = &((OamData *)OAM)[i];
        bool isHudEntry = (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD) != 0;
        if (pass == OAM_PASS_HUD) {
            if (!isHudEntry) {
                continue;
            }
        } else if (separateHud && isHudEntry) {
            continue;
        }
        unsigned int width;
        unsigned int height;
        uint16_t *pixels;

        bool isAffine = oam->split.affineMode & 1;
        bool doubleSizeOrDisabled = (oam->split.affineMode >> 1) & 1;
        bool isSemiTransparent = (oam->split.objMode == 1);
        bool isObjWin = (oam->split.objMode == 2);

        if (pass == OAM_PASS_OBJWIN) {
            if (!isObjWin) {
                continue;
            }
        } else if (isObjWin) {
            continue;
        }

        if (!(isAffine) && doubleSizeOrDisabled) // disable for non-affine
        {
            continue;
        }

        s32 index = (oam->split.shape << 2) | oam->split.size;
        width = gOamShapesSizes[index][0];
        height = gOamShapesSizes[index][1];

        int rect_width = width;
        int rect_height = height;

        int half_width = width / 2;
        int half_height = height / 2;

        pixels = scanline->spriteLayers[oam->split.priority];

        int32_t x;
        int32_t y;
        if (gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) {
            x = gOamHwExtX[i];
            y = gOamHwExtY[i];
        } else {
            x = oam->split.x;
            y = oam->split.y;
            if (x >= 256)
                x -= 512;
            if (y >= 160)
                y -= 256;
        }

        if (isAffine) {
            // TODO: there is probably a better way to do this
            u8 matrixNum = oam->split.matrixNum * 4;

            OamData *oam1 = &((OamData *)OAM)[matrixNum];
            OamData *oam2 = &((OamData *)OAM)[matrixNum + 1];
            OamData *oam3 = &((OamData *)OAM)[matrixNum + 2];
            OamData *oam4 = &((OamData *)OAM)[matrixNum + 3];

            matrix[0][0] = oam1->all.affineParam;
            matrix[0][1] = oam2->all.affineParam;
            matrix[1][0] = oam3->all.affineParam;
            matrix[1][1] = oam4->all.affineParam;

            if (doubleSizeOrDisabled) // double size for affine
            {
                rect_width *= 2;
                rect_height *= 2;
                half_width *= 2;
                half_height *= 2;
            }
        } else {
            // Identity
            matrix[0][0] = 0x100;
            matrix[0][1] = 0;
            matrix[1][0] = 0;
            matrix[1][1] = 0x100;
        }

        x += half_width;
        y += half_height;

        // Does this sprite actually draw on this scanline?
        if (vcount >= (y - half_height) && vcount < (y + half_height)) {
            int local_y = (oam->split.mosaic == 1) ? applySpriteVerticalMosaicEffect(vcount) - y : vcount - y;
            int baseTileNum = (gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_TILE) ? (int)gOamHwExtTileNum[i] : (int)oam->split.tileNum;
            int palette = oam->split.paletteNum;
            bool flipX = !isAffine && ((oam->split.matrixNum >> 3) & 1);
            bool flipY = !isAffine && ((oam->split.matrixNum >> 4) & 1);
            bool is8BPP = oam->split.bpp & 1;

            for (int local_x = -half_width; local_x < half_width; local_x++) {
                uint8_t *tiledata = (uint8_t *)objtiles;
                uint16_t *palette = (uint16_t *)(PLTT + (0x200 / 2));
                int local_mosaicX;
                int tex_x;
                int tex_y;

                int global_x = local_x + x;

                if (global_x < 0 || global_x >= (int)viewWidth)
                    continue;

                if (oam->split.mosaic == 1) {
                    // mosaic effect has to be applied to global coordinates otherwise
                    // the mosaic will scroll
                    local_mosaicX = applySpriteHorizontalMosaicEffect(global_x) - x;
                    tex_x = ((matrix[0][0] * local_mosaicX + matrix[0][1] * local_y) >> 8) + (width / 2);
                    tex_y = ((matrix[1][0] * local_mosaicX + matrix[1][1] * local_y) >> 8) + (height / 2);
                } else {
                    tex_x = ((matrix[0][0] * local_x + matrix[0][1] * local_y) >> 8) + (width / 2);
                    tex_y = ((matrix[1][0] * local_x + matrix[1][1] * local_y) >> 8) + (height / 2);
                }

                /* Check if transformed coordinates are inside bounds. */

                if (tex_x >= width || tex_y >= height || tex_x < 0 || tex_y < 0)
                    continue;

                if (flipX)
                    tex_x = width - tex_x - 1;
                if (flipY)
                    tex_y = height - tex_y - 1;

                int tile_x = tex_x % 8;
                int tile_y = tex_y % 8;
                int block_x = tex_x / 8;
                int block_y = tex_y / 8;
                int block_offset = ((block_y * (REG_DISPCNT & 0x40 ? (width / 8) : 16)) + block_x);
                uint16_t pixel = 0;

                if (!is8BPP) {
                    int tileDataIndex = (block_offset + baseTileNum) * 32 + (tile_y * 4) + (tile_x / 2);
                    if (tileDataIndex < 0 || tileDataIndex >= OBJ_VRAM_EXT_SIZE)
                        continue;
                    pixel = tiledata[tileDataIndex];
                    if (tile_x & 1)
                        pixel >>= 4;
                    else
                        pixel &= 0xF;
                    palette += oam->split.paletteNum * 16;
#if ENABLE_VRAM_VIEW
                    vramPalIdBuffer[0x800 + (tileDataIndex / 32)] = 16 + oam->split.paletteNum;
#endif
                } else {
                    int tileDataIndex = (block_offset * 2 + baseTileNum) * 32 + (tile_y * 8) + tile_x;
                    if (tileDataIndex < 0 || tileDataIndex >= OBJ_VRAM_EXT_SIZE)
                        continue;
                    pixel = tiledata[tileDataIndex];
                }

                if (pixel != 0) {
                    uint16_t color = palette[pixel];

                    // if sprite mode is 2 then write to the window mask instead
                    if (pass == OAM_PASS_OBJWIN) {
                        if (global_x >= 0 && global_x < (int)viewWidth && (scanline->winMask[global_x] & WINMASK_WINOUT))
                            scanline->winMask[global_x] = (REG_WINOUT >> 8) & 0x3F;
                        continue;
                    }
                    // this code runs if pixel is to be drawn
                    if (global_x < (int)viewWidth && global_x >= 0) {
                        // check if its enabled in the window (if window is enabled)
                        winShouldBlendPixel = (windowsEnabled == false || scanline->winMask[global_x] & WINMASK_CLR);

                        // has to be separated from the blend mode switch statement
                        // because of OBJ semi transparancy feature
                        uint8_t sprAlpha = 0;
                        bool objAlphaBlended = false;
                        if (pass != OAM_PASS_HUD
                            && ((blendMode == 1 && (REG_BLDCNT & BLDCNT_TGT1_OBJ) && winShouldBlendPixel) || isSemiTransparent)) {
                            uint16_t targetA = color;
                            uint16_t targetB = 0;
                            int hit = AlphaBlendWorldSelectTargetB(scanline, &targetB, oam->split.priority, 0, global_x, false,
                                                                   activeParallaxMask, separateBg);
                            if (hit == 1) {
                                color = alphaBlendColor(targetA, targetB);
                                objAlphaBlended = true;
                            } else if (hit == 0 && separateBg) {
                                bool bgMaskedByWin = windowsEnabled && ((scanline->winMask[global_x] & activeParallaxMask) == 0);
                                if (bgMaskedByWin) {
                                    if (REG_BLDCNT & BLDCNT_TGT2_BD) {
                                        color = alphaBlendColor(targetA, *(uint16_t *)PLTT);
                                        objAlphaBlended = true;
                                    }
                                } else if (IsParallaxBgOrBackdropTargetB(activeParallaxMask)) {
                                    unsigned int eva = REG_BLDALPHA & 0x1Fu;
                                    unsigned int evb = (REG_BLDALPHA >> 8) & 0x1Fu;
                                    if (eva > 16)
                                        eva = 16;
                                    if (evb > 16)
                                        evb = 16;
                                    if (eva + evb <= 16) {
                                        uint8_t a = (uint8_t)((eva * 255u + 8u) / 16u);
                                        if (a == 0) {
                                            continue;
                                        }
                                        if (a == 255) {
                                            a = 254;
                                        }
                                        sprAlpha = a;
                                    } else {
                                        sprAlpha = 255;
                                    }
                                    objAlphaBlended = true;
                                }
                            }
                        }
                        if (pass != OAM_PASS_HUD && !objAlphaBlended && (REG_BLDCNT & BLDCNT_TGT1_OBJ) && winShouldBlendPixel) {
                            switch (blendMode) {
                                case 2:
                                    color = alphaBrightnessIncrease(color);
                                    break;
                                case 3:
                                    color = alphaBrightnessDecrease(color);
                                    break;
                            }
                        }

                        // write pixel to pixel framebuffer
                        pixels[global_x] = color | (1 << 15);
                        if (separateBg) {
                            scanline->spriteAlpha[oam->split.priority][global_x] = sprAlpha;
                        }
                    }
                }
            }
        }
    }
}

static void DrawScanline(uint16_t *pixels, uint16_t vcount, s32 bg2RefX, s32 bg2RefY, s32 bg3RefX, s32 bg3RefY,
                         u8 activeParallaxMask, bool separateBg, uint32_t *worldRowRgba, uint16_t *additiveRow, bool *outHasAdditive)
{
    unsigned int mode = REG_DISPCNT & 3;
    int bgStart = (mode == 2) ? 2 : 0;
    int bgEnd = (mode == 1) ? 3 : 4;
    int bgnum, prnum;
    struct scanlineData scanline;
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    unsigned int xpos;

    // initialize all priority bookkeeping data
    for (int l = 0; l < 4; l++) {
        memset(scanline.layers[l], 0, DISPLAY_WIDTH * sizeof(uint16_t));
        memset(scanline.spriteLayers[l], 0, DISPLAY_WIDTH * sizeof(uint16_t));
        if (separateBg) {
            memset(scanline.spriteAlpha[l], 0, DISPLAY_WIDTH * sizeof(uint8_t));
        }
    }
    memset(scanline.winMask, 0, DISPLAY_WIDTH * sizeof(uint16_t));
    memset(scanline.prioritySortedBgsCount, 0, sizeof(scanline.prioritySortedBgsCount));
    if (separateBg) {
        memset(worldRowRgba, 0, DISPLAY_WIDTH * sizeof(uint32_t));
        memset(additiveRow, 0, DISPLAY_WIDTH * sizeof(uint16_t));
    }

    for (bgnum = bgStart; bgnum < bgEnd; bgnum++) {
        uint16_t bgcnt = *(uint16_t *)(REG_ADDR_BG0CNT + bgnum * 2);
        uint16_t priority;
        scanline.bgcnts[bgnum] = bgcnt;
        scanline.bgtoprio[bgnum] = priority = (bgcnt & 3);

        char priorityCount = scanline.prioritySortedBgsCount[priority];
        scanline.prioritySortedBgs[priority][priorityCount] = bgnum;
        scanline.prioritySortedBgsCount[priority]++;
    }

    switch (mode) {
        case 0:
            // All backgrounds are text mode
            for (bgnum = 3; bgnum >= 0; bgnum--) {
                if (isbgEnabled(bgnum) && !(separateBg && (activeParallaxMask & (1 << bgnum)))) {
                    uint16_t bghoffs = *(uint16_t *)(REG_ADDR_BG0HOFS + bgnum * 4);
                    uint16_t bgvoffs = *(uint16_t *)(REG_ADDR_BG0VOFS + bgnum * 4);

                    RenderBGScanline(bgnum, scanline.bgcnts[bgnum], bghoffs, bgvoffs, vcount, scanline.layers[bgnum], DISPLAY_WIDTH,
                                     (const uint16_t *)PLTT);
                }
            }

            break;
        case 1:
            // BG2 is affine
            bgnum = 2;
            if (isbgEnabled(bgnum)) {
                RenderRotScaleBGScanline(bgnum, scanline.bgcnts[bgnum], bg2RefX, bg2RefY, vcount, scanline.layers[bgnum]);
            }
            // BG0 and BG1 are text mode
            for (bgnum = 1; bgnum >= 0; bgnum--) {
                if (isbgEnabled(bgnum) && !(separateBg && (activeParallaxMask & (1 << bgnum)))) {
                    uint16_t bghoffs = *(uint16_t *)(REG_ADDR_BG0HOFS + bgnum * 4);
                    uint16_t bgvoffs = *(uint16_t *)(REG_ADDR_BG0VOFS + bgnum * 4);

                    RenderBGScanline(bgnum, scanline.bgcnts[bgnum], bghoffs, bgvoffs, vcount, scanline.layers[bgnum], DISPLAY_WIDTH,
                                     (const uint16_t *)PLTT);
                }
            }
            break;
        case 2:
            // BG2 and BG3 are affine
            for (bgnum = 3; bgnum >= 2; bgnum--) {
                if (isbgEnabled(bgnum)) {
                    s32 refX = (bgnum == 2) ? bg2RefX : bg3RefX;
                    s32 refY = (bgnum == 2) ? bg2RefY : bg3RefY;
                    RenderRotScaleBGScanline(bgnum, scanline.bgcnts[bgnum], refX, refY, vcount, scanline.layers[bgnum]);
                }
            }
            break;
        default:
            printf("Video mode %u is unsupported.\n", mode);
            break;
    }

    bool windowsEnabled = false;
    u16 WIN0bottom, WIN0top, WIN0right, WIN0left;
    u16 WIN1bottom, WIN1top, WIN1right, WIN1left;
    bool WIN0enable, WIN1enable;
    WIN0enable = false;
    WIN1enable = false;

    // figure out if WIN0 masks on this scanline
    if (REG_DISPCNT & DISPCNT_WIN0_ON) {
        // acquire the window coordinates

        WIN0bottom = WIN_GET_HIGHER(REG_WIN0V); // y2;
        WIN0top = WIN_GET_LOWER(REG_WIN0V); // y1;
        WIN0right = WIN_GET_HIGHER(REG_WIN0H); // x2
        WIN0left = WIN_GET_LOWER(REG_WIN0H); // x1

        // printf("%d, %d, %d, %d\n", WIN0bottom, WIN0top, WIN0right, WIN0left);
        // figure out WIN Y wraparound and check bounds accordingly
        if (WIN0top > WIN0bottom) {
            if (vcount >= WIN0top || vcount < WIN0bottom)
                WIN0enable = true;
        } else {
            if (vcount >= WIN0top && vcount < WIN0bottom)
                WIN0enable = true;
        }

        windowsEnabled = true;
    }
    // figure out if WIN1 masks on this scanline
    if (REG_DISPCNT & DISPCNT_WIN1_ON) {
        WIN1bottom = WIN_GET_HIGHER(REG_WIN1V); // y2;
        WIN1top = WIN_GET_LOWER(REG_WIN1V); // y1;
        WIN1right = WIN_GET_HIGHER(REG_WIN1H); // x2
        WIN1left = WIN_GET_LOWER(REG_WIN1H); // x1

        if (WIN1top > WIN1bottom) {
            if (vcount >= WIN1top || vcount < WIN1bottom)
                WIN1enable = true;
        } else {
            if (vcount >= WIN1top && vcount < WIN1bottom)
                WIN1enable = true;
        }

        windowsEnabled = true;
    }
    // enable windows if OBJwin is enabled
    if (REG_DISPCNT & DISPCNT_OBJWIN_ON) {
        windowsEnabled = true;
    }

    // draw to pixel mask
    if (windowsEnabled) {
        for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
            // win0 checks
            if (WIN0enable && winCheckHorizontalBounds(WIN0left, WIN0right, xpos))
                scanline.winMask[xpos] = REG_WININ & 0x3F;
            // win1 checks
            else if (WIN1enable && winCheckHorizontalBounds(WIN1left, WIN1right, xpos))
                scanline.winMask[xpos] = (REG_WININ >> 8) & 0x3F;
            else
                scanline.winMask[xpos] = (REG_WINOUT & 0x3F) | WINMASK_WINOUT;
        }
        if (REG_DISPCNT & DISPCNT_OBJWIN_ON) {
            DrawOamSprites(&scanline, vcount, windowsEnabled, OAM_PASS_OBJWIN, DISPLAY_WIDTH, DISPLAY_HEIGHT, activeParallaxMask,
                           separateBg);
        }
    }

    if (!separateBg && (blendMode == 2 || blendMode == 3) && (REG_BLDCNT & BLDCNT_TGT1_BD)) {
        for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
            if (!windowsEnabled || (scanline.winMask[xpos] & WINMASK_CLR)) {
                pixels[xpos] = (blendMode == 2) ? alphaBrightnessIncrease(pixels[xpos]) : alphaBrightnessDecrease(pixels[xpos]);
            }
        }
    }

    if (REG_DISPCNT & DISPCNT_OBJ_ON)
        DrawOamSprites(&scanline, vcount, windowsEnabled, OAM_PASS_WORLD, DISPLAY_WIDTH, DISPLAY_HEIGHT, activeParallaxMask, separateBg);

    // iterate trough every priority in order
    for (prnum = 3; prnum >= 0; prnum--) {
        for (char prsub = scanline.prioritySortedBgsCount[prnum] - 1; prsub >= 0; prsub--) {
            char bgnum = scanline.prioritySortedBgs[prnum][prsub];
            if (separateBg && (activeParallaxMask & (1 << bgnum))) {
                continue;
            }
            // if background is enabled then draw it
            if (isbgEnabled(bgnum)) {
                uint16_t *src = scanline.layers[bgnum];
                // copy all pixels to framebuffer
                for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
                    uint16_t color = src[xpos];
                    bool winEffectEnable = true;

                    if (!getAlphaBit(color))
                        continue; // do nothing if alpha bit is not set

                    if (windowsEnabled) {
                        winEffectEnable = ((scanline.winMask[xpos] & WINMASK_CLR) >> 5);
                        // if bg is disabled inside the window then do not draw the pixel
                        if (!(scanline.winMask[xpos] & 1 << bgnum))
                            continue;
                    }

                    uint8_t bgAlpha = 255;
                    bool isAdditive = false;

                    // blending code
                    if (blendMode != 0 && REG_BLDCNT & (1 << bgnum) && winEffectEnable) {
                        uint16_t targetA = color;
                        uint16_t targetB = 0;

                        switch (blendMode) {
                            case 1: {
                                char isSpriteBlendingEnabled = REG_BLDCNT & BLDCNT_TGT2_OBJ ? 1 : 0;
                                int hit = AlphaBlendWorldSelectTargetB(&scanline, &targetB, prnum, prsub + 1, xpos, isSpriteBlendingEnabled,
                                                                       activeParallaxMask, separateBg);
                                if (hit == 1) {
                                    color = alphaBlendColor(targetA, targetB);
                                } else if (hit == 0 && separateBg) {
                                    bool bgMaskedByWin = windowsEnabled && ((scanline.winMask[xpos] & activeParallaxMask) == 0);
                                    if (bgMaskedByWin) {
                                        if (REG_BLDCNT & BLDCNT_TGT2_BD) {
                                            color = alphaBlendColor(targetA, *(uint16_t *)PLTT);
                                        }
                                    } else if (IsParallaxBgOrBackdropTargetB(activeParallaxMask)) {
                                        unsigned int eva = REG_BLDALPHA & 0x1Fu;
                                        unsigned int evb = (REG_BLDALPHA >> 8) & 0x1Fu;
                                        if (eva > 16)
                                            eva = 16;
                                        if (evb > 16)
                                            evb = 16;
                                        if (eva + evb <= 16) {
                                            uint8_t a = (uint8_t)((eva * 255u + 8u) / 16u);
                                            if (a == 0) {
                                                bgAlpha = 0;
                                            } else {
                                                bgAlpha = a;
                                            }
                                        } else {
                                            isAdditive = true;
                                        }
                                    }
                                }
                            } break;
                            case 2:
                                color = alphaBrightnessIncrease(targetA);
                                break;
                            case 3:
                                color = alphaBrightnessDecrease(targetA);
                                break;
                        }
                    }
                    // write the pixel to scanline buffer output
                    if (separateBg) {
                        if (bgAlpha == 0) {
                            continue;
                        }
                        worldRowRgba[xpos] = Bgr555ToAbgr8888(color, bgAlpha);
                        if (isAdditive) {
                            additiveRow[xpos] = color | 0x8000u;
                            *outHasAdditive = true;
                        } else {
                            additiveRow[xpos] = 0;
                        }
                    } else {
                        pixels[xpos] = color;
                    }
                }
            }
        }
        // draw sprites on current priority
        uint16_t *src = scanline.spriteLayers[prnum];
        for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
            if (getAlphaBit(src[xpos])) {
                // check if sprite pixel draws inside window
                if (windowsEnabled && !(scanline.winMask[xpos] & WINMASK_OBJ))
                    continue;
                // draw the pixel
                if (separateBg) {
                    uint8_t sa = scanline.spriteAlpha[prnum][xpos];
                    if (sa == 0) {
                        worldRowRgba[xpos] = Bgr555ToAbgr8888(src[xpos], 255);
                        additiveRow[xpos] = 0;
                    } else if (sa == 255) {
                        worldRowRgba[xpos] = Bgr555ToAbgr8888(src[xpos], 255);
                        additiveRow[xpos] = src[xpos] | 0x8000u;
                        *outHasAdditive = true;
                    } else {
                        worldRowRgba[xpos] = Bgr555ToAbgr8888(src[xpos], sa);
                        additiveRow[xpos] = 0;
                    }
                } else {
                    pixels[xpos] = src[xpos];
                }
            }
        }
    }

    if (separateBg && windowsEnabled) {
        unsigned int evy = REG_BLDY & 0x1Fu;
        if (evy > 16)
            evy = 16;
        uint8_t fadeAlpha = (uint8_t)((evy * 255u + 8u) / 16u);
        for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
            if (worldRowRgba[xpos] != 0)
                continue;
            if ((scanline.winMask[xpos] & activeParallaxMask) == 0) {
                uint16_t bd = *(uint16_t *)PLTT;
                if ((blendMode == 2 || blendMode == 3) && (REG_BLDCNT & BLDCNT_TGT1_BD) && (scanline.winMask[xpos] & WINMASK_CLR)) {
                    bd = (blendMode == 2) ? alphaBrightnessIncrease(bd) : alphaBrightnessDecrease(bd);
                }
                worldRowRgba[xpos] = Bgr555ToAbgr8888(bd, 255);
            } else if ((blendMode == 2 || blendMode == 3) && fadeAlpha > 0 && (scanline.winMask[xpos] & WINMASK_CLR)
                       && (REG_BLDCNT & (activeParallaxMask | BLDCNT_TGT1_BD))) {
                uint16_t fadeColor = (blendMode == 2) ? 0x7FFFu : 0x0000u;
                worldRowRgba[xpos] = Bgr555ToAbgr8888(fadeColor, fadeAlpha);
            }
        }
    }
}

static u8 ComputeActiveParallaxMask(void)
{
    if (!gInGameplayStage || gParallaxBgMask == 0) {
        return 0;
    }
    unsigned int mode = REG_DISPCNT & 3;
    u8 mask = 0;
    for (int bgnum = 0; bgnum < 4; bgnum++) {
        if (!(gParallaxBgMask & (1 << bgnum)))
            continue;
        if (mode == 2 || (mode == 1 && bgnum >= 2))
            continue;
        if (bgnum == 0 && gIntroBg0Override)
            continue;
        uint16_t bgcnt = *(uint16_t *)(REG_ADDR_BG0CNT + bgnum * 2);
        if ((bgcnt & 3) < 2)
            continue;
        unsigned int screenBaseBlock = (bgcnt & BGCNT_SCREENBASE_MASK) >> 8;
        if (Platform_GetExtendedStageMapByScreenBase(screenBaseBlock) != NULL)
            continue;
        mask |= (u8)(1 << bgnum);
    }
    return mask;
}

static void StepBgHdmaLine(const BgHdmaSnapshot *snap, const uint8_t **srcPtr, uint16_t curHofs[4], uint16_t curVofs[4])
{
    const uint8_t *src = *srcPtr;
    uintptr_t dst = snap->dst;
    bool is32 = (snap->control & DMA_32BIT) != 0;
    u32 dstMode = snap->control & DMA_DEST_MASK;
    u32 srcMode = snap->control & DMA_SRC_MASK;
    size_t step = is32 ? 4u : 2u;

    for (u32 k = 0; k < snap->size; k++) {
        uint32_t val = is32 ? *(const uint32_t *)src : *(const uint16_t *)src;
        for (int b = 0; b < 4; b++) {
            uintptr_t hAddr = (uintptr_t)(REG_ADDR_BG0HOFS + b * 4);
            uintptr_t vAddr = (uintptr_t)(REG_ADDR_BG0VOFS + b * 4);
            if (!is32) {
                if (dst == hAddr)
                    curHofs[b] = (uint16_t)val;
                else if (dst == vAddr)
                    curVofs[b] = (uint16_t)val;
            } else {
                if (dst == hAddr) {
                    curHofs[b] = (uint16_t)(val & 0xFFFFu);
                    curVofs[b] = (uint16_t)((val >> 16) & 0xFFFFu);
                }
            }
        }

        if (dstMode == DMA_DEST_INC || dstMode == DMA_DEST_RELOAD)
            dst += step;
        else if (dstMode == DMA_DEST_DEC)
            dst -= step;

        if (srcMode == DMA_SRC_INC)
            src += step;
        else if (srcMode == DMA_SRC_DEC)
            src -= step;
    }

    *srcPtr = src;
}

static void DrawBackgroundFrame(u8 activeParallaxMask, const uint16_t *plttBeforeWater, const uint16_t *plttAfterWater,
                                int vcountWaterLine, const uint16_t initHofs[4], const uint16_t initVofs[4],
                                const BgHdmaSnapshot *bgHdma)
{
    uint16_t curHofs[4];
    uint16_t curVofs[4];
    uint16_t bgcnts[4];
    char prioSorted[4][4];
    char prioCount[4] = { 0 };
    const uint8_t *bgHdmaSrc = bgHdma->src;
    int bgWaterY = (vcountWaterLine >= 0) ? VideoConfig_WorldYToBgY(vcountWaterLine) : -1;
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    bool deferWindowFade = (REG_DISPCNT & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON)) != 0;

    memcpy(curHofs, initHofs, sizeof(curHofs));
    memcpy(curVofs, initVofs, sizeof(curVofs));

    for (int b = 0; b < 4; b++) {
        bgcnts[b] = *(uint16_t *)(REG_ADDR_BG0CNT + b * 2);
        if (activeParallaxMask & (1 << b)) {
            int pr = bgcnts[b] & 3;
            prioSorted[pr][(int)prioCount[pr]] = (char)b;
            prioCount[pr]++;
        }
    }

    for (int bgY = 0; bgY < BG_NATIVE_HEIGHT; bgY++) {
        const uint16_t *linePal = (bgWaterY >= 0 && bgY >= bgWaterY) ? plttAfterWater : plttBeforeWater;
        uint16_t *dstLine = &bgImage[bgY * BG_NATIVE_WIDTH];
        uint16_t layers[4][BG_NATIVE_WIDTH];

        uint16_t bdColor = linePal[0];
        if (!deferWindowFade && (blendMode == 2 || blendMode == 3) && (REG_BLDCNT & BLDCNT_TGT1_BD)) {
            bdColor = (blendMode == 2) ? alphaBrightnessIncrease(bdColor) : alphaBrightnessDecrease(bdColor);
        }
        for (int x = 0; x < BG_NATIVE_WIDTH; x++) {
            dstLine[x] = bdColor;
        }

        for (int b = 0; b < 4; b++) {
            if ((activeParallaxMask & (1 << b)) && isbgEnabled(b)) {
                memset(layers[b], 0, sizeof(layers[b]));
                RenderBGScanline(b, bgcnts[b], curHofs[b], curVofs[b], bgY, layers[b], BG_NATIVE_WIDTH, linePal);
            }
        }

        for (int pr = 3; pr >= 0; pr--) {
            for (int prsub = prioCount[pr] - 1; prsub >= 0; prsub--) {
                int b = prioSorted[pr][prsub];
                if (!(isbgEnabled(b)))
                    continue;
                uint16_t *src = layers[b];
                for (int x = 0; x < BG_NATIVE_WIDTH; x++) {
                    uint16_t color = src[x];
                    if (!getAlphaBit(color))
                        continue;
                    if (blendMode == 1 && (REG_BLDCNT & (1 << b))) {
                        uint16_t targetB = 0;
                        bool found = false;
                        for (int bpr = pr; bpr <= 3 && !found; bpr++) {
                            int startSub = (bpr == pr) ? (prsub + 1) : 0;
                            for (int bsub = startSub; bsub < prioCount[bpr]; bsub++) {
                                int lower = prioSorted[bpr][bsub];
                                if (getAlphaBit(layers[lower][x]) && isbgEnabled(lower)) {
                                    if (REG_BLDCNT & (1 << (8 + lower))) {
                                        targetB = layers[lower][x];
                                        found = true;
                                    }
                                    goto done_bg_target;
                                }
                            }
                        }
                        if (REG_BLDCNT & BLDCNT_TGT2_BD) {
                            targetB = linePal[0];
                            found = true;
                        }
                    done_bg_target:
                        if (found) {
                            color = alphaBlendColor(color, targetB);
                        }
                    } else if (!deferWindowFade && (blendMode == 2 || blendMode == 3) && (REG_BLDCNT & (1 << b))) {
                        color = (blendMode == 2) ? alphaBrightnessIncrease(color) : alphaBrightnessDecrease(color);
                    }
                    dstLine[x] = color;
                }
            }
        }

        if (bgHdma->active && bgY + 1 < BG_NATIVE_HEIGHT) {
            StepBgHdmaLine(bgHdma, &bgHdmaSrc, curHofs, curVofs);
        }
    }

    for (size_t i = 0; i < (size_t)(BG_NATIVE_WIDTH * BG_NATIVE_HEIGHT); i++) {
        sBgRgba[i] = Bgr555ToAbgr8888(bgImage[i], 255);
    }
}

uint16_t *memsetu16(uint16_t *dst, uint16_t fill, size_t count)
{
    for (int i = 0; i < count; i++) {
        *dst++ = fill;
    }

    return 0;
}

static void DrawFrame(uint16_t *pixels)
{
    int i;
    int j;
    static uint16_t scanlines[MAX_DISPLAY_HEIGHT][MAX_DISPLAY_WIDTH];
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    u8 activeParallaxMask = ComputeActiveParallaxMask();
    uint16_t plttBeforeWater[256];
    uint16_t plttAfterWater[256];
    int vcountWaterLine = -1;
    sLastVCountWaterLine = -1;
    uint16_t initHofs[4] = { 0 };
    uint16_t initVofs[4] = { 0 };
    BgHdmaSnapshot bgHdma = { 0 };
    bool hasAdditive = false;

    if (REG_DISPCNT & DISPCNT_FORCED_BLANK) {
        sHasSeparateBg = false;
        for (size_t k = 0; k < (size_t)DISPLAY_WIDTH * DISPLAY_HEIGHT; k++) {
            pixels[k] = 0xFFFFu;
        }
        OverlayMenu_RenderInEngine(pixels, DISPLAY_WIDTH, DISPLAY_HEIGHT);
        return;
    }

    sHasSeparateBg = (gInGameplayStage && gParallaxBgMask != 0);

    if (sHasSeparateBg) {
        memcpy(plttBeforeWater, PLTT, sizeof(plttBeforeWater));
        memcpy(plttAfterWater, PLTT, sizeof(plttAfterWater));
        for (int b = 0; b < 4; b++) {
            initHofs[b] = *(uint16_t *)(REG_ADDR_BG0HOFS + b * 4);
            initVofs[b] = *(uint16_t *)(REG_ADDR_BG0VOFS + b * 4);
        }
        if (activeParallaxMask != 0) {
            struct DMATransfer *hdma0 = &DMAList[0];
            bool hdma0Active = (hdma0->control & DMA_ENABLE) && (((hdma0->control & DMA_START_MASK) >> 12) == DMA_HBLANK);
            if (hdma0Active) {
                uintptr_t hdma0Dst = (uintptr_t)hdma0->dst;
                size_t hdma0Bytes = (size_t)hdma0->size * ((hdma0->control & DMA_32BIT) ? 4u : 2u);
                for (int b = 0; b < 4; b++) {
                    if (!(activeParallaxMask & (1 << b)))
                        continue;
                    uintptr_t regStart = (uintptr_t)(REG_ADDR_BG0HOFS + b * 4);
                    uintptr_t regEnd = regStart + 4;
                    if (hdma0Dst < regEnd && (hdma0Dst + hdma0Bytes) > regStart) {
                        bgHdma.active = true;
                        bgHdma.src = (const uint8_t *)hdma0->src;
                        bgHdma.dst = hdma0Dst;
                        bgHdma.size = hdma0->size;
                        bgHdma.control = hdma0->control;
                        hdma0->control &= ~DMA_ENABLE;
                        break;
                    }
                }
            }
        }
    }

    s32 bg2RefX = SignExtend28(REG_BG2X);
    s32 bg2RefY = SignExtend28(REG_BG2Y);
    s32 bg3RefX = SignExtend28(REG_BG3X);
    s32 bg3RefY = SignExtend28(REG_BG3Y);
    uint32_t lastBg2X = REG_BG2X;
    uint32_t lastBg2Y = REG_BG2Y;
    uint32_t lastBg3X = REG_BG3X;
    uint32_t lastBg3Y = REG_BG3Y;

    for (i = 0; i < DISPLAY_HEIGHT; i++) {
        REG_VCOUNT = i;
        {
            u16 vcountTarget = ((REG_DISPSTAT & DISPSTAT_VCOUNT_INTR) || gVCountCompare != 0) ? gVCountCompare : ((REG_DISPSTAT >> 8) & 0xFF);
            if (vcountTarget == REG_VCOUNT) {
                REG_DISPSTAT |= DISPSTAT_VCOUNT;
                if ((REG_IME & 1) && (REG_IE & INTR_FLAG_VCOUNT) && (REG_DISPSTAT & DISPSTAT_VCOUNT_INTR)) {
                    gIntrTable[INTR_INDEX_VCOUNT]();
                    if (sHasSeparateBg && vcountWaterLine < 0) {
                        vcountWaterLine = i;
                        sLastVCountWaterLine = i;
                        memcpy(plttAfterWater, PLTT, sizeof(plttAfterWater));
                    }
                }
            }
        }

        if (sHasSeparateBg) {
            sWorldAdditiveBldAlpha[i] = REG_BLDALPHA;
        } else {
            // Render the backdrop color before the each individual scanline.
            // HBlank interrupt code could have changed it inbetween lines.
            memsetu16(scanlines[i], *(uint16_t *)PLTT, DISPLAY_WIDTH);
        }
        DrawScanline(scanlines[i], i, bg2RefX, bg2RefY, bg3RefX, bg3RefY, activeParallaxMask, sHasSeparateBg,
                     &sWorldRgba[i * DISPLAY_WIDTH], &sWorldAdditiveColor[i * DISPLAY_WIDTH], &hasAdditive);

        bg2RefX += (s16)REG_BG2PB;
        bg2RefY += (s16)REG_BG2PD;
        bg3RefX += (s16)REG_BG3PB;
        bg3RefY += (s16)REG_BG3PD;

        REG_DISPSTAT |= INTR_FLAG_HBLANK;

        if (i + 1 < DISPLAY_HEIGHT) {
            const struct DMATransfer *hdma0 = &DMAList[0];
            bool hdma0Active = (hdma0->control & DMA_ENABLE) && (((hdma0->control & DMA_START_MASK) >> 12) == DMA_HBLANK);
            uintptr_t hdma0Dst = hdma0Active ? (uintptr_t)hdma0->dst : 0;
            size_t hdma0Bytes = hdma0Active ? ((size_t)hdma0->size * ((hdma0->control & DMA_32BIT) ? 4u : 2u)) : 0;

            RunDMAs(DMA_HBLANK);

            if ((REG_IME & 1) && (REG_IE & INTR_FLAG_HBLANK) && (REG_DISPSTAT & DISPSTAT_HBLANK_INTR))
                gIntrTable[INTR_INDEX_HBLANK]();

            {
                bool bg2XWritten = hdma0Active && hdma0Dst <= (uintptr_t)&REG_BG2X_H
                                   && (hdma0Dst + hdma0Bytes) > (uintptr_t)&REG_BG2X;
                bool bg2YWritten = hdma0Active && hdma0Dst <= (uintptr_t)&REG_BG2Y_H
                                   && (hdma0Dst + hdma0Bytes) > (uintptr_t)&REG_BG2Y;
                bool bg3XWritten = hdma0Active && hdma0Dst <= (uintptr_t)&REG_BG3X_H
                                   && (hdma0Dst + hdma0Bytes) > (uintptr_t)&REG_BG3X;
                bool bg3YWritten = hdma0Active && hdma0Dst <= (uintptr_t)&REG_BG3Y_H
                                   && (hdma0Dst + hdma0Bytes) > (uintptr_t)&REG_BG3Y;
                if (bg2XWritten || REG_BG2X != lastBg2X) {
                    bg2RefX = SignExtend28(REG_BG2X);
                    lastBg2X = REG_BG2X;
                }
                if (bg2YWritten || REG_BG2Y != lastBg2Y) {
                    bg2RefY = SignExtend28(REG_BG2Y);
                    lastBg2Y = REG_BG2Y;
                }
                if (bg3XWritten || REG_BG3X != lastBg3X) {
                    bg3RefX = SignExtend28(REG_BG3X);
                    lastBg3X = REG_BG3X;
                }
                if (bg3YWritten || REG_BG3Y != lastBg3Y) {
                    bg3RefY = SignExtend28(REG_BG3Y);
                    lastBg3Y = REG_BG3Y;
                }
            }
        } else {
            if ((REG_IME & 1) && (REG_IE & INTR_FLAG_HBLANK) && (REG_DISPSTAT & DISPSTAT_HBLANK_INTR))
                gIntrTable[INTR_INDEX_HBLANK]();
        }

        REG_DISPSTAT &= ~INTR_FLAG_HBLANK;
        REG_DISPSTAT &= ~INTR_FLAG_VCOUNT;
    }

    if (bgHdma.active) {
        DMAList[0].control = bgHdma.control;
    }

    if (sHasSeparateBg) {
        DrawBackgroundFrame(activeParallaxMask, plttBeforeWater, plttAfterWater, vcountWaterLine, initHofs, initVofs, &bgHdma);
        if (hasAdditive) {
            int bx, by, bw, bh;
            VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
            for (i = 0; i < DISPLAY_HEIGHT; i++) {
                int bgY = by + (int)(((long long)i * bh) / DISPLAY_HEIGHT);
                if (bgY < 0)
                    bgY = 0;
                if (bgY >= BG_NATIVE_HEIGHT)
                    bgY = BG_NATIVE_HEIGHT - 1;
                uint16_t bldAlpha = sWorldAdditiveBldAlpha[i];
                for (j = 0; j < DISPLAY_WIDTH; j++) {
                    size_t idx = (size_t)i * DISPLAY_WIDTH + (size_t)j;
                    uint16_t targetA = sWorldAdditiveColor[idx];
                    if (targetA & 0x8000u) {
                        int bgX = bx + (int)(((long long)j * bw) / DISPLAY_WIDTH);
                        if (bgX < 0)
                            bgX = 0;
                        if (bgX >= BG_NATIVE_WIDTH)
                            bgX = BG_NATIVE_WIDTH - 1;
                        uint16_t targetB = bgImage[bgY * BG_NATIVE_WIDTH + bgX];
                        uint16_t blended = alphaBlendColorWithAlpha(targetA, targetB, bldAlpha);
                        sWorldRgba[idx] = Bgr555ToAbgr8888(blended, 255);
                    }
                }
            }
        }
    } else {
        // Copy to screen
        for (i = 0; i < DISPLAY_HEIGHT; i++) {
            uint16_t *src = scanlines[i];
            for (j = 0; j < DISPLAY_WIDTH; j++) {
                pixels[i * DISPLAY_WIDTH + j] = src[j];
            }
        }
        OverlayMenu_RenderInEngine(pixels, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    }
}

#if ENABLE_VRAM_VIEW
void DrawVramView(Uint16 *buffer)
{
    for (int y = 0; y < VRAM_VIEW_HEIGHT / TILE_WIDTH; y++) {
        for (int x = 0; x < VRAM_VIEW_WIDTH / TILE_WIDTH; x++) {
            u16 tileId = y * (VRAM_VIEW_WIDTH / TILE_WIDTH) + x;
            u16 *tileBase = &buffer[(y * VRAM_VIEW_WIDTH + x) * 8];

            for (int ty = 0; ty < TILE_WIDTH; ty++) {
                for (int tx = 0; tx < TILE_WIDTH; tx += 2) {
                    s32 tileIndex = ty * VRAM_VIEW_WIDTH + tx;
                    u16 *dest = &tileBase[tileIndex];

                    int i = (ty * TILE_WIDTH + tx) / 2;
                    u8 *colorPtr = &((u8 *)VRAM)[tileId * 0x20 + i];
                    u8 colorId = colorPtr[0];
                    u8 colA = (colorId & 0xF0) >> 4;
                    u8 colB = (colorId & 0x0F) >> 0;

                    u8 paletteId = vramPalIdBuffer[tileId];
                    dest[0] = PLTT[paletteId * 16 + colB];
                    dest[1] = PLTT[paletteId * 16 + colA];
                }
            }
        }
    }
}

void VramDraw(SDL_Texture *texture)
{
    memset(vramBuffer, 0, sizeof(vramBuffer));
    DrawVramView(vramBuffer);
    SDL_UpdateTexture(texture, NULL, vramBuffer, VRAM_VIEW_WIDTH * sizeof(Uint16));
}
#endif

static bool DrawHudOverlay(uint16_t *pixels, u16 hudW, u16 hudH)
{
    bool hasAnyHud = false;
    struct scanlineData hudScanline;
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    bool fadeHudObj = ((blendMode == 2 || blendMode == 3) && (REG_BLDCNT & BLDCNT_TGT1_OBJ));

    if ((REG_DISPCNT & DISPCNT_FORCED_BLANK) || !(REG_DISPCNT & DISPCNT_OBJ_ON)) {
        return false;
    }

    for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
        if (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD) {
            hasAnyHud = true;
            break;
        }
    }
    if (!hasAnyHud) {
        return false;
    }

    memset(pixels, 0, (size_t)hudW * hudH * sizeof(uint16_t));
    memset(hudScanline.winMask, 0, hudW * sizeof(uint16_t));

    for (u16 y = 0; y < hudH; y++) {
        for (int l = 0; l < 4; l++) {
            memset(hudScanline.spriteLayers[l], 0, hudW * sizeof(uint16_t));
        }
        DrawOamSprites(&hudScanline, y, false, OAM_PASS_HUD, hudW, hudH, 0, false);
        uint16_t *dst = &pixels[y * hudW];
        for (int pr = 3; pr >= 0; pr--) {
            uint16_t *src = hudScanline.spriteLayers[pr];
            for (u16 x = 0; x < hudW; x++) {
                uint16_t c = src[x];
                if (getAlphaBit(c)) {
                    if (fadeHudObj) {
                        c = (blendMode == 2) ? alphaBrightnessIncrease(c) : alphaBrightnessDecrease(c);
                    }
                    dst[x] = c;
                }
            }
        }
    }

    return true;
}

void VDraw(SDL_Texture *texture)
{
    size_t worldPixels = (size_t)DISPLAY_WIDTH * DISPLAY_HEIGHT;
    memset(gameImage, 0, worldPixels * sizeof(uint16_t));
    DrawFrame(gameImage);
    if (sHasSeparateBg) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_UpdateTexture(texture, NULL, sWorldRgba, DISPLAY_WIDTH * sizeof(uint32_t));
        if (sdlBgTexture != NULL) {
            SDL_UpdateTexture(sdlBgTexture, NULL, sBgRgba, BG_NATIVE_WIDTH * sizeof(uint32_t));
        }
    } else {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        for (size_t i = 0; i < worldPixels; i++) {
            sWorldRgba[i] = Bgr555ToAbgr8888(gameImage[i], 255);
        }
        SDL_UpdateTexture(texture, NULL, sWorldRgba, DISPLAY_WIDTH * sizeof(uint32_t));
    }
    if (VideoConfig_IsHudOverlayActive() && sdlHudTexture != NULL) {
        sHasHudOverlay = DrawHudOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
        if (sHasHudOverlay) {
            size_t hudPixels = (size_t)gBaseDisplayWidth * gBaseDisplayHeight;
            for (size_t i = 0; i < hudPixels; i++) {
                uint16_t c = hudImage[i];
                if (c & 0x8000u) {
                    uint32_t r5 = c & 0x1Fu;
                    uint32_t g5 = (c >> 5) & 0x1Fu;
                    uint32_t b5 = (c >> 10) & 0x1Fu;
                    uint32_t r8 = (r5 << 3) | (r5 >> 2);
                    uint32_t g8 = (g5 << 3) | (g5 >> 2);
                    uint32_t b8 = (b5 << 3) | (b5 >> 2);
                    sHudRgba[i] = 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
                } else {
                    sHudRgba[i] = 0;
                }
            }
            SDL_UpdateTexture(sdlHudTexture, NULL, sHudRgba, gBaseDisplayWidth * sizeof(uint32_t));
        }
    } else {
        sHasHudOverlay = false;
    }
    REG_VCOUNT = DISPLAY_HEIGHT + 1; // prep for being in VBlank period
}

u8 BinToBcd(u8 bin)
{
    int placeCounter = 1;
    u8 out = 0;
    do {
        out |= (bin % 10) * placeCounter;
        placeCounter *= 16;
    } while ((bin /= 10) > 0);

    return out;
}

// Following functions taken from mGBA's source
u16 ArcTan(s16 i)
{
    s32 a = -((i * i) >> 14);
    s32 b = ((0xA9 * a) >> 14) + 0x390;
    b = ((b * a) >> 14) + 0x91C;
    b = ((b * a) >> 14) + 0xFB6;
    b = ((b * a) >> 14) + 0x16AA;
    b = ((b * a) >> 14) + 0x2081;
    b = ((b * a) >> 14) + 0x3651;
    b = ((b * a) >> 14) + 0xA2F9;

    return (i * b) >> 16;
}

u16 ArcTan2(s16 x, s16 y)
{
    if (!y) {
        if (x >= 0)
            return 0;
        return 0x8000;
    }
    if (!x) {
        if (y >= 0)
            return 0x4000;
        return 0xC000;
    }
    if (y >= 0) {
        if (x >= 0) {
            if (x >= y)
                return ArcTan((y << 14) / x);
        } else if (-x >= y)
            return ArcTan((y << 14) / x) + 0x8000;
        return 0x4000 - ArcTan((x << 14) / y);
    } else {
        if (x <= 0) {
            if (-x > -y)
                return ArcTan((y << 14) / x) + 0x8000;
        } else if (x >= -y)
            return ArcTan((y << 14) / x) + 0x10000;
        return 0xC000 - ArcTan((x << 14) / y);
    }
}

u16 Sqrt(u32 num)
{
    if (!num)
        return 0;
    u32 lower;
    u32 upper = num;
    u32 bound = 1;
    while (bound < upper) {
        upper >>= 1;
        bound <<= 1;
    }
    while (1) {
        upper = num;
        u32 accum = 0;
        lower = bound;
        while (1) {
            u32 oldLower = lower;
            if (lower <= upper >> 1)
                lower <<= 1;
            if (oldLower >= upper >> 1)
                break;
        }
        while (1) {
            accum <<= 1;
            if (upper >= lower) {
                ++accum;
                upper -= lower;
            }
            if (lower == bound)
                break;
            lower >>= 1;
        }
        u32 oldBound = bound;
        bound += accum;
        bound >>= 1;
        if (bound >= oldBound) {
            bound = oldBound;
            break;
        }
    }
    return bound;
}

int MultiBoot(struct MultiBootParam *mp) { return 0; }
