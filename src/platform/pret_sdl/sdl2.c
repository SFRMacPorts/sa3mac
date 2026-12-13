#include <assert.h>
#include <unistd.h>
#include <dlfcn.h>
#include <png.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

#include <SDL.h>

#include "global.h"
#include "core.h"
#include "code_0_1.h"
#include "malloc_vram.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "constants/songs.h"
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
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_loader.h"
#include "constants/animations.h"
#include "constants/tilemaps.h"
#include "game/sa3/character_select.h"
#include "game/shared/stage/tilemap_table.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/overlay_menu.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/audio/sound_store.h"
#include "platform/shared/runtime_assets.h"
#include "platform/shared/sa3_ui_assets.h"
#include "platform/shared/settings.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/video_config.h"

extern const u8 gOptionsBgPalette[0x200];

#include "platform/shared/audio/audio_out.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/audio/cgb_audio.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"

#ifndef TILE_WIDTH
#define TILE_WIDTH 8
#endif

extern IntrFunc gIntrTable[16];
extern void Player_800D944(Player *);
extern void Player_800DAF4(Player *p);
extern void Player_8005380(Player *p);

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
/* per-pixel opacity of hudImage (meaningful where bit 15 is set): translucent mod drawing */
static uint8_t hudAlpha[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint16_t bgImage[BG_NATIVE_WIDTH * BG_NATIVE_HEIGHT];
static ALIGNED(256) uint32_t sWorldRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sHudRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sBgRgba[BG_NATIVE_WIDTH * BG_NATIVE_HEIGHT];
static uint16_t sWorldAdditiveColor[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static uint16_t sWorldAdditiveBldAlpha[MAX_DISPLAY_HEIGHT];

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
static bool sHeadlessTestAssets = false;
static bool sHeadlessTestLua = false;
static bool sHeadlessTestApi = false;
static bool sHeadlessTestSprites = false;
static bool sHeadlessTestChars = false;
static bool sHeadlessTestChars3c = false;
static bool sHeadlessTestCharSel = false;
static bool sHeadlessTestBosses = false;
static bool sHeadlessTestSpecial = false;
static bool sHeadlessTestAudioApi = false;
static bool sHeadlessTestAudioSfx = false;
static bool sHeadlessTestAudioStream = false;
static bool sHeadlessTestAudioSeq = false;
static bool sHeadlessTestR8 = false;
static bool sHeadlessTestSoundFiles = false;
static bool sHeadlessTestAudio = false;
static bool sHeadlessTestAudioOut = false;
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

static volatile bool32 sApplyModsRequested = FALSE;

void Platform_RequestSoftReset(void) { sSoftResetRequested = TRUE; }

void Platform_RequestSoftResetApplyingMods(void)
{
    sApplyModsRequested = TRUE;
    sSoftResetRequested = TRUE;
}

bool32 Platform_ConsumeApplyModsRequest(void)
{
    bool32 requested = sApplyModsRequested;
    sApplyModsRequested = FALSE;
    return requested;
}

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

/* Headless audio dump (HEADLESS_AUDIO_DUMP=<dir> HEADLESS_AUDIO_SONGS=<first>-<last>):
 * plays each song id on its own from a quiet state and writes exactly what m4aSoundVSync mixes
 * (silent frames included) to <dir>/song_NNNN.wav, 32-bit float stereo 48 kHz.
 * It only reads the mixed buffer, so the simulation is the same with or without it. */
static const char *sAudioDumpDir = NULL;
static int sAudioDumpFirst = 0;
static int sAudioDumpLast = -1;
static int sAudioDumpSong = -1;
static int sAudioDumpFramesLeft = 0;
static int sAudioDumpGap = 0;
static FILE *sAudioDumpWav = NULL;
static u32 sAudioDumpBytes = 0;

#define AUDIO_DUMP_MUSIC_FRAMES 900
#define AUDIO_DUMP_EMPTY_FRAMES  60
/* HEADLESS_AUDIO_TIMING=<gap>,<effect frames> changes these two (to start a sound at another
   point of the engine's 15-frame envelope cycle, or to hear an effect past 3 s). */
static int sAudioDumpEffectFrames = 180;
static int sAudioDumpGapFrames = 30;
#define AUDIO_DUMP_EFFECT_FRAMES sAudioDumpEffectFrames
#define AUDIO_DUMP_GAP_FRAMES    sAudioDumpGapFrames

static void AudioDump_Put32(FILE *f, u32 v)
{
    u8 b[4] = { (u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24) };
    fwrite(b, 1, 4, f);
}

static void AudioDump_Open(int song)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/song_%04d.wav", sAudioDumpDir, song);
    sAudioDumpWav = fopen(path, "wb");
    sAudioDumpBytes = 0;
    if (sAudioDumpWav == NULL) {
        fprintf(stderr, "[AUDIO_DUMP] FAIL: cannot write %s\n", path);
        exit(1);
    }
    fwrite("RIFF", 1, 4, sAudioDumpWav);
    AudioDump_Put32(sAudioDumpWav, 0);
    fwrite("WAVEfmt ", 1, 8, sAudioDumpWav);
    AudioDump_Put32(sAudioDumpWav, 16);
    AudioDump_Put32(sAudioDumpWav, 3 | (2 << 16)); /* IEEE float, 2 channels */
    AudioDump_Put32(sAudioDumpWav, 48000);
    AudioDump_Put32(sAudioDumpWav, 48000 * 8);
    AudioDump_Put32(sAudioDumpWav, 8 | (32 << 16)); /* block align 8, 32 bits */
    fwrite("data", 1, 4, sAudioDumpWav);
    AudioDump_Put32(sAudioDumpWav, 0);
}

static void AudioDump_Close(void)
{
    if (sAudioDumpWav == NULL) {
        return;
    }
    fseek(sAudioDumpWav, 4, SEEK_SET);
    AudioDump_Put32(sAudioDumpWav, 36 + sAudioDumpBytes);
    fseek(sAudioDumpWav, 40, SEEK_SET);
    AudioDump_Put32(sAudioDumpWav, sAudioDumpBytes);
    fclose(sAudioDumpWav);
    sAudioDumpWav = NULL;
}

static float *sAudioCaptureBuf = NULL;
static u32 sAudioCaptureCap = 0;
static u32 *sAudioCaptureCount = NULL;

/* Collect what the mixer produces in memory (the AUDIO and AUDIOOUT checks). NULL stops it. */
void Platform_SetAudioCapture(float *buffer, u32 capacity, u32 *count)
{
    sAudioCaptureBuf = buffer;
    sAudioCaptureCap = capacity;
    sAudioCaptureCount = count;
}

void Platform_CaptureAudio(const float *samples, u32 count)
{
    if (sAudioCaptureBuf != NULL && *sAudioCaptureCount + count <= sAudioCaptureCap) {
        memcpy(sAudioCaptureBuf + *sAudioCaptureCount, samples, count * sizeof(float));
        *sAudioCaptureCount += count;
    }
    if (sAudioDumpWav != NULL) {
        fwrite(samples, sizeof(float), count, sAudioDumpWav);
        sAudioDumpBytes += count * (u32)sizeof(float);
    }
}

/* Called once per headless frame, before the VBlank handler. Returns TRUE when every song is done. */
static bool32 AudioDump_Step(int frame)
{
    if (frame < 30) {
        return FALSE;
    }
    if (frame == 30) {
        /* stop the game's own screens so nothing else starts a sound */
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        m4aMPlayAllStop();
        sAudioDumpSong = sAudioDumpFirst - 1;
        sAudioDumpGap = AUDIO_DUMP_GAP_FRAMES;
        return FALSE;
    }
    if (sAudioDumpFramesLeft > 0) {
        if (--sAudioDumpFramesLeft == 0) {
            AudioDump_Close();
            m4aMPlayAllStop();
            sAudioDumpGap = AUDIO_DUMP_GAP_FRAMES;
        }
        return FALSE;
    }
    if (--sAudioDumpGap > 0) {
        return FALSE;
    }
    if (++sAudioDumpSong > sAudioDumpLast) {
        return TRUE;
    }
    sAudioDumpFramesLeft = (gSongTable[sAudioDumpSong].ms == 0) ? AUDIO_DUMP_MUSIC_FRAMES : AUDIO_DUMP_EFFECT_FRAMES;
    if (gSongTable[sAudioDumpSong].header->trackCount == 0) {
        sAudioDumpFramesLeft = AUDIO_DUMP_EMPTY_FRAMES; /* an id with no tracks */
    }
    AudioDump_Open(sAudioDumpSong);
    m4aSongNumStart((u16)sAudioDumpSong);
    return FALSE;
}

/* ---- SA3_KEY_SCRIPT: timed key presses for the windowed build ---------------------------------
 * Developer tool for recording the real sound output (scripts/audio/record_port_menu.sh). The file
 * has one command per line, times in milliseconds since the window's first frame, in order:
 *     <ms> tap <key>      key down, key up 70 ms later      (<key> is an SDL key name: F1, Return, S …)
 *     <ms> down <key>     <ms> up <key>
 *     <ms> shot <path>    write the window's next frame to a PNG
 *     <ms> quit
 * Keys go in as ordinary SDL keyboard events, so they take the same path as a real key press. */
typedef struct {
    u32 ms;
    int kind; /* 0 down, 1 up, 2 shot, 3 quit */
    SDL_Keycode key;
    char path[256];
} KeyScriptStep;
static KeyScriptStep *sKeyScript = NULL;
static int sKeyScriptCount = 0;
static int sKeyScriptPos = 0;
static u32 sKeyScriptStart = 0;
static bool sKeyScriptStarted = false;
static char sKeyScriptShot[256] = "";

static void KeyScript_Add(u32 ms, int kind, SDL_Keycode key, const char *path)
{
    sKeyScript = (KeyScriptStep *)realloc(sKeyScript, sizeof(KeyScriptStep) * (size_t)(sKeyScriptCount + 1));
    KeyScriptStep *step = &sKeyScript[sKeyScriptCount++];
    step->ms = ms;
    step->kind = kind;
    step->key = key;
    snprintf(step->path, sizeof(step->path), "%s", path ? path : "");
}

static int KeyScript_Compare(const void *a, const void *b)
{
    const KeyScriptStep *x = (const KeyScriptStep *)a, *y = (const KeyScriptStep *)b;
    return (x->ms > y->ms) - (x->ms < y->ms);
}

static bool KeyScript_Load(const char *file)
{
    FILE *fp = fopen(file, "r");
    char line[512];
    int lineNo = 0;
    if (fp == NULL) {
        fprintf(stderr, "[KEY_SCRIPT] FAIL: cannot read %s\n", file);
        return false;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        unsigned ms = 0;
        char cmd[16] = "", arg[256] = "";
        lineNo++;
        if (line[0] == '#' || line[0] == '\n') {
            continue;
        }
        int n = sscanf(line, "%u %15s %255[^\n]", &ms, cmd, arg);
        SDL_Keycode key = (n == 3) ? SDL_GetKeyFromName(arg) : SDLK_UNKNOWN;
        if (n >= 2 && strcmp(cmd, "quit") == 0) {
            KeyScript_Add(ms, 3, SDLK_UNKNOWN, NULL);
        } else if (n == 3 && strcmp(cmd, "shot") == 0) {
            KeyScript_Add(ms, 2, SDLK_UNKNOWN, arg);
        } else if (n == 3 && key != SDLK_UNKNOWN && strcmp(cmd, "tap") == 0) {
            KeyScript_Add(ms, 0, key, NULL);
            KeyScript_Add(ms + 70, 1, key, NULL);
        } else if (n == 3 && key != SDLK_UNKNOWN && (strcmp(cmd, "down") == 0 || strcmp(cmd, "up") == 0)) {
            KeyScript_Add(ms, cmd[0] == 'u', key, NULL);
        } else {
            fprintf(stderr, "[KEY_SCRIPT] FAIL: %s line %d: %s", file, lineNo, line);
            fclose(fp);
            return false;
        }
    }
    fclose(fp);
    if (sKeyScriptCount > 0) {
        qsort(sKeyScript, (size_t)sKeyScriptCount, sizeof(KeyScriptStep), KeyScript_Compare);
    }
    return true;
}

static void KeyScript_Run(void)
{
    if (sKeyScriptPos >= sKeyScriptCount) {
        return;
    }
    if (!sKeyScriptStarted) {
        sKeyScriptStarted = true;
        sKeyScriptStart = SDL_GetTicks();
    }
    u32 now = SDL_GetTicks() - sKeyScriptStart;
    while (sKeyScriptPos < sKeyScriptCount && sKeyScript[sKeyScriptPos].ms <= now) {
        KeyScriptStep *step = &sKeyScript[sKeyScriptPos++];
        if (step->kind == 3) {
            isRunning = false;
        } else if (step->kind == 2) {
            snprintf(sKeyScriptShot, sizeof(sKeyScriptShot), "%s", step->path);
        } else {
            SDL_Event ev;
            SDL_zero(ev);
            ev.type = step->kind == 0 ? SDL_KEYDOWN : SDL_KEYUP;
            ev.key.state = step->kind == 0 ? SDL_PRESSED : SDL_RELEASED;
            ev.key.keysym.sym = step->key;
            ev.key.keysym.scancode = SDL_GetScancodeFromKey(step->key);
            SDL_PushEvent(&ev);
        }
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

    const char *headlessAssetsEnv = getenv("HEADLESS_TEST_ASSETS");
    if (headlessAssetsEnv && strcmp(headlessAssetsEnv, "1") == 0) {
        sHeadlessTestAssets = true;
    }

    const char *headlessLuaEnv = getenv("HEADLESS_TEST_LUA");
    if (headlessLuaEnv && strcmp(headlessLuaEnv, "1") == 0) {
        sHeadlessTestLua = true;
    }

    const char *headlessApiEnv = getenv("HEADLESS_TEST_API");
    if (headlessApiEnv != NULL && headlessApiEnv[0] != '\0' && strcmp(headlessApiEnv, "0") != 0) {
        sHeadlessTestApi = true;
    }
    const char *headlessSpritesEnv = getenv("HEADLESS_TEST_SPRITES");
    if (headlessSpritesEnv && strcmp(headlessSpritesEnv, "1") == 0) {
        sHeadlessTestSprites = true;
    }

    const char *headlessCharsEnv = getenv("HEADLESS_TEST_CHARS");
    if (headlessCharsEnv && strcmp(headlessCharsEnv, "1") == 0) {
        sHeadlessTestChars = true;
    }

    const char *headlessChars3cEnv = getenv("HEADLESS_TEST_CHARS3C");
    if (headlessChars3cEnv && strcmp(headlessChars3cEnv, "1") == 0) {
        sHeadlessTestChars3c = true;
    }

    const char *headlessCharSelEnv = getenv("HEADLESS_TEST_CHARSEL");
    if (headlessCharSelEnv && strcmp(headlessCharSelEnv, "1") == 0) {
        sHeadlessTestCharSel = true;
    }

    const char *headlessBossesEnv = getenv("HEADLESS_TEST_BOSSES");
    if (headlessBossesEnv && strcmp(headlessBossesEnv, "1") == 0) {
        sHeadlessTestBosses = true;
    }

    const char *headlessSpecialEnv = getenv("HEADLESS_TEST_SPECIAL");
    if (headlessSpecialEnv && strcmp(headlessSpecialEnv, "1") == 0) {
        sHeadlessTestSpecial = true;
    }

    const char *headlessAudioApiEnv = getenv("HEADLESS_TEST_AUDIOAPI");
    if (headlessAudioApiEnv && strcmp(headlessAudioApiEnv, "1") == 0) {
        sHeadlessTestAudioApi = true;
    }
    const char *headlessAudioSfxEnv = getenv("HEADLESS_TEST_AUDIOSFX");
    if (headlessAudioSfxEnv && strcmp(headlessAudioSfxEnv, "1") == 0) {
        sHeadlessTestAudioSfx = true;
    }
    const char *headlessAudioStreamEnv = getenv("HEADLESS_TEST_AUDIOSTREAM");
    if (headlessAudioStreamEnv && strcmp(headlessAudioStreamEnv, "1") == 0) {
        sHeadlessTestAudioStream = true;
    }
    const char *headlessAudioSeqEnv = getenv("HEADLESS_TEST_AUDIOSEQ");
    if (headlessAudioSeqEnv && strcmp(headlessAudioSeqEnv, "1") == 0) {
        sHeadlessTestAudioSeq = true;
    }
    const char *headlessR8Env = getenv("HEADLESS_TEST_R8");
    if (headlessR8Env && strcmp(headlessR8Env, "1") == 0) {
        sHeadlessTestR8 = true;
    }
    const char *headlessAudioEnv = getenv("HEADLESS_TEST_AUDIO");
    if (headlessAudioEnv && strcmp(headlessAudioEnv, "1") == 0) {
        sHeadlessTestAudio = true;
    }
    const char *headlessAudioOutEnv = getenv("HEADLESS_TEST_AUDIOOUT");
    if (headlessAudioOutEnv && strcmp(headlessAudioOutEnv, "1") == 0) {
        sHeadlessTestAudioOut = true;
    }
    const char *headlessSoundFilesEnv = getenv("HEADLESS_TEST_SOUNDFILES");
    if (headlessSoundFilesEnv && strcmp(headlessSoundFilesEnv, "1") == 0) {
        sHeadlessTestSoundFiles = true;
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

    sAudioDumpDir = getenv("HEADLESS_AUDIO_DUMP");
    if (sAudioDumpDir != NULL && sAudioDumpDir[0] != '\0' && headless) {
        const char *range = getenv("HEADLESS_AUDIO_SONGS");
        const char *timing = getenv("HEADLESS_AUDIO_TIMING");
        if (timing != NULL && (sscanf(timing, "%d,%d", &sAudioDumpGapFrames, &sAudioDumpEffectFrames) != 2 || sAudioDumpGapFrames < 2
                               || sAudioDumpEffectFrames < 1)) {
            fprintf(stderr, "[AUDIO_DUMP] FAIL: HEADLESS_AUDIO_TIMING must be <gap frames, 2 or more>,<effect frames>\n");
            return 1;
        }
        mkdir(sAudioDumpDir, 0755);
        sAudioDumpFirst = 0;
        sAudioDumpLast = 828;
        if (range != NULL && range[0] != '\0') {
            sscanf(range, "%d-%d", &sAudioDumpFirst, &sAudioDumpLast);
        }
        if (sAudioDumpFirst < 0 || sAudioDumpLast > 828 || sAudioDumpFirst > sAudioDumpLast) {
            fprintf(stderr, "[AUDIO_DUMP] FAIL: HEADLESS_AUDIO_SONGS must be <first>-<last> within 0-828\n");
            return 1;
        }
    } else {
        sAudioDumpDir = NULL;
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

    bool portableSave = headless;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--portable-save") == 0) {
            portableSave = true;
            break;
        }
    }
    Platform_SetPortableMode(portableSave ? TRUE : FALSE);

    Sa3UiAssets_InitFallback();

    if (!RomLoader_Init(argc, argv)) {
        return 1;
    }

    if (!RuntimeAssets_Init()) {
        fprintf(stderr, "Error: Failed to initialize runtime 8bpp assets.\n");
        RomLoader_Shutdown();
        return 1;
    }
    /* samples, voices and songs: read from the extracted files into RAM */
    if (!SoundStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's sound files.\n");
        RomLoader_Shutdown();
        return 1;
    }
    Sa3UiAssets_InitFromGameData(ModSprite_GetTables(), gOptionsBgPalette, (const u8 *)gTilemaps[TM_UNKNOWN_349]->palette);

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

    sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, gUserSettings.vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
    if (sdlRenderer == NULL) {
        fprintf(stderr, "Renderer could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_SetRenderDrawColor(sdlRenderer, 0, 0, 0, 255);
    SDL_RenderClear(sdlRenderer);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    Platform_SyncVideoSurface();

    SDL_AudioSpec want, have;

    SDL_memset(&want, 0, sizeof(want)); /* or SDL_zero(want) */
    want.freq = 48000;
    want.format = AUDIO_F32;
    want.channels = 2;
    want.samples = 1024;
    cgb_audio_init(want.freq);
    AudioOut_Init(want.freq, want.freq / 60);

    sAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (sAudioDevice == 0) {
        SDL_Log("Failed to open audio: %s", SDL_GetError());
    } else {
        if (have.format != AUDIO_F32) /* we let this one thing change. */
            SDL_Log("We didn't get Float32 audio format.");
        SDL_PauseAudioDevice(sAudioDevice, 0);
    }

    {
        const char *keyScript = getenv("SA3_KEY_SCRIPT");
        if (keyScript != NULL && keyScript[0] != '\0' && !headless && !KeyScript_Load(keyScript)) {
            return 1;
        }
    }

    lastGameTime = (double)SDL_GetPerformanceCounter();
    VDraw(sdlTexture);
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

/* Engine HUD sprites plus mod "hud_render" drawing, composed into hudImage (ABGR1555, bit 15 = opaque). */
static bool ComposeHudOverlay(void)
{
    bool has = false;
    memset(hudAlpha, 255, (size_t)gBaseDisplayWidth * gBaseDisplayHeight);
    UiDraw_BindAlphaPlane(hudImage, hudAlpha);
    if (VideoConfig_IsHudOverlayActive()) {
        has = DrawHudOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
    }
    if (ModLoader_HasHUDHooks()) {
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        ModLoader_FireOnHUDRender(hudImage, (u16)gBaseDisplayWidth, (u16)gBaseDisplayHeight);
        has = true;
    }
    if (ModChar_SelectActiveSlot(NULL) >= 0) {
        /* character select: the custom roster strip */
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        has = ModChar_SelectDrawOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight) || has;
    }
    if (ModConsole_IsOpen() || ModConsole_ErrorCount() > 0) {
        /* mod console, or its error badge while closed */
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        has = ModConsole_Draw(hudImage, gBaseDisplayWidth, gBaseDisplayHeight) || has;
    }
    return has;
}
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
            uint32_t hudA = 0;
            u8 hudRgb[3] = { 0, 0, 0 };
            if (hasHudOverlay && gBaseDisplayWidth > 0 && gBaseDisplayHeight > 0) {
                int hudX = (int)(((long long)x * gBaseDisplayWidth) / w);
                if (hudX >= gBaseDisplayWidth)
                    hudX = gBaseDisplayWidth - 1;
                uint16_t hc = hudImage[hudY * gBaseDisplayWidth + hudX];
                if (hc & 0x8000u) {
                    uint32_t r5 = hc & 0x1Fu;
                    uint32_t g5 = (hc >> 5) & 0x1Fu;
                    uint32_t b5 = (hc >> 10) & 0x1Fu;
                    hudA = hudAlpha[hudY * gBaseDisplayWidth + hudX];
                    hudRgb[0] = (u8)((r5 << 3) | (r5 >> 2));
                    hudRgb[1] = (u8)((g5 << 3) | (g5 >> 2));
                    hudRgb[2] = (u8)((b5 << 3) | (b5 >> 2));
                    if (hudA == 255u) {
                        row[x * 3 + 0] = hudRgb[0];
                        row[x * 3 + 1] = hudRgb[1];
                        row[x * 3 + 2] = hudRgb[2];
                        continue;
                    }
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
            if (hudA != 0) {
                /* translucent HUD pixel over the finished game pixel */
                for (int k = 0; k < 3; k++) {
                    row[x * 3 + k] = (u8)((hudRgb[k] * hudA + row[x * 3 + k] * (255u - hudA) + 127u) / 255u);
                }
            }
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
                    uint32_t a = hudAlpha[hudY * gBaseDisplayWidth + hudX];
                    if (a == 255u) {
                        c = hc;
                    } else {
                        uint32_t r = ((hc & 0x1Fu) * a + (c & 0x1Fu) * (255u - a) + 127u) / 255u;
                        uint32_t g = (((hc >> 5) & 0x1Fu) * a + ((c >> 5) & 0x1Fu) * (255u - a) + 127u) / 255u;
                        uint32_t b = (((hc >> 10) & 0x1Fu) * a + ((c >> 10) & 0x1Fu) * (255u - a) + 127u) / 255u;
                        c = (uint16_t)(r | (g << 5) | (b << 10));
                    }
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
    if (!ModLoader_RunLuaSelfTest()) {
        return FALSE;
    }
    printf("[MOD_TEST] PASS (count=%d, zip=TRUE, all_chao=OK, 100_percent_save=OK, lua=OK)\n", count);
    return TRUE;
}

#define ASSETS_CHECK(cond, ...)                                                                                                            \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[ASSETS_TEST] FAIL: " __VA_ARGS__);                                                                                    \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static bool32 RunHeadlessAssetsTest(void)
{
    bool32 ok = TRUE;
    const u8 *rom = RomLoader_GetData();

    gRefSpriteTables = ModSprite_GetTables();

    ASSETS_CHECK(RuntimeAssets_Loaded8bppFromPng(), "8bpp assets were not loaded from PNG");
    ASSETS_CHECK(rom != NULL, "RomLoader_GetData() returned NULL");
    if (rom != NULL) {
        ASSETS_CHECK(memcmp(gObjTiles_8bpp, rom + RUNTIME_OBJ_TILES_8BPP_ROM_OFFSET, RUNTIME_OBJ_TILES_8BPP_SIZE) == 0,
                     "gObjTiles_8bpp decoded from PNG does not match ROM bytes");
        ASSETS_CHECK(memcmp(gUnknown_082B5544, rom + RUNTIME_GB_PLAYER_GFX_ROM_OFFSET, RUNTIME_GB_PLAYER_GFX_SIZE) == 0,
                     "gUnknown_082B5544 decoded from PNG does not match ROM bytes");
    }

    ASSETS_CHECK(!Sa3UiAssets_IsUsingFallbackFont(), "SA3 UI font fell back instead of loading from gSpriteTables");
    ASSETS_CHECK(kSa3UiPal.yellowStripeLight == 0x07DF && kSa3UiPal.cardBorder == 0x033F && kSa3UiPal.cyanOuter == 0x7FC0
                     && kSa3UiPal.white == 0x7FFF && kSa3UiPal.black == 0x0000,
                 "SA3 UI palette mismatch (light=0x%04X border=0x%04X cyan=0x%04X)", kSa3UiPal.yellowStripeLight, kSa3UiPal.cardBorder,
                 kSa3UiPal.cyanOuter);
    ASSETS_CHECK(kSa3UiFont['!' - SA3_UI_FONT_FIRST].width == 3 && kSa3UiFont['!' - SA3_UI_FONT_FIRST].advance == 2,
                 "SA3 UI glyph '!' metrics mismatch (%u,%u)", kSa3UiFont['!' - SA3_UI_FONT_FIRST].width,
                 kSa3UiFont['!' - SA3_UI_FONT_FIRST].advance);
    ASSETS_CHECK(kSa3UiFont['\\' - SA3_UI_FONT_FIRST].width > 0 && UiDraw_MeasureText("DISPLAY / FOV") > 0
                     && UiDraw_MeasureText("MODS") > 0,
                 "SA3 UI font width check failed");

    bool32 displayNonZero = FALSE;
    bool32 modsNonZero = FALSE;
    for (size_t i = 0; i < SA3_OPTIONS_ROW_TILE_BYTES; i++) {
        if (kSa3OptionsDisplayTiles[i] != 0) {
            displayNonZero = TRUE;
        }
        if (kSa3OptionsModsTiles[i] != 0) {
            modsNonZero = TRUE;
        }
    }
    ASSETS_CHECK(displayNonZero && modsNonZero
                     && memcmp(kSa3OptionsDisplayTiles, kSa3OptionsModsTiles, SA3_OPTIONS_ROW_TILE_BYTES) != 0,
                 "Options row tiles invalid (disp=%d mods=%d)", (int)displayNonZero, (int)modsNonZero);

    const Sa3UiGlyph *fbFont = Sa3UiAssets_GetFallbackFont();
    for (int code = SA3_UI_FONT_FIRST + 1; code <= SA3_UI_FONT_LAST; code++) {
        const Sa3UiGlyph *g = &fbFont[code - SA3_UI_FONT_FIRST];
        u16 anyBits = 0;
        for (int r = 0; r < SA3_UI_FONT_HEIGHT; r++) {
            anyBits |= g->bodyRows[r];
        }
        if (g->width == 0 || g->advance == 0 || anyBits == 0) {
            ASSETS_CHECK(FALSE, "Fallback 1bpp glyph %d empty", code);
            break;
        }
    }

    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
        memset(gameImage, 0, sizeof(gameImage));
        UiDraw_BindAlphaPlane(NULL, NULL);
        for (int ry = 4; ry < 44; ry++) {
            u16 rowCol = (ry & 1) ? kSa3UiPal.yellowStripeDark : kSa3UiPal.yellowStripeLight;
            UiDraw_FillRect(gameImage, 240, 160, 4, ry, 232, 1, (ry == 4 || ry == 43) ? kSa3UiPal.cardBorderDark : rowCol, 0);
        }
        UiDraw_Text(gameImage, 240, 160, 10, 10, 230, "SA3 RUNTIME FONT: DISPLAY / MODS", kSa3UiPal.white, kSa3UiPal.yellowStripeLight,
                    kSa3UiPal.black, TRUE, 0);
        UiDraw_Text(gameImage, 240, 160, 10, 26, 230, "0123456789 !?@/\\ []{}", kSa3UiPal.activePillTextTop, kSa3UiPal.activePillTextBot,
                    kSa3UiPal.black, TRUE, 0);

        UiDraw_FillRect(gameImage, 240, 160, 4, 48, 232, 46, UI_DRAW_RGB(24, 32, 56), 0);
        UiDraw_Rect(gameImage, 240, 160, 4, 48, 232, 46, kSa3UiPal.cyanOuter, 0);
        UiDraw_TextWithFont(gameImage, 240, 160, 8, 52, 232, fbFont, "1BPP FALLBACK: ABCDEFGHIJKLMNOPQRSTUVWXYZ", kSa3UiPal.white,
                            kSa3UiPal.yellowStripeLight, kSa3UiPal.black, TRUE, 0);
        UiDraw_TextWithFont(gameImage, 240, 160, 8, 66, 232, fbFont, "abcdefghijklmnopqrstuvwxyz", kSa3UiPal.greenPillFill,
                            kSa3UiPal.greenPillFill, kSa3UiPal.black, TRUE, 0);
        UiDraw_TextWithFont(gameImage, 240, 160, 8, 80, 232, fbFont, "0123456789 !@#$%^&*()[]{}-_=+;:,./?", kSa3UiPal.cyanOuter,
                            kSa3UiPal.white, kSa3UiPal.black, TRUE, 0);

        UiDraw_FillRect(gameImage, 240, 160, 4, 98, 232, 58, UI_DRAW_RGB(16, 48, 72), 0);
        UiDraw_Rect(gameImage, 240, 160, 4, 98, 232, 58, kSa3UiPal.cardBorder, 0);
        UiDraw_Text(gameImage, 240, 160, 10, 102, 230, "8BPP PNG SPRITE (ANIM 859):", kSa3UiPal.white, kSa3UiPal.white, kSa3UiPal.black,
                    TRUE, 0);
        ModSprite_BlitFrameVariant(gameImage, 240, 160, 120, 146, 859, 0, 0, 0);

        char pngPath[512];
        snprintf(pngPath, sizeof(pngPath), "%s/assets_step30.png", sHeadlessDumpDir);
        DumpFramePng(pngPath, gameImage, 240, 160, false);
        printf("[DUMP] Saved %s (240x160)\n", pngPath);
    }

    if (ok) {
        printf("[ASSETS_TEST] PASS (8bpp_png=OK, ui_font=OK, fallback_1bpp=OK, options_rows=OK)\n");
    }
    return ok;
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
    hasHudOverlay = ComposeHudOverlay();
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


/*
 * Mods apply only at start (LUA_MOD_PLAN.md 0.0 rule 10). The checks put a fixture mod in and take
 * it out the way a user does: its files go into (or out of) the mods folder, the order is saved,
 * and the mods are reloaded with no stage and no sound running, as Reset Game does (core.c). They
 * never add or remove a mod while a stage or a sound runs.
 */

/* A character's own sound entry (R8; MOD_SOUND_ABSENT, 0 or a cue), and what the engine's resolver
 * answers for that character with no pair, no Lua state and no game cue. */
#define CHAR_SOUND(def, ev)            ((def)->sounds.cue[MOD_SND_##ev])
#define CHAR_ENGINE_SOUND(rosterId, ev) ModChar_SoundCueForPair((rosterId), -1, FALSE, MOD_SND_##ev, 0)

/* <malloc/malloc.h>, declared here because that header brings in a macro the GBA headers also define */
typedef struct {
    unsigned blocks_in_use;
    size_t size_in_use;
    size_t max_size_in_use;
    size_t size_allocated;
} StrMallocStatistics;
extern void malloc_zone_statistics(void *zone, StrMallocStatistics *stats);

/* Bytes allocated now. The address sanitizer's zone reports everything ever allocated as in use,
 * so when the sanitizer is in the program its own count of live bytes is asked. */
static size_t Check_MemoryInUse(void)
{
    size_t (*live)(void) = (size_t (*)(void))dlsym(RTLD_DEFAULT, "__sanitizer_get_current_allocated_bytes");
    if (live != NULL) {
        return live();
    }
    StrMallocStatistics stats;
    memset(&stats, 0, sizeof(stats));
    malloc_zone_statistics(NULL, &stats);
    return stats.size_in_use;
}

/* Nothing of the game runs: no stage task, no sound of the game's or of a mod's. */
static void Check_StopGame(void)
{
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    m4aMPlayAllStop();
    ModAudio_StopBus(MOD_AUDIO_BUS_MASTER, 0.0f);
}

/* Enables exactly the mod `onlyId` (NULL: none) among those in the mods folder, saves the order
 * and reloads with nothing of the game running. FALSE when `onlyId` is not in the folder. */
static bool32 Check_ApplyOnly(const char *onlyId)
{
    int found = 0;
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 on = (onlyId != NULL && !m->missing && strcmp(m->id, onlyId) == 0);
            ModLoader_SetModEnabled(i, on);
            found += on ? 1 : 0;
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    return onlyId == NULL || found == 1;
}

/*
 * Called once a fixture has been installed, loaded, removed and reloaded without it: a second
 * install -> reload -> remove -> reload must not leave more memory in use than the first left.
 * install() puts the fixture's files in the mods folder, removeFiles() takes them out.
 */
#define CHECK_CYCLE_SLACK (256 * 1024)
static bool32 Check_SecondCycleKeepsMemory(const char *tag, const char *fixtureId, bool32 (*install)(void), void (*removeFiles)(void),
                                           long *outGrowth)
{
    size_t before = Check_MemoryInUse(), after;
    bool32 loaded;
    if (!install()) {
        printf("[%s] FAIL: the fixture could not be installed a second time\n", tag);
        return FALSE;
    }
    loaded = Check_ApplyOnly(fixtureId);
    removeFiles();
    Check_ApplyOnly(NULL);
    after = Check_MemoryInUse();
    *outGrowth = (long)after - (long)before;
    if (!loaded) {
        printf("[%s] FAIL: the fixture was not loaded the second time\n", tag);
        return FALSE;
    }
    if (after > before + CHECK_CYCLE_SLACK) {
        printf("[%s] FAIL: a second install / reload / remove / reload cycle left %ld more bytes in use\n", tag, *outGrowth);
        return FALSE;
    }
    printf("[%s] second install / reload / remove / reload cycle: %ld bytes in use afterwards compared with before\n", tag, *outGrowth);
    return TRUE;
}

/*
 * HEADLESS_TEST_LUA=1: runs the shipped Lua example mod for 120 frames inside a stage and checks
 * that every core hook fired, that it drew into the HUD overlay, read and wrote player / stage
 * state and persisted its storage, and that disabling it again leaves a vanilla engine.
 */
#define LUA_GATE_MOD_ID "sa3mac.example_mod"
#define LUA_GATE_FRAMES 120

static bool8 sLuaGateSavedEnabled[MOD_MAX_MODS];

static int CountHudPixels(u16 px)
{
    int n = 0;
    int total = (int)gBaseDisplayWidth * (int)gBaseDisplayHeight;
    for (int i = 0; i < total; i++) {
        if (hudImage[i] == px) {
            n++;
        }
    }
    return n;
}

static bool32 LuaGateSetEnabled(bool32 exampleOnly)
{
    bool32 found = FALSE;
    int count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m == NULL) {
            continue;
        }
        if (exampleOnly) {
            bool32 isExample = (strcmp(m->id, LUA_GATE_MOD_ID) == 0);
            sLuaGateSavedEnabled[i] = m->enabled;
            ModLoader_SetModEnabled(i, isExample);
            found = found || isExample;
        } else {
            ModLoader_SetModEnabled(i, FALSE);
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    return found;
}

static void LuaGateRestoreEnabled(void)
{
    int count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        ModLoader_SetModEnabled(i, sLuaGateSavedEnabled[i]);
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
}

#define LUA_GATE_CHECK(cond, ...)                                                                                                          \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[LUA_TEST] FAIL: " __VA_ARGS__);                                                                                       \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessLuaGateStep(int frame)
{
    static u16 sStartRings = 0;
    const u16 panelPx = (u16)(UI_DRAW_RGB(16, 24, 64) | UI_DRAW_OPAQUE);

    if (frame == 0) {
        if (!LuaGateSetEnabled(TRUE)) {
            printf("[LUA_TEST] FAIL: %s not found in the mods folder\n", LUA_GATE_MOD_ID);
            LuaGateRestoreEnabled();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
        sStartRings = gStageData.rings;
        return -1;
    }
    if (frame < LUA_GATE_FRAMES) {
        return -1;
    }

    bool32 ok = TRUE;
    u32 nFrame = ModLua_EventCallCount("frame_update");
    u32 nStage = ModLua_EventCallCount("stage_load");
    u32 nPlayer = ModLua_EventCallCount("player_update");

    LUA_GATE_CHECK(nFrame >= LUA_GATE_FRAMES - 2, "frame_update fired %u times", (unsigned)nFrame);
    LUA_GATE_CHECK(nStage >= 1, "stage_load never fired");
    LUA_GATE_CHECK(nPlayer >= 1, "player_update never fired");
    LUA_GATE_CHECK(gInGameplayStage, "not in a gameplay stage after %d frames", LUA_GATE_FRAMES);
    LUA_GATE_CHECK(gStageData.rings >= 1, "example mod did not write stage state (rings=%u, start=%u)", (unsigned)gStageData.rings,
                   (unsigned)sStartRings);

    memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
    bool hudDrawn = ComposeHudOverlay();
    int panelPixels = CountHudPixels(panelPx);
    u32 nHud = ModLua_EventCallCount("hud_render");
    LUA_GATE_CHECK(hudDrawn && nHud >= 1, "hud_render never fired");
    LUA_GATE_CHECK(panelPixels > 100, "example mod HUD panel missing from hudImage (%d pixels)", panelPixels);
    if (sHeadlessRender) {
        DumpHeadlessNamedPng("lua_gate.png");
    }

    /* Unload: the mod flushes its storage, and nothing of it may remain. */
    u16 ringsBefore = gStageData.rings;
    LuaGateSetEnabled(FALSE);
    LUA_GATE_CHECK(!ModLua_AnyHooks(), "hooks still registered after the mod was disabled");
    LUA_GATE_CHECK(!ModLoader_HasHUDHooks(), "HUD hooks still registered after the mod was disabled");
    memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
    ComposeHudOverlay();
    LUA_GATE_CHECK(CountHudPixels(panelPx) == 0, "mod HUD panel still drawn after the mod was disabled");
    ModLoader_FireOnFrameUpdate();
    ModLoader_FireOnPlayerUpdate(&gPlayers[gStageData.playerIndex]);
    LUA_GATE_CHECK(gStageData.rings == ringsBefore, "stage state changed after the mod was disabled");

    char storagePath[1024];
    Platform_BuildPrefFilePath(storagePath, sizeof(storagePath), "mod_data/" LUA_GATE_MOD_ID ".json");
    JsonValue *stored = Json_ParseFile(storagePath);
    int storedLoads = Json_GetInt(stored, "stages_loaded", 0);
    int storedFrames = Json_GetInt(stored, "last_session_frames", 0);
    Json_Free(stored);
    LUA_GATE_CHECK(storedLoads >= 1 && storedFrames >= LUA_GATE_FRAMES - 2, "storage not persisted (stages_loaded=%d, last_session_frames=%d)",
                   storedLoads, storedFrames);

    LuaGateRestoreEnabled();
    if (ok) {
        printf("[LUA_TEST] PASS (frame_update=%u, stage_load=%u, player_update=%u, hud_render=%u, hud_pixels=%d, rings=%u, "
               "stages_loaded=%d, reload=clean)\n",
               (unsigned)nFrame, (unsigned)nStage, (unsigned)nPlayer, (unsigned)nHud, panelPixels, (unsigned)ringsBefore, storedLoads);
    }
    return ok ? 1 : 0;
}

/*
 * HEADLESS_TEST_AUDIOAPI=1 (check AUDIOAPI, AUDIO_PLAN.md R1'): the cue registry on its own
 * (every game cue by name and by number), then the fixture mod tests/mods/audio_test, which
 * uses cue names everywhere a sound is accepted: sa3.audio, character voices and sounds,
 * animation step sounds and "song_remaps". The fixture reports what Lua saw through its
 * storage; this harness checks what the engine holds. Run from the repository root.
 */
#define AUDIOAPI_FIXTURE_DIR "zz_audiotest_main"
#define AUDIOAPI_EXPECT(cond, ...)                                                                                                         \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOAPI] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

/* ---- the R4' part: what the mixer puts out for mod sounds, measured from its captured output ---- */
#define R4_RATE     48000
#define R4_MAX_SECS 4
static float sR4Buf[R4_RATE * 2 * R4_MAX_SECS];
static u32 sR4Count;

typedef struct {
    int first, last; /* sample frames with sound; first is -1 when there is none */
    float seconds;
    float ampL, ampR; /* peak level of a sine with the RMS found in the middle half */
    float hz;
    float peak;
} R4Tone;

static void R4_Run(int frames, bool32 withLua)
{
    for (int i = 0; i < frames; i++) {
        if (withLua) {
            ModLoader_FireOnFrameUpdate();
        }
        m4aSoundMain();
        m4aSoundVSync();
    }
}

/* Everything stops, and the mix has come to rest. */
static void R4_Quiet(void)
{
    m4aMPlayAllStop();
    ModAudio_StopBus(MOD_AUDIO_BUS_MASTER, 0.0f);
    R4_Run(30, FALSE);
}

static void R4_Capture(int frames)
{
    sR4Count = 0;
    Platform_SetAudioCapture(sR4Buf, ARRAY_COUNT(sR4Buf), &sR4Count);
    R4_Run(frames, FALSE);
    Platform_SetAudioCapture(NULL, 0, NULL);
}

static float R4_Rms(int from, int to, int channel)
{
    double sum = 0.0;
    if (to <= from) {
        return 0.0f;
    }
    for (int n = from; n < to; n++) {
        sum += (double)sR4Buf[n * 2 + channel] * (double)sR4Buf[n * 2 + channel];
    }
    return (float)sqrt(sum / (double)(to - from));
}

static R4Tone R4_Measure(void)
{
    R4Tone t = { -1, -1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    int total = (int)(sR4Count / 2);
    int from, to, channel, crossings = 0;
    double firstCross = 0.0, lastCross = 0.0;
    for (int n = 0; n < total; n++) {
        float a = fabsf(sR4Buf[n * 2]) + fabsf(sR4Buf[n * 2 + 1]);
        float larger = (fabsf(sR4Buf[n * 2]) > fabsf(sR4Buf[n * 2 + 1])) ? fabsf(sR4Buf[n * 2]) : fabsf(sR4Buf[n * 2 + 1]);
        if (larger > t.peak) {
            t.peak = larger;
        }
        if (a > 2e-4f) {
            if (t.first < 0) {
                t.first = n;
            }
            t.last = n;
        }
    }
    if (t.first < 0) {
        return t;
    }
    t.seconds = (float)(t.last - t.first + 1) / (float)R4_RATE;
    from = t.first + (t.last - t.first) / 4;
    to = t.last - (t.last - t.first) / 4;
    t.ampL = R4_Rms(from, to, 0) * 1.41421356f;
    t.ampR = R4_Rms(from, to, 1) * 1.41421356f;
    channel = (t.ampR > t.ampL) ? 1 : 0;
    for (int n = from + 1; n < to; n++) {
        float a = sR4Buf[(n - 1) * 2 + channel], b = sR4Buf[n * 2 + channel];
        if (a < 0.0f && b >= 0.0f) {
            double at = (double)(n - 1) + (double)(-a) / (double)(b - a);
            if (crossings++ == 0) {
                firstCross = at;
            }
            lastCross = at;
        }
    }
    if (crossings >= 2) {
        t.hz = (float)((double)(crossings - 1) * (double)R4_RATE / (lastCross - firstCross));
    }
    return t;
}

static bool32 R4_Near(float value, float want, float relative) { return fabsf(value - want) <= fabsf(want) * relative; }

/* Start `cue` the way the game does (m4aSongNumStart) and compare what comes out. */
static bool32 R4_ExpectTone(const char *what, const char *cueName, float seconds, float hz, float amp, float secondsTol, float hzTol, float ampTol)
{
    int cue = ModAudio_FindCue(cueName);
    bool32 ok = TRUE, playingAtStart;
    R4Tone t;
    if (cue == MOD_AUDIO_NO_CUE) {
        printf("[AUDIOAPI] FAIL: %s: '%s' is not a cue\n", what, cueName);
        return FALSE;
    }
    R4_Quiet();
    m4aSongNumStart((u16)cue);
    playingAtStart = ModAudio_IsPlaying(cue);
    R4_Capture((int)(seconds * 60.0f) + 15);
    t = R4_Measure();
    AUDIOAPI_EXPECT(playingAtStart && !ModAudio_IsPlaying(cue), "%s: \"is it playing\" is wrong at the start or after the end", what);
    AUDIOAPI_EXPECT(t.first >= 0 && t.first <= 2, "%s: the sound starts at sample %d", what, t.first);
    AUDIOAPI_EXPECT(fabsf(t.seconds - seconds) <= secondsTol, "%s: lasts %.4f s, expected %.4f", what, t.seconds, seconds);
    AUDIOAPI_EXPECT(R4_Near(t.hz, hz, hzTol), "%s: pitch %.2f Hz, expected %.2f", what, t.hz, hz);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, amp, ampTol) && R4_Near(t.ampR, amp, ampTol), "%s: level %.5f / %.5f, expected %.5f", what, t.ampL, t.ampR,
                    amp);
    return ok;
}

static R4Tone R4_PlayAndMeasure(int cue, const ModAudioPlayOpts *opts, int frames, u32 *handle)
{
    u32 h;
    R4_Quiet();
    h = ModAudio_Play(cue, opts);
    if (handle != NULL) {
        *handle = h;
    }
    R4_Capture(frames);
    return R4_Measure();
}

/* A game cue from a quiet state, started at the same point of the sequencer's 15-frame cycle each time. */
static void R4_CaptureGameCue(u16 cue, int frames)
{
    R4_Quiet();
    for (int i = 0; i < 15 && SOUND_INFO_PTR->cgbCounter15 != 14; i++) {
        R4_Run(1, FALSE);
    }
    m4aSongNumStart(cue);
    R4_Capture(frames);
}

static bool32 R4_CopyTones(const char *tonesDir, const char *fixtureDir)
{
    static const char *const kFiles[] = { "tone_u8.wav", "tone_s16.wav", "tone_s24.wav",   "tone_32k.wav",   "tone.aif", "tone.ogg", "big.wav",
                                          "bad_header.wav", "bad_adpcm.wav", "bad_nodata.wav", "bad.aif",      "bad.ogg",  "tone.mp3" };
    char modsDir[1024];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    for (u32 i = 0; i < ARRAY_COUNT(kFiles); i++) {
        char src[1536], dst[1536];
        size_t size = 0;
        u8 *data;
        FILE *fp;
        snprintf(src, sizeof(src), "%s/%s", tonesDir, kFiles[i]);
        snprintf(dst, sizeof(dst), "%s/%s/%s", modsDir, fixtureDir, kFiles[i]);
        data = ModUtil_ReadFile(src, &size);
        fp = (data != NULL) ? fopen(dst, "wb") : NULL;
        if (fp == NULL || fwrite(data, 1, size, fp) != size) {
            printf("[AUDIOAPI] FAIL: cannot copy the test sound %s (scripts/run_checks.sh makes them with scripts/audio/gen_test_tones.py)\n", src);
            free(data);
            if (fp != NULL) {
                fclose(fp);
            }
            return FALSE;
        }
        fclose(fp);
        free(data);
    }
    return TRUE;
}

static bool32 RunHeadlessAudioR4(void)
{
    bool32 ok = TRUE;
    const float full = 0.5f * MOD_AUDIO_VOICE_GAIN; /* the tones are sines of amplitude 0.5 */
    int u8 = ModAudio_FindCue("audiotest.u8"), s16 = ModAudio_FindCue("audiotest.s16"), s24 = ModAudio_FindCue("audiotest.s24");
    int two = ModAudio_FindCue("audiotest.two"), many = ModAudio_FindCue("audiotest.many"), low = ModAudio_FindCue("audiotest.low");
    ModAudioPlayOpts opts;
    R4Tone t;
    u32 handle = 0;

    AUDIOAPI_EXPECT(u8 >= 829 && s16 >= 829 && s24 >= 829 && two >= 829 && many >= 829 && low >= 829, "the fixture's cues are not registered");
    if (!ok) {
        return FALSE;
    }
    R4_Quiet();
    R4_Capture(5);
    t = R4_Measure();
    AUDIOAPI_EXPECT(t.first < 0 && t.peak < 1e-5f, "the mix is not silent with nothing playing (peak %g)", (double)t.peak);

    /* one file of each format, started by number like any sound of the game: duration, pitch, level */
    ok &= R4_ExpectTone("8-bit mono wav, 22050 Hz", "audiotest.u8", 0.5f, 440.0f, full, 0.003f, 0.005f, 0.02f);
    ok &= R4_ExpectTone("16-bit stereo wav, 44100 Hz", "audiotest.s16", 0.5f, 880.0f, full, 0.003f, 0.005f, 0.02f);
    ok &= R4_ExpectTone("24-bit mono wav, 48000 Hz, cue volume 0.5", "audiotest.s24", 0.4f, 1320.0f, full * 0.5f, 0.003f, 0.005f, 0.02f);
    ok &= R4_ExpectTone("16-bit mono wav, 32000 Hz", "audiotest.r32k", 0.25f, 660.0f, full, 0.003f, 0.005f, 0.02f);
    ok &= R4_ExpectTone("aiff, 16-bit mono, 44100 Hz", "audiotest.aif", 0.5f, 550.0f, full, 0.003f, 0.005f, 0.02f);
    ok &= R4_ExpectTone("ogg vorbis, stereo, 44100 Hz", "audiotest.ogg", 0.5f, 1000.0f, full, 0.025f, 0.01f, 0.15f);

    /* the song calls on a mod cue: "start unless playing", "stop" */
    R4_Quiet();
    m4aSongNumStart((u16)u8);
    m4aSongNumStartOrChange((u16)u8);
    m4aSongNumStartOrContinue((u16)u8);
    AUDIOAPI_EXPECT(ModAudio_InstanceCount(u8) == 1, "StartOrChange / StartOrContinue of a playing mod cue started it again (%d instances)",
                    ModAudio_InstanceCount(u8));
    m4aSongNumStop((u16)u8);
    AUDIOAPI_EXPECT(!ModAudio_IsPlaying(u8), "m4aSongNumStop did not stop a mod cue");
    m4aSongNumStartOrChange((u16)u8);
    AUDIOAPI_EXPECT(ModAudio_IsPlaying(u8), "StartOrChange did not start a mod cue that was not playing");

    /* play options: pan, pitch, volume, delay, fade in, loop */
    ModAudio_DefaultPlayOpts(&opts);
    opts.pan = -1.0f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full, 0.02f) && t.ampR < 1e-5f, "pan -1: level %.5f / %.5f, expected %.5f / 0", t.ampL, t.ampR, full);
    opts.pan = 0.5f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full * 0.5f, 0.02f) && R4_Near(t.ampR, full, 0.02f), "pan 0.5: level %.5f / %.5f, expected %.5f / %.5f",
                    t.ampL, t.ampR, full * 0.5f, full);
    opts.pan = 1.0f;
    t = R4_PlayAndMeasure(s16, &opts, 45, NULL);
    AUDIOAPI_EXPECT(t.ampL < 1e-5f && R4_Near(t.ampR, full, 0.02f), "pan 1 of a stereo file: level %.5f / %.5f", t.ampL, t.ampR);
    ModAudio_DefaultPlayOpts(&opts);
    opts.pitch = 2.0f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.hz, 880.0f, 0.005f) && fabsf(t.seconds - 0.25f) <= 0.003f, "pitch 2: %.2f Hz for %.4f s, expected 880 Hz for 0.25 s",
                    t.hz, t.seconds);
    opts.pitch = 0.5f;
    t = R4_PlayAndMeasure(u8, &opts, 75, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.hz, 220.0f, 0.005f) && fabsf(t.seconds - 1.0f) <= 0.003f, "pitch 0.5: %.2f Hz for %.4f s, expected 220 Hz for 1 s",
                    t.hz, t.seconds);
    ModAudio_DefaultPlayOpts(&opts);
    opts.volume = 0.5f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full * 0.5f, 0.02f) && R4_Near(t.ampR, full * 0.5f, 0.02f), "volume 0.5: level %.5f / %.5f", t.ampL, t.ampR);
    ModAudio_DefaultPlayOpts(&opts);
    opts.delay = 0.1f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(t.first >= 4800 && t.first <= 4802 && fabsf(t.seconds - 0.5f) <= 0.003f, "delay 0.1 s: starts at sample %d for %.4f s", t.first,
                    t.seconds);
    ModAudio_DefaultPlayOpts(&opts);
    opts.fadeIn = 0.2f;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    {
        /* a straight ramp over 0.2 s: the first 40 ms are at about a tenth of the level after it */
        float early = R4_Rms(0, 1920, 0), late = R4_Rms(14400, 19200, 0);
        AUDIOAPI_EXPECT(late > 0.0f && early / late > 0.08f && early / late < 0.16f && R4_Near(late * 1.41421356f, full, 0.02f),
                        "fade in 0.2 s: the first 40 ms are at %.3f of the level after the fade (%.5f)", (late > 0.0f) ? early / late : 0.0f, late);
    }
    ModAudio_DefaultPlayOpts(&opts);
    opts.loop = TRUE;
    t = R4_PlayAndMeasure(u8, &opts, 90, &handle);
    AUDIOAPI_EXPECT(t.first <= 2 && t.last >= 90 * 800 - 3 && R4_Near(t.hz, 440.0f, 0.005f) && R4_Near(t.ampL, full, 0.02f)
                        && ModAudio_HandlePlaying(handle) && R4_Near(ModAudio_HandleTime(handle), 1.5f, 0.001f),
                    "loop: sounds from sample %d to %d of %d at %.2f Hz, level %.5f, time %.4f", t.first, t.last, 90 * 800, t.hz, t.ampL,
                    ModAudio_HandleTime(handle));
    ModAudio_HandleStop(handle, 0.0f);
    R4_Capture(3);
    t = R4_Measure();
    AUDIOAPI_EXPECT(!ModAudio_HandlePlaying(handle) && t.last < 300 && ModAudio_VoiceCount() == 0, "stop of a looping sound: still sounding at sample %d",
                    t.last);
    opts.loop = TRUE;
    R4_Quiet();
    handle = ModAudio_Play(u8, &opts);
    R4_Run(10, FALSE);
    ModAudio_HandleStop(handle, 0.2f);
    R4_Capture(30);
    t = R4_Measure();
    AUDIOAPI_EXPECT(t.last > 9000 && t.last < 9700 && R4_Rms(8000, 9000, 0) < R4_Rms(0, 1000, 0) * 0.2f,
                    "stop with a fade of 0.2 s: sounds until sample %d, expected about 9600", t.last);

    /* buses on a mod cue (audiotest.u8 is on sfx, audiotest.s24 on voice) */
    ModAudio_DefaultPlayOpts(&opts);
    ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 0.5f);
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full * 0.5f, 0.02f), "sfx bus at 0.5: level %.5f, expected %.5f", t.ampL, full * 0.5f);
    t = R4_PlayAndMeasure(s24, &opts, 40, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full * 0.5f, 0.02f), "sfx bus at 0.5 changed a sound on the voice bus: level %.5f", t.ampL);
    opts.bus = MOD_AUDIO_BUS_MUSIC;
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full, 0.02f), "a play on another bus than the cue's: level %.5f, expected %.5f", t.ampL, full);
    opts.bus = -1;
    ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 1.0f);
    ModAudio_SetBusMuted(MOD_AUDIO_BUS_SFX, TRUE);
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(t.first < 0, "a muted bus is not silent (peak %g)", (double)t.peak);
    ModAudio_SetBusMuted(MOD_AUDIO_BUS_SFX, FALSE);
    ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 0.5f);
    R4_Run(2, FALSE);
    t = R4_PlayAndMeasure(u8, &opts, 45, NULL);
    AUDIOAPI_EXPECT(R4_Near(t.ampL, full * 0.5f, 0.02f), "master at 0.5: level %.5f, expected %.5f", t.ampL, full * 0.5f);
    ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 1.0f);
    R4_Run(2, FALSE);

    /* buses on the game's cues: a sampled voice line, and the first effect that uses a square or wave channel */
    {
        static float reference[R4_RATE * 2];
        u16 psgCue = 0;
        float base, turnedDown;
        u32 n;
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        n = sR4Count;
        memcpy(reference, sR4Buf, n * sizeof(float));
        base = R4_Rms(0, (int)(n / 2), 0);
        AUDIOAPI_EXPECT(base > 1e-4f, "voice.sonic.whoa is silent");
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        AUDIOAPI_EXPECT(sR4Count == n && memcmp(reference, sR4Buf, n * sizeof(float)) == 0, "the same game cue twice does not give the same samples");
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 0.5f);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MUSIC, 0.25f);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_JINGLE, TRUE);
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        AUDIOAPI_EXPECT(sR4Count == n && memcmp(reference, sR4Buf, n * sizeof(float)) == 0, "other buses changed a game cue on the voice bus");
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 1.0f);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MUSIC, 1.0f);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_JINGLE, FALSE);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_VOICE, 0.5f);
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        turnedDown = R4_Rms(0, (int)(sR4Count / 2), 0);
        AUDIOAPI_EXPECT(R4_Near(turnedDown, base * 0.5f, 0.01f), "voice bus at 0.5 on a game cue: level %.6f, expected %.6f", turnedDown, base * 0.5f);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, TRUE);
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        t = R4_Measure();
        AUDIOAPI_EXPECT(t.peak < 1e-6f, "a muted voice bus lets a game cue through (peak %g)", (double)t.peak);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, FALSE);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_VOICE, 1.0f);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 0.5f);
        R4_CaptureGameCue(VOICE__SONIC__WHOA, 40);
        turnedDown = R4_Rms(0, (int)(sR4Count / 2), 0);
        AUDIOAPI_EXPECT(R4_Near(turnedDown, base * 0.5f, 0.01f), "master at 0.5 on a game cue: level %.6f, expected %.6f", turnedDown, base * 0.5f);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 1.0f);

        for (u16 cue = 1; cue < 829 && psgCue == 0; cue++) {
            ModAudioCueInfo info;
            if (!ModAudio_GetCueInfo(cue, &info) || info.bus != MOD_AUDIO_BUS_SFX || gSongTable[cue].header->trackCount == 0) {
                continue;
            }
            R4_Quiet();
            m4aSongNumStart(cue);
            R4_Run(3, FALSE);
            for (int ch = 0; ch < 3; ch++) {
                if (SOUND_INFO_PTR->cgbChans != NULL && (SOUND_INFO_PTR->cgbChans[ch].status & SOUND_CHANNEL_SF_ON) != 0) {
                    psgCue = cue;
                }
            }
        }
        AUDIOAPI_EXPECT(psgCue != 0, "no effect of the game uses a square or wave channel");
        if (psgCue != 0) {
            R4_CaptureGameCue(psgCue, 60);
            base = R4_Rms(0, (int)(sR4Count / 2), 0);
            ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 0.5f);
            R4_CaptureGameCue(psgCue, 60);
            turnedDown = R4_Rms(0, (int)(sR4Count / 2), 0);
            ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 1.0f);
            AUDIOAPI_EXPECT(base > 1e-4f && R4_Near(turnedDown, base * 0.5f, 0.03f), "sfx bus at 0.5 on game cue %d (%s, square / wave channel): level %.6f, expected %.6f",
                            psgCue, ModAudio_CueName(psgCue), turnedDown, base * 0.5f);
        }
    }

    /* bus settings go through the settings file */
    {
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 0.3f);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, TRUE);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 0.7f);
        AUDIOAPI_EXPECT(Settings_Save(), "the settings could not be saved");
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 1.0f);
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, FALSE);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_MASTER, 1.0f);
        Settings_Load();
        AUDIOAPI_EXPECT(R4_Near(ModAudio_BusVolume(MOD_AUDIO_BUS_SFX), 0.3f, 0.001f) && ModAudio_BusMuted(MOD_AUDIO_BUS_VOICE)
                            && R4_Near(ModAudio_BusVolume(MOD_AUDIO_BUS_MASTER), 0.7f, 0.001f) && ModAudio_BusVolume(MOD_AUDIO_BUS_MUSIC) == 1.0f
                            && !ModAudio_BusMuted(MOD_AUDIO_BUS_SFX),
                        "bus settings did not come back from the settings file (sfx %.2f, voice muted %d, master %.2f)",
                        ModAudio_BusVolume(MOD_AUDIO_BUS_SFX), (int)ModAudio_BusMuted(MOD_AUDIO_BUS_VOICE), ModAudio_BusVolume(MOD_AUDIO_BUS_MASTER));
        for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
            ModAudio_SetBusVolume(bus, 1.0f);
            ModAudio_SetBusMuted(bus, FALSE);
        }
        Settings_Save();
    }

    /* limits: max_instances, the number of voices, priority; the limiter on the sum */
    R4_Quiet();
    for (int i = 0; i < 5; i++) {
        ModAudio_Play(two, NULL);
        R4_Run(1, FALSE);
    }
    AUDIOAPI_EXPECT(ModAudio_InstanceCount(two) == 2 && ModAudio_VoiceCount() == 2, "max_instances 2: %d instances, %d voices", ModAudio_InstanceCount(two),
                    ModAudio_VoiceCount());
    R4_Quiet();
    for (int i = 0; i < 40; i++) {
        ModAudio_Play(many, NULL);
    }
    AUDIOAPI_EXPECT(ModAudio_InstanceCount(many) == MOD_AUDIO_MAX_VOICES && ModAudio_VoiceCount() == MOD_AUDIO_MAX_VOICES, "%d voices at once, the limit is %d",
                    ModAudio_VoiceCount(), MOD_AUDIO_MAX_VOICES);
    AUDIOAPI_EXPECT(ModAudio_Play(low, NULL) == 0 && ModAudio_Play(two, NULL) == 0 && ModAudio_InstanceCount(many) == MOD_AUDIO_MAX_VOICES,
                    "a sound of lower priority took a voice from a more important one");
    AUDIOAPI_EXPECT(ModAudio_Play(many, NULL) != 0 && ModAudio_VoiceCount() == MOD_AUDIO_MAX_VOICES, "a sound of the same priority could not take the oldest voice");
    R4_Capture(6);
    t = R4_Measure();
    AUDIOAPI_EXPECT(t.peak > 0.75f && t.peak <= 1.0f, "32 voices at once: the peak is %.4f; the limiter keeps the sum above its knee and at or under 1", t.peak);
    R4_Quiet();
    AUDIOAPI_EXPECT(ModAudio_VoiceCount() == 0, "%d voices left after stopping everything", ModAudio_VoiceCount());

    /* sound fields that named their cue before it was registered */
    {
        int late = ModChar_Find("audiotest.late");
        const ModCharDef *def = (late >= 0) ? ModChar_Get(late) : NULL;
        AUDIOAPI_EXPECT(def != NULL, "the character with sounds registered afterwards is missing");
        if (def != NULL) {
            ModAudioCueInfo info;
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_HURT) == u8 && CHAR_SOUND(def, FLY) == s16 && CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP) == ModAudio_FindCue("audiotest.aif")
                                && CHAR_ENGINE_SOUND(late, VOICE_HURT) == u8,
                            "fields set before register do not hold the cue: %d %d %d", CHAR_SOUND(def, VOICE_HURT), CHAR_SOUND(def, FLY),
                            CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            R4_Quiet();
            m4aSongNumStart(CHAR_ENGINE_SOUND(late, VOICE_HURT));
            R4_Capture(45);
            t = R4_Measure();
            AUDIOAPI_EXPECT(R4_Near(t.hz, 440.0f, 0.005f) && R4_Near(t.ampL, full, 0.02f), "the hurt voice set before register: %.2f Hz at %.5f", t.hz,
                            t.ampL);
            R4_Quiet();
            m4aSongNumStart(CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            R4_Capture(45);
            t = R4_Measure();
            AUDIOAPI_EXPECT(R4_Near(t.hz, 550.0f, 0.005f), "trick_down_followup_sound set before register: %.2f Hz", t.hz);
            /* a name nobody registered: has a number, is not a cue, makes no sound */
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_TRICK) >= 829 && !ModAudio_GetCueInfo(CHAR_SOUND(def, VOICE_TRICK), &info), "a voice that was never registered: cue %d",
                            CHAR_SOUND(def, VOICE_TRICK));
            R4_Quiet();
            m4aSongNumStart(CHAR_SOUND(def, VOICE_TRICK));
            m4aSongNumStartOrChange(CHAR_SOUND(def, VOICE_TRICK));
            m4aSongNumStop(CHAR_SOUND(def, VOICE_TRICK));
            R4_Capture(10);
            t = R4_Measure();
            AUDIOAPI_EXPECT(t.first < 0, "a cue that was never registered makes sound");
        }
        AUDIOAPI_EXPECT(ModAudio_Resolve(119) == ModAudio_FindCue("audiotest.remap"), "song_remaps to a cue registered afterwards: 119 plays %d",
                        ModAudio_Resolve(119));
        R4_Quiet();
        m4aSongNumStart(119);
        R4_Capture(30);
        t = R4_Measure();
        AUDIOAPI_EXPECT(R4_Near(t.hz, 660.0f, 0.005f) && fabsf(t.seconds - 0.25f) <= 0.003f, "game cue 119 remapped to a mod cue: %.2f Hz for %.4f s", t.hz,
                        t.seconds);
        {
            /* a failed cue started by number is silent too */
            int bad = ModAudio_FindCue("audiotest.bad1");
            AUDIOAPI_EXPECT(bad >= 829, "the cue of a refused file does not exist");
            R4_Quiet();
            m4aSongNumStart((u16)bad);
            R4_Capture(10);
            t = R4_Measure();
            AUDIOAPI_EXPECT(t.first < 0 && ModAudio_Play(bad, NULL) == 0, "a cue whose file was refused makes sound");
        }
    }

    return ok;
}

/* the AUDIOAPI fixture's files: the mod and its generated test sounds */
static const char *sAudioApiTonesDir = NULL;
static bool32 AudioApi_InstallFixture(void)
{
    return ModLoader_InstallFixtureMod("tests/mods/audio_test", AUDIOAPI_FIXTURE_DIR) && sAudioApiTonesDir != NULL
           && R4_CopyTones(sAudioApiTonesDir, AUDIOAPI_FIXTURE_DIR);
}
static void AudioApi_RemoveFixture(void) { ModLoader_RemoveFixtureMod(AUDIOAPI_FIXTURE_DIR); }

static bool32 RunHeadlessAudioApi(void)
{
    f32 keptBusVolume[5];
    bool8 keptBusMuted[5];
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    int fixtureMod;
    size_t bytesAtLoad;
    static char savedId[MOD_MAX_MODS][64];
    static bool8 savedEnabled[MOD_MAX_MODS];
    int savedCount = 0;
    bool32 ok = ModAudio_SelfTest();
    int count = ModLoader_GetModCount();
    int found = 0;
    char storagePath[1024];

    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(savedId[savedCount], sizeof(savedId[0]), "%s", m->id);
            savedEnabled[savedCount++] = m->enabled;
        }
    }
    Platform_BuildPrefFilePath(storagePath, sizeof(storagePath), "mod_data/audiotest.main.json");
    remove(storagePath);
    sAudioApiTonesDir = tonesDir;
    if (!ModLoader_InstallFixtureMod("tests/mods/audio_test", AUDIOAPI_FIXTURE_DIR)) {
        printf("[AUDIOAPI] FAIL: could not install the fixture mod from tests/mods/audio_test (run from the repository root)\n");
        return FALSE;
    }
    if (tonesDir == NULL || !R4_CopyTones(tonesDir, AUDIOAPI_FIXTURE_DIR)) {
        printf("[AUDIOAPI] FAIL: HEADLESS_AUDIO_TONES must name the folder of test sounds (run the check through scripts/run_checks.sh)\n");
        ModLoader_RemoveFixtureMod(AUDIOAPI_FIXTURE_DIR);
        return FALSE;
    }
    /* the check measures levels: every bus at its default while it runs, the user's values back afterwards */
    memcpy(keptBusVolume, gUserSettings.audioBusVolume, sizeof(keptBusVolume));
    memcpy(keptBusMuted, gUserSettings.audioBusMuted, sizeof(keptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    found = Check_ApplyOnly("audiotest.main") ? 1 : 0;
    AUDIOAPI_EXPECT(found == 1, "the fixture mod was not discovered");

    /* the memory cap held while the script registered 4 MiB cues until one was refused; the script
       recorded the total when full and after unregistering them (both at start) */
    fixtureMod = ModLua_FindMod("audiotest.main");
    {
        JsonValue *stored = Json_ParseFile(storagePath);
        bytesAtLoad = (stored != NULL) ? (size_t)Json_GetNumber(stored, "bytes_full", 0) : 0;
        AUDIOAPI_EXPECT(bytesAtLoad <= MOD_AUDIO_SAMPLE_CAP_BYTES && bytesAtLoad > MOD_AUDIO_SAMPLE_CAP_BYTES - (size_t)4 * 1024 * 1024,
                        "decoded sound of the fixture after filling up: %zu bytes, the cap is %zu", bytesAtLoad, MOD_AUDIO_SAMPLE_CAP_BYTES);
        AUDIOAPI_EXPECT(stored != NULL && (size_t)Json_GetNumber(stored, "bytes_after", -1) == ModAudio_SampleBytes(fixtureMod),
                        "sa3.audio.memory after unregistering: %.0f, the registry counts %zu", (stored != NULL) ? Json_GetNumber(stored, "bytes_after", -1) : -1.0,
                        ModAudio_SampleBytes(fixtureMod));
        Json_Free(stored);
    }
    AUDIOAPI_EXPECT(ModAudio_SampleBytes(fixtureMod) > 0 && ModAudio_SampleBytes(fixtureMod) < (size_t)2 * 1024 * 1024,
                    "decoded sound of the fixture after unregistering the large cues: %zu bytes", ModAudio_SampleBytes(fixtureMod));
    /* the script's part that needs time: 60 frames of frame_update and sound */
    R4_Run(60, TRUE);

    /* what Lua saw */
    {
        JsonValue *stored = Json_ParseFile(storagePath);
        const JsonValue *ran = (stored != NULL) ? Json_Get(stored, "ran") : NULL;
        const JsonValue *fails = (stored != NULL) ? Json_Get(stored, "fails") : NULL;
        AUDIOAPI_EXPECT(ran != NULL, "the fixture script did not finish (no result in %s)", storagePath);
        AUDIOAPI_EXPECT(fails == NULL || fails->type != JSON_STRING || fails->strVal[0] == '\0', "in Lua: %s",
                        (fails != NULL && fails->type == JSON_STRING) ? fails->strVal : "?");
        Json_Free(stored);
    }
    /* "song_remaps" by name and by number; entries that name no cue are dropped */
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_SPRING) == SE_DASH_RING, "song_remaps name -> name: se.spring plays cue %d", ModAudio_Resolve(SE_SPRING));
    AUDIOAPI_EXPECT(ModAudio_Resolve(117) == 106, "song_remaps \"rom.117\" -> 106: plays cue %d", ModAudio_Resolve(117));
    AUDIOAPI_EXPECT(ModAudio_Resolve(118) == 106, "song_remaps \"118\" -> \"rom.106\": plays cue %d", ModAudio_Resolve(118));
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_GOAL_RING) == SE_GOAL_RING && ModAudio_Resolve(SE_JUMP) == SE_JUMP,
                    "a song_remaps entry that names no cue changed something");
    {
        /* the sequencer acts on the replacing cue, for start and for stop */
        const struct MP2KSongHeader *dashRing = gSongTable[SE_DASH_RING].header;
        const struct MP2KPlayerState *player = gMPlayTable[gSongTable[SE_DASH_RING].ms].info;
        m4aMPlayAllStop();
        m4aSongNumStart(SE_SPRING);
        AUDIOAPI_EXPECT(player->songHeader == dashRing && (player->status & MUSICPLAYER_STATUS_PAUSE) == 0,
                        "starting se.spring did not start se.dash_ring");
        m4aSongNumStop(SE_SPRING);
        AUDIOAPI_EXPECT((player->status & MUSICPLAYER_STATUS_PAUSE) != 0, "stopping se.spring did not stop se.dash_ring");
        m4aMPlayAllStop();
    }
    /* character sound fields given as names */
    {
        int named = ModChar_Find("audiotest.named");
        int silent = ModChar_Find("audiotest.silent");
        const ModCharDef *def = (named >= 0) ? ModChar_Get(named) : NULL;
        const ModCharDef *quiet = (silent >= 0) ? ModChar_Get(silent) : NULL;
        AUDIOAPI_EXPECT(def != NULL && quiet != NULL, "the fixture characters are not registered (%d, %d)", named, silent);
        AUDIOAPI_EXPECT(ModChar_Find("audiotest.bad2") < 0 && ModChar_Find("audiotest.bad3") < 0 && ModChar_Find("audiotest.bad4") < 0,
                        "a character with a sound that cannot be a cue was registered");
        AUDIOAPI_EXPECT(ModChar_Find("audiotest.bad") >= 0, "a character whose voice is not registered yet was refused");
        if (def != NULL && quiet != NULL) {
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_HURT) == VOICE__TAILS__UARGH && CHAR_SOUND(def, VOICE_DEATH) == 616 && CHAR_SOUND(def, VOICE_TRICK) == VOICE__KNUCKLES__COOL
                                && CHAR_SOUND(def, VOICE_VICTORY) == 0x26A && CHAR_SOUND(def, VOICE_VICTORY_GOLD) == VOICE__SONIC__YEAH
                                && CHAR_SOUND(def, VOICE_SELECT) == SE_SELECT && CHAR_SOUND(def, VOICE_ANNOUNCER_1) == SE_JUMP && CHAR_SOUND(def, VOICE_ANNOUNCER_2) == 0,
                            "voices by name: %d %d %d %d %d %d %d %d", CHAR_SOUND(def, VOICE_HURT), CHAR_SOUND(def, VOICE_DEATH), CHAR_SOUND(def, VOICE_TRICK),
                            CHAR_SOUND(def, VOICE_VICTORY), CHAR_SOUND(def, VOICE_VICTORY_GOLD), CHAR_SOUND(def, VOICE_SELECT), CHAR_SOUND(def, VOICE_ANNOUNCER_1),
                            CHAR_SOUND(def, VOICE_ANNOUNCER_2));
            AUDIOAPI_EXPECT(CHAR_SOUND(def, FLY) == SE_SPRING && CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP) == SE_DASH_RING,
                            "ability sounds by name: %d %d", CHAR_SOUND(def, FLY), CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            AUDIOAPI_EXPECT(CHAR_ENGINE_SOUND(named, VOICE_HURT) == VOICE__TAILS__UARGH && CHAR_ENGINE_SOUND(named, VOICE_TRICK) == VOICE__KNUCKLES__COOL,
                            "the engine does not read the named voices");
            AUDIOAPI_EXPECT(CHAR_SOUND(quiet, VOICE_HURT) == 0 && CHAR_SOUND(quiet, VOICE_DEATH) == 0 && CHAR_SOUND(quiet, FLY) == 0,
                            "false / 0 is not explicit silence: %d %d %d", CHAR_SOUND(quiet, VOICE_HURT), CHAR_SOUND(quiet, VOICE_DEATH), CHAR_SOUND(quiet, FLY));
        }
    }

    if (ok) {
        ok = RunHeadlessAudioR4();
    }

    /* take the fixture out as a user would (files out, reload): nothing of it may be left */
    AudioApi_RemoveFixture();
    {
        /* the Mods menu rereads the folder: the mod whose files are gone stays loaded until the
         * reset and is listed as missing; nothing it registered changes */
        bool32 listedMissing = FALSE;
        ModLoader_RefreshDiscovery();
        for (int i = 0; i < ModLoader_GetModCount(); i++) {
            const ModInfo *m = ModLoader_GetMod(i);
            listedMissing = listedMissing || (m != NULL && strcmp(m->id, "audiotest.main") == 0 && m->missing && m->loadedOk);
        }
        AUDIOAPI_EXPECT(listedMissing && ModLua_FindMod("audiotest.main") == fixtureMod && ModAudio_FindCue("audiotest.u8") != MOD_AUDIO_NO_CUE
                            && ModAudio_Resolve(SE_SPRING) == SE_DASH_RING && ModChar_Find("audiotest.named") >= 0,
                        "rereading the mods folder changed a loaded mod (listed missing %d)", (int)listedMissing);
    }
    Check_ApplyOnly(NULL);
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_SPRING) == SE_SPRING && ModAudio_Resolve(117) == 117 && ModAudio_Resolve(118) == 118
                        && ModAudio_ReplacementCount() == 0,
                    "song_remaps outlived the mod (%d replacements)", ModAudio_ReplacementCount());
    AUDIOAPI_EXPECT(ModChar_Find("audiotest.named") < 0, "the fixture character outlived the mod");
    AUDIOAPI_EXPECT(ModAudio_CueCount() == 829, "%d cues after a reload without the mod", ModAudio_CueCount());
    AUDIOAPI_EXPECT(ModAudio_VoiceCount() == 0 && ModAudio_FindCue("audiotest.u8") == MOD_AUDIO_NO_CUE && ModAudio_SampleBytes(fixtureMod) == 0,
                    "sounds or samples of the fixture outlived it (%d voices, %zu bytes)", ModAudio_VoiceCount(), ModAudio_SampleBytes(fixtureMod));
    AUDIOAPI_EXPECT(ModLua_FindMod("audiotest.main") < 0, "the fixture's Lua side outlived it");
    R4_Run(5, FALSE); /* and the mixer runs on without them */
    {
        long growth = 0;
        if (!Check_SecondCycleKeepsMemory("AUDIOAPI", "audiotest.main", AudioApi_InstallFixture, AudioApi_RemoveFixture, &growth)) {
            ok = FALSE;
        }
        AUDIOAPI_EXPECT(ModAudio_CueCount() == 829 && ModAudio_ReplacementCount() == 0, "after the second cycle: %d cues, %d replacements",
                        ModAudio_CueCount(), ModAudio_ReplacementCount());
    }
    /* the user's own mods back */
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < savedCount; k++) {
            if (strcmp(m->id, savedId[k]) == 0) {
                ModLoader_SetModEnabled(i, savedEnabled[k]);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    remove(storagePath);
    memcpy(gUserSettings.audioBusVolume, keptBusVolume, sizeof(keptBusVolume));
    memcpy(gUserSettings.audioBusMuted, keptBusMuted, sizeof(keptBusMuted));
    if (ok) {
        printf("[AUDIOAPI] PASS (829 cues by name and number, sa3.audio.cues / get / list, names in voices, abilities, animations and song_remaps; "
               "sample cues in wav / aiff / ogg: duration, level, pitch, pan; handles, buses, limits, refused files)\n");
    }
    return ok;
}

/*
 * HEADLESS_TEST_API=1: Gate 2' of LUA_MOD_PLAN.md. Installs the fixture mods from tests/mods
 * (run from the repository root), plays a stage for 760 frames and checks every core API
 * group twice: the fixture reports what Lua saw (read back from its storage), and this
 * harness checks what the engine did. Frame numbers match tests/mods/api_test/main.lua.
 */
#define API_GATE_END_FRAME 1050
#define API_GATE_Y         70 /* top of the fixture's HUD test pattern */

extern void AddLives(u16 count);
extern void AddRings(s16 count);
#ifndef FLAGS_PAUSE_GAME
#include "flags.h"
#endif

typedef struct {
    char id[64];
    bool8 enabled;
} ApiGateSaved;

static ApiGateSaved sApiGateSaved[MOD_MAX_MODS];
static int sApiGateSavedCount = 0;

static void ApiGateRestore(void)
{
    ModLoader_RemoveFixtureMod("zz_apitest_main");
    ModLoader_RemoveFixtureMod("zz_apitest_peer");
    ModLoader_RefreshDiscovery();
    int count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sApiGateSavedCount; k++) {
            if (strcmp(m->id, sApiGateSaved[k].id) == 0) {
                ModLoader_SetModEnabled(i, sApiGateSaved[k].enabled);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/apitest.main.json");
    remove(path);
}

static bool32 ApiGateInstall(void)
{
    int count = ModLoader_GetModCount();
    sApiGateSavedCount = 0;
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sApiGateSaved[sApiGateSavedCount].id, sizeof(sApiGateSaved[0].id), "%s", m->id);
            sApiGateSaved[sApiGateSavedCount++].enabled = m->enabled;
        }
    }
    if (!ModLoader_InstallFixtureMod("tests/mods/api_test", "zz_apitest_main")
        || !ModLoader_InstallFixtureMod("tests/mods/api_peer", "zz_apitest_peer")) {
        return FALSE;
    }
    ModLoader_RefreshDiscovery();
    int found = 0;
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 isFixture = (strncmp(m->id, "apitest.", 8) == 0);
            ModLoader_SetModEnabled(i, isFixture);
            found += isFixture ? 1 : 0;
        }
    }
    ModLoader_SaveOrder(); /* Reload() reads the enabled set back from the order file */
    ModLoader_Reload();
    return found == 2;
}

static int ApiCountHud(int x0, int y0, int x1, int y1, u16 px)
{
    int n = 0;
    for (int y = y0; y < y1 && y < gBaseDisplayHeight; y++) {
        for (int x = x0; x < x1 && x < gBaseDisplayWidth; x++) {
            u16 c = hudImage[y * gBaseDisplayWidth + x];
            if ((px == 0) ? ((c & 0x8000u) != 0) : (c == px)) {
                n++;
            }
        }
    }
    return n;
}

#define API_CHECK(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[API_TEST] FAIL (%s): ", kApiGroups[sApiGroup]);                                                                       \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sApiFails[sApiGroup]++;                                                                                                        \
            sApiOk = FALSE;                                                                                                                \
        }                                                                                                                                  \
    } while (0)

static bool32 sApiOk = TRUE;

/* One result line per API group (Gate 2'): a failure names the group it belongs to. */
enum { API_G_EVENTS, API_G_PLAYER, API_G_WORLD, API_G_DRAWING, API_G_INPUT, API_G_TIMERS, API_G_MODS, API_G_DIAG, API_G_COUNT };
static const char *const kApiGroups[API_G_COUNT] = { "events", "player", "stage/camera/save", "drawing", "input", "timers", "mod-to-mod", "diagnostics" };
static int sApiFails[API_G_COUNT];
static int sApiGroup = API_G_EVENTS;

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
extern void CreateEntity_Checkpoint(MapEntity *me, u16 regionX, u16 regionY, u8 id);
extern void CreateEntity_ItemBox(MapEntity *me, u16 regionX, u16 regionY, u8 id);
extern void CreateEntity_Spinner(MapEntity *me, u16 regionX, u16 regionY, u8 id);
extern void CreateEntity_Buzzer(MapEntity *me, u16 regionX, u16 regionY, u8 id);
extern void Player_800D944(Player *p);
static s32 sApiCheckX, sApiCheckY;

/* A map entity record for the spot the player is at (tile-aligned, as stage data is). */
static void ApiPlaceEntity(MapEntity *me, const Player *p, int dy, u16 *regionX, u16 *regionY)
{
    s32 x = I(p->qWorldX), y = I(p->qWorldY) + dy;
    memset(me, 0, sizeof(*me));
    *regionX = (u16)(x / CAM_REGION_WIDTH);
    *regionY = (u16)(y / CAM_REGION_WIDTH);
    me->x = (u8)((x % CAM_REGION_WIDTH) / TILE_WIDTH);
    me->y = (u8)((y % CAM_REGION_WIDTH) / TILE_WIDTH);
}

static int RunHeadlessApiStep(int frame, u16 *outKeys)
{
    static bool8 sCaptureLeak = FALSE;
    static bool8 sCaptureSeen = FALSE;
    static bool8 sInjectSeen = FALSE;
    Player *p = &gPlayers[gStageData.playerIndex];
    const u16 kRed = (u16)(UI_DRAW_RGB(248, 0, 0) | UI_DRAW_OPAQUE);
    const u16 kGreen = (u16)(UI_DRAW_RGB(0, 248, 0) | UI_DRAW_OPAQUE);
    const u16 kBlue = (u16)(UI_DRAW_RGB(0, 0, 248) | UI_DRAW_OPAQUE);
    const u16 kYellow = (u16)(UI_DRAW_RGB(248, 248, 0) | UI_DRAW_OPAQUE);
    const u16 kWhite = (u16)(UI_DRAW_RGB(248, 248, 248) | UI_DRAW_OPAQUE);
    const int Y = API_GATE_Y;

    if (frame == 0) {
        if (!ApiGateInstall()) {
            printf("[API_TEST] FAIL: could not install the fixture mods from tests/mods (run from the repository root)\n");
            ApiGateRestore();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
        return -1;
    }

    sApiGroup = API_G_EVENTS;
    /* --- events driven from the engine side --- */
    if (frame == 60) {
        u16 before = gStageData.rings;
        AddRings(3);
        API_CHECK(before == 5 && gStageData.rings == 11, "ring_gain hook should turn +3 into +6 (rings %u -> %u)", (unsigned)before,
                  (unsigned)gStageData.rings);
    }
    if (frame == 70) {
        u8 before = gStageData.lives;
        AddLives(1);
        API_CHECK(gStageData.lives == before, "life_gain hook should cancel the extra life (lives %u -> %u)", (unsigned)before,
                  (unsigned)gStageData.lives);
    }
    if (frame == 80) {
        gFlags |= FLAGS_PAUSE_GAME;
    }
    if (frame == 82) {
        gFlags &= ~FLAGS_PAUSE_GAME;
    }
    if (frame == 200) {
        /* No boss in this stage: the dispatch is checked here, the engine sites by reading. */
        ModEvent_BossHit(3);
        ModEvent_BossHit(0); /* the last hit also reports the defeat */
        ModEvent_BossDefeated(); /* once per stage load */
    }

    /* --- events from the real engine sites: a checkpoint, two item boxes and an enemy are created
     * where the player stands, and their own tasks do the rest --- */
    {
        static MapEntity sMe[4];
        static s32 sCheckX, sCheckY;
        static u16 sRings;
        static int sEnemyFrame = -1;
        static bool8 sBoxPlaced = FALSE;
        u16 rx, ry;
        if (frame == 705) {
            API_CHECK(!(p->moveState & MOVESTATE_DEAD) && p->callback != NULL, "the player should be back in play by frame 705");
            gStageData.rings = 20;
            ApiPlaceEntity(&sMe[0], p, 0, &rx, &ry);
            sMe[0].d.uData[4] = 1;
            sCheckX = TO_WORLD_POS(sMe[0].x, rx);
            sCheckY = TO_WORLD_POS(sMe[0].y, ry);
            CreateEntity_Checkpoint(&sMe[0], rx, ry, 0);
        }
        if (frame == 725) {
            /* first box: where the player stands; the fixture's hook cancels it */
            sRings = gStageData.rings;
            ApiPlaceEntity(&sMe[1], p, 0, &rx, &ry);
            sMe[1].index = 2; /* 10 rings */
            CreateEntity_ItemBox(&sMe[1], rx, ry, 0);
        }
        if (frame == 810) {
            API_CHECK(gStageData.rings == sRings, "a cancelled item box must give nothing (rings %u -> %u)", (unsigned)sRings,
                      (unsigned)gStageData.rings);
        }
        if (frame >= 810 && frame < 814) {
            *outKeys |= A_BUTTON;
        }
        if (frame >= 814 && frame < 860 && !sBoxPlaced && (p->moveState & MOVESTATE_IN_AIR) && p->qSpeedAirY > 0) {
            /* second box: under the player as they come down from a spin jump */
            sBoxPlaced = TRUE;
            sRings = gStageData.rings;
            ApiPlaceEntity(&sMe[2], p, 30, &rx, &ry);
            sMe[2].index = 2;
            CreateEntity_ItemBox(&sMe[2], rx, ry, 0);
        }
        if (frame == 899) {
            API_CHECK(gStageData.rings == sRings + 10, "the second item box should give 10 rings (rings %u -> %u)", (unsigned)sRings,
                      (unsigned)gStageData.rings);
        }
        if (frame >= 900 && frame < 904) {
            *outKeys |= A_BUTTON; /* a spin jump */
        }
        if (frame >= 904 && frame < 950 && sEnemyFrame < 0 && (p->moveState & MOVESTATE_IN_AIR) && p->qSpeedAirY > 0) {
            /* the player is coming down in a spin: an enemy right under them gets bounced on */
            sEnemyFrame = frame;
            ApiPlaceEntity(&sMe[3], p, 30, &rx, &ry);
            CreateEntity_Spinner(&sMe[3], rx, ry, 0);
        }
        if (frame == 965) {
            API_CHECK(sEnemyFrame >= 0, "the player never left the ground for the enemy test");
            API_CHECK(p->callback == Player_800D944, "player:set_state did not install the engine state");
            p->idleAndCamCounter = 2;
        }
        if (frame == API_GATE_END_FRAME) {
            sApiCheckX = sCheckX;
            sApiCheckY = sCheckY;
        }
    }

    sApiGroup = API_G_INPUT;
    /* --- input: A for the jump action, B while the mod has captured input --- */
    if (frame >= 300 && frame <= 312) {
        *outKeys |= A_BUTTON;
    }
    if (frame >= 336 && frame <= 344) {
        *outKeys |= B_BUTTON;
        if (frame >= 338) {
            sCaptureSeen = sCaptureSeen || ModInput_IsCaptured();
            if (gInput & B_BUTTON) {
                sCaptureLeak = TRUE;
            }
        }
    }
    if (frame >= 355 && frame <= 380 && (gInput & L_BUTTON)) {
        sInjectSeen = TRUE;
    }

    sApiGroup = API_G_DRAWING;
    /* --- drawing --- */
    if (frame == 384) {
        int w = gBaseDisplayWidth;
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();
        if (sHeadlessRender) {
            DumpHeadlessNamedPng("api_gate.png");
        }
        API_CHECK(ApiCountHud(0, Y, 10, Y + 10, kRed) == 100, "fill_rect: solid block");
        {
            int game = ApiCountHud(0, Y + 60, 200, Y + 88, 0), gameWhite = ApiCountHud(0, Y + 60, 200, Y + 88, kWhite);
            int tinted = ApiCountHud(0, Y + 90, 200, Y + 118, 0), tintedRed = ApiCountHud(0, Y + 90, 200, Y + 118, kRed);
            API_CHECK(game > 60 && gameWhite < game, "game font text: %d pixels, %d of them white (should keep its own colours)", game,
                      gameWhite);
            API_CHECK(tinted > 30 && tintedRed == tinted, "tinted sprite font: %d pixels, %d red", tinted, tintedRed);
            API_CHECK(ApiCountHud(260, 0, w, gBaseDisplayHeight, 0) > 100, "draw_sprite of an 8bpp animation drew %d pixels",
                      ApiCountHud(260, 0, w, gBaseDisplayHeight, 0));
        }
        API_CHECK(hudAlpha[(Y + 5) * w + 5] == 255, "fill_rect: solid block must be opaque");
        API_CHECK(ApiCountHud(20, Y, 30, Y + 10, kBlue) == 100 && hudAlpha[(Y + 5) * w + 25] == 128,
                  "fill_rect with alpha over an empty overlay (alpha %u)", (unsigned)hudAlpha[(Y + 5) * w + 25]);
        {
            u16 c = hudImage[(Y + 5) * w + 45];
            int r = c & 0x1F, b = (c >> 10) & 0x1F;
            API_CHECK((c & 0x8000u) && hudAlpha[(Y + 5) * w + 45] == 255 && r >= 14 && r <= 17 && b >= 14 && b <= 17,
                      "fill_rect with alpha over a solid pixel should blend (got r=%d b=%d a=%u)", r, b, (unsigned)hudAlpha[(Y + 5) * w + 45]);
        }
        API_CHECK(ApiCountHud(0, Y, w, Y + 12, kGreen) == 25, "set_clip: %d green pixels, expected 25", ApiCountHud(0, Y, w, Y + 12, kGreen));
        API_CHECK(ApiCountHud(70, Y, 76, Y + 6, kYellow) == 20, "draw_rect outline");
        API_CHECK(ApiCountHud(80, Y, 90, Y + 1, kYellow) == 10, "draw_line");
        API_CHECK(ApiCountHud(100, Y, 104, Y + 8, kRed) == 32, "draw_image: opaque half");
        API_CHECK(ApiCountHud(104, Y, 108, Y + 8, kBlue) == 28 && hudAlpha[(Y + 1) * w + 105] == 128, "draw_image: translucent half keeps its alpha");
        API_CHECK(ApiCountHud(106, Y + 6, 108, Y + 8, 0) == 0, "draw_image: transparent pixels must not be drawn");
        API_CHECK(ApiCountHud(120, Y, 128, Y + 8, kRed) == 64, "draw_image: source rectangle scaled x2");
        API_CHECK(ApiCountHud(144, Y, 148, Y + 8, kRed) == 32 && ApiCountHud(140, Y, 144, Y + 8, kBlue) == 28, "draw_image: flip_x");
        API_CHECK(ApiCountHud(0, Y + 20, 40, Y + 26, kGreen) == 42, "bitmap font text: %d pixels, expected 42",
                  ApiCountHud(0, Y + 20, 40, Y + 26, kGreen));
        API_CHECK(ApiCountHud(0, Y + 40, 60, Y + 40 + UI_DRAW_FONT_HEIGHT, kWhite) > 20, "built-in font text");
        API_CHECK(ApiCountHud(170, Y - 40, 240, Y + 60, 0) > 40, "draw_sprite: %d pixels", ApiCountHud(170, Y - 40, 240, Y + 60, 0));

        /* the mod console overlay (F3): opens over the game, lists what the fixture logged, closes again */
        sApiGroup = API_G_DIAG;
        int before = ApiCountHud(0, 0, w, gBaseDisplayHeight, 0);
        ModConsole_Toggle();
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();
        int open = ApiCountHud(0, 0, w, gBaseDisplayHeight, 0);
        if (sHeadlessRender) {
            DumpHeadlessNamedPng("api_gate_console.png");
        }
        ModConsole_Toggle();
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();
        API_CHECK(ModConsole_IsOpen() == FALSE && open > before + 2000 && ApiCountHud(0, 0, w, gBaseDisplayHeight, 0) == before,
                  "console overlay: %d pixels closed, %d open", before, open);
    }

    if (frame < API_GATE_END_FRAME) {
        return -1;
    }

    sApiGroup = API_G_INPUT;
    API_CHECK(sCaptureSeen && !sCaptureLeak, "input capture: the game must not see keys while a mod holds input (seen=%d leak=%d)", sCaptureSeen,
              sCaptureLeak);
    API_CHECK(sInjectSeen, "input inject: the game never saw the injected key");

    sApiGroup = API_G_DIAG;
    /* --- what the fixture saw --- */
    char storagePath[1024];
    Platform_BuildPrefFilePath(storagePath, sizeof(storagePath), "mod_data/apitest.main.json");
    JsonValue *stored = Json_ParseFile(storagePath);
    const JsonValue *r = Json_Get(stored, "results");
    API_CHECK(r != NULL, "the fixture did not write its results (did it reach frame 990?)");
    printf("[API_TEST] late events: %s\n", Json_GetString(r, "trace", "(none)"));
    static const struct {
        int group;
        const char *name;
    } kMustBeTrue[] = {
        { API_G_DRAWING, "image_size" },
        { API_G_DRAWING, "font_size" },
        { API_G_DRAWING, "bad_image" },
        { API_G_DRAWING, "bad_path" },
        { API_G_DRAWING, "game_font" },
        { API_G_DRAWING, "sprite_font" },
        { API_G_DRAWING, "bad_game_font" },
        { API_G_DRAWING, "bad_sprite_font" },
        { API_G_PLAYER, "state_name" },
        { API_G_PLAYER, "state_list" },
        { API_G_PLAYER, "state_all_named" },
        { API_G_PLAYER, "state_names_unique" },
        { API_G_PLAYER, "state_seen_hurt" },
        { API_G_PLAYER, "state_seen_jump" },
        { API_G_PLAYER, "state_seen_death" },
        { API_G_PLAYER, "state_seen_ground" },
        { API_G_PLAYER, "state_unknown" },
        { API_G_PLAYER, "set_state" },
        { API_G_PLAYER, "set_state_symbol" },
        { API_G_PLAYER, "state_change" },
        { API_G_WORLD, "vs_record" },
        { API_G_WORLD, "vs_record_partial" },
        { API_G_WORLD, "vs_record_clear" },
        { API_G_WORLD, "vs_record_restore" },
        { API_G_WORLD, "vs_record_range" },
        { API_G_WORLD, "cam_default_target" },
        { API_G_WORLD, "cam_target_point" },
        { API_G_WORLD, "cam_target_moved" },
        { API_G_WORLD, "cam_follow" },
        { API_G_WORLD, "cam_lock" },
        { API_G_WORLD, "cam_locked_stays" },
        { API_G_WORLD, "cam_snap_back" },
        { API_G_DRAWING, "font_width" },
        { API_G_DRAWING, "wrap_lines" },
        { API_G_DRAWING, "newline_lines" },
        { API_G_MODS, "import" },
        { API_G_MODS, "import_missing" },
        { API_G_MODS, "mods_list" },
        { API_G_MODS, "mods_is_loaded" },
        { API_G_EVENTS, "screen" },
        { API_G_EVENTS, "hurt_landed" },
        { API_G_EVENTS, "hurt_cancelled" },
        { API_G_EVENTS, "killed" },
        { API_G_EVENTS, "dead_flag" },
        { API_G_TIMERS, "after_not_early" },
        { API_G_TIMERS, "after" },
        { API_G_TIMERS, "every" },
        { API_G_TIMERS, "task" },
        { API_G_TIMERS, "timer_cancel" },
        { API_G_PLAYER, "item_shield" },
        { API_G_PLAYER, "item_magnet" },
        { API_G_PLAYER, "shield_set" },
        { API_G_PLAYER, "item_invincible" },
        { API_G_PLAYER, "item_rings" },
        { API_G_PLAYER, "item_speed" },
        { API_G_PLAYER, "bad_item" },
        { API_G_PLAYER, "fields_types" },
        { API_G_PLAYER, "partner" },
        { API_G_PLAYER, "input_lock" },
        { API_G_PLAYER, "input_unlock" },
        { API_G_PLAYER, "unknown_field" },
        { API_G_PLAYER, "teleport" },
        { API_G_PLAYER, "anim_override_set" },
        { API_G_PLAYER, "anim_bad_id" },
        { API_G_PLAYER, "anim_bad_variant" },
        { API_G_PLAYER, "sprite_info_game" },
        { API_G_PLAYER, "hitbox" },
        { API_G_PLAYER, "anim_override_shown" },
        { API_G_PLAYER, "anim_override_expired" },
        { API_G_PLAYER, "anim_override_held" },
        { API_G_PLAYER, "anim_override_cleared" },
        { API_G_WORLD, "stage_fields" },
        { API_G_WORLD, "time_record" },
        { API_G_WORLD, "time_record_range" },
        { API_G_WORLD, "save_name" },
        { API_G_WORLD, "camera_fields" },
        { API_G_WORLD, "camera_shake" },
        { API_G_DIAG, "stats" },
        { API_G_INPUT, "capture" },
        { API_G_INPUT, "capture_released" },
        { API_G_INPUT, "input_held" },
        { API_G_INPUT, "input_action" },
        { API_G_INPUT, "input_capture_raw" },
        { API_G_INPUT, "input_repeat" },
        { API_G_INPUT, "unknown_action" },
    };
    for (size_t i = 0; r != NULL && i < ARRAY_COUNT(kMustBeTrue); i++) {
        sApiGroup = kMustBeTrue[i].group;
        API_CHECK(Json_Get(r, kMustBeTrue[i].name) != NULL && Json_GetBool(r, kMustBeTrue[i].name, FALSE), "fixture check '%s' failed",
                  kMustBeTrue[i].name);
    }
    sApiGroup = API_G_EVENTS;
    if (r != NULL) {
        int livesStart = Json_GetInt(r, "lives_start", -1), livesEnd = Json_GetInt(r, "lives_end", -1);
        API_CHECK(Json_GetInt(r, "ring_gain_total", -1) == 5, "ring_gain total argument");
        API_CHECK(Json_GetInt(r, "n_life_gain", 0) == 1, "life_gain fired %d times", Json_GetInt(r, "n_life_gain", 0));
        API_CHECK(Json_GetInt(r, "rings_before_hurt", -1) == 11 && Json_GetInt(r, "rings_after_hurt", -1) == 0
                      && Json_GetInt(r, "ring_loss_count", -1) == 11 && Json_GetInt(r, "n_ring_loss", 0) == 1,
                  "hurt should scatter all 11 rings (before=%d after=%d ring_loss count=%d fired=%d)", Json_GetInt(r, "rings_before_hurt", -1),
                  Json_GetInt(r, "rings_after_hurt", -1), Json_GetInt(r, "ring_loss_count", -1), Json_GetInt(r, "n_ring_loss", 0));
        API_CHECK(Json_GetInt(r, "n_pause", 0) == 1 && Json_GetInt(r, "n_unpause", 0) == 1, "pause/unpause fired %d/%d times",
                  Json_GetInt(r, "n_pause", 0), Json_GetInt(r, "n_unpause", 0));
        API_CHECK(Json_GetInt(r, "n_item_box", 0) == 2 && Json_GetInt(r, "item_box_item", -1) == 2,
                  "item_box: two real boxes were opened, the hook saw %d (item %d)", Json_GetInt(r, "n_item_box", 0),
                  Json_GetInt(r, "item_box_item", -1));
        API_CHECK(Json_GetInt(r, "n_boss_hit", 0) == 2 && Json_GetInt(r, "boss_hits_left", -1) == 0 && Json_GetInt(r, "n_boss_defeated", 0) == 1,
                  "boss events: boss_hit fired %d times, boss_defeated %d times", Json_GetInt(r, "n_boss_hit", 0),
                  Json_GetInt(r, "n_boss_defeated", 0));
        API_CHECK(Json_GetInt(r, "n_stage_clear", 0) == 1 && Json_GetInt(r, "clear_level", -1) == LEVEL_INDEX(ZONE_1, ACT_1)
                      && Json_GetBool(r, "clear_time_ok", FALSE) && Json_GetBool(r, "state_change_seen", FALSE),
                  "stage_clear from the engine's end-of-act state: fired %d times (level %d, time ok %d, state change seen %d)",
                  Json_GetInt(r, "n_stage_clear", 0), Json_GetInt(r, "clear_level", -1), Json_GetBool(r, "clear_time_ok", FALSE),
                  Json_GetBool(r, "state_change_seen", FALSE));
        API_CHECK(Json_GetInt(r, "n_enemy", 0) == 1, "enemy_defeated: a real enemy was spin-jumped, the hook fired %d times",
                  Json_GetInt(r, "n_enemy", 0));
        API_CHECK(Json_GetInt(r, "n_checkpoint", 0) == 1 && abs(Json_GetInt(r, "checkpoint_x", -9999) - (int)sApiCheckX) <= 8
                      && abs(Json_GetInt(r, "checkpoint_y", -9999) - (int)sApiCheckY) <= 8,
                  "checkpoint: a real checkpoint at (%d,%d), the hook fired %d times at (%d,%d)", (int)sApiCheckX, (int)sApiCheckY,
                  Json_GetInt(r, "n_checkpoint", 0), Json_GetInt(r, "checkpoint_x", -9999), Json_GetInt(r, "checkpoint_y", -9999));
        API_CHECK(Json_GetInt(r, "n_death", 0) >= 1, "player_death never fired");
        API_CHECK(Json_GetInt(r, "n_life_loss", 0) == 1 && livesEnd == livesStart - 1 && Json_GetInt(r, "life_loss_lives", -1) == livesEnd,
                  "life_loss: fired %d times, lives %d -> %d", Json_GetInt(r, "n_life_loss", 0), livesStart, livesEnd);
        API_CHECK(Json_GetInt(r, "n_screen", 0) >= 1 && strcmp(Json_GetString(r, "screen_name", ""), "stage") == 0, "screen_change event");
        sApiGroup = API_G_DRAWING;
        API_CHECK(Json_GetInt(r, "hud_w", 0) == gBaseDisplayWidth && Json_GetInt(r, "hud_h", 0) == gBaseDisplayHeight, "hud size");
        API_CHECK(Json_GetInt(r, "text_w", 0) > 0 && Json_GetInt(r, "text_h", 0) == UI_DRAW_FONT_HEIGHT + 1, "draw_text return values");
    }
    Json_Free(stored);

    sApiGroup = API_G_DIAG;
    API_CHECK(ModConsole_ErrorCount() == 0, "the mod console recorded %d error(s)", ModConsole_ErrorCount());

    sApiGroup = API_G_EVENTS;
    /* --- leaving the stage, then unloading --- */
    u32 exitsBefore = ModLua_EventCallCount("stage_exit");
    VideoConfig_SetInGameplayStage(FALSE);
    API_CHECK(ModLua_EventCallCount("stage_exit") == exitsBefore + 1, "stage_exit did not fire when the stage ended");
    sApiGroup = API_G_MODS;
    ApiGateRestore();
    API_CHECK(!ModInput_IsCaptured(), "input still captured after the mods were unloaded");
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        API_CHECK(m == NULL || strncmp(m->id, "apitest.", 8) != 0, "fixture mod still listed after removal");
    }
    for (int g = 0; g < API_G_COUNT; g++) {
        printf("[API_TEST] %-18s %s\n", kApiGroups[g], (sApiFails[g] == 0) ? "ok" : "FAILED");
    }
    if (sApiOk) {
        printf("[API_TEST] PASS (%d API groups)\n", API_G_COUNT);
    }
    return sApiOk ? 1 : 0;
}

/*
 * HEADLESS_TEST_SPRITES=1: loads the example mod's emblem sheet (48x48 frames, so each frame is
 * sliced into several hardware sprites), animates it inside a stage through the normal sprite
 * pipeline and checks that it reaches the screen.
 */
typedef struct {
    Sprite s;
    u32 framesSeen; /* bit per frame number shown */
    u32 updates;
    u8 maxSubFrames;
} SpriteTestTask;

static struct Task *sSpriteTestTask = NULL;

static void Task_SpriteTest(void)
{
    SpriteTestTask *t = TASK_DATA(gCurTask);
    UpdateSpriteAnimation(&t->s);
    DisplaySprite(&t->s);
    t->updates++;
    if (t->s.frameNum >= 0 && t->s.frameNum < 32) {
        t->framesSeen |= 1u << t->s.frameNum;
    }
    if (t->s.numSubFrames > t->maxSubFrames) {
        t->maxSubFrames = t->s.numSubFrames;
    }
}

#define SPRITE_TEST_CHECK(cond, ...)                                                                                                       \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[SPRITE_TEST] FAIL: " __VA_ARGS__);                                                                                    \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

typedef struct {
    char id[128];
    bool8 enabled;
} SpriteGateSavedMod;

static SpriteGateSavedMod sSpriteGateSaved[MOD_MAX_MODS];
static int sSpriteGateSavedCount = 0;

static bool32 SpriteGateInstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/sprites_test", "zz_spritetest"); }
static void SpriteGateRemoveFiles(void) { ModLoader_RemoveFixtureMod("zz_spritetest"); }

static void SpriteGateRestore(void)
{
    SpriteGateRemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    int count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sSpriteGateSavedCount; k++) {
            if (strcmp(m->id, sSpriteGateSaved[k].id) == 0) {
                ModLoader_SetModEnabled(i, sSpriteGateSaved[k].enabled);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/spritetest.main.json");
    remove(path);
}

static bool32 SpriteGateInstall(void)
{
    int count = ModLoader_GetModCount();
    sSpriteGateSavedCount = 0;
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sSpriteGateSaved[sSpriteGateSavedCount].id, sizeof(sSpriteGateSaved[0].id), "%s", m->id);
            sSpriteGateSaved[sSpriteGateSavedCount++].enabled = m->enabled;
        }
    }
    if (!SpriteGateInstallFiles()) {
        return FALSE;
    }
    return Check_ApplyOnly("spritetest.main");
}

static bool32 SpriteReadWorldRgb555(int x, int y, u16 *outPx)
{
    if (x < 0 || y < 0 || x >= gDisplayWidth || y >= gDisplayHeight) {
        return FALSE;
    }
    if (sHasSeparateBg) {
        u32 rgba = sWorldRgba[y * gDisplayWidth + x];
        if ((rgba >> 24) == 0) {
            *outPx = 0;
            return FALSE;
        }
        *outPx = (u16)UI_DRAW_RGB(rgba & 0xFF, (rgba >> 8) & 0xFF, (rgba >> 16) & 0xFF);
        return TRUE;
    }
    *outPx = gameImage[y * gDisplayWidth + x] & 0x7FFF;
    return TRUE;
}

static int SpriteCountUniqueWorld(int x0, int y0, int x1, int y1)
{
    u16 seen[256];
    int count = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            u16 px = 0;
            if (!SpriteReadWorldRgb555(x, y, &px) || px == 0) {
                continue;
            }
            bool32 dup = FALSE;
            for (int k = 0; k < count; k++) {
                if (seen[k] == px) {
                    dup = TRUE;
                    break;
                }
            }
            if (!dup && count < 256) {
                seen[count++] = px;
            }
        }
    }
    return count;
}

static int SpriteCountUniqueHud(int x0, int y0, int x1, int y1)
{
    u16 seen[256];
    int count = 0;
    for (int y = y0; y < y1 && y < gBaseDisplayHeight; y++) {
        for (int x = x0; x < x1 && x < gBaseDisplayWidth; x++) {
            u16 raw = hudImage[y * gBaseDisplayWidth + x];
            if ((raw & UI_DRAW_OPAQUE) == 0) {
                continue;
            }
            u16 px = raw & 0x7FFF;
            bool32 dup = FALSE;
            for (int k = 0; k < count; k++) {
                if (seen[k] == px) {
                    dup = TRUE;
                    break;
                }
            }
            if (!dup && count < 256) {
                seen[count++] = px;
            }
        }
    }
    return count;
}

static void SpriteCheckColorStats(bool32 isHud, int x0, int y0, int x1, int y1, int *outGreenCyan, int *outRed, int *outMagentaWhite,
                                  int *outSpanW, int *outSpanH)
{
    int gc = 0, red = 0, mw = 0;
    int minX = x1, maxX = x0 - 1, minY = y1, maxY = y0 - 1;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            u16 px = 0;
            if (isHud) {
                if (x < 0 || y < 0 || x >= gBaseDisplayWidth || y >= gBaseDisplayHeight) {
                    continue;
                }
                u16 raw = hudImage[y * gBaseDisplayWidth + x];
                if ((raw & UI_DRAW_OPAQUE) == 0) {
                    continue;
                }
                px = raw & 0x7FFF;
            } else {
                if (!SpriteReadWorldRgb555(x, y, &px) || px == 0) {
                    continue;
                }
            }
            int r = (px & 0x1F) << 3;
            int g = ((px >> 5) & 0x1F) << 3;
            int b = ((px >> 10) & 0x1F) << 3;
            if (g >= 180 && r < 100) {
                gc++;
            }
            if (r >= 200 && g < 80 && b < 80) {
                red++;
            }
            if ((r >= 200 && b >= 180) || (r >= 230 && g >= 230 && b >= 230)) {
                mw++;
            }
            if ((r >= 200 && g < 80 && b < 80) || (r >= 200 && g >= 180) || (r >= 230 && g >= 230 && b >= 230)) {
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                if (y < minY) minY = y;
                if (y > maxY) maxY = y;
            }
        }
    }
    if (outGreenCyan) *outGreenCyan = gc;
    if (outRed) *outRed = red;
    if (outMagentaWhite) *outMagentaWhite = mw;
    if (outSpanW) *outSpanW = (maxX >= minX) ? (maxX - minX + 1) : 0;
    if (outSpanH) *outSpanH = (maxY >= minY) ? (maxY - minY + 1) : 0;
}

static JsonValue *SpriteReadStoredResults(JsonValue **outRoot)
{
    char storagePath[1024];
    Platform_BuildPrefFilePath(storagePath, sizeof(storagePath), "mod_data/spritetest.main.json");
    *outRoot = Json_ParseFile(storagePath);
    return (*outRoot != NULL) ? Json_Get(*outRoot, "results") : NULL;
}

static int RunHeadlessSpriteStep(int frame)
{
    static int sAnim = -1;
    static ModSpriteInfo sInfo;
    static bool32 ok = TRUE;
    static u32 sPreWarpEpoch = 0;
    static int sLegacyFrames = 0;
    static int sLegacyTiles = 0;
    static int sLegacyParts = 0;
    static int sLegacyObj = 0;
    static int sLegacyPixels = 0;
    const int sprX = 60, sprY = 40;

    if (frame == 0) {
        ok = TRUE;
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        return -1;
    }
    if (frame == 10) {
        char modsDir[1024], jsonPath[1280], sheetPath[1280], err[256];
        ModLoader_GetModsDir(modsDir, sizeof(modsDir));
        snprintf(jsonPath, sizeof(jsonPath), "%s/example_mod/sprites/emblem.json", modsDir);
        snprintf(sheetPath, sizeof(sheetPath), "%s/example_mod/sprites/emblem.png", modsDir);
        JsonValue *def = Json_ParseFile(jsonPath);
        sAnim = ModSprite_Load(def, sheetPath, err, sizeof(err));
        int again = ModSprite_Load(def, sheetPath, err, sizeof(err));
        JsonValue *bad = Json_Parse("{\"sheet\":\"x\",\"frames\":[{\"x\":0,\"y\":0,\"w\":4000,\"h\":8}]}");
        char badErr[256];
        int badAnim = ModSprite_Load(bad, sheetPath, badErr, sizeof(badErr));
        Json_Free(bad);
        Json_Free(def);
        if (sAnim < MOD_SPRITE_ANIM_BASE || again != sAnim || badAnim >= 0 || !ModSprite_GetInfo(sAnim, &sInfo)) {
            printf("[SPRITE_TEST] FAIL: load (anim=%d, reload=%d, bad=%d, err='%s')\n", sAnim, again, badAnim, err);
            return 0;
        }

        sSpriteTestTask = TaskCreate(Task_SpriteTest, sizeof(SpriteTestTask), 0x2000, 0, NULL);
        SpriteTestTask *t = TASK_DATA(sSpriteTestTask);
        memset(t, 0, sizeof(*t));
        Sprite *s = &t->s;
        SPRITE_INIT(s, sInfo.maxTiles, sAnim, 0, 2, 0);
        s->x = sprX;
        s->y = sprY;
        s->palId = 12;
        return -1;
    }
    if (frame < 100) {
        return -1;
    }
    if (frame == 100) {
        SpriteTestTask *t = TASK_DATA(sSpriteTestTask);
        SPRITE_TEST_CHECK(sInfo.frameCount == 4 && sInfo.variantCount == 1, "info frames=%u variants=%u", sInfo.frameCount, sInfo.variantCount);
        SPRITE_TEST_CHECK(sInfo.maxTiles > 16 && sInfo.maxParts >= 4, "frame not sliced into several OBJ (tiles=%u, parts=%u)",
                          sInfo.maxTiles, sInfo.maxParts);
        SPRITE_TEST_CHECK(t->updates >= 80, "sprite task ran %u times", (unsigned)t->updates);
        SPRITE_TEST_CHECK(t->framesSeen == 0xF, "animation did not cycle through all 4 frames (mask 0x%X)", (unsigned)t->framesSeen);
        SPRITE_TEST_CHECK(t->maxSubFrames >= 4, "sprite displayed with %u OBJ", (unsigned)t->maxSubFrames);
        SPRITE_TEST_CHECK(t->s.hitboxes[0].index == -1 || t->s.hitboxes[0].b.right == 16, "generated hitbox command is wrong");

        DrawFrame(gameImage);
        const u16 orange = (u16)UI_DRAW_RGB(248, 144, 48);
        int orangePixels = 0;
        for (int y = sprY - 24; y < sprY + 24; y++) {
            for (int x = sprX - 24; x < sprX + 24; x++) {
                u16 px = 0;
                if (SpriteReadWorldRgb555(x, y, &px) && px == orange) {
                    orangePixels++;
                }
            }
        }
        SPRITE_TEST_CHECK(orangePixels > 150, "emblem not found in the rendered frame (%d matching pixels)", orangePixels);
        if (sHeadlessRender) {
            DumpHeadlessNamedPng("sprite_test.png");
        }
        sLegacyFrames = sInfo.frameCount;
        sLegacyTiles = sInfo.maxTiles;
        sLegacyParts = sInfo.maxParts;
        sLegacyObj = (int)t->maxSubFrames;
        sLegacyPixels = orangePixels;

        TaskDestroy(sSpriteTestTask);
        sSpriteTestTask = NULL;
        ModSprite_ResetForReload();

        SPRITE_TEST_CHECK(SpriteGateInstall(), "could not install tests/mods/sprites_test fixture");
        if (!ok) {
            SpriteGateRestore();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        return -1;
    }

    if (frame < 190) {
        return -1;
    }
    if (frame == 190) {
        ModConsole_Clear();
        DrawFrame(gameImage);
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();
        JsonValue *stored = NULL;
        JsonValue *r = SpriteReadStoredResults(&stored);
        SPRITE_TEST_CHECK(r != NULL, "missing spritetest.main results");
        static const char *const kLuaChecks[] = {
            "bad_rgba_4bpp_err", "bad_idx8_4bpp_err", "info_4bpp_ok", "info_8bpp_ok", "info_recolor_ok",
            "replace_per_frame_ok", "restore_ok", "replace_wholesale_ok", "spawn_ok",
            "acmd_frame0_hb_ok", "acmd_frame0_attrs_ok", "acmd_frame0_translate_ok",
            "acmd_frame1_clear_ok", "acmd_next_anim_ok", "hud_drawn",
        };
        for (size_t i = 0; r != NULL && i < ARRAY_COUNT(kLuaChecks); i++) {
            SPRITE_TEST_CHECK(Json_GetBool(r, kLuaChecks[i], FALSE), "Lua fixture check '%s' failed", kLuaChecks[i]);
        }
        SPRITE_TEST_CHECK(r != NULL && Json_GetInt(r, "tick_count", 0) >= 60, "tick_count=%d", r ? Json_GetInt(r, "tick_count", 0) : 0);
        Json_Free(stored);

        ModSpriteStats st;
        ModSprite_GetStats(&st);
        SPRITE_TEST_CHECK(st.activeSlots >= 5 && st.activeInstances >= 5 && st.activeRomReplaces == 1 && st.liveBytes > 0,
                          "unexpected stats in Act 1 (slots=%d inst=%d rep=%d bytes=%zu)",
                          st.activeSlots, st.activeInstances, st.activeRomReplaces, st.liveBytes);

        DrawFrame(gameImage);
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();

        int uniq8 = SpriteCountUniqueWorld(28, 32, 60, 64);
        SPRITE_TEST_CHECK(uniq8 >= 24, "8bpp world sprite showed only %d unique colors (expected >=24)", uniq8);

        int recGc = 0, recRed = 0;
        SpriteCheckColorStats(FALSE, 80, 32, 112, 64, &recGc, &recRed, NULL, NULL, NULL);
        SPRITE_TEST_CHECK(recGc >= 100 && recRed == 0, "recolor sprite check (greenCyan=%d red=%d)", recGc, recRed);

        int affRed = 0, affW = 0, affH = 0;
        SpriteCheckColorStats(FALSE, 120, 16, 192, 88, NULL, &affRed, NULL, &affW, &affH);
        SPRITE_TEST_CHECK(affRed >= 150 && (affW >= 34 || affH >= 34), "affine scaled+rotated sprite check (red=%d span=%dx%d)",
                          affRed, affW, affH);

        int repMw = 0;
        SpriteCheckColorStats(FALSE, 190, 34, 218, 62, NULL, NULL, &repMw, NULL, NULL);
        SPRITE_TEST_CHECK(repMw >= 40, "replaced ROM sprite pixels=%d", repMw);

        int hud8 = SpriteCountUniqueHud(28, 96, 60, 128);
        int hudRecGc = 0, hudRepMw = 0;
        SpriteCheckColorStats(TRUE, 80, 96, 112, 128, &hudRecGc, NULL, NULL, NULL, NULL);
        SpriteCheckColorStats(TRUE, 134, 98, 162, 126, NULL, NULL, &hudRepMw, NULL, NULL);
        SPRITE_TEST_CHECK(hud8 >= 24 && hudRecGc >= 100 && hudRepMw >= 40,
                          "HUD draw_sprite check (8bppColors=%d recolorPx=%d repPx=%d)", hud8, hudRecGc, hudRepMw);

        if (sHeadlessRender) {
            DumpHeadlessNamedPng("sprites_3a_act1.png");
        }

        sPreWarpEpoch = gVramHeapEpoch;
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_2), ASPECT_3_2, 1.0f);
        return -1;
    }

    if (frame < 240) {
        return -1;
    }
    if (frame == 240) {
        SPRITE_TEST_CHECK(gVramHeapEpoch > sPreWarpEpoch, "gVramHeapEpoch did not increment on Act 2 transition (%u -> %u)",
                          (unsigned)sPreWarpEpoch, (unsigned)gVramHeapEpoch);
        JsonValue *stored = NULL;
        JsonValue *r = SpriteReadStoredResults(&stored);
        SPRITE_TEST_CHECK(r != NULL && Json_GetBool(r, "act2_seen", FALSE) && Json_GetBool(r, "act2_persisted_ok", FALSE),
                          "Act 2 persistence check in Lua failed");
        Json_Free(stored);

        DrawFrame(gameImage);
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();

        int affRed2 = 0;
        SpriteCheckColorStats(FALSE, 120, 16, 192, 88, NULL, &affRed2, NULL, NULL, NULL);
        SPRITE_TEST_CHECK(affRed2 >= 150, "affine sprite did not survive Act 2 VRAM reset (red=%d)", affRed2);
        if (sHeadlessRender) {
            DumpHeadlessNamedPng("sprites_3a_act2.png");
        }

        /* The fixture goes as a user's mod does: its files out, then a reload with no stage running.
         * Nothing of it may be left. */
        SpriteGateRemoveFiles();
        Check_ApplyOnly(NULL);

        ModSpriteStats stAfter;
        ModSprite_GetStats(&stAfter);
        SPRITE_TEST_CHECK(stAfter.activeSlots == 0 && stAfter.activeInstances == 0 && stAfter.activeRomReplaces == 0 && stAfter.liveBytes == 0,
                          "a reload without the mod left resources active (slots=%d inst=%d rep=%d bytes=%zu)",
                          stAfter.activeSlots, stAfter.activeInstances, stAfter.activeRomReplaces, stAfter.liveBytes);
        ModSpriteInfo romInfo;
        SPRITE_TEST_CHECK(!ModSprite_GetInfo(1333, &romInfo), "ROM anim 1333 was not restored by a reload without the mod");
        SPRITE_TEST_CHECK(ModLua_FindMod("spritetest.main") < 0, "the fixture's Lua side outlived it");

        /* 5x install/reload/remove/reload: assert zero growth of the sprite pool across cycles and 0 bytes without the mod. */
        size_t cycleBytes = 0;
        for (int cyc = 0; cyc < 5; cyc++) {
            SPRITE_TEST_CHECK(SpriteGateInstallFiles() && Check_ApplyOnly("spritetest.main"), "reload cycle %d: the fixture did not load", cyc);
            ModLoader_FireOnStageLoad(LEVEL_INDEX(ZONE_1, ACT_1));
            ModLoader_FireOnFrameUpdate();
            ModSprite_UpdateInstances();
            ModSpriteStats stIn;
            ModSprite_GetStats(&stIn);
            if (cyc == 0) {
                cycleBytes = stIn.liveBytes;
                SPRITE_TEST_CHECK(cycleBytes > 0, "reload cycle 0 liveBytes == 0");
            } else {
                SPRITE_TEST_CHECK(stIn.liveBytes == cycleBytes, "reload cycle %d liveBytes drifted (%zu != %zu)",
                                  cyc, stIn.liveBytes, cycleBytes);
            }

            SpriteGateRemoveFiles();
            Check_ApplyOnly(NULL);
            ModSpriteStats stOut;
            ModSprite_GetStats(&stOut);
            SPRITE_TEST_CHECK(stOut.liveBytes == 0 && stOut.activeSlots == 0 && stOut.activeInstances == 0,
                              "reload cycle %d unload leak (slots=%d inst=%d bytes=%zu)",
                              cyc, stOut.activeSlots, stOut.activeInstances, stOut.liveBytes);
        }
        {
            long growth = 0;
            if (!Check_SecondCycleKeepsMemory("SPRITE_TEST", "spritetest.main", SpriteGateInstallFiles, SpriteGateRemoveFiles, &growth)) {
                ok = FALSE;
            }
        }

        SPRITE_TEST_CHECK(ModConsole_ErrorCount() == 0, "mod console recorded %d error(s)", ModConsole_ErrorCount());
        SpriteGateRestore();

        if (ok) {
            printf("[SPRITE_TEST] PASS (anim=%d, frames=%d, tiles=%d, obj_per_frame=%d, pixels=%d, step3a=OK, reload_bytes=%zu)\n",
                   sAnim, sLegacyFrames, sLegacyTiles, sLegacyObj, sLegacyPixels, cycleBytes);
        }
        return ok ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_CHARS=1: plays a stage as the example mod's custom character (a 6th roster
 * entry with its own sprites) and triggers its Lua double-jump hook with real button presses.
 */
#define CHAR_TEST_ID "sa3mac.bolt"

#define CHAR_TEST_CHECK(cond, ...)                                                                                                         \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[CHAR_TEST] FAIL: " __VA_ARGS__);                                                                                      \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static int CountWorldPixels(int cx, int cy, int halfW, int halfH, u16 colour)
{
    int n = 0;
    for (int y = cy - halfH; y < cy + halfH; y++) {
        for (int x = cx - halfW; x < cx + halfW; x++) {
            if (x < 0 || y < 0 || x >= gDisplayWidth || y >= gDisplayHeight) {
                continue;
            }
            u16 px = gameImage[y * gDisplayWidth + x] & 0x7FFF;
            if (sHasSeparateBg) {
                u32 rgba = sWorldRgba[y * gDisplayWidth + x];
                px = (u16)UI_DRAW_RGB(rgba & 0xFF, (rgba >> 8) & 0xFF, (rgba >> 16) & 0xFF);
            }
            if (px == colour) {
                n++;
            }
        }
    }
    return n;
}

static bool32 CharReplace_InstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/char_replace_test", "zz_charreplace"); }
static void CharReplace_RemoveFiles(void) { ModLoader_RemoveFixtureMod("zz_charreplace"); }

static int RunHeadlessCharStep(int frame, u16 *outKeys)
{
    static int sPhase = 0;
    static int sTimer = 0;
    static int sRosterId = -1;
    static s32 sFirstJumpPeak = 0; /* most negative vertical speed of the normal jump */
    static s32 sSecondJumpPeak = 0;
    static bool32 sOk = TRUE;
    Player *p = &gPlayers[PLAYER_1];
    bool32 ok = TRUE;

    if (frame == 0) {
        Check_StopGame(); /* the mods are applied with nothing of the game running */
        if (!LuaGateSetEnabled(TRUE)) {
            printf("[CHAR_TEST] FAIL: example mod not found\n");
            LuaGateRestoreEnabled();
            return 0;
        }
        static const char *const kNames[NUM_CHARACTERS] = { "sonic", "cream", "tails", "knuckles", "amy" };
        static const s16 kBases[NUM_CHARACTERS] = { 0, 163, 326, 489, 652 };
        for (int i = 0; i < NUM_CHARACTERS; i++) {
            const ModCharDef *vd = ModChar_Get(i);
            if (vd == NULL || !vd->loadedFromLua || ModChar_Find(kNames[i]) != i || vd->animBase != kBases[i]) {
                printf("[CHAR_TEST] FAIL: vanilla character %d ('%s') not properly loaded from Lua (vd=%p base=%d)\n", i, kNames[i],
                       (const void *)vd, vd ? vd->animBase : -1);
                LuaGateRestoreEnabled();
                return 0;
            }
        }
        if (CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) != VOICE__SONIC__WHOA || ModChar_KnockbackX(CHARACTER_SONIC) != 0x0160) {
            printf("[CHAR_TEST] FAIL: Sonic Lua voices/knockback mismatch\n");
            LuaGateRestoreEnabled();
            return 0;
        }
        sRosterId = ModChar_Find(CHAR_TEST_ID);
        const ModCharDef *info = ModChar_Get(sRosterId);
        if (ModChar_GetCount() != NUM_CHARACTERS + 1 || info == NULL || sRosterId != NUM_CHARACTERS) {
            printf("[CHAR_TEST] FAIL: roster has %d entries, '%s' is %d\n", ModChar_GetCount(), CHAR_TEST_ID, sRosterId);
            LuaGateRestoreEnabled();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        ModChar_SetPlayerChar(PLAYER_1, sRosterId);
        return -1;
    }

    const ModCharDef *info = ModChar_Get(sRosterId);
    const u16 jumpKey = gStageData.buttonConfig.jump;
    switch (sPhase) {
        case 0: /* wait until the stage intro hands over control */
            if (frame > 900) {
                printf("[CHAR_TEST] FAIL: never got control of the player\n");
                Check_StopGame();
                LuaGateRestoreEnabled();
                return 0;
            }
            if (frame > 200 && gInGameplayStage && !(p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                Sprite2 *s = &p->spriteInfoBody->s;
                int sx = I(p->qWorldX) - gCamera.x;
                int sy = I(p->qWorldY) - gCamera.y;
                DrawFrame(gameImage);
                int bodyPixels = CountWorldPixels(sx, sy, 22, 30, (u16)UI_DRAW_RGB(40, 96, 216));
                CHAR_TEST_CHECK(ModChar_GetPlayerChar(p) == sRosterId && p->charFlags.character == (u8)sRosterId,
                                "player is roster %d / engine character %d (expected real id %d)", ModChar_GetPlayerChar(p),
                                p->charFlags.character, sRosterId);
                CHAR_TEST_CHECK(s->anim >= info->animBase && s->anim < info->animBase + SA3_CHARANIM_COUNT,
                                "player sprite uses anim %d, outside the character's block at %d", s->anim, info->animBase);
                CHAR_TEST_CHECK(p->spriteInfoLimbs == NULL, "template limb sprites still attached");
                CHAR_TEST_CHECK(bodyPixels > 60, "custom sprite not on screen at the player's position (%d pixels)", bodyPixels);
                CHAR_TEST_CHECK(p->unk8C == (s32)(6.5f * 256.0f), "max_speed not applied (0x%X)", (unsigned)p->unk8C);
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("char_test.png");
                }
                sOk = sOk && ok;
                sPhase = 1;
                sTimer = 0;
            }
            break;
        case 1: /* jump */
            *outKeys = jumpKey;
            if (p->qSpeedAirY < sFirstJumpPeak) {
                sFirstJumpPeak = p->qSpeedAirY;
            }
            if (++sTimer >= 4) {
                sPhase = 2;
                sTimer = 0;
            }
            break;
        case 2: /* release; let the jump slow down */
            if (p->qSpeedAirY < sFirstJumpPeak) {
                sFirstJumpPeak = p->qSpeedAirY;
            }
            if (++sTimer >= 16) {
                CHAR_TEST_CHECK(p->moveState & MOVESTATE_IN_AIR, "player did not leave the ground");
                sOk = sOk && ok;
                sPhase = 3;
                sTimer = 0;
            }
            break;
        case 3: /* press jump again in mid-air: the Lua hook double-jumps */
            *outKeys = jumpKey;
            if (p->qSpeedAirY < sSecondJumpPeak) {
                sSecondJumpPeak = p->qSpeedAirY;
            }
            if (++sTimer >= 6) {
                sPhase = 4;
                sTimer = 0;
            }
            break;
        case 4: {
            if (++sTimer < 30) {
                break;
            }
            /* normal jump: jump_force 5.25 px/frame; double jump sets exactly -6 px/frame (minus gravity since) */
            CHAR_TEST_CHECK(sFirstJumpPeak <= -Q(5.0) && sFirstJumpPeak >= -Q(5.3), "jump_force not applied (peak %d)", (int)sFirstJumpPeak);
            CHAR_TEST_CHECK(sSecondJumpPeak <= -Q(5.5), "on_jump_action hook did not double-jump (peak %d)", (int)sSecondJumpPeak);
            sOk = sOk && ok;

            /* A reload without the mod (no stage running, as at Reset Game) must leave no trace of the
             * character and put the player back on Sonic (slot 0). */
            Check_StopGame();
            LuaGateSetEnabled(FALSE);
            ok = TRUE;
            CHAR_TEST_CHECK(ModChar_GetCount() == NUM_CHARACTERS, "roster still has %d entries after a reload without the mod", ModChar_GetCount());
            CHAR_TEST_CHECK(ModChar_Find(CHAR_TEST_ID) < 0 && ModLua_FindMod(LUA_GATE_MOD_ID) < 0, "the custom character or its mod outlived the reload");
            CHAR_TEST_CHECK(p->charFlags.character == CHARACTER_SONIC && ModChar_GetForPlayer(p) == ModChar_Get(CHARACTER_SONIC)
                                && ModChar_IdleAnim(p) == 0,
                            "player still bound to the character of the mod that is gone (char=%u)", p->charFlags.character);
            sOk = sOk && ok;

            /* sa3.characters.replace("sonic", ...): the fixture is installed and applied before the stage starts */
            ok = TRUE;
            CHAR_TEST_CHECK(CharReplace_InstallFiles() && Check_ApplyOnly("charreplace.test"), "failed to install char_replace_test fixture");
            const ModCharDef *rep = ModChar_Get(CHARACTER_SONIC);
            CHAR_TEST_CHECK(rep != NULL && rep->modified && strcmp(rep->name, "MODSONIC") == 0,
                            "replace('sonic') did not update Sonic name (%s)", rep ? rep->name : "<null>");
            CHAR_TEST_CHECK(CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) == 0x266, "replace('sonic') hurt voice=0x%X",
                            CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT));
            sOk = sOk && ok;
            PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
            ModChar_SetPlayerChar(PLAYER_1, CHARACTER_SONIC);
            sPhase = 6;
            sTimer = 0;
            break;
        }
        case 6: /* the replaced Sonic plays the stage */
            if (++sTimer > 900) {
                printf("[CHAR_TEST] FAIL: never got control of the replaced Sonic\n");
                CharReplace_RemoveFiles();
                Check_StopGame();
                LuaGateRestoreEnabled();
                return 0;
            }
            if (sTimer > 200 && gInGameplayStage && !(p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                CHAR_TEST_CHECK(p->unk8C == (s32)(8.25f * 256.0f), "replace('sonic') max_speed not applied (0x%X)", (unsigned)p->unk8C);
                CharReplace_RemoveFiles();
                Check_ApplyOnly(NULL);
                const ModCharDef *restored = ModChar_Get(CHARACTER_SONIC);
                CHAR_TEST_CHECK(restored != NULL && !restored->modified && strcmp(restored->name, "SONIC") == 0
                                    && CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) == VOICE__SONIC__WHOA,
                                "a reload without the replace mod did not restore Sonic cleanly (%s)", restored ? restored->name : "<null>");
                CHAR_TEST_CHECK(ModLua_FindMod("charreplace.test") < 0 && ModChar_GetCount() == NUM_CHARACTERS,
                                "the replace mod outlived the reload (roster %d)", ModChar_GetCount());
                {
                    long growth = 0;
                    if (!Check_SecondCycleKeepsMemory("CHAR_TEST", "charreplace.test", CharReplace_InstallFiles, CharReplace_RemoveFiles, &growth)) {
                        ok = FALSE;
                    }
                }
                LuaGateRestoreEnabled();
                sOk = sOk && ok;
                if (sOk) {
                    printf("[CHAR_TEST] PASS (roster=%d, id=%d, jump_peak=%d, double_jump_peak=%d, replace_sonic=OK, reload_without=clean)\n",
                           NUM_CHARACTERS + 1, sRosterId, (int)sFirstJumpPeak, (int)sSecondJumpPeak);
                }
                return sOk ? 1 : 0;
            }
            break;
    }
    return -1;
}

/*
 * HEADLESS_TEST_CHARS3C=1: Step 3C gate (Check 3C'). Installs the tests/mods/char_3c_test fixture
 * and checks the four contract scenarios: composed vanilla moves, a fully Lua-defined player state
 * with a per-frame attackbox defeating an enemy, a custom Lua movement solver, and that a reload
 * without the fixture (installed and removed with no stage running) leaves nothing of it.
 */
#define CHARS3C_CHECK(cond, ...)                                                                                                           \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[CHARS3C_TEST] FAIL: " __VA_ARGS__);                                                                                   \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

#define CHARS3C_MOD_DIR "zz_char3c"
#define CHARS3C_HYBRID "char3c.hybrid"
#define CHARS3C_LUASTATE "char3c.luastate"
#define CHARS3C_TANK "char3c.tank"
#define CHARS3C_DASHER "char3c.dasher"

/* One spin dash with real button presses: crouch, charge, tap once more, release. */
typedef struct {
    int stage;
    int timer;
    s32 firstVel; /* charge after the first charging frame */
    s32 tapVel; /* highest charge seen around the extra tap */
    s32 lastVel; /* charge stored when down was released */
    s32 releaseSpeed; /* ground speed on the release frame */
    s32 rollDelta; /* speed lost on the first rolling frame */
} Char3CSpindash;

/*
 * The vanilla cast's button bindings, as the original per-character switches in player.c had them
 * (index = pair-ability variant). Guards data/lua/characters against drifting from the game.
 */
static bool32 Char3CCheckVanillaBindings(Player *p)
{
    static const char *const kNames[NUM_CHARACTERS] = { "sonic", "cream", "tails", "knuckles", "amy" };
    static const char *const kGround[NUM_CHARACTERS][4] = {
        { "sonic.somersault", "sonic.skid_attack_strong", NULL, "shared.tag_attack" },
        { "cream.cheese_attack", "cream.cheese_attack_alt", "cream.cheese_attack_variant_c", "shared.tag_attack" },
        { "tails.tail_swipe", "tails.tail_spin", NULL, "shared.tag_attack" },
        { "knuckles.punch", "knuckles.uppercut", NULL, "shared.tag_attack" },
        { "amy.hammer_attack", NULL, NULL, "shared.tag_attack" },
    };
    static const char *const kAir[NUM_CHARACTERS][4] = {
        { NULL, "shared.air_spin", "sonic.air_attack", NULL },
        { NULL, "cream.cheese_attack_air", "cream.cheese_attack_air_alt", "cream.cheese_attack_air_variant_c" },
        { NULL, "shared.air_spin", "tails.air_attack", NULL },
        { NULL, "shared.air_spin", NULL, NULL },
        { NULL, "amy.hammer_attack_air", "amy.hammer_spin_air", NULL },
    };
    static const char *const kJump[NUM_CHARACTERS][4] = {
        { NULL, NULL, "sonic.air_dash", NULL },
        { NULL, "cream.umbrella_glide", "cream.fly", "cream.fly" },
        { "tails.fly", "tails.hover", "tails.high_fly", "tails.attack_fly" },
        { NULL, "knuckles.glide", "knuckles.knucklehead", "knuckles.rising_punch" },
        { NULL, "amy.air_hang_jump", "amy.air_dash", "amy.float_fall" },
    };
    /* jump in the air under water, by variant; Tails depends on two other bits instead */
    static const char *const kJumpWater[NUM_CHARACTERS][4] = {
        { NULL, NULL, "sonic.air_dash", NULL },
        { NULL, "cream.umbrella_glide", NULL, NULL },
        { NULL, NULL, NULL, NULL },
        { "knuckles.swim", "knuckles.swim", "knuckles.swim", "knuckles.swim" },
        { NULL, "amy.air_hang_jump", "amy.air_dash", "amy.float_fall" },
    };
    Player saved = *p;
    bool32 ok = TRUE;

#define CHARS3C_SAME(got, want) (((got) == NULL) ? ((want) == NULL) : ((want) != NULL && strcmp((got), (want)) == 0))
#define CHARS3C_BIND(got, want, what, v)                                                                                               \
    do {                                                                                                                               \
        const char *g_ = (got);                                                                                                        \
        const char *w_ = (want);                                                                                                       \
        CHARS3C_CHECK(CHARS3C_SAME(g_, w_), "%s %s variant %d is '%s', the game has '%s'", kNames[c], what, v, g_ ? g_ : "<none>",     \
                      w_ ? w_ : "<none>");                                                                                             \
    } while (0)

    for (int c = 0; c < NUM_CHARACTERS; c++) {
        p->charFlags.character = c;
        p->unk54 = 0;
        p->keyInput = 0;
        for (int v = 0; v < 4; v++) {
            p->moveState = saved.moveState & ~(MOVESTATE_80 | MOVESTATE_2);
            p->unkC = (u32)v << 3;
            CHARS3C_BIND(ModChar_SelectGroundAttack(p), kGround[c][v], "ground attack", v);
            p->unkC = (u32)v << 14;
            CHARS3C_BIND(ModChar_SelectAirAttack(p), kAir[c][v], "air attack", v);
            p->unkC = (u32)v << 7;
            CHARS3C_BIND(ModChar_SelectAirJump(p), kJump[c][v], "air jump", v);
            p->moveState |= MOVESTATE_80;
            CHARS3C_BIND(ModChar_SelectAirJump(p), kJumpWater[c][v], "underwater air jump", v);
        }
    }
    p->charFlags.character = TAILS;
    p->moveState = saved.moveState | MOVESTATE_80;
    p->unkC = 0x200000;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirJump(p), "tails.swim"), "tails underwater jump is not tails.swim");
    p->unkC = 0x400000;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirJump(p), "tails.swim_dash"), "tails underwater jump (alt) is not tails.swim_dash");
    /* directional attacks */
    p->moveState = saved.moveState & ~(MOVESTATE_80 | MOVESTATE_2);
    p->charFlags.character = SONIC;
    p->unkC = 0x10000;
    p->keyInput = DPAD_UP;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "sonic.trick_up"), "sonic attack+up is not sonic.trick_up");
    p->unkC = 0x20000;
    p->keyInput = DPAD_DOWN;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "sonic.bound_attack"), "sonic attack+down is not sonic.bound_attack");
    p->charFlags.character = CREAM;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "cream.trick_down"), "cream attack+down is not cream.trick_down");
    p->charFlags.character = KNUCKLES;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "knuckles.drill_claw"), "knuckles attack+down is not knuckles.drill_claw");
    p->charFlags.character = AMY;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "amy.hammer_dive"), "amy attack+down is not amy.hammer_dive");
    p->unkC = 0x20;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectGroundAttack(p), "amy.hammer_jump"), "amy ground attack+down is not amy.hammer_jump");
    /* the R-button tricks */
    {
        static const char *const kTrick[NUM_CHARACTERS][3] = {
            { "sonic.air_trick_up", "sonic.bound_attack", "sonic.trick_neutral" },
            { "cream.trick_up", "cream.trick_down", "cream.trick_forward" },
            { "tails.trick_up", "cream.trick_down", "tails.trick_forward" },
            { NULL, NULL, NULL },
            { "amy.air_trick_up", "amy.hammer_dive", "amy.trick_neutral" },
        };
        static const u16 kKeys[3] = { DPAD_UP, DPAD_DOWN, 0 };
        for (int c = 0; c < NUM_CHARACTERS; c++) {
            p->charFlags.character = c;
            for (int v = 0; v < 3; v++) {
                p->keyInput = kKeys[v];
                CHARS3C_BIND(ModChar_SelectAirTrick(p), kTrick[c][v], "trick", v);
            }
        }
    }
    /* the moves those names stand for must be the functions the game called */
    {
        extern void Player_8007368(Player *);
        extern void Player_Sonic_TrickUp(Player *);
        extern void sub_801A46C(Player *);
        extern void sub_801E7BC(Player *);
        static const struct {
            const char *id;
            void (*fn)(Player *);
        } kFns[] = {
            { "sonic.air_trick_up", Player_8007368 }, { "amy.air_trick_up", Player_8007368 }, { "sonic.trick_up", Player_Sonic_TrickUp },
            { "cream.trick_down", sub_801A46C },      { "amy.hammer_dive", sub_801E7BC },
        };
        for (size_t i = 0; i < ARRAY_COUNT(kFns); i++) {
            p->callback = NULL;
            p->moveState = saved.moveState;
            CHARS3C_CHECK(ModPlayerState_Enter(p, kFns[i].id) && p->callback == kFns[i].fn, "move '%s' enters the wrong state", kFns[i].id);
        }
    }
#undef CHARS3C_BIND
#undef CHARS3C_SAME
    *p = saved;
    return ok;
}

/* returns 1 when done, 0 on a timeout, -1 while running */
static int Char3CSpindashStep(Player *p, Char3CSpindash *sd, u16 *outKeys)
{
    const char *name = ModPlayerState_ActiveName(p);
    /* the entry state only sets the callback; the charge is valid once its update has run */
    bool32 charging = name != NULL && strcmp(name, "spin_dash_charge_update") == 0;

    if (name == NULL) {
        name = "";
    }
    sd->timer++;
    if (charging) {
        sd->lastVel = p->Spindash_Velocity;
    }
    switch (sd->stage) {
        case 0: /* hold down until the crouch has settled */
            if (sd->timer > 4) {
                *outKeys = DPAD_DOWN;
            }
            if (strcmp(name, "crouch_update") == 0 && sd->timer > 40) {
                sd->stage = 1;
                sd->timer = 0;
            } else if (sd->timer > 300) {
                return 0;
            }
            break;
        case 1: /* jump while crouching starts the charge */
            *outKeys = DPAD_DOWN | A_BUTTON;
            if (charging) {
                sd->firstVel = p->Spindash_Velocity;
                sd->stage = 2;
                sd->timer = 0;
            } else if (sd->timer > 60) {
                return 0;
            }
            break;
        case 2: /* let it decay for a few frames */
            *outKeys = DPAD_DOWN;
            if (sd->timer >= 6) {
                sd->stage = 3;
                sd->timer = 0;
            }
            break;
        case 3: /* one more tap */
            *outKeys = (sd->timer <= 3) ? (DPAD_DOWN | A_BUTTON) : DPAD_DOWN;
            if (charging && p->Spindash_Velocity > sd->tapVel) {
                sd->tapVel = p->Spindash_Velocity;
            }
            if (sd->timer >= 8) {
                sd->stage = 4;
                sd->timer = 0;
            }
            break;
        case 4: /* release down: the frame that sees it sets the speed and enters the roll */
            if (strcmp(name, "spin_roll") == 0) {
                sd->releaseSpeed = ABS(p->qSpeedGround);
                sd->stage = 5;
                sd->timer = 0;
            } else if (sd->timer > 30) {
                return 0;
            }
            break;
        case 5: /* first rolling frame: only roll friction has acted (flat ground) */
            sd->rollDelta = sd->releaseSpeed - ABS(p->qSpeedGround);
            return 1;
    }
    return -1;
}

/*
 * HEADLESS_TEST_AUDIOSFX=1 (check AUDIOSFX, AUDIO_PLAN.md R5'): replacement and the audio events,
 * in a stage. Run from the repository root through scripts/run_checks.sh (it makes the tones).
 *  - audio/sample_NNN: a generated tone is put in place of the sample of one voice clip; the
 *    clip then plays the tone, and the original again once the mod is gone.
 *  - The ring cue: real rings of Zone 1 Act 1 are collected (the player is put on one for a
 *    frame) with the fixture tests/mods/audio_sfx in each state: not replaced, replaced by a tone,
 *    cancelled by an "audio_play" handler, replaced under a condition (false, then true),
 *    restored and substituted by a handler, restored, replaced again, and after the mod was taken
 *    away. What sounded is read from the captured mixer output (Platform_SetAudioCapture), with
 *    the music bus muted so that only the ring's sound is in it.
 *  - In the stage: jump, spin dash, spring, enemy, item boxes (1-up, speed shoes), hurt and
 *    checkpoint each start their cue on the sequencer player the song table gives it, and the
 *    stage music plays on afterwards.
 * The fixture is told what to do through the event "audiosfx_step" and reports through storage.
 */
#define SFX_FIXTURE_DIR "zz_audiosfx_main"
#define SFX_FIXTURE_ID  "audiosfx.main"
#define SFX_VOICE_CUE   VOICE__SONIC__WHOA
#define SFX_TONE_PERIOD 16 /* samples per cycle of the tone that replaces the voice clip's sample */
#define SFX_EXPECT(cond, ...)                                                                                                              \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOSFX] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sSfxOk = FALSE;                                                                                                                \
        }                                                                                                                                  \
    } while (0)

extern void CreateEntity_Spring_Up(MapEntity *me, u16 regionX, u16 regionY, u8 id);
extern void Task_RingsMgrStage(void);
extern void Call__Player_8014550(Player *p);

static bool32 sSfxOk = TRUE;
static char sSfxSavedId[MOD_MAX_MODS][64];
static bool8 sSfxSavedEnabled[MOD_MAX_MODS];
static int sSfxSavedCount;
static float sSfxKeptBusVolume[5];
static bool8 sSfxKeptBusMuted[5];
static float sSfxRef[R4_RATE * 2 * 2]; /* the voice clip as the game has it */
static u32 sSfxRefCount;
static u8 sSfxRefReverb;
static float sSfxVoiceHz; /* the pitch the replaced sample must come out at */

static bool32 Sfx_Sounding(int player, const struct MP2KSongHeader *header)
{
    const struct MP2KPlayerState *info = gMPlayTable[player].info;
    return info->songHeader == header && (info->status & MUSICPLAYER_STATUS_PAUSE) == 0
           && ((info->status & MUSICPLAYER_STATUS_TRACK) != 0 || (info->tracks[0].status & MPT_FLG_START) != 0);
}

/* The share (0 .. 1) of the energy in the middle half of the captured sound that a sine of `hz`
 * accounts for, on the louder side. A pure tone of that pitch gives 1. */
static float Sfx_Fit(float hz)
{
    R4Tone t = R4_Measure();
    int from, to, channel;
    double s = 0.0, c = 0.0, e = 0.0;
    if (t.first < 0) {
        return 0.0f;
    }
    from = t.first + (t.last - t.first) / 4;
    to = t.last - (t.last - t.first) / 4;
    channel = (t.ampR > t.ampL) ? 1 : 0;
    for (int n = from; n < to; n++) {
        double x = (double)sR4Buf[n * 2 + channel];
        double phase = 2.0 * 3.14159265358979323846 * (double)hz * (double)n / (double)R4_RATE;
        s += x * sin(phase);
        c += x * cos(phase);
        e += x * x;
    }
    return (e > 0.0 && to > from) ? (float)(2.0 * (s * s + c * c) / (double)(to - from) / e) : 0.0f;
}

/* ---- which cue sounded on which sequencer player ---- */
static const u16 kSfxWatch[] = { SE_JUMP, SE_SPIN_ATTACK, SE_SPIN_RELEASE, SE_SPRING, SE_POOF, SE_ITEMBOX, SE_LOST_RINGS, SE_CHECKPOINT, MUS_1_UP };
static u8 sSfxSeenOn[ARRAY_COUNT(kSfxWatch)];

static void Sfx_Watch(void)
{
    for (u32 i = 0; i < ARRAY_COUNT(kSfxWatch); i++) {
        for (int player = 0; player < NUM_MUSIC_PLAYERS; player++) {
            if (Sfx_Sounding(player, gSongTable[kSfxWatch[i]].header)) {
                sSfxSeenOn[i] |= (u8)(1 << player);
            }
        }
    }
}

static void Sfx_ClearSeen(void) { memset(sSfxSeenOn, 0, sizeof(sSfxSeenOn)); }

static void Sfx_ExpectCue(u16 cue, const char *what)
{
    for (u32 i = 0; i < ARRAY_COUNT(kSfxWatch); i++) {
        if (kSfxWatch[i] == cue) {
            SFX_EXPECT(sSfxSeenOn[i] == (u8)(1 << gSongTable[cue].ms), "%s: '%s' should sound on player %s; players that had it: mask 0x%X", what,
                       ModAudio_CueName(cue), ModAudio_PlayerName(gSongTable[cue].ms), sSfxSeenOn[i]);
        }
    }
}

/* ---- the stage's rings ---- */
typedef struct {
    Sprite s;
    void *rings;
} SfxRingsManager; /* as RingsManager in rings_manager.c */

#define SFX_MAX_RINGS 4096
static s16 sSfxRingX[SFX_MAX_RINGS], sSfxRingY[SFX_MAX_RINGS];
static bool8 sSfxRingUsed[SFX_MAX_RINGS];
static int sSfxRingCount;

static void Sfx_FindRings(void)
{
    struct Task *t = gTaskPtrs[0];
    u32 *rings = NULL;
    u32 h, v;
    sSfxRingCount = 0;
    for (; TASK_IS_NOT_NULL(t); t = TASK_NEXT(t)) {
        if (t->main == Task_RingsMgrStage) {
            rings = (u32 *)((SfxRingsManager *)TASK_DATA(t))->rings;
        }
    }
    if (rings == NULL) {
        return;
    }
    h = (u16)rings[1];
    v = (u16)rings[2];
    for (u32 ry = 0; ry < v; ry++) {
        for (u32 rx = 0; rx < h; rx++) {
            u32 offset = rings[3 + ry * h + rx];
            const MapEntity_Ring *me;
            if (offset == 0) {
                continue;
            }
            for (me = (const MapEntity_Ring *)((const u8 *)&rings[1] + offset); me->x != (u8)MAP_ENTITY_STATE_ARRAY_END; me++) {
                if (me->x != (u8)MAP_ENTITY_STATE_INITIALIZED && sSfxRingCount < SFX_MAX_RINGS) {
                    sSfxRingX[sSfxRingCount] = (s16)TO_WORLD_POS(me->x, rx);
                    sSfxRingY[sSfxRingCount] = (s16)TO_WORLD_POS(me->y, ry);
                    sSfxRingUsed[sSfxRingCount++] = FALSE;
                }
            }
        }
    }
}

/* The nearest ring that has no other ring within 40 pixels (so that one ring is collected, not two). */
static int Sfx_PickRing(const Player *p)
{
    int best = -1;
    s32 bestDistance = 0;
    for (int i = 0; i < sSfxRingCount; i++) {
        bool32 alone = !sSfxRingUsed[i];
        s32 distance = abs(sSfxRingX[i] - I(p->qWorldX)) + abs(sSfxRingY[i] - I(p->qWorldY));
        for (int k = 0; alone && k < sSfxRingCount; k++) {
            if (k != i && abs(sSfxRingX[k] - sSfxRingX[i]) < 40 && abs(sSfxRingY[k] - sSfxRingY[i]) < 40) {
                alone = FALSE;
            }
        }
        if (alone && distance > 64 && (best < 0 || distance < bestDistance)) {
            best = i;
            bestDistance = distance;
        }
    }
    if (best >= 0) {
        sSfxRingUsed[best] = TRUE;
    }
    return best;
}

/* ---- one ring: collect it and say what came out of the mixer ---- */
enum { SFX_RING, SFX_TONE, SFX_SILENT };
typedef struct {
    int luaStep; /* what the fixture is told first; 0: nothing */
    int kind;
    float hz, seconds;
    const char *what;
} SfxTrial;

static const SfxTrial kSfxTrials[] = {
    { 0, SFX_RING, 0.0f, 0.0f, "nothing replaced" },
    { 1, SFX_TONE, 1320.0f, 0.4f, "sa3.audio.replace" },
    { 2, SFX_SILENT, 0.0f, 0.0f, "an audio_play handler returns false" },
    { 3, SFX_RING, 0.0f, 0.0f, "replace with a condition that says no" },
    { 4, SFX_TONE, 660.0f, 0.25f, "replace with a condition that says yes" },
    { 5, SFX_TONE, 440.0f, 0.5f, "restore, and an audio_play handler returns another cue" },
    { 6, SFX_RING, 0.0f, 0.0f, "restored, no handler in the way" },
    { 7, SFX_TONE, 1320.0f, 0.4f, "replace again" },
    { 0, SFX_RING, 0.0f, 0.0f, "a reload without the mod, which replaced the cue" },
};
#define SFX_TRIAL_FRAMES   120
#define SFX_CAPTURE_FRAMES 45
static const float kSfxTones[] = { 1320.0f, 660.0f, 440.0f };

/* tt: frames since the trial began. TRUE when it is over. */
static bool32 Sfx_TrialStep(int tt, const SfxTrial *trial, Player *p)
{
    static Player sSavedPlayer, sSavedPartner;
    static struct Camera sSavedCamera;
    static u16 sRingsBefore;
    static bool8 sAway, sRingSong, sVoices;
    Player *partner = &gPlayers[p->charFlags.partnerIndex];
    static int sRingPlayer;
    const struct MP2KSongHeader *ringSong = gSongTable[SE_RING_OLD_2].header;
    if (tt == 0) {
        int ring;
        if (trial->luaStep != 0) {
            ModLua_Fire("audiosfx_step", "i", trial->luaStep);
        }
        ring = Sfx_PickRing(p);
        SFX_EXPECT(ring >= 0, "%s: the stage has no ring left that stands alone (%d rings found)", trial->what, sSfxRingCount);
        sRingsBefore = gStageData.rings;
        sSavedPartner = *partner;
        sRingSong = sVoices = sAway = FALSE;
        sRingPlayer = -1;
        if (ring >= 0) {
            sSavedPlayer = *p;
            sSavedCamera = gCamera;
            p->qWorldX = Q(sSfxRingX[ring]);
            p->qWorldY = Q(sSfxRingY[ring] - 8);
            sAway = TRUE;
        }
        sR4Count = 0;
        Platform_SetAudioCapture(sR4Buf, ARRAY_COUNT(sR4Buf), &sR4Count);
        return FALSE;
    }
    /* The partner runs after a player who is suddenly far away and picks up rings on the way:
     * for the length of the trial they stay where they stood. */
    *partner = sSavedPartner;
    if (sAway && (gStageData.rings != sRingsBefore || tt >= 4)) {
        *p = sSavedPlayer;
        gCamera = sSavedCamera;
        sAway = FALSE;
    }
    if (tt <= SFX_CAPTURE_FRAMES) {
        for (int player = 0; player < NUM_MUSIC_PLAYERS; player++) {
            if (Sfx_Sounding(player, ringSong)) {
                sRingSong = TRUE;
                sRingPlayer = player;
            }
        }
        sVoices = sVoices || ModAudio_VoiceCount() > 0;
    }
    if (tt == SFX_CAPTURE_FRAMES) {
        R4Tone t;
        float loud, quiet, fit = 0.0f;
        bool32 odd = (gStageData.rings & 1) != 0; /* odd count: the game plays it on SE2, panned left */
        Platform_SetAudioCapture(NULL, 0, NULL);
        t = R4_Measure();
        loud = (t.ampL > t.ampR) ? t.ampL : t.ampR;
        quiet = (t.ampL > t.ampR) ? t.ampR : t.ampL;
        SFX_EXPECT(gStageData.rings == sRingsBefore + 1, "%s: collecting one ring took the count from %u to %u", trial->what, (unsigned)sRingsBefore,
                   (unsigned)gStageData.rings);
        for (u32 i = 0; i < ARRAY_COUNT(kSfxTones); i++) {
            float f = Sfx_Fit(kSfxTones[i]);
            if (trial->kind == SFX_TONE && kSfxTones[i] == trial->hz) {
                fit = f;
            } else {
                SFX_EXPECT(f < 0.5f, "%s: the output is a %.0f Hz tone (share %.3f), which should not play", trial->what, kSfxTones[i], f);
            }
        }
        switch (trial->kind) {
            case SFX_RING:
                SFX_EXPECT(t.first >= 0 && t.peak > 0.01f, "%s: the ring sound should play, the output is silent (peak %.5f)", trial->what, t.peak);
                SFX_EXPECT(sRingSong && sRingPlayer == (odd ? 2 : 1), "%s: the ring song should be on %s (seen: %d, player %d)", trial->what,
                           odd ? "se2" : "se1", (int)sRingSong, sRingPlayer);
                SFX_EXPECT(!sVoices, "%s: a mod sound played", trial->what);
                break;
            case SFX_TONE:
                SFX_EXPECT(t.first >= 0 && R4_Near(t.hz, trial->hz, 0.01f) && fit >= 0.98f, "%s: the output should be a %.0f Hz tone; pitch %.1f Hz, share %.3f",
                           trial->what, trial->hz, t.hz, fit);
                SFX_EXPECT(fabsf(t.seconds - trial->seconds) <= 0.02f, "%s: the tone lasts %.3f s, expected %.3f", trial->what, t.seconds, trial->seconds);
                SFX_EXPECT(R4_Near(loud, MOD_AUDIO_VOICE_GAIN * 0.5f, 0.05f) && quiet < 0.002f && (t.ampL > t.ampR) == odd,
                           "%s: level %.5f left / %.5f right; expected %.5f on the %s only (the ring's pan)", trial->what, t.ampL, t.ampR,
                           MOD_AUDIO_VOICE_GAIN * 0.5f, odd ? "left" : "right");
                SFX_EXPECT(!sRingSong, "%s: the ring song played on player %d as well", trial->what, sRingPlayer);
                break;
            case SFX_SILENT:
                SFX_EXPECT(t.first < 0, "%s: nothing should play; there is sound from sample %d, peak %.5f", trial->what, t.first, t.peak);
                SFX_EXPECT(!sRingSong && !sVoices, "%s: the ring song or a mod sound was started", trial->what);
                break;
        }
    }
    return tt >= SFX_TRIAL_FRAMES;
}

/* A jump, and on the way down something is put 30 pixels under the player. */
static void Sfx_JumpOnto(int t, Player *p, u16 *outKeys, bool8 *placed, void (*create)(MapEntity *, u16, u16, u8), MapEntity *me, u8 index,
                         struct Task **task)
{
    if (t == 0) {
        *placed = FALSE;
    }
    if (t < 4) {
        *outKeys |= A_BUTTON;
    } else if (!*placed && t < 60 && (p->moveState & MOVESTATE_IN_AIR) && p->qSpeedAirY > 0) {
        u16 rx, ry;
        s32 before = gNumTasks;
        *placed = TRUE;
        ApiPlaceEntity(me, p, 30, &rx, &ry);
        me->index = index;
        me->d.uData[4] = 1;
        create(me, rx, ry, 0);
        if (task != NULL) {
            *task = (gNumTasks > before) ? gTaskPtrs[before] : NULL;
        }
    }
}

static double Sfx_Stored(const JsonValue *root, const char *table, const char *key)
{
    const JsonValue *t = (root != NULL) ? Json_Get(root, table) : NULL;
    return (t != NULL && key != NULL) ? Json_GetNumber(t, key, 0.0) : 0.0;
}

static void Sfx_CheckStorage(const char *path)
{
    static const u16 kOnce[] = { SE_JUMP, SE_SPIN_ATTACK, SE_SPIN_RELEASE, SE_SPRING, SE_POOF, SE_LOST_RINGS, SE_CHECKPOINT, MUS_1_UP };
    JsonValue *root = Json_ParseFile(path);
    const JsonValue *fails = (root != NULL) ? Json_Get(root, "fails") : NULL;
    const JsonValue *sources = (root != NULL) ? Json_Get(root, "sources") : NULL;
    const JsonValue *at7 = (root != NULL) ? Json_Get(root, "at7") : NULL;
    const JsonValue *music = (root != NULL) ? Json_Get(root, "music") : NULL;
    const JsonValue *requested = (at7 != NULL) ? Json_Get(at7, "requested") : NULL;
    const char *oneUp = ModAudio_CueName(MUS_1_UP);
    bool32 toJingle = FALSE, fromJingle = FALSE;
    char key[128];
    SFX_EXPECT(root != NULL && Json_Get(root, "ran") != NULL, "the fixture did not report (no result in %s)", path);
    SFX_EXPECT(fails == NULL || fails->type != JSON_STRING || fails->strVal[0] == '\0', "in Lua: %s",
               (fails != NULL && fails->type == JSON_STRING) ? fails->strVal : "?");
    /* "audio_play" saw the game's own cues, from the m4aSongNum* calls of the engine */
    for (u32 i = 0; i < ARRAY_COUNT(kOnce); i++) {
        const char *name = ModAudio_CueName(kOnce[i]);
        const JsonValue *source = (sources != NULL) ? Json_Get(sources, name) : NULL;
        SFX_EXPECT(Sfx_Stored(root, "plays", name) >= 1.0 && source != NULL && source->type == JSON_STRING && strcmp(source->strVal, "game") == 0,
                   "audio_play was not reported for '%s' from the game (%d times)", name, (int)Sfx_Stored(root, "plays", name));
    }
    SFX_EXPECT(Sfx_Stored(root, "plays", ModAudio_CueName(SE_ITEMBOX)) == 2.0, "audio_play for the item box cue: %d times, two boxes were opened",
               (int)Sfx_Stored(root, "plays", ModAudio_CueName(SE_ITEMBOX)));
    /* the ring trials, counted when the fixture was told step 7. e.cue was the ring itself four
     * times (not replaced, condition false, about to be substituted, restored), the tone twice
     * (replaced; replaced and then cancelled) and the second tone once (condition true) */
    SFX_EXPECT(at7 != NULL && Json_GetNumber(at7, "ring", -1) == 4.0 && Json_GetNumber(at7, "tone", -1) == 2.0 && Json_GetNumber(at7, "tone2", -1) == 1.0
                   && Json_GetNumber(at7, "tone3", -1) == 0.0 && Json_GetNumber(at7, "when_calls", -1) == 2.0,
               "audio_play counts after the ring trials: ring %d (4), tone %d (2), tone2 %d (1), tone3 %d (0), condition asked %d times (2)",
               (int)Json_GetNumber(at7, "ring", -1), (int)Json_GetNumber(at7, "tone", -1), (int)Json_GetNumber(at7, "tone2", -1),
               (int)Json_GetNumber(at7, "tone3", -1), (int)Json_GetNumber(at7, "when_calls", -1));
    SFX_EXPECT(requested != NULL && requested->type == JSON_STRING && strcmp(requested->strVal, "audiosfx.tone2") == 0,
               "e.requested / e.cue of a replaced ring: '%s'", (requested != NULL && requested->type == JSON_STRING) ? requested->strVal : "?");
    /* audio_stop: a sound that ran out, one that was stopped, for mod cues and game cues */
    snprintf(key, sizeof(key), "%s:end", ModAudio_CueName(SE_RING_OLD_2));
    SFX_EXPECT(Sfx_Stored(root, "stopped", key) >= 1.0, "no audio_stop with reason \"end\" for the ring sound");
    SFX_EXPECT(Sfx_Stored(root, "stopped", "audiosfx.tone:end") >= 1.0, "no audio_stop with reason \"end\" for the tone");
    SFX_EXPECT(Sfx_Stored(root, "stopped", "audiosfx.loop:stop") >= 1.0, "no audio_stop with reason \"stop\" for the stopped mod sound");
    snprintf(key, sizeof(key), "%s:stop", ModAudio_CueName(SE_SELECT));
    SFX_EXPECT(Sfx_Stored(root, "stopped", key) >= 1.0, "no audio_stop with reason \"stop\" for a stopped game cue");
    /* the handler that tried to give rings ran once, raised, and only it was disabled */
    SFX_EXPECT(Json_GetNumber(root, "guard_calls", -1) == 1.0 && Json_GetNumber(root, "stop_total", 0) > 1.0,
               "an audio handler that writes game state: it ran %d times (1), the other audio_stop handler %d times (more than 1)",
               (int)Json_GetNumber(root, "guard_calls", -1), (int)Json_GetNumber(root, "stop_total", 0));
    /* music_change: to the 1-up jingle and back */
    for (size_t i = 0; music != NULL && music->type == JSON_ARRAY && i < music->count; i++) {
        const JsonValue *m = music->items[i];
        if (m != NULL && m->type == JSON_STRING && oneUp != NULL) {
            size_t n = strlen(m->strVal), k = strlen(oneUp);
            toJingle = toJingle || (n > k && strcmp(m->strVal + n - k, oneUp) == 0 && m->strVal[n - k - 1] == '>');
            fromJingle = fromJingle || (n > k && strncmp(m->strVal, oneUp, k) == 0 && m->strVal[k] == '>');
        }
    }
    SFX_EXPECT(toJingle && fromJingle, "music_change did not report the 1-up jingle taking over (%d) and giving way again (%d)", (int)toJingle,
               (int)fromJingle);
    Json_Free(root);
}

/* The voice clip from a quiet state, with the reverb setting the reference was taken at. */
static void Sfx_CaptureVoice(void)
{
    SOUND_INFO_PTR->reverb = sSfxRefReverb;
    R4_CaptureGameCue(SFX_VOICE_CUE, 90);
}

/* The fixture's files: the mod, its test sounds, and audio/<sample name>.wav (8-bit mono, a sine
 * of 16 samples per cycle) in place of the sample of the voice clip. */
static const struct WaveData *sSfxWave = NULL;
static const char *sSfxSampleName = NULL;
static const char *sSfxTonesDir = NULL;
static bool32 Sfx_InstallFiles(void)
{
    char modsDir[1024], path[1536];
    u32 samples;
    FILE *fp;
    if (sSfxWave == NULL || sSfxSampleName == NULL || sSfxTonesDir == NULL || !ModLoader_InstallFixtureMod("tests/mods/audio_sfx", SFX_FIXTURE_DIR)
        || !R4_CopyTones(sSfxTonesDir, SFX_FIXTURE_DIR)) {
        return FALSE;
    }
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s/assets", modsDir, SFX_FIXTURE_DIR);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/%s/assets/audio", modsDir, SFX_FIXTURE_DIR);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/%s/assets/audio/%s.wav", modsDir, SFX_FIXTURE_DIR, sSfxSampleName);
    samples = (sSfxWave->size > 3200) ? sSfxWave->size : 3200;
    fp = fopen(path, "wb");
    if (fp == NULL) {
        printf("[AUDIOSFX] FAIL: cannot write %s\n", path);
        return FALSE;
    } else {
        u32 rate = sSfxWave->freq / 1024;
        u8 header[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                          0,   0,   0,   0,   0, 0, 0, 0, 1,   0,   8,   0,   'd', 'a', 't', 'a', 0,  0, 0, 0 };
        u32 riff = 36 + samples;
        memcpy(header + 4, &riff, 4);
        memcpy(header + 24, &rate, 4);
        memcpy(header + 28, &rate, 4);
        memcpy(header + 40, &samples, 4);
        fwrite(header, 1, sizeof(header), fp);
        for (u32 n = 0; n < samples; n++) {
            fputc(128 + (int)lround(64.0 * sin(2.0 * 3.14159265358979323846 * (double)n / (double)SFX_TONE_PERIOD)), fp);
        }
        fclose(fp);
    }
    return TRUE;
}
static void Sfx_RemoveFiles(void) { ModLoader_RemoveFixtureMod(SFX_FIXTURE_DIR); }

static bool32 Sfx_Setup(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    struct SoundMixerState *mixer = SOUND_INFO_PTR;
    const struct WaveData *wave = NULL;
    const char *sampleName = NULL;
    char path[1536];
    u32 playRate = 0;
    int count = ModLoader_GetModCount(), found = 0;
    float refFit;
    R4Tone t;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    m4aMPlayAllStop();
    sSfxSavedCount = 0;
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sSfxSavedId[sSfxSavedCount], sizeof(sSfxSavedId[0]), "%s", m->id);
            sSfxSavedEnabled[sSfxSavedCount++] = m->enabled;
        }
    }
    memcpy(sSfxKeptBusVolume, gUserSettings.audioBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(sSfxKeptBusMuted, gUserSettings.audioBusMuted, sizeof(sSfxKeptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" SFX_FIXTURE_ID ".json");
    remove(path);

    /* which sample the voice clip plays, and at what rate the mixer reads it */
    R4_Quiet();
    m4aSongNumStart(SFX_VOICE_CUE);
    R4_Run(3, FALSE);
    for (int i = 0; i < mixer->numChans && wave == NULL; i++) {
        const struct MixerSource *chan = &mixer->chans[i];
        if ((chan->status & 0xC7) != 0 && chan->wav != NULL) {
            wave = chan->wav;
            playRate = chan->data.sound.freq;
        }
    }
    /* the sample's name among the game's sound files is the name of its override */
    sampleName = (wave != NULL) ? SoundStore_SampleName(SoundStore_SampleIndex(wave)) : NULL;
    SFX_EXPECT(wave == NULL || sampleName != NULL, "the sample of '%s' is not one of the game's sound files", ModAudio_CueName(SFX_VOICE_CUE));
    if (sampleName == NULL) {
        wave = NULL;
    }
    SFX_EXPECT(wave != NULL && playRate >= 2000, "'%s' plays no sample that could be found (rate %u)", ModAudio_CueName(SFX_VOICE_CUE), (unsigned)playRate);
    if (wave == NULL) {
        return FALSE;
    }
    sSfxVoiceHz = (float)playRate / (float)SFX_TONE_PERIOD;
    sSfxRefReverb = mixer->reverb;
    Sfx_CaptureVoice();
    t = R4_Measure();
    refFit = Sfx_Fit(sSfxVoiceHz);
    SFX_EXPECT(t.first >= 0 && t.peak > 0.01f && refFit < 0.5f, "the voice clip as the game has it: silent, or already a %.0f Hz tone (peak %.4f, share %.3f)",
               sSfxVoiceHz, t.peak, refFit);
    sSfxRefCount = sR4Count;
    memcpy(sSfxRef, sR4Buf, (size_t)sR4Count * sizeof(float));

    sSfxWave = wave;
    sSfxSampleName = sampleName;
    sSfxTonesDir = tonesDir;
    if (!Sfx_InstallFiles()) {
        printf("[AUDIOSFX] FAIL: could not install the fixture mod or its test sounds (run the check through scripts/run_checks.sh, from the repository root)\n");
        return FALSE;
    }
    found = Check_ApplyOnly(SFX_FIXTURE_ID) ? 1 : 0;
    SFX_EXPECT(found == 1 && ModAudio_FindCue("audiosfx.tone") != MOD_AUDIO_NO_CUE && ModAudio_FindCue("audiosfx.tone3") != MOD_AUDIO_NO_CUE,
               "the fixture mod did not load");

    /* with the mod: the clip is the tone */
    Sfx_CaptureVoice();
    t = R4_Measure();
    SFX_EXPECT(t.first >= 0 && R4_Near(t.hz, sSfxVoiceHz, 0.02f) && Sfx_Fit(sSfxVoiceHz) >= 0.9f,
               "audio/%s.wav in place of the voice clip's sample: pitch %.1f Hz, expected %.1f; share of that tone %.3f", sampleName, t.hz,
               sSfxVoiceHz, Sfx_Fit(sSfxVoiceHz));
    R4_Quiet();
    return sSfxOk;
}

static void Sfx_Restore(void)
{
    int count;
    char path[1024];
    ModLoader_RemoveFixtureMod(SFX_FIXTURE_DIR);
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sSfxSavedCount; k++) {
            if (strcmp(m->id, sSfxSavedId[k]) == 0) {
                ModLoader_SetModEnabled(i, sSfxSavedEnabled[k]);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" SFX_FIXTURE_ID ".json");
    remove(path);
    memcpy(gUserSettings.audioBusVolume, sSfxKeptBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(gUserSettings.audioBusMuted, sSfxKeptBusMuted, sizeof(sSfxKeptBusMuted));
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessAudioSfxStep(int frame, u16 *outKeys)
{
    enum { PH_WAIT, PH_TRIALS, PH_LUA, PH_STAGE, PH_UNLOAD, PH_LAST_TRIAL, PH_END };
    enum { ST_MUSIC, ST_JUMP, ST_DASH, ST_SPRING, ST_ENEMY, ST_ONE_UP, ST_MUSIC_BACK, ST_SPEED, ST_HURT, ST_CHECKPOINT, ST_DONE };
    static int sPhase = PH_WAIT, sT = 0, sTrial = 0, sStage = ST_MUSIC;
    static const struct MP2KSongHeader *sStageSong;
    static MapEntity sMe[6];
    static Player sSavedPlayer;
    static struct Camera sSavedCamera;
    static Char3CSpindash sDash;
    static struct Task *sSpring;
    static bool8 sPlaced;
    static u16 sRingsLast;
    static u8 sLivesBefore;
    static char sStorage[1024];
    Player *p = &gPlayers[gStageData.playerIndex];
    int t;

    if (frame < 30) {
        return -1;
    }
    if (frame == 30) {
        if (!Sfx_Setup()) {
            Sfx_Restore();
            return 0;
        }
        Platform_BuildPrefFilePath(sStorage, sizeof(sStorage), "mod_data/" SFX_FIXTURE_ID ".json");
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
        sRingsLast = gStageData.rings;
        return -1;
    }
    Sfx_Watch();
    /* no audio handler may change the game: the fixture has one that tries to add 50 rings */
    SFX_EXPECT((int)gStageData.rings - (int)sRingsLast < 50, "the ring count jumped from %u to %u in one frame", (unsigned)sRingsLast,
               (unsigned)gStageData.rings);
    sRingsLast = gStageData.rings;
    t = sT++;
    switch (sPhase) {
        case PH_WAIT: /* the stage starts; then the music bus is muted for the ring trials */
            if (frame == 350) {
                sStageSong = gMPlayInfo_BGM.songHeader;
                SFX_EXPECT(sStageSong != NULL && Sfx_Sounding(0, sStageSong), "no stage music is playing at frame 350");
                SFX_EXPECT(!(p->moveState & MOVESTATE_IN_AIR) && !(p->moveState & MOVESTATE_DEAD), "the player is not standing at frame 350");
                ModAudio_SetBusMuted(MOD_AUDIO_BUS_MUSIC, TRUE);
                Sfx_FindRings();
                SFX_EXPECT(sSfxRingCount > 20, "found %d rings in the stage", sSfxRingCount);
            }
            if (frame == 380) {
                sPhase = PH_TRIALS;
                sT = 0;
            }
            break;
        case PH_TRIALS:
            if (Sfx_TrialStep(t, &kSfxTrials[sTrial], p)) {
                sT = 0;
                if (++sTrial == (int)ARRAY_COUNT(kSfxTrials) - 1) {
                    sPhase = PH_LUA;
                }
            }
            break;
        case PH_LUA: /* the parts the fixture checks on its own; it needs time between them */
            if (t == 0) {
                ModLua_Fire("audiosfx_step", "i", 8);
            } else if (t == 90) {
                ModLua_Fire("audiosfx_step", "i", 9);
            } else if (t == 270) {
                ModLua_Fire("audiosfx_step", "i", 10);
            } else if (t == 300) {
                ModAudio_SetBusMuted(MOD_AUDIO_BUS_MUSIC, FALSE);
                sPhase = PH_STAGE;
                sT = 0;
            }
            break;
        case PH_STAGE:
            switch (sStage) {
                case ST_MUSIC:
                    if (t == 60) {
                        SFX_EXPECT(Sfx_Sounding(0, sStageSong), "the stage music is not playing after the ring trials");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_JUMP:
                    if (t == 0) {
                        Sfx_ClearSeen();
                    }
                    if (t < 4) {
                        *outKeys |= A_BUTTON;
                    }
                    if (t == 70) {
                        Sfx_ExpectCue(SE_JUMP, "jump");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_DASH: {
                    int r;
                    if (t == 0) {
                        Sfx_ClearSeen();
                        memset(&sDash, 0, sizeof(sDash));
                        sSavedPlayer = *p;
                        sSavedCamera = gCamera;
                    }
                    r = Char3CSpindashStep(p, &sDash, outKeys);
                    if (r >= 0) {
                        SFX_EXPECT(r == 1, "the player never finished a spin dash (stage %d)", sDash.stage);
                        Sfx_ExpectCue(SE_SPIN_ATTACK, "spin dash charge");
                        Sfx_ExpectCue(SE_SPIN_RELEASE, "spin dash release");
                        *p = sSavedPlayer; /* back to where the dash began, standing */
                        gCamera = sSavedCamera;
                        *outKeys = 0;
                        sStage++;
                        sT = 0;
                    }
                    break;
                }
                case ST_SPRING:
                    if (t == 30) {
                        Sfx_ClearSeen();
                        sSavedPlayer = *p;
                        sSavedCamera = gCamera;
                        sSpring = NULL;
                    }
                    if (t >= 30) {
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_Spring_Up, &sMe[0], 0, &sSpring);
                    }
                    if (t == 120) {
                        SFX_EXPECT(sPlaced, "the player never left the ground for the spring");
                        Sfx_ExpectCue(SE_SPRING, "spring");
                        if (sSpring != NULL) {
                            TaskDestroy(sSpring);
                        }
                        *p = sSavedPlayer;
                        gCamera = sSavedCamera;
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_ENEMY:
                    if (t == 30) {
                        Sfx_ClearSeen();
                    }
                    if (t >= 30) {
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_Spinner, &sMe[1], 0, NULL);
                    }
                    if (t == 130) {
                        SFX_EXPECT(sPlaced, "the player never left the ground for the enemy");
                        Sfx_ExpectCue(SE_POOF, "enemy defeated");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_ONE_UP:
                    if (t == 30) {
                        Sfx_ClearSeen();
                        sLivesBefore = gStageData.lives;
                    }
                    if (t >= 30) {
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[2], 0 /* 1-up */, NULL);
                    }
                    if (t == 130) {
                        SFX_EXPECT(sPlaced && gStageData.lives == sLivesBefore + 1, "the 1-up box was not opened (lives %u -> %u)", (unsigned)sLivesBefore,
                                   (unsigned)gStageData.lives);
                        Sfx_ExpectCue(SE_ITEMBOX, "item box (1-up)");
                        Sfx_ExpectCue(MUS_1_UP, "1-up jingle");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_MUSIC_BACK: /* the jingle ends and the music manager brings the stage music back */
                    if (Sfx_Sounding(0, sStageSong)) {
                        sStage++;
                        sT = 0;
                    } else if (t > 1200) {
                        SFX_EXPECT(FALSE, "the stage music did not come back within 20 s of the 1-up jingle");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_SPEED:
                    if (t == 30) {
                        Sfx_ClearSeen();
                    }
                    if (t >= 30) {
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[3], 4 /* speed shoes */, NULL);
                    }
                    if (t == 130) {
                        /* speed shoes have no cue of their own in this game: the box sound, and the music plays on faster */
                        SFX_EXPECT(sPlaced && p->timerSpeedup > 0, "the speed shoes box was not opened (timer %d)", (int)p->timerSpeedup);
                        Sfx_ExpectCue(SE_ITEMBOX, "item box (speed shoes)");
                        SFX_EXPECT(Sfx_Sounding(0, sStageSong), "the stage music is not playing with speed shoes on");
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_HURT:
                    if (t == 30) {
                        Sfx_ClearSeen();
                        SFX_EXPECT(gStageData.rings > 0, "no rings to lose");
                        Call__Player_8014550(p);
                    }
                    if (t == 60) {
                        Sfx_ExpectCue(SE_LOST_RINGS, "hurt with rings");
                    }
                    if (t == 240) {
                        sStage++;
                        sT = 0;
                    }
                    break;
                case ST_CHECKPOINT:
                    if (t == 0) {
                        u16 rx, ry;
                        Sfx_ClearSeen();
                        ApiPlaceEntity(&sMe[4], p, 0, &rx, &ry);
                        sMe[4].d.uData[4] = 1;
                        CreateEntity_Checkpoint(&sMe[4], rx, ry, 0);
                    }
                    if (t == 60) {
                        Sfx_ExpectCue(SE_CHECKPOINT, "checkpoint");
                        sStage++;
                        sT = 0;
                    }
                    break;
                default:
                    if (t == 60) {
                        SFX_EXPECT(Sfx_Sounding(0, sStageSong), "the stage music is not playing after the stage's sounds");
                        sPhase = PH_UNLOAD;
                        sT = 0;
                    }
                    break;
            }
            break;
        case PH_UNLOAD:
            if (t == 0) {
                ModLua_Fire("audiosfx_step", "i", 99);
            } else if (t == 1) {
                long growth = 0;
                Sfx_CheckStorage(sStorage);
                SFX_EXPECT(ModAudio_Resolve(SE_RING_OLD_2) == ModAudio_FindCue("audiosfx.tone") && ModAudio_ReplacementCount() == 1,
                           "before the reload the ring cue should be replaced by its tone (%d replacements)", ModAudio_ReplacementCount());
                /* the mod goes as a user's does: its folder out, then a reload with no stage and no sound running */
                Sfx_RemoveFiles();
                Check_ApplyOnly(NULL);
                SFX_EXPECT(ModAudio_ReplacementCount() == 0 && ModAudio_Resolve(SE_RING_OLD_2) == SE_RING_OLD_2, "a replacement outlived its mod (%d left)",
                           ModAudio_ReplacementCount());
                SFX_EXPECT(ModAudio_FindCue("audiosfx.tone") == MOD_AUDIO_NO_CUE && !ModLua_HasHooks("audio_play") && ModAudio_VoiceCount() == 0
                               && ModLua_FindMod(SFX_FIXTURE_ID) < 0 && ModAudio_CueCount() == ModAudio_RomCueCount(),
                           "cues, hooks or sounds of the mod outlived it");
                if (!Check_SecondCycleKeepsMemory("AUDIOSFX", SFX_FIXTURE_ID, Sfx_InstallFiles, Sfx_RemoveFiles, &growth)) {
                    sSfxOk = FALSE;
                }
                /* the stage again, without the mod, for the last ring */
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
            } else if (t == 330) {
                SFX_EXPECT(Sfx_Sounding(0, sStageSong), "the stage without the mod plays no stage music");
                ModAudio_SetBusMuted(MOD_AUDIO_BUS_MUSIC, TRUE);
            } else if (t == 360) {
                Sfx_FindRings();
                sPhase = PH_LAST_TRIAL;
                sT = 0;
            }
            break;
        case PH_LAST_TRIAL:
            if (Sfx_TrialStep(t, &kSfxTrials[ARRAY_COUNT(kSfxTrials) - 1], p)) {
                ModAudio_SetBusMuted(MOD_AUDIO_BUS_MUSIC, FALSE);
                sPhase = PH_END;
                sT = 0;
            }
            break;
        default:
            if (t == 30) {
                float worst = 0.0f;
                SFX_EXPECT(Sfx_Sounding(0, sStageSong), "the stage music is not playing at the end");
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                m4aMPlayAllStop();
                Sfx_Restore(); /* a full reload: the replaced sample is freed */
                SFX_EXPECT(ModAudio_CueCount() == ModAudio_RomCueCount() && ModAudio_ReplacementCount() == 0, "%d cues and %d replacements after the reload",
                           ModAudio_CueCount(), ModAudio_ReplacementCount());
                Sfx_CaptureVoice();
                for (u32 n = 0; n < sR4Count && n < sSfxRefCount; n++) {
                    float d = fabsf(sR4Buf[n] - sSfxRef[n]);
                    worst = (d > worst) ? d : worst;
                }
                SFX_EXPECT(sR4Count == sSfxRefCount && worst <= 1e-4f && Sfx_Fit(sSfxVoiceHz) < 0.5f,
                           "without the mod the voice clip is not what it was before (largest difference %.6f, share of the tone %.3f)", worst,
                           Sfx_Fit(sSfxVoiceHz));
                R4_Quiet();
                if (sSfxOk) {
                    printf("[AUDIOSFX] PASS (ring cue in a stage: replaced, cancelled, conditional, substituted, restored, reload without the mod; "
                           "audio_play / audio_stop / music_change / audio_loop; handlers cannot write game state; sample override; 9 stage cues on their players)\n");
                }
                return sSfxOk ? 1 : 0;
            }
            break;
    }
    return -1;
}


/*
 * HEADLESS_TEST_AUDIOSTREAM=1 (check AUDIOSTREAM, AUDIO_PLAN.md R6'): streamed music.
 * scripts/run_checks.sh makes the sounds (scripts/audio/gen_stream_test.py) and runs the game
 * with HEADLESS_AUDIO_TONES=build/audio_stream and SA3_SOUND_DIR=build/sound_stream (the game's
 * sound files with the 1-up jingle as a .wav). The fixture tests/mods/audio_stream is installed
 * as a .zip. Before the stage: a sequenced song through the music functions (position, tempo,
 * seek), the exact loop of a .wav (every output sample against the file) and of an .ogg (every
 * pass of the loop the same samples), 50 start / stop cycles (no decoder and no memory left),
 * the Sound Test's list, and a stream registered from the archive after the unpacked copies of
 * the sound files were deleted. Then Zone 1 Act 1 with its song replaced by the .ogg: start,
 * sa3.audio.music (volume, tempo, position, pause / resume, push / pop, stop / play with a
 * fade-in), the port's pause (the hold), the game's fade-out and restart, a 1-up box whose jingle
 * is the .wav of the sound files and one whose jingle is a sequenced song, speed shoes with a
 * song of each speed_up mode, death and restart, act clear, game over; then the archive is taken
 * out and the mods reloaded with no stage running: nothing of the mod is left, a second cycle does
 * not grow memory, and the stage plays its own song again.
 * What sounds is read from the captured mixer output, with the sfx and voice buses muted.
 * Act clear and death are started by calling the game's own routines for them (the goal's
 * Player_8005E80, Player_HitWithoutRings); pause is the port's sound hold, set as the main loop
 * sets it.
 */
#define STR_ZIP_NAME   "zz_audiostream.zip"
#define STR_FIXTURE_ID "audiostream.main"
#define STR_EXPECT(cond, ...)                                                                                                              \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOSTREAM] FAIL: ");                                                                                                \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sStrOk = FALSE;                                                                                                                \
        }                                                                                                                                  \
    } while (0)

#include "game/shared/stage/music_manager.h"

extern void Player_HitWithoutRings(Player *p);
extern void Player_8005E80(Player *p);

static bool32 sStrOk = TRUE;
static char sStrCacheDir[1024];
static const float kStrFull = 0.5f * MOD_AUDIO_VOICE_GAIN; /* the tones are sines of amplitude 0.5 */

static void Str_Begin(void)
{
    sR4Count = 0;
    Platform_SetAudioCapture(sR4Buf, ARRAY_COUNT(sR4Buf), &sR4Count);
}

static R4Tone Str_End(void)
{
    Platform_SetAudioCapture(NULL, 0, NULL);
    return R4_Measure();
}

/* The capture that was begun holds a tone of this pitch (and, when amp > 0, this level). */
static void Str_ExpectTone(const char *what, float hz, float amp)
{
    R4Tone t = Str_End();
    float loud = (t.ampL > t.ampR) ? t.ampL : t.ampR;
    float fit = Sfx_Fit(hz);
    STR_EXPECT(t.first >= 0 && R4_Near(t.hz, hz, 0.015f) && fit >= 0.8f, "%s: %.1f Hz (share of a %.0f Hz tone %.3f), expected %.0f Hz", what, t.hz, hz,
               fit, hz);
    if (amp > 0.0f) {
        STR_EXPECT(R4_Near(loud, amp, 0.15f), "%s: level %.5f, expected %.5f", what, loud, amp);
    }
}

static void Str_ExpectSilence(const char *what)
{
    R4Tone t = Str_End();
    STR_EXPECT(t.first < 0 || t.peak < 1e-4f, "%s: there is sound (from sample %d, peak %.5f)", what, t.first, t.peak);
}

/* The music is stopped for good (a stop of the player alone leaves a stream paused, with its decoder). */
static void Str_Quiet(void)
{
    ModAudio_MusicStop(0.0f);
    R4_Quiet();
}


/* The fixture's archive into the mods folder, and out of it. */
static bool32 Str_InstallArchive(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char modsDir[1024], src[1536], dst[1536];
    size_t size = 0;
    u8 *data;
    FILE *fp;
    bool32 ok;
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(src, sizeof(src), "%s/%s", (tonesDir != NULL) ? tonesDir : ".", STR_ZIP_NAME);
    snprintf(dst, sizeof(dst), "%s/%s", modsDir, STR_ZIP_NAME);
    data = ModUtil_ReadFile(src, &size);
    fp = (data != NULL) ? fopen(dst, "wb") : NULL;
    ok = (fp != NULL && fwrite(data, 1, size, fp) == size);
    if (fp != NULL) {
        fclose(fp);
    }
    free(data);
    return ok;
}

static void Str_RemoveArchive(void)
{
    char modsDir[1024], path[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, STR_ZIP_NAME);
    remove(path);
}

static void Str_Restore(void)
{
    char path[1536];
    int count;
    Str_RemoveArchive();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sSfxSavedCount; k++) {
            if (strcmp(m->id, sSfxSavedId[k]) == 0) {
                ModLoader_SetModEnabled(i, sSfxSavedEnabled[k]);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" STR_FIXTURE_ID ".json");
    remove(path);
    if (sStrCacheDir[0] != '\0' && strstr(sStrCacheDir, "mod_cache") != NULL) {
        /* everything the loader unpacked for the fixture, and the folder */
        DIR *d = opendir(sStrCacheDir);
        struct dirent *ent;
        while (d != NULL && (ent = readdir(d)) != NULL) {
            if (ent->d_name[0] != '.') {
                snprintf(path, sizeof(path), "%s/%s", sStrCacheDir, ent->d_name);
                remove(path);
            }
        }
        if (d != NULL) {
            closedir(d);
        }
        rmdir(sStrCacheDir);
    }
    memcpy(gUserSettings.audioBusVolume, sSfxKeptBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(gUserSettings.audioBusMuted, sSfxKeptBusMuted, sizeof(sSfxKeptBusMuted));
}

/* Everything that needs no stage. */
static bool32 Str_Setup(u16 stageSong)
{
    static const char *const kSounds[] = { "stage.ogg", "none.wav", "slow.wav", "fast.wav", "jingle.wav", "late.ogg", "loop.wav", "loop.ogg" };
    static const char *const kListed[] = { "audiostream.stage", "audiostream.none", "audiostream.slow",   "audiostream.fast",
                                           "audiostream.jingle", "audiostream.loopwav", "audiostream.loopogg", "audiostream.late" };
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char src[1536], dst[1536];
    int count = ModLoader_GetModCount(), found = 0;
    int stage, loopWav, loopOgg, late;
    bool32 isZip = FALSE;
    size_t size = 0;
    u8 *data;
    R4Tone t;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    m4aMPlayAllStop();
    sSfxSavedCount = 0;
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sSfxSavedId[sSfxSavedCount], sizeof(sSfxSavedId[0]), "%s", m->id);
            sSfxSavedEnabled[sSfxSavedCount++] = m->enabled;
        }
    }
    memcpy(sSfxKeptBusVolume, gUserSettings.audioBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(sSfxKeptBusMuted, gUserSettings.audioBusMuted, sizeof(sSfxKeptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    Platform_BuildPrefFilePath(dst, sizeof(dst), "mod_data/" STR_FIXTURE_ID ".json");
    remove(dst);

    /* the fixture, as an archive */
    if (!Str_InstallArchive()) {
        printf("[AUDIOSTREAM] FAIL: cannot install %s/%s (run the check through scripts/run_checks.sh, from the repository root)\n",
               (tonesDir != NULL) ? tonesDir : ".", STR_ZIP_NAME);
        return FALSE;
    }
    found = Check_ApplyOnly(STR_FIXTURE_ID) ? 1 : 0;
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL && strcmp(m->id, STR_FIXTURE_ID) == 0) {
            isZip = m->isZip;
            snprintf(sStrCacheDir, sizeof(sStrCacheDir), "%s", m->dirPath);
        }
    }
    stage = ModAudio_FindCue("audiostream.stage");
    loopWav = ModAudio_FindCue("audiostream.loopwav");
    loopOgg = ModAudio_FindCue("audiostream.loopogg");
    STR_EXPECT(found == 1 && isZip && stage != MOD_AUDIO_NO_CUE && loopWav != MOD_AUDIO_NO_CUE && loopOgg != MOD_AUDIO_NO_CUE,
               "the fixture mod did not load from its archive (found %d, archive %d)", found, (int)isZip);
    if (!sStrOk) {
        return FALSE;
    }
    STR_EXPECT(ModAudio_FindCue("file.mus.1_up") != MOD_AUDIO_NO_CUE || ModAudio_Resolve(MUS_1_UP) != MUS_1_UP,
               "the 1-up jingle is not a sound file of the game's (the check runs with SA3_SOUND_DIR=build/sound_stream)");

    /* the Sound Test's list: the mod's cues that can sound, in number order */
    STR_EXPECT(ModAudio_ModCueCount() == (int)ARRAY_COUNT(kListed), "the Sound Test would list %d mod cues, expected %d", ModAudio_ModCueCount(),
               (int)ARRAY_COUNT(kListed));
    for (u32 i = 0; i < ARRAY_COUNT(kListed); i++) {
        const char *name = ModAudio_CueName(ModAudio_ModCueAt((int)i));
        STR_EXPECT(name != NULL && strcmp(name, kListed[i]) == 0, "Sound Test entry %u of the mods is '%s', expected '%s'", (unsigned)i,
                   (name != NULL) ? name : "(none)", kListed[i]);
    }
    STR_EXPECT(ModAudio_ModCueAt((int)ARRAY_COUNT(kListed)) == MOD_AUDIO_NO_CUE, "the Sound Test's list does not end");

    /* a sequenced song through the music functions: position, tempo, seek */
    R4_Quiet();
    STR_EXPECT(ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE || ModAudio_MusicPaused(), "music is sounding after everything was stopped");
    STR_EXPECT(ModAudio_MusicPlay(stageSong, TRUE, 0.0f) && ModAudio_MusicCurrent() == stageSong && gMPlayInfo_BGM.tempoScale == 0x100,
               "MusicPlay of the stage's sequenced song (current %d, tempo scale 0x%X)", ModAudio_MusicCurrent(), gMPlayInfo_BGM.tempoScale);
    R4_Run(30, FALSE);
    STR_EXPECT(fabsf(ModAudio_MusicPosition() - 0.5f) < 0.04f, "sequenced song: position %.3f s after 30 frames", ModAudio_MusicPosition());
    ModAudio_SetMusicTempo(2.0f);
    STR_EXPECT(gMPlayInfo_BGM.tempoScale == 0x200 && ModAudio_MusicSpeed() == 2.0f, "music tempo 2 on a sequenced song: tempo scale 0x%X",
               gMPlayInfo_BGM.tempoScale);
    R4_Run(30, FALSE);
    STR_EXPECT(fabsf(ModAudio_MusicPosition() - 1.5f) < 0.06f, "sequenced song at tempo 2: position %.3f s, expected 1.5", ModAudio_MusicPosition());
    ModAudio_SetMusicTempo(1.0f);
    STR_EXPECT(gMPlayInfo_BGM.tempoScale == 0x100, "music tempo back to 1: tempo scale 0x%X", gMPlayInfo_BGM.tempoScale);
    STR_EXPECT(ModAudio_SetMusicPosition(10.0f) && fabsf(ModAudio_MusicPosition() - 10.0f) < 0.02f && Sfx_Sounding(0, gSongTable[stageSong].header)
                   && gMPlayInfo_BGM.tempoScale == 0x100,
               "seek of a sequenced song to 10 s: position %.3f", ModAudio_MusicPosition());
    R4_Capture(40);
    t = R4_Measure();
    STR_EXPECT(t.first >= 0 && t.peak > 0.004f, "the sequenced song is silent after the seek (peak %.5f)", t.peak);
    ModAudio_MusicStop(0.0f);
    R4_Run(3, FALSE);
    STR_EXPECT(ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE, "MusicStop left cue %d on the music player", ModAudio_MusicCurrent());

    /* exact loop, .wav: every output sample is the file's, and after frame 19199 comes frame 4800 */
    R4_Quiet();
    snprintf(src, sizeof(src), "%s/loop.wav", (tonesDir != NULL) ? tonesDir : ".");
    data = ModUtil_ReadFile(src, &size);
    STR_EXPECT(data != NULL && size == 44 + 24000 * 2, "cannot read %s", src);
    STR_EXPECT(ModAudio_MusicPlay(loopWav, TRUE, 0.0f) && ModAudio_MusicCurrent() == loopWav, "MusicPlay of the looping .wav stream");
    R4_Capture(90);
    STR_EXPECT(ModAudio_OpenStreamCount() == 1, "%d decoders open while one stream plays", ModAudio_OpenStreamCount());
    if (data != NULL && size == 44 + 24000 * 2) {
        int total = (int)(sR4Count / 2), bad = 0, firstBad = -1;
        for (int n = 0; n < total; n++) {
            int idx = (n < 19200) ? n : 4800 + (n - 19200) % 14400;
            float want = (float)(s16)(data[44 + idx * 2] | (data[45 + idx * 2] << 8)) / 32768.0f * MOD_AUDIO_VOICE_GAIN;
            if (fabsf(sR4Buf[n * 2] - want) > 1e-7f || fabsf(sR4Buf[n * 2 + 1] - want) > 1e-7f) {
                firstBad = (bad++ == 0) ? n : firstBad;
            }
        }
        STR_EXPECT(total >= 70000 && bad == 0, ".wav stream with loop 4800 .. 19200: %d of %d output samples are not the file's (first at %d)", bad, total,
                   firstBad);
        STR_EXPECT(ModAudio_ModSoundPlaying(loopWav) && fabsf(ModAudio_MusicPosition() - (float)(4800 + (total - 19200) % 14400) / 48000.0f) < 0.001f,
                   "position of the looping .wav stream: %.4f s", ModAudio_MusicPosition());
    }
    free(data);

    /* exact loop, .ogg: 0.1 s .. 0.4 s; each pass of the loop gives the same samples */
    Str_Quiet();
    STR_EXPECT(ModAudio_OpenStreamCount() == 0, "%d decoders open after a stop", ModAudio_OpenStreamCount());
    STR_EXPECT(ModAudio_MusicPlay(loopOgg, TRUE, 0.0f), "MusicPlay of the looping .ogg stream");
    R4_Capture(90);
    {
        int total = (int)(sR4Count / 2);
        float worst = 0.0f;
        for (int n = 4800; n < 19200 && total >= 62400; n++) {
            float d = fabsf(sR4Buf[n * 2] - sR4Buf[(n + 14400) * 2]);
            worst = (d > worst) ? d : worst;
        }
        STR_EXPECT(total >= 62400 && memcmp(&sR4Buf[19200 * 2], &sR4Buf[33600 * 2], 14400 * 2 * sizeof(float)) == 0
                       && memcmp(&sR4Buf[33600 * 2], &sR4Buf[48000 * 2], 14400 * 2 * sizeof(float)) == 0,
                   ".ogg stream with loop 0.1 s .. 0.4 s: two passes of the loop do not give the same samples");
        STR_EXPECT(worst <= 1e-4f && R4_Rms(19200, 33600, 0) > 0.02f, ".ogg stream: the loop's first pass and its second differ by up to %.6f (level %.5f)",
                   worst, R4_Rms(19200, 33600, 0));
    }

    /* 50 starts and stops: no decoder, no sound and no memory is left behind */
    Str_Quiet();
    {
        size_t before, after;
        int openWrong = 0;
        for (int i = 0; i < 52; i++) {
            if (i == 2) {
                before = Check_MemoryInUse(); /* after two cycles: whatever is made once is made */
            }
            ModAudio_MusicPlay(stage, TRUE, 0.0f);
            R4_Run(2, FALSE);
            openWrong += (ModAudio_OpenStreamCount() != 1);
            ModAudio_MusicStop(0.0f);
            R4_Run(2, FALSE);
            openWrong += (ModAudio_OpenStreamCount() != 0);
        }
        after = Check_MemoryInUse();
        STR_EXPECT(openWrong == 0 && ModAudio_VoiceCount() == 0, "50 start / stop cycles: the decoder count was wrong %d times; %d sounds left", openWrong,
                   ModAudio_VoiceCount());
        STR_EXPECT(after <= before + 256 * 1024, "50 start / stop cycles: %ld bytes more in use than before", (long)after - (long)before);
    }

    /* from the archive: the unpacked copies of the sound files go; the stream registered at start still plays */
    for (u32 i = 0; i < ARRAY_COUNT(kSounds); i++) {
        snprintf(dst, sizeof(dst), "%s/%s", sStrCacheDir, kSounds[i]);
        remove(dst);
    }
    snprintf(dst, sizeof(dst), "%s/late.ogg", sStrCacheDir);
    STR_EXPECT(strstr(sStrCacheDir, "mod_cache") != NULL && access(dst, F_OK) != 0, "the unpacked late.ogg is still there (%s)", dst);
    {
        /* a .zip mod's files are read from the archive itself, with no unpacked copy */
        size_t size = 0;
        u8 *bytes = ModLoader_ReadModFile(STR_FIXTURE_ID, "late.ogg", &size);
        STR_EXPECT(bytes != NULL && size > 0, "late.ogg cannot be read from the archive once its unpacked copy is gone");
        free(bytes);
    }
    ModLua_Fire("audiostream_step", "ii", 14, 0); /* register / unregister after start are refused */
    late = ModAudio_FindCue("audiostream.late");
    STR_EXPECT(late != MOD_AUDIO_NO_CUE && ModAudio_ModCueCount() == (int)ARRAY_COUNT(kListed), "the stream registered at start is not there");
    if (late != MOD_AUDIO_NO_CUE) {
        ModAudio_MusicPlay(late, TRUE, 0.0f);
        R4_Capture(30);
        t = R4_Measure();
        STR_EXPECT(t.first >= 0 && R4_Near(t.hz, 770.0f, 0.015f), "the stream from the archive: %.1f Hz, expected 770", t.hz);
        /* ... and so does the stage's song, whose unpacked copy is gone as well */
        ModAudio_MusicPlay(stage, TRUE, 0.0f);
        R4_Capture(30);
        t = R4_Measure();
        STR_EXPECT(t.first >= 0 && R4_Near(t.hz, 440.0f, 0.015f), "the stage's .ogg from the archive: %.1f Hz, expected 440", t.hz);
    }
    Str_Quiet();
    ModLua_Fire("audiostream_step", "ii", 15, (int)MUS_1_UP);
    ModLua_Fire("audiostream_step", "ii", 1, (int)stageSong); /* the stage's song is the .ogg from here on */
    STR_EXPECT(ModAudio_Resolve(stageSong) == stage, "the stage's song is not replaced by the stream");
    return sStrOk;
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessAudioStreamStep(int frame, u16 *outKeys)
{
    enum { PH_START, PH_API, PH_HOLD, PH_FADE, PH_ONE_UP, PH_ONE_UP_BACK, PH_ONE_UP_SEQ, PH_ONE_UP_SEQ_BACK, PH_SPEED, PH_DEATH, PH_CLEAR, PH_GAME_OVER, PH_END };
    static int sPhase = PH_START, sT = 0;
    static MapEntity sMe[4];
    static bool8 sPlaced, sSawJingle, sSawBoth, sSawInvincible, sMeasured, sSawDead, sSawOver;
    static int sJingleFrames, sJingleAt, sOverAt;
    static u8 sLivesBefore;
    static float sPos;
    static char sStorage[1024];
    static u16 sStageSong;
    static int sStage;
    Player *p = &gPlayers[gStageData.playerIndex];
    bool32 streaming;
    int t;

    if (frame < 30) {
        return -1;
    }
    if (frame == 30) {
        sStageSong = MUS_ROUTE_99__ACT_1; /* the song of Zone 1 Act 1; frame 350 checks that the stage agrees */
        if (!Str_Setup(sStageSong)) {
            Str_Restore();
            return 0;
        }
        sStage = ModAudio_FindCue("audiostream.stage");
        Platform_BuildPrefFilePath(sStorage, sizeof(sStorage), "mod_data/" STR_FIXTURE_ID ".json");
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_SFX, TRUE); /* only the music and the jingles are in the capture */
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, TRUE);
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
        return -1;
    }
    streaming = ModAudio_IsPlaying(sStageSong);
    sSawInvincible = sSawInvincible || m4aSongNumIsOn(&gMPlayInfo_BGM, MUS_INVINCIBILITY);
    t = sT++;
#define STR_NEXT()                                                                                                                         \
    do {                                                                                                                                   \
        sPhase++;                                                                                                                          \
        sT = 0;                                                                                                                            \
    } while (0)
    switch (sPhase) {
        case PH_START: /* the stage begins with the .ogg as its song */
            if (frame == 350) {
                STR_EXPECT(gMusicManagerState.song == sStageSong && ModAudio_MusicCurrent() == sStage && streaming
                               && m4aSongNumIsOn(&gMPlayInfo_BGM, sStageSong) && ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1,
                           "frame 350: the stage's song is not the stream (current %d, stream %d, playing %d, decoders %d, sounds %d)",
                           ModAudio_MusicCurrent(), sStage, (int)streaming, ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                STR_EXPECT(!(p->moveState & MOVESTATE_IN_AIR) && !(p->moveState & MOVESTATE_DEAD), "the player is not standing at frame 350");
                STR_EXPECT(ModAudio_MusicPosition() >= 1.0f && ModAudio_MusicPosition() < 3.0f, "5 s into a song that loops 1 s .. 3 s the position is %.3f",
                           ModAudio_MusicPosition());
                Str_Begin();
            } else if (frame == 380) {
                Str_ExpectTone("the stage's song inside its loop", 660.0f, kStrFull);
                sPhase = PH_API;
                sT = 0;
            }
            break;
        case PH_API: /* sa3.audio.music from the fixture; what it does is heard here */
            if (t == 0) {
                ModLua_Fire("audiostream_step", "ii", 2, 0); /* volume 0.5 */
            } else if (t == 10) {
                Str_Begin();
            } else if (t == 40) {
                Str_ExpectTone("music.volume = 0.5", 660.0f, kStrFull * 0.5f);
                ModLua_Fire("audiostream_step", "ii", 3, 0); /* volume 1, tempo 1.5 */
            } else if (t == 50) {
                Str_Begin();
            } else if (t == 80) {
                Str_ExpectTone("music.tempo = 1.5", 990.0f, kStrFull);
                ModLua_Fire("audiostream_step", "ii", 4, 0); /* tempo 1, position 2.0 */
            } else if (t == 90) {
                Str_Begin();
            } else if (t == 120) {
                Str_ExpectTone("music.tempo = 1 again", 660.0f, kStrFull);
                STR_EXPECT(fabsf(ModAudio_MusicPosition() - (2.0f + 40.0f / 60.0f)) < 0.05f, "40 frames after music.position = 2 the position is %.3f", ModAudio_MusicPosition());
                ModLua_Fire("audiostream_step", "ii", 5, 0); /* pause */
            } else if (t == 125) {
                Str_Begin();
            } else if (t == 185) {
                Str_ExpectSilence("music.pause()");
                STR_EXPECT(ModAudio_MusicPaused() && !streaming && ModAudio_OpenStreamCount() == 1, "a second after music.pause() the music is not paused");
                ModLua_Fire("audiostream_step", "ii", 6, 0); /* resume */
            } else if (t == 190) {
                Str_Begin();
            } else if (t == 220) {
                Str_ExpectTone("music.resume()", 660.0f, kStrFull);
                ModLua_Fire("audiostream_step", "ii", 7, 0); /* push the 0.6 s jingle */
            } else if (t == 222) {
                Str_Begin();
            } else if (t == 250) {
                Str_ExpectTone("music.push(jingle)", 880.0f, kStrFull);
                STR_EXPECT(ModAudio_MusicDepth() == 1 && !streaming, "the pushed jingle: depth %d, stage's song playing %d", ModAudio_MusicDepth(), (int)streaming);
            } else if (t > 250 && t < 290) {
                if (streaming && sJingleAt == 0) {
                    sJingleAt = t; /* the stage's song is back */
                }
            } else if (t == 290) {
                STR_EXPECT(sJingleAt >= 255 && sJingleAt <= 262, "the stage's song came back at frame %d after the push (the jingle is 36 frames long)",
                           sJingleAt - 220);
                ModLua_Fire("audiostream_step", "ii", 8, 290 - sJingleAt + 1); /* back where it was; push and pop */
                sJingleAt = 0;
            } else if (t == 300) {
                Str_Begin();
            } else if (t == 330) {
                Str_ExpectTone("after music.pop()", 660.0f, kStrFull);
                STR_EXPECT(ModAudio_MusicCurrent() == sStage && ModAudio_MusicDepth() == 0 && ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1,
                           "after push and pop: current %d, depth %d, %d decoders, %d sounds", ModAudio_MusicCurrent(), ModAudio_MusicDepth(),
                           ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                ModLua_Fire("audiostream_step", "ii", 9, 0); /* stop */
            } else if (t == 335) {
                Str_Begin();
            } else if (t == 395) {
                Str_ExpectSilence("music.stop()");
                STR_EXPECT(ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE && ModAudio_OpenStreamCount() == 0, "a second after music.stop(): cue %d, %d decoders",
                           ModAudio_MusicCurrent(), ModAudio_OpenStreamCount());
                ModLua_Fire("audiostream_step", "ii", 10, 0); /* play with a fade-in of 0.5 s */
            } else if (t == 397) {
                Str_Begin();
            } else if (t == 403) {
                R4Tone early = Str_End();
                sPos = (early.ampL > early.ampR) ? early.ampL : early.ampR;
                Str_Begin();
            } else if (t == 445) {
                R4Tone later = Str_End();
                float loud = (later.ampL > later.ampR) ? later.ampL : later.ampR;
                STR_EXPECT(later.first >= 0 && R4_Near(later.hz, 440.0f, 0.02f) && sPos < kStrFull * 0.5f && loud > sPos * 1.5f,
                           "music.play with fade_in: %.1f Hz, level %.5f in the first 0.1 s and %.5f after (full is %.5f)", later.hz, sPos, loud, kStrFull);
            } else if (t == 520) {
                STR_EXPECT(streaming && gMusicManagerState.song == sStageSong && gMusicManagerState.unk0 == 0, "after music.play the stage does not have its song");
                STR_NEXT();
            }
            break;
        case PH_HOLD: /* pause: the port holds the sound (m4aSoundSetFrozen), as its main loop does while paused */
            if (t == 0) {
                sPos = ModAudio_MusicPosition();
            }
            if (t < 60) {
                m4aSoundSetFrozen(TRUE);
            } else if (t == 60) {
                m4aSoundSetFrozen(FALSE);
            }
            if (t == 5) {
                Str_Begin();
            } else if (t == 59) {
                Str_ExpectSilence("paused");
                STR_EXPECT(fabsf(ModAudio_MusicPosition() - sPos) < 0.03f && ModAudio_OpenStreamCount() == 1, "paused for a second: the position went from %.3f to %.3f",
                           sPos, ModAudio_MusicPosition());
            } else if (t == 65) {
                Str_Begin();
            } else if (t == 95) {
                float want = sPos + 35.0f / 60.0f;
                want = (want >= 3.0f) ? want - 2.0f : want;
                Str_ExpectTone("after the pause", 660.0f, kStrFull);
                STR_EXPECT(fabsf(ModAudio_MusicPosition() - want) < 0.06f, "after the pause the position is %.3f, expected %.3f", ModAudio_MusicPosition(), want);
                STR_NEXT();
            }
            break;
        case PH_FADE: /* the game fades its music out (as before a boss), then starts the song again */
            if (t == 0) {
                gMusicManagerState.fadeoutSpeed = 0x140; /* 16 steps of 20 frames */
            } else if (t == 40) {
                Str_Begin();
            } else if (t == 70) {
                R4Tone a = Str_End();
                sPos = (a.ampL > a.ampR) ? a.ampL : a.ampR;
                STR_EXPECT(R4_Near(a.hz, 660.0f, 0.015f) && sPos < kStrFull * 0.95f && sPos > kStrFull * 0.6f, "1 s into the fade-out: %.1f Hz at level %.5f (full %.5f)",
                           a.hz, sPos, kStrFull);
            } else if (t == 180) {
                Str_Begin();
            } else if (t == 210) {
                R4Tone b = Str_End();
                float loud = (b.ampL > b.ampR) ? b.ampL : b.ampR;
                STR_EXPECT(R4_Near(b.hz, 660.0f, 0.015f) && loud < sPos * 0.75f && loud > kStrFull * 0.1f, "3.3 s into the fade-out: level %.5f, it was %.5f at 1 s", loud,
                           sPos);
            } else if (t == 340) {
                Str_Begin();
            } else if (t == 370) {
                Str_ExpectSilence("after the fade-out");
                STR_EXPECT(!streaming && gMusicManagerState.unk0 != 0 && ModAudio_MusicPaused(), "after the fade-out the stage's song still counts as playing");
                sub_80299D4(gMusicManagerState.song); /* what the game calls to start the stage's song again */
            } else if (t == 380) {
                Str_Begin();
            } else if (t == 410) {
                Str_ExpectTone("the song started again after the fade-out", 440.0f, kStrFull);
                STR_EXPECT(streaming && ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1, "after the restart: %d decoders, %d sounds", ModAudio_OpenStreamCount(),
                           ModAudio_VoiceCount());
                STR_NEXT();
            }
            break;
        case PH_ONE_UP: /* a 1-up box; the jingle is the .wav of the game's sound files (880 Hz, 1 s) */
        case PH_ONE_UP_SEQ: { /* again, with a sequenced song of the game as the jingle */
            bool32 seq = (sPhase == PH_ONE_UP_SEQ);
            bool32 jingle = seq ? Sfx_Sounding(0, gSongTable[MUS_STAGE_CLEAR].header) : ModAudio_IsPlaying(MUS_1_UP);
            if (t == 0) {
                sJingleFrames = sJingleAt = 0;
                sSawJingle = sSawBoth = sMeasured = FALSE;
                if (seq) {
                    ModLua_Fire("audiostream_step", "ii", 16, (int)MUS_STAGE_CLEAR);
                }
            }
            if (t == 30) {
                sLivesBefore = gStageData.lives;
            }
            if (t >= 30 && t < 130) {
                Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[seq ? 1 : 0], 0 /* 1-up */, NULL);
            }
            if (jingle) {
                if (!sSawJingle) {
                    sSawJingle = TRUE;
                    sJingleAt = t;
                    STR_EXPECT(m4aSongNumIsOn(&gMPlayInfo_BGM, MUS_1_UP), "the jingle plays, but \"is the 1-up song on the music player\" says no");
                }
                sJingleFrames++;
                sSawBoth = sSawBoth || streaming;
            }
            if (!seq && sSawJingle && t == sJingleAt + 3) {
                Str_Begin();
            } else if (!seq && sSawJingle && t == sJingleAt + 33) {
                Str_ExpectTone("the 1-up jingle from the game's sound files", 880.0f, kStrFull);
                sMeasured = TRUE;
            }
            if (t == 175) {
                STR_EXPECT(sPlaced && gStageData.lives == sLivesBefore + 1, "the 1-up box was not opened (lives %u -> %u)", (unsigned)sLivesBefore,
                           (unsigned)gStageData.lives);
                STR_EXPECT(sSawJingle && !sSawBoth, "1-up: the jingle played %d, together with the stage's song %d", (int)sSawJingle, (int)sSawBoth);
                STR_NEXT();
            }
            break;
        }
        case PH_ONE_UP_BACK: /* the jingle ends and the music manager brings the stage's song back */
        case PH_ONE_UP_SEQ_BACK: {
            bool32 seq = (sPhase == PH_ONE_UP_SEQ_BACK);
            bool32 jingle = seq ? Sfx_Sounding(0, gSongTable[MUS_STAGE_CLEAR].header) : ModAudio_IsPlaying(MUS_1_UP);
            sJingleFrames += jingle ? 1 : 0;
            sSawBoth = sSawBoth || (jingle && streaming);
            if (streaming && sOverAt == 0) {
                sOverAt = t; /* it is back; looked at a few frames on, when it has sounded */
            }
            if ((sOverAt != 0 && t == sOverAt + 5) || t > 1500) {
                sOverAt = 0;
                STR_EXPECT(streaming && !sSawBoth, "the stage's song did not come back within 25 s of the 1-up jingle");
                STR_EXPECT(ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() <= 2 && ModAudio_MusicPosition() < 0.2f && gStageData.lives > sLivesBefore,
                           "back from the jingle: %d decoders, %d sounds, position %.3f", ModAudio_OpenStreamCount(), ModAudio_VoiceCount(),
                           ModAudio_MusicPosition());
                if (!seq) {
                    STR_EXPECT(sMeasured && sJingleFrames >= 56 && sJingleFrames <= 66, "the 1 s jingle from the sound files played for %d frames", sJingleFrames);
                } else {
                    STR_EXPECT(sJingleFrames > 60, "the sequenced jingle played for %d frames", sJingleFrames);
                    ModLua_Fire("audiostream_step", "ii", 17, 0);
                }
                STR_EXPECT(!sSawInvincible, "the invincibility song was on the music player at some point");
                STR_NEXT();
            }
            break;
        }
        case PH_SPEED: /* speed shoes with a song of each speed_up mode */
            if (t >= 90 && t < 190) {
                Sfx_JumpOnto(t - 90, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[2], 4 /* speed shoes */, NULL);
            }
            if (t >= 190 && t < 560) {
                p->timerSpeedup = 600; /* they stay on until the check takes them off */
            }
            if (t == 190) {
                STR_EXPECT(sPlaced && p->timerSpeedup > 0, "the speed shoes box was not opened");
            } else if (t == 260) { /* by now the song is inside its loop, whatever it was doing */
                STR_EXPECT(ModAudio_MusicSpeed() == 2.0f && gMPlayInfo_BGM.tempoScale == 0x200, "speed shoes: music speed %.2f, tempo scale 0x%X", ModAudio_MusicSpeed(),
                           gMPlayInfo_BGM.tempoScale);
                Str_Begin();
            } else if (t == 290) {
                Str_ExpectTone("speed shoes, speed_up = \"tempo\"", 1320.0f, kStrFull);
                ModLua_Fire("audiostream_step", "ii", 11, 0); /* the song is the one with speed_up = "none" */
            } else if (t == 320) {
                Str_Begin();
            } else if (t == 350) {
                Str_ExpectTone("speed shoes, speed_up = \"none\"", 550.0f, kStrFull);
                STR_EXPECT(ModAudio_MusicSpeed() == 2.0f, "the game's tempo is %.2f with speed shoes on", ModAudio_MusicSpeed());
                ModLua_Fire("audiostream_step", "ii", 12, 0); /* the song is the one with speed_up = { cue } */
            } else if (t == 380) {
                Str_Begin();
            } else if (t == 410) {
                Str_ExpectTone("speed shoes, speed_up = { cue }", 990.0f, kStrFull);
                STR_EXPECT(ModAudio_MusicCurrent() == ModAudio_FindCue("audiostream.slow") && ModAudio_MusicPosition() >= 0.0f && ModAudio_MusicPosition() < 2.0f
                               && ModAudio_OpenStreamCount() == 1,
                           "speed_up = { cue }: current %d, position %.3f, %d decoders", ModAudio_MusicCurrent(), ModAudio_MusicPosition(), ModAudio_OpenStreamCount());
            } else if (t == 560) {
                sPos = ModAudio_MusicPosition();
                p->timerSpeedup = 1; /* the shoes run out */
            } else if (t == 580) {
                Str_Begin();
            } else if (t == 610) {
                float want = fmodf(sPos + 50.0f / 60.0f, 2.0f);
                float diff = fabsf(ModAudio_MusicPosition() - want);
                Str_ExpectTone("speed shoes off, speed_up = { cue }", 330.0f, kStrFull);
                STR_EXPECT((diff < 0.1f || diff > 1.9f) && ModAudio_MusicSpeed() == 1.0f, "back on its own file at %.3f s, expected about %.3f", ModAudio_MusicPosition(), want);
                ModLua_Fire("audiostream_step", "ii", 13, 0); /* the stage's own song again */
            } else if (t == 700) {
                Str_Begin();
            } else if (t == 730) {
                Str_ExpectTone("the stage's song after the speed shoes", 660.0f, kStrFull);
                STR_NEXT();
            }
            break;
        case PH_DEATH: /* death without rings; the stage starts again, and its song with it */
            if (t == 0) {
                sLivesBefore = gStageData.lives;
                sSawDead = FALSE;
                gStageData.rings = 0;
                p->framesInvulnerable = 0;
                Player_HitWithoutRings(p);
            }
            sSawDead = sSawDead || (p->moveState & MOVESTATE_DEAD) != 0;
            if (t > 30 && gStageData.lives == sLivesBefore - 1 && !(p->moveState & MOVESTATE_DEAD) && streaming && ModAudio_MusicPosition() < 0.5f && sJingleAt == 0) {
                sJingleAt = t; /* the restart */
            }
            if (sJingleAt != 0 && t == sJingleAt + 120) {
                STR_EXPECT(sSawDead && streaming && ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1 && gMusicManagerState.song == sStageSong,
                           "after death and restart: playing %d, %d decoders, %d sounds", (int)streaming, ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                STR_EXPECT(fabsf(ModAudio_MusicPosition() - 2.0f) < 0.6f, "2 s after the restart the song is at %.3f s", ModAudio_MusicPosition());
                Str_Begin();
            } else if (sJingleAt != 0 && t == sJingleAt + 150) {
                Str_ExpectTone("the stage's song after death and restart", 660.0f, 0.0f);
                sJingleAt = 0;
                STR_NEXT();
            } else if (sJingleAt == 0 && t > 1800) {
                STR_EXPECT(FALSE, "the stage did not start again within 30 s of the death (lives %u -> %u, dead seen %d)", (unsigned)sLivesBefore,
                           (unsigned)gStageData.lives, (int)sSawDead);
                STR_NEXT();
            }
            break;
        case PH_CLEAR: /* act clear: the stage's song stops for good, the clear jingle plays */
            if (t == 200) {
                STR_EXPECT(streaming, "the stage's song is not playing before the act is cleared");
                sSawJingle = sSawBoth = FALSE;
                Player_8005E80(p);
            }
            if (t > 200 && t <= 500) {
                sSawJingle = sSawJingle || Sfx_Sounding(gSongTable[MUS_STAGE_CLEAR].ms, gSongTable[MUS_STAGE_CLEAR].header)
                             || Sfx_Sounding(gSongTable[MUS_STAGE_CLEAR_GOLD].ms, gSongTable[MUS_STAGE_CLEAR_GOLD].header);
                sSawBoth = sSawBoth || streaming;
            }
            if (t == 500) {
                STR_EXPECT(sSawJingle && !sSawBoth, "act clear: the clear jingle played %d; the stage's song played on or came back %d", (int)sSawJingle, (int)sSawBoth);
                STR_NEXT();
            }
            break;
        case PH_GAME_OVER: /* the stage once more; the last life is lost */
            if (t == 0) {
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
                sSawOver = FALSE;
                sOverAt = 0;
            } else if (t == 330) {
                STR_EXPECT(streaming && ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1, "the stage entered again: playing %d, %d decoders, %d sounds",
                           (int)streaming, ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                gStageData.lives = 0;
                gStageData.rings = 0;
                p->framesInvulnerable = 0;
                Player_HitWithoutRings(p);
            } else if (t > 330) {
                if (!sSawOver && Sfx_Sounding(gSongTable[MUS_GAME_OVER].ms, gSongTable[MUS_GAME_OVER].header)) {
                    sSawOver = TRUE;
                    sOverAt = t;
                    sSawBoth = FALSE;
                }
                sSawBoth = sSawBoth || (sSawOver && streaming);
                if ((sSawOver && t == sOverAt + 150) || t > 2400) {
                    STR_EXPECT(sSawOver && !sSawBoth, "game over: the game over song played %d; the stage's song played with it or came back %d", (int)sSawOver,
                               (int)sSawBoth);
                    STR_NEXT();
                }
            }
            break;
        default:
            if (t == 0) {
                ModLua_Fire("audiostream_step", "ii", 99, 0);
            } else if (t == 1) {
                JsonValue *root = Json_ParseFile(sStorage);
                const char *fails = (root != NULL) ? Json_GetString(root, "fails", NULL) : NULL;
                STR_EXPECT(fails != NULL && fails[0] == '\0', "the fixture reports: %s", (fails != NULL) ? fails : "(nothing stored)");
                STR_EXPECT(Sfx_Stored(root, "loops", "audiostream.stage") >= 3.0, "audio_loop was reported %.0f times for the stage's song",
                           Sfx_Stored(root, "loops", "audiostream.stage"));
                STR_EXPECT(Sfx_Stored(root, "stopped", "audiostream.jingle:end") >= 1.0, "audio_stop with reason \"end\" was not reported for the pushed jingle");
                STR_EXPECT(Sfx_Stored(root, "stopped", "audiostream.stage:stop") >= 1.0, "audio_stop with reason \"stop\" was not reported for the stage's song");
                Json_Free(root);
                /* the mod goes as a user's does: its archive out, then a reload with no stage and no sound
                 * running. Nothing of it may be left, and what it set on the music neither. */
                ModAudio_SetMusicVolume(0.5f);
                Str_RemoveArchive();
                Check_ApplyOnly(NULL);
                STR_EXPECT(ModAudio_FindCue("audiostream.stage") == MOD_AUDIO_NO_CUE && ModAudio_Resolve(sStageSong) == sStageSong
                               && (ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE || ModAudio_MusicCurrent() < ModAudio_RomCueCount())
                               && ModAudio_ModCueCount() == 0 && ModLua_FindMod(STR_FIXTURE_ID) < 0,
                           "the mod's cues or its replacement outlived a reload without it (music player has cue %d)", ModAudio_MusicCurrent());
                STR_EXPECT(ModAudio_OpenStreamCount() == 0 && ModAudio_VoiceCount() == 0, "after a reload without the mod: %d decoders, %d sounds left",
                           ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                STR_EXPECT(ModAudio_MusicTempo() == 1.0f && ModAudio_MusicVolume() == 1.0f, "after a reload without the mod: music tempo %.2f, volume %.2f",
                           ModAudio_MusicTempo(), ModAudio_MusicVolume());
                {
                    long growth = 0;
                    if (!Check_SecondCycleKeepsMemory("AUDIOSTREAM", STR_FIXTURE_ID, Str_InstallArchive, Str_RemoveArchive, &growth)) {
                        sStrOk = FALSE;
                    }
                }
                /* the stage a last time, without the mod: it plays its own song */
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
            } else if (t == 420) {
                STR_EXPECT(Sfx_Sounding(0, gSongTable[sStageSong].header) && gMusicManagerState.song == sStageSong && ModAudio_MusicCurrent() == sStageSong,
                           "after a reload without the mod the stage is not playing its own song (music player has cue %d)", ModAudio_MusicCurrent());
                STR_EXPECT(ModAudio_OpenStreamCount() == 0 && ModAudio_VoiceCount() == 0, "the stage without the mod: %d decoders, %d sounds",
                           ModAudio_OpenStreamCount(), ModAudio_VoiceCount());
                Check_StopGame();
                Str_Restore();
                R4_Run(3, FALSE);
                STR_EXPECT(ModAudio_MusicTempo() == 1.0f && ModAudio_MusicVolume() == 1.0f && ModAudio_ModCueCount() >= 0 && ModAudio_OpenStreamCount() == 0,
                           "after the reload: music tempo %.2f, volume %.2f", ModAudio_MusicTempo(), ModAudio_MusicVolume());
                R4_Quiet();
                if (sStrOk) {
                    printf("[AUDIOSTREAM] PASS (stream cues from a .zip: exact loop of .wav and .ogg, 50 start / stop cycles, sequenced seek and tempo, "
                           "Sound Test list; in a stage: start, music API, pause, fade, 1-up from a sound file and from a sequenced song, "
                           "speed shoes in three modes, death and restart, act clear, game over; nothing left after a reload without the mod)\n");
                }
                return sStrOk ? 1 : 0;
            }
            break;
    }
#undef STR_NEXT
    return -1;
}

/*
 * HEADLESS_TEST_AUDIOSEQ=1 (check AUDIOSEQ, AUDIO_PLAN.md R7'): sequence cues. scripts/run_checks.sh
 * makes the songs and the test sound (scripts/audio/gen_seq_test.py) and runs the game with
 * HEADLESS_AUDIO_TONES=build/audio_seq. The fixture tests/mods/audio_seq is installed as a .zip.
 * Before the stage: a mod song that is the content of the game's 1-up jingle, as a song file and
 * as a Lua table, plays the same output samples as the jingle itself; an instrument made from a
 * mod .wav (440 Hz) at keys 57, 69, 81 and 93 sounds at 220, 440, 880 and 1760 Hz; a broken song
 * file is refused with the documented error, its cue stays silent and the Sound Test leaves it
 * out; sa3.audio.player on se1 (play, pitch, pan, pause, resume, tempo, stop, fade-out); songs
 * registered from the archive after the unpacked copies were deleted. Then Zone 1 Act 1 with its
 * song replaced by a mod song (a beat of the .wav every 0.4 s): start, the game's fade-out and
 * restart, speed shoes (the game's own tempo control: a beat every 0.2 s, same pitch), a 1-up box
 * (the jingle interrupts, the song comes back), death and restart, act clear, game over, and
 * sa3.audio.restore (the stage has its own song again). What sounds is read from the captured
 * mixer output, with the sfx and voice buses muted in the stage.
 */
#define SEQ_ZIP_NAME   "zz_audioseq.zip"
#define SEQ_FIXTURE_ID "audioseq.main"
#define SEQ_EXPECT(cond, ...)                                                                                                              \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOSEQ] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sSeqOk = FALSE;                                                                                                                \
        }                                                                                                                                  \
    } while (0)

static bool32 sSeqOk = TRUE;
static char sSeqCacheDir[1024];
static float sSeqRef[R4_RATE * 2 * R4_MAX_SECS];
static const char *const kSeqUnpacked[] = { "mod.json", "main.lua", "tone.wav", "tone.json", "beat.json", "broken.json", "game_song.json", "game_song.lua" };

typedef struct {
    int onsets;
    float period; /* seconds from one note to the next, on average */
    float hz; /* pitch inside the notes */
} SeqBeat;

/* The notes in the capture: where each starts (after at least 50 ms of silence), and the pitch
 * of the first one (zero crossings from 10 ms to 150 ms into it). */
static SeqBeat Seq_Beats(void)
{
    SeqBeat b = { 0, 0.0f, 0.0f };
    int total = (int)(sR4Count / 2), block = R4_RATE / 1000, quiet = 50, first = -1, last = -1, crossings = 0;
    double firstCross = 0.0, lastCross = 0.0;
    for (int n = 0; n + block <= total; n += block) {
        if (R4_Rms(n, n + block, 0) + R4_Rms(n, n + block, 1) > 0.003f) {
            if (quiet >= 50 && n > 0) { /* a note already sounding when the capture began is not an onset */
                first = (b.onsets == 0) ? n : first;
                last = n;
                b.onsets++;
            }
            quiet = 0;
        } else {
            quiet++;
        }
    }
    if (b.onsets >= 2) {
        b.period = (float)(last - first) / (float)(b.onsets - 1) / (float)R4_RATE;
    }
    for (int k = first + 10 * block + 1; first >= 0 && k < first + 150 * block && k < total; k++) {
        float a = sR4Buf[(k - 1) * 2] + sR4Buf[(k - 1) * 2 + 1], c = sR4Buf[k * 2] + sR4Buf[k * 2 + 1];
        if (a < 0.0f && c >= 0.0f) {
            double at = (double)(k - 1) + (double)(-a) / (double)(c - a);
            firstCross = (crossings++ == 0) ? at : firstCross;
            lastCross = at;
        }
    }
    if (crossings >= 2) {
        b.hz = (float)((double)(crossings - 1) * (double)R4_RATE / (lastCross - firstCross));
    }
    return b;
}

/* The beat (the stage's song) is what the capture that was begun holds: a note every `period` s at 440 Hz. */
static void Seq_ExpectBeat(const char *what, float period)
{
    SeqBeat b;
    Platform_SetAudioCapture(NULL, 0, NULL);
    b = Seq_Beats();
    SEQ_EXPECT(b.onsets >= 3 && fabsf(b.period - period) <= 0.01f && R4_Near(b.hz, 440.0f, 0.01f),
               "%s: %d notes, one every %.4f s at %.1f Hz; expected one every %.2f s at 440 Hz", what, b.onsets, b.period, b.hz, period);
}

static bool32 Seq_Playing(int cue)
{
    ModAudioPlayerState st;
    return ModAudio_GetPlayer(0, &st) && st.cue == cue && st.playing;
}

static void Seq_Restore(void)
{
    char modsDir[1024], path[1536];
    int count;
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, SEQ_ZIP_NAME);
    remove(path);
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sSfxSavedCount; k++) {
            if (strcmp(m->id, sSfxSavedId[k]) == 0) {
                ModLoader_SetModEnabled(i, sSfxSavedEnabled[k]);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" SEQ_FIXTURE_ID ".json");
    remove(path);
    if (sSeqCacheDir[0] != '\0' && strstr(sSeqCacheDir, "mod_cache") != NULL) {
        /* what the loader unpacked for the fixture, and the folder */
        for (u32 i = 0; i < ARRAY_COUNT(kSeqUnpacked); i++) {
            snprintf(path, sizeof(path), "%s/%s", sSeqCacheDir, kSeqUnpacked[i]);
            remove(path);
        }
        rmdir(sSeqCacheDir);
    }
    memcpy(gUserSettings.audioBusVolume, sSfxKeptBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(gUserSettings.audioBusMuted, sSfxKeptBusMuted, sizeof(sSfxKeptBusMuted));
}

/* A cue started as the game starts a song (m4aSongNumStart), captured for `frames`. */
static R4Tone Seq_Capture(int cue, int frames)
{
    R4_CaptureGameCue((u16)cue, frames);
    return R4_Measure();
}

/* Everything that needs no stage. */
static bool32 Seq_Setup(u16 stageSong)
{
    static const char *const kListed[] = { "audioseq.game", "audioseq.game_table", "audioseq.tone",  "audioseq.key57", "audioseq.key69",
                                           "audioseq.key81", "audioseq.key93",    "audioseq.beat", "audioseq.tone_se3",
                                           "audioseq.late",  "audioseq.late_table" };
    static const int kKeys[4] = { 57, 69, 81, 93 };
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char modsDir[1024], src[1536], dst[1536];
    int count = ModLoader_GetModCount(), found = 0;
    int game, gameTable, tone, beat, broken;
    bool32 isZip = FALSE;
    ModAudioCueInfo info;
    size_t size = 0;
    u32 refCount;
    u8 *data;
    FILE *fp;
    R4Tone t;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    m4aMPlayAllStop();
    sSfxSavedCount = 0;
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sSfxSavedId[sSfxSavedCount], sizeof(sSfxSavedId[0]), "%s", m->id);
            sSfxSavedEnabled[sSfxSavedCount++] = m->enabled;
        }
    }
    memcpy(sSfxKeptBusVolume, gUserSettings.audioBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(sSfxKeptBusMuted, gUserSettings.audioBusMuted, sizeof(sSfxKeptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    Platform_BuildPrefFilePath(dst, sizeof(dst), "mod_data/" SEQ_FIXTURE_ID ".json");
    remove(dst);

    /* the game's own 1-up jingle, before any mod is there: the reference */
    R4_CaptureGameCue(MUS_1_UP, 220);
    refCount = sR4Count;
    memcpy(sSeqRef, sR4Buf, sizeof(float) * refCount);
    t = R4_Measure();
    SEQ_EXPECT(t.first >= 0 && t.peak > 0.01f, "the game's 1-up jingle is silent (peak %.5f)", t.peak);

    /* the fixture, as an archive */
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(src, sizeof(src), "%s/%s", (tonesDir != NULL) ? tonesDir : ".", SEQ_ZIP_NAME);
    snprintf(dst, sizeof(dst), "%s/%s", modsDir, SEQ_ZIP_NAME);
    data = ModUtil_ReadFile(src, &size);
    fp = (data != NULL) ? fopen(dst, "wb") : NULL;
    if (fp == NULL || fwrite(data, 1, size, fp) != size) {
        printf("[AUDIOSEQ] FAIL: cannot install %s (run the check through scripts/run_checks.sh, from the repository root)\n", src);
        free(data);
        if (fp != NULL) {
            fclose(fp);
        }
        return FALSE;
    }
    fclose(fp);
    free(data);
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 isFixture = (strcmp(m->id, SEQ_FIXTURE_ID) == 0);
            ModLoader_SetModEnabled(i, isFixture);
            found += isFixture ? 1 : 0;
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL && strcmp(m->id, SEQ_FIXTURE_ID) == 0) {
            isZip = m->isZip;
            snprintf(sSeqCacheDir, sizeof(sSeqCacheDir), "%s", m->dirPath);
        }
    }
    game = ModAudio_FindCue("audioseq.game");
    gameTable = ModAudio_FindCue("audioseq.game_table");
    tone = ModAudio_FindCue("audioseq.tone");
    beat = ModAudio_FindCue("audioseq.beat");
    broken = ModAudio_FindCue("audioseq.broken");
    SEQ_EXPECT(found == 1 && isZip && game != MOD_AUDIO_NO_CUE && gameTable != MOD_AUDIO_NO_CUE && tone != MOD_AUDIO_NO_CUE && beat != MOD_AUDIO_NO_CUE
                   && broken != MOD_AUDIO_NO_CUE,
               "the fixture mod did not load from its archive (found %d, archive %d)", found, (int)isZip);
    if (!sSeqOk) {
        return FALSE;
    }
    SEQ_EXPECT(ModAudio_GetCueInfo(game, &info) && info.kind == MOD_AUDIO_KIND_SEQUENCE && info.player == 0 && info.error == NULL,
               "audioseq.game is not a sequence cue on the music player");

    /* the Sound Test's list: the mod's cues that can sound, in number order (not the broken ones) */
    SEQ_EXPECT(ModAudio_ModCueCount() == (int)ARRAY_COUNT(kListed), "the Sound Test would list %d mod cues, expected %d", ModAudio_ModCueCount(),
               (int)ARRAY_COUNT(kListed));
    for (u32 i = 0; i < ARRAY_COUNT(kListed); i++) {
        const char *name = ModAudio_CueName(ModAudio_ModCueAt((int)i));
        SEQ_EXPECT(name != NULL && strcmp(name, kListed[i]) == 0, "Sound Test entry %u of the mods is '%s', expected '%s'", (unsigned)i,
                   (name != NULL) ? name : "(none)", kListed[i]);
    }

    /* a mod song on the game's instruments: the 1-up jingle's content, from a file and from a table, is the jingle */
    for (int k = 0; k < 2; k++) {
        int cue = (k == 0) ? game : gameTable;
        int differ = 0, firstDiffer = -1;
        R4_CaptureGameCue((u16)cue, 220);
        for (u32 n = 0; n < refCount && n < sR4Count; n++) {
            if (sR4Buf[n] != sSeqRef[n]) {
                firstDiffer = (differ++ == 0) ? (int)n / 2 : firstDiffer;
            }
        }
        SEQ_EXPECT(sR4Count == refCount && differ == 0, "%s: %d of %u output samples differ from the game's 1-up jingle (first at frame %d)",
                   (k == 0) ? "the song file" : "the song table", differ, (unsigned)refCount, firstDiffer);
    }

    /* an instrument from the mod's .wav (440 Hz on key 69) over three octaves */
    t = Seq_Capture(tone, 60);
    SEQ_EXPECT(R4_Near(t.hz, 440.0f, 0.005f) && Sfx_Fit(440.0f) >= 0.95f, "audioseq.tone: %.2f Hz (share of a 440 Hz tone %.3f)", t.hz, Sfx_Fit(440.0f));
    for (int k = 0; k < 4; k++) {
        char name[32];
        float want = 440.0f * powf(2.0f, (float)(kKeys[k] - 69) / 12.0f);
        snprintf(name, sizeof(name), "audioseq.key%d", kKeys[k]);
        t = Seq_Capture(ModAudio_FindCue(name), 60);
        SEQ_EXPECT(t.first >= 0 && t.first < 1000 && R4_Near(t.hz, want, 0.005f) && Sfx_Fit(want) >= 0.95f,
                   "key %d on the mod's instrument: %.2f Hz (share of a %.0f Hz tone %.3f, starts at %d), expected %.0f Hz", kKeys[k], t.hz, want,
                   Sfx_Fit(want), t.first, want);
    }

    /* a broken song file: refused with the documented error, the cue stays silent */
    SEQ_EXPECT(ModAudio_GetCueInfo(broken, &info) && info.kind == MOD_AUDIO_KIND_SEQUENCE && info.error != NULL
                   && strcmp(info.error, "broken.json, data[5] \"N7 300\": is not a command of the sequencer (see sound_store.h)") == 0,
               "the broken song's error is \"%s\"", (info.error != NULL) ? info.error : "(none)");
    t = Seq_Capture(broken, 30);
    SEQ_EXPECT(t.first < 0 && !ModAudio_IsPlaying(broken), "the broken song sounds (peak %.5f)", t.peak);
    {
        ModAudioPlayOpts opts;
        ModAudio_DefaultPlayOpts(&opts);
        SEQ_EXPECT(ModAudio_Play(broken, &opts) == 0, "ModAudio_Play of the broken song gave a handle");
        R4_Capture(10);
        SEQ_EXPECT(R4_Measure().first < 0, "ModAudio_Play of the broken song: there is sound");
    }

    /* sa3.audio.player on se1, with the beat (a note every 0.4 s) */
    R4_Quiet();
    ModLua_Fire("audioseq_step", "ii", 5, 0); /* play the beat on se1, pitch +12, volume 0.5, pan left */
    R4_Capture(70);
    {
        SeqBeat b = Seq_Beats();
        t = R4_Measure();
        SEQ_EXPECT(R4_Near(b.hz, 880.0f, 0.01f) && fabsf(b.period - 0.4f) <= 0.01f && t.ampL > 0.001f && t.ampR < t.ampL * 0.4f, /* the player's pan reaches 191 : 64, as the game's own */
                   "player(se1) with pitch 12 and pan -1: %.2f Hz, a note every %.4f s, level %.5f / %.5f", b.hz, b.period, t.ampL, t.ampR);
    }
    ModLua_Fire("audioseq_step", "ii", 6, 0); /* paused */
    R4_Run(3, FALSE);
    R4_Capture(30);
    t = R4_Measure();
    SEQ_EXPECT(t.first < 0 || t.peak < 1e-4f, "player(se1) paused: there is sound (peak %.5f)", t.peak);
    ModLua_Fire("audioseq_step", "ii", 7, 0); /* resumed, tempo 2 */
    SEQ_EXPECT(gMPlayInfo_SE1.tempoScale == 0x200, "player(se1).tempo = 2: tempo scale 0x%X", gMPlayInfo_SE1.tempoScale);
    R4_Capture(70);
    {
        SeqBeat b = Seq_Beats();
        SEQ_EXPECT(R4_Near(b.hz, 880.0f, 0.01f) && fabsf(b.period - 0.2f) <= 0.01f, "player(se1) resumed at tempo 2: %.2f Hz, a note every %.4f s", b.hz,
                   b.period);
    }
    ModLua_Fire("audioseq_step", "ii", 8, 0); /* stopped; played again and faded out over 0.5 s */
    R4_Run(40, FALSE);
    R4_Capture(20);
    t = R4_Measure();
    SEQ_EXPECT(t.first < 0 || t.peak < 1e-4f, "player(se1) after fade_out(0.5): there is sound (peak %.5f)", t.peak);
    ModLua_Fire("audioseq_step", "ii", 9, (int)SE_JUMP);
    R4_Quiet();

    /* from the archive: the unpacked copies go; the songs registered at start still play */
    for (u32 i = 2; i < ARRAY_COUNT(kSeqUnpacked); i++) {
        snprintf(dst, sizeof(dst), "%s/%s", sSeqCacheDir, kSeqUnpacked[i]);
        remove(dst);
    }
    snprintf(dst, sizeof(dst), "%s/tone.wav", sSeqCacheDir);
    SEQ_EXPECT(strstr(sSeqCacheDir, "mod_cache") != NULL && access(dst, F_OK) != 0, "the unpacked tone.wav is still there (%s)", dst);
    {
        /* a .zip mod's files are read from the archive itself, with no unpacked copy */
        static const char *const kArchived[] = { "tone.json", "tone.wav" };
        for (u32 i = 0; i < ARRAY_COUNT(kArchived); i++) {
            size_t size = 0;
            u8 *bytes = ModLoader_ReadModFile(SEQ_FIXTURE_ID, kArchived[i], &size);
            SEQ_EXPECT(bytes != NULL && size > 0, "%s cannot be read from the archive once its unpacked copy is gone", kArchived[i]);
            free(bytes);
        }
    }
    ModLua_Fire("audioseq_step", "ii", 4, 0); /* register / unregister after start are refused */
    SEQ_EXPECT(ModAudio_ModCueCount() == (int)ARRAY_COUNT(kListed), "the songs registered at start are not there");
    t = Seq_Capture(ModAudio_FindCue("audioseq.late"), 30);
    SEQ_EXPECT(R4_Near(t.hz, 440.0f, 0.005f), "the song file from the archive: %.2f Hz, expected 440", t.hz);
    t = Seq_Capture(ModAudio_FindCue("audioseq.late_table"), 30);
    SEQ_EXPECT(R4_Near(t.hz, 880.0f, 0.005f), "the song table with a .wav from the archive: %.2f Hz, expected 880", t.hz);
    R4_Quiet();

    ModLua_Fire("audioseq_step", "ii", 1, (int)stageSong); /* the stage's song is the beat from here on */
    SEQ_EXPECT(ModAudio_Resolve(stageSong) == beat, "the stage's song is not replaced by the beat");
    return sSeqOk;
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessAudioSeqStep(int frame, u16 *outKeys)
{
    enum { PH_START, PH_FADE, PH_SPEED, PH_ONE_UP, PH_ONE_UP_BACK, PH_DEATH, PH_CLEAR, PH_GAME_OVER, PH_END };
    static int sPhase = PH_START, sT = 0;
    static MapEntity sMe[2];
    static bool8 sPlaced, sSawJingle, sSawBoth, sSawDead, sSawOver;
    static int sAt;
    static u8 sLivesBefore;
    static float sPos;
    static char sStorage[1024];
    static u16 sStageSong;
    static int sBeat;
    Player *p = &gPlayers[gStageData.playerIndex];
    bool32 beating;
    int t;

    if (frame < 30) {
        return -1;
    }
    if (frame == 30) {
        sStageSong = MUS_ROUTE_99__ACT_1; /* the song of Zone 1 Act 1; frame 350 checks that the stage agrees */
        if (!Seq_Setup(sStageSong)) {
            Seq_Restore();
            return 0;
        }
        sBeat = ModAudio_FindCue("audioseq.beat");
        Platform_BuildPrefFilePath(sStorage, sizeof(sStorage), "mod_data/" SEQ_FIXTURE_ID ".json");
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_SFX, TRUE); /* only the music and the jingles are in the capture */
        ModAudio_SetBusMuted(MOD_AUDIO_BUS_VOICE, TRUE);
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
        return -1;
    }
    beating = Seq_Playing(sBeat);
    t = sT++;
#define SEQ_NEXT()                                                                                                                         \
    do {                                                                                                                                   \
        sPhase++;                                                                                                                          \
        sT = 0;                                                                                                                            \
    } while (0)
    switch (sPhase) {
        case PH_START: /* the stage begins with the mod's song as its song */
            if (frame == 350) {
                SEQ_EXPECT(gMusicManagerState.song == sStageSong && ModAudio_MusicCurrent() == sBeat && beating && m4aSongNumIsOn(&gMPlayInfo_BGM, sStageSong)
                               && gMPlayInfo_BGM.tempoScale == 0x100,
                           "frame 350: the stage's song is not the mod's song (current %d, beat %d, playing %d, tempo scale 0x%X)", ModAudio_MusicCurrent(),
                           sBeat, (int)beating, gMPlayInfo_BGM.tempoScale);
                SEQ_EXPECT(!(p->moveState & MOVESTATE_IN_AIR) && !(p->moveState & MOVESTATE_DEAD), "the player is not standing at frame 350");
                ModLua_Fire("audioseq_step", "ii", 2, 0);
                Str_Begin();
            } else if (frame == 470) {
                Seq_ExpectBeat("the stage's song", 0.4f);
                sPhase = PH_FADE;
                sT = 0;
            }
            break;
        case PH_FADE: /* the game fades its music out (as before a boss), then starts the song again */
            if (t == 0) {
                gMusicManagerState.fadeoutSpeed = 0x140; /* 16 steps of 20 frames */
            } else if (t == 340) {
                Str_Begin();
            } else if (t == 370) {
                Str_ExpectSilence("after the fade-out");
                SEQ_EXPECT(!beating && gMusicManagerState.unk0 != 0, "after the fade-out the stage's song still plays");
                sub_80299D4(gMusicManagerState.song); /* what the game calls to start the stage's song again */
            } else if (t == 380) {
                SEQ_EXPECT(beating && ModAudio_MusicCurrent() == sBeat && ModAudio_MusicPosition() < 0.3f, "the song started again after the fade-out: playing %d, at %.3f s",
                           (int)beating, ModAudio_MusicPosition());
                Str_Begin();
            } else if (t == 500) {
                Seq_ExpectBeat("the song started again after the fade-out", 0.4f);
                SEQ_NEXT();
            }
            break;
        case PH_SPEED: /* speed shoes: the game raises the player's tempo, the song follows natively */
            if (t >= 30 && t < 130) {
                Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[0], 4 /* speed shoes */, NULL);
            }
            if (t >= 130 && t < 400) {
                p->timerSpeedup = 600; /* they stay on until the check takes them off */
            }
            if (t == 130) {
                SEQ_EXPECT(sPlaced && p->timerSpeedup > 0, "the speed shoes box was not opened");
            } else if (t == 200) {
                SEQ_EXPECT(beating && gMPlayInfo_BGM.tempoScale == 0x200 && ModAudio_MusicSpeed() == 2.0f, "speed shoes: playing %d, tempo scale 0x%X, music speed %.2f",
                           (int)beating, gMPlayInfo_BGM.tempoScale, ModAudio_MusicSpeed());
                ModLua_Fire("audioseq_step", "ii", 3, 0);
                sPos = ModAudio_MusicPosition();
                Str_Begin();
            } else if (t == 320) {
                Seq_ExpectBeat("with speed shoes", 0.2f);
                SEQ_EXPECT(fabsf(ModAudio_MusicPosition() - sPos - 4.0f) < 0.05f, "2 s with speed shoes took the song from %.3f s to %.3f s (4 s on expected)", sPos,
                           ModAudio_MusicPosition());
            } else if (t == 400) {
                p->timerSpeedup = 1; /* the shoes run out */
            } else if (t == 420) {
                SEQ_EXPECT(beating && gMPlayInfo_BGM.tempoScale == 0x100 && ModAudio_MusicSpeed() == 1.0f, "speed shoes off: playing %d, tempo scale 0x%X",
                           (int)beating, gMPlayInfo_BGM.tempoScale);
                Str_Begin();
            } else if (t == 540) {
                Seq_ExpectBeat("after the speed shoes", 0.4f);
                SEQ_NEXT();
            }
            break;
        case PH_ONE_UP: { /* a 1-up box: the game's jingle interrupts the mod's song */
            bool32 jingle = Sfx_Sounding(0, gSongTable[MUS_1_UP].header);
            if (t == 0) {
                sSawJingle = sSawBoth = FALSE;
                sLivesBefore = gStageData.lives;
            }
            if (t < 100) {
                Sfx_JumpOnto(t, p, outKeys, &sPlaced, CreateEntity_ItemBox, &sMe[1], 0 /* 1-up */, NULL);
            }
            sSawJingle = sSawJingle || jingle;
            sSawBoth = sSawBoth || (jingle && beating);
            if (t == 150) {
                SEQ_EXPECT(sPlaced && gStageData.lives == sLivesBefore + 1, "the 1-up box was not opened (lives %u -> %u)", (unsigned)sLivesBefore,
                           (unsigned)gStageData.lives);
                SEQ_EXPECT(sSawJingle && !sSawBoth, "1-up: the jingle played %d, together with the mod's song %d", (int)sSawJingle, (int)sSawBoth);
                sAt = 0;
                SEQ_NEXT();
            }
            break;
        }
        case PH_ONE_UP_BACK: /* the jingle ends and the music manager brings the mod's song back */
            sSawBoth = sSawBoth || (Sfx_Sounding(0, gSongTable[MUS_1_UP].header) && beating);
            if (beating && sAt == 0) {
                sAt = t;
            }
            if (sAt != 0 && t == sAt + 60) {
                Str_Begin(); /* the music manager brings it back with a fade-in */
            }
            if ((sAt != 0 && t == sAt + 180) || t > 1500) {
                SEQ_EXPECT(sAt != 0 && !sSawBoth && ModAudio_MusicCurrent() == sBeat, "the mod's song did not come back within 25 s of the 1-up jingle");
                Seq_ExpectBeat("the mod's song back after the 1-up jingle", 0.4f);
                sAt = 0;
                SEQ_NEXT();
            }
            break;
        case PH_DEATH: /* death without rings; the stage starts again, and its song with it */
            if (t == 0) {
                sLivesBefore = gStageData.lives;
                sSawDead = FALSE;
                gStageData.rings = 0;
                p->framesInvulnerable = 0;
                Player_HitWithoutRings(p);
            }
            sSawDead = sSawDead || (p->moveState & MOVESTATE_DEAD) != 0;
            if (t > 30 && gStageData.lives == sLivesBefore - 1 && !(p->moveState & MOVESTATE_DEAD) && beating && ModAudio_MusicPosition() < 0.5f && sAt == 0) {
                sAt = t; /* the restart */
                Str_Begin();
            }
            if (sAt != 0 && t == sAt + 120) {
                SEQ_EXPECT(sSawDead && gMusicManagerState.song == sStageSong && ModAudio_MusicCurrent() == sBeat, "after death and restart the stage's song is cue %d",
                           ModAudio_MusicCurrent());
                Seq_ExpectBeat("the mod's song after death and restart", 0.4f);
                sAt = 0;
                SEQ_NEXT();
            } else if (sAt == 0 && t > 1800) {
                SEQ_EXPECT(FALSE, "the stage did not start again within 30 s of the death (lives %u -> %u, dead seen %d)", (unsigned)sLivesBefore,
                           (unsigned)gStageData.lives, (int)sSawDead);
                SEQ_NEXT();
            }
            break;
        case PH_CLEAR: /* act clear: the mod's song stops for good, the clear jingle plays */
            if (t == 200) {
                SEQ_EXPECT(beating, "the mod's song is not playing before the act is cleared");
                sSawJingle = sSawBoth = FALSE;
                Player_8005E80(p);
            }
            if (t > 200 && t <= 500) {
                sSawJingle = sSawJingle || Sfx_Sounding(gSongTable[MUS_STAGE_CLEAR].ms, gSongTable[MUS_STAGE_CLEAR].header)
                             || Sfx_Sounding(gSongTable[MUS_STAGE_CLEAR_GOLD].ms, gSongTable[MUS_STAGE_CLEAR_GOLD].header);
                sSawBoth = sSawBoth || (sSawJingle && beating);
            }
            if (t == 500) {
                SEQ_EXPECT(sSawJingle && !sSawBoth, "act clear: the clear jingle played %d; the mod's song played on or came back %d", (int)sSawJingle,
                           (int)sSawBoth);
                SEQ_NEXT();
            }
            break;
        case PH_GAME_OVER: /* the stage once more; the last life is lost */
            if (t == 0) {
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
                sSawOver = FALSE;
                sAt = 0;
            } else if (t == 330) {
                SEQ_EXPECT(beating && ModAudio_MusicCurrent() == sBeat, "the stage entered again: the mod's song playing %d", (int)beating);
                gStageData.lives = 0;
                gStageData.rings = 0;
                p->framesInvulnerable = 0;
                Player_HitWithoutRings(p);
            } else if (t > 330) {
                if (!sSawOver && Sfx_Sounding(gSongTable[MUS_GAME_OVER].ms, gSongTable[MUS_GAME_OVER].header)) {
                    sSawOver = TRUE;
                    sAt = t;
                    sSawBoth = FALSE;
                }
                sSawBoth = sSawBoth || (sSawOver && beating);
                if ((sSawOver && t == sAt + 150) || t > 2400) {
                    SEQ_EXPECT(sSawOver && !sSawBoth, "game over: the game over song played %d; the mod's song played with it or came back %d", (int)sSawOver,
                               (int)sSawBoth);
                    SEQ_NEXT();
                }
            }
            break;
        default:
            if (t == 0) {
                JsonValue *root;
                ModLua_Fire("audioseq_step", "ii", 99, 0);
                root = Json_ParseFile(sStorage);
                {
                    const char *fails = (root != NULL) ? Json_GetString(root, "fails", NULL) : NULL;
                    SEQ_EXPECT(fails != NULL && fails[0] == '\0', "the fixture reports: %s", (fails != NULL) ? fails : "(nothing stored)");
                }
                Json_Free(root);
                ModLua_Fire("audioseq_step", "ii", 10, 0); /* sa3.audio.restore of the stage's song */
                SEQ_EXPECT(ModAudio_Resolve(sStageSong) == sStageSong, "after sa3.audio.restore the stage's song is still replaced");
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
            } else if (t == 330) {
                SEQ_EXPECT(Sfx_Sounding(0, gSongTable[sStageSong].header) && gMusicManagerState.song == sStageSong && ModAudio_MusicCurrent() == sStageSong
                               && !beating,
                           "after sa3.audio.restore the stage does not play its own song (music player has cue %d)", ModAudio_MusicCurrent());
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                m4aMPlayAllStop();
                Seq_Restore();
                R4_Run(3, FALSE);
                SEQ_EXPECT(ModAudio_FindCue("audioseq.beat") == MOD_AUDIO_NO_CUE, "the mod's cues outlived it");
                R4_Quiet();
                if (sSeqOk) {
                    printf("[AUDIOSEQ] PASS (sequence cues from a .zip: a song on the game's instruments as file and table, sample-exact; an instrument from a "
                           ".wav at keys 57 / 69 / 81 / 93; a broken song refused and silent; sa3.audio.player; songs from the archive; in a stage: start, "
                           "fade and restart, speed shoes at the game's tempo, 1-up and back, death and restart, act clear, game over, restore)\n");
                }
                return sSeqOk ? 1 : 0;
            }
            break;
    }
#undef SEQ_NEXT
    return -1;
}

/*
 * HEADLESS_TEST_R8=1 (check R8, AUDIO_PLAN.md R8'): per-character and per-pair sound.
 * scripts/run_checks.sh makes the tones (scripts/audio/gen_r8_test.py) and runs the game with
 * HEADLESS_AUDIO_TONES=build/audio_r8. The fixture tests/mods/audio_r8 is installed as a folder
 * before the first stage and as a .zip before the second (each time with no stage running, as
 * Reset Game applies a mod). In Zone 1 Act 1, with the game held, the game's own code paths are
 * run on player 1: jump (sub_80063B4), hurt (Player_8008CD0), ring loss (sub_802AE64), death
 * (Player_HitWithoutRings), victory and gold victory (Player_8005E80), the three air tricks
 * (sub_800C3AC) and the tag action on the ground and in the air (sub_800BF78). What sounds is read
 * from the captured mixer output:
 *  - vanilla Sonic (partner Tails): the output is the same, sample for sample, as the game's own
 *    cues started directly; Sonic's resolver answers are the game's cues for every event;
 *  - the fixture character r8.tone, whose every entry is a tone of its own pitch (tone k: 400 + 50 k
 *    Hz), with Amy: each path sounds its own tones and no other fixture tone;
 *  - with Tails (register_interaction): the pair's jump tone instead of its own, and hurt silent
 *    (explicit silence in the pair); with Knuckles (inline interactions): the pair's death tone;
 *  - r8.quiet (jump false, death voice false): jump is silent, death is only the game's death sound;
 *  - the resolver: every event of r8.tone, the anim_step entry, the "*" pair, the partner side, a
 *    Lua state's enter / loop tones and its own and engine events while it is active.
 * After the second pass a reload without the fixture leaves nothing of it.
 */
#define R8_FIXTURE_DIR "zz_audior8"
#define R8_ZIP_NAME    "zz_audior8.zip"
#define R8_FIXTURE_ID  "audior8.main"
#define R8_TONES       35
#define R8_FRAMES      20
#define R8_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[R8] FAIL (%s): ", sR8Pass ? "zip" : "folder");                                                                        \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sR8Ok = FALSE;                                                                                                                 \
        }                                                                                                                                  \
    } while (0)

extern void sub_80063B4(Player *p, s32 arg1);
extern void Player_HitWithoutRings(Player *p);
extern void sub_800C3AC(Player *p);
extern void Player_8008CD0(Player *p);
extern void sub_802AE64(Player *p, s16 rings);
extern void sub_800BF78(Player *p);
extern void SetPlayerCallback(Player *p, void (*callback)(Player *));

static bool32 sR8Ok = TRUE;
static int sR8Pass; /* 0: installed as a folder, 1: as a .zip */
static int sR8Phase;
static int sR8StageFrames;
static int sR8Tone[R8_TONES]; /* the cue of tone k */
static char sR8CacheDir[1024];
static float sR8Ref[R4_RATE * 2 * R4_MAX_SECS];
static u32 sR8RefCount;
static Player sR8KeptPlayers[NUM_MULTI_PLAYER_CHARS];
static StageData sR8KeptStage;

static float R8_Hz(int k) { return 400.0f + 50.0f * (float)k; }

/* The level of a sine at hz in the capture: Goertzel over 0.25 s (from 10 ms in), Hann window,
 * on the mean of both channels; a sine of amplitude A reads A. */
static float R8_Level(float hz)
{
    const int from = R4_RATE / 100, n = R4_RATE / 4;
    double w = 2.0 * M_PI * (double)hz / (double)R4_RATE, coeff = 2.0 * cos(w), s1 = 0.0, s2 = 0.0, wsum = 0.0;
    if ((int)(sR4Count / 2) < from + n) {
        return 0.0f;
    }
    for (int i = 0; i < n; i++) {
        double win = 0.5 - 0.5 * cos(2.0 * M_PI * (double)i / (double)(n - 1));
        double x = 0.5 * ((double)sR4Buf[(from + i) * 2] + (double)sR4Buf[(from + i) * 2 + 1]) * win;
        double s0 = x + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
        wsum += win;
    }
    return (float)(2.0 * sqrt(s1 * s1 + s2 * s2 - coeff * s1 * s2) / wsum);
}

/* From rest, at the same point of the sequencer's 15-frame cycle each time. */
static void R8_Start(void)
{
    R4_Quiet();
    for (int i = 0; i < 15 && SOUND_INFO_PTR->cgbCounter15 != 14; i++) {
        R4_Run(1, FALSE);
    }
}

typedef void (*R8Path)(Player *p);
static void R8_Jump(Player *p) { sub_80063B4(p, Q(4.875)); }
static void R8_Hurt(Player *p) { Player_8008CD0(p); }
static void R8_RingLoss(Player *p) { sub_802AE64(p, 5); }
static void R8_Death(Player *p) { Player_HitWithoutRings(p); }
static void R8_Victory(Player *p)
{
    gStageData.levelTimer = 0xFFFF;
    Player_8005E80(p);
}
static void R8_VictoryGold(Player *p)
{
    gStageData.levelTimer = 0;
    gStageData.unk20 = 0;
    Player_8005E80(p);
}
static void R8_Trick(Player *p, u16 dpad)
{
    p->moveState |= MOVESTATE_IN_AIR;
    p->unkC |= 0x800000;
    p->keyInput = dpad;
    sub_800C3AC(p);
}
static void R8_TrickUp(Player *p) { R8_Trick(p, DPAD_UP); }
static void R8_TrickDown(Player *p) { R8_Trick(p, DPAD_DOWN); }
static void R8_TrickNeutral(Player *p) { R8_Trick(p, 0); }
static void R8_TagGround(Player *p)
{
    p->moveState &= ~MOVESTATE_IN_AIR;
    sub_800BF78(p);
}
static void R8_TagAir(Player *p)
{
    p->moveState |= MOVESTATE_IN_AIR;
    sub_800BF78(p);
}

typedef struct {
    const char *name;
    R8Path path;
} R8PathEntry;

static const R8PathEntry kR8Paths[] = {
    { "jump", R8_Jump },
    { "hurt", R8_Hurt },
    { "ring loss", R8_RingLoss },
    { "death", R8_Death },
    { "victory", R8_Victory },
    { "gold victory", R8_VictoryGold },
    { "trick up", R8_TrickUp },
    { "trick down", R8_TrickDown },
    { "trick neutral", R8_TrickNeutral },
    { "tag action on the ground", R8_TagGround },
    { "tag action in the air", R8_TagAir },
};
enum { R8P_JUMP, R8P_HURT, R8P_RING_LOSS, R8P_DEATH, R8P_VICTORY, R8P_GOLD, R8P_TRICK_UP, R8P_TRICK_DOWN, R8P_TRICK_NEUTRAL, R8P_TAG_GROUND, R8P_TAG_AIR };

/* Runs one of the game's paths on player 1 with the game held, captures, and puts the players and
 * the stage back as they were. */
static void R8_CapturePath(R8Path path)
{
    Player *p = &gPlayers[PLAYER_1];
    memcpy(sR8KeptPlayers, gPlayers, sizeof(sR8KeptPlayers));
    sR8KeptStage = gStageData;
    R8_Start();
    path(p);
    R4_Capture(R8_FRAMES);
    if (p->callback == Player_LuaStateTrampoline) {
        SetPlayerCallback(p, Player_8005380); /* leave a Lua state the path entered the engine's way */
    }
    R4_Quiet();
    memcpy(gPlayers, sR8KeptPlayers, sizeof(sR8KeptPlayers));
    gStageData = sR8KeptStage;
}

/* The game's cues started directly, as the path would; captured the same way. */
static void R8_CaptureCues(const u16 *cues, int count)
{
    R8_Start();
    for (int i = 0; i < count; i++) {
        m4aSongNumStart(cues[i]);
    }
    R4_Capture(R8_FRAMES);
    R4_Quiet();
}

static void R8_SetTeam(int leaderId, int partnerId)
{
    ModChar_SetPlayerChar(PLAYER_1, leaderId);
    ModChar_SetPlayerChar(PLAYER_2, partnerId);
}

/* Sonic's path sounds the game's own cues: its output has the level of the cues started directly,
 * 20 ms block by block. (Not sample for sample: the GBA's square and noise channels carry their
 * phase and noise state from one sound to the next, so two starts of the same cue differ.) */
static void R8_ExpectGameCues(int path, const u16 *cues, int count)
{
    const int block = R4_RATE / 50;
    int frames, worst = -1;
    float worstA = 0.0f, worstB = 0.0f;
    R8_CapturePath(kR8Paths[path].path);
    sR8RefCount = sR4Count;
    memcpy(sR8Ref, sR4Buf, sizeof(float) * sR4Count);
    R8_CaptureCues(cues, count);
    frames = (int)((sR4Count < sR8RefCount ? sR4Count : sR8RefCount) / 2);
    for (int b = 0; b + block <= frames; b += block) {
        double sa = 0.0, sb = 0.0;
        for (int n = b; n < b + block; n++) {
            double x = 0.5 * ((double)sR8Ref[n * 2] + (double)sR8Ref[n * 2 + 1]), y = 0.5 * ((double)sR4Buf[n * 2] + (double)sR4Buf[n * 2 + 1]);
            sa += x * x;
            sb += y * y;
        }
        float a = (float)sqrt(sa / block), c = (float)sqrt(sb / block);
        if (fabsf(a - c) > 0.2f * fmaxf(a, c) + 0.002f && worst < 0) {
            worst = b;
            worstA = a;
            worstB = c;
        }
    }
    R8_EXPECT(sR4Count == sR8RefCount && worst < 0, "%s of %s: at %.3f s the level is %.5f, the game's own cues give %.5f",
              kR8Paths[path].name, ModChar_Get(ModChar_GetPlayerChar(&gPlayers[PLAYER_1]))->id, (float)worst / R4_RATE, worstA, worstB);
}

/* The path sounds exactly the fixture tones in `want` (and maybe sounds of the game), no other tone. */
static void R8_ExpectTones(const char *team, int path, const int *want, int count)
{
    bool8 wanted[R8_TONES] = { 0 };
    R8_CapturePath(kR8Paths[path].path);
    for (int i = 0; i < count; i++) {
        wanted[want[i]] = TRUE;
    }
    for (int k = 0; k < R8_TONES; k++) {
        float level = R8_Level(R8_Hz(k));
        if (wanted[k]) {
            R8_EXPECT(level > 0.06f, "%s, %s: tone %d (%.0f Hz) is at %.4f, expected about 0.125", team, kR8Paths[path].name, k, R8_Hz(k), level);
        } else {
            R8_EXPECT(level < 0.015f, "%s, %s: tone %d (%.0f Hz) sounds at %.4f, it should not", team, kR8Paths[path].name, k, R8_Hz(k), level);
        }
    }
}

static void R8_ExpectSilent(const char *team, int path)
{
    R4Tone t;
    R8_CapturePath(kR8Paths[path].path);
    t = R4_Measure();
    R8_EXPECT(t.first < 0, "%s, %s: explicit silence sounds (peak %.5f)", team, kR8Paths[path].name, t.peak);
}

static void R8_RunAll(void)
{
    const int sonic = ModChar_Find("sonic"), tails = ModChar_Find("tails"), knuckles = ModChar_Find("knuckles"), amy = ModChar_Find("amy");
    const int tone = ModChar_Find("r8.tone"), quiet = ModChar_Find("r8.quiet");
    Player *p = &gPlayers[PLAYER_1];
    char name[16];

    for (int k = 0; k < R8_TONES; k++) {
        snprintf(name, sizeof(name), "r8.t%02d", k);
        sR8Tone[k] = ModAudio_FindCue(name);
        R8_EXPECT(sR8Tone[k] >= ModAudio_RomCueCount(), "the fixture's cue %s is not registered", name);
    }
    R8_EXPECT(tone >= 0 && quiet >= 0 && ModChar_Find("r8.bad") < 0, "the fixture characters: r8.tone %d, r8.quiet %d, r8.bad %d", tone,
              quiet, ModChar_Find("r8.bad"));
    R8_EXPECT(ModChar_InteractionCount() == 4 && ModChar_FindInteraction("r8.tone", "tails") != NULL
                  && ModChar_FindInteraction("r8.tone", "knuckles") != NULL && ModChar_FindInteraction("sonic", "r8.tone") != NULL
                  && ModChar_FindInteraction("r8.tone", "*") != NULL,
              "the interaction registry has %d entries, expected the fixture's 4", ModChar_InteractionCount());
    if (!sR8Ok) {
        return;
    }

    /* vanilla Sonic with Tails: what the game itself plays */
    R8_SetTeam(sonic, tails);
    {
        static const u16 kJump[] = { SE_JUMP }, kRingLoss[] = { SE_LOST_RINGS }, kDeath[] = { SE_HIT_WITH_NO_RINGS, VOICE__SONIC__WHOA },
                         kVictory[] = { VOICE__SONIC__ALRIGHT, MUS_STAGE_CLEAR },
                         kGold[] = { VOICE__SONIC__ALRIGHT, MUS_STAGE_CLEAR_GOLD }, kTrick[] = { VOICE__SONIC__YEAH };
        R8_ExpectGameCues(R8P_JUMP, kJump, 1);
        R8_ExpectGameCues(R8P_HURT, NULL, 0);
        R8_ExpectGameCues(R8P_RING_LOSS, kRingLoss, 1);
        R8_ExpectGameCues(R8P_DEATH, kDeath, 2);
        R8_ExpectGameCues(R8P_VICTORY, kVictory, 2); /* the voice, and the stage-clear song Player_8005E80 starts */
        R8_ExpectGameCues(R8P_GOLD, kGold, 2);
        R8_ExpectGameCues(R8P_TRICK_UP, kTrick, 1);
        R8_ExpectGameCues(R8P_TRICK_DOWN, kTrick, 1);
        R8_ExpectGameCues(R8P_TRICK_NEUTRAL, kTrick, 1);
        R8_ExpectGameCues(R8P_TAG_GROUND, NULL, 0);
        R8_ExpectGameCues(R8P_TAG_AIR, NULL, 0);
    }
    for (int ev = 0; ev < MOD_SND_COUNT; ev++) {
        s32 own = ModChar_OwnSound(sonic, ev);
        u16 want = (own != MOD_SOUND_ABSENT) ? (u16)own : 123;
        u16 got = ModChar_SoundCue(p, ev, 123);
        R8_EXPECT(got == want, "Sonic with Tails, %s: the resolver answers %d, expected %d", ModAudio_PlayerEventName(ev), got, want);
    }
    R8_EXPECT(ModChar_AnimStepCue(&p->spriteInfoBody->s, SE_JUMP) == SE_JUMP, "Sonic's animation steps are not the game's");
    /* Sonic leads, r8.tone is the partner: the pair (sonic, r8.tone) names only the partner's side */
    R8_SetTeam(sonic, tone);
    R8_EXPECT(ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP) == SE_JUMP, "Sonic's jump changed with r8.tone as partner");
    R8_EXPECT(ModChar_SoundCue(&gPlayers[PLAYER_2], MOD_SND_JUMP, SE_JUMP) == sR8Tone[34],
              "the partner side of (sonic, r8.tone): r8.tone's jump is %d, expected tone 34", ModChar_SoundCue(&gPlayers[PLAYER_2], MOD_SND_JUMP, SE_JUMP));
    R8_EXPECT(ModChar_SoundCueForPair(sonic, tone, TRUE, MOD_SND_JUMP, SE_JUMP) == sR8Tone[34]
                  && ModChar_SoundCueForPair(sonic, tone, FALSE, MOD_SND_JUMP, SE_JUMP) == SE_JUMP,
              "ModChar_SoundCueForPair does not answer the pair's sides");

    /* r8.tone with Amy: its own tones */
    R8_SetTeam(tone, amy);
    for (int ev = 0; ev < MOD_SND_ANIM_STEP; ev++) {
        int want = (ev == MOD_SND_SKID) ? sR8Tone[29] : sR8Tone[ev]; /* the "*" pair names skid */
        u16 got = ModChar_SoundCue(p, ev, 123);
        R8_EXPECT(got == want, "r8.tone with Amy, %s: the resolver answers %d, expected %d", ModAudio_PlayerEventName(ev), got, want);
        R8_EXPECT(ModChar_OwnSound(tone, ev) == sR8Tone[ev], "r8.tone's own %s is %d", ModAudio_PlayerEventName(ev), ModChar_OwnSound(tone, ev));
    }
    R8_EXPECT(ModChar_AnimStepCue(&p->spriteInfoBody->s, SE_JUMP) == sR8Tone[26] && ModChar_AnimStepCue(&p->spriteInfoBody->s, SE_SPRING) == SE_SPRING,
              "r8.tone's anim_step: the jump cue of an animation step is %d, expected tone 26", ModChar_AnimStepCue(&p->spriteInfoBody->s, SE_JUMP));
    {
        static const int kJump[] = { MOD_SND_JUMP }, kHurt[] = { MOD_SND_HURT }, kRingLoss[] = { MOD_SND_RING_LOSS },
                         kDeath[] = { MOD_SND_DEATH, MOD_SND_VOICE_DEATH }, kVictory[] = { MOD_SND_VOICE_VICTORY },
                         kGold[] = { MOD_SND_VOICE_VICTORY_GOLD }, kTrickUp[] = { MOD_SND_VOICE_TRICK, MOD_SND_TRICK_UP },
                         kTrickDown[] = { MOD_SND_VOICE_TRICK, MOD_SND_TRICK_DOWN }, kTrickNeutral[] = { MOD_SND_VOICE_TRICK, MOD_SND_TRICK_NEUTRAL },
                         kTagGround[] = { MOD_SND_TAG_GROUND }, kTagAir[] = { MOD_SND_TAG_AIR };
        R8_ExpectTones("r8.tone with Amy", R8P_JUMP, kJump, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_HURT, kHurt, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_RING_LOSS, kRingLoss, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_DEATH, kDeath, 2);
        R8_ExpectTones("r8.tone with Amy", R8P_VICTORY, kVictory, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_GOLD, kGold, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_TRICK_UP, kTrickUp, 2);
        R8_ExpectTones("r8.tone with Amy", R8P_TRICK_DOWN, kTrickDown, 2);
        R8_ExpectTones("r8.tone with Amy", R8P_TRICK_NEUTRAL, kTrickNeutral, 2);
        R8_ExpectTones("r8.tone with Amy", R8P_TAG_GROUND, kTagGround, 1);
        R8_ExpectTones("r8.tone with Amy", R8P_TAG_AIR, kTagAir, 1);
    }

    /* a Lua state's sounds: enter and loop on entering; while it is active its entries win */
    {
        static const int kEnter[] = { 30, 31 };
        bool8 wanted[R8_TONES] = { 0 };
        memcpy(sR8KeptPlayers, gPlayers, sizeof(sR8KeptPlayers));
        sR8KeptStage = gStageData;
        R8_Start();
        R8_EXPECT(ModPlayerState_Enter(p, "r8.state"), "the fixture's Lua state r8.state cannot be entered");
        R4_Capture(R8_FRAMES);
        wanted[kEnter[0]] = wanted[kEnter[1]] = TRUE;
        for (int k = 0; k < R8_TONES; k++) {
            float level = R8_Level(R8_Hz(k));
            R8_EXPECT(wanted[k] ? (level > 0.06f) : (level < 0.015f), "entering r8.state: tone %d is at %.4f", k, level);
        }
        R8_EXPECT(ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP) == sR8Tone[32] && ModPlayerState_NamedSound(p, "r8_event") == sR8Tone[33]
                      && ModChar_SoundCue(p, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS) == sR8Tone[MOD_SND_DEATH],
                  "while r8.state is active: jump %d (tone 32 expected), r8_event %d (tone 33), death %d (the character's own)",
                  ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP), ModPlayerState_NamedSound(p, "r8_event"),
                  ModChar_SoundCue(p, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS));
        SetPlayerCallback(p, Player_8005380);
        R8_EXPECT(!ModAudio_IsPlaying(sR8Tone[31]) && ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP) == sR8Tone[MOD_SND_JUMP],
                  "after leaving r8.state its loop still sounds or its jump still applies");
        R4_Quiet();
        memcpy(gPlayers, sR8KeptPlayers, sizeof(sR8KeptPlayers));
        gStageData = sR8KeptStage;
    }

    /* r8.tone with Tails: the pair (register_interaction) beats the character's own */
    R8_SetTeam(tone, tails);
    {
        static const int kPairJump[] = { 27 };
        R8_ExpectTones("r8.tone with Tails", R8P_JUMP, kPairJump, 1);
        R8_ExpectSilent("r8.tone with Tails", R8P_HURT);
        R8_EXPECT(ModChar_SoundCue(p, MOD_SND_SKID, SE_STOPPING) == sR8Tone[29], "r8.tone with Tails: skid is not the \"*\" pair's");
    }
    /* r8.tone with Knuckles: the inline interaction */
    R8_SetTeam(tone, knuckles);
    {
        static const int kPairDeath[] = { 28, MOD_SND_VOICE_DEATH };
        R8_ExpectTones("r8.tone with Knuckles", R8P_DEATH, kPairDeath, 2);
    }
    /* r8.quiet: explicit silence on the character */
    R8_SetTeam(quiet, tails);
    {
        static const u16 kDeathOnly[] = { SE_HIT_WITH_NO_RINGS };
        R8_ExpectSilent("r8.quiet", R8P_JUMP);
        R8_ExpectGameCues(R8P_DEATH, kDeathOnly, 1);
    }
    R8_SetTeam(sonic, tails);
}

static bool32 R8_InstallFolder(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char src[1024];
    snprintf(src, sizeof(src), "%s/mod", (tonesDir != NULL) ? tonesDir : ".");
    return ModLoader_InstallFixtureMod(src, R8_FIXTURE_DIR);
}

static bool32 R8_InstallZip(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char modsDir[1024], src[1536], dst[1536];
    size_t size = 0;
    u8 *data;
    FILE *fp;
    bool32 ok;
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(src, sizeof(src), "%s/%s", (tonesDir != NULL) ? tonesDir : ".", R8_ZIP_NAME);
    snprintf(dst, sizeof(dst), "%s/%s", modsDir, R8_ZIP_NAME);
    data = ModUtil_ReadFile(src, &size);
    fp = (data != NULL) ? fopen(dst, "wb") : NULL;
    ok = (fp != NULL && fwrite(data, 1, size, fp) == size);
    if (fp != NULL) {
        fclose(fp);
    }
    free(data);
    return ok;
}

static void R8_RemoveFiles(void)
{
    char modsDir[1024], path[1536];
    ModLoader_RemoveFixtureMod(R8_FIXTURE_DIR);
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, R8_ZIP_NAME);
    remove(path);
}

/* The fixture applied (installed files, order saved, reloaded with no stage running), then a stage. */
static bool32 R8_ApplyAndStart(bool32 (*install)(void))
{
    const ModInfo *m = NULL;
    if (!install()) {
        printf("[R8] FAIL: cannot install the fixture from HEADLESS_AUDIO_TONES (run the check through scripts/run_checks.sh)\n");
        return FALSE;
    }
    R8_EXPECT(Check_ApplyOnly(R8_FIXTURE_ID), "the fixture mod was not discovered");
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        if (ModLoader_GetMod(i) != NULL && strcmp(ModLoader_GetMod(i)->id, R8_FIXTURE_ID) == 0) {
            m = ModLoader_GetMod(i);
        }
    }
    R8_EXPECT(m != NULL && m->loadedOk && ModLua_FindMod(R8_FIXTURE_ID) >= 0 && (bool32)m->isZip == (sR8Pass == 1),
              "the fixture did not load from the %s (%s)", sR8Pass ? "zip" : "folder", (m != NULL) ? m->statusMsg : "not listed");
    if (m != NULL && m->isZip) {
        snprintf(sR8CacheDir, sizeof(sR8CacheDir), "%s", m->dirPath);
    }
    if (!sR8Ok) {
        return FALSE;
    }
    PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
    sR8StageFrames = 0;
    return TRUE;
}

static void R8_Restore(void)
{
    char path[1536];
    R8_RemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount() && i < MOD_MAX_MODS; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sSfxSavedCount; k++) {
            if (strcmp(m->id, sSfxSavedId[k]) == 0) {
                ModLoader_SetModEnabled(i, sSfxSavedEnabled[k]);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" R8_FIXTURE_ID ".json");
    remove(path);
    if (sR8CacheDir[0] != '\0' && strstr(sR8CacheDir, "mod_cache") != NULL) {
        /* what the loader unpacked from the archive, and the folder */
        remove(strcat(strcpy(path, sR8CacheDir), "/mod.json"));
        remove(strcat(strcpy(path, sR8CacheDir), "/main.lua"));
        for (int k = 0; k < R8_TONES; k++) {
            snprintf(path, sizeof(path), "%s/t%02d.wav", sR8CacheDir, k);
            remove(path);
        }
        rmdir(sR8CacheDir);
    }
    memcpy(gUserSettings.audioBusVolume, sSfxKeptBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(gUserSettings.audioBusMuted, sSfxKeptBusMuted, sizeof(sSfxKeptBusMuted));
}

static int RunHeadlessAudioR8Step(int frame, u16 *outKeys)
{
    Player *p = &gPlayers[PLAYER_1];
    (void)outKeys;
    if (frame == 0) {
        sSfxSavedCount = 0;
        for (int i = 0; i < ModLoader_GetModCount() && i < MOD_MAX_MODS; i++) {
            const ModInfo *m = ModLoader_GetMod(i);
            if (m != NULL) {
                snprintf(sSfxSavedId[sSfxSavedCount], sizeof(sSfxSavedId[0]), "%s", m->id);
                sSfxSavedEnabled[sSfxSavedCount++] = m->enabled;
            }
        }
        /* the check measures levels: every bus at its default while it runs, the user's values back afterwards */
        memcpy(sSfxKeptBusVolume, gUserSettings.audioBusVolume, sizeof(sSfxKeptBusVolume));
        memcpy(sSfxKeptBusMuted, gUserSettings.audioBusMuted, sizeof(sSfxKeptBusMuted));
        for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
            ModAudio_SetBusVolume(bus, 1.0f);
            ModAudio_SetBusMuted(bus, FALSE);
        }
        sR8Pass = 0;
        sR8Phase = 0;
        if (!R8_ApplyAndStart(R8_InstallFolder)) {
            R8_Restore();
            return 0;
        }
        return -1;
    }
    sR8StageFrames++;
    if (sR8StageFrames > 900) {
        R8_EXPECT(FALSE, "never got control of the player in the stage");
        R8_Restore();
        return 0;
    }
    if (sR8StageFrames < 200 || !gInGameplayStage || (p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
        return -1;
    }
    R8_RunAll();
    Check_StopGame();
    if (sR8Pass == 0) {
        /* the same again, the fixture loaded from a .zip */
        R8_RemoveFiles();
        sR8Pass = 1;
        if (!R8_ApplyAndStart(R8_InstallZip)) {
            R8_Restore();
            return 0;
        }
        return -1;
    }
    /* a reload without the fixture leaves nothing of it */
    R8_RemoveFiles();
    Check_ApplyOnly(NULL);
    R8_EXPECT(ModChar_Find("r8.tone") < 0 && ModChar_Find("r8.quiet") < 0 && ModChar_InteractionCount() == 0 && ModLua_FindMod(R8_FIXTURE_ID) < 0
                  && ModAudio_ModCueCount() == 0 && ModChar_GetCount() == NUM_CHARACTERS,
              "after a reload without the fixture: characters %d, interactions %d, mod cues %d", ModChar_GetCount(), ModChar_InteractionCount(),
              ModAudio_ModCueCount());
    R8_Restore();
    if (sR8Ok) {
        printf("[R8] PASS: every event of a character sounds its own tone, Sonic sounds the game's own cues, a pair beats the "
               "character, explicit silence is silent; from a folder and from a .zip\n");
    }
    return sR8Ok ? 1 : 0;
}

/*
 * HEADLESS_TEST_SOUNDFILES=1 (check SOUNDFILES), run with SA3_SOUND_DIR pointing at the copy of
 * the game's sound files that scripts/audio/make_sound_test_dir.py makes: the game's sound is
 * what those files hold. In the copy the song of SE_SELECT is a .wav (660 Hz, 0.25 s) and the
 * sample of the voice clip VOICE__SONIC__WHOA is an .ogg (1000 Hz at 44100 Hz); every other
 * file is the extracted one.
 */
/* ---- AUDIO (AUDIO_PLAN R2'): numbers measured from a fixed list of the game's cues, compared
 * with the committed ones in tests/audio/features.txt. The list holds the cues each fixed bug was
 * found on, so putting a fix back changes a number: F1 square sounds read at one point (spread),
 * F2 fixed-rate voices transposed (pitch), F4 two-sided square channels (level), F7 averaged
 * noise (level), F8 smoothing on by default (brightness), F9 noise starting from one bit (onset).
 * Numbers only, no samples. HEADLESS_AUDIO_FEATURES_WRITE=<file> writes the numbers instead. ---- */
#define AF_FFT 4096
static const u16 kAudioFeatureCues[] = {
    1,   40,                                         /* music; 40 Cyber Track 1 has fixed-rate drums (F2) */
    106, 107, 108,                                   /* menu square sounds (F1) */
    109,                                             /* spin dash charge, a bright sample (F8) */
    154, 515, 530, 591, 596, 605, 612, 821,          /* square effects that read loud (F4) */
    103, 224, 527, 576,                              /* fast noise (F7) */
    156, 223, 552, 559,                              /* slow noise (F9) */
    665,                                             /* rocket explosion, a fixed-rate voice (F2) */
};

typedef struct {
    float dur, level, onset, bright, spread;
    float hz[3];
} AudioFeat;

static void AF_Fft(double *re, double *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            double t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double a = -2.0 * M_PI / len;
        for (int i = 0; i < n; i += len) {
            for (int k = 0; k < len / 2; k++) {
                double wr = cos(a * k), wi = sin(a * k);
                double xr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi;
                double xi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
                re[i + k + len / 2] = re[i + k] - xr;
                im[i + k + len / 2] = im[i + k] - xi;
                re[i + k] += xr;
                im[i + k] += xi;
            }
        }
    }
}

static float AF_Db(double power) { return (power > 1e-12) ? (float)(10.0 * log10(power)) : -120.0f; }

/* The power spectrum of AF_FFT samples of the mono mix starting at `at` (Hann window). Returns the total. */
static double AF_Spectrum(const float *mono, int total, int at, double *power)
{
    static double re[AF_FFT], im[AF_FFT];
    double sum = 0.0;
    for (int i = 0; i < AF_FFT; i++) {
        int k = at + i;
        double w = 0.5 - 0.5 * cos(2.0 * M_PI * i / (AF_FFT - 1));
        re[i] = (k >= 0 && k < total) ? mono[k] * w : 0.0;
        im[i] = 0.0;
    }
    AF_Fft(re, im, AF_FFT);
    for (int i = 0; i < AF_FFT / 2; i++) {
        power[i] = (i == 0) ? 0.0 : re[i] * re[i] + im[i] * im[i];
        sum += power[i];
    }
    return sum;
}

static int AF_Desc(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x < y) - (x > y);
}

static void AF_Measure(AudioFeat *f)
{
    static float mono[R4_RATE * R4_MAX_SECS];
    static double power[AF_FFT / 2], sorted[AF_FFT / 2];
    int total = (int)(sR4Count / 2), first = -1, last = -1;
    float peak = 0.0f;
    double sum = 0.0;
    memset(f, 0, sizeof(*f));
    f->level = f->onset = f->bright = f->spread = -120.0f;
    for (int n = 0; n < total; n++) {
        mono[n] = 0.5f * (sR4Buf[n * 2] + sR4Buf[n * 2 + 1]);
        peak = (fabsf(mono[n]) > peak) ? fabsf(mono[n]) : peak;
    }
    if (peak < 1e-5f) {
        return;
    }
    for (int n = 0; n < total; n++) {
        if (fabsf(mono[n]) > peak * 0.01f) {
            first = (first < 0) ? n : first;
            last = n;
        }
    }
    f->dur = (float)(last - first + 1) / R4_RATE;
    for (int n = first; n <= last; n++) {
        sum += (double)mono[n] * mono[n];
    }
    f->level = AF_Db(sum / (last - first + 1));
    sum = 0.0;
    for (int n = first; n < first + R4_RATE / 50 && n < total; n++) {
        sum += (double)mono[n] * mono[n];
    }
    f->onset = AF_Db(sum / (R4_RATE / 50));
    for (int p = 0; p < 3; p++) {
        int centre = first + (p + 1) * (last - first) / 4;
        double all = AF_Spectrum(mono, total, centre - AF_FFT / 2, power);
        int best = 0;
        if (all < 1e-9) {
            continue;
        }
        for (int i = 1; i < AF_FFT / 2 - 1; i++) {
            float hz = (float)i * R4_RATE / AF_FFT;
            if (hz >= 40.0f && hz <= 10000.0f && (best == 0 || power[i] > power[best])) {
                best = i;
            }
        }
        /* a pitch only where one line stands out; noise has none */
        if (best > 0 && power[best] / all > 0.05) {
            double a = log(power[best - 1] + 1e-30), b = log(power[best] + 1e-30), c = log(power[best + 1] + 1e-30);
            double d = a - 2.0 * b + c;
            double offset = (fabs(d) > 1e-12) ? 0.5 * (a - c) / d : 0.0;
            f->hz[p] = (float)((best + offset) * R4_RATE / AF_FFT);
        }
        if (p == 1) {
            double high = 0.0, rest = 0.0;
            for (int i = 0; i < AF_FFT / 2; i++) {
                high += ((float)i * R4_RATE / AF_FFT > 4000.0f) ? power[i] : 0.0;
            }
            f->bright = AF_Db(high / all);
            memcpy(sorted, power, sizeof(sorted));
            qsort(sorted, AF_FFT / 2, sizeof(double), AF_Desc);
            for (int i = 64; i < AF_FFT / 2; i++) {
                rest += sorted[i];
            }
            f->spread = AF_Db(rest / all); /* what is outside the 64 strongest lines: a comb of folded tones raises it */
        }
    }
}

static bool32 RunHeadlessAudioFeatures(void)
{
    const char *writePath = getenv("HEADLESS_AUDIO_FEATURES_WRITE");
    const char *path = getenv("SA3_AUDIO_FEATURES");
    UserSettings kept = gUserSettings;
    bool32 ok = TRUE;
    int compared = 0;
    FILE *out = NULL, *in = NULL;
#define AF_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIO] FAIL: ");                                                                                                      \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)
    /* the sound as it is out of the box: default settings (smoothing off, every bus at 1) */
    Settings_InitDefaults();
    AF_EXPECT(!gUserSettings.audioSmoothing, "audio smoothing is on by default");
    if (writePath != NULL && writePath[0] != '\0') {
        out = fopen(writePath, "w");
        AF_EXPECT(out != NULL, "cannot write %s", writePath);
        if (out != NULL) {
            fprintf(out, "# AUDIO check (AUDIO_PLAN R2'): cue  duration_s  level_dB  onset_dB  bright_dB  spread_dB  hz_25%%  hz_50%%  hz_75%%\n");
            fprintf(out, "# written by HEADLESS_AUDIO_FEATURES_WRITE from the build the final comparison pass found without a Bug\n");
        }
    } else {
        in = (path != NULL) ? fopen(path, "r") : NULL;
        AF_EXPECT(in != NULL, "no committed numbers (SA3_AUDIO_FEATURES=%s)", (path != NULL) ? path : "(unset)");
    }
    for (u32 c = 0; c < ARRAY_COUNT(kAudioFeatureCues) && (out != NULL || in != NULL); c++) {
        u16 cue = kAudioFeatureCues[c];
        AudioFeat f, want;
        R4_CaptureGameCue(cue, 180);
        AF_EXPECT(sR4Count == 180u * (R4_RATE / 60) * 2, "cue %u: %u samples captured, expected 180 frames", cue, sR4Count);
        AF_Measure(&f);
        if (out != NULL) {
            fprintf(out, "%u %.4f %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", cue, f.dur, f.level, f.onset, f.bright, f.spread, f.hz[0], f.hz[1], f.hz[2]);
            continue;
        }
        {
            char line[256];
            unsigned id = 0;
            bool32 found = FALSE;
            rewind(in);
            while (!found && fgets(line, sizeof(line), in) != NULL) {
                found = line[0] != '#'
                     && sscanf(line, "%u %f %f %f %f %f %f %f %f", &id, &want.dur, &want.level, &want.onset, &want.bright, &want.spread, &want.hz[0],
                               &want.hz[1], &want.hz[2])
                            == 9
                     && id == cue;
            }
            AF_EXPECT(found, "cue %u (%s) has no committed numbers", cue, ModAudio_CueName(cue));
            if (!found) {
                continue;
            }
        }
        compared++;
        AF_EXPECT(fabsf(f.dur - want.dur) <= 0.05f, "cue %u (%s): lasts %.3f s, committed %.3f", cue, ModAudio_CueName(cue), f.dur, want.dur);
        AF_EXPECT(fabsf(f.level - want.level) <= 0.5f, "cue %u (%s): level %.2f dB, committed %.2f", cue, ModAudio_CueName(cue), f.level, want.level);
        AF_EXPECT(fabsf(f.onset - want.onset) <= 1.0f, "cue %u (%s): first 20 ms at %.2f dB, committed %.2f", cue, ModAudio_CueName(cue), f.onset,
                  want.onset);
        AF_EXPECT(fabsf(f.bright - want.bright) <= 1.5f, "cue %u (%s): above 4 kHz %.2f dB, committed %.2f", cue, ModAudio_CueName(cue), f.bright,
                  want.bright);
        AF_EXPECT(fabsf(f.spread - want.spread) <= 3.0f, "cue %u (%s): outside the strongest lines %.2f dB, committed %.2f", cue, ModAudio_CueName(cue),
                  f.spread, want.spread);
        for (int p = 0; p < 3; p++) {
            bool32 same = (want.hz[p] == 0.0f) ? (f.hz[p] == 0.0f) : (f.hz[p] > 0.0f && R4_Near(f.hz[p], want.hz[p], 0.01f));
            AF_EXPECT(same, "cue %u (%s): pitch at %d%% %.1f Hz, committed %.1f", cue, ModAudio_CueName(cue), 25 * (p + 1), f.hz[p], want.hz[p]);
        }
    }
    if (out != NULL) {
        fclose(out);
        printf("[AUDIO] numbers of %u cues written to %s\n", (unsigned)ARRAY_COUNT(kAudioFeatureCues), writePath);
    }
    if (in != NULL) {
        fclose(in);
        AF_EXPECT(compared == (int)ARRAY_COUNT(kAudioFeatureCues), "%d of %u cues compared", compared, (unsigned)ARRAY_COUNT(kAudioFeatureCues));
    }
    R4_Quiet();
    gUserSettings = kept;
    if (out == NULL) {
        printf(ok ? "[AUDIO] PASS: %d cues match their committed numbers\n" : "[AUDIO] FAIL (%d cues compared)\n", compared);
    }
#undef AF_EXPECT
    return ok;
}

/* ---- AUDIOOUT (AUDIO_PLAN R3'): the output path. 1. the output stage (audio_out.c) against a
 * simulated sound device that takes its sound in chunks of 1024 at 48 kHz while game frames come
 * unevenly, then in a burst, then at fast-forward: nothing is lost, the queue never runs dry or is
 * thrown away, and the stream has no jump. 2. the hold of pause and the overlay menu
 * (m4aSoundSetFrozen, which the main loop sets for both): what plays fades out and in without a
 * click, is silent and does not move while held, a menu cue sounds as it does alone, and a sample
 * voice (a mod's sound) is held too. ---- */
#define AO_RATE  48000
#define AO_BLOCK 800
typedef struct {
    double now, nextPull, nextFrame; /* sample frames of device time */
    u32 queued, starved, maxQueued;
    double phase;
    float prev[2], maxStep;
    bool32 havePrev;
    u64 heard;
} AoSim;

/* One game frame of a 440 Hz sine (amplitude 0.5) into the output stage at `speed`. */
static void Ao_Frame(AoSim *s, float speed, bool32 track)
{
    static float in[AO_BLOCK * 2], out[AUDIO_OUT_MAX_OUT * 2];
    u32 n;
    for (int i = 0; i < AO_BLOCK; i++) {
        float v = 0.5f * (float)sin(s->phase);
        in[i * 2] = in[i * 2 + 1] = v;
        s->phase += 2.0 * M_PI * 440.0 / AO_RATE;
    }
    n = AudioOut_Process(in, AO_BLOCK, speed, s->queued, out);
    for (u32 i = 0; i < n; i++) {
        for (int ch = 0; ch < 2; ch++) {
            float v = out[i * 2 + ch];
            if (s->havePrev && track && fabsf(v - s->prev[ch]) > s->maxStep) {
                s->maxStep = fabsf(v - s->prev[ch]);
            }
            s->prev[ch] = v;
        }
        s->havePrev = TRUE;
    }
    s->queued += n;
    s->maxQueued = (track && s->queued > s->maxQueued) ? s->queued : s->maxQueued;
}

/* The device's clock runs to `until`, taking 1024 sample frames at a time. */
static void Ao_Play(AoSim *s, double until, bool32 track)
{
    while (s->nextPull <= until) {
        u32 take = (s->queued < 1024) ? s->queued : 1024;
        if (take < 1024 && track) {
            s->starved++;
        }
        s->queued -= take;
        s->heard += take;
        s->nextPull += 1024;
    }
    s->now = until;
}

static bool32 RunHeadlessAudioOut(void)
{
    bool32 ok = TRUE;
    UserSettings kept = gUserSettings;
#define AO_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOOUT] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)
    Settings_InitDefaults();

    /* 1. the output stage */
    {
        AoSim s;
        const struct AudioOutStats *st;
        const float sineStep = (float)(2.0 * M_PI * 440.0 / AO_RATE * 0.5); /* largest step of the sine itself */
        u32 seed = 12345;
        u64 inSteady, outSteady;
        memset(&s, 0, sizeof(s));
        AudioOut_Init(AO_RATE, AO_BLOCK);
        /* 20 s at speed 1: frames every 800 sample frames give or take up to 300 (a frame late, the next early) */
        for (int k = 0; k < 1200; k++) {
            double at;
            seed = seed * 1103515245u + 12345u;
            at = k * (double)AO_BLOCK + (double)((seed >> 16) % 601) - 300.0;
            Ao_Play(&s, (at > s.now) ? at : s.now, k >= 30);
            Ao_Frame(&s, 1.0f, k >= 30);
        }
        st = AudioOut_GetStats();
        inSteady = st->framesIn;
        outSteady = st->framesOut - st->framesPadded;
        AO_EXPECT(s.starved == 0 && st->underruns == 0, "20 s of uneven frames: the device ran short %u times, the queue ran dry %u times", s.starved,
                  st->underruns);
        AO_EXPECT(st->blocksLeftOut == 0 && st->framesTrimmed == 0, "20 s of uneven frames: %u blocks left out, %llu frames trimmed", st->blocksLeftOut,
                  (unsigned long long)st->framesTrimmed);
        AO_EXPECT(fabs((double)outSteady - (double)inSteady) <= inSteady * 0.005, "20 s of uneven frames: %llu sample frames in, %llu out",
                  (unsigned long long)inSteady, (unsigned long long)outSteady);
        AO_EXPECT(s.maxQueued <= 6 * AO_BLOCK, "20 s of uneven frames: the queue grew to %u sample frames", s.maxQueued);
        AO_EXPECT(s.maxStep <= sineStep * 1.05f, "20 s of uneven frames: a step of %.5f in the stream (the sine's largest is %.5f)", s.maxStep, sineStep);

        /* a hitch: no frame for 100 ms (longer than the queue: the device runs dry, which is the
           hitch itself), then the six frames the game catches up with at once. None is thrown away,
           the queue stays under its bound, and the stage works it back to its target (at most
           half a percent faster, so this takes seconds) with an unbroken stream. */
        {
            u32 leftBefore = st->blocksLeftOut, most = 0;
            double t = s.now;
            Ao_Play(&s, t + 6 * AO_BLOCK, FALSE);
            Ao_Frame(&s, 1.0f, FALSE); /* sound starts again after the gap */
            s.maxStep = 0.0f;
            for (int k = 0; k < 5; k++) {
                Ao_Frame(&s, 1.0f, TRUE);
            }
            for (int k = 0; k < 1800; k++) {
                Ao_Play(&s, t + (7 + k) * (double)AO_BLOCK, TRUE);
                Ao_Frame(&s, 1.0f, TRUE);
                most = (s.queued > most) ? s.queued : most;
            }
            AO_EXPECT(st->blocksLeftOut == leftBefore, "a hitch of 100 ms: %u blocks of the catch-up left out", st->blocksLeftOut - leftBefore);
            AO_EXPECT(most < 10 * AO_BLOCK, "after a hitch the queue grew to %u sample frames", most);
            AO_EXPECT(s.maxStep <= sineStep * 1.05f, "after a hitch: a step of %.5f in the stream", s.maxStep);
            AO_EXPECT(s.queued <= 4 * AO_BLOCK, "30 s after a hitch the queue is still %u sample frames long", s.queued);
        }

        /* fast-forward: the game runs five frames in the device's time of one, for 5 s, then back */
        {
            u32 leftBefore = st->blocksLeftOut, starvedBefore = s.starved;
            u64 heardBefore, outBefore = st->framesOut;
            float stepFast = sineStep * SPEEDUP_SCALE;
            double t;
            s.maxStep = 0.0f;
            Ao_Play(&s, s.now + AO_BLOCK, TRUE);
            t = s.now;
            heardBefore = s.heard;
            for (int k = 0; k < 300 * (int)SPEEDUP_SCALE; k++) {
                Ao_Play(&s, t + k * (double)AO_BLOCK / SPEEDUP_SCALE, TRUE);
                Ao_Frame(&s, SPEEDUP_SCALE, TRUE);
            }
            AO_EXPECT(s.starved == starvedBefore && st->blocksLeftOut == leftBefore, "5 s of fast-forward: the device ran short %u times, %u blocks left out",
                      s.starved - starvedBefore, st->blocksLeftOut - leftBefore);
            AO_EXPECT(fabs((double)(st->framesOut - outBefore) - 300.0 * AO_BLOCK) <= 300.0 * AO_BLOCK * 0.01,
                      "5 s of fast-forward gave %llu sample frames of sound for %d of the device's", (unsigned long long)(st->framesOut - outBefore),
                      300 * AO_BLOCK);
            /* the average is placed on whole input samples: up to half a sample off, 10 % of a step at 5x */
            AO_EXPECT(s.maxStep <= stepFast * 1.15f && s.maxStep >= stepFast * 0.6f,
                      "fast-forward: largest step %.5f, a sine five times as high has %.5f (sound at the game's speed, without a jump)", s.maxStep, stepFast);
            (void)heardBefore;
            /* and back to speed 1 */
            s.maxStep = 0.0f;
            t = s.now;
            for (int k = 0; k < 600; k++) {
                Ao_Play(&s, t + (k + 1) * (double)AO_BLOCK, TRUE);
                Ao_Frame(&s, 1.0f, TRUE);
            }
            AO_EXPECT(s.starved == starvedBefore && st->blocksLeftOut == leftBefore, "after fast-forward: the device ran short %u times, %u blocks left out",
                      s.starved - starvedBefore, st->blocksLeftOut - leftBefore);
            AO_EXPECT(s.maxStep <= stepFast * 1.15f, "leaving fast-forward: a step of %.5f in the stream", s.maxStep);
        }
        AudioOut_Init(AO_RATE, AO_BLOCK);
    }

    /* 2. the hold (pause, overlay menu): through the mixer */
    {
        static float held[R4_RATE * 2 * 2];
        const u32 F = R4_RATE / 60; /* sample frames a game frame */
        u32 heldCount;
        float alone, during, before, after;
        u32 clockAtHold, clockHeld;
        int tone, note;

        /* 2a. fade, not cut: one held note of a looping game instrument (voice 644, sample_169)
           through the game's sequencer, so the level is steady and a cut cannot hide in the music */
        {
            static float pre[R4_RATE * 2];
            u32 preCount;
            float level, steady = 0.0f, worst = 0.0f;
            ModAudioCueDef def;
            char err[256] = "";
            JsonValue *song = Json_Parse("{\"voices\": [{\"voice\": 644}], \"tracks\": [\"t\"],"
                                         " \"data\": [\":t\", \"TEMPO 75\", \"VOICE 0\", \"VOL 127\", \"PAN 64\", \"N96 48 127\", \"W96\", \"FINE\"]}");
            ModAudio_DefaultCueDef(&def);
            AO_EXPECT(song != NULL && ModAudio_RegisterSequence(-1, "the AUDIOOUT check", "file.audioout.note", song, NULL, NULL, &def, err, sizeof(err)) == 1,
                      "the held note did not register: %s", err);
            Json_Free(song);
            note = ModAudio_FindCue("file.audioout.note");
            R4_Quiet();
            if (note != MOD_AUDIO_NO_CUE) {
                ModAudio_Play(note, NULL);
            }
            R4_Run(20, FALSE);
            R4_Capture(20);
            preCount = sR4Count;
            memcpy(pre, sR4Buf, preCount * sizeof(float));
            level = R4_Rms(0, (int)(preCount / 2), 0);
            for (u32 n = 1; n < preCount / 2; n++) {
                float d = fabsf(pre[n * 2] - pre[(n - 1) * 2]);
                steady = (d > steady) ? d : steady;
            }
            heldCount = 0;
            Platform_SetAudioCapture(held, ARRAY_COUNT(held), &heldCount);
            m4aSoundSetFrozen(TRUE);
            R4_Run(30, FALSE);
            m4aSoundSetFrozen(FALSE);
            R4_Run(20, FALSE);
            Platform_SetAudioCapture(NULL, 0, NULL);
            sR4Count = heldCount;
            memcpy(sR4Buf, held, heldCount * sizeof(float));
            for (u32 n = 0; n < heldCount / 2; n++) {
                float d = fabsf(held[n * 2] - ((n == 0) ? pre[preCount - 2] : held[(n - 1) * 2]));
                worst = ((n < 2 * F || (n >= 29 * F && n < 33 * F)) && d > worst) ? d : worst;
            }
            AO_EXPECT(level > 1e-3f, "the held note is silent (level %.6f)", level);
            AO_EXPECT(R4_Rms(0, R4_RATE / 500, 0) >= level * 0.5f && R4_Rms(2 * F, 30 * F, 0) < level * 0.001f,
                      "the hold does not fade the note out over a frame: %.5f in its first 2 ms, %.6f once held (the note is at %.5f)",
                      R4_Rms(0, R4_RATE / 500, 0), R4_Rms(2 * F, 30 * F, 0), level);
            AO_EXPECT(R4_Rms(30 * F, 30 * F + R4_RATE / 500, 0) <= level * 0.5f && R4_Rms(32 * F, 50 * F, 0) >= level * 0.7f,
                      "the end of the hold does not fade the note back in over a frame: %.5f in its first 2 ms, %.5f after (the note is at %.5f)",
                      R4_Rms(30 * F, 30 * F + R4_RATE / 500, 0), R4_Rms(32 * F, 50 * F, 0), level);
            AO_EXPECT(worst <= steady * 1.1f, "a step of %.5f where the hold begins or ends; the note's own largest is %.5f", worst, steady);
            R4_Quiet();
            if (note != MOD_AUDIO_NO_CUE) {
                ModAudio_Unregister(-1, note);
            }
        }

        /* 2b. music, a sample voice (the kind a mod's sound is) and a menu cue */
        R4_CaptureGameCue(SE_SELECT, 30);
        alone = R4_Rms(0, (int)(sR4Count / 2), 0);
        {
            const u32 frames = R4_RATE * 3;
            size_t size = 44 + frames * 2;
            u8 *wav = malloc(size);
            ModAudioCueDef def;
            char err[256] = "";
            memcpy(wav, "RIFF", 4);
            *(u32 *)(wav + 4) = (u32)(size - 8);
            memcpy(wav + 8, "WAVEfmt ", 8);
            *(u32 *)(wav + 16) = 16;
            *(u16 *)(wav + 20) = 1;
            *(u16 *)(wav + 22) = 1;
            *(u32 *)(wav + 24) = R4_RATE;
            *(u32 *)(wav + 28) = R4_RATE * 2;
            *(u16 *)(wav + 32) = 2;
            *(u16 *)(wav + 34) = 16;
            memcpy(wav + 36, "data", 4);
            *(u32 *)(wav + 40) = frames * 2;
            for (u32 i = 0; i < frames; i++) {
                *(s16 *)(wav + 44 + i * 2) = (s16)(8000.0 * sin(2.0 * M_PI * 660.0 * i / R4_RATE));
            }
            ModAudio_DefaultCueDef(&def);
            AO_EXPECT(ModAudio_RegisterData(-1, "the AUDIOOUT check", "file.audioout.tone", wav, size, "tone.wav", &def, err, sizeof(err)) == 1,
                      "the generated tone did not register: %s", err);
            tone = ModAudio_FindCue("file.audioout.tone");
        }
        R4_Quiet();
        m4aSongNumStart(MUS_CYBER_TRACK__ACT_1);
        if (tone != MOD_AUDIO_NO_CUE) {
            ModAudio_Play(tone, NULL);
        }
        R4_Run(90, FALSE);
        R4_Capture(30);
        before = R4_Rms(0, (int)(sR4Count / 2), 0);
        clockAtHold = gMPlayInfo_BGM.clock;

        /* held for 60 frames; the menu cue starts 20 frames in; then 30 frames after the hold ends */
        heldCount = 0;
        Platform_SetAudioCapture(held, ARRAY_COUNT(held), &heldCount);
        m4aSoundSetFrozen(TRUE);
        R4_Run(20, FALSE);
        m4aSongNumStart(SE_SELECT);
        R4_Run(40, FALSE);
        clockHeld = gMPlayInfo_BGM.clock;
        m4aSoundSetFrozen(FALSE);
        R4_Run(30, FALSE);
        Platform_SetAudioCapture(NULL, 0, NULL);

        AO_EXPECT(heldCount == 90u * F * 2, "the hold: %u samples for 90 frames (frames lost)", heldCount);
        AO_EXPECT(clockHeld == clockAtHold, "the music player moved while held (clock %u -> %u)", clockAtHold, clockHeld);
        {
            sR4Count = heldCount;
            memcpy(sR4Buf, held, heldCount * sizeof(float));
            float quiet = R4_Rms(5 * F, 20 * F, 0);
            during = R4_Rms(20 * F, 50 * F, 0);
            after = R4_Rms(75 * F, 90 * F, 0);
            AO_EXPECT(before > 1e-3f && quiet < before * 0.001f, "held: level %.6f (music and the sample voice were %.5f)", quiet, before);
            AO_EXPECT(alone > 1e-3f && fabsf(20.0f * log10f(during / alone)) <= 1.0f, "the menu cue during the hold: level %.5f, alone %.5f", during, alone);
            AO_EXPECT(fabsf(20.0f * log10f((after + 1e-9f) / before)) <= 3.0f, "after the hold: level %.5f, before it %.5f", after, before);
        }
        AO_EXPECT(gMPlayInfo_BGM.clock > clockHeld, "the music did not go on after the hold");
        R4_Quiet();
        if (tone != MOD_AUDIO_NO_CUE) {
            ModAudio_Unregister(-1, tone);
        }
    }

    gUserSettings = kept;
    printf(ok ? "[AUDIOOUT] PASS\n" : "[AUDIOOUT] FAIL\n");
#undef AO_EXPECT
    return ok;
}

static bool32 RunHeadlessSoundFiles(void)
{
    struct SoundMixerState *mixer = SOUND_INFO_PTR;
    ModAudioCueInfo info;
    bool32 ok = TRUE;
    u32 playRate = 0;
    float expected;
    R4Tone t;
    int file = ModAudio_FindCue("file.se.select");
#define FILES_EXPECT(cond, ...)                                                                                                            \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[SOUNDFILES] FAIL: ");                                                                                                 \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    FILES_EXPECT(gSongCount == 829 && SoundStore_SampleCount() > 0 && SoundStore_AudioFileCount() == 1,
                 "%d songs, %d samples, %d songs that are sound files (expected 829, some, 1)", (int)gSongCount, SoundStore_SampleCount(),
                 SoundStore_AudioFileCount());
    /* a song that is a .wav: the game's number plays the file */
    FILES_EXPECT(file != MOD_AUDIO_NO_CUE && ModAudio_GetCueInfo(SE_SELECT, &info) && info.replacedBy == file,
                 "'%s' should be played from its sound file (cue 'file.se.select': %d)", ModAudio_CueName(SE_SELECT), file);
    {
        /* a mod cannot take the name the game's sound file has */
        char err[512] = "";
        u8 *bytes = (u8 *)malloc(4);
        ModAudioCueDef def;
        int r;
        ModAudio_DefaultCueDef(&def);
        r = ModAudio_RegisterData(0, "soundfiles.check", "file.se.select", bytes, 4, "x.wav", &def, err, sizeof(err));
        FILES_EXPECT(r < 0 && strstr(err, "the game's own sound files use that name") != NULL && ModAudio_FindCue("file.se.select") == file,
                     "registering 'file.se.select' as a mod: %d, '%s'", r, err);
    }
    R4_CaptureGameCue(SE_SELECT, 60);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && R4_Near(t.hz, 660.0f, 0.01f) && fabsf(t.seconds - 0.25f) <= 0.02f,
                 "the .wav in place of a song: %.1f Hz for %.3f s, expected 660 Hz for 0.25 s", t.hz, t.seconds);
    /* a sample that is an .ogg: the voice clip's note plays it, at the rate the note asks for */
    R4_Quiet();
    m4aSongNumStart(VOICE__SONIC__WHOA);
    R4_Run(3, FALSE);
    for (int i = 0; i < mixer->numChans; i++) {
        const struct MixerSource *chan = &mixer->chans[i];
        if ((chan->status & 0xC7) != 0 && chan->wav != NULL) {
            const struct WaveData *wave = chan->wav;
            playRate = chan->data.sound.freq;
            FILES_EXPECT(SoundStore_SampleIndex(wave) >= 0 && wave->freq == 44100u * 1024u,
                         "the voice clip's sample is not the .ogg (pitch value %u, expected %u)", (unsigned)wave->freq, 44100u * 1024u);
        }
    }
    FILES_EXPECT(playRate >= 2000, "the voice clip plays no sample");
    expected = 1000.0f * (float)playRate / 44100.0f;
    R4_CaptureGameCue(VOICE__SONIC__WHOA, 60);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && R4_Near(t.hz, expected, 0.02f), "the .ogg in place of a sample: %.1f Hz, expected %.1f", t.hz, expected);
    /* everything else is the extracted files: a song the sequencer plays still sounds */
    R4_CaptureGameCue(SE_RING_OLD_2, 45);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && t.peak > 0.01f, "the ring sound is silent (peak %.5f)", t.peak);
    R4_Quiet();
#undef FILES_EXPECT
    if (ok) {
        printf("[SOUNDFILES] PASS (829 songs from files; a .wav in place of a song, an .ogg in place of a sample)\n");
    }
    return ok;
}

static bool32 Char3CReadStorage(const char *key, double fallback)
{
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/char3c.test.json");
    JsonValue *root = Json_ParseFile(path);
    double v = Json_GetNumber(root, key, fallback);
    Json_Free(root);
    return v;
}

static bool32 Char3CStorageBool(const char *key)
{
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/char3c.test.json");
    JsonValue *root = Json_ParseFile(path);
    bool32 v = Json_GetBool(root, key, FALSE);
    Json_Free(root);
    return v;
}

static bool32 Char3C_InstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/char_3c_test", CHARS3C_MOD_DIR); }
static void Char3C_RemoveFiles(void) { ModLoader_RemoveFixtureMod(CHARS3C_MOD_DIR); }

static int RunHeadlessChar3CStep(int frame, u16 *outKeys)
{
    static int sPhase = 0;
    static int sTimer = 0;
    static int sHybridId = -1;
    static int sLuaStateId = -1;
    static int sTankId = -1;
    static s32 sTankMaxSpeed = 0;
    static s32 sVanillaMaxSpeed = 0;
    static s32 sStartX = 0;
    static s32 sStartY = 0;
    static bool8 sSawHoverTicks = FALSE;
    static bool8 sSawAttackbox = FALSE;
    static bool8 sSawEnemies = FALSE;
    static bool8 sSawMoveCollide = FALSE;
    static bool8 sSawStatesApi = FALSE;
    static bool8 sFailed = FALSE;
    static int sDasherId = -1;
    static Char3CSpindash sDash;
    static Char3CSpindash sVanillaDash;
    static MapEntity sMe;
    Player *p = &gPlayers[PLAYER_1];
    bool32 ok = TRUE;

    if (frame > 20000) {
        printf("[CHARS3C_TEST] FAIL: timed out in phase %d\n", sPhase);
        return 0;
    }
    if (sPhase == 99) {
        ModLoader_RemoveFixtureMod(CHARS3C_MOD_DIR);
        return 0;
    }
    sTimer++;

    switch (sPhase) {
        case 0: /* install the fixture and wait for the stage to hand over control */
            if (frame == 0) {
                remove("mod_data/char3c.test.json");
                remove("mod_data/char3c.test.save");
                if (!Char3C_InstallFiles() || !Check_ApplyOnly("char3c.test")) {
                    printf("[CHARS3C_TEST] FAIL: could not install the fixture mod from tests/mods (run from the repository root)\n");
                    return 0;
                }
                sHybridId = ModChar_Find(CHARS3C_HYBRID);
                sLuaStateId = ModChar_Find(CHARS3C_LUASTATE);
                sTankId = ModChar_Find(CHARS3C_TANK);
                CHARS3C_CHECK(sHybridId >= NUM_CHARACTERS && sLuaStateId >= NUM_CHARACTERS && sTankId >= NUM_CHARACTERS,
                              "fixture characters not registered (hybrid=%d luastate=%d tank=%d)", sHybridId, sLuaStateId, sTankId);
                if (!ok) {
                    return 0;
                }
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f);
                ModChar_SetPlayerChar(PLAYER_1, sHybridId);
                return -1;
            }
            if (gInGameplayStage && !(p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                CHARS3C_CHECK(ModChar_GetPlayerChar(p) == sHybridId, "player is not char3c.hybrid");
                sStartX = p->qWorldX;
                sStartY = p->qWorldY;
                sPhase = 1;
                sTimer = 0;
            }
            break;

        case 1: /* (a) composed vanilla move: jump into the air; jump stays held, as the glide needs it */
            *outKeys = A_BUTTON;
            if (sTimer > 3 && (p->moveState & MOVESTATE_IN_AIR)) {
                sPhase = 2;
                sTimer = 0;
            } else if (sTimer > 600) {
                CHARS3C_CHECK(FALSE, "the player never jumped for the air attack");
                sPhase = 99;
            }
            break;
        case 2: /* press attack in the air -> the hybrid's attack_air 'knuckles.glide' */
            *outKeys = ((sTimer % 12) < 3) ? (A_BUTTON | B_BUTTON) : A_BUTTON;
            if (sTimer > 2) {
                const char *name = ModPlayerState_ActiveName(p);
                /* ActiveName reports the engine-state alias of the move the registry entered */
                if (name != NULL && strncmp(name, "knuckles_glide", 14) == 0) {
                    sPhase = 3;
                    sTimer = 0;
                    break;
                }
            }
            if (sTimer > 300) {
                const char *name = ModPlayerState_ActiveName(p);
                CHARS3C_CHECK(FALSE, "air attack never entered knuckles.glide (state '%s')", name ? name : "<null>");
                sPhase = 99;
            }
            break;
        case 3: /* glide for a moment with jump held, then let go and wait for the landing */
            if (sTimer <= 10) {
                *outKeys = A_BUTTON;
            }
            if (sTimer == 8) {
                const char *name = ModPlayerState_ActiveName(p);
                CHARS3C_CHECK(name != NULL && strcmp(name, "knuckles_glide_update") == 0 && p->qSpeedAirX != 0,
                              "the glide did not last while jump was held (state '%s')", name ? name : "<null>");
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("chars3c_glide.png");
                }
            }
            if (sTimer > 12 && !(p->moveState & MOVESTATE_IN_AIR)) {
                sPhase = 4;
                sTimer = 0;
            } else if (sTimer > 900) {
                CHARS3C_CHECK(FALSE, "player never landed after knuckles.glide");
                sPhase = 99;
            }
            break;
        case 4: /* jump again */
            if ((sTimer % 12) < 3) {
                *outKeys = A_BUTTON;
            }
            if (sTimer > 3 && (p->moveState & MOVESTATE_IN_AIR)) {
                sPhase = 5;
                sTimer = 0;
            } else if (sTimer > 600) {
                CHARS3C_CHECK(FALSE, "the player never jumped for the air jump");
                sPhase = 99;
            }
            break;
        case 5: /* press jump again in the air -> the hybrid's jump_air 'tails.fly' */
            if ((sTimer % 12) < 3) {
                *outKeys = A_BUTTON;
            }
            if (sTimer > 2) {
                const char *name = ModPlayerState_ActiveName(p);
                if (name != NULL && strncmp(name, "tails_fly", 9) == 0) {
                    sPhase = 6;
                    sTimer = 0;
                    break;
                }
            }
            if (sTimer > 300) {
                const char *name = ModPlayerState_ActiveName(p);
                CHARS3C_CHECK(FALSE, "air jump never entered tails.fly (state '%s')", name ? name : "<null>");
                sPhase = 99;
            }
            break;
        case 6: /* land, then switch to the Lua-state character */
            if (sTimer == 8) {
                const char *name = ModPlayerState_ActiveName(p);
                CHARS3C_CHECK(name != NULL && strcmp(name, "tails_fly_update") == 0, "the flight ended at once (state '%s')",
                              name ? name : "<null>");
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("chars3c_fly.png");
                }
            }
            if (sTimer > 2 && !(p->moveState & MOVESTATE_IN_AIR)) {
                ModChar_SetPlayerChar(PLAYER_1, sLuaStateId);
                sPhase = 7;
                sTimer = 0;
            } else if (sTimer > 900) {
                CHARS3C_CHECK(FALSE, "player never landed after tails.fly");
                sPhase = 99;
            }
            break;
        case 7: /* (b) press attack on the ground -> the Lua state char3c.hover_attack */
            if ((sTimer % 12) < 3) {
                *outKeys = B_BUTTON;
            }
            if (sTimer > 2) {
                const char *name = ModPlayerState_ActiveName(p);
                if (name != NULL && strcmp(name, "char3c.hover_attack") == 0) {
                    if (sHeadlessRender) {
                        DumpHeadlessNamedPng("chars3c_hover.png");
                    }
                    sPhase = 8;
                    sTimer = 0;
                    break;
                }
            }
            if (sTimer > 300) {
                const char *name = ModPlayerState_ActiveName(p);
                CHARS3C_CHECK(FALSE, "ground attack never entered char3c.hover_attack (state '%s')", name ? name : "<null>");
                sPhase = 99;
            }
            break;
        case 8: /* the hover state runs in place; its attackbox must kill a buzzer next to the player */
        {
            u16 rx, ry;
            if (sTimer == 1) {
                /* an enemy in front of the player: inside the hover state's attackbox (which reaches
                 * 44px ahead) but clear of the player's body, which the enemy's own attack box would hurt */
                s32 ex = I(p->qWorldX) + ((p->moveState & MOVESTATE_FACING_LEFT) ? -32 : 32);
                s32 ey = I(p->qWorldY);
                memset(&sMe, 0, sizeof(sMe));
                rx = (u16)(ex / CAM_REGION_WIDTH);
                ry = (u16)(ey / CAM_REGION_WIDTH);
                sMe.x = (u8)((ex % CAM_REGION_WIDTH) / TILE_WIDTH);
                sMe.y = (u8)((ey % CAM_REGION_WIDTH) / TILE_WIDTH);
                CreateEntity_Buzzer(&sMe, rx, ry, 0);
            }
            if (sTimer == 3) {
                sSawHoverTicks = Char3CReadStorage("hover_ticks", 0) >= 1.0;
                sSawAttackbox = Char3CStorageBool("attackbox_ok");
                sSawMoveCollide = Char3CStorageBool("move_collide_ok");
                sSawStatesApi = Char3CStorageBool("states_api_ok");
            }
            if (sTimer >= 3) {
                sSawEnemies = Char3CReadStorage("enemies_defeated", 0) >= 1.0;
            }
            if ((sSawEnemies && sTimer > 20) || sTimer >= 240) {
                CHARS3C_CHECK(sSawHoverTicks, "the hover state's on_update never ran (hover_ticks)");
                CHARS3C_CHECK(sSawAttackbox, "the hover state's attackbox (slot 2) was never >= 40x24");
                CHARS3C_CHECK(sSawMoveCollide, "player:move_and_collide never ran");
                CHARS3C_CHECK(sSawStatesApi, "sa3.player_states()/moves()/list()/get() failed in the fixture");
                CHARS3C_CHECK(sSawEnemies, "the attackbox never defeated the enemy (enemies_defeated)");
                CHARS3C_CHECK(Char3CReadStorage("hover_exited", 0) == 0.0, "on_exit ran while the hover state was still active");
                {
                    const char *name = ModPlayerState_ActiveName(p);
                    CHARS3C_CHECK(name != NULL && strcmp(name, "char3c.hover_attack") == 0, "the hover state ended on its own (state '%s')",
                                  name ? name : "<null>");
                }
                if (!ok) {
                    sPhase = 99;
                    break;
                }
                sPhase = 20;
                sTimer = 0;
            }
            break;
        }
        case 20: /* SELECT makes the fixture leave the state with player:set_state("ground"): on_exit runs exactly once */
        {
            const char *name = ModPlayerState_ActiveName(p);
            bool32 inHover = name != NULL && strcmp(name, "char3c.hover_attack") == 0;
            if (inHover) {
                *outKeys = SELECT_BUTTON;
            }
            if (!inHover && sTimer > 2) {
                CHARS3C_CHECK(p->callback != Player_LuaStateTrampoline, "set_state left the player in the Lua trampoline");
                sPhase = 21;
                sTimer = 0;
            } else if (sTimer > 120) {
                CHARS3C_CHECK(FALSE, "player:set_state('ground') never left the hover state");
                sPhase = 99;
            }
            break;
        }
        case 21: /* a few frames later on_exit must have run once and only once; then re-enter the state */
            if (sTimer == 10) {
                CHARS3C_CHECK(Char3CReadStorage("hover_exited", 0) == 1.0, "on_exit ran %d times on the state exit (expected 1)",
                              (int)Char3CReadStorage("hover_exited", 0));
                if (!ok) {
                    sPhase = 99;
                    break;
                }
            }
            if (sTimer > 10) {
                const char *name = ModPlayerState_ActiveName(p);
                if (((sTimer - 10) % 12) < 3) {
                    *outKeys = B_BUTTON;
                }
                if (name != NULL && strcmp(name, "char3c.hover_attack") == 0) {
                    /* on to (c): the movement-replacement character, from where the stage began */
                    sTankId = ModChar_Find(CHARS3C_TANK);
                    ModChar_SetPlayerChar(PLAYER_1, sTankId);
                    p->qWorldX = sStartX;
                    p->qWorldY = sStartY;
                    p->qSpeedGround = 0;
                    p->qSpeedAirX = 0;
                    p->qSpeedAirY = 0;
                    p->callback = Player_8005380;
                    sPhase = 10;
                    sTimer = 0;
                } else if (sTimer > 300) {
                    CHARS3C_CHECK(FALSE, "the hover state could not be entered a second time (state '%s')", name ? name : "<null>");
                    sPhase = 99;
                }
            }
            break;
        case 10: /* (c) movement replacement: hold right, speed must lock to exactly 3.0 px/frame */
            if (sTimer >= 4 && sTimer <= 90) {
                *outKeys = DPAD_RIGHT;
                s32 speed = (p->moveState & MOVESTATE_IN_AIR) ? p->qSpeedAirX : p->qSpeedGround;
                if (ABS(speed) > sTankMaxSpeed) {
                    sTankMaxSpeed = ABS(speed);
                }
            }
            if (sTimer == 10) {
                CHARS3C_CHECK(ModChar_GetForPlayer(p) == ModChar_Get(sTankId), "player is not char3c.tank during the run");
            }
            if (sTimer == 90) {
                CHARS3C_CHECK(sTankMaxSpeed == (s32)Q(3.0), "tank ground speed peaked at %d (expected exactly Q(3))", (int)sTankMaxSpeed);
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("chars3c_tank.png");
                }
                ModChar_SetPlayerChar(PLAYER_1, CHARACTER_SONIC);
                p->qWorldX = sStartX;
                p->qWorldY = sStartY;
                p->qSpeedGround = 0;
                p->qSpeedAirX = 0;
                p->qSpeedAirY = 0;
                p->callback = Player_8005380;
                sPhase = 11;
                sTimer = 0;
            }
            break;
        case 11: /* switch to vanilla Sonic and prove the vanilla solver ramps differently */
            if (sTimer >= 4 && sTimer <= 150) {
                *outKeys = DPAD_RIGHT;
                s32 speed = (p->moveState & MOVESTATE_IN_AIR) ? p->qSpeedAirX : p->qSpeedGround;
                if (ABS(speed) > sVanillaMaxSpeed) {
                    sVanillaMaxSpeed = ABS(speed);
                }
            }
            if (sTimer == 150) {
                CHARS3C_CHECK(sVanillaMaxSpeed > (s32)Q(3.0), "vanilla Sonic only reached speed %d; the vanilla solver did not run",
                              (int)sVanillaMaxSpeed);
                sDasherId = ModChar_Find(CHARS3C_DASHER);
                CHARS3C_CHECK(sDasherId >= NUM_CHARACTERS, "char3c.dasher not registered (id %d)", sDasherId);
                if (!ok) {
                    sPhase = 99;
                    break;
                }
                ModChar_SetPlayerChar(PLAYER_1, sDasherId);
                p->qWorldX = sStartX;
                p->qWorldY = sStartY;
                p->qSpeedGround = 0;
                p->qSpeedAirX = 0;
                p->qSpeedAirY = 0;
                p->moveState &= ~MOVESTATE_FACING_LEFT;
                p->callback = Player_8005380;
                sPhase = 12;
                sTimer = 0;
            }
            break;
        case 12: /* spin dash and roll physics fields: char3c.dasher overrides all of them */
        {
            int r = Char3CSpindashStep(p, &sDash, outKeys);
            if (r == 0) {
                CHARS3C_CHECK(FALSE, "char3c.dasher never finished a spin dash (stage %d, state '%s')", sDash.stage,
                              ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "<null>");
                sPhase = 99;
            } else if (r == 1) {
                int level = MIN(sDash.lastVel >> 8, 8);
                CHARS3C_CHECK(sDash.firstVel == Q(3.0) - (Q(3.0) >> 5), "spindash_initial not applied (charge %d)", (int)sDash.firstVel);
                CHARS3C_CHECK(sDash.tapVel == Q(5.0), "spindash_max / spindash_tap_boost not applied (charge after tap %d)",
                              (int)sDash.tapVel);
                CHARS3C_CHECK(sDash.releaseSpeed == (s32)((1.0f + 0.5f * (f32)level) * 256.0f),
                              "spindash_release not applied (level %d, speed %d)", level, (int)sDash.releaseSpeed);
                CHARS3C_CHECK(sDash.rollDelta == 16, "roll_friction not applied (lost %d on the first rolling frame)", (int)sDash.rollDelta);
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("chars3c_spindash.png");
                }
                ModChar_SetPlayerChar(PLAYER_1, CHARACTER_SONIC);
                p->qWorldX = sStartX;
                p->qWorldY = sStartY;
                p->qSpeedGround = 0;
                p->qSpeedAirX = 0;
                p->qSpeedAirY = 0;
                p->moveState &= ~MOVESTATE_FACING_LEFT;
                p->callback = Player_8005380;
                sPhase = 13;
                sTimer = 0;
            }
            break;
        }
        case 13: /* the same inputs as vanilla Sonic give the original numbers */
        {
            int r = Char3CSpindashStep(p, &sVanillaDash, outKeys);
            if (r == 0) {
                CHARS3C_CHECK(FALSE, "vanilla Sonic never finished a spin dash (stage %d, state '%s')", sVanillaDash.stage,
                              ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "<null>");
                sPhase = 99;
            } else if (r == 1) {
                int level = MIN(sVanillaDash.lastVel >> 8, 8);
                CHARS3C_CHECK(sVanillaDash.firstVel == Q(2.0) - (Q(2.0) >> 5), "vanilla spin dash starts at charge %d",
                              (int)sVanillaDash.firstVel);
                CHARS3C_CHECK(sVanillaDash.tapVel == Q(8.0), "vanilla spin dash charge after a tap is %d", (int)sVanillaDash.tapVel);
                CHARS3C_CHECK(sVanillaDash.releaseSpeed == (s32)((6.0f + 0.375f * (f32)level) * 256.0f),
                              "vanilla spin dash release (level %d) gave speed %d", level, (int)sVanillaDash.releaseSpeed);
                CHARS3C_CHECK(sVanillaDash.rollDelta == 8, "vanilla roll lost %d on the first rolling frame", (int)sVanillaDash.rollDelta);
                CHARS3C_CHECK(sVanillaDash.releaseSpeed > sDash.releaseSpeed, "the override did not change the release speed");
                CHARS3C_CHECK(Char3CCheckVanillaBindings(p), "the vanilla characters' move bindings differ from the original game");
                /* the fixture goes as a user's mod does (files out, reload with no stage running): nothing of it is left */
                Char3C_RemoveFiles();
                Check_ApplyOnly(NULL);
                CHARS3C_CHECK(ModChar_Find(CHARS3C_HYBRID) < 0 && ModChar_Find(CHARS3C_LUASTATE) < 0 && ModChar_Find(CHARS3C_TANK) < 0
                                  && ModChar_Find(CHARS3C_DASHER) < 0 && ModChar_GetCount() == NUM_CHARACTERS,
                              "a fixture character outlived a reload without the mod (roster %d)", ModChar_GetCount());
                CHARS3C_CHECK(!ModPlayerState_CanResolve("char3c.hover_attack") && ModLua_FindMod("char3c.test") < 0,
                              "the fixture's Lua state or Lua side outlived a reload without the mod");
                CHARS3C_CHECK(ModChar_GetForPlayer(p) == ModChar_Get(CHARACTER_SONIC) && p->callback != Player_LuaStateTrampoline,
                              "after a reload without the mod the player is on a mod character or in the Lua trampoline");
                {
                    long growth = 0;
                    if (!Check_SecondCycleKeepsMemory("CHARS3C_TEST", "char3c.test", Char3C_InstallFiles, Char3C_RemoveFiles, &growth)) {
                        ok = FALSE;
                    }
                }
                ok = ok && !sFailed;
                if (ok) {
                    printf("[CHARS3C_TEST] PASS (moves=OK, lua_state=OK, attackbox=OK, reload_without=clean, tank_speed=%d, sonic_speed=%d, "
                           "spindash=%d/%d)\n",
                           (int)sTankMaxSpeed, (int)sVanillaMaxSpeed, (int)sDash.releaseSpeed, (int)sVanillaDash.releaseSpeed);
                }
                return ok ? 1 : 0;
            }
            break;
        }
    }
    if (!ok) {
        sFailed = TRUE;
    }
    return -1;
}

/*
 * HEADLESS_TEST_CHARSEL=1: opens the story character select, picks the example mod's custom
 * character with the R button, confirms player and partner with real button presses and
 * checks that the stage that follows is played as the custom character.
 */
static int RunHeadlessCharSelectStep(int frame, u16 *outKeys)
{
    static int sPhase = 0;
    static int sTimer = 0;
    static int sRosterId = -1;
    static int sStageFrames = 0;
    static bool32 sOk = TRUE;
    bool32 ok = TRUE;
    int highlighted = -1;
    int slot = ModChar_SelectActiveSlot(&highlighted);

    if (frame > 6000) {
        printf("[CHARSEL_TEST] FAIL: timed out in phase %d\n", sPhase);
        LuaGateRestoreEnabled();
        return 0;
    }
    sTimer++;
    switch (sPhase) {
        case 0:
            if (frame == 0) {
                if (!LuaGateSetEnabled(TRUE) || (sRosterId = ModChar_Find(CHAR_TEST_ID)) < NUM_CHARACTERS) {
                    printf("[CHARSEL_TEST] FAIL: example mod character not registered\n");
                    LuaGateRestoreEnabled();
                    return 0;
                }
            }
            if (frame == 30) {
                TasksDestroyAll();
                PAUSE_BACKGROUNDS_QUEUE();
                gBgSpritesCount = 0;
                PAUSE_GRAPHICS_QUEUE();
                gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
                gStageData.playerIndex = PLAYER_1;
                LOADED_SAVE->unlockedCharacters = 0x1F; /* any partner the wheel starts on can be confirmed */
                CreateCharacterSelect(CSCI_STORY_SINGLE);
                sPhase = 1;
                sTimer = 0;
            }
            break;
        case 1: /* player wheel idle on Sonic: R picks the custom character */
            if (slot == CS_CHARID_PLAYER && sTimer > 20) {
                CHAR_TEST_CHECK(highlighted == CHARACTER_SONIC, "wheel starts on character %d", highlighted);
                CHAR_TEST_CHECK(ModChar_SelectGetPick(CS_CHARID_PLAYER) == -1, "a pick is set before any input");
                *outKeys = R_BUTTON;
                sOk = sOk && ok;
                sPhase = 2;
                sTimer = 0;
            }
            break;
        case 2:
            if (sTimer == 4) {
                CHAR_TEST_CHECK(ModChar_SelectGetPick(CS_CHARID_PLAYER) == sRosterId, "R did not pick the custom character (pick %d)",
                                ModChar_SelectGetPick(CS_CHARID_PLAYER));
                *outKeys = L_BUTTON; /* and L goes back to the ROM character */
            } else if (sTimer == 8) {
                CHAR_TEST_CHECK(ModChar_SelectGetPick(CS_CHARID_PLAYER) == -1, "L did not return to the ROM character");
                *outKeys = R_BUTTON;
            } else if (sTimer == 12) {
                CHAR_TEST_CHECK(ModChar_SelectGetPick(CS_CHARID_PLAYER) == sRosterId, "second R did not pick the custom character");
                bool hud = ComposeHudOverlay();
                int panelPixels = CountHudPixels((u16)(UI_DRAW_RGB(16, 24, 64) | UI_DRAW_OPAQUE));
                int bodyPixels = CountHudPixels((u16)(UI_DRAW_RGB(40, 96, 216) | UI_DRAW_OPAQUE));
                CHAR_TEST_CHECK(hud && panelPixels > 500, "roster strip not drawn (%d pixels)", panelPixels);
                CHAR_TEST_CHECK(bodyPixels > 60, "custom character preview not drawn (%d pixels)", bodyPixels);
                if (sHeadlessRender) {
                    DumpHeadlessNamedPng("charsel_test.png");
                }
            } else if (sTimer == 16) {
                *outKeys = A_BUTTON; /* confirm the player */
                sPhase = 3;
                sTimer = 0;
            }
            sOk = sOk && ok;
            break;
        case 3: /* partner wheel idle: confirm whoever it starts on */
            if (slot == CS_CHARID_PARTNER && sTimer > 20) {
                CHAR_TEST_CHECK(ModChar_SelectGetPick(CS_CHARID_PLAYER) == sRosterId, "player pick lost while choosing the partner");
                CHAR_TEST_CHECK(highlighted != CHARACTER_SONIC, "partner wheel starts on the player's character");
                *outKeys = A_BUTTON;
                sOk = sOk && ok;
                sPhase = 4;
                sTimer = 0;
            }
            break;
        case 4: /* confirmation screens: keep pressing A until a stage runs */
            if ((sTimer % 30) == 0) {
                *outKeys = A_BUTTON;
            }
            if (gInGameplayStage && slot < 0) {
                if (++sStageFrames >= 180) {
                    Player *p = &gPlayers[gStageData.playerIndex];
                    const ModCharDef *info = ModChar_Get(sRosterId);
                    Sprite2 *s = &p->spriteInfoBody->s;
                    CHAR_TEST_CHECK(ModChar_GetPlayerChar(p) == sRosterId && p->charFlags.character == (u8)sRosterId,
                                    "stage started as roster %d / engine character %d", ModChar_GetPlayerChar(p), p->charFlags.character);
                    CHAR_TEST_CHECK(s->anim >= info->animBase && s->anim < info->animBase + SA3_CHARANIM_COUNT,
                                    "player sprite uses anim %d, outside the character's block at %d", s->anim, info->animBase);
                    Player *partner = &gPlayers[p->charFlags.partnerIndex];
                    CHAR_TEST_CHECK(ModChar_GetPlayerChar(partner) == CHARACTER_TAILS && partner->charFlags.character < NUM_CHARACTERS,
                                    "partner was given wrong character (%d)", partner->charFlags.character);
                    if (sHeadlessRender) {
                        DumpHeadlessNamedPng("charsel_stage.png");
                    }
                    sOk = sOk && ok;
                    int level = gStageData.currentLevel;
                    LuaGateRestoreEnabled();
                    if (sOk) {
                        printf("[CHARSEL_TEST] PASS (picked roster %d with R, launched level %d as '%s', partner character %d)\n", sRosterId, level,
                               CHAR_TEST_ID, partner->charFlags.character);
                    }
                    return sOk ? 1 : 0;
                }
            }
            break;
    }
    return -1;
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
        if (sHeadlessTestAssets && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessAssetsTest();
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestLua) {
            int result = RunHeadlessLuaGateStep(sHeadlessFrameCount);
            if (result >= 0) {
                Settings_Save();
                ModLoader_Shutdown();
                StoreSaveFile();
                CloseSaveFile();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
            }
        }
        if (sHeadlessTestSprites) {
            int result = RunHeadlessSpriteStep(sHeadlessFrameCount);
            if (result >= 0) {
                Settings_Save();
                ModLoader_Shutdown();
                StoreSaveFile();
                CloseSaveFile();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
            }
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
        if (sHeadlessTestChars || sHeadlessTestChars3c || sHeadlessTestCharSel || sHeadlessTestApi || sHeadlessTestAudioSfx || sHeadlessTestAudioStream
            || sHeadlessTestAudioSeq || sHeadlessTestR8) {
            u16 charKeys = 0;
            int result = sHeadlessTestR8 ? RunHeadlessAudioR8Step(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSeq ? RunHeadlessAudioSeqStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioStream ? RunHeadlessAudioStreamStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSfx ? RunHeadlessAudioSfxStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestApi ? RunHeadlessApiStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars ? RunHeadlessCharStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars3c ? RunHeadlessChar3CStep(sHeadlessFrameCount, &charKeys)
                                              : RunHeadlessCharSelectStep(sHeadlessFrameCount, &charKeys);
            REG_KEYINPUT = KEYS_MASK ^ charKeys ^ Platform_GetKeyInput();
            if (result >= 0) {
                Settings_Save();
                ModLoader_Shutdown();
                StoreSaveFile();
                CloseSaveFile();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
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
        if ((sHeadlessTestAudioApi || sHeadlessTestSoundFiles || sHeadlessTestAudio || sHeadlessTestAudioOut) && sHeadlessFrameCount == 30) {
            /* stop the game's own screens so nothing else starts a sound, then run the check */
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
            m4aMPlayAllStop();
            bool32 ok = sHeadlessTestSoundFiles ? RunHeadlessSoundFiles()
                      : sHeadlessTestAudio      ? RunHeadlessAudioFeatures()
                      : sHeadlessTestAudioOut   ? RunHeadlessAudioOut()
                                                : RunHeadlessAudioApi();
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sAudioDumpDir != NULL && AudioDump_Step(sHeadlessFrameCount)) {
            printf("[AUDIO_DUMP] songs %d-%d written to %s\n", sAudioDumpFirst, sAudioDumpLast, sAudioDumpDir);
            Settings_Save();
            ModLoader_Shutdown();
            StoreSaveFile();
            CloseSaveFile();
            RomLoader_Shutdown();
            exit(0);
        }
        VideoConfig_TickCameraZoom();
        Input_TickFrame();
        ModLoader_FireOnFrameUpdate();
        if (sHeadlessRender) {
            bool hasHudOverlay = false;
            DrawFrame(gameImage);
            hasHudOverlay = ComposeHudOverlay();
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
    static double sIdleSoundTime = 0.0;
    static bool sIdleSoundActive = false;

    while (isRunning) {
        bool didStep = false;
        KeyScript_Run();
        ProcessSDLEvents();
        OverlayMenu_PollGamepad(sdlWindow, sdlRenderer, &fullScreenFlags);

        bool wantFastForward
            = !(OverlayMenu_IsOpen() || OverlayMenu_IsEmbeddedCapturingInput() || OverlayMenu_IsPauseConfigOpen())
              && Input_IsFastForwardActive();
        if (wantFastForward != speedUp) {
            speedUp = wantFastForward;
            timeScale = speedUp ? SPEEDUP_SCALE : 1.0;
        }
        // The sound device is never paused and its queue never thrown away (that cut or bunched
        // the menu cues). While the overlay menu is open or the game is paused, what was playing is
        // held silent and the sound engine keeps running, so the menu's own cues are heard.
        m4aSoundSetFrozen(paused || OverlayMenu_IsOpen());

        if (!OverlayMenu_IsOpen() && (!paused || stepOneFrame)) {
            double dt = fixedTimestep / timeScale; // TODO: Fix speedup
            if (sIdleSoundActive) {
                sIdleSoundActive = false;
                if (!headless && !stepOneFrame) {
                    accumulator += sIdleSoundTime;
                }
            }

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
                if (sHeadlessTestChars || sHeadlessTestChars3c || sHeadlessTestCharSel || sHeadlessTestApi || sHeadlessTestAudioSfx || sHeadlessTestAudioStream
            || sHeadlessTestAudioSeq || sHeadlessTestR8) {
            u16 charKeys = 0;
            int result = sHeadlessTestR8 ? RunHeadlessAudioR8Step(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSeq ? RunHeadlessAudioSeqStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioStream ? RunHeadlessAudioStreamStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSfx ? RunHeadlessAudioSfxStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestApi ? RunHeadlessApiStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars ? RunHeadlessCharStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars3c ? RunHeadlessChar3CStep(sHeadlessFrameCount, &charKeys)
                                              : RunHeadlessCharSelectStep(sHeadlessFrameCount, &charKeys);
            REG_KEYINPUT = KEYS_MASK ^ charKeys ^ Platform_GetKeyInput();
            if (result >= 0) {
                Settings_Save();
                ModLoader_Shutdown();
                StoreSaveFile();
                CloseSaveFile();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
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
            // The game is not stepped, the sound engine is: one frame of sound per 1/60 s.
            // The part of a frame's time not yet used is carried over when the game stops and
            // starts again (sIdleSoundTime), so opening and closing the menu loses no sound time.
            double now = (double)SDL_GetPerformanceCounter();
            if (!sIdleSoundActive) {
                sIdleSoundActive = true;
                sIdleSoundTime = headless ? 0.0 : accumulator;
            }
            double elapsed = (now - lastGameTime) / (double)SDL_GetPerformanceFrequency();
            if (elapsed > fixedTimestep * 5) {
                elapsed = fixedTimestep * 5;
            }
            sIdleSoundTime += headless ? fixedTimestep : elapsed;
            while (sIdleSoundTime >= fixedTimestep) {
                sIdleSoundTime -= fixedTimestep;
                m4aSoundMain();
                m4aSoundVSync();
            }
            lastGameTime = now;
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

            if (sKeyScriptShot[0] != '\0' && !shouldDumpWindowPng) {
                shouldDumpWindowPng = true;
                snprintf(windowPngPath, sizeof(windowPngPath), "%s", sKeyScriptShot);
                sKeyScriptShot[0] = '\0';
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

        if (videoScaleChanged) {
            SDL_SetWindowSize(sdlWindow, gBaseDisplayWidth * videoScale, gBaseDisplayHeight * videoScale);
            videoScaleChanged = false;
        }

        SDL_RenderPresent(sdlRenderer);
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
    static float out[AUDIO_OUT_MAX_OUT * 2];
    if (headless || sAudioDevice == 0) {
        return;
    }
    // Stereo float: 8 bytes a sample frame. The output stage (audio_out.c) keeps the queue near its
    // target length and plays fast-forward at the game's speed; nothing is cleared or skipped here.
    u32 queued = SDL_GetQueuedAudioSize(sAudioDevice) / 8;
    if (sKeyScriptCount > 0) {
        /* with a key script: a line per second on how the queue is doing, for the recording's log */
        static u32 sLogMin = 0xFFFFFFFF, sLogMax = 0, sLogNext = 0;
        u32 nowMs = SDL_GetTicks();
        sLogMin = queued < sLogMin ? queued : sLogMin;
        sLogMax = queued > sLogMax ? queued : sLogMax;
        if (nowMs >= sLogNext) {
            const struct AudioOutStats *st = AudioOut_GetStats();
            printf("[AUDIO_OUT] t=%u ms queue %u..%u frames, ran dry %u times, left out %u, adjusted %u blocks, speed %s\n",
                   nowMs - sKeyScriptStart, sLogMin, sLogMax, st->underruns, st->blocksLeftOut, st->blocksAdjusted, speedUp ? "fast" : "1");
            sLogMin = 0xFFFFFFFF;
            sLogMax = 0;
            sLogNext = nowMs + 1000;
        }
    }
    u32 n = AudioOut_Process((const float *)data, bytesCount / 8, speedUp ? SPEEDUP_SCALE : 1.0f, queued, out);
    if (n > 0) {
        SDL_QueueAudio(sAudioDevice, out, n * 8);
    }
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
                            case SDLK_F3:
                                ModConsole_Toggle();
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
    if (sdlHudTexture != NULL) {
        sHasHudOverlay = ComposeHudOverlay();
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
                    sHudRgba[i] = ((uint32_t)hudAlpha[i] << 24) | (b8 << 16) | (g8 << 8) | r8;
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
