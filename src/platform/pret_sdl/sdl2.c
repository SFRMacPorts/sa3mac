#include <assert.h>
#include <unistd.h>
#include <dlfcn.h>
#include <png.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

#include <SDL.h>
#define TimeRecord MacTimeRecord
#include <CoreAudio/CoreAudio.h>
#undef TimeRecord
#undef SYSTEM_CLOCK

#include "global.h"
#include "platform/platform.h"
#include "core.h"
#include "code_0_1.h"
#include "flags.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/shared/stage/water_effects.h"
#include "game/special_stage.h"
#include "task.h"
#include "trig.h"
#include "game/gTask_03001CFC.h"
#include "multi_sio.h"
#include "gba/defines.h"
#include "gba/io_reg.h"
#include "gba/types.h"
#include "lib/agb_flash/flash_internal.h"
#include "platform/shared/dma.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/input.h"
#include "platform/shared/input_config.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/grow_list.h"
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
#include "platform/shared/c_extractor.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/stage_content_store.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/tables_store.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"
#include "constants/anim_commands.h"
#include "platform/shared/palette_store.h"
#include "platform/shared/runtime_assets.h"
#include "platform/shared/sa3_ui_assets.h"
#include "platform/shared/settings.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_validate.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_enemies.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_special_stage.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/boot_rom_screen.h"
#include "platform/shared/box_view.h"
#include "platform/shared/video_config.h"


#include "platform/shared/audio/audio_out.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_internal.h"
#include "lib/m4a/m4a.h"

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
/* per-pixel opacity of hudImage (meaningful where bit 15 is set): translucent mod drawing */
static uint8_t hudAlpha[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint16_t bgImage[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sWorldRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sHudRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static ALIGNED(256) uint32_t sBgRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static int sBgWidth = BG_NATIVE_WIDTH;
static int sBgHeight = BG_NATIVE_HEIGHT;
static bool sBgNativeMode = false;
static int sBgTexWidth = 0;
static int sBgTexHeight = 0;
static uint16_t sWorldAdditiveColor[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
/* the world's pixels that sprites drew in 8 bits a channel (0: take the 15-bit pixel) */
static uint32_t sWorldTrue[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static bool sWorldTrueAny;
static uint16_t sWorldAdditiveBldAlpha[MAX_DISPLAY_HEIGHT];

struct scanlineData {
    uint16_t layers[4][MAX_DISPLAY_WIDTH];
    uint16_t spriteLayers[4][MAX_DISPLAY_WIDTH];
    uint8_t spriteAlpha[4][MAX_DISPLAY_WIDTH];
    /* a sprite pixel's own colour where 15 bits cannot hold it (8 bits a channel, soft edges); 0: none */
    uint32_t spriteRgba[4][MAX_DISPLAY_WIDTH];
    bool spriteRgbaAny;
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
static bool sHeadlessTestSave = false;
static bool sHeadlessTestAssets = false;
static bool sHeadlessTestLua = false;
static bool sHeadlessTestVerbs = false;
static bool sHeadlessTestApi = false;
static bool sHeadlessTestSprites = false;
static bool sHeadlessTestPictures = false;
static bool sHeadlessTestChars = false;
static bool sHeadlessTestChars3c = false;
static bool sHeadlessTestCharLooks = false;
static bool sHeadlessTestCharBoxes = false;
static bool sHeadlessTestLimits = false;
static bool sHeadlessTestCharMoves = false;
static bool sHeadlessTestTeamups = false;
static bool sHeadlessTestCharSel = false;
static bool sHeadlessTestPresentation = false;
static bool sHeadlessTestChar3g = false;
static bool sHeadlessTestChar3h = false;
static int sHeadlessTestHardeningResets = 0;
static bool sHeadlessTestRings = false;
static bool sHeadlessTestBosses = false;
static bool sHeadlessTestSpecial = false;
static bool sHeadlessTestAudioApi = false;
static bool sHeadlessTestAudioSfx = false;
static bool sHeadlessTestAudioStream = false;
static bool sHeadlessTestR8 = false;
static bool sHeadlessTestSoundFiles = false;
static bool sHeadlessTestPalFiles = false;
static bool sHeadlessTestSpriteFiles = false;
static bool sHeadlessTestTilemapFiles = false;
static bool sHeadlessTestStageFiles = false;
static bool sHeadlessTestMiscFiles = false;
static bool sHeadlessTestTableFiles = false;
static bool sHeadlessTestAudio = false;
static bool sHeadlessTestAudioOut = false;
static bool sHeadlessTestAudioThread = false;
static int sLastVCountWaterLine = -1;
static bool sHeadlessDiag = false;
static const char *sTourDir = NULL; /* HEADLESS_TOUR: the frame tour writes here */
static int sHeadlessScript = 0;
static int sHeadlessDumpEvery = 0;
static const char *sHeadlessDumpDir = NULL;
static int sHeadlessMaxFrames = 0;
static int sHeadlessFrameCount = 0;

/* ---- TAS / IL replay runner (--tas-replay / --mute) ---- */
static bool sMuteAudio = false;
static bool sExplicitUnmute = false;
static const char *sTasReplayPath = NULL;
static const char *sTasLogPath = NULL;
static FILE *sTasLogFile = NULL;
static u16 *sTasKeys = NULL;
static u32 sTasLen = 0;
static u32 sTasPos = 0;
static u32 sTasStartFrame = 0;
static u32 sTasMaxFrames = 0;
static int sTasLevel = -1;
static int sTasLeader = SONIC;
static int sTasPartner = TAILS;
static u32 sTasSeed = 0x5A3C3;
static bool sTasStageLaunched = false;
static bool TasReplay_Load(const char *path);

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

static void StoreSaveFile(void);

extern void AgbMain(void);
/* <malloc/malloc.h> conflicts with GBA header macros; declared directly for macOS zone relief */
extern size_t malloc_zone_pressure_relief(void *zone, size_t goal);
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
        Platform_LockAudio();
        ModAudio_FlushQueueLocked();
        AudioOut_Reset(AudioOut_GetGlobal());
        Platform_UnlockAudio();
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
        Platform_LockAudio();
        ModAudio_FlushQueueLocked();
        AudioOut_Reset(AudioOut_GetGlobal());
        Platform_UnlockAudio();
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

static void SyncBgTextureSize(void)
{
    if (sdlRenderer == NULL) {
        return;
    }
    int targetW = (sBgWidth > 0) ? sBgWidth : BG_NATIVE_WIDTH;
    int targetH = (sBgHeight > 0) ? sBgHeight : BG_NATIVE_HEIGHT;
    if (sdlBgTexture == NULL || sBgTexWidth != targetW || sBgTexHeight != targetH) {
        if (sdlBgTexture != NULL) {
            SDL_DestroyTexture(sdlBgTexture);
        }
        sdlBgTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, targetW, targetH);
        if (sdlBgTexture == NULL) {
            fprintf(stderr, "BG Texture could not be created! SDL_Error: %s\n", SDL_GetError());
            exit(1);
        }
        SDL_SetTextureBlendMode(sdlBgTexture, SDL_BLENDMODE_NONE);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(sdlBgTexture, SDL_ScaleModeNearest);
#endif
        sBgTexWidth = targetW;
        sBgTexHeight = targetH;
    }
}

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

    SyncBgTextureSize();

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
    {
        int cue = ModAudio_FindCueByRomIndex((u16)sAudioDumpSong);
        ModAudioCueInfo info;
        if (cue == MOD_AUDIO_NO_CUE || !ModAudio_GetCueInfo(cue, &info)) {
            sAudioDumpFramesLeft = AUDIO_DUMP_EMPTY_FRAMES; /* an id with no active cue */
        } else {
            sAudioDumpFramesLeft = (info.player == MUSIC_PLAYER_BGM) ? AUDIO_DUMP_MUSIC_FRAMES : AUDIO_DUMP_EFFECT_FRAMES;
        }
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

static void Platform_AudioCallback(void *userdata, Uint8 *stream, int len);
static u32 Platform_RequestCoreAudioBufferFrames(u32 requestedFrames);
static void Platform_LogAudioTelemetryIfNeeded(void);

int main(int argc, char **argv)
{
    const char *headlessEnv = getenv("HEADLESS");

    if (headlessEnv && (strcmp(headlessEnv, "true") == 0 || strcmp(headlessEnv, "1") == 0)) {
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

    const char *headlessSaveEnv = getenv("HEADLESS_TEST_SAVE");
    if (headlessSaveEnv && strcmp(headlessSaveEnv, "1") == 0) {
        sHeadlessTestSave = true;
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
    const char *headlessVerbsEnv = getenv("HEADLESS_TEST_VERBS");
    if (headlessVerbsEnv && strcmp(headlessVerbsEnv, "1") == 0) {
        sHeadlessTestVerbs = true;
    }
    const char *headlessSpritesEnv = getenv("HEADLESS_TEST_SPRITES");
    if (headlessSpritesEnv && strcmp(headlessSpritesEnv, "1") == 0) {
        sHeadlessTestSprites = true;
    }

    const char *headlessPicturesEnv = getenv("HEADLESS_TEST_PICTURES");
    if (headlessPicturesEnv && strcmp(headlessPicturesEnv, "1") == 0) {
        sHeadlessTestPictures = true;
    }

    const char *headlessCharsEnv = getenv("HEADLESS_TEST_CHARS");
    if (headlessCharsEnv && strcmp(headlessCharsEnv, "1") == 0) {
        sHeadlessTestChars = true;
    }

    const char *headlessChars3cEnv = getenv("HEADLESS_TEST_CHARS3C");
    if (headlessChars3cEnv && strcmp(headlessChars3cEnv, "1") == 0) {
        sHeadlessTestChars3c = true;
    }

    const char *headlessCharLooksEnv = getenv("HEADLESS_TEST_CHARLOOKS");
    if (headlessCharLooksEnv && strcmp(headlessCharLooksEnv, "1") == 0) {
        sHeadlessTestCharLooks = true;
        sHeadlessRender = true; /* it counts pixels of the drawn frames */
    }

    const char *headlessCharBoxesEnv = getenv("HEADLESS_TEST_CHARBOXES");
    if (headlessCharBoxesEnv && strcmp(headlessCharBoxesEnv, "1") == 0) {
        sHeadlessTestCharBoxes = true;
        sHeadlessRender = true; /* it reads the box view's pixels */
    }

    const char *headlessLimitsEnv = getenv("HEADLESS_TEST_LIMITS");
    if (headlessLimitsEnv && strcmp(headlessLimitsEnv, "1") == 0) {
        sHeadlessTestLimits = true;
        sHeadlessRender = true; /* it counts pixels of the drawn frames */
    }

    const char *headlessCharMovesEnv = getenv("HEADLESS_TEST_CHARMOVES");
    if (headlessCharMovesEnv && strcmp(headlessCharMovesEnv, "1") == 0) {
        sHeadlessTestCharMoves = true;
    }

    const char *headlessTeamupsEnv = getenv("HEADLESS_TEST_TEAMUPS");
    if (headlessTeamupsEnv && strcmp(headlessTeamupsEnv, "1") == 0) {
        sHeadlessTestTeamups = true;
    }
    const char *headlessCharSelEnv = getenv("HEADLESS_TEST_CHARSEL");
    if (headlessCharSelEnv && strcmp(headlessCharSelEnv, "1") == 0) {
        sHeadlessTestCharSel = true;
    }
    const char *headlessPresentationEnv = getenv("HEADLESS_TEST_PRESENTATION");
    if (headlessPresentationEnv && strcmp(headlessPresentationEnv, "1") == 0) {
        sHeadlessTestPresentation = true;
    }
    const char *headlessChar3gEnv = getenv("HEADLESS_TEST_CHAR3G");
    if (headlessChar3gEnv && strcmp(headlessChar3gEnv, "1") == 0) {
        sHeadlessTestChar3g = true;
    }
    const char *headlessChar3hEnv = getenv("HEADLESS_TEST_CHAR3H");
    if (headlessChar3hEnv && strcmp(headlessChar3hEnv, "1") == 0) {
        sHeadlessTestChar3h = true;
    }
    const char *headlessHardeningResetsEnv = getenv("HEADLESS_TEST_HARDENING_RESETS");
    if (headlessHardeningResetsEnv && atoi(headlessHardeningResetsEnv) > 0) {
        sHeadlessTestHardeningResets = atoi(headlessHardeningResetsEnv);
    }

    const char *headlessRingsEnv = getenv("HEADLESS_TEST_RINGS");
    if (headlessRingsEnv && strcmp(headlessRingsEnv, "1") == 0) {
        sHeadlessTestRings = true;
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
    const char *headlessAudioThreadEnv = getenv("HEADLESS_TEST_AUDIOTHREAD");
    if (headlessAudioThreadEnv && strcmp(headlessAudioThreadEnv, "1") == 0) {
        sHeadlessTestAudioThread = true;
    }
    const char *headlessPalFilesEnv = getenv("HEADLESS_TEST_PALFILES");
    if (headlessPalFilesEnv && strcmp(headlessPalFilesEnv, "1") == 0) {
        sHeadlessTestPalFiles = true;
        sHeadlessRender = true; /* it counts pixels of the drawn frames */
    }
    const char *headlessSpriteFilesEnv = getenv("HEADLESS_TEST_SPRITEFILES");
    if (headlessSpriteFilesEnv && strcmp(headlessSpriteFilesEnv, "1") == 0) {
        sHeadlessTestSpriteFiles = true;
        sHeadlessRender = true; /* it counts pixels of the drawn frames */
    }
    const char *headlessTilemapFilesEnv = getenv("HEADLESS_TEST_TILEMAPFILES");
    if (headlessTilemapFilesEnv && strcmp(headlessTilemapFilesEnv, "1") == 0) {
        sHeadlessTestTilemapFiles = true;
        sHeadlessRender = true; /* it counts pixels of the drawn frames */
    }
    const char *headlessStageFilesEnv = getenv("HEADLESS_TEST_STAGEFILES");
    if (headlessStageFilesEnv && strcmp(headlessStageFilesEnv, "1") == 0) {
        sHeadlessTestStageFiles = true;
    }
    const char *headlessMiscFilesEnv = getenv("HEADLESS_TEST_MISCFILES");
    if (headlessMiscFilesEnv && strcmp(headlessMiscFilesEnv, "1") == 0) {
        sHeadlessTestMiscFiles = true;
    }
    const char *headlessTableFilesEnv = getenv("HEADLESS_TEST_TABLEFILES");
    if (headlessTableFilesEnv && strcmp(headlessTableFilesEnv, "1") == 0) {
        sHeadlessTestTableFiles = true;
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

    sTourDir = getenv("HEADLESS_TOUR");
    if (sTourDir != NULL && sTourDir[0] != '\0' && headless) {
        mkdir(sTourDir, 0755);
        sHeadlessRender = true; /* every frame is drawn, as in the window */
    } else {
        sTourDir = NULL;
    }

    sHeadlessDumpDir = getenv("HEADLESS_DUMP_DIR");
    if (sHeadlessDumpDir != NULL && sHeadlessDumpDir[0] != '\0') {
        mkdir(sHeadlessDumpDir, 0755);
        sHeadlessRender = true;
    }

    /* the box view (box_view.h, Step 3C2 item 9) from the start, as the console's `boxes` command turns it on */
    const char *showBoxesEnv = getenv("HEADLESS_SHOW_BOXES");
    if (showBoxesEnv != NULL && strcmp(showBoxesEnv, "1") == 0) {
        BoxView_Set(TRUE);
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
    bool forceReextract = false;
    const char *validateModPath = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--portable-save") == 0) {
            portableSave = true;
        } else if (strcmp(argv[i], "--reextract") == 0) {
            forceReextract = true;
        } else if (strcmp(argv[i], "--validate-mod") == 0 && i + 1 < argc) {
            validateModPath = argv[++i];
            portableSave = true;
            headless = true;
        } else if (strcmp(argv[i], "--mute") == 0) {
            sMuteAudio = true;
        } else if (strcmp(argv[i], "--unmute") == 0) {
            sExplicitUnmute = true;
        } else if (strcmp(argv[i], "--tas-replay") == 0 && i + 1 < argc) {
            sTasReplayPath = argv[++i];
            portableSave = true;
        } else if (strcmp(argv[i], "--tas-start") == 0 && i + 1 < argc) {
            sTasStartFrame = (u32)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--tas-frames") == 0 && i + 1 < argc) {
            sTasMaxFrames = (u32)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--tas-level") == 0 && i + 1 < argc) {
            sTasLevel = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--tas-chars") == 0 && i + 1 < argc) {
            int l = SONIC, p = TAILS;
            if (sscanf(argv[++i], "%d,%d", &l, &p) >= 1) {
                if (l >= 0 && l < NUM_CHARACTERS) sTasLeader = l;
                if (p >= 0 && p < NUM_CHARACTERS) sTasPartner = p;
            }
        } else if (strcmp(argv[i], "--tas-seed") == 0 && i + 1 < argc) {
            sTasSeed = (u32)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--tas-log") == 0 && i + 1 < argc) {
            sTasLogPath = argv[++i];
        }
    }
    if (sTasReplayPath == NULL) {
        const char *tasEnv = getenv("HEADLESS_TAS_FILE");
        if (tasEnv != NULL && tasEnv[0] != '\0') {
            sTasReplayPath = tasEnv;
            portableSave = true;
        }
    }
    if (sTasReplayPath != NULL && !sExplicitUnmute) {
        sMuteAudio = true; /* parallel TAS windows are always muted by default */
    }
    if (sTasReplayPath != NULL && !TasReplay_Load(sTasReplayPath)) {
        return 1;
    }
    Platform_SetPortableMode(portableSave ? TRUE : FALSE);
    RomLoader_SetArgs(argc, argv);

    Sa3UiAssets_InitFallback();

    if (!CExtractor_EnsureVanilla(forceReextract ? TRUE : FALSE)) {
        if (headless) {
            fprintf(stderr, "Error: Failed to extract vanilla assets and audio.\n");
            RomLoader_Shutdown();
            return 1;
        }
        /* Interactive first-run ROM boot screen (Phase 8B). */
        if (SDL_Init(SDL_INIT_VIDEO) < 0) {
            fprintf(stderr, "Error: SDL_Init failed for ROM boot screen: %s\n", SDL_GetError());
            RomLoader_Shutdown();
            return 1;
        }
        SDL_Window *bootWin = SDL_CreateWindow("Sonic Advance 3 - Select GBA ROM", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                               720, 480, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        SDL_Renderer *bootRen = bootWin ? SDL_CreateRenderer(bootWin, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
        SDL_Texture *bootTex = bootRen ? SDL_CreateTexture(bootRen, SDL_PIXELFORMAT_ABGR1555, SDL_TEXTUREACCESS_STREAMING, 240, 160) : NULL;
        u16 bootFb[240 * 160];
        BootRomScreen bootScr;
        BootRomScreen_Init(&bootScr);
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
        bool bootRunning = (bootWin != NULL && bootRen != NULL && bootTex != NULL);
        while (bootRunning && bootScr.state != BOOT_ROM_READY) {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) {
                    bootRunning = false;
                } else if (ev.type == SDL_DROPFILE && ev.drop.file != NULL) {
                    BootRomScreen_SubmitPath(&bootScr, ev.drop.file);
                    SDL_free(ev.drop.file);
                } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    int ww = 240, wh = 160;
                    SDL_GetWindowSize(bootWin, &ww, &wh);
                    int mx = (ww > 0) ? (ev.button.x * 240) / ww : 0;
                    int my = (wh > 0) ? (ev.button.y * 160) / wh : 0;
                    if (BootRomScreen_HitTestBrowse(240, 160, mx, my)) {
                        BootRomScreen_Browse(&bootScr);
                    }
                } else if (ev.type == SDL_KEYDOWN && (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_SPACE)) {
                    BootRomScreen_Browse(&bootScr);
                }
            }
            BootRomScreen_Render(&bootScr, bootFb, 240, 160);
            SDL_UpdateTexture(bootTex, NULL, bootFb, 240 * (int)sizeof(u16));
            SDL_RenderClear(bootRen);
            SDL_RenderCopy(bootRen, bootTex, NULL, NULL);
            SDL_RenderPresent(bootRen);
        }
        if (bootTex) SDL_DestroyTexture(bootTex);
        if (bootRen) SDL_DestroyRenderer(bootRen);
        if (bootWin) SDL_DestroyWindow(bootWin);
        SDL_Quit();
        if (bootScr.state != BOOT_ROM_READY) {
            RomLoader_Shutdown();
            return 1;
        }
    }

    /* the game's files (extracted/assets): every store below reads through asset_files.h */
    if (!AssetFiles_Init()) {
        RomLoader_Shutdown();
        return 1;
    }
    if (!RuntimeAssets_Init()) {
        fprintf(stderr, "Error: Failed to load the Game Boy Player picture.\n");
        RomLoader_Shutdown();
        return 1;
    }
    /* the palettes: read from the extracted files into the game's tables */
    if (!PaletteStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's palette files.\n");
        RomLoader_Shutdown();
        return 1;
    }
    /* stage foregrounds, stage BG whole pictures, and menu/title/cutscene tilemaps (Step T3) */
    if (!TilemapStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's tilemap and background files.\n");
        RomLoader_Shutdown();
        return 1;
    }
    /* stage contents: entity/enemy/itembox/ring placements and level tables (Step T4) */
    if (!StageContentStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's stage content files.\n");
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 1;
    }
    /* misc data & compressed leftovers: demos, special stage courses, bonus capsule, char select palettes (Step T5) */
    if (!MiscStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's misc data files.\n");
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 1;
    }
    /* remaining ROM tables and notification text (Step T6) */
    if (!TablesStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's table and text files.\n");
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 1;
    }
    /* the sprite tiles and animations: read from the extracted files into the engine's tables */
    if (!ColorStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's colour lists.\n");
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 1;
    }
    if (!SpriteStore_Init()) {
        fprintf(stderr, "Error: Failed to load the game's sprite files.\n");
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 1;
    }
    Sa3UiAssets_InitFromGameData((const u8 *)gOptionsBgPalette, (const u8 *)gTilemaps[TM_UNKNOWN_349]->palette);

    if (validateModPath != NULL) {
        int rc = ModValidate_Run(validateModPath);
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return rc;
    }

    Settings_Load();
    OverlayMenu_Init();
    ModLoader_Init();
    ModSave_BootInit();
    /* Reclaim freed boot-load scratch pages (MALLOC_LARGE empty) back to macOS VM */
    (void)malloc_zone_pressure_relief(NULL, 0);

    if (sHeadlessTestHardeningResets > 0) {
        for (int r = 0; r < sHeadlessTestHardeningResets; r++) {
            ModLoader_Reload();
        }
        fprintf(stderr, "[HARDENING_RESETS] PASS (%d reloads)\n", sHeadlessTestHardeningResets);
        ModLoader_Shutdown();
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return 0;
    }

    if (sHeadlessTestCharSel || sHeadlessTestPresentation || sHeadlessTestChar3g || sHeadlessTestChar3h) {
        int rc = 0;
        if (sHeadlessTestCharSel) {
            bool ok = ModLuaScreens_Has("character_select") && ModLuaScreens_Has("character_select_mp") && ModChar_GetCount() >= 5;
            fprintf(stderr, "[CHARSEL] %s (screens=%d/%d chars=%d)\n", ok ? "PASS" : "FAIL",
                    (int)ModLuaScreens_Has("character_select"), (int)ModLuaScreens_Has("character_select_mp"), ModChar_GetCount());
            if (!ok) rc = 1;
        }
        if (sHeadlessTestPresentation) {
            bool hasScreens = ModLuaScreens_Has("hud") && ModLuaScreens_Has("results");
            ModLoader_Shutdown();
            bool ok = hasScreens && (ModValidate_Run("tests/mods/presentation_3f") == 0);
            fprintf(stderr, "[PRESENTATION] %s\n", ok ? "PASS" : "FAIL");
            if (!ok) rc = 1;
        }
        if (sHeadlessTestChar3g) {
            const ModCharDef *tails = ModChar_Get(TAILS);
            const ModCharDef *cream = ModChar_Get(CREAM);
            const ModCharDef *sonic = ModChar_Get(SONIC);
            bool limbsOk = (tails && tails->limbCount > 0) && (cream && cream->limbCount > 0) && (sonic && sonic->limbCount == 0);
            ModLoader_Shutdown();
            bool ok = limbsOk && (ModValidate_Run("tests/mods/char3g") == 0);
            fprintf(stderr, "[CHAR3G] %s\n", ok ? "PASS" : "FAIL");
            if (!ok) rc = 1;
        }
        if (sHeadlessTestChar3h) {
            ModLoader_Shutdown();
            int okValid = ModValidate_Run("tests/mods/char3h_valid");
            ModLoader_Shutdown();
            int okInvalid = ModValidate_Run("tests/mods/char3h_invalid");
            bool ok = (okValid == 0) && (okInvalid != 0);
            fprintf(stderr, "[CHAR3H] %s (valid=%d invalid=%d)\n", ok ? "PASS" : "FAIL", okValid, okInvalid);
            if (!ok) rc = 1;
        }
        ModLoader_Shutdown();
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
        RomLoader_Shutdown();
        return rc;
    }

    // Prevent the multiplayer screen from being drawn ( see core.c:EngineInit() )
    REG_RCNT = 0x8000;
    REG_KEYINPUT = KEYS_MASK ^ Platform_GetKeyInput();

    if (headless) {
        // Required or it makes an infinite loop
        AgbMain();
        if (sTasReplayPath == NULL) {
            Settings_Save();
            StoreSaveFile();
        }
        ModLoader_Shutdown();
        TablesStore_Shutdown();
        MiscStore_Shutdown();
        StageContentStore_Shutdown();
        TilemapStore_Shutdown();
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
                                 (hideWin ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
                                     | fullScreenFlags);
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

    u32 caBufReq = Platform_RequestCoreAudioBufferFrames(128);
    SDL_memset(&want, 0, sizeof(want)); /* or SDL_zero(want) */
    want.freq = 48000;
    want.format = AUDIO_F32;
    want.channels = 2;
    want.samples = (caBufReq >= 128 && caBufReq <= 1024 && (caBufReq & (caBufReq - 1)) == 0) ? (Uint16)caBufReq : 128;
    want.callback = Platform_AudioCallback;
    want.userdata = NULL;
    AudioOut_Init(AudioOut_GetGlobal(), (u32)want.freq, (u32)(want.freq / 60));

    if (sMuteAudio) {
        sAudioDevice = 0;
        printf("[AUDIO] muted (--mute / --tas-replay default)\n");
    } else {
        sAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (sAudioDevice == 0) {
            SDL_Log("Failed to open audio: %s", SDL_GetError());
        } else {
            if (have.format != AUDIO_F32) /* we let this one thing change. */
                SDL_Log("We didn't get Float32 audio format.");
            u32 caBuf = Platform_RequestCoreAudioBufferFrames(128);
            printf("[AUDIO] callback device opened: rate=%d ch=%d have.samples=%u ca_buf=%u\n",
                   have.freq, have.channels, (unsigned)have.samples, (unsigned)caBuf);
            SDL_PauseAudioDevice(sAudioDevice, 0);
        }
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

    TablesStore_Shutdown();
    MiscStore_Shutdown();
    StageContentStore_Shutdown();
    TilemapStore_Shutdown();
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
    static bool sHudClean = false;
    bool has = false;
    memset(hudAlpha, 255, (size_t)gBaseDisplayWidth * gBaseDisplayHeight);
    UiDraw_BindAlphaPlane(hudImage, hudAlpha);
    if (VideoConfig_IsHudOverlayActive()) {
        has = DrawHudOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
    }
    if (gInGameplayStage) {
        if (!has && !sHudClean) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
            sHudClean = true;
        }
        ModStageFx_OnDrawFg(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
        if (!has) {
            size_t pxCount = (size_t)gBaseDisplayWidth * gBaseDisplayHeight;
            size_t words = pxCount / 4u;
            const uint64_t *wp = (const uint64_t *)hudImage;
            for (size_t k = 0; k < words; k++) {
                if ((wp[k] & 0x8000800080008000ULL) != 0) {
                    has = true;
                    break;
                }
            }
            for (size_t i = words * 4u; !has && i < pxCount; i++) {
                if (hudImage[i] & 0x8000u) {
                    has = true;
                    break;
                }
            }
        }
    }
    if (ModLoader_HasHUDHooks()) {
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        ModLoader_FireOnHUDRender(hudImage, (u16)gBaseDisplayWidth, (u16)gBaseDisplayHeight);
        has = true;
    }
    ModLuaScreens_DrawAll(hudImage, gBaseDisplayWidth, gBaseDisplayHeight, &has);
    ModObjects_DrawAll(hudImage, gBaseDisplayWidth, gBaseDisplayHeight, &has);
    ModSpecialStage_DrawOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight, &has);
    if (ModCutscenes_IsPlaying()) {
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        ModCutscenes_DrawOverlay(hudImage, gBaseDisplayWidth, gBaseDisplayHeight);
        has = true;
    }
    if (ModConsole_IsOpen() || ModConsole_ErrorCount() > 0) {
        /* mod console, or its error badge while closed */
        if (!has) {
            memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(uint16_t));
        }
        has = ModConsole_Draw(hudImage, gBaseDisplayWidth, gBaseDisplayHeight) || has;
    }
    if (has) {
        sHudClean = false;
    }
    return has;
}
static void RenderBGScanline(int bgNum, uint16_t control, uint16_t hoffs, uint16_t voffs, int lineNum, uint16_t *line,
                             unsigned int viewWidth, const uint16_t *pal);

static void RunHeadlessOam512StressCheck(void)
{
    u16 savedFree = gOamFreeIndex;
    u16 savedPaused = gOamFirstPausedIndex;
    u8 savedHwFlags[OAM_ENTRY_COUNT];
    OamPicture savedHwPic[OAM_ENTRY_COUNT];
    memcpy(savedHwFlags, gOamHwExtFlags, sizeof(savedHwFlags));
    memcpy(savedHwPic, gOamHwExtPic, sizeof(savedHwPic));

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
    memcpy(gOamHwExtPic, gOamBufferExtPic, sizeof(gOamHwExtPic));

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

    /* An entry's picture, colours, look and underwater choice reach the renderer's copy */
    {
        gOamFreeIndex = 0;
        DmaFill32(3, ~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
        DmaFill32(3, ~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
        OamData *slot = OamMalloc(0);
        if (slot == (OamData *)iwram_end) {
            fprintf(stderr, "[OAM_TEST] FAIL: OamMalloc failed\n");
            exit(1);
        }
        slot->all.attr0 = 0;
        slot->all.attr1 = 0;
        slot->all.attr2 = 0x0C00; /* priority 3 */
        OamSetExtXY(slot, 42, 84);
        OamSetPicture(slot, 77, 5, 3, 6, 2, OAM_PICTURE_CHOSEN_COLORS);
        ProcessOamBuffers();
        memcpy(gOamHwExtFlags, gOamBufferExtFlags, sizeof(gOamHwExtFlags));
        memcpy(gOamHwExtPic, gOamBufferExtPic, sizeof(gOamHwExtPic));
        if (!(gOamHwExtFlags[0] & OAM_EXT_FLAG_PICTURE) || !(gOamHwExtFlags[0] & OAM_EXT_FLAG_HAS_XY) || gOamHwExtPic[0].picture != 77
            || gOamHwExtPic[0].colors != 5 || gOamHwExtPic[0].look != 3 || gOamHwExtPic[0].underwaterColors != 6
            || gOamHwExtPic[0].underwaterLook != 2) {
            fprintf(stderr, "[OAM_TEST] FAIL: picture sidecar mismatch flags=0x%x picture=%u\n", (unsigned)gOamHwExtFlags[0],
                    (unsigned)gOamHwExtPic[0].picture);
            exit(1);
        }
        printf("[OAM_TEST] picture sidecar passed\n");
    }

    gOamFreeIndex = savedFree;
    gOamFirstPausedIndex = savedPaused;
    memcpy(gOamHwExtFlags, savedHwFlags, sizeof(savedHwFlags));
    memcpy(gOamHwExtPic, savedHwPic, sizeof(savedHwPic));
    memset(gOamMallocExtFlags, 0, sizeof(gOamMallocExtFlags));
    memset(gOamBufferExtFlags, 0, sizeof(gOamBufferExtFlags));
    memset(gOamMallocExtPic, 0, sizeof(gOamMallocExtPic));
    memset(gOamBufferExtPic, 0, sizeof(gOamBufferExtPic));
    DmaFill32(3, ~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DmaFill32(3, ~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
}

static inline uint32_t Bgr555ToAbgr8888(uint16_t c, uint8_t a);

/* The finished frame as the dumps write it, into `rgb` (8-bit RGB, w * h * 3 bytes): the world
 * layer blended over the separate background plane, then the HUD overlay on top. */
static void ComposeCompositeRgb(u8 *rgb, u16 w, u16 h, bool hasHudOverlay)
{
    int bx, by, bw, bh;
    if (sBgNativeMode) {
        bx = 0;
        by = 0;
        bw = sBgWidth;
        bh = sBgHeight;
    } else {
        VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
    }

    for (u16 y = 0; y < h; y++) {
        u8 *row = rgb + (size_t)y * w * 3;
        int bgY = by + (int)(((long long)y * bh) / h);
        int hudY = (gBaseDisplayHeight > 0) ? (int)(((long long)y * gBaseDisplayHeight) / h) : 0;
        if (bgY < 0)
            bgY = 0;
        if (bgY >= sBgHeight)
            bgY = sBgHeight - 1;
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
            if (bgX >= sBgWidth)
                bgX = sBgWidth - 1;
            uint32_t bg = sBgRgba[bgY * sBgWidth + bgX];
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
    }
}

/* The same for a frame drawn into one 15-bit buffer (no separate background plane). */
static void ComposeFramebufferRgb(u8 *rgb, const uint16_t *fb, u16 w, u16 h, bool hasHudOverlay)
{
    for (u16 y = 0; y < h; y++) {
        u8 *row = rgb + (size_t)y * w * 3;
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
    }
}

static void WriteRgbPng(const char *path, const u8 *rgb, u16 w, u16 h)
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
    for (u16 y = 0; y < h; y++) {
        png_write_row(png, (png_const_bytep)(rgb + (size_t)y * w * 3));
    }
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
}

static void DumpCompositeRgbaPng(const char *path, u16 w, u16 h, bool hasHudOverlay)
{
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    if (rgb == NULL) {
        return;
    }
    ComposeCompositeRgb(rgb, w, h, hasHudOverlay);
    WriteRgbPng(path, rgb, w, h);
    free(rgb);
}

static void DumpFramePng(const char *path, const uint16_t *fb, u16 w, u16 h, bool hasHudOverlay)
{
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    if (rgb == NULL) {
        return;
    }
    ComposeFramebufferRgb(rgb, fb, w, h, hasHudOverlay);
    WriteRgbPng(path, rgb, w, h);
    free(rgb);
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

static u32 AssetsFnv1a32(const u8 *data, size_t size)
{
    u32 h = 0x811C9DC5u;
    for (size_t i = 0; i < size; i++) {
        h ^= data[i];
        h *= 0x01000193u;
    }
    return h;
}

/* Every animation listed in sprites/index.json has variants and valid frame pictures, and every
 * null slot is empty (verified strictly from extracted files, with zero ROM access). */
static int AssetsVerifyAnimations(const int *skip, int skipCount)
{
    JsonValue *idx = AssetFiles_ReadJson("sprites/index.json");
    int bad = 0;
    if (idx == NULL || idx->type != JSON_ARRAY || idx->count < NUM_SPRITE_ANIMATIONS) {
        printf("[ASSETS_TEST] FAIL: sprites/index.json missing or truncated\n");
        Json_Free(idx);
        return 1;
    }
    for (int i = 0; i < NUM_SPRITE_ANIMATIONS && bad < 20; i++) {
        bool32 skipped = FALSE;
        for (int k = 0; k < skipCount; k++) {
            skipped = skipped || skip[k] == i;
        }
        if (skipped) {
            continue;
        }
        bool32 expectedFilled = (idx->items[i] != NULL && idx->items[i]->type == JSON_STRING);
        SpriteStoreAnim a;
        bool32 have = SpriteStore_GetAnim(i, &a) && a.variantCount > 0;
        if (expectedFilled != have) {
            printf("[ASSETS_TEST] FAIL: animation %d is %s in sprites/index.json but %s in the store\n", i,
                   expectedFilled ? "filled" : "empty", have ? "filled" : "empty");
            bad++;
            continue;
        }
        for (int f = 0; have && f < a.frameCount; f++) {
            if (a.frames[f].picture != PICTURE_NONE && Picture_Get(a.frames[f].picture) == NULL) {
                printf("[ASSETS_TEST] FAIL: animation %d frame %d has no picture\n", i, f);
                bad++;
                break;
            }
        }
    }
    Json_Free(idx);
    return bad;
}

static bool32 RunHeadlessAssetsTest(void)
{
    bool32 ok = TRUE;
    u32 gbpHash;

    gRefSpriteTables = ModSprite_GetTables();

    /* Rule 4: the ROM image is never held in RAM during gameplay */
    ASSETS_CHECK(RomLoader_GetData() == NULL, "RomLoader_GetData() must be NULL at runtime");
    gbpHash = AssetsFnv1a32(gUnknown_082B5544, RUNTIME_GB_PLAYER_GFX_SIZE);
    ASSETS_CHECK(gbpHash == 0xC2BBF1A8u, "gUnknown_082B5544 checksum mismatch (got 0x%08X, expected 0xC2BBF1A8)", (unsigned)gbpHash);
    ASSETS_CHECK(AssetsVerifyAnimations(NULL, 0) == 0, "the animation files are incomplete or invalid");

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

    {
        const Picture *disp = Picture_Get(gSa3OptionsDisplayPicture);
        const Picture *mods = Picture_Get(gSa3OptionsModsPicture);
        bool32 displayNonZero = FALSE, modsNonZero = FALSE, differ = FALSE;
        if (disp != NULL && mods != NULL && disp->width == mods->width && disp->height == mods->height) {
            for (size_t i = 0; i < (size_t)disp->width * disp->height; i++) {
                displayNonZero |= disp->pixels[i] != 0;
                modsNonZero |= mods->pixels[i] != 0;
                differ |= disp->pixels[i] != mods->pixels[i];
            }
        }
        ASSETS_CHECK(displayNonZero && modsNonZero && differ, "Options row pictures invalid (disp=%d mods=%d)", (int)displayNonZero,
                     (int)modsNonZero);
    }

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
        printf("[ASSETS_TEST] PASS (tiles=OK, animations=OK, ui_font=OK, fallback_1bpp=OK, options_rows=OK)\n");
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

extern bool8 Test_InspectEggChaser(s32 *outBossY, s32 *outMaceY, s32 outChainY[8], s32 *outPlatCount, s32 *outMinPlatY, s32 *outMaxPlatY,
                                    u8 *outUnk1B, bool8 *outInCombat);
extern bool8 Test_GetSpecialStageStatus(bool8 *outMode2Active, bool8 *outCanPause, u16 *outBg2PaNonZeroRows, s16 *outSampleBg2Pa);
extern bool8 Test_TriggerSpecialStageLap1Fail(void);
extern bool8 Test_HasSpecialStageResultScreen(void);
extern struct Task *CreateGemerl(u8 *param0, s32 worldX, s32 worldY);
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

static void PrepareTestStageWithPair(u16 level, AspectRatioMode aspect, f32 zoom, u16 leader, u16 partner)
{
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
    gStageData.playerIndex = PLAYER_1;
    gStageData.taskBoss = NULL;
    gStageData.taskA0 = NULL;
    gPlayers[PLAYER_1].charFlags.character = leader;
    gPlayers[PLAYER_1].charFlags.playerIndex = PLAYER_1;
    gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
    gPlayers[PLAYER_1].charFlags.someIndex = 1;
    gPlayers[PLAYER_2].charFlags.character = partner;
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

static void PrepareSinglePlayerTestStage(u16 level, AspectRatioMode aspect, f32 zoom)
{
    PrepareTestStageWithPair(level, aspect, zoom, SONIC, TAILS);
}

/*
 * ---------- The frame tour (HEADLESS_TOUR=<dir>) ----------
 * A fixed walk through the game: its own start, every screen that has a menu or a cutscene, every
 * stage with a fixed pair of characters (moving right and jumping), and the seven special stages.
 * At fixed frames of each stop the finished frame is written to <dir>/<name>.png and one line to
 * <dir>/tour.txt: the stop's name, the frame size, and 64-bit FNV-1a hashes of the frame's pixels,
 * background video memory, sprite video memory, palette memory, OAM (with the port's sidecar
 * positions and tile numbers) and the display registers.
 *
 * Phase 3T of LUA_MOD_PLAN.md proves each step with it: the lines are the same before and after
 * the step. scripts/frame_tour.sh runs it in an empty folder of its own (no save, settings or mods
 * of the user's), twice, and compares the runs with each other and with
 * tests/frame_tour/reference.txt. It is check TOUR.
 */
enum {
    TOUR_BOOT, /* the game's own start from an empty save folder, untouched */
    TOUR_INTRO,
    TOUR_TITLE,
    TOUR_MAIN_MENU,
    TOUR_OPTIONS,
    TOUR_TIME_RECORDS,
    TOUR_VS_RECORDS,
    TOUR_NAME_ENTRY,
    TOUR_CHARSEL_STORY,
    TOUR_CHARSEL_COOP,
    TOUR_CHARSEL_FACTORY,
    TOUR_NEW_GAME_OPENING,
    TOUR_CHAO_MAP,
    TOUR_PRE_CREDITS,
    TOUR_STAGE,
    TOUR_SPECIAL,
};

typedef struct {
    u8 what;
    u8 leader, partner; /* stage, special stage */
    u16 where;          /* stage: level id; special stage: zone */
    u16 length;         /* frames the stop runs */
    u16 dumps[4];       /* frames after its start at which the frame is written, ascending; 0 ends the list */
} TourStop;

static const char *const kTourScreenNames[] = {
    [TOUR_BOOT] = "boot",
    [TOUR_INTRO] = "intro",
    [TOUR_TITLE] = "title",
    [TOUR_MAIN_MENU] = "main_menu",
    [TOUR_OPTIONS] = "options",
    [TOUR_TIME_RECORDS] = "time_records",
    [TOUR_VS_RECORDS] = "vs_records",
    [TOUR_NAME_ENTRY] = "name_entry",
    [TOUR_CHARSEL_STORY] = "charsel_story",
    [TOUR_CHARSEL_COOP] = "charsel_coop",
    [TOUR_CHARSEL_FACTORY] = "charsel_factory",
    [TOUR_NEW_GAME_OPENING] = "new_game_opening",
    [TOUR_CHAO_MAP] = "chao_map",
    [TOUR_PRE_CREDITS] = "pre_credits",
};

/* Every stage of the game (the level ids with a map). */
static const u16 kTourLevels[] = {
    LEVEL_INDEX(ZONE_1, ACT_SONIC_FACTORY),
    LEVEL_INDEX(ZONE_2, ACT_CHAO_PLAYGROUND),
#define TOUR_ZONE_LEVELS(zone)                                                                                                             \
    LEVEL_INDEX(zone, ACT_HUB), LEVEL_INDEX(zone, ACT_1), LEVEL_INDEX(zone, ACT_2), LEVEL_INDEX(zone, ACT_3), LEVEL_INDEX(zone, ACT_BOSS), \
        LEVEL_INDEX(zone, ACT_BONUS_CAPSULE), LEVEL_INDEX(zone, ACT_BONUS_ENEMIES)
    TOUR_ZONE_LEVELS(ZONE_1),
    TOUR_ZONE_LEVELS(ZONE_2),
    TOUR_ZONE_LEVELS(ZONE_3),
    TOUR_ZONE_LEVELS(ZONE_4),
    TOUR_ZONE_LEVELS(ZONE_5),
    TOUR_ZONE_LEVELS(ZONE_6),
    TOUR_ZONE_LEVELS(ZONE_7),
#undef TOUR_ZONE_LEVELS
    LEVEL_INDEX(ZONE_FINAL, ACT_ALTAR_EMERALD),
    LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION),
};

/* The pair that plays each zone: every character leads at least once and follows at least once. */
static const u8 kTourPairs[ZONE_FINAL + 1][2] = {
    { SONIC, TAILS }, { TAILS, KNUCKLES }, { KNUCKLES, AMY }, { AMY, CREAM }, { CREAM, SONIC }, { SONIC, AMY }, { KNUCKLES, CREAM }, { SONIC, TAILS },
};

#define TOUR_MAX_STOPS 96
static TourStop sTourStops[TOUR_MAX_STOPS];
static int sTourStopCount = 0;
static int sTourStop = -1;
static int sTourTime = 0;
static int sTourNextDump = 0;
static int sTourFrames = 0; /* frames written */
static FILE *sTourList = NULL;
static char sTourDumpName[96];

static void TourAdd(u8 what, u8 leader, u8 partner, u16 where, u16 length, u16 d0, u16 d1, u16 d2, u16 d3)
{
    TourStop *stop;
    if (sTourStopCount >= TOUR_MAX_STOPS) {
        fprintf(stderr, "[TOUR] FAIL: more than %d stops\n", TOUR_MAX_STOPS);
        exit(1);
    }
    stop = &sTourStops[sTourStopCount++];
    stop->what = what;
    stop->leader = leader;
    stop->partner = partner;
    stop->where = where;
    stop->length = length;
    stop->dumps[0] = d0;
    stop->dumps[1] = d1;
    stop->dumps[2] = d2;
    stop->dumps[3] = d3;
}

static void TourBuild(void)
{
    TourAdd(TOUR_BOOT, 0, 0, 0, 90, 2, 60, 0, 0);
    TourAdd(TOUR_INTRO, 0, 0, 0, 1200, 60, 300, 700, 1100);
    TourAdd(TOUR_TITLE, 0, 0, 0, 240, 30, 120, 230, 0);
    TourAdd(TOUR_MAIN_MENU, 0, 0, 0, 900, 160, 250, 400, 899);
    TourAdd(TOUR_OPTIONS, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_TIME_RECORDS, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_VS_RECORDS, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_NAME_ENTRY, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_CHARSEL_STORY, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_CHARSEL_COOP, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_CHARSEL_FACTORY, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_NEW_GAME_OPENING, 0, 0, 0, 900, 60, 300, 600, 890);
    TourAdd(TOUR_CHAO_MAP, 0, 0, 0, 200, 30, 120, 0, 0);
    TourAdd(TOUR_PRE_CREDITS, 0, 0, 0, 900, 60, 300, 600, 890);
    for (size_t i = 0; i < ARRAY_COUNT(kTourLevels); i++) {
        u16 level = kTourLevels[i];
        u16 zone = level / ACT_SLOTS_PER_ZONE;
        TourAdd(TOUR_STAGE, kTourPairs[zone][0], kTourPairs[zone][1], level, 300, 40, 160, 299, 0);
    }
    for (u16 zone = ZONE_1; zone <= ZONE_7; zone++) {
        TourAdd(TOUR_SPECIAL, kTourPairs[zone][0], kTourPairs[zone][1], zone, 300, 100, 200, 299, 0);
    }
}

static void TourStopName(const TourStop *stop, char *out, size_t size)
{
    static const char *const kActs[ACTS_PER_ZONE] = { "dummy", "special", "hub", "act1", "act2", "act3", "act4", "boss", "capsule", "enemies" };
    if (stop->what == TOUR_STAGE) {
        u16 zone = stop->where / ACT_SLOTS_PER_ZONE;
        u16 act = stop->where % ACT_SLOTS_PER_ZONE;
        if (stop->where == LEVEL_INDEX(ZONE_FINAL, ACT_ALTAR_EMERALD)) {
            snprintf(out, size, "stage_altar_emerald");
        } else if (stop->where == LEVEL_INDEX(ZONE_FINAL, ACT_NONAGGRESSION)) {
            snprintf(out, size, "stage_nonaggression");
        } else {
            snprintf(out, size, "stage_z%u_%s", (unsigned)zone + 1, kActs[act]);
        }
    } else if (stop->what == TOUR_SPECIAL) {
        snprintf(out, size, "special_z%u", (unsigned)stop->where + 1);
    } else {
        snprintf(out, size, "%s", kTourScreenNames[stop->what]);
    }
}

extern void CreateGameIntroState(s16 state);
extern void CreateTitleScreen(u8 fadeMode);
extern void CreateOptions(u16 arg0);
extern void CreateTimeRecordScreen(u8 arg0);
extern void CreateVsRecordScreen(void);
extern void CreateNameEntryScreen(u8 arg0);
extern void CreateNewGamesaveOpening(void);
extern void CreateChaoMap(void);
extern void CreatePreCreditsCutscene(u8 param0);

/* Leaves whatever runs the way the engine's return to the title screen does (core.c,
 * EngineMainLoop): no task, DMA, HBlank / VBlank callback or sound of the last stop survives. */
static void TourLeave(void)
{
    m4aMPlayAllStop();
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    DmaStop(0);
    DmaStop(1);
    DmaStop(2);
    DmaStop(3);
    gHBlankCopyTarget = NULL;
    gHBlankCopySize = 0;
    gNumHBlankCallbacks = 0;
    gNumHBlankIntrs = 0;
    gNumVBlankCallbacks = 0;
    gNumVBlankIntrs = 0;
    gVCountCompare = 0;
    gFlags &= ~(FLAGS_EXECUTE_HBLANK_COPY | FLAGS_EXECUTE_HBLANK_CALLBACKS | FLAGS_EXECUTE_VBLANK_CALLBACKS | FLAGS_PAUSE_GAME);
    memset(gWinRegs, 0, sizeof(gWinRegs));
    memset(&gBldRegs, 0, sizeof(gBldRegs));
    gStageData.taskBoss = NULL;
    gStageData.task90 = NULL;
    gStageData.taskEntitiesManager = NULL;
    gStageData.taskCheese = NULL;
    gStageData.taskAfterImages = NULL;
    gStageData.taskA0 = NULL;
    gStageData.taskA4 = NULL;
    gStageData.taskA8 = NULL;
    VideoConfig_SetInGameplayStage(FALSE);
    VideoConfig_SetForceNativeViewport(FALSE);
    VideoConfig_SetInSpecialStage(FALSE);
    memset(gBgPictureLayers, 0, sizeof(gBgPictureLayers));
}

static void TourEnter(const TourStop *stop)
{
    if (stop->what == TOUR_BOOT) {
        return;
    }
    TourLeave();
    if (stop->what == TOUR_STAGE) {
        PrepareTestStageWithPair(stop->where, ASPECT_16_9, 1.0f, stop->leader, stop->partner);
        return;
    }
    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    if (stop->what == TOUR_SPECIAL) {
        gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
        gStageData.playerIndex = PLAYER_1;
        VideoConfig_SetAspectRatio(ASPECT_16_9);
        sub_80B1AF4(stop->leader, (s16)stop->where, 0);
        return;
    }
    SetDefaultDisplaySettings();
    switch (stop->what) {
        case TOUR_INTRO:
            CreateGameIntroState(1);
            break;
        case TOUR_TITLE:
            CreateTitleScreen(1);
            break;
        case TOUR_MAIN_MENU:
            CreateTitleScreen(1);
            break;
        case TOUR_OPTIONS:
            CreateOptions(0);
            break;
        case TOUR_TIME_RECORDS:
            CreateTimeRecordScreen(0);
            break;
        case TOUR_VS_RECORDS:
            CreateVsRecordScreen();
            break;
        case TOUR_NAME_ENTRY:
            CreateNameEntryScreen(0);
            break;
        case TOUR_CHARSEL_STORY:
            gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
            CreateCharacterSelect(CSCI_STORY_SINGLE);
            break;
        case TOUR_CHARSEL_COOP:
            CreateCharacterSelect(CSCI_STORY_COOP);
            break;
        case TOUR_CHARSEL_FACTORY:
            gStageData.gameMode = GAME_MODE_SINGLE_PLAYER;
            CreateCharacterSelect(CSCI_SONIC_FACTORY);
            break;
        case TOUR_NEW_GAME_OPENING:
            CreateNewGamesaveOpening();
            break;
        case TOUR_CHAO_MAP:
            CreateChaoMap();
            break;
        case TOUR_PRE_CREDITS:
            CreatePreCreditsCutscene(0);
            break;
    }
}

/* Keys held at a moment of a stop: stages run right and jump; screens and cutscenes are watched. */
static u16 TourKeys(const TourStop *stop, int t)
{
    u16 keys = 0;
    if (stop->what == TOUR_MAIN_MENU && t >= 150 && t < 155) {
        keys = START_BUTTON;
    }
    if ((stop->what == TOUR_STAGE || stop->what == TOUR_SPECIAL) && t >= 20) {
        keys = DPAD_RIGHT;
        if (stop->what == TOUR_STAGE && (t % 50) < 5) {
            keys |= A_BUTTON;
        }
    }
    return keys;
}

static u64 TourHash(u64 h, const void *data, size_t size)
{
    const u8 *p = (const u8 *)data;
    for (size_t i = 0; i < size; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

#define TOUR_HASH_START 0xCBF29CE484222325ull

/* After the frame is drawn: write the frame and its line. */
static void TourWriteFrame(bool hasHudOverlay)
{
    u16 w = gDisplayWidth, h = gDisplayHeight;
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    char path[1200];
    u64 oam;
    if (rgb == NULL) {
        fprintf(stderr, "[TOUR] FAIL: out of memory\n");
        exit(1);
    }
    if (sHasSeparateBg) {
        ComposeCompositeRgb(rgb, w, h, hasHudOverlay);
    } else {
        ComposeFramebufferRgb(rgb, gameImage, w, h, hasHudOverlay);
    }
    snprintf(path, sizeof(path), "%s/%s.png", sTourDir, sTourDumpName);
    WriteRgbPng(path, rgb, w, h);
    oam = TourHash(TOUR_HASH_START, OAM, OAM_SIZE);
    oam = TourHash(oam, gOamHwExtX, sizeof(gOamHwExtX));
    oam = TourHash(oam, gOamHwExtY, sizeof(gOamHwExtY));
    oam = TourHash(oam, gOamHwExtFlags, sizeof(gOamHwExtFlags));
    oam = TourHash(oam, gOamHwExtPic, sizeof(gOamHwExtPic));
    /* pltt: the background half (sprites take their colours from colour lists, Step T2R) */
    fprintf(sTourList, "%s %ux%u frame=%016llx bgvram=%016llx pltt=%016llx oam=%016llx io=%016llx\n", sTourDumpName, (unsigned)w,
            (unsigned)h, (unsigned long long)TourHash(TOUR_HASH_START, rgb, (size_t)w * h * 3),
            (unsigned long long)TourHash(TOUR_HASH_START, VRAM, VRAM_SIZE),
            (unsigned long long)TourHash(TOUR_HASH_START, PLTT, PLTT_SIZE / 2), (unsigned long long)oam,
            (unsigned long long)TourHash(TOUR_HASH_START, REG_BASE, 0x60));
    fflush(sTourList);
    free(rgb);
    sTourFrames++;
    sTourDumpName[0] = '\0';
}

/* Once a frame, before it is drawn. -1 while the tour runs, 1 when it is done. */
static int RunHeadlessTourStep(u16 *outKeys)
{
    const TourStop *stop;
    char name[64];
    *outKeys = 0;
    if (sTourStop < 0) {
        char path[1200];
        TourBuild();
        snprintf(path, sizeof(path), "%s/tour.txt", sTourDir);
        sTourList = fopen(path, "w");
        if (sTourList == NULL) {
            fprintf(stderr, "[TOUR] FAIL: cannot write %s\n", path);
            exit(1);
        }
        sTourStop = 0;
        sTourTime = 0;
        sTourNextDump = 0;
    }
    stop = &sTourStops[sTourStop];
    if (sTourTime == 0) {
        TourEnter(stop);
    }
    *outKeys = TourKeys(stop, sTourTime);
    if (sTourNextDump < 4 && stop->dumps[sTourNextDump] != 0 && stop->dumps[sTourNextDump] == sTourTime) {
        TourStopName(stop, name, sizeof(name));
        snprintf(sTourDumpName, sizeof(sTourDumpName), "%03d_%s_f%04d", sTourStop, name, sTourTime);
        sTourNextDump++;
    }
    if (++sTourTime >= stop->length) {
        sTourStop++;
        sTourTime = 0;
        sTourNextDump = 0;
        if (sTourStop >= sTourStopCount) {
            return 1;
        }
    }
    return -1;
}

static void FinishHeadlessTour(void)
{
    if (sTourList != NULL) {
        fclose(sTourList);
        sTourList = NULL;
    }
    printf("[TOUR] done: %d stops, %d frames written to %s/tour.txt\n", sTourStopCount, sTourFrames, sTourDir);
}

/*
 * HEADLESS_TEST_PALFILES=1 (check PALFILES): the palettes are the files (palette_store.h). Run with
 * SA3_ASSETS_DIR=build/palette_test, the edited copies scripts/assets/make_palette_test_dir.py makes
 * (every other file is the extracted one):
 *   colors/sonic/normal.pal               colours 1..15 magenta (Sonic's colour list)
 *   data_1_3/gOptionsBgPalette.pal        colours 1..255 green (the options screen draws with it)
 *   stage_ui_singlepak_palettes/char_1.pal  colour 5 = 8 16 24, with LF line ends
 *   data_1_2_2/gPalette_080D208C.pal      colour 8 = 248 8 16
 *   data_1_4/gPalette_080DBDD0.pal        colour 31 = 16 248 8
 *   gb_player_gfx/sPalette_082B5344.pal   colour 255 = 255 255 255
 * The tables hold the edited colours and the rest of every file as extracted; the options screen
 * draws green. Then the fixture mod tests/mods/palette_test replaces files by
 * path: Sonic's colour list by a file at its path, colors/sonic/normal.pal (cyan), gPalette_080DBD90
 * by sa3.assets.replace in its main script, and a char_2.pal with too few colours, which the mod
 * console reports while the game's colours stay. Its Lua reads the colours back (sa3.assets.get /
 * list) and is refused a replace of a game file after load. Taking the mod out puts the edited copies' colours back, and
 * Sonic, drawn in his colour list, is magenta in a stage. The reader also refuses broken palettes.
 */
#define PALFILES_MAGENTA 0x7C1F /* 255 0 255 */
#define PALFILES_GREEN   0x03E0 /* 0 255 0 */
#define PALFILES_CYAN    0x7FE0 /* 0 255 255 */
#define PALFILES_GREY    0x0421 /* 8 8 8 */
#define PALFILES_MOD_DIR "zz_palette_test"
#define PALFILES_MOD_ID  "palettetest.files"

static int sPalFilesTime = 0;
static bool32 sPalFilesOk = TRUE;
static int sPalFilesCaptureColor = -1; /* a 15-bit colour: count its pixels in the next drawn frame */
static int sPalFilesCaptured = -1;
static ModEnabledSnapshot sPalFilesSaved; /* which mods were enabled before the fixture mod went in */

#define PALFILES_EXPECT(cond, ...)                                                                                                         \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[PALFILES] FAIL: ");                                                                                                   \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sPalFilesOk = FALSE;                                                                                                           \
        }                                                                                                                                  \
    } while (0)

/* After the frame is drawn: how many of its pixels have the colour asked for. */
static void PalFilesCapture(bool hasHudOverlay)
{
    u16 w = gDisplayWidth, h = gDisplayHeight;
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    u16 c = (u16)sPalFilesCaptureColor;
    /* the drawing paths widen 5 bits to 8 in different ways; all keep the 5 bits on top */
    u8 want[3] = { (u8)(c & 31), (u8)((c >> 5) & 31), (u8)((c >> 10) & 31) };
    int n = 0;
    if (rgb == NULL) {
        return;
    }
    if (sHasSeparateBg) {
        ComposeCompositeRgb(rgb, w, h, hasHudOverlay);
    } else {
        ComposeFramebufferRgb(rgb, gameImage, w, h, hasHudOverlay);
    }
    for (size_t i = 0; i < (size_t)w * h; i++) {
        n += ((rgb[i * 3] >> 3) == want[0] && (rgb[i * 3 + 1] >> 3) == want[1] && (rgb[i * 3 + 2] >> 3) == want[2]) ? 1 : 0;
    }
    free(rgb);
    sPalFilesCaptured = n;
    sPalFilesCaptureColor = -1;
}

/* A palette file as extracted (vanilla/ or legacy extracted/assets/, not the edited copies). */
static int PalFilesExtracted(const char *path, u16 *colors, int max)
{
    char full[1400];
    size_t size = 0;
    u8 *data = NULL;
    int n;
    char vanilla[1024];
    vanilla[0] = '\0';
    Platform_GetVanillaDir(vanilla, sizeof(vanilla));
    if (vanilla[0] != '\0') {
        snprintf(full, sizeof(full), "%s/%s", vanilla, path);
        data = AssetFiles_ReadFile(full, &size);
    }
    if (data == NULL) {
        snprintf(full, sizeof(full), "%s/%s", AssetFiles_Root(), path);
        data = AssetFiles_ReadFile(full, &size);
    }
    n = (data != NULL) ? AssetFiles_ParsePal(data, size, full, colors, max) : -1;
    free(data);
    return n;
}

/* `table` holds the extracted file, except colours first..last, which are `edited` (-1: none). */
static void PalFilesExpectTable(const char *path, const u16 *table, int count, int first, int last, int edited)
{
    u16 file[256];
    int n = PalFilesExtracted(path, file, 256);
    PALFILES_EXPECT(n == count, "%s: the extracted file has %d colours, expected %d", path, n, count);
    for (int i = 0; i < count && n == count; i++) {
        u16 want = (i >= first && i <= last) ? (u16)edited : file[i];
        if (table[i] != want) {
            PALFILES_EXPECT(FALSE, "%s colour %d: the table holds 0x%04X, expected 0x%04X", path, i, table[i], want);
            break;
        }
    }
}

/* A colour list holds the extracted file, except colours first..last, which are `edited`. */
static void PalFilesExpectList(const char *name, int first, int last, int edited)
{
    char path[160];
    const ColorList *l = Colors_Get(Colors_Find(name));
    PALFILES_EXPECT(l != NULL, "there is no colour list \"%s\"", name);
    if (l != NULL) {
        snprintf(path, sizeof(path), "colors/%s.pal", name);
        for (char *c = path + 7; *c != '\0' && strcmp(c, ".pal") != 0; c++) {
            if (*c == '.') {
                *c = '/'; /* the file of a list: its id as a path */
            }
        }
        PalFilesExpectTable(path, l->c555, l->count, first, last, edited);
    }
}

/* What the extracted files and the edited copies make: every table, colour by colour. */
static void PalFilesExpectEditedCopies(void)
{
    char path[64];
    PALFILES_EXPECT(PaletteStore_Count() == 11, "%d palette files, expected 11", PaletteStore_Count());
    PalFilesExpectList("sonic.normal", 1, 15, PALFILES_MAGENTA);
    for (int i = 1; i < Colors_GameListCount(); i++) {
        const ColorList *l = Colors_Get((u16)i);
        if (l != NULL && l->game && strcmp(l->name, "sonic.normal") != 0 && strncmp(l->name, "sonic.", 6) == 0) {
            PalFilesExpectList(l->name, -1, -1, 0);
        }
    }
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof(path), "stage_ui_singlepak_palettes/char_%d.pal", i);
        PalFilesExpectTable(path, sCharacterPalettes[i], 16, (i == 1) ? 5 : -1, (i == 1) ? 5 : -1, 0x0C41);
    }
    PalFilesExpectTable("data_1_3/gOptionsBgPalette.pal", gOptionsBgPalette, 256, 1, 255, PALFILES_GREEN);
    PalFilesExpectTable("data_1_2_2/gPalette_080D206C.pal", gPalette_080D206C, 16, -1, -1, 0);
    PalFilesExpectTable("data_1_2_2/gPalette_080D208C.pal", gPalette_080D208C, 16, 8, 8, 0x083F);
    PalFilesExpectTable("data_1_4/gPalette_080DBD90.pal", gPalette_080DBD90, 32, -1, -1, 0);
    PalFilesExpectTable("data_1_4/gPalette_080DBDD0.pal", gPalette_080DBDD0, 32, 31, 31, 0x07E2);
    PalFilesExpectTable("data_1_4/gPalette_080DBE10.pal", gPalette_080DBE10, 32, -1, -1, 0);
    PalFilesExpectTable("gb_player_gfx/sPalette_082B5344.pal", sPalette_082B5344, 256, 255, 255, 0x7FFF);
    /* the ROM's first colour of that palette is 0xFFDF: the file keeps the colour, not bit 15 */
    PALFILES_EXPECT(sPalette_082B5344[0] == 0x7FDF, "Game Boy Player palette colour 0 is 0x%04X, expected 0x7FDF", sPalette_082B5344[0]);
}

/* The reader takes JASC-PAL with LF or CRLF and refuses anything else, naming what is wrong. */
static void PalFilesExpectReader(void)
{
    static const struct {
        const char *text;
        int max, count;
        const char *reason;
    } kCases[] = {
        { "JASC-PAL\n0100\n2\n0 0 0\n255 255 255\n", 16, 2, NULL },
        { "JASC-PAL\r\n0100\r\n2\r\n0 0 0\r\n255 255 255\r\n\r\n\n", 16, 2, NULL },
        { "JASC-PAL\n0100\n2\n0 0 0\n255 255 255", 16, 2, NULL },
        { "JASC\n0100\n1\n0 0 0\n", 16, -1, "first line" },
        { "JASC-PAL\n0101\n1\n0 0 0\n", 16, -1, "second line" },
        { "JASC-PAL\n0100\n0\n", 16, -1, "third line" },
        { "JASC-PAL\n0100\n300\n", 256, -1, "third line" },
        { "JASC-PAL\n0100\n17\n", 16, -1, "17 colours; this palette has 16" },
        { "JASC-PAL\n0100\n2\n0 0 0\n", 16, -1, "2 colours announced, 1 given" },
        { "JASC-PAL\n0100\n1\n256 0 0\n", 16, -1, "colour 0 (line 4)" },
        { "JASC-PAL\n0100\n1\n1 2\n", 16, -1, "colour 0 (line 4)" },
        { "JASC-PAL\n0100\n1\n1 2 3 4\n", 16, -1, "colour 0 (line 4)" },
        { "JASC-PAL\n0100\n1\n-1 2 3\n", 16, -1, "colour 0 (line 4)" },
        { "JASC-PAL\n0100\n1\n1 2 3\n4 5 6\n", 16, -1, "more lines" },
    };
    for (size_t i = 0; i < ARRAY_COUNT(kCases); i++) {
        u16 colors[256];
        char reason[200] = "";
        int n = AssetFiles_ParsePalReason((const u8 *)kCases[i].text, strlen(kCases[i].text), colors, kCases[i].max, reason, sizeof(reason));
        PALFILES_EXPECT(n == kCases[i].count && (kCases[i].reason == NULL || strstr(reason, kCases[i].reason) != NULL),
                        "reader case %d: %d colours, reason '%s' (expected %d, '%s')", (int)i, n, reason, kCases[i].count,
                        (kCases[i].reason != NULL) ? kCases[i].reason : "");
        if (n == 2) {
            PALFILES_EXPECT(colors[0] == 0 && colors[1] == 0x7FFF, "reader case %d: colours 0x%04X 0x%04X", (int)i, colors[0], colors[1]);
        }
    }
}

/* Installs the fixture mod `fixtureDir` as <mods>/<modDir> with only it enabled (installed), or
 * takes it out and enables what was enabled before it went in; then the mods load again, as at
 * Reset Game. FALSE when it cannot be installed. */
static bool32 FixtureModSet(const char *fixtureDir, const char *modDir, const char *modId, bool32 installed)
{
    bool32 ok = TRUE;
    int count;
    if (installed) {
        ModLoader_SnapshotEnabled(&sPalFilesSaved);
        ok = ModLoader_InstallFixtureMod(fixtureDir, modDir);
    } else {
        ModLoader_RemoveFixtureMod(modDir);
    }
    ModLoader_RefreshDiscovery();
    count = ModLoader_GetModCount();
    for (int i = 0; i < count; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        bool8 saved = FALSE;
        bool32 enabled = (m != NULL) && strcmp(m->id, modId) == 0 && installed;
        if (m != NULL && !installed && ModLoader_SnapshotHas(&sPalFilesSaved, m->id, &saved)) {
            enabled = saved;
        }
        ModLoader_SetModEnabled(i, enabled);
    }
    ModLoader_SaveOrder(); /* Reload() reads the enabled set back from the order file */
    ModLoader_Reload();
    return ok;
}

static void PalFilesSetMod(bool32 installed)
{
    bool32 ok = FixtureModSet("tests/mods/palette_test", PALFILES_MOD_DIR, PALFILES_MOD_ID, installed);
    PALFILES_EXPECT(ok, "cannot install the fixture mod");
}

static double PalFilesStorageNumber(JsonValue *root, const char *key) { return Json_GetNumber(root, key, -1.0); }

static void PalFilesExpectString(JsonValue *root, const char *key, const char *want)
{
    const char *got = Json_GetString(root, key, "(missing)");
    PALFILES_EXPECT(strcmp(got, want) == 0, "Lua %s: '%s', expected '%s'", key, got, want);
}

/* With the fixture mod: its files replace the game's, one broken file is reported and changes nothing. */
static void PalFilesExpectMod(void)
{
    const char *modId = NULL;
    int count = 0;
    const ColorList *sonic = Colors_Get(Colors_Find("sonic.normal"));
    PALFILES_EXPECT(sonic != NULL && sonic->count == 16, "Sonic's colour list is missing with the mod");
    for (int i = 1; sonic != NULL && i < 16; i++) {
        PALFILES_EXPECT(sonic->c555[i] == PALFILES_CYAN, "Sonic's colour %d with the mod: 0x%04X, expected cyan", i, sonic->c555[i]);
    }
    for (int i = 0; i < 32; i++) {
        PALFILES_EXPECT(gPalette_080DBD90[i] == PALFILES_GREY, "gPalette_080DBD90 colour %d with the mod: 0x%04X, expected 0x0421", i,
                        gPalette_080DBD90[i]);
    }
    PalFilesExpectTable("stage_ui_singlepak_palettes/char_2.pal", sCharacterPalettes[2], 16, -1, -1, 0);
    PalFilesExpectTable("data_1_3/gOptionsBgPalette.pal", gOptionsBgPalette, 256, 1, 255, PALFILES_GREEN);
    PALFILES_EXPECT(sonic != NULL && strcmp(sonic->modId, PALFILES_MOD_ID) == 0, "Sonic's colour list should be the mod's (from '%s')",
                    (sonic != NULL && sonic->modId[0]) ? sonic->modId : "the game");
    PaletteStore_Colors(PaletteStore_Find("stage_ui_singlepak_palettes/char_2"), &count, &modId);
    PALFILES_EXPECT(modId == NULL, "char_2 should be the game's file, not '%s''s", (modId != NULL) ? modId : "");
    PALFILES_EXPECT(ModConsole_ErrorCount() == 1, "%d error(s) in the mod console, expected 1 (the broken char_2.pal)", ModConsole_ErrorCount());
}

static void PalFilesExpectLua(void)
{
    char path[1024];
    JsonValue *root;
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" PALFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    PALFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    PalFilesExpectString(root, "load_mod", PALFILES_MOD_ID); /* a colour list file is in force once its folder's files are read */
    PalFilesExpectString(root, "sonic_kind", "colors");
    PalFilesExpectString(root, "sonic_path", "colors/sonic/normal.pal");
    PalFilesExpectString(root, "sonic_color1", "#00ffff");
    PALFILES_EXPECT(PalFilesStorageNumber(root, "sonic_count") == 16, "Lua sonic_count %g", PalFilesStorageNumber(root, "sonic_count"));
    PalFilesExpectString(root, "sonic_mod", PALFILES_MOD_ID);
    PalFilesExpectString(root, "sonic_list", "#00ffff"); /* sa3.colors.get reads the same list */
    PALFILES_EXPECT(PalFilesStorageNumber(root, "opening_color0") == PALFILES_GREY, "Lua opening_color0 %g",
                    PalFilesStorageNumber(root, "opening_color0"));
    PALFILES_EXPECT(PalFilesStorageNumber(root, "opening_count") == 32, "Lua opening_count %g", PalFilesStorageNumber(root, "opening_count"));
    PalFilesExpectString(root, "opening_mod", PALFILES_MOD_ID);
    PalFilesExpectString(root, "char2_mod", "game");
    {
        int sonicLists = 0, gameLists = 0;
        for (int i = 1; i < Colors_GameListCount(); i++) {
            const ColorList *l = Colors_Get((u16)i);
            gameLists += (l != NULL && l->game);
            sonicLists += (l != NULL && l->game && strncmp(l->name, "sonic.", 6) == 0);
        }
        PALFILES_EXPECT(PalFilesStorageNumber(root, "list_sonic") == sonicLists, "Lua list_sonic %g, expected %d",
                        PalFilesStorageNumber(root, "list_sonic"), sonicLists);
        PALFILES_EXPECT(PalFilesStorageNumber(root, "list_all")
                            == PaletteStore_Count() + SpriteStore_FileCount() + TilemapStore_FileCount() + StageContentStore_FileCount()
                                + MiscStore_FileCount() + TablesStore_FileCount() + gameLists,
                        "Lua list_all %g (palettes, sprite files, tilemap files, stage content files, misc files, table files, colour lists)",
                        PalFilesStorageNumber(root, "list_all"));
    }
    PalFilesExpectString(root, "list_first", "data_1_4/gPalette_080DBD90.pal");
    PALFILES_EXPECT(Json_GetBool(root, "missing_is_nil", FALSE), "Lua: sa3.assets.get of a path that is no file is not nil");
    PALFILES_EXPECT(!Json_GetBool(root, "late_override_ok", TRUE)
                        && strstr(Json_GetString(root, "late_override_err", ""), "while content loads") != NULL,
                    "Lua: overriding a game file after load should be refused ('%s')", Json_GetString(root, "late_override_err", ""));
    Json_Free(root);
}

/* Once a frame, before it is drawn. -1 while the check runs, else 1 (pass) / 0 (fail). */
static int RunHeadlessPalFilesStep(void)
{
    int t = ++sPalFilesTime;
    if (t == 30) {
        TourStop options = { .what = TOUR_OPTIONS };
        TourEnter(&options); /* the options screen draws its sprites with gOptionsBgPalette */
    } else if (t == 130) {
        sPalFilesCaptureColor = PALFILES_GREEN;
    } else if (t == 131) {
        PALFILES_EXPECT(sPalFilesCaptured >= 200, "the options screen has %d green pixels, expected 200 or more", sPalFilesCaptured);
        printf("[PALFILES] options screen: %d green pixels\n", sPalFilesCaptured);
        PalFilesExpectEditedCopies();
        PalFilesExpectReader();
        TourLeave(); /* mods load with no screen and no sound running, as at Reset Game */
        PalFilesSetMod(TRUE);
        PalFilesExpectMod();
    } else if (t == 135) {
        PalFilesExpectLua(); /* its frame_update hook ran after the reload */
        PalFilesSetMod(FALSE);
        PalFilesExpectEditedCopies();
        PALFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in the mod console after the mod was taken out", ModConsole_ErrorCount());
        TourLeave();
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f, SONIC, TAILS);
    } else if (t == 340) {
        sPalFilesCaptureColor = PALFILES_MAGENTA; /* Sonic, drawn in his colour list */
    } else if (t == 341) {
        PALFILES_EXPECT(sPalFilesCaptured >= 100, "Sonic has %d magenta pixels, expected 100 or more", sPalFilesCaptured);
        printf("[PALFILES] stage: %d magenta pixels\n", sPalFilesCaptured);
        if (sPalFilesOk) {
            printf("[PALFILES] PASS (11 palettes and every colour list from files; edited copies on screen; a mod's files by path, Lua reads them)\n");
        }
        return sPalFilesOk ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_SPRITEFILES=1 (check SPRITEFILES): the sprites are the files (sprite_store.h): one
 * PNG per pose, an animation file per animation, a colour list per .pal. Run with
 * SA3_ASSETS_DIR=build/sprite_test, the edited copies scripts/assets/make_sprite_test_dir.py makes
 * (every other file is the extracted one):
 *   sprites/sonic/idle.lua    (Sonic stands with it at the start of 1-1) every variant shows pose
 *                             1.png for 60 frames, sets a hurtbox and loops
 *   sprites/sonic/idle/1.png  a 32x32 box, every pixel colour 15
 *   colors/sonic/normal.pal   colour 15 magenta
 * The store holds the edited files and everything else as extracted. Then the fixture mod
 * tests/mods/sprite_test replaces files by path: one pose (sonic/idle/1.png, a 16x16 box: only that
 * pose changes) and one animation (sonic/look_up.lua: its pose 2.png, looped). Its broken files are
 * each refused with a console error and the game's stay: an animation with a step the format does
 * not have (sonic/look_down), one that goes on with an animation that does not exist
 * (sonic/tag_action_hold), a pose that is not a PNG (sonic/spin_dash/1.png) and a colour list with
 * too few colours (sonic/atk_air). Its Lua reads the files back (sa3.assets.get / list) and is
 * refused sa3.assets.replace once the game has started. Taking the mod out puts the edited copies back,
 * and in 1-1 Sonic is a 32x32 magenta box. The reader refuses broken animation files with their
 * reasons.
 */
#define SPRITEFILES_ANIM    0 /* sonic/idle: the animation Sonic stands with at the start of 1-1 */
#define SPRITEFILES_LOOK_UP 1 /* sonic/look_up: the fixture mod replaces it */
#define SPRITEFILES_MOD_DIR "zz_sprite_test"
#define SPRITEFILES_MOD_ID  "spritetest.files"

static int sSpriteFilesTime = 0;
static bool32 sSpriteFilesOk = TRUE;

#define SPRITEFILES_EXPECT(cond, ...)                                                                                                      \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[SPRITEFILES] FAIL: ");                                                                                                \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sSpriteFilesOk = FALSE;                                                                                                        \
        }                                                                                                                                  \
    } while (0)

/* Every pixel of the indexed picture is `index`. */
static bool32 SpriteFilesBox(const Picture *p, int size, u8 index)
{
    if (p == NULL || p->pixels == NULL || p->width != size || p->height != size) {
        return FALSE;
    }
    for (int i = 0; i < size * size; i++) {
        if (p->pixels[i] != index) {
            return FALSE;
        }
    }
    return TRUE;
}

static const char *SpriteFilesModOf(const char *path)
{
    const char *m = SpriteStore_FileMod(SpriteStore_FindFile(path));
    return m ? m : "the game";
}

/* The animation's definition file in force is that folder's (NULL: the game's own). */
static bool32 SpriteFilesReplacedBy(const char *id, const char *folder)
{
    int by = Content_ReplacedBy(&gContentAnimations, id);
    if (folder == NULL) {
        return by < 0 || by == 0;
    }
    return by > 0 && strcmp(Content_FolderName(by), folder) == 0;
}

/* The edited copies: Sonic's idle shows one 32x32 box in colour 15 of his list, which is magenta. */
static void SpriteFilesExpectEditedCopies(void)
{
    const int skip[] = { SPRITEFILES_ANIM };
    SpriteStoreAnim a;
    u16 sonic = Colors_Find("sonic.normal");
    const ColorList *l = Colors_Get(sonic);
    char path[1400];
    JsonValue *extracted;
    int variants;
    snprintf(path, sizeof(path), "%s/sprites/sonic/idle.lua", AssetFiles_Root());
    extracted = LuaData_ParseFile(path, NULL, 0);
    variants = (extracted != NULL && Json_Get(extracted, "variants") != NULL) ? (int)Json_Get(extracted, "variants")->count : -1;
    Json_Free(extracted);
    SPRITEFILES_EXPECT(SpriteStore_GetAnim(SPRITEFILES_ANIM, &a) && a.variantCount == variants && a.frameCount == 1,
                       "sonic/idle has %d variants and %d frames, expected %d and 1", a.variantCount, a.frameCount, variants);
    if (a.frameCount == 1) {
        const Picture *p = Picture_Get(a.frames[0].picture);
        SPRITEFILES_EXPECT(SpriteFilesBox(p, 32, 15), "sonic/idle/1.png is not a 32x32 box of colour 15");
        SPRITEFILES_EXPECT(a.frames[0].originX == 16 && a.frames[0].originY == 32, "sonic/idle's origin is %d,%d, expected 16,32 (bottom)",
                           a.frames[0].originX, a.frames[0].originY);
        SPRITEFILES_EXPECT(p != NULL && p->list == sonic, "sonic/idle/1.png is not drawn in Sonic's colour list");
    }
    SPRITEFILES_EXPECT(l != NULL && l->c555[15] == PALFILES_MAGENTA, "Sonic's colour 15 is 0x%04X, expected magenta", l ? l->c555[15] : 0);
    SPRITEFILES_EXPECT(strcmp(SpriteFilesModOf("sprites/sonic/idle/1.png"), "the game") == 0, "sonic/idle/1.png should be the game's");
    SPRITEFILES_EXPECT(SpriteStore_GetAnim(SPRITEFILES_LOOK_UP, &a) && a.frameCount > 1, "sonic/look_up should be the game's");
    SPRITEFILES_EXPECT(RomLoader_GetData() == NULL, "RomLoader_GetData() must be NULL at runtime");
    SPRITEFILES_EXPECT(AssetsVerifyAnimations(skip, 1) == 0, "the animations that were not edited failed verification");
}

/* With the fixture mod: its files in force, its broken ones refused. */
static void SpriteFilesExpectMod(void)
{
    SpriteStoreAnim a;
    int poseFrames = 0, boxes = 0;
    SPRITEFILES_EXPECT(SpriteStore_GetAnim(SPRITEFILES_ANIM, &a) && a.frameCount == 1, "sonic/idle should keep the edited animation");
    if (a.frameCount == 1) {
        const Picture *p = Picture_Get(a.frames[0].picture);
        SPRITEFILES_EXPECT(SpriteFilesBox(p, 16, 14) && p->list == COLORS_NONE,
                           "sonic/idle/1.png should be the mod's 16x16 box, in its own colours (its PNG's are not Sonic's)");
    }
    SPRITEFILES_EXPECT(strcmp(SpriteFilesModOf("sprites/sonic/idle/1.png"), SPRITEFILES_MOD_ID) == 0, "sonic/idle/1.png is %s's",
                       SpriteFilesModOf("sprites/sonic/idle/1.png"));
    /* one pose replaced: every frame of every animation that shows the game's file shows the mod's */
    for (int n = 0; n < NUM_SPRITE_ANIMATIONS; n++) {
        if (!SpriteStore_GetAnim(n, &a) || strcmp(SpriteStore_AnimName(n), "sonic.idle") != 0) {
            continue;
        }
        for (int f = 0; f < a.frameCount; f++) {
            poseFrames += (a.frameFiles[f] != NULL && strcmp(a.frameFiles[f], "1.png") == 0);
            boxes += SpriteFilesBox(Picture_Get(a.frames[f].picture), 16, 14);
        }
    }
    SPRITEFILES_EXPECT(poseFrames == boxes && boxes > 0, "%d of %d frames of pose 1.png show the mod's box", boxes, poseFrames);
    SPRITEFILES_EXPECT(SpriteStore_GetAnim(SPRITEFILES_LOOK_UP, &a) && a.variantCount == 1 && a.frameCount == 1
                           && strcmp(a.frameFiles[0], "2.png") == 0,
                       "sonic/look_up should be the mod's (pose 2.png, looped)");
    SPRITEFILES_EXPECT(SpriteFilesReplacedBy("sonic.look_up", SPRITEFILES_MOD_ID), "sonic/look_up.lua is not %s's", SPRITEFILES_MOD_ID);
    SPRITEFILES_EXPECT(SpriteFilesReplacedBy("sonic.look_down", NULL), "the broken sonic/look_down.lua was taken");
    SPRITEFILES_EXPECT(SpriteFilesReplacedBy("sonic.tag_action_hold", NULL), "the broken sonic/tag_action_hold.lua was taken");
    SPRITEFILES_EXPECT(strcmp(SpriteFilesModOf("sprites/sonic/spin_dash/1.png"), "the game") == 0, "the broken sonic/spin_dash/1.png was taken");
    SPRITEFILES_EXPECT(Colors_Get(Colors_Find("sonic.atk_air"))->modId[0] == '\0', "the broken colors/sonic/atk_air.pal was taken");
    SPRITEFILES_EXPECT(ModConsole_ErrorCount() == 4, "%d error(s) in the mod console, expected 4 (look_down, tag_action_hold, spin_dash/1.png, atk_air)",
                       ModConsole_ErrorCount());
}

static void SpriteFilesExpectString(JsonValue *root, const char *key, const char *want)
{
    const char *got = Json_GetString(root, key, "(missing)");
    SPRITEFILES_EXPECT(strcmp(got, want) == 0, "Lua %s: '%s', expected '%s'", key, got, want);
}

static void SpriteFilesExpectNumber(JsonValue *root, const char *key, double want)
{
    double got = Json_GetNumber(root, key, -12345.0);
    SPRITEFILES_EXPECT(got == want, "Lua %s: %g, expected %g", key, got, want);
}

static void SpriteFilesExpectLua(void)
{
    char path[1024];
    JsonValue *root;
    int sonicFiles = 0, gameLists = 0;
    for (int i = 0; i < SpriteStore_FileCount(); i++) {
        sonicFiles += strncmp(SpriteStore_FilePath(i), "sprites/sonic/", 14) == 0;
    }
    for (int i = 1; i < Colors_GameListCount(); i++) {
        gameLists += (Colors_Get((u16)i) != NULL && Colors_Get((u16)i)->game);
    }
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" SPRITEFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    SPRITEFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    SpriteFilesExpectString(root, "pose_kind", "picture");
    SpriteFilesExpectString(root, "pose_mod", SPRITEFILES_MOD_ID);
    SpriteFilesExpectNumber(root, "pose_width", 16);
    SpriteFilesExpectNumber(root, "pose_pixels", 16 * 16);
    SpriteFilesExpectNumber(root, "pose_pixel_1", 14);
    SpriteFilesExpectString(root, "pose_list", "none");
    SpriteFilesExpectString(root, "anim_kind", "animation");
    SpriteFilesExpectString(root, "anim_mod", SPRITEFILES_MOD_ID);
    SpriteFilesExpectString(root, "anim_name", "sonic.look_up");
    SpriteFilesExpectNumber(root, "anim_variants", 1);
    SpriteFilesExpectString(root, "anim_first_op", "show");
    SpriteFilesExpectNumber(root, "anim_first_time", 30);
    SpriteFilesExpectString(root, "anim_second_op", "loop");
    SpriteFilesExpectNumber(root, "anim_frame_width", 32);
    SpriteFilesExpectString(root, "anim_colors", "sonic.normal");
    SpriteFilesExpectString(root, "down_mod", "game");
    SpriteFilesExpectString(root, "colors_kind", "colors");
    SpriteFilesExpectString(root, "colors_15", "#ff00ff");
    SpriteFilesExpectNumber(root, "list_sonic", sonicFiles);
    SpriteFilesExpectNumber(root, "list_all",
                            PaletteStore_Count() + SpriteStore_FileCount() + TilemapStore_FileCount() + StageContentStore_FileCount()
                                + MiscStore_FileCount() + TablesStore_FileCount() + gameLists);
    SPRITEFILES_EXPECT(!Json_GetBool(root, "late_override_ok", TRUE)
                           && strstr(Json_GetString(root, "late_override_err", ""), "while content loads") != NULL,
                       "Lua: replacing a sprite file after the start should be refused ('%s')", Json_GetString(root, "late_override_err", ""));
    Json_Free(root);
}

/* The reader's rules (sprite_store.h): each broken animation is refused with its reason. */
static void SpriteFilesExpectReader(void)
{
    static const struct {
        const char *script; /* the one variant's steps; NULL: `whole` is the file */
        const char *whole;
        const char *reason; /* NULL: accepted */
    } kCases[] = {
        { "{ show = '1.png', time = 1 }, { ['end'] = true }", NULL, NULL },
        { "{ show = 'none', time = 3 }, { sound = 'se.spin_attack' }, { loop = 0 }", NULL, NULL },
        { "{ colors = 'sonic.tag_action_hold' }, { show = '2.png', time = 1, origin = 'center' }, { ['goto'] = 'sonic.look_up', variant = 0 }",
          NULL, NULL },
        { "{ look = 'none' }, { attack = { -1, -2, 3, 4 } }, { move = { 1, -1 } }, { priority = 2 }, { order = 5 }, "
          "{ show = '1.png', time = 1, hurtbox = { -1000, -1024, 1024, 900 }, hitboxes = { ['2'] = { 0, 0, 1, 1 } }, collision = { 300, 1024 } }, "
          "{ show = '1.png', time = 1, collision = 'curled' }, { show = '1.png', time = 1, collision = 'none', hurtbox = 'none' }, { ['end'] = true }",
          NULL, NULL },
        { NULL, "return { same_as = 'sonic.look_up', variants = {} }", NULL },
        { NULL, "return { 1, 2 }", "an animation is a table of fields" },
        { NULL, "return { same_as = 'no.such' }", "\"same_as\" names no other animation" },
        { NULL, "return { same_as = 0 }", "\"same_as\" names no other animation" },
        { NULL, "return { variants = {} }", "\"variants\" is a list of 1..256 variants" },
        { NULL, "return { colors = 'no.such', variants = { { { show = '1.png', time = 1 }, { ['end'] = true } } } }", "there is no colour list \"no.such\"" },
        { NULL, "return { origin = { 1 }, variants = { { { show = '1.png', time = 1 }, { ['end'] = true } } } }", "\"origin\" is {x, y}, \"center\" or \"bottom\"" },
        { "{ jump = 1 }, { ['end'] = true }", NULL, "not a step this format has" },
        { "{ show = '1.png' }, { ['end'] = true }", NULL, "\"time\" is a whole number of game frames, 1..65535" },
        { "{ show = '1.png', time = 0 }, { ['end'] = true }", NULL, "\"time\" is a whole number of game frames, 1..65535" },
        { "{ show = '99.png', time = 1 }, { ['end'] = true }", NULL, "picture 99.png: no such file" },
        { "{ show = 5, time = 1 }, { ['end'] = true }", NULL, "\"show\" names a picture (\"1.png\") or \"none\"" },
        { "{ show = '1.png', time = 1 }", NULL, "does not end with \"end\", \"loop\" or \"goto\"" },
        { "{ show = '1.png', time = 1 }, { ['end'] = true }, { ['end'] = true }", NULL, "comes after the variant's end" },
        { "{ priority = 1 }, { loop = 0 }", NULL, "a loop needs a \"show\" between its step and itself" },
        { "{ show = '1.png', time = 1 }, { loop = 5 }", NULL, "\"loop\" names an earlier step of the variant" },
        { "{ colors = 'no.such' }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "there is no colour list \"no.such\"" },
        { "{ look = 'no_such_look' }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "there is no look \"no_such_look\"" },
        { "{ look = 3 }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"look\" is a look's id or \"none\"" },
        { "{ hurtbox = { 0, 0, 0, 1025 } }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"hurtbox\" bottom 1025 is past its limit, -1024..1024" },
        { "{ show = '1.png', time = 1, attack = { -1025, 0, 0, 0 } }, { ['end'] = true }", NULL, "\"attack\" left -1025 is past its limit, -1024..1024" },
        { "{ hitboxes = { ['16'] = { 0, 0, 0, 0 } } }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"hitboxes\" numbers its boxes 2..15" },
        { "{ hitboxes = { ['1'] = { 0, 0, 1, 1 } } }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "box 1 \"attack\"" },
        { "{ show = '1.png', time = 1, hitbox = { -6, -14, 6, 14 } }, { ['end'] = true }", NULL, "\"hitbox\" is no longer read: the hurtbox (box 0) is \"hurtbox\"" },
        { "{ show = '1.png', time = 1, collision = { 12, 1026 } }, { ['end'] = true }", NULL, "\"collision\" height 1026 is past its limit, 2..1024" },
        { "{ show = '1.png', time = 1, collision = { 0, 20 } }, { ['end'] = true }", NULL, "\"collision\" width 0 is past its limit, 2..1024" },
        { "{ collision = { 12, 20 } }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"collision\" goes on a \"show\" step" },
        { "{ sound = 109 }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"sound\" is a sound cue's id" },
        { "{ priority = 4 }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"priority\" is 0..3" },
        { "{ order = 32 }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"order\" is 0..31" },
        { "{ show = '1.png', time = 1 }, { ['goto'] = 'no.such', variant = 0 }", NULL, "there is no animation \"no.such\"" },
        { "{ show = '1.png', time = 1 }, { ['goto'] = 0, variant = 0 }", NULL, "there is no animation" },
        { "{ show = '1.png', time = 1 }, { ['goto'] = 'sonic.look_up', variant = 256 }", NULL, "\"variant\" is 0..255" },
        { "{ move = 3 }, { show = '1.png', time = 1 }, { ['end'] = true }", NULL, "\"move\" is {x, y}" },
    };
    int number = SpriteStore_NewNumber();
    for (size_t i = 0; number >= 0 && i < ARRAY_COUNT(kCases); i++) {
        char text[1200], reason[400] = "";
        JsonValue *root;
        bool32 ok;
        if (kCases[i].script != NULL) {
            snprintf(text, sizeof(text), "return { variants = { { %s } } }", kCases[i].script);
        } else {
            snprintf(text, sizeof(text), "%s", kCases[i].whole);
        }
        root = LuaData_ParseBuffer(text, strlen(text), "spritefiles/reader.lua", reason, sizeof(reason));
        ok = (root != NULL)
             && SpriteStore_Build(number, "spritefiles.reader", root, "sprites/sonic/idle", TRUE, -1, NULL, 0, "", reason, sizeof(reason));
        Json_Free(root);
        if (kCases[i].reason == NULL) {
            SPRITEFILES_EXPECT(ok, "reader case %d should be accepted: %s", (int)i, reason);
        } else {
            SPRITEFILES_EXPECT(!ok && strstr(reason, kCases[i].reason) != NULL, "reader case %d: '%s', expected '%s'", (int)i,
                               ok ? "accepted" : reason, kCases[i].reason);
        }
    }
    SPRITEFILES_EXPECT(number >= 0, "no animation number is free for the reader cases");
    if (number >= 0) {
        SpriteStore_Free(number);
    }
}

static void SpriteFilesSetMod(bool32 installed)
{
    bool32 ok = FixtureModSet("tests/mods/sprite_test", SPRITEFILES_MOD_DIR, SPRITEFILES_MOD_ID, installed);
    SPRITEFILES_EXPECT(ok, "cannot install the fixture mod");
}

static int RunHeadlessSpriteFilesStep(void)
{
    int t = ++sSpriteFilesTime;
    if (t == 30) {
        SpriteFilesExpectEditedCopies();
        SpriteFilesExpectReader();
        TourLeave(); /* mods load with no screen and no sound running, as at Reset Game */
        SpriteFilesSetMod(TRUE);
        SpriteFilesExpectMod();
    } else if (t == 34) {
        SpriteFilesExpectLua(); /* its frame_update hook ran after the reload */
        SpriteFilesSetMod(FALSE);
        SpriteFilesExpectEditedCopies();
        SPRITEFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in the mod console after the mod was taken out", ModConsole_ErrorCount());
        TourLeave();
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f, SONIC, TAILS);
    } else if (t == 240) {
        sPalFilesCaptureColor = PALFILES_MAGENTA; /* Sonic: colour 15 of his list */
    } else if (t == 241) {
        const Sprite2 *s = (gPlayers[PLAYER_1].spriteInfoBody != NULL) ? &gPlayers[PLAYER_1].spriteInfoBody->s : NULL;
        printf("[SPRITEFILES] stage: Sonic shows animation %d variant %d frame %d; %d magenta pixels\n", s ? s->anim : -1, s ? s->variant : -1,
               s ? (int)s->frameNum : -1, sPalFilesCaptured);
        SPRITEFILES_EXPECT(s != NULL && s->anim == SPRITEFILES_ANIM, "Sonic shows animation %d, expected %d", s ? s->anim : -1, SPRITEFILES_ANIM);
        SPRITEFILES_EXPECT(sPalFilesCaptured >= 900, "Sonic has %d magenta pixels, expected a 32x32 box (900 or more)", sPalFilesCaptured);
        if (sSpriteFilesOk) {
            printf("[SPRITEFILES] PASS (every animation, pose and colour list from files; edited copies on screen; a mod's pose, "
                   "animation and colours by path, broken ones refused, Lua reads them)\n");
        }
        return sSpriteFilesOk ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_TILEMAPFILES=1 (check TILEMAPFILES, Rule 9 item 5): stage foregrounds, stage BG
 * whole pictures, and menu/title/cutscene tilemaps are loaded from portable files in vanilla/
 * (tilemap_store.h). Run with SA3_ASSETS_DIR=build/tilemap_test, which holds edited copies of:
 *   (a) backgrounds/zone_1_act_1_bg0/layer.png + palette.pal (solid magenta 0x7C1F)
 *   (b) stages/zone_1_act_1_fg/tiles.png + palette.pal       (solid green   0x03E0)
 *   (c) tilemaps/unknown_358/tiles.png + palette.pal         (solid cyan    0x7FE0 on Options)
 *   (d) mod/ (temp fixture mod exercising sa3.assets.list / get / replace round-trip)
 */
#define TILEMAPFILES_MOD_DIR "zz_tilemap_test"
#define TILEMAPFILES_MOD_ID  "tilemaptest.files"

static int sTilemapFilesTime = 0;
static bool32 sTilemapFilesOk = TRUE;

#define TILEMAPFILES_EXPECT(cond, ...)                                                                                                     \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[TILEMAPFILES] FAIL: ");                                                                                               \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sTilemapFilesOk = FALSE;                                                                                                       \
        }                                                                                                                                  \
    } while (0)

static void TilemapFilesExpectLua(void)
{
    char path[1088];
    JsonValue *root;
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" TILEMAPFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    TILEMAPFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    TILEMAPFILES_EXPECT(Json_GetNumber(root, "bg_list_count", 0) >= 26, "sa3.assets.list('backgrounds/') returned %g, expected >= 26",
                        Json_GetNumber(root, "bg_list_count", 0));
    TILEMAPFILES_EXPECT(Json_GetNumber(root, "stage_list_count", 0) >= 48, "sa3.assets.list('stages/') returned %g, expected >= 48",
                        Json_GetNumber(root, "stage_list_count", 0));
    TILEMAPFILES_EXPECT(Json_GetNumber(root, "tm_list_count", 0) >= 100, "sa3.assets.list('tilemaps/') returned %g, expected >= 100",
                        Json_GetNumber(root, "tm_list_count", 0));
    TILEMAPFILES_EXPECT(strcmp(Json_GetString(root, "bg_kind", ""), "bg_picture") == 0, "bg_picture kind '%s'",
                        Json_GetString(root, "bg_kind", ""));
    TILEMAPFILES_EXPECT(Json_GetNumber(root, "bg_width", 0) > 0 && Json_GetNumber(root, "bg_height", 0) > 0, "bg_picture size %gx%g",
                        Json_GetNumber(root, "bg_width", 0), Json_GetNumber(root, "bg_height", 0));
    TILEMAPFILES_EXPECT(strcmp(Json_GetString(root, "bg_mod", ""), TILEMAPFILES_MOD_ID) == 0, "replaced bg mod '%s', expected '%s'",
                        Json_GetString(root, "bg_mod", ""), TILEMAPFILES_MOD_ID);
    TILEMAPFILES_EXPECT(strcmp(Json_GetString(root, "stage_tiles_kind", ""), "tileset") == 0, "stage tiles kind '%s'",
                        Json_GetString(root, "stage_tiles_kind", ""));
    TILEMAPFILES_EXPECT(Json_GetNumber(root, "stage_tiles_size", 0) > 0, "stage tiles size %g",
                        Json_GetNumber(root, "stage_tiles_size", 0));
    TILEMAPFILES_EXPECT(strcmp(Json_GetString(root, "menu_tiles_kind", ""), "tileset") == 0, "menu tiles kind '%s'",
                        Json_GetString(root, "menu_tiles_kind", ""));
    TILEMAPFILES_EXPECT(!Json_GetBool(root, "late_replace_ok", TRUE)
                            && strstr(Json_GetString(root, "late_replace_err", ""), "while content loads") != NULL,
                        "late sa3.assets.replace should be refused ('%s')", Json_GetString(root, "late_replace_err", ""));
    Json_Free(root);
}

static int RunHeadlessTilemapFilesStep(void)
{
    int t = ++sTilemapFilesTime;
    if (t == 20) {
        TILEMAPFILES_EXPECT(TilemapStore_FileCount() > 500, "TilemapStore_FileCount()=%d, expected > 500", TilemapStore_FileCount());
        TILEMAPFILES_EXPECT(TilemapStore_GetPicture(TM_LEVEL_BG0(LEVEL_INDEX(ZONE_1, ACT_1))) != NULL,
                            "Zone 1 Act 1 BG0 should be a BgPicture layer");
        TourStop options = { .what = TOUR_OPTIONS };
        TourEnter(&options);
    } else if (t == 110) {
        sPalFilesCaptureColor = PALFILES_CYAN; /* edited menu tilemap (unknown_358) */
    } else if (t == 111) {
        printf("[TILEMAPFILES] options menu tilemap: %d cyan pixels\n", sPalFilesCaptured);
        TILEMAPFILES_EXPECT(sPalFilesCaptured >= 200, "Options menu tilemap has %d cyan pixels, expected >= 200", sPalFilesCaptured);
        TourLeave();
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f, SONIC, TAILS);
    } else if (t == 280) {
        sPalFilesCaptureColor = PALFILES_MAGENTA; /* edited stage BG whole-picture PNG (zone_1_act_1_bg0) */
    } else if (t == 281) {
        printf("[TILEMAPFILES] stage BG picture: %d magenta pixels\n", sPalFilesCaptured);
        TILEMAPFILES_EXPECT(sPalFilesCaptured >= 500, "Stage BG picture has %d magenta pixels, expected >= 500", sPalFilesCaptured);
        sPalFilesCaptureColor = PALFILES_GREEN; /* edited stage FG tileset PNG + .pal (zone_1_act_1_fg) */
    } else if (t == 282) {
        printf("[TILEMAPFILES] stage FG tileset: %d green pixels\n", sPalFilesCaptured);
        TILEMAPFILES_EXPECT(sPalFilesCaptured >= 500, "Stage FG tileset has %d green pixels, expected >= 500", sPalFilesCaptured);
        TourLeave();
        {
            const char *assetsDir = getenv("SA3_ASSETS_DIR");
            char modFixture[1088];
            TILEMAPFILES_EXPECT(assetsDir != NULL && assetsDir[0] != '\0', "SA3_ASSETS_DIR is not set");
            if (assetsDir != NULL && assetsDir[0] != '\0') {
                snprintf(modFixture, sizeof(modFixture), "%s/mod", assetsDir);
                TILEMAPFILES_EXPECT(FixtureModSet(modFixture, TILEMAPFILES_MOD_DIR, TILEMAPFILES_MOD_ID, TRUE),
                                    "cannot install TILEMAPFILES fixture mod from %s", modFixture);
            }
        }
    } else if (t == 286) {
        TilemapFilesExpectLua();
        FixtureModSet("", TILEMAPFILES_MOD_DIR, TILEMAPFILES_MOD_ID, FALSE);
        TILEMAPFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in mod console after removing TILEMAPFILES fixture mod",
                            ModConsole_ErrorCount());
        if (sTilemapFilesOk) {
            printf("[TILEMAPFILES] PASS (stage BG whole picture, stage FG tileset+pal, menu tilemap, and sa3.assets.list/get/replace verified)\n");
        }
        return sTilemapFilesOk ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_STAGEFILES=1 (check STAGEFILES, Rule 9 item 5): stage entity/ring placements and
 * 73-slot level tables are loaded from portable files in vanilla/stages/ (stage_content_store.h).
 * Run with SA3_ASSETS_DIR=build/stagefiles_test, which holds edited copies of:
 *   (a) stages/contents.lua (Zone 1 Act 1 respawn X shifted from 144 to 176)
 *   (b) stages/zone_1_act_1_fg/entities.tmj (ring placed directly at (176, 360) on Sonic's spawn)
 *   (c) mod/ (fixture mod exercising sa3.assets.list / get / replace round-trip)
 */
#define STAGEFILES_MOD_DIR  "zz_stagefiles_test"
#define STAGEFILES_MOD_ID   "stagefiles.test"
#define STAGEFILES_EXPECT_X 176

static int sStageFilesTime = 0;
static bool32 sStageFilesOk = TRUE;

#define STAGEFILES_EXPECT(cond, ...)                                                                                                       \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[STAGEFILES] FAIL: ");                                                                                                 \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sStageFilesOk = FALSE;                                                                                                         \
        }                                                                                                                                  \
    } while (0)

static void StageFilesExpectLua(void)
{
    char path[1088];
    JsonValue *root;
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" STAGEFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    STAGEFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    STAGEFILES_EXPECT(Json_GetBool(root, "has_entities_in_list", FALSE),
                      "sa3.assets.list('stages/') missing stages/zone_1_act_1_fg/entities.tmj");
    STAGEFILES_EXPECT(Json_GetBool(root, "has_contents_in_list", FALSE), "sa3.assets.list('stages/') missing stages/contents.lua");
    STAGEFILES_EXPECT(strcmp(Json_GetString(root, "ent_kind", ""), "stage_entities") == 0, "entities kind '%s'",
                      Json_GetString(root, "ent_kind", ""));
    STAGEFILES_EXPECT(strcmp(Json_GetString(root, "ent_mod", ""), STAGEFILES_MOD_ID) == 0, "replaced entities mod '%s', expected '%s'",
                      Json_GetString(root, "ent_mod", ""), STAGEFILES_MOD_ID);
    STAGEFILES_EXPECT(Json_GetNumber(root, "ent_rings", 0) > 0, "entities rings count %g", Json_GetNumber(root, "ent_rings", 0));
    STAGEFILES_EXPECT(strcmp(Json_GetString(root, "cnt_kind", ""), "stage_contents") == 0, "contents kind '%s'",
                      Json_GetString(root, "cnt_kind", ""));
    STAGEFILES_EXPECT(Json_GetNumber(root, "cnt_levels", 0) == 73, "contents levels %g, expected 73", Json_GetNumber(root, "cnt_levels", 0));
    STAGEFILES_EXPECT(!Json_GetBool(root, "late_replace_ok", TRUE)
                          && strstr(Json_GetString(root, "late_replace_err", ""), "while content loads") != NULL,
                      "late sa3.assets.replace should be refused ('%s')", Json_GetString(root, "late_replace_err", ""));
    Json_Free(root);
}

extern const Vec2_u16 *gRespawnPositions[NUM_LEVEL_IDS];

static int RunHeadlessStageFilesStep(void)
{
    int t = ++sStageFilesTime;
    if (t == 20) {
        STAGEFILES_EXPECT(StageContentStore_FileCount() >= 49, "StageContentStore_FileCount()=%d, expected >= 49",
                          StageContentStore_FileCount());
        STAGEFILES_EXPECT(gRespawnPositions[LEVEL_INDEX(ZONE_1, ACT_1)] != NULL
                              && gRespawnPositions[LEVEL_INDEX(ZONE_1, ACT_1)][0].x == STAGEFILES_EXPECT_X,
                          "Zone 1 Act 1 respawn X is %u, expected %d",
                          gRespawnPositions[LEVEL_INDEX(ZONE_1, ACT_1)] ? (unsigned)gRespawnPositions[LEVEL_INDEX(ZONE_1, ACT_1)][0].x : 0u,
                          STAGEFILES_EXPECT_X);
        TourLeave();
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_16_9, 1.0f, SONIC, TAILS);
    } else if (t == 160) {
        s32 px = I(gPlayers[PLAYER_1].qWorldX);
        printf("[STAGEFILES] Zone 1 Act 1: Sonic X=%d (expected ~%d), rings=%u\n", (int)px, STAGEFILES_EXPECT_X, (unsigned)gStageData.rings);
        STAGEFILES_EXPECT(px >= STAGEFILES_EXPECT_X - 8 && px <= STAGEFILES_EXPECT_X + 8,
                          "Sonic spawned at X=%d, expected near %d (from edited stages/contents.lua)", (int)px, STAGEFILES_EXPECT_X);
        STAGEFILES_EXPECT(gStageData.rings >= 1, "Sonic has %u rings, expected >= 1 (from ring placed at spawn in edited entities.tmj)",
                          (unsigned)gStageData.rings);
        TourLeave();
        {
            const char *assetsDir = getenv("SA3_ASSETS_DIR");
            char modFixture[1088];
            STAGEFILES_EXPECT(assetsDir != NULL && assetsDir[0] != '\0', "SA3_ASSETS_DIR is not set");
            if (assetsDir != NULL && assetsDir[0] != '\0') {
                snprintf(modFixture, sizeof(modFixture), "%s/mod", assetsDir);
                STAGEFILES_EXPECT(FixtureModSet(modFixture, STAGEFILES_MOD_DIR, STAGEFILES_MOD_ID, TRUE),
                                    "cannot install STAGEFILES fixture mod from %s", modFixture);
            }
        }
    } else if (t == 164) {
        StageFilesExpectLua();
        FixtureModSet("", STAGEFILES_MOD_DIR, STAGEFILES_MOD_ID, FALSE);
        STAGEFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in mod console after removing STAGEFILES fixture mod",
                            ModConsole_ErrorCount());
        if (sStageFilesOk) {
            printf("[STAGEFILES] PASS (edited entities.tmj ring at spawn, edited contents.lua respawn X, and sa3.assets.list/get/replace verified)\n");
        }
        return sStageFilesOk ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_MISCFILES=1 (check MISCFILES, Rule 9 item 5): demos, special stage courses/HUD,
 * bonus capsule tables, player tile info, debug ASCII, and character select palettes are loaded
 * from portable files in vanilla/ (misc_store.h). Run with SA3_ASSETS_DIR=build/miscfiles_test.
 */
#define MISCFILES_MOD_DIR "zz_miscfiles_test"
#define MISCFILES_MOD_ID  "miscfiles.test"

static int sMiscFilesTime = 0;
static bool32 sMiscFilesOk = TRUE;

#define MISCFILES_EXPECT(cond, ...)                                                                                                        \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[MISCFILES] FAIL: ");                                                                                                  \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sMiscFilesOk = FALSE;                                                                                                          \
        }                                                                                                                                  \
    } while (0)

extern const void *gDemoRecordings[6];
extern u16 gUnknown_08E2EE50[10][16];
extern u16 sTileInfoShields[4][2];

static void MiscFilesExpectLua(void)
{
    char path[1088];
    JsonValue *root;
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" MISCFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    MISCFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    MISCFILES_EXPECT(Json_GetNumber(root, "demo_list_count", 0) == 6, "demos/ list count %g, expected 6",
                     Json_GetNumber(root, "demo_list_count", 0));
    MISCFILES_EXPECT(Json_GetNumber(root, "ss_list_count", 0) == 8, "special_stage/ list count %g, expected 8",
                     Json_GetNumber(root, "ss_list_count", 0));
    MISCFILES_EXPECT(Json_GetNumber(root, "misc_list_count", 0) >= 9, "misc/ list count %g, expected >= 9",
                     Json_GetNumber(root, "misc_list_count", 0));
    MISCFILES_EXPECT(strcmp(Json_GetString(root, "demo_kind", ""), "demo") == 0, "demo kind '%s'",
                     Json_GetString(root, "demo_kind", ""));
    MISCFILES_EXPECT(Json_GetNumber(root, "demo_frames", 0) > 0, "demo frames %g", Json_GetNumber(root, "demo_frames", 0));
    MISCFILES_EXPECT(strcmp(Json_GetString(root, "course_kind", ""), "special_stage_course") == 0, "course kind '%s'",
                     Json_GetString(root, "course_kind", ""));
    MISCFILES_EXPECT(Json_GetNumber(root, "course_objects", 0) > 0, "course objects %g", Json_GetNumber(root, "course_objects", 0));
    MISCFILES_EXPECT(strcmp(Json_GetString(root, "pal_kind", ""), "palette") == 0, "pal kind '%s'",
                     Json_GetString(root, "pal_kind", ""));
    MISCFILES_EXPECT(strcmp(Json_GetString(root, "pal_mod", ""), MISCFILES_MOD_ID) == 0, "replaced pal mod '%s', expected '%s'",
                     Json_GetString(root, "pal_mod", ""), MISCFILES_MOD_ID);
    MISCFILES_EXPECT(!Json_GetBool(root, "late_replace_ok", TRUE)
                         && strstr(Json_GetString(root, "late_replace_err", ""), "while content loads") != NULL,
                     "late sa3.assets.replace should be refused ('%s')", Json_GetString(root, "late_replace_err", ""));
    Json_Free(root);
}

static int RunHeadlessMiscFilesStep(void)
{
    int t = ++sMiscFilesTime;
    if (t == 20) {
        u16 demo0First = (gDemoRecordings[0] != NULL) ? ((const u16 *)gDemoRecordings[0])[0] : 0;
        MISCFILES_EXPECT(MiscStore_FileCount() >= 23, "MiscStore_FileCount()=%d, expected >= 23", MiscStore_FileCount());
        MISCFILES_EXPECT(MiscStore_GetDemoSize(0) > 0 && demo0First == 0x5A3Cu,
                         "demo_0[0]=0x%04X (size=%zu), expected 0x5A3C from edited demos/demo_0.lua", (unsigned)demo0First,
                         MiscStore_GetDemoSize(0));
        MISCFILES_EXPECT(gUnknown_080E30DC[0] == 1234, "gUnknown_080E30DC[0]=%d, expected 1234 from edited special_stage/hud.lua",
                         (int)gUnknown_080E30DC[0]);
        MISCFILES_EXPECT(gUnknown_08E2EE50[0][1] == PALFILES_MAGENTA,
                         "gUnknown_08E2EE50[0][1]=0x%04X, expected magenta 0x%04X from edited misc/char_select_pal_0.pal",
                         (unsigned)gUnknown_08E2EE50[0][1], (unsigned)PALFILES_MAGENTA);
        MISCFILES_EXPECT(sTileInfoShields[0][0] == 777u,
                         "sTileInfoShields[0][0]=%u, expected 777 from edited misc/player_tile_info.lua", (unsigned)sTileInfoShields[0][0]);
        TourLeave();
        {
            const char *assetsDir = getenv("SA3_ASSETS_DIR");
            char modFixture[1088];
            MISCFILES_EXPECT(assetsDir != NULL && assetsDir[0] != '\0', "SA3_ASSETS_DIR is not set");
            if (assetsDir != NULL && assetsDir[0] != '\0') {
                snprintf(modFixture, sizeof(modFixture), "%s/mod", assetsDir);
                MISCFILES_EXPECT(FixtureModSet(modFixture, MISCFILES_MOD_DIR, MISCFILES_MOD_ID, TRUE),
                                 "cannot install MISCFILES fixture mod from %s", modFixture);
            }
        }
        MISCFILES_EXPECT(gUnknown_08E2EE50[0][1] == PALFILES_CYAN,
                         "gUnknown_08E2EE50[0][1] with mod is 0x%04X, expected cyan 0x%04X", (unsigned)gUnknown_08E2EE50[0][1],
                         (unsigned)PALFILES_CYAN);
    } else if (t == 24) {
        MiscFilesExpectLua();
        FixtureModSet("", MISCFILES_MOD_DIR, MISCFILES_MOD_ID, FALSE);
        MISCFILES_EXPECT(gUnknown_08E2EE50[0][1] == PALFILES_MAGENTA,
                         "gUnknown_08E2EE50[0][1] after reset is 0x%04X, expected restored magenta 0x%04X",
                         (unsigned)gUnknown_08E2EE50[0][1], (unsigned)PALFILES_MAGENTA);
        MISCFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in mod console after removing MISCFILES fixture mod",
                         ModConsole_ErrorCount());
        if (sMiscFilesOk) {
            printf("[MISCFILES] PASS (edited demo_0, special_stage/hud, char_select_pal_0, player_tile_info, and sa3.assets.list/get/replace verified)\n");
        }
        return sMiscFilesOk ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_TABLEFILES=1 (check TABLEFILES, Rule 9 item 5): all remaining ROM tables and
 * notification text are loaded from portable Lua files in vanilla/tables/ (tables_store.h).
 * Run with SA3_ASSETS_DIR=build/tablefiles_test.
 */
#define TABLEFILES_MOD_DIR "zz_tablefiles_test"
#define TABLEFILES_MOD_ID  "tablefiles.test"

static int sTableFilesTime = 0;
static bool32 sTableFilesOk = TRUE;

#define TABLEFILES_EXPECT(cond, ...)                                                                                                       \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[TABLEFILES] FAIL: ");                                                                                                 \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sTableFilesOk = FALSE;                                                                                                         \
        }                                                                                                                                  \
    } while (0)

extern u8 gMedalTimes[292];
extern char gStringSelectStage[];
extern u8 strCredits_CreatedBy[5080];
extern u16 **gNotificationTexts[6];
extern u8 sSongNames[4920];

static void TableFilesExpectLua(void)
{
    char path[1088];
    JsonValue *root;
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" TABLEFILES_MOD_ID ".json");
    root = Json_ParseFile(path);
    TABLEFILES_EXPECT(root != NULL, "the fixture mod's Lua wrote nothing (%s)", path);
    if (root == NULL) {
        return;
    }
    TABLEFILES_EXPECT(Json_GetNumber(root, "tables_list_count", 0) == TABLES_STORE_FILE_COUNT,
                      "sa3.assets.list('tables/') count %g, expected %d", Json_GetNumber(root, "tables_list_count", 0),
                      TABLES_STORE_FILE_COUNT);
    TABLEFILES_EXPECT(strcmp(Json_GetString(root, "st_kind", ""), "tables") == 0, "sound_test kind '%s'",
                      Json_GetString(root, "st_kind", ""));
    TABLEFILES_EXPECT(strcmp(Json_GetString(root, "st_mod", ""), TABLEFILES_MOD_ID) == 0, "replaced sound_test mod '%s', expected '%s'",
                      Json_GetString(root, "st_mod", ""), TABLEFILES_MOD_ID);
    TABLEFILES_EXPECT(strcmp(Json_GetString(root, "cr_kind", ""), "credits") == 0, "credits kind '%s'",
                      Json_GetString(root, "cr_kind", ""));
    TABLEFILES_EXPECT(strcmp(Json_GetString(root, "nf_kind", ""), "notification_font") == 0, "notif font kind '%s'",
                      Json_GetString(root, "nf_kind", ""));
    TABLEFILES_EXPECT(strcmp(Json_GetString(root, "ns_kind", ""), "notification_strings") == 0, "notif strings kind '%s'",
                      Json_GetString(root, "ns_kind", ""));
    TABLEFILES_EXPECT(!Json_GetBool(root, "late_replace_ok", TRUE)
                          && strstr(Json_GetString(root, "late_replace_err", ""), "while content loads") != NULL,
                      "late sa3.assets.replace should be refused ('%s')", Json_GetString(root, "late_replace_err", ""));
    Json_Free(root);
}

static int RunHeadlessTableFilesStep(void)
{
    int t = ++sTableFilesTime;
    if (t == 20) {
        const u16 *en3 = (gNotificationTexts[1] != NULL) ? gNotificationTexts[1][3] : NULL;
        TABLEFILES_EXPECT(TablesStore_FileCount() == TABLES_STORE_FILE_COUNT, "TablesStore_FileCount()=%d, expected %d",
                          TablesStore_FileCount(), TABLES_STORE_FILE_COUNT);
        TABLEFILES_EXPECT(gMedalTimes[0] == 77u, "gMedalTimes[0]=%u, expected 77 from edited tables/stage_misc.lua",
                          (unsigned)gMedalTimes[0]);
        TABLEFILES_EXPECT(strcmp(gStringSelectStage, "EDITED STAGE") == 0,
                          "gStringSelectStage='%s', expected 'EDITED STAGE' from edited tables/menus.lua", gStringSelectStage);
        TABLEFILES_EXPECT(memcmp(strCredits_CreatedBy + 1, "TEST0CREDITS", 12) == 0,
                          "strCredits_CreatedBy[1..12] does not match 'TEST0CREDITS' from edited tables/credits.lua");
        TABLEFILES_EXPECT(en3 != NULL && en3[0] != 0x0155u && en3[0] == en3[1] && en3[1] == en3[2] && en3[3] == 0x0155u,
                          "gNotificationTexts[1][3] did not reflect edited 'ZZZ' from tables/notifications/en.lua");
        TourLeave();
        {
            const char *assetsDir = getenv("SA3_ASSETS_DIR");
            char modFixture[1088];
            TABLEFILES_EXPECT(assetsDir != NULL && assetsDir[0] != '\0', "SA3_ASSETS_DIR is not set");
            if (assetsDir != NULL && assetsDir[0] != '\0') {
                snprintf(modFixture, sizeof(modFixture), "%s/mod", assetsDir);
                TABLEFILES_EXPECT(FixtureModSet(modFixture, TABLEFILES_MOD_DIR, TABLEFILES_MOD_ID, TRUE),
                                  "cannot install TABLEFILES fixture mod from %s", modFixture);
            }
        }
        TABLEFILES_EXPECT(memcmp(sSongNames + 1, "MOD SONG", 8) == 0,
                          "sSongNames[0] did not reflect 'MOD SONG' from TABLEFILES fixture mod");
    } else if (t == 24) {
        TableFilesExpectLua();
        FixtureModSet("", TABLEFILES_MOD_DIR, TABLEFILES_MOD_ID, FALSE);
        TABLEFILES_EXPECT(memcmp(sSongNames + 1, "MOD SONG", 8) != 0,
                          "sSongNames[0] still holds 'MOD SONG' after removing TABLEFILES fixture mod");
        TABLEFILES_EXPECT(ModConsole_ErrorCount() == 0, "%d error(s) in mod console after removing TABLEFILES fixture mod",
                          ModConsole_ErrorCount());
        if (sTableFilesOk) {
            printf("[TABLEFILES] PASS (edited gMedalTimes, gStringSelectStage, credits, notification en text, mod sSongNames, and sa3.assets verified)\n");
        }
        return sTableFilesOk ? 1 : 0;
    }
    return -1;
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
 * HEADLESS_TEST_LUA=1: runs the fixture mod tests/mods/lua_test for 120 frames inside a stage and
 * checks that every core hook fired, that it drew into the HUD overlay, read and wrote player /
 * stage state and persisted its storage, and that a reset without it leaves a vanilla engine.
 */
#define LUA_GATE_MOD_ID "luatest.main"
#define LUA_GATE_MOD_DIR "zz_luatest"
#define LUA_GATE_FRAMES 120

static ModEnabledSnapshot sLuaGateSaved;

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

static bool32 LuaGateInstall(void)
{
    ModLoader_SnapshotEnabled(&sLuaGateSaved);
    if (!ModLoader_InstallFixtureMod("tests/mods/lua_test", LUA_GATE_MOD_DIR)) {
        return FALSE;
    }
    return Check_ApplyOnly(LUA_GATE_MOD_ID);
}

static void LuaGateRestore(void)
{
    ModLoader_RemoveFixtureMod(LUA_GATE_MOD_DIR);
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sLuaGateSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" LUA_GATE_MOD_ID ".json");
    remove(path);
}

#define SAVE_TEST_MOD_ID  "zz_save_test"
#define SAVE_TEST_MOD_DIR "zz_save_test"

#define SAVE_TEST_CHECK(cond, ...)                                                                                                         \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[SAVE_TEST] FAIL: " __VA_ARGS__);                                                                                      \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static bool32 SaveTest_EnsureParentDirs(const char *path)
{
    char buf[1536];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(buf)) {
        return FALSE;
    }
    memcpy(buf, path, len + 1);
    for (char *p = buf + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(buf, 0755);
            *p = '/';
        }
    }
    return TRUE;
}

static bool32 SaveTest_WriteBytes(const char *path, const void *data, size_t len)
{
    if (!SaveTest_EnsureParentDirs(path)) {
        return FALSE;
    }
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    bool32 wrote = (len == 0 || fwrite(data, 1, len, fp) == len);
    fclose(fp);
    return wrote;
}

static bool32 SaveTest_WriteText(const char *path, const char *text)
{
    return SaveTest_WriteBytes(path, text, strlen(text));
}

static char *SaveTest_ReadText(const char *path, size_t *outLen)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    size_t n = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    buf[n] = '\0';
    fclose(fp);
    if (outLen != NULL) {
        *outLen = n;
    }
    return buf;
}

static bool32 SaveTest_FileExists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void SaveTest_ClearWorkspaceFiles(void)
{
    static const char *const kRelPaths[] = {
        "saves/vanilla/slot_0.lua",
        "saves/vanilla/slot_0.json",
        "saves/vanilla/slot_2.lua",
        "saves/vanilla/slot_3.lua",
        "saves/vanilla/slot_4.lua",
        "saves/zz_camp/slot_0.lua",
        "saves/zz_camp/slot_1.lua",
        "saves/zz_ser_camp/slot_0.zsv",
        "sa3.sav",
        "sa3.modsave.json",
        "mod_data/characters.json",
    };
    char p[1536];
    for (u32 i = 0; i < ARRAY_COUNT(kRelPaths); i++) {
        Platform_BuildPrefFilePath(p, sizeof(p), kRelPaths[i]);
        remove(p);
    }
}

static bool32 SaveTest_WriteSyntheticGbaSave(const char *path, u32 playerId, u8 *outCopy, size_t copySize)
{
    const size_t kFlashBytes = 131072;
    u8 *img = (u8 *)malloc(kFlashBytes);
    if (img == NULL) {
        return FALSE;
    }
    memset(img, 0xFF, kFlashBytes);

    SaveSectorData sec;
    memset(&sec, 0, sizeof(sec));
    sec.header.magicNumber = SAVEMAGIC_SA3;
    sec.header.sectorId = 1;
    sec.playerId = playerId;
    sec.playerName[0] = 1;
    sec.playerName[1] = 2;
    sec.playerName[2] = PLAYER_NAME_END_CHAR;
    sec.unlockedCharacters = 0x07; /* Sonic, Cream, Tails */
    sec.unlockedZones = 4;
    sec.continueZone = 2;
    sec.chaoCount[0] = 0x000F; /* 4 Chao in Route 99 */
    sec.specialKeys[0] = 3;
    sec.unlockedStages[0] = 0x07;
    sec.collectedEmeralds = 0x0B; /* emeralds 0, 1, 3 */
    sec.unlockFlags = 0x01;
    sec.buttonConfig.jump = 1;
    sec.buttonConfig.attack = 2;
    sec.buttonConfig.trick = 4;
    sec.difficulty = 1;
    sec.disableTimeLimit = 0;
    sec.language = 3;

    u32 sum = 0;
    const u8 *raw = (const u8 *)&sec;
    size_t bodySize = sizeof(SaveSectorData) - sizeof(sec.checksum);
    for (size_t i = 0; i < bodySize; i += sizeof(u32)) {
        u32 word = 0;
        memcpy(&word, raw + i, sizeof(word));
        sum += word;
    }
    sec.checksum = sum;
    memcpy(img, &sec, sizeof(sec));

    bool32 wrote = SaveTest_WriteBytes(path, img, kFlashBytes);
    if (outCopy != NULL && copySize >= sizeof(sec)) {
        memcpy(outCopy, img, sizeof(sec));
    }
    free(img);
    return wrote;
}

static bool32 SaveTest_InstallFixtureMod(void)
{
    static const char *const kModJson =
        "{\n"
        "  \"id\": \"" SAVE_TEST_MOD_ID "\",\n"
        "  \"name\": \"Save System Self-Test Fixture\",\n"
        "  \"version\": \"1.0.0\",\n"
        "  \"api_version\": 2\n"
        "}\n";
    static const char *const kMainLua =
        "local counts = { boot = 0, new_game = 0, load = 0, save = 0, delete = 0 }\n"
        "local audio_write_blocked = false\n"
        "local audio_save_blocked = false\n"
        "local audio_read_ok = false\n"
        "local lua_read_hand_ok = false\n"
        "\n"
        "sa3.save.register_field(\"quest.step\", {\n"
        "    default = 1,\n"
        "    on_complete = 99,\n"
        "    validate = function(v)\n"
        "        if type(v) ~= \"number\" or v < 1 then return 1 end\n"
        "        return math.floor(v)\n"
        "    end,\n"
        "})\n"
        "\n"
        "sa3.save.overwrite_schema(\"vanilla\", {\n"
        "    validate = function(d)\n"
        "        d.custom = d.custom or {}\n"
        "        d.custom.schema_hook_ok = true\n"
        "        return d\n"
        "    end,\n"
        "})\n"
        "\n"
        "sa3.save.register_schema(\"zz_camp\", {\n"
        "    version = 2,\n"
        "    defaults = function(_pid, _cid, _slot)\n"
        "        return { custom = { camp_init = \"zz_camp_ok\" } }\n"
        "    end,\n"
        "})\n"
        "\n"
        "sa3.save.set_serializer(\"zz_ser_camp\", {\n"
        "    ext = \".zsv\",\n"
        "    serialize = function(d)\n"
        "        local tok = (d.custom and d.custom.payload) or \"empty\"\n"
        "        return \"ZSV1:\" .. tostring(tok)\n"
        "    end,\n"
        "    deserialize = function(txt)\n"
        "        local tok = txt:match(\"^ZSV1:(.*)$\")\n"
        "        if not tok then return nil, \"bad zsv header\" end\n"
        "        return { version = 2, custom = { payload = tok } }\n"
        "    end,\n"
        "})\n"
        "\n"
        "sa3.save.on_boot(function(_s)\n"
        "    counts.boot = counts.boot + 1\n"
        "    return false\n"
        "end)\n"
        "\n"
        "sa3.save.on_new_game(function(s)\n"
        "    counts.new_game = counts.new_game + 1\n"
        "    s:namespace(\"zz_ns\"):set(\"greeting\", \"hi_ns\")\n"
        "    s:set(\"mod_tbl\", { a = 11, b = \"keep_me\" })\n"
        "    s:set_unlocked(\"zz_custom_hero\", true)\n"
        "end)\n"
        "\n"
        "sa3.save.on_load(function(s, _info)\n"
        "    counts.load = counts.load + 1\n"
        "    if s:get(\"hand_edited\") == \"from_disk_lua\" then\n"
        "        lua_read_hand_ok = true\n"
        "    end\n"
        "end)\n"
        "\n"
        "sa3.save.on_save(function(s, _info)\n"
        "    counts.save = counts.save + 1\n"
        "    s:set(\"hooks_seen\", {\n"
        "        boot = counts.boot >= 1,\n"
        "        new_game = counts.new_game >= 1,\n"
        "        load = counts.load >= 1,\n"
        "        save = counts.save >= 1,\n"
        "        delete = counts.delete >= 1,\n"
        "        delete_re_new_game = (counts.delete >= 1 and counts.new_game >= 2),\n"
        "    })\n"
        "end)\n"
        "\n"
        "sa3.save.on_delete(function(_info)\n"
        "    counts.delete = counts.delete + 1\n"
        "end)\n"
        "\n"
        "sa3.on(\"frame_update\", function()\n"
        "    local ok_r, step = pcall(function() return sa3.save.get(\"quest.step\") end)\n"
        "    local ok_w = pcall(function() sa3.save.set(\"audio_probe\", 1) end)\n"
        "    if not ok_w then\n"
        "        local ok_s = pcall(function() return sa3.save.save() end)\n"
        "        audio_write_blocked = true\n"
        "        audio_save_blocked = not ok_s\n"
        "        audio_read_ok = ok_r and (step ~= nil)\n"
        "    else\n"
        "        sa3.save.delete_key(\"audio_probe\")\n"
        "        if sa3.save.campaign() == \"zz_ser_camp\" then\n"
        "            if sa3.save.get(\"payload\") == \"hello_zsv\" then\n"
        "                sa3.save.set(\"payload\", \"roundtrip_ok\")\n"
        "            else\n"
        "                sa3.save.set(\"payload\", \"hello_zsv\")\n"
        "            end\n"
        "        end\n"
        "        if audio_write_blocked and audio_save_blocked and audio_read_ok then\n"
        "            sa3.save.set(\"audio_guard_ok\", true)\n"
        "        end\n"
        "        if lua_read_hand_ok then\n"
        "            sa3.save.set(\"lua_read_hand_ok\", true)\n"
        "        end\n"
        "    end\n"
        "end)\n";

    char modsDir[1024], modJsonPath[1536], mainLuaPath[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(modJsonPath, sizeof(modJsonPath), "%s/" SAVE_TEST_MOD_DIR "/mod.json", modsDir);
    snprintf(mainLuaPath, sizeof(mainLuaPath), "%s/" SAVE_TEST_MOD_DIR "/main.lua", modsDir);
    return SaveTest_WriteText(modJsonPath, kModJson) && SaveTest_WriteText(mainLuaPath, kMainLua);
}

static bool32 RunHeadlessSaveTest(void)
{
    bool32 ok = TRUE;
    ModEnabledSnapshot savedMods;
    memset(&savedMods, 0, sizeof(savedMods));
    ModLoader_SnapshotEnabled(&savedMods);

    char slot0Path[1536], gbaSavPath[1536], modSavePath[1536], serPath[1536], camp0Path[1536], badPath[1536];
    Platform_BuildPrefFilePath(slot0Path, sizeof(slot0Path), "saves/vanilla/slot_0.lua");
    Platform_BuildPrefFilePath(gbaSavPath, sizeof(gbaSavPath), "sa3.sav");
    Platform_BuildPrefFilePath(modSavePath, sizeof(modSavePath), "sa3.modsave.json");
    Platform_BuildPrefFilePath(serPath, sizeof(serPath), "saves/zz_ser_camp/slot_0.zsv");
    Platform_BuildPrefFilePath(camp0Path, sizeof(camp0Path), "saves/zz_camp/slot_0.lua");

    SaveTest_ClearWorkspaceFiles();
    SAVE_TEST_CHECK(Check_ApplyOnly(NULL), "could not start with zero mods enabled");

    /* 1. Fresh save writes clean .lua file without writing sa3.sav */
    ModSave_Select("vanilla", 0);
    ModSave_NewGame(LOADED_SAVE, 0x13572468u, TRUE);
    SAVE_TEST_CHECK(ModSave_Save(), "fresh ModSave_Save failed");
    {
        char *txt = SaveTest_ReadText(slot0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL, "saves/vanilla/slot_0.lua not created");
        if (txt != NULL) {
            SAVE_TEST_CHECK(strstr(txt, "return {") != NULL, "fresh save missing 'return {'");
            SAVE_TEST_CHECK(strstr(txt, "version = 2") != NULL, "fresh save missing version = 2");
            SAVE_TEST_CHECK(strstr(txt, "id = 324478056") != NULL, "fresh save missing player id");
            SAVE_TEST_CHECK(strstr(txt, "\"sonic\"") != NULL && strstr(txt, "\"tails\"") != NULL,
                            "fresh save missing default characters");
            free(txt);
        }
        SAVE_TEST_CHECK(!SaveTest_FileExists(gbaSavPath), "runtime save must not write sa3.sav");
    }

    /* 2. Hand-edited .lua save on disk is loaded & respected in Lua + C, and 3-way C delta preserves custom keys */
    {
        static const char *const kHandEdited =
            "return {\n"
            "  version = 2,\n"
            "  campaign = \"vanilla\",\n"
            "  slot = 0,\n"
            "  player = { id = 4242, name = { 1, 2, 3 } },\n"
            "  unlocked_characters = { \"sonic\", \"tails\", \"knuckles\", \"amy\", \"cream\" },\n"
            "  unlocked_worlds = { \"route_99\", \"sunset_hill\", \"ocean_base\" },\n"
            "  unlocked_zones = 3,\n"
            "  continue_world = \"ocean_base\",\n"
            "  collectibles = {\n"
            "    chaos_emeralds = { emerald_0 = true, emerald_2 = true },\n"
            "    chao = { route_99 = { [0] = true, [1] = true, [5] = true } },\n"
            "    special_keys = { route_99 = 4 },\n"
            "  },\n"
            "  story = { lives = 7, unlock_flags = 1, story_flags = 17 },\n"
            "  options = { difficulty = 1, language = 2, time_limit_disabled = true },\n"
            "  custom = { hand_edited = \"from_disk_lua\", nested = { score = 9876 } },\n"
            "}\n";
        SAVE_TEST_CHECK(SaveTest_WriteText(slot0Path, kHandEdited), "failed writing hand-edited save");
        SAVE_TEST_CHECK(ModSave_Load(), "ModSave_Load failed on hand-edited .lua save");
        SAVE_TEST_CHECK(LOADED_SAVE->playerId == 4242u, "hand-edited playerId=%u", (unsigned)LOADED_SAVE->playerId);
        SAVE_TEST_CHECK(LOADED_SAVE->unlockedCharacters == ALL_CHARACTERS, "hand-edited unlockedCharacters=0x%x",
                        (unsigned)LOADED_SAVE->unlockedCharacters);
        SAVE_TEST_CHECK(ModSave_IsUnlocked("knuckles") && ModSave_IsUnlocked("amy") && ModSave_IsUnlocked("cream"),
                        "hand-edited ModSave_IsUnlocked mismatch");
        SAVE_TEST_CHECK(ModChar_IsUnlocked(CHARACTER_KNUCKLES) && ModChar_IsUnlocked(CHARACTER_AMY) && ModChar_IsUnlocked(CHARACTER_CREAM),
                        "hand-edited ModChar_IsUnlocked mismatch");
        SAVE_TEST_CHECK(LOADED_SAVE->unlockedZones == 3, "hand-edited unlockedZones=%u", (unsigned)LOADED_SAVE->unlockedZones);
        SAVE_TEST_CHECK(LOADED_SAVE->collectedEmeralds == 0x05, "hand-edited emeralds=0x%x", (unsigned)LOADED_SAVE->collectedEmeralds);
        SAVE_TEST_CHECK(ModSave_HasEmerald(0) && !ModSave_HasEmerald(1) && ModSave_HasEmerald(2), "hand-edited ModSave_HasEmerald mismatch");
        SAVE_TEST_CHECK(ModSave_GetChaoCount(0) == 3 && LOADED_SAVE->chaoCount[0] == 0x23, "hand-edited chao=%d/0x%x",
                        (int)ModSave_GetChaoCount(0), (unsigned)LOADED_SAVE->chaoCount[0]);
        SAVE_TEST_CHECK(LOADED_SAVE->specialKeys[0] == 4, "hand-edited specialKeys=%u", (unsigned)LOADED_SAVE->specialKeys[0]);
        SAVE_TEST_CHECK(LOADED_SAVE->unk36 == 7 && LOADED_SAVE->difficulty == 1 && LOADED_SAVE->language == 2
                        && LOADED_SAVE->disableTimeLimit == TRUE,
                        "hand-edited lives/options mismatch");

        /* Direct C struct mutation -> 3-way snapshot diff merges into Lua without clobbering custom keys */
        LOADED_SAVE->unk36 = 9;
        LOADED_SAVE->chaoCount[1] |= (1u << 4);
        SAVE_TEST_CHECK(ModSave_IsDirty(), "C direct mutation not detected by ModSave_IsDirty");
        SAVE_TEST_CHECK(ModSave_Save(), "ModSave_Save after C delta failed");
        char *txt = SaveTest_ReadText(slot0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL, "re-read slot_0.lua failed");
        if (txt != NULL) {
            SAVE_TEST_CHECK(strstr(txt, "lives = 9") != NULL, "C lives delta missing from Lua save");
            SAVE_TEST_CHECK(strstr(txt, "from_disk_lua") != NULL && strstr(txt, "9876") != NULL,
                            "C delta clobbered custom Lua fields");
            free(txt);
        }
    }

    /* 3. Fixture mod: register_field, register_schema, overwrite_schema, set_serializer, namespace, 5 hooks, audio-scope guard */
    SAVE_TEST_CHECK(SaveTest_InstallFixtureMod() && Check_ApplyOnly(SAVE_TEST_MOD_ID), "failed loading zz_save_test fixture mod");
    SAVE_TEST_CHECK(ModSave_Select("vanilla", 0), "ModSave_Select vanilla/0 with fixture mod failed");
    ModSave_NewGame(LOADED_SAVE, 777u, TRUE);
    ModSave_RunBootHooks(LOADED_SAVE);
    {
        int prevAudioScope = ModLua_EnterAudioScope(MOD_LUA_SCOPE_AUDIO_EVENT);
        ModLoader_FireOnFrameUpdate();
        ModLua_LeaveAudioScope(prevAudioScope);
        ModLoader_FireOnFrameUpdate();
    }
    ModSave_Complete(LOADED_SAVE, TRUE);
    SAVE_TEST_CHECK(ModSave_Save(), "fixture ModSave_Save failed");
    {
        char *txt = SaveTest_ReadText(slot0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL, "fixture slot_0.lua unreadable");
        if (txt != NULL) {
            SAVE_TEST_CHECK(strstr(txt, "hi_ns") != NULL, "namespace field missing");
            SAVE_TEST_CHECK(strstr(txt, "keep_me") != NULL, "custom table field missing");
            SAVE_TEST_CHECK(strstr(txt, "zz_custom_hero") != NULL, "custom unlocked char missing");
            SAVE_TEST_CHECK(strstr(txt, "schema_hook_ok = true") != NULL, "overwrite_schema validate hook missing");
            SAVE_TEST_CHECK(strstr(txt, "step = 99") != NULL, "register_field on_complete missing");
            SAVE_TEST_CHECK(strstr(txt, "audio_guard_ok = true") != NULL, "audio-scope write guard failed");
            SAVE_TEST_CHECK(strstr(txt, "lua_read_hand_ok = true") != NULL, "Lua on_load did not see hand-edited key");
            SAVE_TEST_CHECK(strstr(txt, "boot = true") != NULL && strstr(txt, "new_game = true") != NULL
                            && strstr(txt, "load = true") != NULL && strstr(txt, "save = true") != NULL,
                            "lifecycle hooks did not all fire");
            free(txt);
        }
    }

    /* Delete active save while mod is active: fires save_delete + new_game without resurrecting vanilla unlocks */
    ModSave_DeleteActive(0x55667788u);
    SAVE_TEST_CHECK(LOADED_SAVE->playerId == 0x55667788u, "DeleteActive playerId mismatch");
    SAVE_TEST_CHECK(LOADED_SAVE->unlockedCharacters == 0x05, "DeleteActive resurrected vanilla unlocks: 0x%x",
                    (unsigned)LOADED_SAVE->unlockedCharacters);
    SAVE_TEST_CHECK(!ModSave_IsUnlocked("amy") && ModSave_IsUnlocked("zz_custom_hero"),
                    "DeleteActive unlock state mismatch");
    SAVE_TEST_CHECK(ModSave_GetChaoCount(0) == 0 && LOADED_SAVE->collectedEmeralds == 0,
                    "DeleteActive left chao/emeralds behind");
    {
        char *txt = SaveTest_ReadText(slot0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL && strstr(txt, "delete = true") != NULL && strstr(txt, "delete_re_new_game = true") != NULL,
                        "DeleteActive did not fire save_delete + new_game hooks");
        free(txt);
    }

    /* 4. Per-campaign & multi-slot isolation + custom serializer round-trip */
    ModSave_Select("zz_camp", 0);
    LOADED_SAVE->unk36 = 4;
    SAVE_TEST_CHECK(ModSave_Save(), "zz_camp slot 0 save failed");
    ModSave_Select("zz_camp", 1);
    LOADED_SAVE->unk36 = 8;
    SAVE_TEST_CHECK(ModSave_Save(), "zz_camp slot 1 save failed");
    SAVE_TEST_CHECK(ModSave_Select("zz_camp", 0) && LOADED_SAVE->unk36 == 4, "multi-slot isolation failed");
    {
        char *txt = SaveTest_ReadText(camp0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL && strstr(txt, "zz_camp_ok") != NULL, "register_schema defaults missing on zz_camp");
        free(txt);
    }
    ModSave_Select("zz_ser_camp", 0);
    ModLoader_FireOnFrameUpdate(); /* sets payload = "hello_zsv" */
    SAVE_TEST_CHECK(ModSave_Save(), "custom serializer save failed");
    {
        char *txt = SaveTest_ReadText(serPath, NULL);
        SAVE_TEST_CHECK(txt != NULL && strcmp(txt, "ZSV1:hello_zsv") == 0, "custom serializer output mismatch: '%s'",
                        txt ? txt : "(null)");
        free(txt);
    }
    SAVE_TEST_CHECK(ModSave_Load(), "custom serializer deserialize failed");
    ModLoader_FireOnFrameUpdate(); /* sees payload == "hello_zsv" -> sets "roundtrip_ok" */
    SAVE_TEST_CHECK(ModSave_Save(), "custom serializer second save failed");
    {
        char *txt = SaveTest_ReadText(serPath, NULL);
        SAVE_TEST_CHECK(txt != NULL && strcmp(txt, "ZSV1:roundtrip_ok") == 0, "custom serializer roundtrip mismatch: '%s'",
                        txt ? txt : "(null)");
        free(txt);
    }

    /* 5. Unknown/disabled mod keys & custom character IDs survive disable -> reload -> save untouched */
    ModLoader_RemoveFixtureMod(SAVE_TEST_MOD_DIR);
    SAVE_TEST_CHECK(Check_ApplyOnly(NULL), "could not reload with zz_save_test disabled");
    SAVE_TEST_CHECK(ModSave_Select("vanilla", 0), "vanilla/0 reload after mod disable failed");
    LOADED_SAVE->unk36 = 6;
    SAVE_TEST_CHECK(ModSave_Save(), "vanilla/0 save after mod disable failed");
    {
        char *txt = SaveTest_ReadText(slot0Path, NULL);
        SAVE_TEST_CHECK(txt != NULL, "slot_0.lua unreadable after disable");
        if (txt != NULL) {
            SAVE_TEST_CHECK(strstr(txt, "zz_custom_hero") != NULL && strstr(txt, "hi_ns") != NULL
                            && strstr(txt, "keep_me") != NULL && strstr(txt, "lives = 6") != NULL,
                            "disabled mod keys or custom character were stripped on save");
            free(txt);
        }
    }

    /* Pure vanilla Delete Save Data clears all custom & vanilla unlocks cleanly */
    ModSave_DeleteActive(0x24681357u);
    SAVE_TEST_CHECK(LOADED_SAVE->playerId == 0x24681357u && LOADED_SAVE->unlockedCharacters == 0x05
                    && !ModSave_IsUnlocked("zz_custom_hero") && !ModSave_IsUnlocked("amy"),
                    "vanilla DeleteActive failed to clear unlocks cleanly");

    /* 6. One-time non-destructive migration from synthetic GBA sa3.sav + sa3.modsave.json -> saves/vanilla/slot_0.lua */
    remove(slot0Path);
    {
        u8 expectedSec[sizeof(SaveSectorData)];
        SAVE_TEST_CHECK(SaveTest_WriteSyntheticGbaSave(gbaSavPath, 0xCAFEBABEu, expectedSec, sizeof(expectedSec)),
                        "failed writing synthetic sa3.sav");
        SAVE_TEST_CHECK(SaveTest_WriteText(modSavePath,
                                           "{\"unlocked\":[\"sonic\",\"tails\",\"amy\",\"migrated_mod_char\"],"
                                           "\"last_team\":{\"leader\":\"amy\",\"partner\":\"tails\"}}"),
                        "failed writing synthetic sa3.modsave.json");
        SAVE_TEST_CHECK(ModSave_Select("vanilla", 0), "legacy migration ModSave_Select failed");
        SAVE_TEST_CHECK(SaveTest_FileExists(slot0Path), "migration did not persist saves/vanilla/slot_0.lua");
        SAVE_TEST_CHECK(LOADED_SAVE->playerId == 0xCAFEBABEu, "migrated playerId=0x%x", (unsigned)LOADED_SAVE->playerId);
        SAVE_TEST_CHECK(LOADED_SAVE->unlockedZones == 4, "migrated unlockedZones=%u", (unsigned)LOADED_SAVE->unlockedZones);
        SAVE_TEST_CHECK(ModSave_GetChaoCount(0) == 4 && LOADED_SAVE->chaoCount[0] == 0x000F, "migrated chao mismatch");
        SAVE_TEST_CHECK(LOADED_SAVE->collectedEmeralds == 0x0B, "migrated emeralds=0x%x", (unsigned)LOADED_SAVE->collectedEmeralds);
        SAVE_TEST_CHECK(ModSave_IsUnlocked("cream") && ModSave_IsUnlocked("amy") && ModSave_IsUnlocked("migrated_mod_char"),
                        "migrated unlocks mismatch");
        char lead[MOD_SAVE_ID_LEN] = "", part[MOD_SAVE_ID_LEN] = "";
        SAVE_TEST_CHECK(ModSave_GetLastTeam(lead, sizeof(lead), part, sizeof(part))
                        && strcmp(lead, "amy") == 0 && strcmp(part, "tails") == 0,
                        "migrated last_team mismatch: %s/%s", lead, part);

        /* Verify sa3.sav remained untouched on disk */
        size_t gbaLen = 0;
        char *gbaAfter = SaveTest_ReadText(gbaSavPath, &gbaLen);
        SAVE_TEST_CHECK(gbaAfter != NULL && gbaLen == 131072 && memcmp(gbaAfter, expectedSec, sizeof(expectedSec)) == 0,
                        "migration modified or removed legacy sa3.sav");
        free(gbaAfter);
    }

    /* 7. Security: tampered .lua saves (bytecode, infinite loop, global access) rejected cleanly */
    {
        static const u8 kBytecode[] = { 0x1B, 'L', 'u', 'a', 0x54, 0x00, 0x19, 0x93, '\r', '\n', 0x1A, '\n' };
        Platform_BuildPrefFilePath(badPath, sizeof(badPath), "saves/vanilla/slot_2.lua");
        SaveTest_WriteBytes(badPath, kBytecode, sizeof(kBytecode));
        SAVE_TEST_CHECK(!ModSave_Select("vanilla", 2), "bytecode save was not rejected");

        Platform_BuildPrefFilePath(badPath, sizeof(badPath), "saves/vanilla/slot_3.lua");
        SaveTest_WriteText(badPath, "while true do end");
        SAVE_TEST_CHECK(!ModSave_Select("vanilla", 3), "infinite-loop save was not rejected");

        Platform_BuildPrefFilePath(badPath, sizeof(badPath), "saves/vanilla/slot_4.lua");
        SaveTest_WriteText(badPath, "local _ = os.getenv('HOME'); return { version = 2 }");
        SAVE_TEST_CHECK(!ModSave_Select("vanilla", 4), "global-access save was not rejected");

        SAVE_TEST_CHECK(ModSave_Select("vanilla", 0), "recovery to valid slot 0 failed after tampered loads");
    }

    /* 8. Bundled default mods (all_chao & 100_percent_save) on unified Lua save system */
    SAVE_TEST_CHECK(Check_ApplyOnly("all_chao"), "could not enable all_chao mod");
    ModSave_DeleteActive(0x1111u);
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        SAVE_TEST_CHECK(ModSave_GetChaoCount((u16)z) == 10 && LOADED_SAVE->chaoCount[z] == 0x3FF,
                        "all_chao zone %d chao=%d/0x%x", z, (int)ModSave_GetChaoCount((u16)z), (unsigned)LOADED_SAVE->chaoCount[z]);
    }
    SAVE_TEST_CHECK(LOADED_SAVE->unlockedZones == 1, "all_chao unexpectedly unlocked zones=%u", (unsigned)LOADED_SAVE->unlockedZones);

    SAVE_TEST_CHECK(Check_ApplyOnly("100_percent_save"), "could not enable 100_percent_save mod");
    ModSave_NewGame(LOADED_SAVE, 0x2222u, FALSE);
    SAVE_TEST_CHECK(ModSave_RunBootHooks(LOADED_SAVE), "100_percent_save boot_save hook returned FALSE");
    SAVE_TEST_CHECK(LOADED_SAVE->unlockedCharacters == ALL_CHARACTERS && LOADED_SAVE->unlockedZones == 9
                    && LOADED_SAVE->collectedEmeralds == EMERALD_COLLECTED_ALL && ModSave_GetChaoCount(0) == 10,
                    "100_percent_save incomplete: chars=0x%x zones=%u emeralds=0x%x chao0=%d",
                    (unsigned)LOADED_SAVE->unlockedCharacters, (unsigned)LOADED_SAVE->unlockedZones,
                    (unsigned)LOADED_SAVE->collectedEmeralds, (int)ModSave_GetChaoCount(0));

    /* Cleanup & restore */
    SaveTest_ClearWorkspaceFiles();
    ModLoader_RemoveFixtureMod(SAVE_TEST_MOD_DIR);
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&savedMods);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    ModLoader_FreeSnapshot(&savedMods);

    printf("[SAVE_TEST] %s\n", ok ? "PASS (lua_save, hand_edit, c_delta, hooks, schema, serializer, isolation, disable_preserve, migrate, security, default_mods)" : "FAIL");
    return ok;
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
        if (!LuaGateInstall()) {
            printf("[LUA_TEST] FAIL: could not install the fixture mod from tests/mods/lua_test (run from the repository root)\n");
            LuaGateRestore();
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
    LUA_GATE_CHECK(gStageData.rings >= 1, "the fixture did not write stage state (rings=%u, start=%u)", (unsigned)gStageData.rings,
                   (unsigned)sStartRings);

    memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
    bool hudDrawn = ComposeHudOverlay();
    int panelPixels = CountHudPixels(panelPx);
    u32 nHud = ModLua_EventCallCount("hud_render");
    LUA_GATE_CHECK(hudDrawn && nHud >= 1, "hud_render never fired");
    LUA_GATE_CHECK(panelPixels > 100, "the fixture's HUD panel missing from hudImage (%d pixels)", panelPixels);
    if (sHeadlessRender) {
        DumpHeadlessNamedPng("lua_gate.png");
    }

    /* A reset without it: the mod flushes its storage, and nothing of it may remain. */
    u16 ringsBefore = gStageData.rings;
    ModLoader_RemoveFixtureMod(LUA_GATE_MOD_DIR);
    Check_ApplyOnly(NULL);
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

    LuaGateRestore();
    if (ok) {
        printf("[LUA_TEST] PASS (frame_update=%u, stage_load=%u, player_update=%u, hud_render=%u, hud_pixels=%d, rings=%u, "
               "stages_loaded=%d, reload=clean)\n",
               (unsigned)nFrame, (unsigned)nStage, (unsigned)nPlayer, (unsigned)nHud, panelPixels, (unsigned)ringsBefore, storedLoads);
    }
    return ok ? 1 : 0;
}

/*
 * HEADLESS_TEST_VERBS=1 (check VERBS, LUA_MOD_PLAN.md Step L1): the content verbs (add, overwrite,
 * replace, disable, get, list, info) on all six kinds of content, from two content folders after
 * the game's: tests/mods/verbs_a, then tests/mods/verbs_b. The folders' Lua reports what it saw
 * through their storage; this harness checks what the engine holds, the conflict the two folders
 * make (Mods menu and console), the reference error of a disabled colour list, the verbs refusing
 * once the game runs, and that a reset without the folders leaves the game's content as it was.
 * Run from the repository root with HEADLESS_AUDIO_TONES (scripts/run_checks.sh makes them).
 */
#define VERBS_A_DIR "zz_verbs_a"
#define VERBS_B_DIR "zz_verbs_b"

#define VERBS_EXPECT(cond, ...)                                                                                                            \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[VERBS] FAIL: " __VA_ARGS__);                                                                                          \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static void Verbs_RemoveFiles(void)
{
    ModLoader_RemoveFixtureMod(VERBS_A_DIR);
    ModLoader_RemoveFixtureMod(VERBS_B_DIR);
}

static bool32 Verbs_InstallFiles(void)
{
    const char *tones = getenv("HEADLESS_AUDIO_TONES");
    char modsDir[1024], src[1536], dst[1536];
    size_t size = 0;
    u8 *data;
    FILE *fp;
    if (tones == NULL || !ModLoader_InstallFixtureMod("tests/mods/verbs_a", VERBS_A_DIR)
        || !ModLoader_InstallFixtureMod("tests/mods/verbs_b", VERBS_B_DIR)) {
        return FALSE;
    }
    /* the sound cue verbs.beep: a generated tone at cues/verbs/beep.wav */
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(src, sizeof(src), "%s/tone_s16.wav", tones);
    snprintf(dst, sizeof(dst), "%s/" VERBS_A_DIR "/cues", modsDir);
    mkdir(dst, 0755);
    snprintf(dst, sizeof(dst), "%s/" VERBS_A_DIR "/cues/verbs", modsDir);
    mkdir(dst, 0755);
    snprintf(dst, sizeof(dst), "%s/" VERBS_A_DIR "/cues/verbs/beep.wav", modsDir);
    data = ModUtil_ReadFile(src, &size);
    fp = (data != NULL) ? fopen(dst, "wb") : NULL;
    if (fp == NULL || fwrite(data, 1, size, fp) != size) {
        free(data);
        if (fp != NULL) {
            fclose(fp);
        }
        return FALSE;
    }
    fclose(fp);
    free(data);
    return TRUE;
}

/* Enables exactly verbs.a and verbs.b, verbs.a first, and reloads with nothing of the game running. */
static bool32 Verbs_Apply(void)
{
    int a = -1, b = -1;
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 on = !m->missing && (strcmp(m->id, "verbs.a") == 0 || strcmp(m->id, "verbs.b") == 0);
            ModLoader_SetModEnabled(i, on);
        }
    }
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        a = (m != NULL && strcmp(m->id, "verbs.a") == 0) ? i : a;
        b = (m != NULL && strcmp(m->id, "verbs.b") == 0) ? i : b;
    }
    if (a < 0 || b < 0) {
        return FALSE;
    }
    while (a > b && ModLoader_MoveMod(a, -1)) {
        a--;
        b += (a == b) ? 1 : 0;
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    return a < b;
}

/* Every member of the folder's storage that the folder wrote as a result must be true. */
static bool32 Verbs_ExpectStorage(const char *modId, const char *const *keys, int count)
{
    char rel[256], path[1024];
    bool32 ok = TRUE;
    JsonValue *root;
    snprintf(rel, sizeof(rel), "mod_data/%s.json", modId);
    Platform_BuildPrefFilePath(path, sizeof(path), rel);
    root = Json_ParseFile(path);
    VERBS_EXPECT(root != NULL, "%s's Lua wrote nothing (%s)", modId, path);
    for (int i = 0; root != NULL && i < count; i++) {
        const JsonValue *v = Json_Get(root, keys[i]);
        VERBS_EXPECT(v != NULL && v->type == JSON_BOOL && v->boolVal, "%s: %s is %s (tests/mods/%s/main.lua)", modId, keys[i],
                     v == NULL ? "missing" : "false", strcmp(modId, "verbs.a") == 0 ? "verbs_a" : "verbs_b");
    }
    Json_Free(root);
    return ok;
}

static bool32 RunHeadlessVerbsCheck(void)
{
    static const char *const kKeysA[] = { "add_new",  "add_taken",  "missing", "overwrite_one", "overwrite_sound", "overwrite_look",
                                          "overwrite_move", "list_whole", "one_colour", "none_removes", "incomplete", "replace",
                                          "get_copy", "disable", "digit_anim_id" };
    static const char *const kKeysB[] = { "order", "file_replaces", "two_folders", "overwrite_other_folder", "disable", "after_start" };
    static const char kConflict[] =
        "character 'sonic' field physics.jump_force: verbs.a and verbs.b both changed it; verbs.b's change is in force";
    static const char kRefError[] =
        "animation 'verbs.painted' (verbs.a) names colour list 'verbs.cols' (verbs.a) in colors, which verbs.b disabled";
    const ModCharDef *sonic;
    char path[1024];
    bool32 ok = TRUE, menuConflict = FALSE;
    int rows, kind;
    static ModEnabledSnapshot saved;

    ModLoader_SnapshotEnabled(&saved);
    if (!Verbs_InstallFiles()) {
        printf("[VERBS] FAIL: could not install tests/mods/verbs_a and verbs_b with the test tone (run from the repository root with "
               "HEADLESS_AUDIO_TONES, as scripts/run_checks.sh does)\n");
        Verbs_RemoveFiles();
        return FALSE;
    }
    ModConsole_Clear();
    VERBS_EXPECT(Verbs_Apply(), "verbs.a and verbs.b could not be enabled in that order");
    VERBS_EXPECT(ModLua_FindMod("verbs.a") >= 0 && ModLua_IsModActive(ModLua_FindMod("verbs.a")), "verbs.a did not load");
    VERBS_EXPECT(ModLua_FindMod("verbs.b") >= 0 && ModLua_IsModActive(ModLua_FindMod("verbs.b")), "verbs.b did not load");

    /* the game runs: frame_update, where verbs.b tries the verbs */
    for (int i = 0; i < 3; i++) {
        ModLoader_FireOnFrameUpdate();
    }
    ok &= Verbs_ExpectStorage("verbs.a", kKeysA, (int)ARRAY_COUNT(kKeysA));
    ok &= Verbs_ExpectStorage("verbs.b", kKeysB, (int)ARRAY_COUNT(kKeysB));

    /* what the engine holds: both folders' fields of Sonic, the later one's where both changed one */
    sonic = ModChar_Get(CHARACTER_SONIC);
    VERBS_EXPECT(sonic != NULL && sonic->physics.maxSpeed == 8.0f && sonic->physics.jumpForce == 5.5f && strcmp(sonic->name, "VERBSONIC") == 0,
                 "Sonic is not verbs.a's max_speed 8 with verbs.b's name and jump_force 5.5 (max_speed %g, jump_force %g, name %s)",
                 sonic ? (double)sonic->physics.maxSpeed : 0.0, sonic ? (double)sonic->physics.jumpForce : 0.0, sonic ? sonic->name : "?");
    VERBS_EXPECT(sonic != NULL && sonic->physics.accel == 12.0f / 256.0f && sonic->physics.gravity == 0.1640625f,
                 "Sonic's fields no folder changed are not the game's");
    VERBS_EXPECT(!ModChar_IsOffered(CHARACTER_AMY, 0xFFFFFFFFu, CHARACTER_BIT(CHARACTER_AMY)) && ModChar_IsDisabled(CHARACTER_AMY),
                 "Amy, disabled by verbs.b, is still offered");
    VERBS_EXPECT(ModChar_IsOffered(CHARACTER_CREAM, 0xFFFFFFFFu, CHARACTER_BIT(CHARACTER_CREAM)), "Cream is no longer offered");
    VERBS_EXPECT(ModAudio_IsDisabled(ModAudio_FindCue("se.ring_old")) && !ModAudio_IsDisabled(ModAudio_FindCue("se.jump")),
                 "se.ring_old (disabled by verbs.a) / se.jump are not as the folders left them");
    VERBS_EXPECT(!ModPlayerState_CanResolve("verbs.gone") && ModPlayerState_CanResolve("verbs.hover"), "the disabled move verbs.gone can be entered");

    /* the conflict, in the Mods menu and the console; the reference error in the console */
    VERBS_EXPECT(Content_ConflictCount() == 1 && strcmp(Content_Conflict(0), kConflict) == 0, "the conflict is not recorded once (%d: %s)",
                 Content_ConflictCount(), Content_Conflict(0));
    rows = OverlayMenu_ModsRowCount();
    for (int i = 0; i < rows; i++) {
        const char *text = OverlayMenu_ModsRow(i, &kind, NULL, 0);
        menuConflict |= (kind == OVERLAY_MODS_ROW_INFO && strcmp(text, kConflict) == 0);
    }
    VERBS_EXPECT(menuConflict, "the Mods menu has no row for the conflict");
    VERBS_EXPECT(ModConsole_Has(kConflict), "the console does not show the conflict");
    VERBS_EXPECT(ModConsole_Has(kRefError), "the console does not name the disabled colour list and the animation that needs it");

    /* a reset without the folders: the game's content as it was */
    Verbs_RemoveFiles();
    ModConsole_Clear();
    Check_ApplyOnly(NULL);
    sonic = ModChar_Get(CHARACTER_SONIC);
    VERBS_EXPECT(sonic != NULL && sonic->physics.maxSpeed == 7.5f && sonic->physics.jumpForce == 4.875f && strcmp(sonic->name, "SONIC") == 0,
                 "Sonic is not the game's after a reset without the folders");
    VERBS_EXPECT(ModChar_IsOffered(CHARACTER_AMY, 0xFFFFFFFFu, CHARACTER_BIT(CHARACTER_AMY)) && ModChar_Find("verbs.runner") < 0,
                 "verbs.b's disabling of Amy or verbs.a's character outlived the reset");
    VERBS_EXPECT(!ModAudio_IsDisabled(ModAudio_FindCue("se.ring_old")) && ModAudio_FindCue("verbs.beep") == MOD_AUDIO_NO_CUE,
                 "verbs.a's sound changes outlived the reset");
    VERBS_EXPECT(!Content_Exists(&gContentColors, "verbs.shared") && !Content_Exists(&gContentLooks, "verbs.glow")
                     && !Content_Exists(&gContentAnimations, "verbs.anim") && !Content_Exists(&gContentMoves, "verbs.hover"),
                 "the folders' content outlived the reset");
    VERBS_EXPECT(Content_ConflictCount() == 0 && ModConsole_ErrorCount() == 0, "conflicts (%d) or errors (%d) after a reset without the folders",
                 Content_ConflictCount(), ModConsole_ErrorCount());

    /* the user's mods as they were */
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&saved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/verbs.a.json");
    remove(path);
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/verbs.b.json");
    remove(path);
    if (ok) {
        printf("[VERBS] PASS (%d results from the two folders, the conflict in the Mods menu and the console, the reference error, "
               "a clean reset)\n",
               (int)(ARRAY_COUNT(kKeysA) + ARRAY_COUNT(kKeysB)));
    }
    return ok;
}

/*
 * HEADLESS_TEST_AUDIOAPI=1 (check AUDIOAPI, AUDIO_PLAN.md R1'): the cue registry on its own
 * (every game cue by name and by number), then the fixture mod tests/mods/audio_test, which
 * uses cue ids everywhere a sound is accepted: sa3.audio's verbs, character voices and sounds,
 * animation step sounds and same_as. The fixture reports what Lua saw through its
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

/* A game cue from a quiet state. */
static void R4_CaptureGameCue(u16 cue, int frames)
{
    R4_Quiet();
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

    int modBase = MOD_AUDIO_CUE_BASE + ModAudio_RomCueCount();
    AUDIOAPI_EXPECT(u8 >= modBase && s16 >= modBase && s24 >= modBase && two >= modBase && many >= modBase && low >= modBase,
                    "the fixture's cues are not there");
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

    /* buses on the game's cues: a sampled voice line, and a square/PSG-derived SFX */
    {
        static float reference[R4_RATE * 2];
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

        R4_CaptureGameCue(SE_SELECT, 40);
        base = R4_Rms(0, (int)(sR4Count / 2), 0);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 0.5f);
        R4_CaptureGameCue(SE_SELECT, 40);
        turnedDown = R4_Rms(0, (int)(sR4Count / 2), 0);
        ModAudio_SetBusVolume(MOD_AUDIO_BUS_SFX, 1.0f);
        AUDIOAPI_EXPECT(base > 1e-4f && R4_Near(turnedDown, base * 0.5f, 0.03f), "sfx bus at 0.5 on game cue %d (%s): level %.6f, expected %.6f",
                        SE_SELECT, ModAudio_CueName(SE_SELECT), turnedDown, base * 0.5f);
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

    /* limits: max_instances; the sounds at once are not a budget (priority decides only at the
     * ceiling MOD_AUDIO_VOICE_CEILING, LIMITS_PLAN.md Kind C; check LIMITS plays 300); the limiter on the sum */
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
    AUDIOAPI_EXPECT(ModAudio_InstanceCount(many) == 32 && ModAudio_VoiceCount() == 32, "max_instances 32: %d instances, %d voices", ModAudio_InstanceCount(many),
                    ModAudio_VoiceCount());
    AUDIOAPI_EXPECT(ModAudio_Play(low, NULL) != 0 && ModAudio_Play(two, NULL) != 0 && ModAudio_InstanceCount(many) == 32 && ModAudio_VoiceCount() == 34,
                    "below the ceiling a sound of lower priority did not start beside 32 more important ones (%d voices)", ModAudio_VoiceCount());
    AUDIOAPI_EXPECT(ModAudio_Play(many, NULL) != 0 && ModAudio_InstanceCount(many) == 32 && ModAudio_VoiceCount() == 34,
                    "one more of a cue at its max_instances did not take the place of its oldest");
    R4_Capture(6);
    t = R4_Measure();
    AUDIOAPI_EXPECT(t.peak > 0.75f && t.peak <= 1.0f, "34 voices at once: the peak is %.4f; the limiter keeps the sum above its knee and at or under 1", t.peak);
    R4_Quiet();
    AUDIOAPI_EXPECT(ModAudio_VoiceCount() == 0, "%d voices left after stopping everything", ModAudio_VoiceCount());

    /* sound fields that named their cue before it was registered */
    {
        int late = ModChar_Find("audiotest.late");
        const ModCharDef *def = (late >= 0) ? ModChar_Get(late) : NULL;
        AUDIOAPI_EXPECT(def != NULL, "the character with sounds added afterwards is missing");
        if (def != NULL) {
            ModAudioCueInfo info;
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_HURT) == u8 && CHAR_SOUND(def, FLY) == s16 && CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP) == ModAudio_FindCue("audiotest.aif")
                                && CHAR_ENGINE_SOUND(late, VOICE_HURT) == u8,
                            "fields set before the cue was added do not hold the cue: %d %d %d", CHAR_SOUND(def, VOICE_HURT), CHAR_SOUND(def, FLY),
                            CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            R4_Quiet();
            m4aSongNumStart(CHAR_ENGINE_SOUND(late, VOICE_HURT));
            R4_Capture(45);
            t = R4_Measure();
            AUDIOAPI_EXPECT(R4_Near(t.hz, 440.0f, 0.005f) && R4_Near(t.ampL, full, 0.02f), "the hurt voice set before the cue was added: %.2f Hz at %.5f", t.hz,
                            t.ampL);
            R4_Quiet();
            m4aSongNumStart(CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            R4_Capture(45);
            t = R4_Measure();
            AUDIOAPI_EXPECT(R4_Near(t.hz, 550.0f, 0.005f), "trick_down_followup_sound set before the cue was added: %.2f Hz", t.hz);
            /* an id nobody added: has a number, is not a cue, makes no sound */
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_TRICK) >= modBase && !ModAudio_GetCueInfo(CHAR_SOUND(def, VOICE_TRICK), &info), "a voice that was never added: cue %d",
                            CHAR_SOUND(def, VOICE_TRICK));
            R4_Quiet();
            m4aSongNumStart(CHAR_SOUND(def, VOICE_TRICK));
            m4aSongNumStartOrChange(CHAR_SOUND(def, VOICE_TRICK));
            m4aSongNumStop(CHAR_SOUND(def, VOICE_TRICK));
            R4_Capture(10);
            t = R4_Measure();
            AUDIOAPI_EXPECT(t.first < 0, "a cue that was never added makes sound");
        }
        AUDIOAPI_EXPECT(ModAudio_Resolve(119) == ModAudio_FindCue("audiotest.remap"), "same_as a cue added afterwards: 119 plays %d",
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
            AUDIOAPI_EXPECT(bad >= modBase, "the cue of a refused file does not exist");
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
    static ModEnabledSnapshot saved;
    bool32 ok = ModAudio_SelfTest();
    int count = ModLoader_GetModCount();
    int found = 0;
    char storagePath[1024];

    ModLoader_SnapshotEnabled(&saved);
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

    /* the memory cap held while the script added 4 MiB cues until one was refused; the script
       recorded the total when full and after disabling them (both at start) */
    fixtureMod = ModLua_FindMod("audiotest.main");
    {
        JsonValue *stored = Json_ParseFile(storagePath);
        bytesAtLoad = (stored != NULL) ? (size_t)Json_GetNumber(stored, "bytes_full", 0) : 0;
        AUDIOAPI_EXPECT(bytesAtLoad <= MOD_AUDIO_SAMPLE_CAP_BYTES && bytesAtLoad > MOD_AUDIO_SAMPLE_CAP_BYTES - (size_t)4 * 1024 * 1024,
                        "decoded sound of the fixture after filling up: %zu bytes, the cap is %zu", bytesAtLoad, MOD_AUDIO_SAMPLE_CAP_BYTES);
        AUDIOAPI_EXPECT(stored != NULL && (size_t)Json_GetNumber(stored, "bytes_after", -1) == ModAudio_SampleBytes(fixtureMod),
                        "sa3.audio.memory after disabling: %.0f, the registry counts %zu", (stored != NULL) ? Json_GetNumber(stored, "bytes_after", -1) : -1.0,
                        ModAudio_SampleBytes(fixtureMod));
        Json_Free(stored);
    }
    AUDIOAPI_EXPECT(ModAudio_SampleBytes(fixtureMod) > 0 && ModAudio_SampleBytes(fixtureMod) < (size_t)2 * 1024 * 1024,
                    "decoded sound of the fixture after disabling the large cues: %zu bytes", ModAudio_SampleBytes(fixtureMod));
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
    /* same_as by overwrite and by replace; refused ones change nothing */
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_SPRING) == ModAudio_FindCueByRomIndex(SE_DASH_RING), "overwrite same_as: se.spring plays cue %d",
                    ModAudio_Resolve(SE_SPRING));
    AUDIOAPI_EXPECT(ModAudio_Resolve(117) == ModAudio_FindCueByRomIndex(106) && ModAudio_Resolve(118) == ModAudio_FindCueByRomIndex(106),
                    "replace same_as: se.ring_old_2 plays %d, se.lost_rings plays %d", ModAudio_Resolve(117), ModAudio_Resolve(118));
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_GOAL_RING) == ModAudio_FindCueByRomIndex(SE_GOAL_RING)
                        && ModAudio_Resolve(SE_JUMP) == ModAudio_FindCueByRomIndex(SE_JUMP),
                    "a refused same_as changed something");
    {
        /* the player acts on the replacing cue, for start and for stop */
        int springCue = ModAudio_FindCueByRomIndex(SE_SPRING);
        int dashCue = ModAudio_FindCueByRomIndex(SE_DASH_RING);
        ModAudioCueInfo springInfo;
        ModAudioPlayerState pl;
        bool32 haveInfo = ModAudio_GetCueInfo(springCue, &springInfo);
        m4aMPlayAllStop();
        m4aSongNumStart(SE_SPRING);
        AUDIOAPI_EXPECT(haveInfo && dashCue != MOD_AUDIO_NO_CUE && ModAudio_GetPlayer(springInfo.player, &pl) && pl.playing && pl.cue == dashCue,
                        "starting se.spring did not start se.dash_ring");
        m4aSongNumStop(SE_SPRING);
        AUDIOAPI_EXPECT(haveInfo && ModAudio_GetPlayer(springInfo.player, &pl) && !pl.playing, "stopping se.spring did not stop se.dash_ring");
        m4aMPlayAllStop();
    }
    /* character sound fields given as names */
    {
        int named = ModChar_Find("audiotest.named");
        int silent = ModChar_Find("audiotest.silent");
        const ModCharDef *def = (named >= 0) ? ModChar_Get(named) : NULL;
        const ModCharDef *quiet = (silent >= 0) ? ModChar_Get(silent) : NULL;
        AUDIOAPI_EXPECT(def != NULL && quiet != NULL, "the fixture characters are not there (%d, %d)", named, silent);
        AUDIOAPI_EXPECT(ModChar_Find("audiotest.bad2") < 0 && ModChar_Find("audiotest.bad3") < 0 && ModChar_Find("audiotest.bad4") < 0
                            && ModChar_Find("audiotest.bad5") < 0,
                        "a character with a sound that cannot be a cue was added");
        AUDIOAPI_EXPECT(ModChar_Find("audiotest.bad") >= 0, "a character whose voice is not added yet was refused");
        if (def != NULL && quiet != NULL) {
            AUDIOAPI_EXPECT(CHAR_SOUND(def, VOICE_HURT) == ModAudio_FindCueByRomIndex(VOICE__TAILS__UARGH)
                                && CHAR_SOUND(def, VOICE_DEATH) == ModAudio_FindCueByRomIndex(616)
                                && CHAR_SOUND(def, VOICE_TRICK) == ModAudio_FindCueByRomIndex(VOICE__KNUCKLES__COOL)
                                && CHAR_SOUND(def, VOICE_VICTORY) == ModAudio_FindCueByRomIndex(618)
                                && CHAR_SOUND(def, VOICE_VICTORY_GOLD) == ModAudio_FindCueByRomIndex(VOICE__SONIC__YEAH)
                                && CHAR_SOUND(def, VOICE_SELECT) == ModAudio_FindCueByRomIndex(SE_SELECT)
                                && CHAR_SOUND(def, VOICE_ANNOUNCER_1) == ModAudio_FindCueByRomIndex(SE_JUMP)
                                && CHAR_SOUND(def, VOICE_ANNOUNCER_2) == 0,
                            "voices by name: %d %d %d %d %d %d %d %d", CHAR_SOUND(def, VOICE_HURT), CHAR_SOUND(def, VOICE_DEATH), CHAR_SOUND(def, VOICE_TRICK),
                            CHAR_SOUND(def, VOICE_VICTORY), CHAR_SOUND(def, VOICE_VICTORY_GOLD), CHAR_SOUND(def, VOICE_SELECT), CHAR_SOUND(def, VOICE_ANNOUNCER_1),
                            CHAR_SOUND(def, VOICE_ANNOUNCER_2));
            AUDIOAPI_EXPECT(CHAR_SOUND(def, FLY) == ModAudio_FindCueByRomIndex(SE_SPRING)
                                && CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP) == ModAudio_FindCueByRomIndex(SE_DASH_RING),
                            "ability sounds by name: %d %d", CHAR_SOUND(def, FLY), CHAR_SOUND(def, TRICK_DOWN_FOLLOWUP));
            AUDIOAPI_EXPECT(CHAR_ENGINE_SOUND(named, VOICE_HURT) == ModAudio_FindCueByRomIndex(VOICE__TAILS__UARGH)
                                && CHAR_ENGINE_SOUND(named, VOICE_TRICK) == ModAudio_FindCueByRomIndex(VOICE__KNUCKLES__COOL),
                            "the engine does not read the named voices");
            AUDIOAPI_EXPECT(CHAR_SOUND(quiet, VOICE_HURT) == 0 && CHAR_SOUND(quiet, VOICE_DEATH) == 0 && CHAR_SOUND(quiet, FLY) == 0,
                            "false is not explicit silence: %d %d %d", CHAR_SOUND(quiet, VOICE_HURT), CHAR_SOUND(quiet, VOICE_DEATH), CHAR_SOUND(quiet, FLY));
        }
    }

    if (ok) {
        ok = RunHeadlessAudioR4();
    }

    /* take the fixture out as a user would (files out, reload): nothing of it may be left */
    AudioApi_RemoveFixture();
    {
        /* the Mods menu rereads the folder: the mod whose files are gone stays loaded until the
         * reset and is listed as missing; nothing it added changes */
        bool32 listedMissing = FALSE;
        ModLoader_RefreshDiscovery();
        for (int i = 0; i < ModLoader_GetModCount(); i++) {
            const ModInfo *m = ModLoader_GetMod(i);
            listedMissing = listedMissing || (m != NULL && strcmp(m->id, "audiotest.main") == 0 && m->missing && m->loadedOk);
        }
        AUDIOAPI_EXPECT(listedMissing && ModLua_FindMod("audiotest.main") == fixtureMod && ModAudio_FindCue("audiotest.u8") != MOD_AUDIO_NO_CUE
                            && ModAudio_Resolve(SE_SPRING) == ModAudio_FindCueByRomIndex(SE_DASH_RING) && ModChar_Find("audiotest.named") >= 0,
                        "rereading the mods folder changed a loaded mod (listed missing %d)", (int)listedMissing);
    }
    Check_ApplyOnly(NULL);
    AUDIOAPI_EXPECT(ModAudio_Resolve(SE_SPRING) == ModAudio_FindCueByRomIndex(SE_SPRING)
                        && ModAudio_Resolve(117) == ModAudio_FindCueByRomIndex(117)
                        && ModAudio_Resolve(118) == ModAudio_FindCueByRomIndex(118)
                        && ModAudio_ReplacementCount() == 0,
                    "same_as outlived the mod (%d replacements)", ModAudio_ReplacementCount());
    AUDIOAPI_EXPECT(ModChar_Find("audiotest.named") < 0, "the fixture character outlived the mod");
    AUDIOAPI_EXPECT(ModAudio_CueCount() == ModAudio_RomCueCount(), "%d cues after a reload without the mod", ModAudio_CueCount());
    AUDIOAPI_EXPECT(ModAudio_VoiceCount() == 0 && ModAudio_FindCue("audiotest.u8") == MOD_AUDIO_NO_CUE && ModAudio_SampleBytes(fixtureMod) == 0,
                    "sounds or samples of the fixture outlived it (%d voices, %zu bytes)", ModAudio_VoiceCount(), ModAudio_SampleBytes(fixtureMod));
    AUDIOAPI_EXPECT(ModLua_FindMod("audiotest.main") < 0, "the fixture's Lua side outlived it");
    R4_Run(5, FALSE); /* and the mixer runs on without them */
    {
        long growth = 0;
        if (!Check_SecondCycleKeepsMemory("AUDIOAPI", "audiotest.main", AudioApi_InstallFixture, AudioApi_RemoveFixture, &growth)) {
            ok = FALSE;
        }
        AUDIOAPI_EXPECT(ModAudio_CueCount() == ModAudio_RomCueCount() && ModAudio_ReplacementCount() == 0, "after the second cycle: %d cues, %d replacements",
                        ModAudio_CueCount(), ModAudio_ReplacementCount());
    }
    /* the user's own mods back */
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&saved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    remove(storagePath);
    memcpy(gUserSettings.audioBusVolume, keptBusVolume, sizeof(keptBusVolume));
    memcpy(gUserSettings.audioBusMuted, keptBusMuted, sizeof(keptBusMuted));
    if (ok) {
        printf("[AUDIOAPI] PASS (%d cues, sa3.audio add / overwrite / replace / disable / get / list / info, ids in voices, abilities, animations "
               "and same_as; "
               "sample cues in wav / aiff / ogg: duration, level, pitch, pan; handles, buses, limits, refused files)\n",
               ModAudio_RomCueCount());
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

static ModEnabledSnapshot sApiGateSaved;

static void ApiGateRestore(void)
{
    ModLoader_RemoveFixtureMod("zz_apitest_main");
    ModLoader_RemoveFixtureMod("zz_apitest_peer");
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sApiGateSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/apitest.main.json");
    remove(path);
}

static bool32 ApiGateInstall(void)
{
    ModLoader_SnapshotEnabled(&sApiGateSaved);
    if (!ModLoader_InstallFixtureMod("tests/mods/api_test", "zz_apitest_main")
        || !ModLoader_InstallFixtureMod("tests/mods/api_peer", "zz_apitest_peer")) {
        return FALSE;
    }
    ModLoader_RefreshDiscovery();
    int found = 0;
    int count = ModLoader_GetModCount();
    for (int i = 0; i < count; i++) {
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
static struct Task *TestSpawn_Checkpoint(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("checkpoint", me, regionX, regionY, me->x, id, NULL, NULL, FALSE);
}
static struct Task *TestSpawn_ItemBox(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromItemBox("itembox", (MapEntity_Itembox *)me, regionX, regionY, me->x, id);
}
static struct Task *TestSpawn_Spinner(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModEnemies_Spawn("spinner", me, regionX, regionY, id);
}
static struct Task *TestSpawn_Buzzer(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModEnemies_Spawn("buzzer", me, regionX, regionY, id);
}
static struct Task *TestSpawn_SpringUp(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("spring", me, regionX, regionY, me->x, id, "direction", "spring_up", FALSE);
}
static struct Task *TestSpawn_SpikesUp(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("spikes", me, regionX, regionY, me->x, id, "kind", "spikes_up", FALSE);
}
static struct Task *TestSpawn_Ramp(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("ramp", me, regionX, regionY, me->x, id, NULL, NULL, FALSE);
}
static struct Task *TestSpawn_GrindRail0(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("grind_rail", me, regionX, regionY, me->x, id, "kind", "start", FALSE);
}
static struct Task *TestSpawn_Seesaw(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("seesaw", me, regionX, regionY, me->x, id, NULL, NULL, FALSE);
}
static struct Task *TestSpawn_SunsetBridge(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("sunset_bridge", me, regionX, regionY, me->x, id, NULL, NULL, FALSE);
}
static struct Task *TestSpawn_AirBubbles(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    return ModObjects_SpawnFromMapEntityEx("air_bubbles", me, regionX, regionY, me->x, id, NULL, NULL, FALSE);
}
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
            TestSpawn_Checkpoint(&sMe[0], rx, ry, 0);
        }
        if (frame == 725) {
            /* first box: where the player stands; the fixture's hook cancels it */
            sRings = gStageData.rings;
            ApiPlaceEntity(&sMe[1], p, 0, &rx, &ry);
            sMe[1].index = 2; /* 10 rings */
            TestSpawn_ItemBox(&sMe[1], rx, ry, 0);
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
            TestSpawn_ItemBox(&sMe[2], rx, ry, 0);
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
            TestSpawn_Spinner(&sMe[3], rx, ry, 0);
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
        { API_G_PLAYER, "box" },
        { API_G_PLAYER, "collision" },
        { API_G_PLAYER, "set_collision" },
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
 * HEADLESS_TEST_SPRITES=1: loads the emblem sheet of the fixture tests/mods/sprites_test (cut into 48x48 poses when loaded,
 * each drawn as one picture), animates it inside a stage through the normal sprite pipeline and
 * checks that it reaches the screen; then the fixture mod tests/mods/sprites_test runs the whole
 * sprite and colour API (sa3.sprites, sa3.colors) and its sprites are found on the screen and the HUD.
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

static ModEnabledSnapshot sSpriteGateSaved;

static bool32 SpriteGateInstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/sprites_test", "zz_spritetest"); }
static void SpriteGateRemoveFiles(void) { ModLoader_RemoveFixtureMod("zz_spritetest"); }

static void SpriteGateRestore(void)
{
    SpriteGateRemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sSpriteGateSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/spritetest.main.json");
    remove(path);
}

static bool32 SpriteGateInstall(void)
{
    ModLoader_SnapshotEnabled(&sSpriteGateSaved);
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
    static int sLegacyFrames = 0;
    static int sLegacyPixels = 0;
    const int sprX = 60, sprY = 40;

    if (frame == 0) {
        ok = TRUE;
        if (!SpriteGateInstall()) {
            printf("[SPRITE_TEST] FAIL: could not install tests/mods/sprites_test fixture (run from the repository root)\n");
            SpriteGateRestore();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        return -1;
    }
    if (frame == 10) {
        /* the emblem: the fixture's definition file sprites/spritestest/emblem.lua, a sheet of four
         * 48x48 poses beside it (sprites/spritestest/emblem/emblem.png) */
        sAnim = SpriteStore_FindAnim("spritestest.emblem");
        if (sAnim < MOD_SPRITE_ANIM_BASE || !ModSprite_GetInfo(sAnim, &sInfo)) {
            printf("[SPRITE_TEST] FAIL: the fixture's animation spritestest.emblem was not added (anim=%d)\n", sAnim);
            SpriteGateRestore();
            return 0;
        }

        sSpriteTestTask = TaskCreate(Task_SpriteTest, sizeof(SpriteTestTask), 0x2000, 0, NULL);
        SpriteTestTask *t = TASK_DATA(sSpriteTestTask);
        memset(t, 0, sizeof(*t));
        Sprite *s = &t->s;
        SPRITE_INIT(s, sAnim, 0, 2, 0);
        s->x = sprX;
        s->y = sprY;
        return -1;
    }
    if (frame < 100) {
        return -1;
    }
    if (frame == 100) {
        SpriteTestTask *t = TASK_DATA(sSpriteTestTask);
        const SpriteFrame *first = NULL;
        int firstFrame = -1;
        SPRITE_TEST_CHECK(sInfo.frameCount == 4 && sInfo.variantCount == 1, "info frames=%u variants=%u", sInfo.frameCount, sInfo.variantCount);
        SPRITE_TEST_CHECK(ModSprite_VariantFirstFrame(sAnim, 0, &firstFrame, &first) && first->width == 48 && first->height == 48
                              && first->originX == 24 && first->originY == 24,
                          "the emblem's first pose is not a 48x48 picture with its origin at 24,24");
        SPRITE_TEST_CHECK(t->updates >= 80, "sprite task ran %u times", (unsigned)t->updates);
        SPRITE_TEST_CHECK(t->framesSeen == 0xF, "animation did not cycle through all 4 frames (mask 0x%X)", (unsigned)t->framesSeen);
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
        sLegacyPixels = orangePixels;

        TaskDestroy(sSpriteTestTask);
        sSpriteTestTask = NULL;
        ModSprite_ResetForReload();

        /* the fixture again from the start (a reset), for the stage part */
        SPRITE_TEST_CHECK(Check_ApplyOnly("spritetest.main"), "the fixture did not load a second time");
        if (!ok) {
            SpriteGateRestore();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        return -1;
    }

    if (frame == 186) {
        /* a drawn frame asks the looks' Lua maps for the colours they draw, as a played one does
         * (headless frames are not drawn); the mod saves what it was asked in the frames after */
        DrawFrame(gameImage);
        ModSprite_AnswerLookMaps();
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
            "full_list_err", "bad_rect_err", "missing_err", "info_poses_ok", "find_ok", "info_sheet_ok", "info_rich_ok",
            "info_full_ok", "info_recolor_ok", "recolor_full_err", "colors_api_ok", "colors_write_ok", "colors_replace_err",
            "look_ok", "look_err", "replace_desc_ok", "replace_anim_ok", "replace_pose_ok", "spawn_ok",
            "instance_fields_ok", "map_called", "acmd_frame0_hb_ok", "acmd_frame0_attrs_ok", "acmd_frame0_translate_ok",
            "acmd_frame1_clear_ok", "acmd_next_anim_ok", "acmd_box_numbers_ok", "acmd_hitbox_removed", "hud_drawn",
        };
        for (size_t i = 0; r != NULL && i < ARRAY_COUNT(kLuaChecks); i++) {
            SPRITE_TEST_CHECK(Json_GetBool(r, kLuaChecks[i], FALSE), "Lua fixture check '%s' failed", kLuaChecks[i]);
        }
        SPRITE_TEST_CHECK(r != NULL && Json_GetInt(r, "tick_count", 0) >= 60, "tick_count=%d", r ? Json_GetInt(r, "tick_count", 0) : 0);
        Json_Free(stored);

        ModSpriteStats st;
        ModSprite_GetStats(&st);
        SPRITE_TEST_CHECK(st.activeSlots >= 5 && st.activeInstances >= 7 && st.activeRomReplaces == 1 && st.liveBytes > 0,
                          "unexpected stats in Act 1 (slots=%d inst=%d rep=%d bytes=%zu)",
                          st.activeSlots, st.activeInstances, st.activeRomReplaces, st.liveBytes);

        DrawFrame(gameImage);
        memset(hudImage, 0, (size_t)gBaseDisplayWidth * gBaseDisplayHeight * sizeof(u16));
        ComposeHudOverlay();

        int uniq8 = SpriteCountUniqueWorld(28, 32, 60, 64);
        SPRITE_TEST_CHECK(uniq8 >= 24, "the 40-colour sprite showed only %d unique colors (expected >=24)", uniq8);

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
                          "HUD draw_sprite check (richColors=%d recolorPx=%d repPx=%d)", hud8, hudRecGc, hudRepMw);
        {
            /* the look's Lua map turned the red pose green; the tint look made it bluer */
            int mapGc = 0, mapRed = 0, lookRed = 0;
            SpriteCheckColorStats(FALSE, 184, 124, 216, 156, &mapGc, &mapRed, NULL, NULL, NULL);
            SpriteCheckColorStats(FALSE, 104, 124, 136, 156, NULL, &lookRed, NULL, NULL, NULL);
            SPRITE_TEST_CHECK(mapGc >= 600 && mapRed == 0, "the look with a Lua map (green=%d red=%d)", mapGc, mapRed);
            SPRITE_TEST_CHECK(lookRed == 0, "the tint look left %d pure red pixels", lookRed);
        }

        if (sHeadlessRender) {
            DumpHeadlessNamedPng("sprites_3a_act1.png");
        }

        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_2), ASPECT_3_2, 1.0f);
        return -1;
    }

    if (frame < 240) {
        return -1;
    }
    if (frame == 240) {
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
        SPRITE_TEST_CHECK(affRed2 >= 150, "the rotated sprite did not survive the change to Act 2 (red=%d)", affRed2);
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
        SPRITE_TEST_CHECK(ModSprite_GetInfo(1333, &romInfo) && !romInfo.replaced, "ROM anim 1333 was not restored by a reload without the mod");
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
            printf("[SPRITE_TEST] PASS (anim=%d, frames=%d, pixels=%d, api=OK, reload_bytes=%zu)\n", sAnim, sLegacyFrames, sLegacyPixels,
                   cycleBytes);
        }
        return ok ? 1 : 0;
    }
    return -1;
}

/*
 * HEADLESS_TEST_PICTURES=1 (check PICTURES): the renderer draws each sprite as one picture
 * (LUA_MOD_PLAN.md Section 3.2, the renderer contract). The fixture mod tests/mods/pictures_test
 * places mod sprites on the screen of 1-1: an indexed picture drawn in a colour list and flipped, a
 * full-colour one rotated and scaled, two sprites where priority wins over their order, a picture
 * with half-clear pixels, one sprite for each kind of look (replace, tint, lighten, darken, flash,
 * alpha, a Lua map), and three across a water line the check puts at row 80: one with an
 * underwater colour list, one with an underwater look and one that takes the zone's water look.
 * Its Lua also shows that a colour list on a full-colour picture is refused with the documented
 * message. The check reads the pixels.
 */
#define PICTURES_WATER_LINE 142

static void PicturesVCount(void)
{
    gSpriteUnderwaterNow = TRUE; /* as the water line does (water_effects.c) */
    REG_IF = INTR_FLAG_VCOUNT;
}

/* Before each drawn frame: it starts above the water line (core.c resets that at VBlank), and
 * the line comes at row PICTURES_WATER_LINE. */
static void PicturesArmWaterLine(void)
{
    gSpriteUnderwaterNow = FALSE;
    gVCountCompare = PICTURES_WATER_LINE;
    gIntrTable[INTR_INDEX_VCOUNT] = PicturesVCount;
    REG_IME = 1;
    REG_IE |= INTR_FLAG_VCOUNT;
    REG_DISPSTAT |= DISPSTAT_VCOUNT_INTR;
}

static bool32 PicturesInstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/pictures_test", "zz_picturestest"); }
static void PicturesRemoveFiles(void) { ModLoader_RemoveFixtureMod("zz_picturestest"); }

/* The 8-bit colour at a point of the world layer (screen coordinates). */
static bool32 PicturesRgb(int x, int y, int *r, int *g, int *b)
{
    u16 px = 0;
    if (!SpriteReadWorldRgb555(x, y, &px)) {
        return FALSE;
    }
    *r = (px & 0x1F) << 3;
    *g = ((px >> 5) & 0x1F) << 3;
    *b = ((px >> 10) & 0x1F) << 3;
    return TRUE;
}

/* The alpha of a point of the world layer: in a stage it is mixed with the background afterwards. */
static int PicturesAlpha(int x, int y)
{
    if (!sHasSeparateBg || x < 0 || y < 0 || x >= gDisplayWidth || y >= gDisplayHeight) {
        return 255;
    }
    return (int)(sWorldRgba[y * gDisplayWidth + x] >> 24);
}

#define PICTURES_NEAR(v, want) ((v) >= (want) - 12 && (v) <= (want) + 12)

#define PICTURES_CHECK(cond, ...)                                                                                                          \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[PICTURES] FAIL: " __VA_ARGS__);                                                                                       \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static int RunHeadlessPicturesStep(int frame)
{
    static bool32 ok = TRUE;
    static u16 sWaterLook = LOOK_NONE;
    int r, g, b;

    if (frame == 0) {
        ok = TRUE;
        PICTURES_CHECK(PicturesInstallFiles() && Check_ApplyOnly("picturestest.main"), "could not install tests/mods/pictures_test");
        if (!ok) {
            PicturesRemoveFiles();
            return 0;
        }
        PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
        return -1;
    }
    if (frame == 20) {
        /* a water line at row 80: the zone's water look darkens by half */
        sWaterLook = Look_Create("");
        Look_AddOp(sWaterLook, LOOK_OP_DARKEN, 128, 0);
        gSpriteWaterLook = sWaterLook;
        gVCountCompare = PICTURES_WATER_LINE;
        gIntrTable[INTR_INDEX_VCOUNT] = PicturesVCount;
        REG_IE |= INTR_FLAG_VCOUNT;
        REG_DISPSTAT |= DISPSTAT_VCOUNT_INTR;
        return -1;
    }
    if (frame < 120) {
        return -1;
    }
    if (frame == 120) {
        /* a drawn frame asks the looks' Lua maps for the colours they draw, as a played one does;
         * the mod saves what it was asked in the frames after */
        PicturesArmWaterLine();
        DrawFrame(gameImage);
        ModSprite_AnswerLookMaps();
        return -1;
    }
    if (frame < 124) {
        return -1;
    }

    /* the sprites alone, over the backdrop: no background layers, no blending */
    gDispCnt &= ~(DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_BG3_ON);
    REG_DISPCNT = gDispCnt;
    gBldRegs.bldCnt = 0;
    REG_BLDCNT = 0;
    if (sHeadlessRender) {
        PicturesArmWaterLine();
        DumpHeadlessNamedPng("pictures.png");
    }
    PicturesArmWaterLine();
    DrawFrame(gameImage); /* the frame the reads below look at */
    {
        JsonValue *stored = NULL, *res;
        char path[1024];
        Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/picturestest.main.json");
        stored = Json_ParseFile(path);
        res = (stored != NULL) ? Json_Get(stored, "results") : NULL;
        PICTURES_CHECK(res != NULL && Json_GetBool(res, "spawn_ok", FALSE), "the fixture's sprites were not all spawned");
        PICTURES_CHECK(res != NULL && Json_GetBool(res, "full_list_err", FALSE),
                          "a colour list on a full-colour picture was not refused with the documented message");
        PICTURES_CHECK(res != NULL && Json_GetBool(res, "map_answered", FALSE), "the look's Lua map was never asked");
        Json_Free(stored);
    }

    /* A: an indexed picture in a colour list (its own colours are white and grey), flipped */
    PICTURES_CHECK(PicturesRgb(16, 30, &r, &g, &b) && r < 40 && g >= 240, "A, left half after the flip: %d,%d,%d (want the list's green)", r, g, b);
    PICTURES_CHECK(PicturesRgb(32, 30, &r, &g, &b) && r >= 240 && g < 40, "A, right half after the flip: %d,%d,%d (want the list's red)", r, g, b);
    {
        /* B: full colour, rotated a quarter turn and doubled: its halves lie above and below */
        int orange = 0, blue = 0;
        long oy = 0, by = 0;
        for (int y = 0; y < 64; y++) {
            for (int x = 44; x < 116; x++) {
                if (!PicturesRgb(x, y, &r, &g, &b)) {
                    continue;
                }
                if (r >= 240 && PICTURES_NEAR(g, 144) && b < 60) {
                    orange++;
                    oy += y;
                } else if (r < 20 && g < 20 && b >= 240) {
                    blue++;
                    by += y;
                }
            }
        }
        PICTURES_CHECK(orange >= 700 && blue >= 700, "B: %d orange and %d blue pixels (want a doubled picture)", orange, blue);
        PICTURES_CHECK(orange > 0 && blue > 0 && labs(oy / (orange ? orange : 1) - by / (blue ? blue : 1)) >= 16,
                          "B: the halves are not one above the other (not rotated)");
    }
    /* P over Q: priority wins over the order */
    PICTURES_CHECK(PicturesRgb(150, 30, &r, &g, &b) && r >= 240 && g < 20, "P/Q: %d,%d,%d (want P's red in front)", r, g, b);
    /* S: half-clear blue over the stage */
    PICTURES_CHECK(PicturesRgb(200, 30, &r, &g, &b) && b >= 200 && PicturesAlpha(200, 30) > 0 && PicturesAlpha(200, 30) < 255,
                   "S: %d,%d,%d alpha %d (want half-clear blue)", r, g, b, PicturesAlpha(200, 30));
    /* the looks on grey 128,128,128 */
    PICTURES_CHECK(PicturesRgb(16, 110, &r, &g, &b) && r < 20 && g >= 240 && b < 20, "replace: %d,%d,%d (want green)", r, g, b);
    PICTURES_CHECK(PicturesRgb(50, 110, &r, &g, &b) && r < 20 && g < 20 && b >= 240, "tint: %d,%d,%d (want blue)", r, g, b);
    PICTURES_CHECK(PicturesRgb(84, 110, &r, &g, &b) && PICTURES_NEAR(r, 192) && PICTURES_NEAR(b, 192), "lighten: %d,%d,%d (want 192)", r, g, b);
    PICTURES_CHECK(PicturesRgb(118, 110, &r, &g, &b) && PICTURES_NEAR(r, 64) && PICTURES_NEAR(b, 64), "darken: %d,%d,%d (want 64)", r, g, b);
    PICTURES_CHECK(PicturesRgb(152, 110, &r, &g, &b) && r >= 240 && g < 20 && b < 20, "flash: %d,%d,%d (want red)", r, g, b);
    PICTURES_CHECK(PicturesRgb(186, 110, &r, &g, &b) && PicturesAlpha(186, 110) > 0 && PicturesAlpha(186, 110) < 255,
                   "alpha: %d,%d,%d alpha %d (want half-clear grey)", r, g, b, PicturesAlpha(186, 110));
    PICTURES_CHECK(PicturesRgb(220, 110, &r, &g, &b) && r >= 240 && g >= 240 && b < 20, "map: %d,%d,%d (want yellow)", r, g, b);
    /* across the water line */
    PICTURES_CHECK(PicturesRgb(42, 134, &r, &g, &b) && r >= 240 && b < 20, "W above the line: %d,%d,%d (want red)", r, g, b);
    PICTURES_CHECK(PicturesRgb(42, 150, &r, &g, &b) && r < 20 && b >= 240, "W below the line: %d,%d,%d (want its underwater list's blue)", r, g, b);
    PICTURES_CHECK(PicturesRgb(86, 134, &r, &g, &b) && r >= 240 && PICTURES_NEAR(g, 144), "F above the line: %d,%d,%d (want orange)", r, g, b);
    PICTURES_CHECK(PicturesRgb(86, 150, &r, &g, &b) && r < 20 && b >= 240, "F below the line: %d,%d,%d (want its underwater look's blue)", r, g, b);
    PICTURES_CHECK(PicturesRgb(115, 134, &r, &g, &b) && r >= 240, "Z above the line: %d,%d,%d (want red)", r, g, b);
    PICTURES_CHECK(PicturesRgb(115, 150, &r, &g, &b) && PICTURES_NEAR(r, 124) && g < 20, "Z below the line: %d,%d,%d (want the zone's darker red)", r,
                      g, b);

    gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
    REG_DISPSTAT &= ~DISPSTAT_VCOUNT_INTR;
    gVCountCompare = 0;
    gSpriteWaterLook = LOOK_NONE;
    PicturesRemoveFiles();
    Check_ApplyOnly(NULL);
    if (ok) {
        printf("[PICTURES] PASS (indexed and full colour; a list, flips, rotation, scale, priority, soft edges, every look, the water line)\n");
    } else {
        printf("[PICTURES] failed (see above)\n");
    }
    return ok ? 1 : 0;
}

/*
 * HEADLESS_TEST_CHARS=1: plays a stage as the fixture tests/mods/char_test's character (a 6th
 * roster entry, real id 5), checks its physics numbers and triggers its Lua double-jump hook with
 * real button presses; then sa3.characters.replace("sonic") from tests/mods/char_replace_test;
 * and a reset without either leaves the game's five as they were.
 */
#define CHAR_TEST_ID "chartest.runner"
#define CHAR_TEST_MOD_ID "chartest.main"
#define CHAR_TEST_MOD_DIR "zz_chartest"

#define CHAR_TEST_CHECK(cond, ...)                                                                                                         \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[CHAR_TEST] FAIL: " __VA_ARGS__);                                                                                      \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

static bool32 CharReplace_InstallFiles(void) { return ModLoader_InstallFixtureMod("tests/mods/char_replace_test", "zz_charreplace"); }
static void CharReplace_RemoveFiles(void) { ModLoader_RemoveFixtureMod("zz_charreplace"); }

static ModEnabledSnapshot sCharTestSaved;

/* Installs tests/mods/char_test and applies it alone, as a reset does. */
static bool32 CharTest_Install(void)
{
    ModLoader_SnapshotEnabled(&sCharTestSaved);
    return ModLoader_InstallFixtureMod("tests/mods/char_test", CHAR_TEST_MOD_DIR) && Check_ApplyOnly(CHAR_TEST_MOD_ID);
}

/* Takes the fixture out and puts the user's mods back as they were. */
static void CharTest_Restore(void)
{
    ModLoader_RemoveFixtureMod(CHAR_TEST_MOD_DIR);
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sCharTestSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    char path[1024];
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" CHAR_TEST_MOD_ID ".json");
    remove(path);
}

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
        if (!CharTest_Install()) {
            printf("[CHAR_TEST] FAIL: could not install the fixture mod from tests/mods/char_test (run from the repository root)\n");
            CharTest_Restore();
            return 0;
        }
        static const char *const kNames[NUM_CHARACTERS] = { "sonic", "cream", "tails", "knuckles", "amy" };
        for (int i = 0; i < NUM_CHARACTERS; i++) {
            const ModCharDef *vd = ModChar_Get(i);
            char idleName[48];
            s16 idle = -1;
            u16 idleVariant = 0;
            snprintf(idleName, sizeof(idleName), "%s.idle", kNames[i]);
            /* its file names its own animations by slot: its idle is "<id>.idle" */
            if (vd == NULL || !vd->loadedFromLua || ModChar_Find(kNames[i]) != i || !ModChar_SlotAnim(i, MOD_SLOT_IDLE, &idle, &idleVariant)
                || idle != SpriteStore_FindAnim(idleName)) {
                printf("[CHAR_TEST] FAIL: vanilla character %d ('%s') not properly loaded from Lua (vd=%p idle=%s)\n", i, kNames[i],
                       (const void *)vd, idle >= 0 ? SpriteStore_AnimName(idle) : "none");
                CharTest_Restore();
                return 0;
            }
        }
        if (CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) != ModAudio_FindCueByRomIndex(VOICE__SONIC__WHOA)
            || ModChar_KnockbackX(CHARACTER_SONIC) != 0x0160) {
            printf("[CHAR_TEST] FAIL: Sonic Lua voices/knockback mismatch\n");
            CharTest_Restore();
            return 0;
        }
        sRosterId = ModChar_Find(CHAR_TEST_ID);
        const ModCharDef *info = ModChar_Get(sRosterId);
        if (ModChar_GetCount() != NUM_CHARACTERS + 1 || info == NULL || sRosterId != NUM_CHARACTERS) {
            printf("[CHAR_TEST] FAIL: roster has %d entries, '%s' is %d\n", ModChar_GetCount(), CHAR_TEST_ID, sRosterId);
            CharTest_Restore();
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
                CharTest_Restore();
                return 0;
            }
            if (frame > 200 && gInGameplayStage && !(p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                Sprite2 *s = &p->spriteInfoBody->s;
                DrawFrame(gameImage);
                CHAR_TEST_CHECK(ModChar_GetPlayerChar(p) == sRosterId && p->charFlags.character == (u16)sRosterId,
                                "player is roster %d / engine character %d (expected real id %d)", ModChar_GetPlayerChar(p),
                                p->charFlags.character, sRosterId);
                /* a copy of Sonic's file: it shows the animations its slots name, Sonic's */
                CHAR_TEST_CHECK(ModChar_PlayerSlotOfAnim(p, (s16)s->anim) >= 0 && ModChar_IsSlotAnim(p, MOD_SLOT_IDLE, (s16)SpriteStore_FindAnim("sonic.idle")),
                                "player sprite shows %s, not an animation one of its slots names", SpriteStore_AnimName(s->anim));
                CHAR_TEST_CHECK(p->limbCount == 0, "template limb sprites still attached");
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
            ModLoader_RemoveFixtureMod(CHAR_TEST_MOD_DIR);
            Check_ApplyOnly(NULL);
            ok = TRUE;
            CHAR_TEST_CHECK(ModChar_GetCount() == NUM_CHARACTERS, "roster still has %d entries after a reload without the mod", ModChar_GetCount());
            CHAR_TEST_CHECK(ModChar_Find(CHAR_TEST_ID) < 0 && ModLua_FindMod(CHAR_TEST_MOD_ID) < 0, "the custom character or its mod outlived the reload");
            CHAR_TEST_CHECK(p->charFlags.character == CHARACTER_SONIC && ModChar_GetForPlayer(p) == ModChar_Get(CHARACTER_SONIC)
                                && ModChar_IsSlotAnim(p, MOD_SLOT_IDLE, (s16)SpriteStore_FindAnim("sonic.idle")),
                            "player still bound to the character of the mod that is gone (char=%u)", p->charFlags.character);
            sOk = sOk && ok;

            /* sa3.characters.overwrite("sonic", ...): the fixture is installed and applied before the stage starts */
            ok = TRUE;
            CHAR_TEST_CHECK(CharReplace_InstallFiles() && Check_ApplyOnly("charreplace.test"), "failed to install char_replace_test fixture");
            const ModCharDef *rep = ModChar_Get(CHARACTER_SONIC);
            CHAR_TEST_CHECK(rep != NULL && rep->modified && strcmp(rep->name, "MODSONIC") == 0,
                            "overwrite('sonic') did not update Sonic name (%s)", rep ? rep->name : "<null>");
            CHAR_TEST_CHECK(CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) == ModAudio_FindCueByRomIndex(0x266),
                            "overwrite('sonic') hurt voice=0x%X", CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT));
            CHAR_TEST_CHECK(rep != NULL && rep->physics.jumpForce == 4.875f && rep->physics.accel == 12.0f / 256.0f,
                            "overwrite('sonic') changed fields it did not name (jump_force %g)", rep ? rep->physics.jumpForce : 0.0);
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
                CharTest_Restore();
                return 0;
            }
            if (sTimer > 200 && gInGameplayStage && !(p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                CHAR_TEST_CHECK(p->unk8C == (s32)(8.25f * 256.0f), "overwrite('sonic') max_speed not applied (0x%X)", (unsigned)p->unk8C);
                CharReplace_RemoveFiles();
                Check_ApplyOnly(NULL);
                const ModCharDef *restored = ModChar_Get(CHARACTER_SONIC);
                CHAR_TEST_CHECK(restored != NULL && !restored->modified && strcmp(restored->name, "SONIC") == 0
                                    && CHAR_ENGINE_SOUND(CHARACTER_SONIC, VOICE_HURT) == ModAudio_FindCueByRomIndex(VOICE__SONIC__WHOA),
                                "a reload without the replace mod did not restore Sonic cleanly (%s)", restored ? restored->name : "<null>");
                CHAR_TEST_CHECK(ModLua_FindMod("charreplace.test") < 0 && ModChar_GetCount() == NUM_CHARACTERS,
                                "the replace mod outlived the reload (roster %d)", ModChar_GetCount());
                {
                    long growth = 0;
                    if (!Check_SecondCycleKeepsMemory("CHAR_TEST", "charreplace.test", CharReplace_InstallFiles, CharReplace_RemoveFiles, &growth)) {
                        ok = FALSE;
                    }
                }
                CharTest_Restore();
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
 * with a per-frame attack box defeating an enemy, a custom Lua movement solver, and that a reload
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
    Player *partner = &gPlayers[p->charFlags.partnerIndex];
    Player savedPartner = *partner;
    bool32 ok = TRUE;

#define CHARS3C_SAME(got, want) (((got) == NULL) ? ((want) == NULL) : ((want) != NULL && strcmp((got), (want)) == 0))
#define CHARS3C_BIND(got, want, what, pr)                                                                                              \
    do {                                                                                                                               \
        const char *g_ = (got);                                                                                                        \
        const char *w_ = (want);                                                                                                       \
        CHARS3C_CHECK(CHARS3C_SAME(g_, w_), "%s+%s %s is '%s', the game has '%s'", kNames[c], kNames[pr], what, g_ ? g_ : "<none>",    \
                      w_ ? w_ : "<none>");                                                                                             \
    } while (0)

    for (int c = 0; c < NUM_CHARACTERS; c++) {
        p->charFlags.character = c;
        p->unk54 = 0;
        p->keyInput = 0;
        for (int pr = 0; pr < NUM_CHARACTERS; pr++) {
            u32 bits = ModChar_GetPairAbilityFlags(c, pr);
            int vg = (int)((bits >> 3) & 3u);
            int va = (int)((bits >> 14) & 3u);
            int vj = (int)((bits >> 7) & 3u);
            partner->charFlags.character = pr;
            p->unkC = bits;
            p->moveState = saved.moveState & ~(MOVESTATE_80 | MOVESTATE_2);
            CHARS3C_BIND(ModChar_SelectGroundAttack(p), kGround[c][vg], "ground attack", pr);
            CHARS3C_BIND(ModChar_SelectAirAttack(p), kAir[c][va], "air attack", pr);
            CHARS3C_BIND(ModChar_SelectAirJump(p), kJump[c][vj], "air jump", pr);
            p->moveState |= MOVESTATE_80;
            if (c == TAILS) {
                const char *wantWater = (bits & 0x400000u) ? "tails.swim_dash" : (bits & 0x200000u) ? "tails.swim" : NULL;
                CHARS3C_BIND(ModChar_SelectAirJump(p), wantWater, "underwater air jump", pr);
            } else {
                CHARS3C_BIND(ModChar_SelectAirJump(p), kJumpWater[c][vj], "underwater air jump", pr);
            }
        }
    }
    /* directional attacks (with partners that grant those flags) */
    p->moveState = saved.moveState & ~(MOVESTATE_80 | MOVESTATE_2);
    p->charFlags.character = SONIC;
    partner->charFlags.character = KNUCKLES;
    p->unkC = ModChar_GetPairAbilityFlags(SONIC, KNUCKLES);
    p->keyInput = DPAD_UP;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "sonic.trick_up"), "sonic+knuckles attack+up is not sonic.trick_up");
    p->keyInput = DPAD_DOWN;
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "sonic.bound_attack"), "sonic+knuckles attack+down is not sonic.bound_attack");
    p->charFlags.character = CREAM;
    partner->charFlags.character = AMY;
    p->unkC = ModChar_GetPairAbilityFlags(CREAM, AMY);
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "cream.trick_down"), "cream+amy attack+down is not cream.trick_down");
    p->charFlags.character = KNUCKLES;
    partner->charFlags.character = AMY;
    p->unkC = ModChar_GetPairAbilityFlags(KNUCKLES, AMY);
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "knuckles.drill_claw"), "knuckles+amy attack+down is not knuckles.drill_claw");
    p->charFlags.character = AMY;
    partner->charFlags.character = SONIC;
    p->unkC = ModChar_GetPairAbilityFlags(AMY, SONIC);
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectAirAttack(p), "amy.hammer_dive"), "amy+sonic attack+down is not amy.hammer_dive");
    partner->charFlags.character = KNUCKLES;
    p->unkC = ModChar_GetPairAbilityFlags(AMY, KNUCKLES);
    CHARS3C_CHECK(CHARS3C_SAME(ModChar_SelectGroundAttack(p), "amy.hammer_jump"), "amy+knuckles ground attack+down is not amy.hammer_jump");
    *partner = savedPartner;
    /* the R-button tricks */
    {
        static const char *const kTrick[NUM_CHARACTERS][3] = {
            { "sonic.air_trick_up", "sonic.bound_attack", "sonic.trick_neutral" },
            { "cream.trick_up", "cream.trick_down", "cream.trick_forward" },
            { "cream.trick_up", "cream.trick_down", "cream.trick_forward" },
            { NULL, NULL, NULL },
            { "sonic.air_trick_up", "amy.hammer_dive", "sonic.trick_neutral" },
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
    /* Step 3C4: the moves those names stand for must resolve and enter as Lua states */
    {
        static const char *const kIds[] = {
            "sonic.air_trick_up", "amy.air_trick_up", "sonic.trick_up",
            "cream.trick_down", "amy.hammer_dive",
        };
        for (size_t i = 0; i < ARRAY_COUNT(kIds); i++) {
            p->callback = NULL;
            p->moveState = saved.moveState;
            CHARS3C_CHECK(ModPlayerState_Enter(p, kIds[i]) && p->callback == Player_LuaStateTrampoline
                              && ModPlayerState_IsActive(p, kIds[i]),
                          "move '%s' did not enter as a Lua state", kIds[i]);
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
    bool32 charging = name != NULL && strcmp(name, "shared.spin_dash_charge_update") == 0;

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
            if (strcmp(name, "shared.crouch_update") == 0 && sd->timer > 40) {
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
            if (strcmp(name, "shared.spin_roll") == 0) {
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
 *  - sound/samples/sample_NNN: a generated tone is put in place of the sample of one voice clip; the
 *    clip then plays the tone, and the original again once the mod is gone.
 *  - The ring cue: real rings of Zone 1 Act 1 are collected (the player is put on one for a
 *    frame) with the fixture tests/mods/audio_sfx, which makes the ring play a tone (same_as, at
 *    load), in each state of its "audio_play" handler: the cue that was asked for, the tone,
 *    cancelled, a choice by the start (no, then yes), another cue, the cue asked for, the tone
 *    again, and after the mod was taken away. What sounded is read from the captured mixer output (Platform_SetAudioCapture), with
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

extern void Task_RingsMgrStage(void);
extern void Call__Player_8014550(Player *p);

static bool32 sSfxOk = TRUE;
static ModEnabledSnapshot sSfxSaved; /* the user's mods as they were (shared by the sound checks) */
static float sSfxKeptBusVolume[5];
static bool8 sSfxKeptBusMuted[5];
static float sSfxRef[R4_RATE * 2 * 2]; /* the voice clip as the game has it */
static u32 sSfxRefCount;

static bool32 Sfx_Sounding(int player, int cue)
{
    ModAudioPlayerState st;
    int want = (cue >= 0 && cue < MOD_AUDIO_CUE_BASE) ? ModAudio_FindCueByRomIndex((u16)cue) : cue;
    if (!ModAudio_GetPlayer(player, &st) || want == MOD_AUDIO_NO_CUE) {
        return FALSE;
    }
    return st.playing && st.cue == want;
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
            if (Sfx_Sounding(player, kSfxWatch[i])) {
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
            ModAudioCueInfo info;
            int expectedPlayer = ModAudio_GetCueInfo(ModAudio_FindCueByRomIndex(cue), &info) ? info.player : -1;
            SFX_EXPECT(expectedPlayer >= 0 && sSfxSeenOn[i] == (u8)(1 << expectedPlayer),
                       "%s: '%s' should sound on player %s; players that had it: mask 0x%X", what, ModAudio_CueName(cue),
                       ModAudio_PlayerName(expectedPlayer), sSfxSeenOn[i]);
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
    { 0, SFX_RING, 0.0f, 0.0f, "an audio_play handler returns the cue that was asked for" },
    { 1, SFX_TONE, 1320.0f, 0.4f, "same_as from load, no handler in the way" },
    { 2, SFX_SILENT, 0.0f, 0.0f, "an audio_play handler returns false" },
    { 3, SFX_RING, 0.0f, 0.0f, "a handler that chooses by the start says no" },
    { 4, SFX_TONE, 660.0f, 0.25f, "a handler that chooses by the start says yes" },
    { 5, SFX_TONE, 440.0f, 0.5f, "an audio_play handler returns another cue" },
    { 6, SFX_RING, 0.0f, 0.0f, "the handler returns the cue that was asked for again" },
    { 7, SFX_TONE, 1320.0f, 0.4f, "same_as again" },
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
            if (Sfx_Sounding(player, SE_RING_OLD_2)) {
                sRingSong = TRUE;
                sRingPlayer = player;
            }
        }
        sVoices = sVoices || ModAudio_IsPlaying(ModAudio_FindCue("audiosfx.tone"))
                  || ModAudio_IsPlaying(ModAudio_FindCue("audiosfx.tone2"))
                  || ModAudio_IsPlaying(ModAudio_FindCue("audiosfx.tone3"));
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
                SFX_EXPECT(t.first >= 0 && t.peak > 0.004f, "%s: the ring sound should play, the output is silent (peak %.5f)", trial->what, t.peak);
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
static void Sfx_JumpOnto(int t, Player *p, u16 *outKeys, bool8 *placed, struct Task *(*create)(MapEntity *, u16, u16, u8), MapEntity *me, u8 index,
                         struct Task **task)
{
    if (t == 0) {
        *placed = FALSE;
    }
    if (t < 4) {
        *outKeys |= A_BUTTON;
    } else if (!*placed && t < 60 && (p->moveState & MOVESTATE_IN_AIR) && p->qSpeedAirY > 0) {
        u16 rx, ry;
        struct Task *spawned;
        *placed = TRUE;
        ApiPlaceEntity(me, p, 30, &rx, &ry);
        me->index = index;
        me->d.uData[4] = 1;
        spawned = create(me, rx, ry, 0);
        if (task != NULL) {
            *task = spawned;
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
    /* the ring trials, counted when the fixture was told step 7. e.cue was the tone (the ring's
     * same_as) all seven times: what a handler returns in its place is not reported again; the
     * choosing handler was asked twice */
    SFX_EXPECT(at7 != NULL && Json_GetNumber(at7, "ring", -1) == 0.0 && Json_GetNumber(at7, "tone", -1) == 7.0 && Json_GetNumber(at7, "tone2", -1) == 0.0
                   && Json_GetNumber(at7, "tone3", -1) == 0.0 && Json_GetNumber(at7, "when_calls", -1) == 2.0,
               "audio_play counts after the ring trials: ring %d (0), tone %d (7), tone2 %d (0), tone3 %d (0), the choice asked %d times (2)",
               (int)Json_GetNumber(at7, "ring", -1), (int)Json_GetNumber(at7, "tone", -1), (int)Json_GetNumber(at7, "tone2", -1),
               (int)Json_GetNumber(at7, "tone3", -1), (int)Json_GetNumber(at7, "when_calls", -1));
    SFX_EXPECT(requested != NULL && requested->type == JSON_STRING && strcmp(requested->strVal, "audiosfx.tone") == 0,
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

/* The fixture's files: the mod and its test sounds. */
static const char *sSfxTonesDir = NULL;
static bool32 Sfx_InstallFiles(void)
{
    if (sSfxTonesDir == NULL || !ModLoader_InstallFixtureMod("tests/mods/audio_sfx", SFX_FIXTURE_DIR)
        || !R4_CopyTones(sSfxTonesDir, SFX_FIXTURE_DIR)) {
        return FALSE;
    }
    return TRUE;
}
static void Sfx_RemoveFiles(void) { ModLoader_RemoveFixtureMod(SFX_FIXTURE_DIR); }

static bool32 Sfx_Setup(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char path[1536];
    int found = 0;
    R4Tone t;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();
    m4aMPlayAllStop();
    ModLoader_SnapshotEnabled(&sSfxSaved);
    memcpy(sSfxKeptBusVolume, gUserSettings.audioBusVolume, sizeof(sSfxKeptBusVolume));
    memcpy(sSfxKeptBusMuted, gUserSettings.audioBusMuted, sizeof(sSfxKeptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" SFX_FIXTURE_ID ".json");
    remove(path);

    /* capture the vanilla voice clip as reference before loading the fixture mod */
    R4_CaptureGameCue(SFX_VOICE_CUE, 90);
    t = R4_Measure();
    SFX_EXPECT(t.first >= 0 && t.peak > 0.01f, "the voice clip as the game has it is silent (peak %.4f)", t.peak);
    sSfxRefCount = sR4Count;
    memcpy(sSfxRef, sR4Buf, (size_t)sR4Count * sizeof(float));

    sSfxTonesDir = tonesDir;
    if (!Sfx_InstallFiles()) {
        printf("[AUDIOSFX] FAIL: could not install the fixture mod or its test sounds (run the check through scripts/run_checks.sh, from the repository root)\n");
        return FALSE;
    }
    found = Check_ApplyOnly(SFX_FIXTURE_ID) ? 1 : 0;
    SFX_EXPECT(found == 1 && ModAudio_FindCue("audiosfx.tone") != MOD_AUDIO_NO_CUE && ModAudio_FindCue("audiosfx.tone3") != MOD_AUDIO_NO_CUE,
               "the fixture mod did not load");
    R4_Quiet();
    return sSfxOk;
}

static void Sfx_Restore(void)
{
    char path[1024];
    ModLoader_RemoveFixtureMod(SFX_FIXTURE_DIR);
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sSfxSaved);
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
    static int sStageSong = 0;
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
                sStageSong = MUS_ROUTE_99__ACT_1;
                SFX_EXPECT(Sfx_Sounding(0, sStageSong), "no stage music is playing at frame 350");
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
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, TestSpawn_SpringUp, &sMe[0], 0, &sSpring);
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
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, TestSpawn_Spinner, &sMe[1], 0, NULL);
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
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, TestSpawn_ItemBox, &sMe[2], 0 /* 1-up */, NULL);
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
                        Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, TestSpawn_ItemBox, &sMe[3], 4 /* speed shoes */, NULL);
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
                        TestSpawn_Checkpoint(&sMe[4], rx, ry, 0);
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
                SFX_EXPECT(ModAudio_Resolve(SE_RING_OLD_2) == ModAudio_FindCue("audiosfx.tone") && ModAudio_ReplacementCount() == 2,
                           "before the reload the ring cue should be replaced by its tone (%d replacements)", ModAudio_ReplacementCount());
                /* the mod goes as a user's does: its folder out, then a reload with no stage and no sound running */
                Sfx_RemoveFiles();
                Check_ApplyOnly(NULL);
                SFX_EXPECT(ModAudio_ReplacementCount() == 0 && ModAudio_Resolve(SE_RING_OLD_2) == ModAudio_FindCueByRomIndex(SE_RING_OLD_2),
                           "a replacement outlived its mod (%d left)", ModAudio_ReplacementCount());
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
                R4_CaptureGameCue(SFX_VOICE_CUE, 90);
                for (u32 n = 0; n < sR4Count && n < sSfxRefCount; n++) {
                    float d = fabsf(sR4Buf[n] - sSfxRef[n]);
                    worst = (d > worst) ? d : worst;
                }
                SFX_EXPECT(sR4Count == sSfxRefCount && worst <= 1e-4f,
                           "without the mod the voice clip is not what it was before (largest difference %.6f)", worst);
                R4_Quiet();
                if (sSfxOk) {
                    printf("[AUDIOSFX] PASS (ring cue in a stage: same_as, cancelled, chosen by the start, substituted, the cue asked for, reload without the mod; "
                           "audio_play / audio_stop / music_change / audio_loop; handlers cannot write game state; 9 stage cues on their players)\n");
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
    Str_RemoveArchive();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sSfxSaved);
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
    int count, found = 0;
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
    ModLoader_SnapshotEnabled(&sSfxSaved);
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
    for (int i = 0; i < count; i++) {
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
    STR_EXPECT(ModAudio_Resolve(MUS_1_UP) != ModAudio_FindCueByRomIndex(MUS_1_UP),
               "the 1-up jingle is not overwritten by the fixture");

    /* the Sound Test's list: the mod's cues that can sound, in number order */
    STR_EXPECT(ModAudio_ModCueCount() == (int)ARRAY_COUNT(kListed), "the Sound Test would list %d mod cues, expected %d", ModAudio_ModCueCount(),
               (int)ARRAY_COUNT(kListed));
    for (u32 i = 0; i < ARRAY_COUNT(kListed); i++) {
        const char *name = ModAudio_CueName(ModAudio_ModCueAt((int)i));
        STR_EXPECT(name != NULL && strcmp(name, kListed[i]) == 0, "Sound Test entry %u of the mods is '%s', expected '%s'", (unsigned)i,
                   (name != NULL) ? name : "(none)", kListed[i]);
    }
    STR_EXPECT(ModAudio_ModCueAt((int)ARRAY_COUNT(kListed)) == MOD_AUDIO_NO_CUE, "the Sound Test's list does not end");

    /* a game music stream through the music functions: position, tempo, seek */
    {
        ModAudioPlayerState pl;
        int stageCue = ModAudio_FindCueByRomIndex(stageSong);
        R4_Quiet();
        STR_EXPECT(ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE || ModAudio_MusicPaused(), "music is sounding after everything was stopped");
        STR_EXPECT(ModAudio_MusicPlay(stageSong, TRUE, 0.0f) && ModAudio_MusicCurrent() == stageCue && ModAudio_GetPlayer(0, &pl)
                       && fabsf(pl.tempo - 1.0f) < 1e-4f,
                   "MusicPlay of the stage's game music (current %d, expected %d, tempo %.2f)", ModAudio_MusicCurrent(), stageCue,
                   ModAudio_GetPlayer(0, &pl) ? pl.tempo : -1.0f);
        R4_Run(30, FALSE);
        STR_EXPECT(fabsf(ModAudio_MusicPosition() - 0.5f) < 0.04f, "game music stream: position %.3f s after 30 frames", ModAudio_MusicPosition());
        ModAudio_SetMusicTempo(2.0f);
        STR_EXPECT(ModAudio_GetPlayer(0, &pl) && fabsf(pl.tempo - 1.0f) < 1e-4f && ModAudio_MusicSpeed() == 2.0f,
                   "music tempo 2 on a game music stream: speed %.2f", ModAudio_MusicSpeed());
        R4_Run(30, FALSE);
        STR_EXPECT(fabsf(ModAudio_MusicPosition() - 1.5f) < 0.06f, "game music at tempo 2: position %.3f s, expected 1.5", ModAudio_MusicPosition());
        ModAudio_SetMusicTempo(1.0f);
        STR_EXPECT(ModAudio_MusicSpeed() == 1.0f, "music tempo back to 1: speed %.2f", ModAudio_MusicSpeed());
        STR_EXPECT(ModAudio_SetMusicPosition(10.0f) && fabsf(ModAudio_MusicPosition() - 10.0f) < 0.02f && Sfx_Sounding(0, stageSong),
                   "seek of a game music stream to 10 s: position %.3f", ModAudio_MusicPosition());
        R4_Capture(40);
        t = R4_Measure();
        STR_EXPECT(t.first >= 0 && t.peak > 0.004f, "the game music stream is silent after the seek (peak %.5f)", t.peak);
        ModAudio_MusicStop(0.0f);
        R4_Run(3, FALSE);
        STR_EXPECT(ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE, "MusicStop left cue %d on the music player", ModAudio_MusicCurrent());
    }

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
    ModLua_Fire("audiostream_step", "ii", 1, 0); /* the stage's song is the .ogg from here on (same_as from load; the handler stops giving it back) */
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
        case PH_ONE_UP: /* a 1-up box; the jingle is the overwritten .wav stream (880 Hz, 0.6 s) */
        case PH_ONE_UP_SEQ: { /* again, with another vanilla game cue as the jingle */
            bool32 seq = (sPhase == PH_ONE_UP_SEQ);
            bool32 jingle = seq ? Sfx_Sounding(0, MUS_STAGE_CLEAR) : ModAudio_IsPlaying(MUS_1_UP);
            if (t == 0) {
                sJingleFrames = sJingleAt = 0;
                sSawJingle = sSawBoth = sMeasured = FALSE;
                if (seq) {
                    ModLua_Fire("audiostream_step", "ii", 16, 0); /* the fixture's handler starts mus.stage_clear for the 1-up */
                }
            }
            if (t == 30) {
                sLivesBefore = gStageData.lives;
            }
            if (t >= 30 && t < 130) {
                Sfx_JumpOnto(t - 30, p, outKeys, &sPlaced, TestSpawn_ItemBox, &sMe[seq ? 1 : 0], 0 /* 1-up */, NULL);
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
            bool32 jingle = seq ? Sfx_Sounding(0, MUS_STAGE_CLEAR) : ModAudio_IsPlaying(MUS_1_UP);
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
                    STR_EXPECT(sMeasured && sJingleFrames >= 56 && sJingleFrames <= 66, "the 1 s jingle played for %d frames", sJingleFrames);
                } else {
                    STR_EXPECT(sJingleFrames > 60, "the vanilla clear jingle played for %d frames", sJingleFrames);
                    ModLua_Fire("audiostream_step", "ii", 17, 0);
                }
                STR_EXPECT(!sSawInvincible, "the invincibility song was on the music player at some point");
                STR_NEXT();
            }
            break;
        }
        case PH_SPEED: /* speed shoes with a song of each speed_up mode */
            if (t >= 90 && t < 190) {
                Sfx_JumpOnto(t - 90, p, outKeys, &sPlaced, TestSpawn_ItemBox, &sMe[2], 4 /* speed shoes */, NULL);
            }
            if (t >= 190 && t < 560) {
                p->timerSpeedup = 600; /* they stay on until the check takes them off */
            }
            if (t == 190) {
                STR_EXPECT(sPlaced && p->timerSpeedup > 0, "the speed shoes box was not opened");
            } else if (t == 260) { /* by now the song is inside its loop, whatever it was doing */
                ModAudioPlayerState pl;
                STR_EXPECT(ModAudio_MusicSpeed() == 2.0f && ModAudio_GetPlayer(0, &pl) && fabsf(pl.tempo - 2.0f) < 1e-4f,
                           "speed shoes: music speed %.2f, player tempo %.2f", ModAudio_MusicSpeed(), ModAudio_GetPlayer(0, &pl) ? pl.tempo : -1.0f);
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
                sSawJingle = sSawJingle || Sfx_Sounding(0, MUS_STAGE_CLEAR) || Sfx_Sounding(0, MUS_STAGE_CLEAR_GOLD);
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
                if (!sSawOver && Sfx_Sounding(0, MUS_GAME_OVER)) {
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
                STR_EXPECT(ModAudio_FindCue("audiostream.stage") == MOD_AUDIO_NO_CUE
                               && ModAudio_Resolve(sStageSong) == ModAudio_FindCueByRomIndex(sStageSong)
                               && (ModAudio_MusicCurrent() == MOD_AUDIO_NO_CUE
                                   || ModAudio_MusicCurrent() < MOD_AUDIO_CUE_BASE + ModAudio_RomCueCount())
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
                STR_EXPECT(Sfx_Sounding(0, sStageSong) && gMusicManagerState.song == sStageSong
                               && ModAudio_MusicCurrent() == ModAudio_FindCueByRomIndex(sStageSong),
                           "after a reload without the mod the stage is not playing its own song (music player has cue %d)", ModAudio_MusicCurrent());
                STR_EXPECT(ModAudio_OpenStreamCount() == 1 && ModAudio_VoiceCount() == 1, "the stage without the mod: %d decoders, %d sounds",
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
 * HEADLESS_TEST_R8=1 (check R8, AUDIO_PLAN.md R8'): per-character and per-pair sound.
 * scripts/run_checks.sh makes the tones (scripts/audio/gen_r8_test.py) and runs the game with
 * HEADLESS_AUDIO_TONES=build/audio_r8. The fixture tests/mods/audio_r8 is installed as a folder
 * before the first stage and as a .zip before the second (each time with no stage running, as
 * Reset Game applies a mod). In Zone 1 Act 1, with the game held, the game's own code paths are
 * run on player 1: jump (sub_80063B4), hurt (Player_8008CD0), ring loss (sub_802AE64), death
 * (Player_HitWithoutRings), victory and gold victory (Player_8005E80), the three air tricks
 * (sub_800C3AC) and the tag action on the ground and in the air (Lua tag dispatch). What sounds is read
 * from the captured mixer output:
 *  - vanilla Sonic (partner Tails): the output is the same, sample for sample, as the game's own
 *    cues started directly; Sonic's resolver answers are the game's cues for every event;
 *  - the fixture character r8.tone, whose every entry is a tone of its own pitch (tone k: 400 + 50 k
 *    Hz), with Amy: each path sounds its own tones and no other fixture tone;
 *  - with Tails (r8.tone's interactions.tails): the pair's jump tone instead of its own, and hurt
 *    silent (explicit silence in the pair); with Knuckles (interactions.knuckles): the pair's death
 *    tone; with any other partner, `anyone`'s skid tone;
 *  - r8.quiet (jump false, death voice false): jump is silent, death is only the game's death sound;
 *  - the resolver: every event of r8.tone, the anim_step entry, its `anyone` entry, the partner side
 *    (r8.tone's interactions.sonic.as_partner), a Lua state's enter / loop tones and its own and
 *    engine events while it is active.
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

extern void Player_HitWithoutRings(Player *p);
extern void sub_802AE64(Player *p, s16 rings);
extern bool32 Player_PlaySong(Player *p, u16 songId);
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

/* From rest. */
static void R8_Start(void) { R4_Quiet(); }

typedef void (*R8Path)(Player *p);
static void R8_Jump(Player *p)
{
    ModPlayerState_Enter(p, "shared.jump");
    if (p->callback != NULL) {
        p->callback(p);
    }
}
static void R8_Hurt(Player *p)
{
    ModPlayerState_Enter(p, "shared.hurt_knockback");
    if (p->callback != NULL) {
        p->callback(p);
    }
}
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
    p->charFlags.unk2C_04 = 1;
    p->timeSinceTagActionDelay = 1;
    p->keyInput = dpad;
    p->keyInput2 = 0;
    ModPlayerState_Enter(p, "shared.spin_jump_rise");
    if (p->callback != NULL) {
        p->callback(p);
    }
}
static void R8_TrickUp(Player *p) { R8_Trick(p, DPAD_UP); }
static void R8_TrickDown(Player *p) { R8_Trick(p, DPAD_DOWN); }
static void R8_TrickNeutral(Player *p) { R8_Trick(p, 0); }
static void R8_ReleaseTagAction(Player *p, bool32 inAir)
{
    Player *partner = &gPlayers[p->charFlags.partnerIndex];
    int leaderId = ModChar_GetPlayerChar(p);
    int partnerId = ModChar_GetPlayerChar(partner);
    u16 cue;
    if (inAir) {
        p->moveState |= MOVESTATE_IN_AIR;
    } else {
        p->moveState &= ~MOVESTATE_IN_AIR;
    }
    cue = ModChar_SoundCue(p, inAir ? MOD_SND_TAG_AIR : MOD_SND_TAG_GROUND, 0);
    if (cue != 0) {
        Player_PlaySong(p, cue);
    }
    partner->layer = p->layer;
    partner->moveState = (partner->moveState & ~MOVESTATE_GRAVITY_SWITCHED) | (p->moveState & MOVESTATE_GRAVITY_SWITCHED);
    if (ModChar_PairTagActionIsFn(leaderId, partnerId, inAir)) {
        ModChar_InvokePairTagActionFn(p, partner, inAir);
    } else {
        const char *moveId = ModChar_GetPairTagAction(leaderId, partnerId, inAir);
        if (moveId != NULL && moveId[0] != '\0') {
            ModPlayerState_Enter(p, moveId);
        }
    }
}
static void R8_TagGround(Player *p) { R8_ReleaseTagAction(p, FALSE); }
static void R8_TagAir(Player *p) { R8_ReleaseTagAction(p, TRUE); }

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
        ModPlayerState_Enter(p, "shared.ground"); /* leave a Lua state the path entered the engine's way */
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
        R8_EXPECT(sR8Tone[k] >= MOD_AUDIO_CUE_BASE + ModAudio_RomCueCount(), "the fixture's cue %s is not registered", name);
    }
    R8_EXPECT(tone >= 0 && quiet >= 0 && ModChar_Find("r8.bad") < 0, "the fixture characters: r8.tone %d, r8.quiet %d, r8.bad %d", tone,
              quiet, ModChar_Find("r8.bad"));
    /* the four team-ups written in r8.tone's file (interactions), each from its own side */
    R8_EXPECT(tone >= 0 && ModChar_SoundCueForPair(tone, tails, FALSE, MOD_SND_JUMP, SE_JUMP) == sR8Tone[27]
                  && ModChar_SoundCueForPair(tone, tails, FALSE, MOD_SND_HURT, 123) == 0
                  && ModChar_SoundCueForPair(tone, knuckles, FALSE, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS) == sR8Tone[28]
                  && ModChar_SoundCueForPair(sonic, tone, TRUE, MOD_SND_JUMP, SE_JUMP) == sR8Tone[34]
                  && ModChar_SoundCueForPair(tone, amy, FALSE, MOD_SND_SKID, SE_STOPPING) == sR8Tone[29],
              "r8.tone's interactions are not in force: with Tails jump %d / hurt %d, with Knuckles death %d, as Sonic's partner "
              "jump %d, with Amy (anyone) skid %d",
              ModChar_SoundCueForPair(tone, tails, FALSE, MOD_SND_JUMP, SE_JUMP), ModChar_SoundCueForPair(tone, tails, FALSE, MOD_SND_HURT, 123),
              ModChar_SoundCueForPair(tone, knuckles, FALSE, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS),
              ModChar_SoundCueForPair(sonic, tone, TRUE, MOD_SND_JUMP, SE_JUMP), ModChar_SoundCueForPair(tone, amy, FALSE, MOD_SND_SKID, SE_STOPPING));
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
    R8_EXPECT(ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP) == ModAudio_FindCueByRomIndex(SE_JUMP),
              "Sonic's jump changed with r8.tone as partner");
    R8_EXPECT(ModChar_SoundCue(&gPlayers[PLAYER_2], MOD_SND_JUMP, SE_JUMP) == sR8Tone[34],
              "the partner side of (sonic, r8.tone): r8.tone's jump is %d, expected tone 34", ModChar_SoundCue(&gPlayers[PLAYER_2], MOD_SND_JUMP, SE_JUMP));
    R8_EXPECT(ModChar_SoundCueForPair(sonic, tone, TRUE, MOD_SND_JUMP, SE_JUMP) == sR8Tone[34]
                  && ModChar_SoundCueForPair(sonic, tone, FALSE, MOD_SND_JUMP, SE_JUMP) == ModAudio_FindCueByRomIndex(SE_JUMP),
              "ModChar_SoundCueForPair does not answer the pair's sides");

    /* r8.tone with Amy: its own tones */
    R8_SetTeam(tone, amy);
    for (int ev = 0; ev < MOD_SND_ANIM_STEP; ev++) {
        int want = (ev == MOD_SND_SKID) ? sR8Tone[29] : sR8Tone[ev]; /* its `anyone` entry names skid */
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
        ModPlayerState_Enter(p, "shared.ground");
        R8_EXPECT(!ModAudio_IsPlaying(sR8Tone[31]) && ModChar_SoundCue(p, MOD_SND_JUMP, SE_JUMP) == sR8Tone[MOD_SND_JUMP],
                  "after leaving r8.state its loop still sounds or its jump still applies");
        R4_Quiet();
        memcpy(gPlayers, sR8KeptPlayers, sizeof(sR8KeptPlayers));
        gStageData = sR8KeptStage;
    }

    /* r8.tone with Tails: the pair (interactions.tails) beats the character's own */
    R8_SetTeam(tone, tails);
    {
        static const int kPairJump[] = { 27 };
        R8_ExpectTones("r8.tone with Tails", R8P_JUMP, kPairJump, 1);
        R8_ExpectSilent("r8.tone with Tails", R8P_HURT);
        R8_EXPECT(ModChar_SoundCue(p, MOD_SND_SKID, SE_STOPPING) == sR8Tone[29],
                  "r8.tone with Tails: skid, which interactions.tails leaves out, is not its `anyone` entry's");
    }
    /* r8.tone with Knuckles: interactions.knuckles */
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
    ModLoader_RestoreEnabled(&sSfxSaved);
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
        ModLoader_SnapshotEnabled(&sSfxSaved);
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
    R8_EXPECT(ModChar_Find("r8.tone") < 0 && ModChar_Find("r8.quiet") < 0 && ModLua_FindMod(R8_FIXTURE_ID) < 0
                  && ModAudio_ModCueCount() == 0 && ModChar_GetCount() == NUM_CHARACTERS,
              "after a reload without the fixture: characters %d, mod cues %d", ModChar_GetCount(),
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
    /* the sound as it is out of the box: default settings (every bus at 1) */
    Settings_InitDefaults();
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

/* ---- AUDIOOUT (plan/steps/sound-thread.md): the pull-based output stage (audio_out.c) driven
 * directly against a simulated SoundFrameQueue + ModAudio_RenderBlock (15 ms total processing
 * buffer window with immediate playback on first block, 1/3/10 late frames with 50 ms run-on +
 * 5 ms fade-out/in, 5x fast-forward + return to 1x, 1 hour at +/-0.4% and +/-1.0% drift),
 * followed by Section 2 pause/freeze hold tests (m4aSoundSetFrozen). ---- */
#define AO_RATE       48000u
#define AO_BLOCK      800u
#define AO_PULL_CHUNK 128u

typedef struct {
    AudioOut ao;
    SoundFrameQueue q;
    float *sinePcm; /* AO_RATE mono floats: 440 Hz sine (exact integer cycles in 1 s) */
    double simPos;
    double now, nextPull;
    u32 pullChunk;
    float prev[2], maxStep;
    bool32 havePrev;
    u32 maxPending;
    double rmsSumSq;
    u64 rmsCount;
} AoSim;

static void AoSim_Init(AoSim *s, float *sinePcm, u32 pullChunk)
{
    memset(s, 0, sizeof(*s));
    s->sinePcm = sinePcm;
    s->pullChunk = pullChunk;
    s->nextPull = (double)pullChunk;
    AudioOut_Init(&s->ao, AO_RATE, AO_BLOCK);
    SoundFrameQueue_Init(&s->q);
    for (u32 i = 0; i < SOUND_QUEUE_CAP; i++) {
        s->q.slots[i].cmds = (ModVoiceCmd *)calloc(1, sizeof(ModVoiceCmd));
        s->q.slots[i].cmdCap = 1;
    }
}

static void AoSim_Free(AoSim *s)
{
    for (u32 i = 0; i < SOUND_QUEUE_CAP; i++) {
        free(s->q.slots[i].cmds);
        s->q.slots[i].cmds = NULL;
        s->q.slots[i].cmdCap = 0;
    }
}

static void AoSim_ResetMetrics(AoSim *s)
{
    s->maxStep = 0.0f;
    s->rmsSumSq = 0.0;
    s->rmsCount = 0;
}

static float AoSim_Rms(const AoSim *s)
{
    if (s->rmsCount == 0) {
        return 0.0f;
    }
    return (float)sqrt(s->rmsSumSq / (double)s->rmsCount);
}

static bool32 AoSim_PushFrame(AoSim *s, float speed)
{
    SoundFrameBlock *blk = SoundFrameQueue_BeginWrite(&s->q);
    if (blk == NULL) {
        return FALSE;
    }
    ModVoiceCmd *c = &blk->cmds[0];
    memset(c, 0, sizeof(*c));
    c->pcm = s->sinePcm;
    c->stream = NULL;
    c->frames = AO_RATE;
    c->loopStart = 0;
    c->loopEnd = AO_RATE;
    c->channels = 1;
    c->loop = TRUE;
    c->endOnZeroFade = FALSE;
    c->ended = FALSE;
    c->posStart = s->simPos;
    c->step = 1.0;
    c->startSample = 0;
    c->gL = 1.0f;
    c->gR = 1.0f;
    c->stepL = 0.0f;
    c->stepR = 0.0f;
    c->fadeStart = 1.0f;
    c->fadeStep = 0.0f;

    blk->cmdCount = 1;
    blk->retiredCount = 0;
    blk->masterStart = 1.0f;
    blk->masterEnd = 1.0f;
    blk->speed = speed;
    blk->frames = AO_BLOCK;
    blk->silent = FALSE;
    SoundFrameQueue_CommitWrite(&s->q);

    s->simPos += (double)AO_BLOCK;
    if (s->simPos >= (double)AO_RATE) {
        s->simPos -= (double)AO_RATE;
    }
    u32 pend = SoundFrameQueue_PendingCount(&s->q);
    if (pend > s->maxPending) {
        s->maxPending = pend;
    }
    return TRUE;
}

static void AoSim_PullUntil(AoSim *s, double until, bool32 trackStep, bool32 trackRms)
{
    float out[1024 * 2];
    u32 chunk = s->pullChunk;
    if (chunk > 1024u) {
        chunk = 1024u;
    }
    while (s->nextPull <= until) {
        AudioOut_PullFloat(&s->ao, &s->q, out, chunk);
        if (trackStep || trackRms) {
            for (u32 i = 0; i < chunk; i++) {
                float l = out[i * 2];
                float r = out[i * 2 + 1];
                if (trackStep && s->havePrev) {
                    float dl = fabsf(l - s->prev[0]);
                    float dr = fabsf(r - s->prev[1]);
                    if (dl > s->maxStep) {
                        s->maxStep = dl;
                    }
                    if (dr > s->maxStep) {
                        s->maxStep = dr;
                    }
                }
                if (trackRms) {
                    s->rmsSumSq += (double)l * (double)l;
                    s->rmsCount++;
                }
                s->prev[0] = l;
                s->prev[1] = r;
                s->havePrev = TRUE;
            }
        } else if (chunk > 0) {
            s->prev[0] = out[(chunk - 1) * 2];
            s->prev[1] = out[(chunk - 1) * 2 + 1];
            s->havePrev = TRUE;
        }
        s->nextPull += (double)chunk;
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

    /* 1. the pull-based output stage (AudioOut_PullFloat + SoundFrameQueue + ModAudio_RenderBlock) */
    {
        float *sinePcm = (float *)malloc(AO_RATE * sizeof(float));
        const float sineStep = (float)(2.0 * M_PI * 440.0 / (double)AO_RATE * 0.5); /* max sample-to-sample step of 440 Hz @ 0.5 amp */
        const float steadyRms = 0.5f * 0.70710678f;
        for (u32 i = 0; i < AO_RATE; i++) {
            sinePcm[i] = 0.5f * (float)sin(2.0 * M_PI * 440.0 * (double)i / (double)AO_RATE);
        }

        /* 1a. Immediate playback on first block (no multi-frame priming delay) + 20 s uneven jitter */
        {
            AoSim s;
            AudioOutStats st;
            u32 seed = 12345;
            AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);
            /* First block must produce audible output on the very first pull (zero priming wait) */
            AoSim_PushFrame(&s, 1.0f);
            AoSim_PullUntil(&s, (double)AO_PULL_CHUNK, FALSE, TRUE);
            AO_EXPECT(AoSim_Rms(&s) >= steadyRms * 0.5f,
                      "immediate playback: first pull was silent (rms=%.6f, expected >= %.5f)",
                      AoSim_Rms(&s), steadyRms * 0.5f);
            AoSim_Free(&s);

            AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);
            for (int k = 0; k < 1200; k++) {
                seed = seed * 1103515245u + 12345u;
                double at = k * (double)AO_BLOCK + (double)((seed >> 16) % 601u) - 300.0;
                if (at < s.now) {
                    at = s.now;
                }
                AoSim_PullUntil(&s, at, k >= 30, k >= 30);
                AoSim_PushFrame(&s, 1.0f);
            }
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns == 0 && st.blocksDropped == 0,
                      "20 s uneven jitter: underruns=%u blocksDropped=%u", st.underruns, st.blocksDropped);
            AO_EXPECT(s.maxStep <= sineStep * 1.15f,
                      "20 s uneven jitter: maxStep=%.5f (sine max %.5f)", s.maxStep, sineStep);
            AO_EXPECT(AoSim_Rms(&s) >= steadyRms * 0.85f,
                      "20 s uneven jitter: rms=%.5f (expected ~%.5f)", AoSim_Rms(&s), steadyRms);
            AoSim_Free(&s);
        }

        /* 1b. Late frames: 1 late frame (16.7 ms), 3 late frames (50 ms), and 10 late frames (166.7 ms) */
        {
            AoSim s;
            AudioOutStats st;
            double t = 0.0;
            AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);

            /* Prime steady state (30 frames) */
            for (int k = 0; k < 30; k++) {
                t += (double)AO_BLOCK;
                AoSim_PushFrame(&s, 1.0f);
                AoSim_PullUntil(&s, t, FALSE, FALSE);
            }

            /* 1 late frame: stall for 1 extra frame (2*800 samples between pushes), then resume */
            AoSim_ResetMetrics(&s);
            t += 2.0 * (double)AO_BLOCK;
            AoSim_PullUntil(&s, t, TRUE, TRUE);
            float rms1 = AoSim_Rms(&s);
            for (int k = 0; k < 20; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, TRUE, FALSE);
            }
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns == 0, "1 late frame: unexpected underrun (%u)", st.underruns);
            AO_EXPECT(rms1 >= steadyRms * 0.7f, "1 late frame: stall rms=%.5f (expected >= %.5f)", rms1, steadyRms * 0.7f);
            AO_EXPECT(s.maxStep <= sineStep * 1.35f, "1 late frame: click maxStep=%.5f (sine %.5f)", s.maxStep, sineStep);

            /* 3 late frames (<= 50 ms run-on limit): gap-free continuous audio + smooth recovery */
            AoSim_ResetMetrics(&s);
            t += 3.0 * (double)AO_BLOCK;
            AoSim_PullUntil(&s, t, TRUE, TRUE);
            float rms3 = AoSim_Rms(&s);
            for (int k = 0; k < 30; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, TRUE, FALSE);
            }
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns == 0, "3 late frames (<= 50 ms): unexpected underrun (%u)", st.underruns);
            AO_EXPECT(rms3 >= steadyRms * 0.7f, "3 late frames: stall rms=%.5f (expected >= %.5f)", rms3, steadyRms * 0.7f);
            AO_EXPECT(s.maxStep <= sineStep * 1.35f, "3 late frames: click maxStep=%.5f (sine %.5f)", s.maxStep, sineStep);

            /* 10 late frames (166.7 ms > 50 ms run-on): smooth 5 ms fade-out to silence, then 5 ms fade-in on recovery */
            AoSim_ResetMetrics(&s);
            /* First 5 frames of stall (includes 50 ms run-on + 5 ms fade-out) */
            t += 5.0 * (double)AO_BLOCK;
            AoSim_PullUntil(&s, t, TRUE, FALSE);
            float fadeOutMaxStep = s.maxStep;
            /* Remaining 5 frames of stall must be silent */
            AoSim_ResetMetrics(&s);
            t += 5.0 * (double)AO_BLOCK;
            AoSim_PullUntil(&s, t, TRUE, TRUE);
            float silentTailRms = AoSim_Rms(&s);
            /* Resume normal frames: 5 ms fade-in + steady recovery */
            AoSim_ResetMetrics(&s);
            for (int k = 0; k < 10; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, TRUE, FALSE);
            }
            float fadeInMaxStep = s.maxStep;
            AoSim_ResetMetrics(&s);
            for (int k = 0; k < 20; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, TRUE, TRUE);
            }
            float recoveredRms = AoSim_Rms(&s);
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns >= 1u && st.framesFadedOut > 0u,
                      "10 late frames: expected fade-out past 50 ms (underruns=%u fadedOut=%llu)",
                      st.underruns, (unsigned long long)st.framesFadedOut);
            AO_EXPECT(silentTailRms < 1e-4f, "10 late frames: tail not silent (rms=%.6f)", silentTailRms);
            AO_EXPECT(fadeOutMaxStep <= sineStep * 1.40f,
                      "10 late frames: fade-out click maxStep=%.5f (sine %.5f)", fadeOutMaxStep, sineStep);
            AO_EXPECT(fadeInMaxStep <= sineStep * 1.40f,
                      "10 late frames: fade-in click maxStep=%.5f (sine %.5f)", fadeInMaxStep, sineStep);
            AO_EXPECT(recoveredRms >= steadyRms * 0.7f,
                      "10 late frames: did not recover level (rms=%.5f, expected >= %.5f)", recoveredRms, steadyRms * 0.7f);
            AoSim_Free(&s);
        }

        /* 1c. 5x fast-forward for 5 s + return to 1x for 10 s */
        {
            AoSim s;
            AudioOutStats st;
            double t = 0.0;
            const float stepFast = sineStep * SPEEDUP_SCALE;
            AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);

            for (int k = 0; k < 30; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, FALSE, FALSE);
            }
            AoSim_ResetMetrics(&s);
            for (int k = 0; k < 300 * (int)SPEEDUP_SCALE; k++) {
                AoSim_PushFrame(&s, SPEEDUP_SCALE);
                t += (double)AO_BLOCK / (double)SPEEDUP_SCALE;
                AoSim_PullUntil(&s, t, TRUE, TRUE);
            }
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns == 0 && st.blocksDropped == 0,
                      "5x fast-forward: underruns=%u blocksDropped=%u", st.underruns, st.blocksDropped);
            AO_EXPECT(s.maxStep <= stepFast * 1.25f && s.maxStep >= stepFast * 0.5f,
                      "5x fast-forward: maxStep=%.5f (expected ~%.5f)", s.maxStep, stepFast);

            /* Return to 1x for 10 s */
            AoSim_ResetMetrics(&s);
            for (int k = 0; k < 600; k++) {
                AoSim_PushFrame(&s, 1.0f);
                t += (double)AO_BLOCK;
                AoSim_PullUntil(&s, t, k >= 30, k >= 30);
            }
            AudioOut_GetStats(&s.ao, &st);
            AO_EXPECT(st.underruns == 0 && st.blocksDropped == 0,
                      "return from 5x to 1x: underruns=%u blocksDropped=%u", st.underruns, st.blocksDropped);
            AO_EXPECT(s.maxStep <= sineStep * 1.25f,
                      "return from 5x to 1x: maxStep=%.5f (sine %.5f)", s.maxStep, sineStep);
            AO_EXPECT(AoSim_Rms(&s) >= steadyRms * 0.8f,
                      "return from 5x to 1x: rms=%.5f (expected ~%.5f)", AoSim_Rms(&s), steadyRms);
            AoSim_Free(&s);
        }

        /* 1d. 1 hour simulated at +/-0.4% drift: 0 underruns, 0 drops, 0 run-ons */
        {
            const double drifts[2] = { 1.004, 0.996 };
            const char *labels[2] = { "+0.4%", "-0.4%" };
            for (int d = 0; d < 2; d++) {
                AoSim s;
                AudioOutStats st;
                double t = 0.0;
                double period = (double)AO_BLOCK / drifts[d];
                AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);
                /* Prime 30 frames at 1x */
                for (int k = 0; k < 30; k++) {
                    AoSim_PushFrame(&s, 1.0f);
                    t += (double)AO_BLOCK;
                    AoSim_PullUntil(&s, t, FALSE, FALSE);
                }
                /* 1 hour = 216,000 game frames */
                for (int k = 0; k < 216000; k++) {
                    AoSim_PushFrame(&s, 1.0f);
                    t += period;
                    AoSim_PullUntil(&s, t, FALSE, FALSE);
                }
                AudioOut_GetStats(&s.ao, &st);
                AO_EXPECT(st.underruns == 0 && st.blocksDropped == 0 && st.runOns == 0,
                          "1 hr at %s drift: underruns=%u blocksDropped=%u runOns=%u",
                          labels[d], st.underruns, st.blocksDropped, st.runOns);
                AoSim_Free(&s);
            }
        }

        /* 1e. 1 hour simulated at +/-1.0% drift: bounded queue, safe recovery */
        {
            const double drifts[2] = { 1.010, 0.990 };
            const char *labels[2] = { "+1.0%", "-1.0%" };
            for (int d = 0; d < 2; d++) {
                AoSim s;
                AudioOutStats stBefore, stAfter;
                double t = 0.0;
                double period = (double)AO_BLOCK / drifts[d];
                AoSim_Init(&s, sinePcm, AO_PULL_CHUNK);
                for (int k = 0; k < 30; k++) {
                    AoSim_PushFrame(&s, 1.0f);
                    t += (double)AO_BLOCK;
                    AoSim_PullUntil(&s, t, FALSE, FALSE);
                }
                /* 1 hour = 216,000 game frames */
                for (int k = 0; k < 216000; k++) {
                    AoSim_PushFrame(&s, 1.0f);
                    t += period;
                    AoSim_PullUntil(&s, t, FALSE, FALSE);
                }
                AudioOut_GetStats(&s.ao, &stBefore);
                AO_EXPECT(s.maxPending < SOUND_QUEUE_CAP,
                          "1 hr at %s drift: queue unbounded (maxPending=%u >= %u)",
                          labels[d], s.maxPending, SOUND_QUEUE_CAP);
                if (d == 0) {
                    AO_EXPECT(stBefore.blocksDropped > 0 && stBefore.underruns == 0,
                              "1 hr at +1.0%% drift: expected bounded drops & 0 underruns (drops=%u underruns=%u)",
                              stBefore.blocksDropped, stBefore.underruns);
                }
                /* Safe recovery: 5 s back at 0% drift */
                AoSim_ResetMetrics(&s);
                for (int k = 0; k < 300; k++) {
                    AoSim_PushFrame(&s, 1.0f);
                    t += (double)AO_BLOCK;
                    AoSim_PullUntil(&s, t, k >= 60, k >= 60);
                }
                AudioOut_GetStats(&s.ao, &stAfter);
                AO_EXPECT(AoSim_Rms(&s) >= steadyRms * 0.7f,
                          "1 hr at %s drift recovery: rms=%.5f (expected >= %.5f)",
                          labels[d], AoSim_Rms(&s), steadyRms * 0.7f);
                AO_EXPECT(stAfter.underruns == stBefore.underruns,
                          "1 hr at %s drift recovery: new underruns during recovery (%u -> %u)",
                          labels[d], stBefore.underruns, stAfter.underruns);
                AoSim_Free(&s);
            }
        }

        free(sinePcm);
    }

    /* 2. the hold (pause, overlay menu): through the mixer */
    {
        static float held[R4_RATE * 2 * 2];
        const u32 F = R4_RATE / 60; /* sample frames a game frame */
        u32 heldCount;
        float alone, during, before, after;
        float posAtHold, posHeld, posAfter;
        int tone, note;

        /* 2a. fade, not cut: a steady 440 Hz tone so a cut cannot hide in changing levels */
        {
            static float pre[R4_RATE * 2];
            u32 preCount;
            float level, steady = 0.0f, worst = 0.0f;
            const u32 nFrames = R4_RATE + R4_RATE / 2;
            size_t wavSize = 44 + nFrames * 2;
            u8 *wav = malloc(wavSize);
            ModAudioCueDef def;
            char err[256] = "";
            memcpy(wav, "RIFF", 4);
            *(u32 *)(wav + 4) = (u32)(wavSize - 8);
            memcpy(wav + 8, "WAVEfmt ", 8);
            *(u32 *)(wav + 16) = 16;
            *(u16 *)(wav + 20) = 1;
            *(u16 *)(wav + 22) = 1;
            *(u32 *)(wav + 24) = R4_RATE;
            *(u32 *)(wav + 28) = R4_RATE * 2;
            *(u16 *)(wav + 32) = 2;
            *(u16 *)(wav + 34) = 16;
            memcpy(wav + 36, "data", 4);
            *(u32 *)(wav + 40) = nFrames * 2;
            for (u32 i = 0; i < nFrames; i++) {
                *(s16 *)(wav + 44 + i * 2) = (s16)(8000.0 * sin(2.0 * M_PI * 440.0 * i / R4_RATE));
            }
            ModAudio_DefaultCueDef(&def);
            AO_EXPECT(ModAudio_RegisterData(-1, "the AUDIOOUT check", "audioout.note", wav, wavSize, "note.wav", &def, err, sizeof(err)) == 1,
                      "the held tone did not register: %s", err);
            note = ModAudio_FindCue("audioout.note");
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
            AO_EXPECT(ModAudio_RegisterData(-1, "the AUDIOOUT check", "audioout.tone", wav, size, "tone.wav", &def, err, sizeof(err)) == 1,
                      "the generated tone did not register: %s", err);
            tone = ModAudio_FindCue("audioout.tone");
        }
        R4_Quiet();
        m4aSongNumStart(MUS_CYBER_TRACK__ACT_1);
        if (tone != MOD_AUDIO_NO_CUE) {
            ModAudio_Play(tone, NULL);
        }
        R4_Run(90, FALSE);
        R4_Capture(30);
        before = R4_Rms(0, (int)(sR4Count / 2), 0);
        posAtHold = ModAudio_MusicPosition();

        /* held for 60 frames; the menu cue starts 20 frames in; then 30 frames after the hold ends */
        heldCount = 0;
        Platform_SetAudioCapture(held, ARRAY_COUNT(held), &heldCount);
        m4aSoundSetFrozen(TRUE);
        R4_Run(20, FALSE);
        {
            float posMid = ModAudio_MusicPosition();
            m4aSongNumStart(SE_SELECT);
            R4_Run(40, FALSE);
            posHeld = ModAudio_MusicPosition();
            AO_EXPECT(fabsf(posHeld - posAtHold) <= 0.025f && fabsf(posHeld - posMid) < 1e-4f,
                      "the music player moved while held (pos %.4f -> %.4f -> %.4f)", posAtHold, posMid, posHeld);
        }
        m4aSoundSetFrozen(FALSE);
        R4_Run(30, FALSE);
        posAfter = ModAudio_MusicPosition();
        Platform_SetAudioCapture(NULL, 0, NULL);

        AO_EXPECT(heldCount == 90u * F * 2, "the hold: %u samples for 90 frames (frames lost)", heldCount);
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
        AO_EXPECT(posAfter > posHeld + 0.3f, "the music did not go on after the hold (pos %.4f -> %.4f)", posHeld, posAfter);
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

static u8 *At_MakeWav16(u32 sampleRate, u32 frames, double freq, size_t *outSize)
{
    size_t size = 44u + (size_t)frames * 2u;
    u8 *wav = (u8 *)malloc(size);
    if (wav == NULL) {
        return NULL;
    }
    memcpy(wav, "RIFF", 4);
    *(u32 *)(wav + 4) = (u32)(size - 8u);
    memcpy(wav + 8, "WAVEfmt ", 8);
    *(u32 *)(wav + 16) = 16u;
    *(u16 *)(wav + 20) = 1u;
    *(u16 *)(wav + 22) = 1u;
    *(u32 *)(wav + 24) = sampleRate;
    *(u32 *)(wav + 28) = sampleRate * 2u;
    *(u16 *)(wav + 32) = 2u;
    *(u16 *)(wav + 34) = 16u;
    memcpy(wav + 36, "data", 4);
    *(u32 *)(wav + 40) = frames * 2u;
    for (u32 i = 0; i < frames; i++) {
        *(s16 *)(wav + 44 + (size_t)i * 2u) = (s16)(9000.0 * sin(2.0 * M_PI * freq * (double)i / (double)sampleRate));
    }
    *outSize = size;
    return wav;
}

static bool32 At_RegisterSyntheticCues(int *outSfx, int *outStreamMain, char *err, size_t errCap)
{
    ModAudioCueDef def;
    size_t wavSize = 0;
    u8 *wav = NULL;

    ModAudio_DefaultCueDef(&def);
    def.bus = MOD_AUDIO_BUS_SFX;
    wav = At_MakeWav16(48000u, 24000u, 520.0, &wavSize);
    if (wav == NULL || ModAudio_RegisterData(-1, "the AUDIOTHREAD check", "at.sfx", wav, wavSize, "at_sfx.wav", &def, err, errCap) != 1) {
        return FALSE;
    }

    ModAudio_DefaultCueDef(&def);
    def.bus = MOD_AUDIO_BUS_MUSIC;
    def.stream = TRUE;
    def.loop = TRUE;
    wav = At_MakeWav16(48000u, 48000u, 660.0, &wavSize);
    if (wav == NULL
        || ModAudio_RegisterData(-1, "the AUDIOTHREAD check", "at.stream_fast", wav, wavSize, "at_stream_fast.wav", &def, err, errCap) != 1) {
        return FALSE;
    }

    ModAudio_DefaultCueDef(&def);
    def.bus = MOD_AUDIO_BUS_MUSIC;
    def.stream = TRUE;
    def.loop = TRUE;
    def.speedUp = MOD_AUDIO_SPEED_CUE;
    def.speedCue = "at.stream_fast";
    wav = At_MakeWav16(48000u, 48000u, 330.0, &wavSize);
    if (wav == NULL
        || ModAudio_RegisterData(-1, "the AUDIOTHREAD check", "at.stream_main", wav, wavSize, "at_stream_main.wav", &def, err, errCap) != 1) {
        return FALSE;
    }

    *outSfx = ModAudio_FindCue("at.sfx");
    *outStreamMain = ModAudio_FindCue("at.stream_main");
    return (*outSfx != MOD_AUDIO_NO_CUE && *outStreamMain != MOD_AUDIO_NO_CUE) ? TRUE : FALSE;
}

/* ---- AUDIOTHREAD (plan/steps/sound-thread.md): real two-thread test under SDL_AUDIODRIVER=dummy.
 * Opens a real SDL callback audio device so SDL spawns its audio callback thread, then runs 60 s
 * real-time exercising vanilla .ogg/.wav sample & stream cues, synthetic looping/speed-up .wav
 * streams, seeks, pause/freeze holds, 5x fast-forward, Sound Test meter & stats reads, and locked
 * ModAudio_Reset() reloads, asserting zero races/errors and clean shutdown. ---- */
static bool32 RunHeadlessAudioThread(void)
{
    bool32 ok = TRUE;
    UserSettings kept = gUserSettings;
    bool prevSpeedUp = speedUp;
    int durationSecs = 60;
    const char *durEnv = getenv("HEADLESS_AUDIOTHREAD_SECS");
    if (durEnv != NULL && durEnv[0] != '\0') {
        int v = atoi(durEnv);
        if (v >= 1 && v <= 300) {
            durationSecs = v;
        }
    }
#define AT_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[AUDIOTHREAD] FAIL: ");                                                                                                \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

    Settings_InitDefaults();
    setenv("SDL_AUDIODRIVER", "dummy", 0);

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        AT_EXPECT(FALSE, "SDL_InitSubSystem(SDL_INIT_AUDIO) failed: %s", SDL_GetError());
        gUserSettings = kept;
        printf("[AUDIOTHREAD] FAIL\n");
#undef AT_EXPECT
        return FALSE;
    }

    SDL_AudioSpec want, have;
    SDL_memset(&want, 0, sizeof(want));
    want.freq = 48000;
    want.format = AUDIO_F32;
    want.channels = 2;
    want.samples = 128;
    want.callback = Platform_AudioCallback;
    want.userdata = NULL;
    AudioOut_Init(AudioOut_GetGlobal(), 48000u, 800u);

    sAudioDevice = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (sAudioDevice == 0) {
        printf("[AUDIOTHREAD] FAIL: SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        gUserSettings = kept;
        return FALSE;
    }

    SDL_PauseAudioDevice(sAudioDevice, 0);

    {
        char err[256] = "";
        int sfxCue = MOD_AUDIO_NO_CUE;
        int streamMainCue = MOD_AUDIO_NO_CUE;
        int totalFrames = durationSecs * 60;
        int resetFrame1 = totalFrames / 3;
        int resetFrame2 = (totalFrames * 2) / 3;
        u64 freq = SDL_GetPerformanceFrequency();
        u64 startTick = SDL_GetPerformanceCounter();
        u32 meterReads = 0;

        if (!At_RegisterSyntheticCues(&sfxCue, &streamMainCue, err, sizeof(err))) {
            printf("[AUDIOTHREAD] FAIL: initial synthetic cue registration failed: %s\n", err);
            ok = FALSE;
        }

        m4aMPlayAllStop();
        m4aSongNumStart(MUS_CYBER_TRACK__ACT_1);

        for (int f = 0; f < totalFrames && ok; f++) {
            int phase = f % 360; /* 6-second repeating exercise cycle */

            /* Periodic locked ModAudio_Reset() reloads while sound thread is actively running */
            if (f == resetFrame1 || f == resetFrame2) {
                m4aSoundSetFrozen(FALSE);
                speedUp = false;
                ModAudio_Reset();
                if (!At_RegisterSyntheticCues(&sfxCue, &streamMainCue, err, sizeof(err))) {
                    printf("[AUDIOTHREAD] FAIL: post-reset synthetic cue registration failed at frame %d: %s\n", f, err);
                    ok = FALSE;
                    break;
                }
                m4aSongNumStart((f == resetFrame1) ? MUS_ROUTE_99__ACT_1 : MUS_SUNSET_HILL__ACT_1);
            } else if (phase == 0) {
                /* Vanilla .ogg music stream */
                m4aSoundSetFrozen(FALSE);
                speedUp = false;
                m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x100);
                m4aSongNumStart(((f / 360) % 2 == 0) ? MUS_CYBER_TRACK__ACT_1 : MUS_ROUTE_99__ACT_1);
            } else if (phase == 45) {
                /* Vanilla .wav SFX + synthetic .wav sample */
                m4aSongNumStart(SE_RING_OLD);
                if (sfxCue != MOD_AUDIO_NO_CUE) {
                    ModAudio_Play(sfxCue, NULL);
                }
            } else if (phase == 90) {
                /* Seek inside .ogg stream */
                ModAudio_SetMusicPosition(1.5f);
                m4aSongNumStart(SE_JUMP);
            } else if (phase == 135) {
                /* Pause/freeze hold + menu SFX while frozen */
                m4aSoundSetFrozen(TRUE);
                m4aSongNumStart(SE_SELECT);
            } else if (phase == 165) {
                m4aSoundSetFrozen(FALSE);
            } else if (phase == 180) {
                /* Switch to synthetic looping .wav stream cue */
                if (streamMainCue != MOD_AUDIO_NO_CUE) {
                    ModAudio_Play(streamMainCue, NULL);
                }
            } else if (phase == 220) {
                /* Speed-up cue switch (tempo > 1x) + seek */
                m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x140);
                ModAudio_SetMusicPosition(0.25f);
            } else if (phase == 260) {
                /* 5x fast-forward */
                speedUp = true;
            } else if (phase == 310) {
                /* Return to 1x + normal tempo */
                speedUp = false;
                m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x100);
            }

            m4aSoundMain();
            m4aSoundVSync();

            /* Exercise concurrent atomic reads from game thread while sound thread writes */
            (void)ModAudio_SoundTestMeter();
            meterReads++;
            if ((f % 30) == 0) {
                AudioOutStats snap;
                AudioOut_GetStats(AudioOut_GetGlobal(), &snap);
                (void)snap.framesOut;
            }

            /* Real-time 60 Hz pacing */
            double targetSec = (double)(f + 1) / 60.0;
            for (;;) {
                double elapsedSec = (double)(SDL_GetPerformanceCounter() - startTick) / (double)freq;
                if (elapsedSec >= targetSec) {
                    break;
                }
                double remMs = (targetSec - elapsedSec) * 1000.0;
                if (remMs >= 2.0) {
                    SDL_Delay(1);
                } else {
                    usleep(200);
                }
            }
        }

        AudioOutStats st;
        AudioOut_GetStats(AudioOut_GetGlobal(), &st);
        speedUp = prevSpeedUp;
        m4aSoundSetFrozen(FALSE);
        m4aMPlayAllStop();

        /* Clean shutdown: close SDL audio device BEFORE tearing down cues/mod loader */
        SDL_CloseAudioDevice(sAudioDevice);
        sAudioDevice = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);

        ModAudio_Reset();

        if (st.framesIn == 0) {
            printf("[AUDIOTHREAD] FAIL: framesIn == 0\n");
            ok = FALSE;
        }
        if (st.framesOut < (u64)durationSecs * 48000u / 2u) {
            printf("[AUDIOTHREAD] FAIL: audio callback thread pulled too few frames (%llu for %d s)\n",
                   (unsigned long long)st.framesOut, durationSecs);
            ok = FALSE;
        }
        if (ok) {
            printf("[AUDIOTHREAD] PASS (%ds framesIn=%llu framesOut=%llu runOns=%u underruns=%u drops=%u meterReads=%u)\n",
                   durationSecs, (unsigned long long)st.framesIn, (unsigned long long)st.framesOut, st.runOns, st.underruns,
                   st.blocksDropped, meterReads);
        } else {
            printf("[AUDIOTHREAD] FAIL\n");
        }
    }

    gUserSettings = kept;
    return ok;
}

static bool32 SoundFiles_WriteText(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    size_t len = strlen(text);
    bool32 ok;
    if (fp == NULL) {
        return FALSE;
    }
    ok = (fwrite(text, 1, len, fp) == len);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 RunHeadlessSoundFiles(void)
{
    const char *tonesDir = getenv("HEADLESS_AUDIO_TONES");
    char vanillaDir[1024], modsDir[1024], modDir[1280], path[1536], src[1536], storagePath[1024];
    static ModEnabledSnapshot saved;
    f32 keptBusVolume[5];
    bool8 keptBusMuted[5];
    ModAudioCueInfo info;
    struct timespec ts0, ts1;
    double elapsed;
    R4Tone t;
    bool32 ok = TRUE;
    int vanillaCount;
    static const char *const kVanillaFiles[] = {
        ".audio_manifest",
        "cues/se/select.lua",
        "cues/se/select.wav",
        "cues/mus/route_99/act_1.lua",
        "cues/mus/route_99/act_1.ogg",
        "cues/voice/sonic/whoa.lua",
        "cues/voice/sonic/whoa.wav",
        "cues/unnamed/cue_612.lua",
        "cues/unnamed/cue_612.wav",
    };
#define FILES_EXPECT(cond, ...)                                                                                                            \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[SOUNDFILES] FAIL: ");                                                                                                 \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)
    ModLoader_SnapshotEnabled(&saved);
    memcpy(keptBusVolume, gUserSettings.audioBusVolume, sizeof(keptBusVolume));
    memcpy(keptBusMuted, gUserSettings.audioBusMuted, sizeof(keptBusMuted));
    for (int bus = 0; bus <= MOD_AUDIO_BUS_COUNT; bus++) {
        ModAudio_SetBusVolume(bus, 1.0f);
        ModAudio_SetBusMuted(bus, FALSE);
    }

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    for (u32 i = 0; i < ARRAY_COUNT(kVanillaFiles); i++) {
        snprintf(path, sizeof(path), "%s/%s", vanillaDir, kVanillaFiles[i]);
        FILES_EXPECT(Platform_FileExists(path), "missing extracted vanilla file: %s", path);
    }
    FILES_EXPECT(!CExtractor_NeedsAudioExtract(), "vanilla/.audio_manifest is outdated right after startup");

    /* Subsequent EnsureVanilla(FALSE) must skip extraction quickly (< 0.25 s). */
    clock_gettime(CLOCK_MONOTONIC, &ts0);
    FILES_EXPECT(CExtractor_EnsureVanilla(FALSE), "CExtractor_EnsureVanilla(FALSE) failed");
    clock_gettime(CLOCK_MONOTONIC, &ts1);
    elapsed = (double)(ts1.tv_sec - ts0.tv_sec) + (double)(ts1.tv_nsec - ts0.tv_nsec) * 1e-9;
    FILES_EXPECT(elapsed < 0.25, "CExtractor_EnsureVanilla(FALSE) took %.3f s (expected < 0.25 s)", elapsed);

    /* --reextract path: removing a vanilla .wav and calling EnsureVanilla(TRUE) restores it. */
    snprintf(path, sizeof(path), "%s/cues/se/select.wav", vanillaDir);
    Platform_RemoveFile(path);
    FILES_EXPECT(!Platform_FileExists(path), "could not remove %s before --reextract test", path);
    FILES_EXPECT(CExtractor_EnsureVanilla(TRUE) && Platform_FileExists(path), "--reextract failed to restore %s", path);

    vanillaCount = ModAudio_RomCueCount();
    FILES_EXPECT(vanillaCount >= 309 && ModAudio_CueCount() == vanillaCount, "%d vanilla cues, %d total (expected >= 309)", vanillaCount,
                 ModAudio_CueCount());
    {
        int sel = ModAudio_FindCueByRomIndex(SE_SELECT);
        int mus = ModAudio_FindCueByRomIndex(MUS_ROUTE_99__ACT_1);
        FILES_EXPECT(sel != MOD_AUDIO_NO_CUE && ModAudio_GetCueInfo(sel, &info) && info.ownerMod == -1 && info.kind == MOD_AUDIO_KIND_SAMPLE
                         && info.bus == MOD_AUDIO_BUS_SFX && info.file != NULL && strstr(info.file, ".wav") != NULL && !info.loops,
                     "se.select is not a vanilla sample cue");
        FILES_EXPECT(mus != MOD_AUDIO_NO_CUE && ModAudio_GetCueInfo(mus, &info) && info.ownerMod == -1 && info.kind == MOD_AUDIO_KIND_STREAM
                         && info.bus == MOD_AUDIO_BUS_MUSIC && info.file != NULL && strstr(info.file, ".ogg") != NULL && info.loops,
                     "mus.route_99.act_1 is not a vanilla looping stream cue");
    }

    /* Install a temporary fixture mod proving overwrite, replace (.wav & .ogg), and disable of vanilla cues. */
    if (tonesDir == NULL || tonesDir[0] == '\0') {
        printf("[SOUNDFILES] FAIL: HEADLESS_AUDIO_TONES must be set (run via scripts/run_checks.sh)\n");
        return FALSE;
    }
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(modDir, sizeof(modDir), "%s/zz_soundfiles", modsDir);
    Platform_EnsureDir(modDir);
    snprintf(path, sizeof(path), "%s/mod.json", modDir);
    FILES_EXPECT(SoundFiles_WriteText(path, "{\"id\":\"soundfiles.check\",\"name\":\"SoundFiles Check\",\"version\":\"1.0\"}\n"),
                 "cannot write %s", path);
    snprintf(src, sizeof(src), "%s/tone_32k.wav", tonesDir);
    snprintf(path, sizeof(path), "%s/tone_32k.wav", modDir);
    FILES_EXPECT(Platform_CopyFile(src, path), "cannot copy %s to %s", src, path);
    snprintf(src, sizeof(src), "%s/tone.ogg", tonesDir);
    snprintf(path, sizeof(path), "%s/tone.ogg", modDir);
    FILES_EXPECT(Platform_CopyFile(src, path), "cannot copy %s to %s", src, path);
    snprintf(path, sizeof(path), "%s/main.lua", modDir);
    FILES_EXPECT(SoundFiles_WriteText(
                     path,
                     "local ok = true\n"
                     "local added, _ = pcall(sa3.audio.add, 'se.select', { file = 'tone_32k.wav' })\n"
                     "if added then ok = false end\n"
                     "sa3.audio.overwrite('se.select', { volume = 0.5 })\n"
                     "local si = sa3.audio.info('se.select')\n"
                     "if not (si and si.changed.volume == 'soundfiles.check' and sa3.audio.get('se.select').volume == 0.5"
                     " and si.sound.file and si.sound.file:find('.wav', 1, true)) then ok = false end\n"
                     "sa3.audio.replace('se.jump', { file = 'tone_32k.wav' })\n"
                     "sa3.audio.replace('voice.sonic.whoa', { file = 'tone.ogg' })\n"
                     "sa3.audio.disable('se.ring_old')\n"
                     "sa3.audio.disable('mus.route_99.act_1')\n"
                     "sa3.storage.set('ok', ok)\n"
                     "sa3.storage.save()\n"),
                 "cannot write %s", path);
    Platform_BuildPrefFilePath(storagePath, sizeof(storagePath), "mod_data/soundfiles.check.json");
    remove(storagePath);

    FILES_EXPECT(Check_ApplyOnly("soundfiles.check"), "soundfiles.check mod did not apply");
    {
        JsonValue *root = Json_ParseFile(storagePath);
        const JsonValue *v = (root != NULL) ? Json_Get(root, "ok") : NULL;
        FILES_EXPECT(v != NULL && v->type == JSON_BOOL && v->boolVal, "fixture Lua assertions failed");
        Json_Free(root);
    }
    FILES_EXPECT(ModAudio_GetCueInfo(ModAudio_Resolve(SE_SELECT), &info) && fabsf(info.volume - 0.5f) < 1e-4f,
                 "overwrite on vanilla se.select did not set volume 0.5");

    /* Overwritten vanilla cue still plays vanilla audio; replaced .wav & .ogg cues play mod audio via exact same path. */
    R4_CaptureGameCue(SE_SELECT, 40);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && t.peak > 0.005f, "overwritten vanilla se.select is silent (peak %.5f)", t.peak);

    R4_CaptureGameCue(SE_JUMP, 40);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && R4_Near(t.hz, 660.0f, 0.01f) && fabsf(t.seconds - 0.25f) <= 0.02f,
                 "mod .wav replacing vanilla se.jump: %.1f Hz for %.3f s, expected 660 Hz for 0.25 s", t.hz, t.seconds);

    R4_CaptureGameCue(VOICE__SONIC__WHOA, 45);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && R4_Near(t.hz, 1000.0f, 0.015f), "mod .ogg replacing vanilla voice.sonic.whoa: %.1f Hz, expected 1000 Hz", t.hz);

    /* Disabled vanilla cues stay silent and the game runs cleanly with them disabled. */
    FILES_EXPECT(ModAudio_IsDisabled(ModAudio_FindCue("se.ring_old")) && !ModAudio_CuePlayable(ModAudio_FindCue("se.ring_old"))
                     && ModAudio_IsDisabled(ModAudio_FindCue("mus.route_99.act_1")),
                 "disabled vanilla cues still marked playable");
    R4_CaptureGameCue(SE_RING_OLD, 20);
    t = R4_Measure();
    FILES_EXPECT(t.first < 0, "disabled vanilla se.ring_old produced sound (peak %.5f)", t.peak);
    R4_Quiet();
    m4aSongNumStart(MUS_ROUTE_99__ACT_1);
    R4_Capture(10);
    t = R4_Measure();
    FILES_EXPECT(t.first < 0, "disabled vanilla mus.route_99.act_1 produced sound (peak %.5f)", t.peak);

    /* Remove fixture mod and restore cleanly. */
    ModLoader_RemoveFixtureMod("zz_soundfiles");
    Check_ApplyOnly(NULL);
    FILES_EXPECT(ModAudio_CueCount() == vanillaCount && ModAudio_ReplacementCount() == 0
                     && !ModAudio_IsDisabled(ModAudio_FindCue("se.ring_old")) && ModAudio_CuePlayable(ModAudio_FindCue("se.ring_old")),
                 "vanilla cues not cleanly restored (%d cues, %d replacements)", ModAudio_CueCount(), ModAudio_ReplacementCount());
    R4_CaptureGameCue(SE_RING_OLD_2, 45);
    t = R4_Measure();
    FILES_EXPECT(t.first >= 0 && t.peak > 0.01f, "restored vanilla ring cue is silent (peak %.5f)", t.peak);
    R4_Quiet();

    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&saved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    remove(storagePath);
    memcpy(gUserSettings.audioBusVolume, keptBusVolume, sizeof(keptBusVolume));
    memcpy(gUserSettings.audioBusMuted, keptBusMuted, sizeof(keptBusMuted));
#undef FILES_EXPECT
    if (ok) {
        printf("[SOUNDFILES] PASS (%d vanilla cues in cues/*.lua+.ogg/.wav; --reextract, fast skip %.3f s, overwrite, replace, disable, clean restore)\n",
               vanillaCount, elapsed);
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
                /* ActiveName reports the Lua move id entered */
                if (name != NULL && strncmp(name, "knuckles.glide", 14) == 0) {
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
                CHARS3C_CHECK(name != NULL && strcmp(name, "knuckles.glide_update") == 0 && p->qSpeedAirX != 0,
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
                if (name != NULL && strncmp(name, "tails.fly", 9) == 0) {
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
                CHARS3C_CHECK(name != NULL && strcmp(name, "tails.fly_update") == 0, "the flight ended at once (state '%s')",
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
        case 8: /* the hover state runs in place; its attack box must kill a buzzer next to the player */
        {
            u16 rx, ry;
            if (sTimer == 1) {
                /* an enemy in front of the player: inside the hover state's attack box (which reaches
                 * 44px ahead) but clear of the player's body, which the enemy's own attack box would hurt */
                s32 ex = I(p->qWorldX) + ((p->moveState & MOVESTATE_FACING_LEFT) ? -32 : 32);
                s32 ey = I(p->qWorldY);
                memset(&sMe, 0, sizeof(sMe));
                rx = (u16)(ex / CAM_REGION_WIDTH);
                ry = (u16)(ey / CAM_REGION_WIDTH);
                sMe.x = (u8)((ex % CAM_REGION_WIDTH) / TILE_WIDTH);
                sMe.y = (u8)((ey % CAM_REGION_WIDTH) / TILE_WIDTH);
                TestSpawn_Buzzer(&sMe, rx, ry, 0);
            }
            if (sTimer == 3) {
                sSawHoverTicks = Char3CReadStorage("hover_ticks", 0) >= 1.0;
                sSawAttackbox = Char3CStorageBool("attack_box_ok");
                sSawMoveCollide = Char3CStorageBool("move_collide_ok");
                sSawStatesApi = Char3CStorageBool("states_api_ok");
            }
            if (sTimer >= 3) {
                sSawEnemies = Char3CReadStorage("enemies_defeated", 0) >= 1.0;
            }
            if ((sSawEnemies && sTimer > 20) || sTimer >= 240) {
                CHARS3C_CHECK(sSawHoverTicks, "the hover state's on_update never ran (hover_ticks)");
                CHARS3C_CHECK(sSawAttackbox, "the hover state's attack box (player:box(\"attack\")) was never >= 40x24");
                CHARS3C_CHECK(sSawMoveCollide, "player:move_and_collide never ran");
                CHARS3C_CHECK(sSawStatesApi, "sa3.moves()/moves.moves()/list()/get() failed in the fixture");
                CHARS3C_CHECK(sSawEnemies, "the attack box never defeated the enemy (enemies_defeated)");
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
                CHARS3C_CHECK(!ModPlayerState_IsActive(p, "char3c.hover_attack"), "set_state left the player in the hover state");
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
                    ModPlayerState_Enter(p, "shared.ground");
                    sPhase = 10;
                    sTimer = 0;
                } else if (sTimer > 300) {
                    CHARS3C_CHECK(FALSE, "the hover state could not be entered a second time (state '%s')", name ? name : "<null>");
                    sPhase = 99;
                }
            }
            break;
        case 10: /* (c) movement replacement via Lua moves: hold right, speed must lock to exactly 3.0 px/frame */
            if (sTimer >= 4 && sTimer <= 90) {
                *outKeys = DPAD_RIGHT;
                s32 speed = (p->moveState & MOVESTATE_IN_AIR) ? p->qSpeedAirX : p->qSpeedGround;
                if (ABS(speed) > sTankMaxSpeed) {
                    sTankMaxSpeed = ABS(speed);
                }
            }
            if (sTimer == 10) {
                CHARS3C_CHECK(ModChar_GetForPlayer(p) == ModChar_Get(sTankId), "player is not char3c.tank during the run");
                CHARS3C_CHECK(ModPlayerState_IsActive(p, "char3c.tank_ground"),
                              "char3c.tank did not enter its custom Lua ground move (state '%s')",
                              ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "<null>");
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
                ModPlayerState_Enter(p, "shared.ground");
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
                ModPlayerState_Enter(p, "shared.ground");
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
                ModPlayerState_Enter(p, "shared.ground");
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
                CHARS3C_CHECK(ModChar_GetForPlayer(p) == ModChar_Get(CHARACTER_SONIC) && !ModPlayerState_IsActive(p, "char3c.hover_attack"),
                              "after a reload without the mod the player is still on a mod character or mod move");
                {
                    long growth = 0;
                    if (!Check_SecondCycleKeepsMemory("CHARS3C_TEST", "char3c.test", Char3C_InstallFiles, Char3C_RemoveFiles, &growth)) {
                        ok = FALSE;
                    }
                }
                ok = ok && !sFailed;
                if (ok) {
                    printf("[CHARS3C_TEST] PASS (moves=OK, lua_state=OK, attack_box=OK, reload_without=clean, tank_speed=%d, sonic_speed=%d, "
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
 * HEADLESS_TEST_CHARLOOKS=1 (check CHARLOOKS, CHARACTER_LUA_PLAN.md Step 3C3 item 11): characters
 * are complete Lua files, their looks are found by slot in their own file, and characters can be
 * disabled. Fixtures: tests/mods/charlooks (charlooks.main), charlooks_disable, charlooks_cast and
 * charlooks_none; their pictures come from scripts/assets/make_charlooks_fixture.py. Case by case:
 *  (a) charlooks.hero has a pose of its own in every slot any of the game's five fills and in every
 *      effect slot, and Knuckles' glide on jump in the air: every slot it fills names one of its
 *      own animations, and in 1-1 the shared states (idle, run, jump, roll, spring, hurt) and the
 *      glide show only its poses, every frame; its idle pose is on screen (pixels). Frames dumped.
 *  (b) charlooks.noglide, the hero's file without the glide slots, is refused at load with a
 *      message that names the slot and the move; a misspelt slot is refused with its message.
 *  (c) every file in data/lua/characters holds no number that stands for an animation, sound, colour list,
 *      picture or effect: this check reads the files (allowed: `physics`, `collision` sizes, `number`, `select_order`
 *      and the variant in `{ "id", n }`). The frame tour (checks TOUR and the parity tour below)
 *      is byte-identical.
 *  (d) a definition that leaves fields out is refused with one message naming every missing field;
 *      `template` is refused; `replace` with a part is refused; `overwrite` of one field changes only
 *      it and one that would leave a field out is refused (all in the fixture's Lua); charlooks.mono,
 *      one animation of its own in every slot, shows only it in 1-1 (nothing of Sonic's).
 *  (e) charlooks_disable: Sonic is off the roster, his moves and animations work on charlooks.borrow
 *      (a copy of his file), a new game starts with the first two characters in select order;
 *      charlooks_cast: the five disabled and two added, a stage starts with them; charlooks_none:
 *      disabling every character is the documented error.
 *  (f) charlooks.folk's animations in sprites/charlooks/folk/: idle.lua with its own timings (5 and 7 frames), wave.lua and spin/
 *      (PNGs alone, looping at the default speed), the last two shown by the Lua move charlooks.dance
 *      through the character's slots; the fixture's sprites/sonic/idle/1.png changes Sonic's first
 *      idle pose for Sonic and for charlooks.twin, whose file names Sonic's animation (pixels).
 *  (g) charlooks.twin, Sonic's file under a new id, has Sonic's slots, effects and pictures, and
 *      given Sonic's inputs in 1-1 has his position and pose every frame. The tour with the five
 *      loaded from a mod's folder is run by scripts/run_checks.sh after this check
 *      (scripts/frame_tour.sh parity).
 *  (h) R8's pair sounds are in the characters' interactions (check R8); the fixture's overwrite of
 *      Tails' interactions.sonic.as_partner.sounds changes only that pair's sound;
 *      sa3.characters.register_interaction is gone (the fixture's Lua).
 * Then a reset without the fixtures leaves the game's content as it was.
 */

/* The texts the loader gives (mod_lua_content.c). The mod console keeps only the first 199
 * characters of a message, so the console is checked for a message's start; the whole text of a
 * refusal comes from the fixture's storage (its main.lua repeats the refused definition). */
#define CL_MSG_MISSING       "it is missing"
#define CL_MSG_MOVE_SLOT     "the slot 'glide', which knuckles.glide needs"
#define CL_MSG_UNKNOWN_SLOT  "there is no slot 'idel'"
#define CL_MSG_TEMPLATE      "template: a character does not copy another"
#define CL_MSG_DISABLE_ALL   "disable every character: none would be playable"
#define CL_PNG_LOOP_TIME     6 /* frames per pose of an animation made of PNGs alone */

#define CL_MAIN_ID       "charlooks.main"
#define CL_MAIN_DIR      "zz_charlooks"
#define CL_DISABLE_ID    "charlooks.disable"
#define CL_DISABLE_DIR   "zz_charlooks_disable"
#define CL_CAST_ID       "charlooks.cast"
#define CL_CAST_DIR      "zz_charlooks_cast"
#define CL_NONE_ID       "charlooks.none"
#define CL_NONE_DIR      "zz_charlooks_none"
#define CL_TWIN_FRAMES   600
#define CL_HERO_POSES    7

#define CL_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[CHARLOOKS] FAIL: " __VA_ARGS__);                                                                                      \
            printf("\n");                                                                                                                  \
            sClOk = FALSE;                                                                                                                 \
        }                                                                                                                                  \
    } while (0)

static bool32 sClOk = TRUE;
static ModEnabledSnapshot sClSaved;

/* ---- (c): the numbers in the game's character files ---- */

typedef struct {
    char key[48];   /* the key this table sits under ("physics", "animations", "[2]" ...) */
    int items;      /* positional items so far */
    bool8 firstStr; /* the first positional item is a string literal */
} ClFrame;

/* Lua source scanner: TRUE when every number in `src` is a physics value, `number`, `select_order`
 * or the variant of an animation reference `{ "id", n }`. Reports each other number. */
static bool32 CharLooks_ScanFile(const char *file, const char *src, size_t len)
{
    ClFrame stack[32];
    int depth = -1, code = 0, line = 1, bad = 0;
    char key[48] = "", prevTok = '{';
    bool32 valueStart = FALSE;
    size_t i = 0;

    while (i < len) {
        char c = src[i];
        if (c == '\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '-' && i + 1 < len && src[i + 1] == '-') { /* comment: --[[ ]] / --[==[ ]==] or to the end of the line */
            i += 2;
            if (i < len && src[i] == '[') {
                size_t j = i + 1;
                int eq = 0;
                while (j < len && src[j] == '=') {
                    eq++;
                    j++;
                }
                if (j < len && src[j] == '[') {
                    for (j++; j < len; j++) {
                        if (src[j] == '\n') {
                            line++;
                        }
                        if (src[j] == ']') {
                            int k = 0;
                            while (j + 1 + k < len && src[j + 1 + k] == '=') {
                                k++;
                            }
                            if (k == eq && j + 1 + k < len && src[j + 1 + k] == ']') {
                                j += 2 + k;
                                break;
                            }
                        }
                    }
                    i = j;
                    continue;
                }
            }
            while (i < len && src[i] != '\n') {
                i++;
            }
            continue;
        }
        if (c == '"' || c == '\'') { /* a string literal */
            char quote = c;
            size_t start = ++i;
            while (i < len && src[i] != quote) {
                i += (src[i] == '\\') ? 2 : 1;
            }
            if (prevTok == '[' && depth >= 0) { /* ["key"] = */
                snprintf(key, sizeof(key), "%.*s", (int)(i - start), src + start);
            } else if (valueStart && depth >= 0 && key[0] == '\0' && stack[depth].items == 1) {
                stack[depth].firstStr = TRUE;
            }
            i++;
            prevTok = 's';
            valueStart = FALSE;
            continue;
        }
        if ((c >= '0' && c <= '9') || (c == '.' && i + 1 < len && src[i + 1] >= '0' && src[i + 1] <= '9')) {
            size_t start = i;
            while (i < len && (isalnum((unsigned char)src[i]) || src[i] == '.' || src[i] == '_'
                               || ((src[i] == '+' || src[i] == '-') && (src[i - 1] == 'e' || src[i - 1] == 'E') && src[start + 1] != 'x'))) {
                i++;
            }
            if (code == 0) {
                bool32 allowed = FALSE;
                for (int d = 0; d <= depth; d++) {
                    allowed |= (d == 1 && (strcmp(stack[d].key, "physics") == 0 || strcmp(stack[d].key, "looks") == 0
                                           || strcmp(stack[d].key, "collision") == 0
                                           || strcmp(stack[d].key, "limbs") == 0)); /* amounts: speeds, opacity, tint strength, box sizes, limb offsets */
                }
                allowed |= (depth == 0 && (strcmp(key, "number") == 0 || strcmp(key, "select_order") == 0));
                allowed |= (depth >= 2 && strcmp(stack[1].key, "ui") == 0
                            && (strcmp(key, "width_left") == 0 || strcmp(key, "width_right") == 0
                                || strcmp(key, "width_jp") == 0 || strcmp(key, "width_en") == 0));
                allowed |= (depth >= 1 && key[0] == '\0' && valueStart && stack[depth].items == 2 && stack[depth].firstStr);
                if (!allowed) {
                    char path[256] = "";
                    size_t n = 0;
                    for (int d = 1; d <= depth && n < sizeof(path); d++) {
                        n += (size_t)snprintf(path + n, sizeof(path) - n, "%s%s", d > 1 ? "." : "", stack[d].key);
                    }
                    if (key[0] != '\0' && n < sizeof(path)) {
                        snprintf(path + n, sizeof(path) - n, "%s%s", n > 0 ? "." : "", key);
                    }
                    printf("[CHARLOOKS] FAIL: %s:%d: the number %.*s in %s stands for something a name gives (an animation, sound, "
                           "colour list, picture or effect)\n",
                           file, line, (int)(i - start), src + start, path[0] ? path : "the file");
                    bad++;
                }
            }
            prevTok = 'n';
            valueStart = FALSE;
            continue;
        }
        if (isalpha((unsigned char)c) || c == '_') { /* a name: a key (name =), a keyword, a value */
            size_t start = i;
            char word[48];
            while (i < len && (isalnum((unsigned char)src[i]) || src[i] == '_')) {
                i++;
            }
            snprintf(word, sizeof(word), "%.*s", (int)(i - start), src + start);
            if (strcmp(word, "function") == 0 || strcmp(word, "if") == 0 || strcmp(word, "do") == 0 || strcmp(word, "repeat") == 0) {
                code++; /* code is not data: its numbers are not read */
            } else if (code > 0 && (strcmp(word, "end") == 0 || strcmp(word, "until") == 0)) {
                code--;
            } else if (code == 0 && depth >= 0) {
                size_t j = i;
                while (j < len && (src[j] == ' ' || src[j] == '\t')) {
                    j++;
                }
                if (j < len && src[j] == '=' && (j + 1 >= len || src[j + 1] != '=')) {
                    snprintf(key, sizeof(key), "%s", word);
                }
            }
            prevTok = 'w';
            valueStart = FALSE;
            continue;
        }
        if (code == 0) {
            if (c == '{') {
                if (depth + 1 < (int)ARRAY_COUNT(stack)) {
                    depth++;
                    if (depth > 0 && key[0] == '\0') {
                        snprintf(stack[depth].key, sizeof(stack[depth].key), "[%d]", stack[depth - 1].items);
                    } else {
                        snprintf(stack[depth].key, sizeof(stack[depth].key), "%s", key);
                    }
                    stack[depth].items = 0;
                    stack[depth].firstStr = FALSE;
                }
                key[0] = '\0';
                prevTok = '{';
                valueStart = TRUE;
                i++;
                if (depth >= 0) {
                    size_t j = i;
                    while (j < len && (src[j] == ' ' || src[j] == '\t' || src[j] == '\n' || src[j] == '\r')) {
                        j++;
                    }
                    if (j < len && src[j] != '}' && !(isalpha((unsigned char)src[j]) || src[j] == '_' || src[j] == '[')) {
                        stack[depth].items++; /* a positional item */
                    } else if (j < len && (isalpha((unsigned char)src[j]) || src[j] == '_')) {
                        size_t k = j;
                        while (k < len && (isalnum((unsigned char)src[k]) || src[k] == '_')) {
                            k++;
                        }
                        while (k < len && (src[k] == ' ' || src[k] == '\t')) {
                            k++;
                        }
                        if (!(k < len && src[k] == '=' && (k + 1 >= len || src[k + 1] != '='))) {
                            stack[depth].items++; /* a positional item that is a name (true, false, a variable) */
                        }
                    }
                }
                continue;
            }
            if (c == '}') {
                if (depth >= 0) {
                    depth--;
                }
                key[0] = '\0';
                prevTok = '}';
                valueStart = FALSE;
                i++;
                continue;
            }
            if (c == ',' || c == ';') {
                key[0] = '\0';
                prevTok = ',';
                valueStart = TRUE;
                i++;
                if (depth >= 0) {
                    size_t j = i;
                    while (j < len && (src[j] == ' ' || src[j] == '\t' || src[j] == '\n' || src[j] == '\r')) {
                        j++;
                    }
                    if (j < len && src[j] != '}' && src[j] != '[' && src[j] != '-') {
                        bool32 named = FALSE;
                        if (isalpha((unsigned char)src[j]) || src[j] == '_') {
                            size_t k = j;
                            while (k < len && (isalnum((unsigned char)src[k]) || src[k] == '_')) {
                                k++;
                            }
                            while (k < len && (src[k] == ' ' || src[k] == '\t')) {
                                k++;
                            }
                            named = (k < len && src[k] == '=' && (k + 1 >= len || src[k + 1] != '='));
                        }
                        if (!named) {
                            stack[depth].items++;
                        }
                    }
                }
                continue;
            }
            if (c == '=') {
                prevTok = '=';
                valueStart = TRUE;
                i++;
                continue;
            }
            if (c == '[') {
                prevTok = '[';
                i++;
                continue;
            }
        }
        prevTok = c;
        valueStart = FALSE;
        i++;
    }
    return bad == 0;
}

/* (c): every file in data/lua/characters. */
static void CharLooks_CheckNumbers(void)
{
    DIR *dir = opendir("data/lua/characters");
    struct dirent *e;
    int files = 0;
    CL_EXPECT(dir != NULL, "(c) data/lua/characters cannot be read (run from the repository root)");
    while (dir != NULL && (e = readdir(dir)) != NULL) {
        size_t n = strlen(e->d_name), size = 0;
        char path[512];
        u8 *src;
        if (n < 5 || strcmp(e->d_name + n - 4, ".lua") != 0) {
            continue;
        }
        snprintf(path, sizeof(path), "data/lua/characters/%s", e->d_name);
        src = ModUtil_ReadFile(path, &size);
        CL_EXPECT(src != NULL, "(c) %s cannot be read", path);
        if (src != NULL) {
            CL_EXPECT(CharLooks_ScanFile(path, (const char *)src, size), "(c) %s holds a number that stands for something a name gives", path);
            free(src);
            files++;
        }
    }
    if (dir != NULL) {
        closedir(dir);
    }
    CL_EXPECT(files >= NUM_CHARACTERS, "(c) %d character files read in data/lua/characters, expected the game's %d", files, NUM_CHARACTERS);
}

/* ---- the fixtures ---- */

static void CharLooks_RemoveFiles(void)
{
    ModLoader_RemoveFixtureMod(CL_MAIN_DIR);
    ModLoader_RemoveFixtureMod(CL_DISABLE_DIR);
    ModLoader_RemoveFixtureMod(CL_CAST_DIR);
    ModLoader_RemoveFixtureMod(CL_NONE_DIR);
}

static bool32 CharLooks_InstallFiles(void)
{
    return ModLoader_InstallFixtureMod("tests/mods/charlooks", CL_MAIN_DIR) && ModLoader_InstallFixtureMod("tests/mods/charlooks_disable", CL_DISABLE_DIR)
        && ModLoader_InstallFixtureMod("tests/mods/charlooks_cast", CL_CAST_DIR) && ModLoader_InstallFixtureMod("tests/mods/charlooks_none", CL_NONE_DIR);
}

/* The fixtures out, the user's mods as they were, the fixtures' storage gone. */
static void CharLooks_Restore(void)
{
    static const char *const kIds[] = { CL_MAIN_ID, CL_DISABLE_ID, CL_CAST_ID, CL_NONE_ID };
    char path[1024], rel[256];
    CharLooks_RemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sClSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    for (size_t k = 0; k < ARRAY_COUNT(kIds); k++) {
        snprintf(rel, sizeof(rel), "mod_data/%s.json", kIds[k]);
        Platform_BuildPrefFilePath(path, sizeof(path), rel);
        remove(path);
    }
}

static JsonValue *CharLooks_Storage(const char *modId)
{
    char rel[256], path[1024];
    snprintf(rel, sizeof(rel), "mod_data/%s.json", modId);
    Platform_BuildPrefFilePath(path, sizeof(path), rel);
    return Json_ParseFile(path);
}

/* Every key must be true in the folder's storage. */
static void CharLooks_ExpectTrue(const char *modId, const char *const *keys, int count)
{
    JsonValue *root = CharLooks_Storage(modId);
    CL_EXPECT(root != NULL, "%s's Lua wrote nothing to its storage", modId);
    for (int i = 0; root != NULL && i < count; i++) {
        const JsonValue *v = Json_Get(root, keys[i]);
        CL_EXPECT(v != NULL && v->type == JSON_BOOL && v->boolVal, "%s: %s is %s (its main.lua)", modId, keys[i], v == NULL ? "missing" : "false");
    }
    Json_Free(root);
}

/* A refusal's message (from the fixture's storage) holds every needle. */
static void CharLooks_ExpectMessage(const char *what, const char *key, const char *const *needles, int count)
{
    JsonValue *root = CharLooks_Storage(CL_MAIN_ID);
    const char *msg = Json_GetString(root, key, "");
    for (int i = 0; i < count; i++) {
        CL_EXPECT(strstr(msg, needles[i]) != NULL, "%s: the message does not have \"%s\": %s", what, needles[i], msg[0] ? msg : "(none)");
    }
    Json_Free(root);
}

/* ---- the pictures on screen ---- */

/* Pixels of one colour (8-bit channels, as the fixture's PNGs have it, within the 5-bit step). */
static int CharLooks_CountColor(int r, int g, int b)
{
    int n = 0;
    DrawFrame(gameImage);
    for (int y = 0; y < gDisplayHeight; y++) {
        for (int x = 0; x < gDisplayWidth; x++) {
            u16 px;
            if (SpriteReadWorldRgb555(x, y, &px)) {
                int pr = (px & 0x1F) << 3, pg = ((px >> 5) & 0x1F) << 3, pb = ((px >> 10) & 0x1F) << 3;
                n += (ABS(pr - r) <= 8 && ABS(pg - g) <= 8 && ABS(pb - b) <= 8) ? 1 : 0;
            }
        }
    }
    return n;
}

/* ---- the stage runs ---- */

enum {
    CL_RUN_HERO,   /* (a) */
    CL_RUN_MONO,   /* (d) */
    CL_RUN_FOLK,   /* (f) */
    CL_RUN_SONIC,  /* (g) reference, (f) Sonic's replaced pose */
    CL_RUN_TWIN,   /* (g), (f) */
    CL_RUN_BORROW, /* (e) */
    CL_RUN_CAST,   /* (e) */
    CL_RUN_COUNT
};
static const char *const kClRunNames[CL_RUN_COUNT] = { "hero", "mono", "folk", "sonic", "twin", "borrow", "cast" };

typedef struct {
    s32 x, y;
    u16 anim;
    u16 variant;
    u32 pose;
} ClTrace;

static int sClRun = -1;
static int sClT;        /* frames since the run's stage started */
static int sClControl;  /* sClT when control came, -1 before */
static int sClRoster;   /* the character the run plays */
static s16 sClOwn[CL_HERO_POSES]; /* the animations the run's character may show */
static int sClOwnCount;
static bool8 sClForeign;          /* a frame showed an animation not in sClOwn (reported once) */
static u32 sClSeen;               /* states seen (CL_SEEN_*) */
static int sClMaxPixels;
static ClTrace sClTrace[2][CL_TWIN_FRAMES];
static int sClPhase;              /* step within the run */
static int sClPhaseT;
static u32 sClPose;
static int sClPoseT;
static int sClDurations[8];
static int sClDurationCount;

enum {
    CL_SEEN_IDLE = 1 << 0,
    CL_SEEN_RUN = 1 << 1,
    CL_SEEN_JUMP = 1 << 2,
    CL_SEEN_ROLL = 1 << 3,
    CL_SEEN_SPRING = 1 << 4,
    CL_SEEN_HURT = 1 << 5,
    CL_SEEN_GLIDE = 1 << 6,
    CL_SEEN_AIRDASH = 1 << 7,
};

static bool32 CharLooks_StateIs(const Player *p, const char *prefix)
{
    const char *name = ModPlayerState_ActiveName(p);
    return name != NULL && strncmp(name, prefix, strlen(prefix)) == 0;
}

static void CharLooks_Own(const char *const *names, int count)
{
    sClOwnCount = 0;
    for (int i = 0; i < count && sClOwnCount < CL_HERO_POSES; i++) {
        s16 a = (s16)SpriteStore_FindAnim(names[i]);
        CL_EXPECT(a >= 0, "the fixture's animation %s is not loaded", names[i]);
        sClOwn[sClOwnCount++] = a;
    }
}

/* Starts run `run` in 1-1 as `rosterId`, with `partnerId` (-1: Tails) as partner. */
static void CharLooks_StartRun(int run, int rosterId, int partnerId)
{
    sClRun = run;
    sClT = 0;
    sClControl = -1;
    sClRoster = rosterId;
    sClForeign = FALSE;
    sClSeen = 0;
    sClMaxPixels = 0;
    sClPhase = 0;
    sClPhaseT = 0;
    sClDurationCount = 0;
    sClPose = 0xFFFFFFFF;
    sClPoseT = 0;
    PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f, (u8)rosterId, (u8)(partnerId >= 0 ? partnerId : TAILS));
    ModChar_SetPlayerChar(PLAYER_1, rosterId);
    ModChar_SetPlayerChar(PLAYER_2, partnerId >= 0 ? partnerId : ModChar_Find("tails"));
    gPseudoRandom = 0x5A3C3; /* the same stage the same way for the runs that are compared */
}

/* Every frame of a run: the body sprite shows only the character's own animations. */
static void CharLooks_CheckOwn(Player *p)
{
    const Sprite2 *s = &p->spriteInfoBody->s;
    bool32 own = (s->anim == 0xFFFF);
    for (int i = 0; i < sClOwnCount; i++) {
        own |= (s->anim == (u16)sClOwn[i]);
    }
    if (!own && !sClForeign) {
        int slot = ModChar_PlayerCurrentSlot(p);
        const char *state = ModPlayerState_ActiveName(p);
        sClForeign = TRUE;
        CL_EXPECT(FALSE, "%s run, frame %d: the player shows %s (slot %s, state %s), not one of its own poses", kClRunNames[sClRun], sClT,
                  SpriteStore_AnimName(s->anim), slot >= 0 ? ModChar_SlotName(slot) : "none", state ? state : "none");
    }
}

/* Pose durations of the animation `anim` on the body sprite (up to 8, the first change on). */
static void CharLooks_TimePoses(const Player *p, s16 anim)
{
    const Sprite2 *s = &p->spriteInfoBody->s;
    if (s->anim != (u16)anim) {
        sClPose = 0xFFFFFFFF;
        return;
    }
    if (sClPose == 0xFFFFFFFF) {
        /* the pose shown when timing starts may be partly over: it is not timed */
        sClPose = s->frameNum;
        sClPoseT = -100000;
    } else if (s->frameNum != sClPose) {
        if (sClPoseT > 0 && sClDurationCount < (int)ARRAY_COUNT(sClDurations)) {
            sClDurations[sClDurationCount++] = sClPoseT;
        }
        sClPose = s->frameNum;
        sClPoseT = 0;
    }
    sClPoseT++;
}

static void CharLooks_Dump(const char *what)
{
    char name[96];
    if (sHeadlessRender) {
        snprintf(name, sizeof(name), "charlooks_%s_%s.png", kClRunNames[sClRun], what);
        DumpHeadlessNamedPng(name);
    }
}

/* One frame of the hero's run (a): idle, run, jump, roll, spring, hurt, glide. TRUE when done. */
static bool32 CharLooks_HeroStep(Player *p, u16 *keys)
{
    const u16 jump = gStageData.buttonConfig.jump;
    bool32 air = (p->moveState & MOVESTATE_IN_AIR) != 0;
    sClPhaseT++;
    sClSeen |= CharLooks_StateIs(p, "shared.stand_idle") ? CL_SEEN_IDLE : 0;
    sClSeen |= CharLooks_StateIs(p, "shared.run") ? CL_SEEN_RUN : 0;
    sClSeen |= (CharLooks_StateIs(p, "shared.jump") || CharLooks_StateIs(p, "shared.spin_jump")) ? CL_SEEN_JUMP : 0;
    sClSeen |= CharLooks_StateIs(p, "shared.spin_roll") ? CL_SEEN_ROLL : 0;
    /* the spring launch's entry state runs one frame; what it shows (slot corkscrew_run) lasts */
    sClSeen |= (CharLooks_StateIs(p, "spring_launch") || ModChar_PlayerCurrentSlot(p) == ModChar_FindSlot("corkscrew_run")) ? CL_SEEN_SPRING : 0;
    sClSeen |= CharLooks_StateIs(p, "shared.hurt_knockback") ? CL_SEEN_HURT : 0;
    sClSeen |= CharLooks_StateIs(p, "knuckles.glide") ? CL_SEEN_GLIDE : 0;
    switch (sClPhase) {
        case 0: /* idle: its own idle pose on screen */
            if (sClPhaseT == 30) {
                sClMaxPixels = CharLooks_CountColor(0x20, 0xE0, 0x40);
                CharLooks_Dump("idle");
            }
            if (sClPhaseT >= 40) {
                sClPhase++, sClPhaseT = 0;
            }
            break;
        case 1: /* run right */
            *keys = DPAD_RIGHT;
            if (sClPhaseT == 50) {
                CharLooks_Dump("run");
            }
            if (sClPhaseT >= 60) {
                sClPhase++, sClPhaseT = 0;
            }
            break;
        case 2: /* still running: down rolls */
            *keys = DPAD_DOWN;
            if (sClPhaseT == 6) {
                CharLooks_Dump("roll");
            }
            if (sClPhaseT >= 20) {
                sClPhase++, sClPhaseT = 0;
            }
            break;
        case 3: /* wait for the ground, then jump */
            if (sClPhaseT > 30 && !air) {
                *keys = jump;
                if (sClPhaseT > 34) {
                    sClPhase++, sClPhaseT = 0;
                }
            }
            break;
        case 4:
            if (sClPhaseT == 6) {
                CharLooks_Dump("jump");
            }
            if (sClPhaseT > 20 && !air) {
                p->qSpeedAirY = -Q(6);
                CL_EXPECT(ModPlayerState_Enter(p, "spring_launch_up"), "(a) the spring launch cannot be entered");
                sClPhase++, sClPhaseT = 0;
            }
            break;
        case 5: /* the spring launch, then landing; then hurt */
            if (sClPhaseT == 6) {
                CharLooks_Dump("spring");
            }
            if (sClPhaseT > 20 && !air) {
                gStageData.rings = 10;
                ModPlayerState_Enter(p, "shared.hurt_knockback");
                sClPhase++, sClPhaseT = 0;
            }
            break;
        case 6:
            if (sClPhaseT == 4) {
                CharLooks_Dump("hurt");
            }
            if (sClPhaseT > 30 && !air && p->framesInvulnerable == 0) {
                sClPhase++, sClPhaseT = 0;
            } else if (sClPhaseT > 30 && !air) {
                p->framesInvulnerable = 0;
            }
            break;
        case 7: /* jump, let go, then jump held: Knuckles' glide, with the hero's poses */
            if (sClPhaseT <= 4) {
                *keys = jump;
            } else if (sClPhaseT >= 14 && sClPhaseT < 60) {
                *keys = jump | DPAD_RIGHT;
            }
            if (sClPhaseT == 40) {
                CharLooks_Dump("glide");
            }
            if (sClPhaseT >= 60) {
                return TRUE;
            }
            break;
    }
    return FALSE;
}

/* (f): the folk's idle timings, then the dance: wave, then twirl (the PNG-only spin). TRUE when done. */
static bool32 CharLooks_FolkStep(Player *p, u16 *keys)
{
    static s16 sIdle, sWave, sSpin;
    sClPhaseT++;
    switch (sClPhase) {
        case 0:
            sIdle = (s16)SpriteStore_FindAnim("charlooks.folk.idle");
            sWave = (s16)SpriteStore_FindAnim("charlooks.folk.wave");
            sSpin = (s16)SpriteStore_FindAnim("charlooks.folk.spin");
            CL_EXPECT(sIdle >= 0 && sWave >= 0 && sSpin >= 0, "(f) the folder's animations are not loaded (idle %d, wave %d, spin %d)", sIdle,
                      sWave, sSpin);
            sClPhase++, sClPhaseT = 0;
            break;
        case 1: /* idle: its own timings, 5 and 7 frames */
            CharLooks_TimePoses(p, sIdle);
            if (sClPhaseT == 20) {
                CharLooks_Dump("idle");
            }
            if (sClPhaseT >= 60) {
                bool32 timed = sClDurationCount >= 3;
                for (int i = 0; i < sClDurationCount; i++) {
                    timed &= (sClDurations[i] == 5 || sClDurations[i] == 7) && (i == 0 || sClDurations[i] != sClDurations[i - 1]);
                }
                CL_EXPECT(timed, "(f) charlooks.folk.idle does not play its own timings, 5 and 7 frames (%d poses timed: %d %d %d %d)",
                          sClDurationCount, sClDurations[0], sClDurations[1], sClDurations[2], sClDurations[3]);
                sClPhase++, sClPhaseT = 0;
                sClDurationCount = 0;
                sClPose = 0xFFFFFFFF;
            }
            break;
        case 2: /* attack on the ground: the move charlooks.dance */
            *keys = (sClPhaseT <= 3) ? gStageData.buttonConfig.attack : 0;
            if (CharLooks_StateIs(p, "charlooks.dance") || (p->callback == Player_LuaStateTrampoline)) {
                sClPhase++, sClPhaseT = 0;
            } else if (sClPhaseT > 30) {
                CL_EXPECT(FALSE, "(f) attack did not enter charlooks.dance (state %s)", ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "none");
                return TRUE;
            }
            break;
        case 3: /* wave, then the twirl from the PNGs alone */
            if (sClPhaseT == 15) {
                CL_EXPECT(p->spriteInfoBody->s.anim == (u16)sWave, "(f) the dance's slot wave shows %s, not charlooks.folk.wave",
                          SpriteStore_AnimName(p->spriteInfoBody->s.anim));
                CharLooks_Dump("wave");
            }
            if (sClPhaseT > 32) {
                CharLooks_TimePoses(p, sSpin);
            }
            if (sClPhaseT == 60) {
                CL_EXPECT(p->spriteInfoBody->s.anim == (u16)sSpin, "(f) the dance's slot twirl shows %s, not charlooks.folk.spin",
                          SpriteStore_AnimName(p->spriteInfoBody->s.anim));
                CharLooks_Dump("twirl");
            }
            if (sClPhaseT >= 140) {
                bool32 timed = sClDurationCount >= 4;
                for (int i = 0; i < sClDurationCount; i++) {
                    timed &= sClDurations[i] == CL_PNG_LOOP_TIME;
                }
                CL_EXPECT(timed, "(f) charlooks.folk.spin (PNGs alone) does not loop its poses at %d frames each (%d timed: %d %d %d %d)",
                          CL_PNG_LOOP_TIME, sClDurationCount, sClDurations[0], sClDurations[1], sClDurations[2], sClDurations[3]);
                return TRUE;
            }
            break;
    }
    return FALSE;
}

/* (g): Sonic's inputs, by frame from when the player gets control. */
static u16 CharLooks_TwinKeys(int t)
{
    u16 keys = (t >= 100) ? DPAD_RIGHT : 0;
    if ((t >= 140 && t < 146) || (t >= 240 && t < 260) || (t >= 340 && t < 343)) {
        keys |= gStageData.buttonConfig.jump;
    }
    if (t >= 290 && t < 310) {
        keys |= DPAD_DOWN;
    }
    return keys;
}

static void CharLooks_Begin(void)
{
    static const char *const kTrue[] = { "hero_loaded", "get_gives_slots", "noglide_refused", "misspelt_refused", "bare_refused",
                                         "template_refused", "replace_part_refused", "overwrite_one", "overwrite_incomplete_refused",
                                         "mono_loaded", "folk_loaded", "twin_is_sonic", "no_register_interaction", "tails_pair_sound" };
    static const char *const kFields[] = { "unlocked", "select_order", "limbs", "physics", "animations", "effects",
                                           "sounds", "abilities", "ui", "colors", "looks", "interactions" };
    const int sonic = CHARACTER_SONIC, tails = ModChar_Find("tails"), knuckles = ModChar_Find("knuckles");
    const u16 pairBefore[3] = { ModChar_SoundCueForPair(sonic, tails, FALSE, MOD_SND_JUMP, SE_JUMP),
                                ModChar_SoundCueForPair(knuckles, tails, TRUE, MOD_SND_JUMP, SE_JUMP),
                                ModChar_SoundCueForPair(tails, sonic, FALSE, MOD_SND_JUMP, SE_JUMP) };
    int hero, mono, twin, folk;
    s16 a, b;
    u16 va, vb;

    /* (c) the game's files, before anything is installed */
    CharLooks_CheckNumbers();

    ModConsole_Clear();
    CL_EXPECT(CharLooks_InstallFiles(), "could not install the fixtures from tests/mods (run from the repository root)");
    CL_EXPECT(Check_ApplyOnly(CL_MAIN_ID), "charlooks.main is not in the mods folder");
    CL_EXPECT(ModLua_FindMod(CL_MAIN_ID) >= 0 && ModLua_IsModActive(ModLua_FindMod(CL_MAIN_ID)), "charlooks.main did not load");
    CharLooks_ExpectTrue(CL_MAIN_ID, kTrue, (int)ARRAY_COUNT(kTrue));

    hero = ModChar_Find("charlooks.hero");
    mono = ModChar_Find("charlooks.mono");
    twin = ModChar_Find("charlooks.twin");
    folk = ModChar_Find("charlooks.folk");
    CL_EXPECT(hero >= NUM_CHARACTERS && mono >= NUM_CHARACTERS && twin >= NUM_CHARACTERS && folk >= NUM_CHARACTERS,
              "the fixture's characters: hero %d, mono %d, twin %d, folk %d", hero, mono, twin, folk);

    /* (a) every slot any of the five fills, the hero fills with its own */
    {
        static const char *const kPoses[CL_HERO_POSES] = { "charlooks.idle", "charlooks.run", "charlooks.spin", "charlooks.spring",
                                                           "charlooks.hurt", "charlooks.glide", "charlooks.other" };
        int filled = 0;
        CharLooks_Own(kPoses, CL_HERO_POSES);
        for (int slot = 0; hero >= 0 && slot < ModChar_SlotCount(); slot++) {
            bool32 anyFills = FALSE;
            for (int c = 0; c < NUM_CHARACTERS; c++) {
                anyFills |= ModChar_SlotAnim(c, slot, &b, &vb) && b >= 0;
            }
            if (!anyFills) {
                continue;
            }
            bool32 own = FALSE;
            if (ModChar_SlotAnim(hero, slot, &a, &va)) {
                for (int i = 0; i < sClOwnCount; i++) {
                    own |= (a == sClOwn[i]);
                }
            }
            CL_EXPECT(own, "(a) the hero's slot %s does not show one of its own animations (%s)", ModChar_SlotName(slot),
                      ModChar_SlotAnim(hero, slot, &a, &va) ? SpriteStore_AnimName(a) : "not filled");
            filled += own ? 1 : 0;
        }
        CL_EXPECT(filled > 100, "(a) the hero fills only %d slots of the game's characters", filled);
        for (int e = 0; hero >= 0 && e < ModChar_EffectCount(); e++) {
            if (ModChar_EffectAnim(CHARACTER_SONIC, e, &b, &vb) || ModChar_EffectAnim(CHARACTER_AMY, e, &b, &vb)) {
                CL_EXPECT(ModChar_EffectAnim(hero, e, &a, &va) && a == sClOwn[CL_HERO_POSES - 1], "(a) the hero's effect %s is not its own",
                          ModChar_EffectName(e));
            }
        }
    }

    /* (b) the file without the glide slots, and the misspelt slot */
    {
        static const char *const kMisspelt[] = { CL_MSG_UNKNOWN_SLOT };
        static const char *const kNoGlide[] = { CL_MSG_MISSING, CL_MSG_MOVE_SLOT };
        CL_EXPECT(ModChar_Find("charlooks.noglide") < 0, "(b) charlooks.noglide, without the glide slots, was added");
        CL_EXPECT(ModConsole_Has("characters/charlooks/noglide.lua") && ModConsole_Has(CL_MSG_MISSING),
                  "(b) the console does not report characters/charlooks/noglide.lua as missing fields");
        CharLooks_ExpectMessage("(b) the file without the glide slots", "err_noglide", kNoGlide, (int)ARRAY_COUNT(kNoGlide));
        CharLooks_ExpectMessage("(b) a misspelt slot", "err_misspelt", kMisspelt, (int)ARRAY_COUNT(kMisspelt));
    }

    /* (d) the messages of the refusals */
    {
        static const char *const kTemplate[] = { "template", CL_MSG_TEMPLATE };
        CharLooks_ExpectMessage("(d) a definition that leaves fields out", "err_bare", kFields, (int)ARRAY_COUNT(kFields));
        CharLooks_ExpectMessage("(d) template", "err_template", kTemplate, (int)ARRAY_COUNT(kTemplate));
        for (int slot = 0; mono >= 0 && slot < ModChar_SlotCount(); slot++) {
            if (ModChar_SlotAnim(mono, slot, &a, &va)) {
                CL_EXPECT(a == SpriteStore_FindAnim("charlooks.mono"), "(d) mono's slot %s shows %s", ModChar_SlotName(slot), SpriteStore_AnimName(a));
            }
        }
    }

    /* (g) the twin has Sonic's slots, effects and pictures */
    for (int slot = 0; twin >= 0 && slot < ModChar_SlotCount(); slot++) {
        bool32 hasA = ModChar_SlotAnim(sonic, slot, &a, &va), hasB = ModChar_SlotAnim(twin, slot, &b, &vb);
        CL_EXPECT(hasA == hasB && (!hasA || (a == b && va == vb)), "(g) the twin's slot %s is not Sonic's", ModChar_SlotName(slot));
    }
    for (int e = 0; twin >= 0 && e < ModChar_EffectCount(); e++) {
        bool32 hasA = ModChar_EffectAnim(sonic, e, &a, &va), hasB = ModChar_EffectAnim(twin, e, &b, &vb);
        CL_EXPECT(hasA == hasB && (!hasA || (a == b && va == vb)), "(g) the twin's effect %s is not Sonic's", ModChar_EffectName(e));
    }
    if (twin >= 0) {
        const ModCharDef *ds = ModChar_Get(sonic), *dt = ModChar_Get(twin);
        CL_EXPECT(memcmp(&ds->physics, &dt->physics, sizeof(ds->physics)) == 0, "(g) the twin's physics are not Sonic's");
        CL_EXPECT(memcmp(&ds->ui, &dt->ui, sizeof(ds->ui)) == 0, "(g) the twin's pictures (ui) are not Sonic's");
        CL_EXPECT(ModSoundTable_Equal(&ds->sounds, &dt->sounds), "(g) the twin's sounds are not Sonic's");
        CL_EXPECT(memcmp(&ds->colors.normal, &dt->colors.normal, sizeof(ds->colors.normal)) == 0
                      && memcmp(ds->colors.underwater, dt->colors.underwater, sizeof(ds->colors.underwater)) == 0,
                  "(g) the twin's colour lists are not Sonic's");
        /* a look written as a table is a look of each character's own: the same effects, another id */
        for (int k = 0; k < MOD_CHAR_LOOK_COUNT; k++) {
            const Look *ls = (ds->colors.looks[k] != LOOK_NONE) ? Look_Get(ds->colors.looks[k]) : NULL;
            const Look *lt = (dt->colors.looks[k] != LOOK_NONE) ? Look_Get(dt->colors.looks[k]) : NULL;
            CL_EXPECT((ls == NULL) == (lt == NULL)
                          && (ls == NULL || (ls->opCount == lt->opCount && ls->hasMap == lt->hasMap
                                             && memcmp(ls->ops, lt->ops, sizeof(LookOp) * ls->opCount) == 0)),
                      "(g) the twin's look %d is not Sonic's", k);
        }
    }

    /* (f) the fixture's sprites/sonic/idle/1.png replaces Sonic's first idle pose */
    {
        int file = SpriteStore_FindFile("sprites/sonic/idle/1");
        CL_EXPECT(file >= 0 && SpriteStore_FileMod(file) != NULL && strcmp(SpriteStore_FileMod(file), CL_MAIN_ID) == 0,
                  "(f) sprites/sonic/idle/1.png is not the fixture's");
    }

    /* (h) Tails' team-up sound with Sonic, and nothing else */
    CL_EXPECT(ModChar_SoundCueForPair(sonic, tails, TRUE, MOD_SND_JUMP, SE_JUMP) == ModAudio_FindCueByRomIndex(SE_SPRING),
              "(h) Tails as Sonic's partner jumps with %d, not se.spring", ModChar_SoundCueForPair(sonic, tails, TRUE, MOD_SND_JUMP, SE_JUMP));
    CL_EXPECT(ModChar_SoundCueForPair(sonic, tails, FALSE, MOD_SND_JUMP, SE_JUMP) == pairBefore[0]
                  && ModChar_SoundCueForPair(knuckles, tails, TRUE, MOD_SND_JUMP, SE_JUMP) == pairBefore[1]
                  && ModChar_SoundCueForPair(tails, sonic, FALSE, MOD_SND_JUMP, SE_JUMP) == pairBefore[2],
              "(h) the overwrite of Tails' interactions.sonic.as_partner changed another pair's sound");
}

/* The checks between the runs and after the last; returns FALSE when the check is over. */
static bool32 CharLooks_NextRun(void)
{
    switch (sClRun) {
        case -1:
            CharLooks_Begin();
            CharLooks_StartRun(CL_RUN_HERO, ModChar_Find("charlooks.hero"), -1);
            return TRUE;
        case CL_RUN_HERO:
            CL_EXPECT((sClSeen & (CL_SEEN_IDLE | CL_SEEN_RUN | CL_SEEN_JUMP | CL_SEEN_ROLL | CL_SEEN_SPRING | CL_SEEN_HURT | CL_SEEN_GLIDE))
                          == (CL_SEEN_IDLE | CL_SEEN_RUN | CL_SEEN_JUMP | CL_SEEN_ROLL | CL_SEEN_SPRING | CL_SEEN_HURT | CL_SEEN_GLIDE),
                      "(a) the hero's run did not go through every state (seen 0x%X: idle 1, run 2, jump 4, roll 8, spring 10, hurt 20, glide 40)",
                      (unsigned)sClSeen);
            CL_EXPECT(sClMaxPixels > 200, "(a) the hero's own idle pose is not on screen (%d pixels of its colour)", sClMaxPixels);
            {
                static const char *const kMono[] = { "charlooks.mono" };
                CharLooks_StartRun(CL_RUN_MONO, ModChar_Find("charlooks.mono"), -1);
                CharLooks_Own(kMono, 1);
            }
            return TRUE;
        case CL_RUN_MONO: {
            /* the folk shows mono's pose in its other slots, and its own animations */
            static const char *const kFolk[] = { "charlooks.mono", "charlooks.folk.idle", "charlooks.folk.wave", "charlooks.folk.spin" };
            CL_EXPECT(sClMaxPixels > 200, "(d) mono's pose is not on screen (%d pixels of its colour)", sClMaxPixels);
            CharLooks_StartRun(CL_RUN_FOLK, ModChar_Find("charlooks.folk"), -1);
            CharLooks_Own(kFolk, (int)ARRAY_COUNT(kFolk));
            return TRUE;
        }
        case CL_RUN_FOLK: {
            JsonValue *root = CharLooks_Storage(CL_MAIN_ID);
            CL_EXPECT(strcmp(Json_GetString(root, "dance_first", ""), "wave") == 0 && strcmp(Json_GetString(root, "dance_second", ""), "twirl") == 0,
                      "(f) player.animation during the dance is '%s' then '%s', expected wave then twirl", Json_GetString(root, "dance_first", ""),
                      Json_GetString(root, "dance_second", ""));
            Json_Free(root);
            CharLooks_StartRun(CL_RUN_SONIC, CHARACTER_SONIC, -1);
            sClOwnCount = 0;
            return TRUE;
        }
        case CL_RUN_SONIC:
            CL_EXPECT(sClMaxPixels > 100, "(f) the fixture's sprites/sonic/idle/1.png is not on screen for Sonic (%d pixels)", sClMaxPixels);
            CharLooks_StartRun(CL_RUN_TWIN, ModChar_Find("charlooks.twin"), -1);
            sClOwnCount = 0;
            return TRUE;
        case CL_RUN_TWIN: {
            int differ = -1;
            CL_EXPECT(sClMaxPixels > 100, "(f) the fixture's sprites/sonic/idle/1.png is not on screen for the twin, whose file names "
                                          "sonic.idle (%d pixels)",
                      sClMaxPixels);
            for (int t = 0; t < CL_TWIN_FRAMES && differ < 0; t++) {
                const ClTrace *x = &sClTrace[0][t], *y = &sClTrace[1][t];
                differ = (x->x != y->x || x->y != y->y || x->anim != y->anim || x->variant != y->variant || x->pose != y->pose) ? t : -1;
            }
            if (differ >= 0) {
                const ClTrace *x = &sClTrace[0][differ], *y = &sClTrace[1][differ];
                CL_EXPECT(FALSE, "(g) at frame %d the twin is at (%d, %d) showing %s variant %d pose %u, Sonic at (%d, %d) showing %s variant %d pose %u",
                          differ, (int)I(y->x), (int)I(y->y), SpriteStore_AnimName(y->anim), y->variant, (unsigned)y->pose, (int)I(x->x),
                          (int)I(x->y), SpriteStore_AnimName(x->anim), x->variant, (unsigned)x->pose);
            }
            /* (e) Sonic disabled */
            Check_StopGame();
            CL_EXPECT(Check_ApplyOnly(CL_DISABLE_ID), "charlooks.disable is not in the mods folder");
            {
                static const char *const kTrue[] = { "sonic_off_roster" };
                int leader = -1, partner = -1, want[2] = { -1, -1 };
                CharLooks_ExpectTrue(CL_DISABLE_ID, kTrue, 1);
                CL_EXPECT(ModChar_IsDisabled(CHARACTER_SONIC) && !ModChar_IsOffered(CHARACTER_SONIC, 0xFFFFFFFFu, CHARACTER_BIT(CHARACTER_SONIC)),
                          "(e) Sonic is still on the roster");
                CL_EXPECT(ModPlayerState_CanResolve("sonic.air_dash") && SpriteStore_FindAnim("sonic.idle") >= 0,
                          "(e) Sonic's moves or animations are gone with him");
                for (int r = 0; r < ModChar_GetCount(); r++) { /* the first two in select order that are on */
                    const ModCharDef *d = ModChar_Get(r);
                    if (d == NULL || ModChar_IsDisabled(r) || !ModChar_IsUnlocked(r)) {
                        continue;
                    }
                    if (want[0] < 0 || d->selectOrder < ModChar_Get(want[0])->selectOrder) {
                        want[1] = want[0];
                        want[0] = r;
                    } else if (want[1] < 0 || d->selectOrder < ModChar_Get(want[1])->selectOrder) {
                        want[1] = r;
                    }
                }
                ModChar_StartingTeam(&leader, &partner);
                CL_EXPECT(leader == want[0] && partner == want[1] && leader != CHARACTER_SONIC,
                          "(e) with Sonic disabled a new game starts with %d and %d, expected %d and %d (first two in select order)", leader, partner,
                          want[0], want[1]);
            }
            CharLooks_StartRun(CL_RUN_BORROW, ModChar_Find("charlooks.borrow"), -1);
            {
                s16 idle = (s16)SpriteStore_FindAnim("sonic.idle");
                sClOwnCount = 0;
                sClOwn[sClOwnCount++] = idle;
            }
            return TRUE;
        }
        case CL_RUN_BORROW: {
            int leader = -1, partner = -1;
            int one, two;
            CL_EXPECT(sClSeen & CL_SEEN_IDLE, "(e) charlooks.borrow (Sonic's file) does not show sonic.idle with Sonic disabled");
            CL_EXPECT(sClSeen & CL_SEEN_AIRDASH, "(e) Sonic's air dash did not run on charlooks.borrow with Sonic disabled");
            /* (e) the five disabled, two added */
            Check_StopGame();
            CL_EXPECT(Check_ApplyOnly(CL_CAST_ID), "charlooks.cast is not in the mods folder");
            one = ModChar_Find("charlooks.one");
            two = ModChar_Find("charlooks.two");
            ModChar_StartingTeam(&leader, &partner);
            CL_EXPECT(one >= 0 && two >= 0 && leader == one && partner == two,
                      "(e) with the five disabled a new game starts with %d and %d, expected charlooks.one %d and charlooks.two %d", leader, partner,
                      one, two);
            for (int c = 0; c < NUM_CHARACTERS; c++) {
                CL_EXPECT(ModChar_IsDisabled(c), "(e) character %d is not disabled by charlooks.cast", c);
            }
            CharLooks_StartRun(CL_RUN_CAST, leader >= 0 ? leader : one, partner >= 0 ? partner : two);
            sClOwnCount = 0;
            return TRUE;
        }
        case CL_RUN_CAST: {
            /* (e) disabling every character: the documented error, and the game keeps a character */
            bool32 anyOn = FALSE;
            Check_StopGame();
            ModConsole_Clear();
            Check_ApplyOnly(CL_NONE_ID);
            for (int r = 0; r < ModChar_GetCount(); r++) {
                anyOn |= !ModChar_IsDisabled(r);
            }
            CL_EXPECT(ModConsole_Has(CL_MSG_DISABLE_ALL), "(e) disabling every character does not give the documented error (\"" CL_MSG_DISABLE_ALL "\")");
            CL_EXPECT(anyOn, "(e) a folder disabled every character and the game has none left");

            /* a reset without the fixtures: the game's content as it was */
            CharLooks_RemoveFiles();
            ModConsole_Clear();
            Check_ApplyOnly(NULL);
            {
                const int sonic = CHARACTER_SONIC, tails = ModChar_Find("tails");
                int idleSlot = ModChar_FindSlot("idle"), file = SpriteStore_FindFile("sprites/sonic/idle/1");
                s16 a;
                u16 v;
                bool32 noneOff = TRUE;
                for (int c = 0; c < NUM_CHARACTERS; c++) {
                    noneOff &= !ModChar_IsDisabled(c);
                }
                CL_EXPECT(ModChar_GetCount() == NUM_CHARACTERS && ModChar_Find("charlooks.hero") < 0 && ModChar_Find("charlooks.one") < 0
                              && ModChar_Find("charlooks.borrow") < 0 && noneOff,
                          "after a reset without the fixtures: %d characters, or a fixture's character or disabling is left", ModChar_GetCount());
                CL_EXPECT(idleSlot >= 0 && ModChar_SlotAnim(sonic, idleSlot, &a, &v) && a == SpriteStore_FindAnim("sonic.idle"),
                          "after a reset without the fixtures Sonic's idle is not sonic.idle");
                CL_EXPECT(file >= 0 && SpriteStore_FileMod(file) == NULL, "after a reset without the fixtures Sonic's first idle pose is still the fixture's");
                CL_EXPECT(ModChar_SoundCueForPair(sonic, tails, TRUE, MOD_SND_JUMP, SE_JUMP) != ModAudio_FindCueByRomIndex(SE_SPRING),
                          "after a reset without the fixtures Tails' team-up sound with Sonic is still the fixture's");
                CL_EXPECT(SpriteStore_FindAnim("charlooks.folk.spin") < 0 && ModChar_FindSlot("twirl") < 0,
                          "after a reset without the fixtures the fixture's animations or slots are left");
                CL_EXPECT(ModConsole_ErrorCount() == 0, "%d errors in the console after a reset without the fixtures", ModConsole_ErrorCount());
            }
            return FALSE;
        }
    }
    return FALSE;
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessCharLooksStep(int frame, u16 *outKeys)
{
    Player *p = &gPlayers[PLAYER_1];
    bool32 control;

    if (frame == 0) {
        sClOk = TRUE;
        sClRun = -1;
        ModLoader_SnapshotEnabled(&sClSaved);
        Check_StopGame();
        CharLooks_NextRun();
        if (!sClOk) {
            CharLooks_Restore();
            return 0;
        }
        return -1;
    }

    sClT++;
    control = sClT > 150 && gInGameplayStage && !(p->moveState & MOVESTATE_IGNORE_INPUT);
    if (sClControl < 0 && control && !(p->moveState & MOVESTATE_IN_AIR)) {
        sClControl = sClT;
        CL_EXPECT(ModChar_GetPlayerChar(p) == sClRoster, "%s run: player 1 is character %d, expected %d", kClRunNames[sClRun], ModChar_GetPlayerChar(p),
                  sClRoster);
    }
    if (sClRun == CL_RUN_SONIC || sClRun == CL_RUN_TWIN) {
        /* the two runs are compared from the frame the player gets control: before it the stage
         * is loading and the player still holds what the run before left */
        int t = sClT - sClControl;
        ClTrace *tr;
        const Sprite2 *s = &p->spriteInfoBody->s;
        if (sClControl < 0) {
            if (sClT > 900) {
                CL_EXPECT(FALSE, "%s run: never got control of the player", kClRunNames[sClRun]);
                CharLooks_Restore();
                return 0;
            }
            return -1;
        }
        tr = &sClTrace[sClRun == CL_RUN_TWIN][t];
        *outKeys = CharLooks_TwinKeys(t);
        tr->x = p->qWorldX;
        tr->y = p->qWorldY;
        tr->anim = s->anim;
        tr->variant = s->variant;
        tr->pose = s->frameNum;
        if (t < 100 && s->anim == (u16)SpriteStore_FindAnim("sonic.idle")) {
            int n = CharLooks_CountColor(0x00, 0xC0, 0xA0);
            sClMaxPixels = MAX(sClMaxPixels, n);
            if (t == 40) {
                CharLooks_Dump("idle");
            }
        }
        if (t < CL_TWIN_FRAMES - 1) {
            return -1;
        }
    } else {
        if (sClT > 900) {
            CL_EXPECT(FALSE, "%s run: never got control of the player", kClRunNames[sClRun]);
            CharLooks_Restore();
            return 0;
        }
        if (sClControl < 0) {
            return -1;
        }
        if (sClOwnCount > 0) {
            CharLooks_CheckOwn(p);
        }
        switch (sClRun) {
            case CL_RUN_HERO:
                if (!CharLooks_HeroStep(p, outKeys)) {
                    return -1;
                }
                break;
            case CL_RUN_MONO:
                sClPhaseT++;
                *outKeys = (sClPhaseT >= 40 && sClPhaseT < 100) ? DPAD_RIGHT : 0;
                *outKeys |= (sClPhaseT >= 80 && sClPhaseT < 84) ? gStageData.buttonConfig.jump : 0;
                if (sClPhaseT == 30) {
                    sClMaxPixels = CharLooks_CountColor(0x80, 0x40, 0xF8);
                    CharLooks_Dump("idle");
                } else if (sClPhaseT == 70) {
                    CharLooks_Dump("run");
                } else if (sClPhaseT == 90) {
                    CharLooks_Dump("jump");
                }
                if (sClPhaseT < 130) {
                    return -1;
                }
                break;
            case CL_RUN_FOLK:
                if (!CharLooks_FolkStep(p, outKeys)) {
                    return -1;
                }
                break;
            case CL_RUN_BORROW:
                sClPhaseT++;
                if (sClPhaseT < 30) {
                    sClSeen |= (p->spriteInfoBody->s.anim == (u16)sClOwn[0]) ? CL_SEEN_IDLE : 0;
                } else if (sClPhaseT == 30) {
                    CharLooks_Dump("idle");
                    sClOwnCount = 0; /* from here it shows any of Sonic's poses: the air dash */
                }
                *outKeys = (sClPhaseT >= 40 && sClPhaseT < 44) ? gStageData.buttonConfig.jump : 0;
                *outKeys |= (sClPhaseT >= 56 && sClPhaseT < 60) ? gStageData.buttonConfig.jump : 0;
                sClSeen |= CharLooks_StateIs(p, "sonic.air_dash") ? CL_SEEN_AIRDASH : 0;
                if (sClPhaseT == 62) {
                    CharLooks_Dump("air_dash");
                }
                if (sClPhaseT < 110) {
                    return -1;
                }
                break;
            case CL_RUN_CAST:
                sClPhaseT++;
                if (sClPhaseT == 1) {
                    const Player *q = &gPlayers[PLAYER_2];
                    CL_EXPECT(gInGameplayStage && ModChar_GetPlayerChar(p) == ModChar_Find("charlooks.one")
                                  && ModChar_GetPlayerChar(q) == ModChar_Find("charlooks.two"),
                              "(e) the stage did not start with charlooks.one and charlooks.two (%d, %d)", ModChar_GetPlayerChar(p),
                              ModChar_GetPlayerChar(q));
                }
                *outKeys = (sClPhaseT >= 10) ? DPAD_RIGHT : 0;
                if (sClPhaseT == 40) {
                    CharLooks_Dump("stage");
                }
                if (sClPhaseT < 60) {
                    return -1;
                }
                break;
        }
    }

    /* the run is over: the next, or the end */
    *outKeys = 0;
    Check_StopGame();
    if (CharLooks_NextRun()) {
        return -1;
    }
    CharLooks_Restore();
    if (sClOk) {
        printf("[CHARLOOKS] PASS (a) own poses in every slot and on screen, glide included; (b) a move's slot and a misspelt slot "
               "refused; (c) no number in the game's character files; (d) complete files, template, replace and overwrite; (e) "
               "disabling, the starting team, a cast of two; (f) a character's folder, a Lua move's slots, a replaced pose of "
               "Sonic's; (g) Sonic's file under a new id moves and looks as Sonic; (h) one pair's sound; a clean reset\n");
    }
    return sClOk ? 1 : 0;
}

/*
 * HEADLESS_TEST_LIMITS=1 (check LIMITS, LIMITS_PLAN.md Section 2 item 7): the engine's lists are
 * sized by the content that loads, up to the 16-bit ceiling. The fixture is generated before the
 * check by scripts/assets/make_limits_fixture.py into tests/mods/limits_* (not committed, not
 * shipped): limits.main (300 characters with a team-up between every two, 200 Lua moves with their
 * own slots and sound events, 5,000 colour lists, 2,000 looks, 10,000 animations, 311 sound cues,
 * a font with codes above 255), limits.hook01 .. hook70 (70 folders hooking frame_update) and
 * limits.ceiling. Case by case:
 *  (a) every one works: 305 characters, 44,850 team-up entries, the moves, slots, sound events,
 *      lists, looks, animations and cues are there; in 1-1 limits.c300 (roster 304) leads
 *      limits.c299 (303), shows its own pose (limits.a10000, pixels), jumps with its team-up sound
 *      (limits.p9, from its entry for c299) and enters its bound move limits.m200 on attack, which
 *      shows the move's slot and sounds the move's event; every one of the 71 hooks on frame_update
 *      runs; the font finds codes above 255 and draws them.
 *  (b) limits.ceiling adds looks until one is refused (65,535) and limits.ceiling_anims adds
 *      animations until one is refused (32,767, the game's included): each refusal's message
 *      names the file (main.lua) and the ceiling.
 *  (c) at run time (the moves limits.m001 .. m003 run the fixture's phases): 1,000 Lua sprites (one
 *      in the 5,000th colour list and one in the 2,000th look, on screen), 1,000 timers, 300 mod
 *      sounds at once (the mixer's voice count, and the captured output of all 300 is 300 times one),
 *      20 game sounds held by handle, a burst of 300 audio_stop events in one frame; a destroyed
 *      sprite's, a stopped sound's and a cancelled timer's handle is refused, not reused.
 *  (d) no Kind A list grows after start (GrowList_FrozenAddAttempts unchanged by the play) and a
 *      deliberate add after start fails and is counted; GrowList_SelfTest passes.
 * The process's memory at the title screen (vanilla, before the fixture) is printed for
 * LIMITS_PLAN.md Section 3 item 3, and again with the fixture loaded. A reset without the fixtures
 * leaves the game's content as it was.
 */
#define LIM_MAIN_ID          "limits.main"
#define LIM_CEILING_ID       "limits.ceiling"
#define LIM_CEILING_ANIMS_ID "limits.ceiling_anims"
#define LIM_HOOK70_ID        "limits.hook70"
#define LIM_FIXTURES         "tests/mods"
#define LIM_HOOK_FOLDERS     70
#define LIM_HOOK70_DEPS      11
#define LIM_CONFLICTS        260
#define LIM_EXTRA_EVENTS     150
#define LIM_CHARACTERS       300
#define LIM_MOVES         200
#define LIM_COLOR_LISTS   5000
#define LIM_LOOKS         2000
#define LIM_ANIMATIONS    10000
#define LIM_SOUNDS        300
#define LIM_PAIR_ENTRIES  (LIM_CHARACTERS * (LIM_CHARACTERS - 1) / 2)
#define LIM_TITLE_FRAMES  120
#define LIM_LOOK_CEILING  65535 /* GROW_LIST_CEILING */
#define LIM_ANIM_CEILING  32767 /* GROW_LIST_CEILING_ANIMS */

#define LIM_EXPECT(cond, ...)                                                                                                              \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[LIMITS] FAIL: " __VA_ARGS__);                                                                                         \
            printf("\n");                                                                                                                  \
            sLimOk = FALSE;                                                                                                                \
        }                                                                                                                                  \
    } while (0)

enum {
    LIM_PHASE_TITLE, /* the title screen, for the memory report */
    LIM_PHASE_STAGE, /* 1-1 with limits.c300 and limits.c299 */
};

typedef struct {
    char id[256];
    bool8 enabled;
} LimSavedMod;

static bool32 sLimOk = TRUE;
static LimSavedMod *sLimSaved; /* the user's mods as they were: as many as the mods folder has */
static int sLimSavedCount;
static int sLimPhase;
static int sLimT;       /* frames since the phase started */
static int sLimControl; /* sLimT when the player got control, -1 before */
static int sLimLeader, sLimPartner;
static u32 sLimFrozenBefore; /* GrowList_FrozenAddAttempts() when the stage started */
static int sLimPosePixels, sLimListPixels, sLimLookPixels;
static bool8 sLimPairHeard, sLimMoveEntered, sLimMoveShown, sLimMoveSound;
static int sLimMaxSprites, sLimMaxVoices;
static u16 sLimStableColorId, sLimStableLookId;
static int sLimStableAnimId;
static const ColorList *sLimStableColorPtr;
static const Look *sLimStableLookPtr;
static SpriteStoreAnim sLimStableAnim;

/* libproc.h's, declared here: that header's sys/param.h defines MIN and MAX over global.h's */
extern int proc_pid_rusage(int pid, int flavor, rusage_info_t *buffer);

/* Resident memory of the process (what macOS counts as in RAM), its footprint, and the bytes malloc
 * has in use, printed for comparing builds (LIMITS_PLAN.md Section 3 item 3). */
static void Limits_ReportMemory(const char *when)
{
    struct rusage_info_v2 ri;
    memset(&ri, 0, sizeof(ri));
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V2, (rusage_info_t *)&ri) != 0) {
        printf("[LIMITS] memory %s: the process's resident memory cannot be read\n", when);
        return;
    }
    printf("[LIMITS] memory %s: resident %llu bytes, footprint %llu bytes, malloc in use %zu bytes\n", when, (unsigned long long)ri.ri_resident_size,
           (unsigned long long)ri.ri_phys_footprint, Check_MemoryInUse());
}

/* The fixture's folders in the mods folder: zz_limits_main, zz_limits_ceiling, zz_limits_hook_01 .. 70. */
static void Limits_HookDir(int n, char *src, size_t srcSize, char *dst, size_t dstSize)
{
    snprintf(src, srcSize, LIM_FIXTURES "/limits_hook_%02d", n);
    snprintf(dst, dstSize, "zz_limits_hook_%02d", n);
}

static void Limits_RemoveFiles(void)
{
    char src[128], dst[128];
    ModLoader_RemoveFixtureMod("zz_limits_main");
    ModLoader_RemoveFixtureMod("zz_limits_ceiling");
    ModLoader_RemoveFixtureMod("zz_limits_ceiling_anims");
    for (int n = 1; n <= LIM_HOOK_FOLDERS; n++) {
        Limits_HookDir(n, src, sizeof(src), dst, sizeof(dst));
        ModLoader_RemoveFixtureMod(dst);
    }
}

static bool32 Limits_InstallFiles(void)
{
    char src[128], dst[128];
    bool32 ok = ModLoader_InstallFixtureMod(LIM_FIXTURES "/limits_main", "zz_limits_main")
             && ModLoader_InstallFixtureMod(LIM_FIXTURES "/limits_ceiling", "zz_limits_ceiling")
             && ModLoader_InstallFixtureMod(LIM_FIXTURES "/limits_ceiling_anims", "zz_limits_ceiling_anims");
    for (int n = 1; ok && n <= LIM_HOOK_FOLDERS; n++) {
        Limits_HookDir(n, src, sizeof(src), dst, sizeof(dst));
        ok = ModLoader_InstallFixtureMod(src, dst);
    }
    return ok;
}

static bool32 Limits_IsFixture(const char *id) { return strncmp(id, "limits.", 7) == 0; }

/* Enables only `onlyId` (one of the ceiling fixtures), or limits.main and the 70 hook folders with
 * limits.main loaded first; then the mods load as at Reset Game. Returns how many are enabled. */
static int Limits_Apply(const char *onlyId)
{
    int on = 0, main = -1;
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 want;
            if (onlyId != NULL) {
                want = !m->missing && strcmp(m->id, onlyId) == 0;
            } else {
                want = !m->missing && Limits_IsFixture(m->id) && strcmp(m->id, LIM_CEILING_ID) != 0
                    && strcmp(m->id, LIM_CEILING_ANIMS_ID) != 0;
            }
            ModLoader_SetModEnabled(i, want);
            on += want ? 1 : 0;
            main = (strcmp(m->id, LIM_MAIN_ID) == 0) ? i : main;
        }
    }
    while (onlyId == NULL && main > 0 && ModLoader_MoveMod(main, -1)) {
        main--;
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    return on;
}

static void Limits_SaveUserMods(void)
{
    int count = ModLoader_GetModCount();
    free(sLimSaved);
    sLimSaved = (LimSavedMod *)calloc((size_t)(count > 0 ? count : 1), sizeof(LimSavedMod));
    sLimSavedCount = 0;
    for (int i = 0; sLimSaved != NULL && i < count; i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            snprintf(sLimSaved[sLimSavedCount].id, sizeof(sLimSaved[0].id), "%s", m->id);
            sLimSaved[sLimSavedCount++].enabled = m->enabled;
        }
    }
}

/* The fixtures out, the user's mods as they were, the fixtures' storage gone. */
static void Limits_Restore(void)
{
    char path[1024];
    Limits_RemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        for (int k = 0; m != NULL && k < sLimSavedCount; k++) {
            if (strcmp(m->id, sLimSaved[k].id) == 0) {
                ModLoader_SetModEnabled(i, sLimSaved[k].enabled);
            }
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" LIM_MAIN_ID ".json");
    remove(path);
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" LIM_CEILING_ID ".json");
    remove(path);
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" LIM_CEILING_ANIMS_ID ".json");
    remove(path);
    Platform_BuildPrefFilePath(path, sizeof(path), "mod_data/" LIM_HOOK70_ID ".json");
    remove(path);
    free(sLimSaved);
    sLimSaved = NULL;
    sLimSavedCount = 0;
}

static JsonValue *Limits_Storage(const char *modId)
{
    char rel[256], path[1024];
    snprintf(rel, sizeof(rel), "mod_data/%s.json", modId);
    Platform_BuildPrefFilePath(path, sizeof(path), rel);
    return Json_ParseFile(path);
}

/* Every key must be true in limits.main's storage; a refusal the fixture kept is shown. */
static void Limits_ExpectTrue(const char *what, const char *const *keys, int count)
{
    static const char *const kErrors[] = { "err_cues", "err_colors", "err_looks", "err_anims",
                                           "err_moves", "err_chars", "err_font", "err_events" };
    JsonValue *root = Limits_Storage(LIM_MAIN_ID);
    LIM_EXPECT(root != NULL, "%s: limits.main wrote nothing to its storage", what);
    for (int i = 0; root != NULL && i < count; i++) {
        const JsonValue *v = Json_Get(root, keys[i]);
        LIM_EXPECT(v != NULL && v->type == JSON_BOOL && v->boolVal, "%s: %s is %s (tests/mods/limits_main/main.lua)", what, keys[i],
                   v == NULL ? "missing" : "false");
    }
    for (size_t i = 0; root != NULL && i < ARRAY_COUNT(kErrors); i++) {
        const char *msg = Json_GetString(root, kErrors[i], "");
        LIM_EXPECT(msg[0] == '\0', "%s: the fixture's content was refused: %s", what, msg);
    }
    Json_Free(root);
}

/* (b) one past the ceiling: refused, the message names the file and the ceiling. */
static void Limits_Ceiling(void)
{
    JsonValue *root;
    int looks, anims;
    const char *looksErr, *animsErr;
    LIM_EXPECT(Limits_Apply(LIM_CEILING_ID) == 1, "(b) limits.ceiling is not in the mods folder");
    root = Limits_Storage(LIM_CEILING_ID);
    LIM_EXPECT(root != NULL, "(b) limits.ceiling wrote nothing to its storage");
    looks = (int)Json_GetNumber(root, "looks_added", -1);
    looksErr = Json_GetString(root, "looks_err", "");
    printf("[LIMITS] (b) %d looks added, then: %s\n", looks, looksErr);
    /* the looks of every folder count: vanilla has a few, so the refusal comes a little before 65,535 added */
    LIM_EXPECT(looks > LIM_LOOK_CEILING - 1000 && looks <= LIM_LOOK_CEILING, "(b) the looks were refused after %d, not at the ceiling %d", looks,
               LIM_LOOK_CEILING);
    LIM_EXPECT(strstr(looksErr, "main.lua") != NULL && (strstr(looksErr, "65535") != NULL || strstr(looksErr, "65,535") != NULL),
               "(b) the refusal of one look too many does not name main.lua and the ceiling 65,535: %s", looksErr[0] ? looksErr : "(none)");
    if (looks > 0) {
        char last[64], next[64];
        snprintf(last, sizeof(last), "limits_ceiling.l%05d", looks);
        snprintf(next, sizeof(next), "limits_ceiling.l%05d", looks + 1);
        LIM_EXPECT(Look_Find(last) != LOOK_NONE && Look_Find(next) == LOOK_NONE,
                   "(b) the last look added is not there, or the refused one is");
    }
    Json_Free(root);

    LIM_EXPECT(Limits_Apply(LIM_CEILING_ANIMS_ID) == 1, "(b) limits.ceiling_anims is not in the mods folder");
    root = Limits_Storage(LIM_CEILING_ANIMS_ID);
    LIM_EXPECT(root != NULL, "(b) limits.ceiling_anims wrote nothing to its storage");
    anims = (int)Json_GetNumber(root, "anims_added", -1);
    animsErr = Json_GetString(root, "anims_err", "");
    printf("[LIMITS] (b) %d animations added, then: %s\n", anims, animsErr);
    /* the game's 1,524 animations count */
    LIM_EXPECT(anims > LIM_ANIM_CEILING - 2000 && anims <= LIM_ANIM_CEILING - 1524, "(b) the animations were refused after %d, not at the ceiling %d",
               anims, LIM_ANIM_CEILING);
    LIM_EXPECT(strstr(animsErr, "main.lua") != NULL && (strstr(animsErr, "32767") != NULL || strstr(animsErr, "32,767") != NULL),
               "(b) the refusal of one animation too many does not name main.lua and the ceiling 32,767: %s", animsErr[0] ? animsErr : "(none)");
    if (anims > 0) {
        char last[64], next[64];
        snprintf(last, sizeof(last), "limits_ceiling_anims.a%05d", anims);
        snprintf(next, sizeof(next), "limits_ceiling_anims.a%05d", anims + 1);
        LIM_EXPECT(SpriteStore_FindAnim(last) >= 0 && SpriteStore_FindAnim(next) < 0, "(b) the last animation added is not there, or the refused one is");
    }
    Json_Free(root);
}

/* (a) what loaded: every kind of content past its old cap. */
static void Limits_Begin(void)
{
    static const char *const kLoaded[] = { "loaded", "cues_added", "colors_added", "looks_added", "anims_added", "moves_added", "chars_added",
                                           "many_effects_added", "sheet_added", "long_picture_added", "long_ids_added", "events_added",
                                           "font_loaded", "font_has_high", "font_width" };
    char id[64], err[256];
    int active = 0, on, hook70Deps = 0, hook70Idx;

    ModConsole_Clear();
    on = Limits_Apply(NULL);
    LIM_EXPECT(on == 1 + LIM_HOOK_FOLDERS, "%d of the fixture's %d folders are in the mods folder", on, 1 + LIM_HOOK_FOLDERS);
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL && Limits_IsFixture(m->id) && m->enabled) {
            int idx = ModLua_FindMod(m->id);
            active += (idx >= 0 && ModLua_IsModActive(idx)) ? 1 : 0;
            LIM_EXPECT(idx >= 0 && ModLua_IsModActive(idx), "(a) the folder %s did not load: %s", m->id, m->statusMsg);
            if (strcmp(m->id, LIM_HOOK70_ID) == 0) {
                hook70Deps = (int)m->dependencies.count;
            }
        }
    }
    hook70Idx = ModLua_FindMod(LIM_HOOK70_ID);
    LIM_EXPECT(hook70Deps == LIM_HOOK70_DEPS, "(a) limits.hook70 has %d dependencies, expected %d", hook70Deps, LIM_HOOK70_DEPS);
    LIM_EXPECT(hook70Idx > 64 && ModLua_IsModActive(hook70Idx), "(a) limits.hook70 Lua index is %d (expected > 64)", hook70Idx);
    LIM_EXPECT(active == 1 + LIM_HOOK_FOLDERS, "(a) %d of %d folders loaded", active, 1 + LIM_HOOK_FOLDERS);
    LIM_EXPECT(Content_ConflictCount() >= LIM_CONFLICTS, "(a) %d conflicts recorded, expected at least %d", Content_ConflictCount(),
               LIM_CONFLICTS);
    for (int i = 1; i <= LIM_EXTRA_EVENTS; i++) {
        snprintf(id, sizeof(id), "limits_ev_%d", i);
        LIM_EXPECT(ModLua_HasHooks(id), "(a) distinct event name %s did not register", id);
    }
    Limits_ExpectTrue("(a) loading", kLoaded, (int)ARRAY_COUNT(kLoaded));
    Limits_ReportMemory("with the fixture loaded");

    /* characters and their team-ups */
    LIM_EXPECT(ModChar_GetCount() == NUM_CHARACTERS + LIM_CHARACTERS, "(a) %d characters, expected %d", ModChar_GetCount(),
               NUM_CHARACTERS + LIM_CHARACTERS);
    sLimLeader = ModChar_Find("limits.c300");
    sLimPartner = ModChar_Find("limits.c299");
    LIM_EXPECT(sLimLeader == NUM_CHARACTERS + LIM_CHARACTERS - 1 && sLimPartner == sLimLeader - 1, "(a) limits.c300 is %d and limits.c299 %d",
               sLimLeader, sLimPartner);
    LIM_EXPECT(ModChar_InteractionCount() >= LIM_PAIR_ENTRIES, "(a) %d team-up entries, expected at least %d", ModChar_InteractionCount(),
               LIM_PAIR_ENTRIES);
    {
        static const int kPairs[][2] = { { 2, 1 }, { 300, 1 }, { 300, 299 }, { 150, 149 }, { 257, 256 }, { 299, 7 } };
        for (size_t k = 0; k < ARRAY_COUNT(kPairs); k++) {
            char a[32], b[32], cue[32];
            int ra, rb, want;
            snprintf(a, sizeof(a), "limits.c%03d", kPairs[k][0]);
            snprintf(b, sizeof(b), "limits.c%03d", kPairs[k][1]);
            snprintf(cue, sizeof(cue), "limits.p%d", kPairs[k][1] % 10);
            ra = ModChar_Find(a);
            rb = ModChar_Find(b);
            want = ModAudio_FindCue(cue);
            LIM_EXPECT(ra >= 0 && rb >= 0 && want != MOD_AUDIO_NO_CUE && ModChar_SoundCueForPair(ra, rb, FALSE, MOD_SND_JUMP, SE_JUMP) == want,
                       "(a) %s leading %s jumps with %d, not its team-up sound %s", a, b, ra >= 0 && rb >= 0 ? ModChar_SoundCueForPair(ra, rb, FALSE, MOD_SND_JUMP, SE_JUMP) : -1,
                       cue);
            /* written from the character's own side: the other way round is its `anyone` (Sonic's jump) */
            LIM_EXPECT(ra >= 0 && rb >= 0 && ModChar_SoundCueForPair(rb, ra, FALSE, MOD_SND_JUMP, SE_JUMP) == ModAudio_FindCueByRomIndex(SE_JUMP),
                       "(a) %s leading %s does not jump with Sonic's sound", b, a);
        }
    }

    /* moves, their slots and sound events */
    for (int i = 1; i <= LIM_MOVES; i++) {
        snprintf(id, sizeof(id), "limits.m%03d", i);
        LIM_EXPECT(ModPlayerState_CanResolve(id), "(a) the move %s is not there", id);
        snprintf(id, sizeof(id), "limits_slot%d", i);
        LIM_EXPECT(ModChar_FindSlot(id) >= 0, "(a) the slot %s is not there", id);
        snprintf(id, sizeof(id), "limits_ev%d", i);
        LIM_EXPECT(ModAudio_FindPlayerEvent(id) >= 0, "(a) the sound event %s is not there", id);
    }
    LIM_EXPECT(ModAudio_PlayerEventCount() >= MOD_SND_COUNT + LIM_MOVES, "(a) %d player sound events, expected at least %d", ModAudio_PlayerEventCount(),
               MOD_SND_COUNT + LIM_MOVES);

    /* colour lists, looks, animations, cues */
    for (int i = 1; i <= LIM_COLOR_LISTS; i++) {
        snprintf(id, sizeof(id), "limits.col%05d", i);
        LIM_EXPECT(Colors_Find(id) != COLORS_NONE, "(a) the colour list %s is not there", id);
    }
    for (int i = 1; i <= LIM_LOOKS; i++) {
        snprintf(id, sizeof(id), "limits.look%05d", i);
        LIM_EXPECT(Look_Find(id) != LOOK_NONE, "(a) the look %s is not there", id);
    }
    for (int i = 1; i <= LIM_ANIMATIONS; i++) {
        snprintf(id, sizeof(id), "limits.a%05d", i);
        LIM_EXPECT(SpriteStore_FindAnim(id) >= 0, "(a) the animation %s is not there", id);
    }
    LIM_EXPECT(SpriteStore_FindAnim("limits.a10000") > LIM_ANIMATIONS, "(a) limits.a10000 has the number %d", SpriteStore_FindAnim("limits.a10000"));
    for (int i = 1; i <= LIM_SOUNDS; i++) {
        snprintf(id, sizeof(id), "limits.s%03d", i);
        LIM_EXPECT(ModAudio_FindCue(id) != MOD_AUDIO_NO_CUE && ModAudio_CuePlayable(ModAudio_FindCue(id)), "(a) the cue %s is not there or silent", id);
    }

    /* (d) nothing is added once the game starts: the lists are frozen (except colour lists, looks,
     * and animations, which instead keep stable entry pointers across growth) */
    sLimStableColorId = Colors_Find("limits.col05000");
    sLimStableColorPtr = Colors_Get(sLimStableColorId);
    sLimStableLookId = Look_Find("limits.look02000");
    sLimStableLookPtr = Look_Get(sLimStableLookId);
    sLimStableAnimId = SpriteStore_FindAnim("limits.a10000");
    LIM_EXPECT(sLimStableColorPtr != NULL && sLimStableLookPtr != NULL
                   && sLimStableAnimId >= 0 && SpriteStore_GetAnim(sLimStableAnimId, &sLimStableAnim),
               "(d) could not record initial colour/look/animation pointers");
    LIM_EXPECT(ModLimits_Frozen(), "(d) the content lists are not frozen once the game starts");
    LIM_EXPECT(GrowList_SelfTest(err, sizeof(err)), "(d) GrowList_SelfTest: %s", err);
    LIM_EXPECT(ModConsole_ErrorCount() == 0, "%d errors in the mod console after loading the fixture", ModConsole_ErrorCount());
}

/* (c) 300 mod sounds at once, all heard: the captured output of 300 in-phase copies is 300 times
 * one (with 32 voices it would be 32 times). Run with nothing of the game playing. */
static void Limits_SoundsAllHeard(void)
{
    ModAudioPlayOpts opts;
    int cues[LIM_SOUNDS];
    float one, all;
    char id[32];
    ModAudio_DefaultPlayOpts(&opts);
    opts.volume = 0.003f;
    for (int i = 0; i < LIM_SOUNDS; i++) {
        snprintf(id, sizeof(id), "limits.s%03d", i + 1);
        cues[i] = ModAudio_FindCue(id);
    }
    R4_Quiet();
    ModAudio_Play(cues[0], &opts);
    R4_Capture(20);
    one = R4_Rms(0, (int)(sR4Count / 2), 0);
    R4_Quiet();
    for (int i = 0; i < LIM_SOUNDS; i++) {
        ModAudio_Play(cues[i], &opts);
    }
    LIM_EXPECT(ModAudio_VoiceCount() == LIM_SOUNDS, "(c) %d mod sounds at once, expected %d", ModAudio_VoiceCount(), LIM_SOUNDS);
    R4_Capture(20);
    all = R4_Rms(0, (int)(sR4Count / 2), 0);
    LIM_EXPECT(ModAudio_VoiceCount() == LIM_SOUNDS, "(c) %d of the %d mod sounds still play after 20 frames", ModAudio_VoiceCount(), LIM_SOUNDS);
    printf("[LIMITS] (c) one sound's level %.6f, %d at once %.6f (%.1f times)\n", one, LIM_SOUNDS, all, one > 0.0f ? all / one : 0.0f);
    LIM_EXPECT(one > 1e-5f && R4_Near(all, one * LIM_SOUNDS, 0.02f), "(c) %d sounds at once are %.1f times one, not %d: not all are heard", LIM_SOUNDS,
               one > 0.0f ? all / one : 0.0f, LIM_SOUNDS);
    R4_Quiet();
}

/* The checks once the stage run is over; then the fixtures go. */
static void Limits_End(void)
{
    static const char *const kRun[] = { "move_entered", "move_sound", "sprites_spawned", "sounds_started", "game_handles_started", "timers_all_fired",
                                         "sounds_all_playing", "game_handles_all_held", "sprites_all_valid", "sprites_all_destroyed",
                                         "sprite_stale_refused", "sound_stale_refused", "timer_stale_refused", "sprite_underwater_roundtrip",
                                         "late_add_refused", "late_on_refused", "burst_all_delivered", "hooks_all_ran",
                                         "hook70_imported", "font_drawn" };
    char err[256] = "";
    JsonValue *root;
    u32 attempts;

    /* (a) the stage run */
    LIM_EXPECT(sLimPosePixels > 200, "(a) limits.c300's own pose (limits.a10000) is not on screen (%d pixels of its colour)", sLimPosePixels);
    LIM_EXPECT(sLimPairHeard, "(a) limits.c300 leading limits.c299 did not jump with its team-up sound limits.p9");
    LIM_EXPECT(sLimMoveEntered, "(a) attack did not enter limits.c300's bound move limits.m200");
    LIM_EXPECT(sLimMoveShown, "(a) limits.m200 did not show its slot limits_slot200 (limits.a09999)");
    LIM_EXPECT(sLimMoveSound, "(a) limits.m200's sound event limits_ev200 did not sound limits.short");
    /* (c) */
    LIM_EXPECT(sLimMaxSprites >= 1000, "(c) at most %d Lua sprites at once, expected 1,000", sLimMaxSprites);
    LIM_EXPECT(sLimMaxVoices >= LIM_SOUNDS, "(c) at most %d mod sounds at once in the stage, expected %d", sLimMaxVoices, LIM_SOUNDS);
    LIM_EXPECT(sLimListPixels > 100, "(c) the sprite in the 5,000th colour list is not on screen in its colours (%d pixels)", sLimListPixels);
    LIM_EXPECT(sLimLookPixels > 100, "(c) the sprite in the 2,000th look is not on screen in its colour (%d pixels)", sLimLookPixels);
    Limits_ExpectTrue("(a)/(c) the run", kRun, (int)ARRAY_COUNT(kRun));
    root = Limits_Storage(LIM_MAIN_ID);
    printf("[LIMITS] (a) %d of %d hook folders ran, %d conflicts; (c) %d audio_stop events in the burst\n",
           (int)Json_GetNumber(root, "hooks_ran", -1), LIM_HOOK_FOLDERS, Content_ConflictCount(),
           (int)Json_GetNumber(root, "burst_count", -1));
    Json_Free(root);

    root = Limits_Storage(LIM_HOOK70_ID);
    LIM_EXPECT(root != NULL, "(a) limits.hook70 (index > 64) wrote nothing to its storage");
    if (root != NULL) {
        const JsonValue *vRan = Json_Get(root, "hook70_ran");
        const JsonValue *vImp = Json_Get(root, "hook70_import_ok");
        const JsonValue *vRead = Json_Get(root, "hook70_readback");
        LIM_EXPECT(vRan != NULL && vRan->type == JSON_BOOL && vRan->boolVal, "(a) limits.hook70 storage hook70_ran failed");
        LIM_EXPECT(vImp != NULL && vImp->type == JSON_BOOL && vImp->boolVal, "(a) limits.hook70 import from limits.main failed");
        LIM_EXPECT(vRead != NULL && vRead->type == JSON_BOOL && vRead->boolVal, "(a) limits.hook70 storage readback failed");
        Json_Free(root);
    }

    /* (d) no Kind A list grew while the game ran; a deliberate add after start fails and is counted */
    attempts = GrowList_FrozenAddAttempts();
    LIM_EXPECT(attempts == sLimFrozenBefore, "(d) %u adds to a frozen list while the game ran", (unsigned)(attempts - sLimFrozenBefore));
    LIM_EXPECT(ModAudio_AddPlayerEvent("limits_late", NULL, err, sizeof(err)) < 0, "(d) a player sound event was added after the game started");
    LIM_EXPECT(GrowList_FrozenAddAttempts() == attempts + 1, "(d) the add after start was not refused by its frozen list (%s)", err);
    LIM_EXPECT(ModAudio_FindPlayerEvent("limits_late") < 0, "(d) the player sound event added after start is there");

    /* (d) colour lists, looks, and animations keep stable entry pointers across growth */
    {
        SpriteStoreAnim animAfter;
        const SpriteTables *tables = SpriteStore_Tables();
        LIM_EXPECT(Colors_Get(sLimStableColorId) == sLimStableColorPtr, "(d) colour list pointer moved during play");
        LIM_EXPECT(Look_Get(sLimStableLookId) == sLimStableLookPtr, "(d) look pointer moved during play");
        LIM_EXPECT(SpriteStore_GetAnim(sLimStableAnimId, &animAfter) && animAfter.variants == sLimStableAnim.variants
                       && animAfter.frames == sLimStableAnim.frames && animAfter.frameFiles == sLimStableAnim.frameFiles
                       && tables->animations[sLimStableAnimId] == sLimStableAnim.variants
                       && tables->frames[sLimStableAnimId] == sLimStableAnim.frames,
                   "(d) animation pointers moved during play");
        for (int i = 0; i < 4500; i++) {
            u32 rgba[2] = { RGBA(0, 0, 0, 255), RGBA(255, 255, 255, 255) };
            char cname[32];
            snprintf(cname, sizeof(cname), "limits.grow_c_%d", i);
            Colors_Set(cname, rgba, NULL, 2, LIM_MAIN_ID);
        }
        for (int i = 0; i < 2500; i++) {
            Look_Create(LIM_MAIN_ID);
        }
        LIM_EXPECT(SpriteStore_NewBlock(5000) >= 0, "(d) could not grow animation store to verify pointer stability");
        tables = SpriteStore_Tables();
        LIM_EXPECT(Colors_Get(sLimStableColorId) == sLimStableColorPtr, "(d) colour list pointer moved on GrowList reallocation");
        LIM_EXPECT(Look_Get(sLimStableLookId) == sLimStableLookPtr, "(d) look pointer moved on GrowList reallocation");
        LIM_EXPECT(SpriteStore_GetAnim(sLimStableAnimId, &animAfter) && animAfter.variants == sLimStableAnim.variants
                       && animAfter.frames == sLimStableAnim.frames && animAfter.frameFiles == sLimStableAnim.frameFiles
                       && tables->animations[sLimStableAnimId] == sLimStableAnim.variants
                       && tables->frames[sLimStableAnimId] == sLimStableAnim.frames,
                   "(d) animation pointers moved on GrowList reallocation");
    }

    /* (c) the 300 sounds heard */
    Check_StopGame();
    Limits_SoundsAllHeard();

    /* a reset without the fixtures: the game's content as it was */
    Limits_Restore();
    LIM_EXPECT(ModChar_GetCount() == NUM_CHARACTERS && ModChar_Find("limits.c001") < 0 && SpriteStore_FindAnim("limits.a00001") < 0
                   && Colors_Find("limits.col00001") == COLORS_NONE && Look_Find("limits.look00001") == LOOK_NONE
                   && ModAudio_FindCue("limits.s001") == MOD_AUDIO_NO_CUE && !ModPlayerState_CanResolve("limits.m001")
                   && ModAudio_FindPlayerEvent("limits_ev1") < 0 && ModChar_FindSlot("limits_slot1") < 0,
               "after a reset without the fixtures some of their content is left");
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessLimitsStep(int frame, u16 *outKeys)
{
    Player *p = &gPlayers[PLAYER_1];
    int t;

    if (frame == 0) {
        sLimOk = TRUE;
        sLimLeader = sLimPartner = -1;
        sLimPosePixels = sLimListPixels = sLimLookPixels = 0;
        sLimPairHeard = sLimMoveEntered = sLimMoveShown = sLimMoveSound = FALSE;
        sLimMaxSprites = sLimMaxVoices = 0;
        Limits_SaveUserMods();
        Check_StopGame();
        SetDefaultDisplaySettings();
        CreateTitleScreen(1);
        sLimPhase = LIM_PHASE_TITLE;
        sLimT = 0;
        return -1;
    }
    sLimT++;

    if (sLimPhase == LIM_PHASE_TITLE) {
        const char *screen;
        if (sLimT < LIM_TITLE_FRAMES) {
            return -1;
        }
        screen = ModEvent_CurrentScreen();
        LIM_EXPECT(screen != NULL && strcmp(screen, "title") == 0, "the title screen did not come (the screen is %s)", screen ? screen : "none");
        Limits_ReportMemory("at the title screen (before the fixture)");

        if (!Limits_InstallFiles()) {
            LIM_EXPECT(FALSE, "could not install the fixtures from " LIM_FIXTURES "/limits_* (scripts/run_checks.sh makes them with "
                              "scripts/assets/make_limits_fixture.py; run from the repository root)");
            Limits_Restore();
            return 0;
        }
        Limits_Ceiling();
        Limits_Begin();
        if (sLimLeader < 0 || sLimPartner < 0) {
            Limits_Restore();
            return 0;
        }
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f, (u16)sLimLeader, (u16)sLimPartner);
        ModChar_SetPlayerChar(PLAYER_1, sLimLeader);
        ModChar_SetPlayerChar(PLAYER_2, sLimPartner);
        gPseudoRandom = 0x5A3C3;
        sLimFrozenBefore = GrowList_FrozenAddAttempts();
        sLimPhase = LIM_PHASE_STAGE;
        sLimT = 0;
        sLimControl = -1;
        return -1;
    }

    /* the stage */
    if (sLimControl < 0) {
        if (sLimT > 150 && gInGameplayStage && !(p->moveState & MOVESTATE_IGNORE_INPUT) && !(p->moveState & MOVESTATE_IN_AIR)) {
            sLimControl = sLimT;
            LIM_EXPECT(ModChar_GetPlayerChar(p) == sLimLeader && ModChar_GetPlayerChar(&gPlayers[PLAYER_2]) == sLimPartner,
                       "(a) the players are characters %d and %d, expected limits.c300 (%d) and limits.c299 (%d)", ModChar_GetPlayerChar(p),
                       ModChar_GetPlayerChar(&gPlayers[PLAYER_2]), sLimLeader, sLimPartner);
        } else if (sLimT > 900) {
            LIM_EXPECT(FALSE, "never got control of the player in 1-1");
            Limits_Restore();
            return 0;
        }
        return -1;
    }
    t = sLimT - sLimControl;
    *outKeys = 0;
    {
        ModSpriteStats st;
        ModSprite_GetStats(&st);
        sLimMaxSprites = MAX(sLimMaxSprites, st.activeInstances);
        sLimMaxVoices = MAX(sLimMaxVoices, ModAudio_VoiceCount());
    }

    if (t == 30) { /* standing: its own pose */
        if (p->spriteInfoBody->s.anim == (u16)SpriteStore_FindAnim("limits.a10000")) {
            sLimPosePixels = CharLooks_CountColor(0xF8, 0x20, 0xC8);
        }
        if (sHeadlessDumpDir != NULL) {
            DumpHeadlessNamedPng("limits_idle.png");
        }
    } else if (t >= 40 && t < 44) { /* the jump: the team-up's sound */
        *outKeys = gStageData.buttonConfig.jump;
    } else if (t >= 100 && t < 104) { /* attack: the bound move */
        *outKeys = gStageData.buttonConfig.attack;
    } else if (t == 140) {
        ModPlayerState_Enter(p, "limits.m001");
    } else if (t == 145) {
        sLimListPixels = CharLooks_CountColor(0x10, 0xF8, 0x10);
        sLimLookPixels = CharLooks_CountColor(0xF8, 0x10, 0x10);
        if (sHeadlessDumpDir != NULL) {
            DumpHeadlessNamedPng("limits_sprites.png");
        }
    } else if (t == 160) {
        ModPlayerState_Enter(p, "limits.m002");
    } else if (t == 165) {
        ModSpriteStats st;
        int left = 0;
        char id[32];
        ModSprite_GetStats(&st);
        for (int i = 1; i <= LIM_SOUNDS; i++) {
            snprintf(id, sizeof(id), "limits.s%03d", i);
            left += ModAudio_InstanceCount(ModAudio_FindCue(id));
        }
        LIM_EXPECT(st.activeInstances == 0, "(c) %d Lua sprites left after the fixture destroyed them all", st.activeInstances);
        LIM_EXPECT(left == 0, "(c) %d of the 300 sounds still play after the fixture stopped them", left);
    } else if (t == 175) {
        ModPlayerState_Enter(p, "limits.m003");
    }
    if (t >= 40 && t < 90 && ModAudio_InstanceCount(ModAudio_FindCue("limits.p9")) > 0) {
        sLimPairHeard = TRUE;
    }
    if (t >= 100 && t < 135) {
        const char *state = ModPlayerState_ActiveName(p);
        sLimMoveEntered |= (state != NULL && strcmp(state, "limits.m200") == 0);
        sLimMoveShown |= (p->spriteInfoBody->s.anim == (u16)SpriteStore_FindAnim("limits.a09999"));
        sLimMoveSound |= (ModAudio_InstanceCount(ModAudio_FindCue("limits.short")) > 0);
    }
    if (t < 180) {
        return -1;
    }

    *outKeys = 0;
    Limits_End();
    if (sLimOk) {
        printf("[LIMITS] PASS (a) 305 characters with 44,850 team-up entries (one played with its own pose, team-up sound and bound move), "
               "200 moves, 5,000 colour lists, 2,000 looks, 10,000 animations, 71 hooks on one event, a font past code 255; (b) the "
               "ceilings 65,535 and 32,767 refuse with the file named; (c) 1,000 sprites, 1,000 timers, 300 sounds heard at once, 20 "
               "game sounds by handle, a burst of 300 events, stale handles refused; (d) nothing grows after start; a clean reset\n");
    }
    return sLimOk ? 1 : 0;
}

/*
 * HEADLESS_TEST_CHARBOXES=1 (check CHARBOXES, CHARACTER_LUA_PLAN.md Step 3C2 item 12): collision
 * boxes of every size, per pose and per move; hurt and attack boxes; the box view. Fixtures:
 * tests/mods/charboxes (charboxes.main; its pictures from scripts/assets/make_charboxes_fixture.py)
 * and tests/mods/charboxes_taller (charboxes.taller: its characters/sonic.lua is written by this
 * check from data/lua/characters/sonic.lua with the standing height changed). scripts/run_checks.sh
 * runs it with HEADLESS_SHOW_BOXES=1 and frames dumped to build/checks/<binary>/charboxes_frames (for
 * looking at), then the frame tour.
 *
 * Every measurement is a box edge against the terrain or an object, compared with vanilla Sonic's
 * at the same place (the same relation must hold for any box): the bottom of the box on a floor, its
 * top at a ceiling, its side at a wall.
 *
 * The places (spots) are found when the check starts, by reading the stage's collision through the
 * engine (sub_801EE64, solid pixels only: one-way floors are left out; a floor or ceiling is one on
 * both layers). The levels are searched in order, 1-1 (Route 99) first, and the first level with
 * every spot is played (the console and the log name the level and each spot's place):
 *   flat        a floor flat 48 px each side, 120 px of air above it (landing, objects, poses)
 *   ceiling     a flat floor and a flat ceiling 44..72 px above it, 16 px each side (jumps, gravity)
 *   wall        a flat floor 48 px long ending at a vertical face at least 40 px high, 48 px of air
 *   slope       a floor rising to the right 16..32 px over 64 px, 48 px of air above
 *   low         a flat floor going under a ceiling 18..34 px above it for 40 px, from 64 px of open
 *               floor (the crawl)
 *   gap         a hole 16..56 px wide in a flat floor, 48 px deep, 80 px of floor each side (big)
 *   step        a face 48..76 px high on a flat floor, 100 px of approach (big)
 *   wall_big    a face at least 96 px high, 100 px of approach with 100 px of air (big)
 *   slope_big   a floor rising to the right 16..48 px over 96 px with 96 px of air (big)
 *   flat_big    a floor flat 60 px each side with 100 px of air (big, glide, partner)
 *   flat_huge   a floor flat 140 px each side with 250 px of air (huge)
 *   wall_huge   a face at least 140 px high after 220 px of floor with 250 px of air (huge)
 *   ring        a ring of the stage's ring layout with 96 px of air above it
 *   loop        found by vanilla Sonic running the level from its start (right, spin dash when
 *               slow): the place 40+ frames before he first runs upside down
 * Objects are put on the flat spot from fake map entries (spring, spikes, item box, ramp, grind
 * rail, seesaw, bridge, air bubbles; the bubbles under a water range the check sets). The partner
 * is kept out of the way (except in case i), and the players are kept invulnerable to the stage's
 * own enemies.
 *
 * Case by case:
 *  (a) charboxes.taller's characters/sonic.lua (standing 12 x 34): Sonic's box is 12 x 34 and lands
 *      with its bottom on the floor, with no rebuild. The frame tour (run after this check by
 *      scripts/run_checks.sh, and check TOUR) is byte-identical.
 *  (b) charboxes.short (12 x 22, curled 12 x 14) and charboxes.tall (12 x 36, curled 12 x 24), as
 *      vanilla Sonic: landing on flat ground and on a slope, walking up the slope, rolling (curled
 *      and back, the feet kept), jumping (curled) and launched (standing) into a ceiling, walking
 *      and rolling into a wall, and the same with gravity switched on the ceiling spot.
 *  (c) charboxes.big (64 x 80): walks over the gap, is stopped by wall_big and by the step, runs up
 *      slope_big and round the loop; charboxes.huge (200 x 240) lands, walks, jumps and lands on
 *      flat_huge and is stopped by wall_huge. No frame of either has terrain inside its box above
 *      its step depth.
 *  (d) charboxes.crawler (move charboxes.walk, entered from here): its crawl pose (24 x 14) passes
 *      under the low spot that stops its standing box; back to the standing pose under it, the
 *      standing box waits (player.collision reports it) and comes back once out; its wide pose
 *      (40 x 28) stops 14 px sooner at the wall; charboxes.short.ball (another character's, naming
 *      "curled") gives the crawler's own curled box; its own steps.lua gives 20 x 30 then 16 x 20.
 *  (e) short and tall, as vanilla Sonic: dropped onto a ring, spring, spikes, item box, ramp, grind
 *      rail, seesaw and bridge, the bottom of the box where each makes contact; held over the air
 *      bubbles, the bottom where the bubble is taken; skidding, the dust at the feet.
 *  (f) charboxes.tall (Amy's animations) is hit by an attack 4 px above vanilla Amy's hurtbox;
 *      charboxes.short (Sonic's) is not hit by one that just touches the top of vanilla Sonic's;
 *      charboxes.tall_fixed (boxes_follow_collision = false) has Amy's hurtbox as written; the
 *      crawler's own animation's boxes are as written; its 300 px attack box hits an enemy there.
 *  (g) short's borrowed poses stand on the ground as Sonic's do on him (picture bottom); the
 *      glider's own glide pose (no origin) sits on its own glide box. Frames dumped.
 *  (h) charboxes.crawl_shape's player:set_collision("crawl") keeps the feet and player.collision
 *      reports it; Knuckles' glide on charboxes.glider uses its glide shape (20 x 20), never
 *      Knuckles' 12 x 12; charboxes.noglide (the move, no glide shape) is refused with the message.
 *  (i) charboxes.short leads, charboxes.tall follows: both with the bottom of the box on the floor.
 *  (j) an odd size loads, rounded up, with a warning; a size and a box edge past the limit, an
 *      unknown shape name and the old names (hitbox, player:hitbox) are refused with the messages.
 *  (k) with the box view on, the short character's collision box, test points and hurtbox are in
 *      the dumped frame's pixels where this check computes them.
 * Then a reset without the fixtures leaves the game's content as it was.
 */

/* The documented texts (mod_lua_content.c, mod_lua_api_ext.c: Agent L; sprite_store.c: Agent S). The
 * whole message of a refusal comes from the fixture's storage. */
#define CB_MSG_ODD           "is odd; rounded up to 14"
#define CB_MSG_SIZE          "is past the limit: a size is 2 to 1024 pixels"
#define CB_MSG_SHAPE         "collision: there is no shape called 'crouch_low'"
#define CB_MSG_EDGE          "\"hurtbox\" left -1025 is past its limit, -1024..1024"
#define CB_MSG_ANIM_SIZE     "\"collision\" width 2000 is past its limit, 2..1024"
#define CB_MSG_OLDNAME       "\"hitbox\" is no longer read: the hurtbox (box 0) is \"hurtbox\", the attack box (box 1) \"attack\""
#define CB_MSG_PLAYER_HITBOX "player:hitbox(n) was removed: use player:box(\"hurtbox\"), player:box(\"attack\") or player:box(n)"
#define CB_MSG_SPRITE_OFFSET "player.sprite_offset_x was removed: the collision box is player.collision"
#define CB_MSG_NOGLIDE_SHAPE "collision.glide"
#define CB_MSG_NOGLIDE_MOVE  "which the move knuckles.glide asks for"

#define CB_MAIN_ID    "charboxes.main"
#define CB_MAIN_DIR   "zz_charboxes"
#define CB_TALLER_ID  "charboxes.taller"
#define CB_TALLER_DIR "zz_charboxes_taller"
#define CB_TALLER_H   34 /* the standing height charboxes.taller gives Sonic */
#define CB_PHASE_MAX  900 /* frames a phase may take */

#define CB_EXPECT(cond, ...)                                                                                                               \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf("[CHARBOXES] FAIL: " __VA_ARGS__);                                                                                      \
            printf("\n");                                                                                                                  \
            sCbOk = FALSE;                                                                                                                 \
        }                                                                                                                                  \
    } while (0)

/* CharBoxes test uses TestSpawn_* helpers declared above. */
extern bool32 sub_8010184(Sprite *s, s32 offsetX, s32 offsetY, s16 hbIndex, Player *p);
extern void sub_800BBA0(Player *p);
extern const u8 *const gSpritePosData_rings[NUM_LEVEL_IDS];

static bool32 sCbOk = TRUE;
static u8 sCbLayer; /* the player's layer when the run got control: put back by CharBoxes_Put (a rail changes it) */
static ModEnabledSnapshot sCbSaved;

/* ---- the stage's terrain, read through the engine ---- */

/* A solid pixel on one layer (one-way floors left out); outside the stage is solid. */
static bool32 CharBoxes_SolidIn(s32 x, s32 y, u32 layer)
{
    u8 rot = 0;
    s32 h;
    if (gRefCollision == NULL || x < 0 || y < 0 || x >= (s32)gRefCollision->pxWidth || y >= (s32)gRefCollision->pxHeight) {
        return TRUE;
    }
    h = SA2_LABEL(sub_801EE64)(y, x, (s32)(layer | 0x80), &rot);
    if (h == 0) {
        return FALSE;
    }
    if (h >= 8 || h <= -8) {
        return TRUE;
    }
    /* h > 0: the rows h..7 of the cell are solid (its top h rows are air); h < 0: its top -h rows.
     * This is how the engine's probes read it (POS__RES_IF in terrain_collision.c), and a flipped
     * cell turns h into h - 8 (sub_801EE64). */
    return (h > 0) ? ((y & 7) >= h) : ((y & 7) < -h);
}

/* The finders read both layers, unless sCbOneLayer names one (a spot the player is put on that layer for). */
static s32 sCbOneLayer = -1;
/* Something in the way on either layer. */
static bool32 CharBoxes_Solid(s32 x, s32 y)
{
    return (sCbOneLayer >= 0) ? CharBoxes_SolidIn(x, y, (u32)sCbOneLayer) : (CharBoxes_SolidIn(x, y, 0) || CharBoxes_SolidIn(x, y, 1));
}
/* A floor or ceiling pixel on both layers (whichever layer the player is on). */
static bool32 CharBoxes_Hard(s32 x, s32 y)
{
    return (sCbOneLayer >= 0) ? CharBoxes_SolidIn(x, y, (u32)sCbOneLayer) : (CharBoxes_SolidIn(x, y, 0) && CharBoxes_SolidIn(x, y, 1));
}
/* The top of a floor: hard at (x, y), air above it. */
static bool32 CharBoxes_FloorAt(s32 x, s32 y) { return CharBoxes_Hard(x, y) && !CharBoxes_Solid(x, y - 1); }

/* The rows of air right above (x, y), counted up to `max`. */
static s32 CharBoxes_Air(s32 x, s32 y, s32 max)
{
    s32 k = 0;
    while (k < max && !CharBoxes_Solid(x, y - 1 - k)) {
        k++;
    }
    return k;
}

/* ---- the spots ---- */

enum {
    CB_SPOT_FLAT,
    CB_SPOT_CEIL,
    CB_SPOT_WALL,
    CB_SPOT_SLOPE,
    CB_SPOT_LOW,
    CB_SPOT_GAP,
    CB_SPOT_STEP,
    CB_SPOT_WALL_BIG,
    CB_SPOT_SLOPE_BIG,
    CB_SPOT_FLAT_BIG,
    CB_SPOT_FLAT_HUGE,
    CB_SPOT_WALL_HUGE,
    CB_SPOT_RING,
    CB_SPOT_COUNT
};
static const char *const kCbSpotNames[CB_SPOT_COUNT] = { "flat", "ceiling", "wall", "slope", "low", "gap", "step", "wall_big", "slope_big", "flat_big", "flat_huge", "wall_huge", "ring" };

/* x, y: the spot's floor point (the first hard row); a, b: as the finder says */
typedef struct {
    bool8 found;
    s8 layer;  /* the one layer it is on (the player is put on it), or -1: the same on both */
    u16 level; /* the level it is in */
    s32 x, y, a, b;
} CbSpot;
static CbSpot sCbSpots[CB_SPOT_COUNT];
static u16 sCbLevel; /* the level the run's stage plays now */

/* A floor flat over [x - r, x + r] at row y with `air` rows of air above every column of it. */
static bool32 CharBoxes_FlatAround(s32 x, s32 y, s32 r, s32 air)
{
    for (s32 dx = -r; dx <= r; dx += 2) {
        if (!CharBoxes_FloorAt(x + dx, y) || CharBoxes_Air(x + dx, y, air) < air) {
            return FALSE;
        }
    }
    return TRUE;
}

/* Calls fn(x, y) for every floor top in the stage, columns `step` apart, until it returns TRUE. */
static bool32 CharBoxes_ForFloors(s32 margin, s32 step, bool32 (*fn)(s32 x, s32 y, void *ud), void *ud)
{
    s32 w = (s32)gRefCollision->pxWidth, h = (s32)gRefCollision->pxHeight;
    for (s32 x = margin; x < w - margin; x += step) {
        bool32 above = CharBoxes_Solid(x, 7);
        for (s32 y = 8; y < h - 16; y++) {
            bool32 here = CharBoxes_Solid(x, y);
            if (here && !above && CharBoxes_Hard(x, y) && fn(x, y, ud)) {
                return TRUE;
            }
            above = here;
        }
    }
    return FALSE;
}

typedef struct {
    CbSpot *out;
    s32 r, air;       /* flat: half length, air above */
    s32 lo, hi;       /* ceiling, low: clearance; wall, step: face height */
    s32 approach;     /* wall, step, gap, low: open floor before it */
    s32 len;          /* slope: its length; gap: floor each side */
} CbFind;

static bool32 CharBoxes_FindFlat(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    if (y < f->air + 8 || !CharBoxes_FlatAround(x, y, f->r, f->air)) {
        return FALSE;
    }
    f->out->found = TRUE, f->out->x = x, f->out->y = y;
    return TRUE;
}

static bool32 CharBoxes_FindCeil(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    s32 c = CharBoxes_Air(x, y, f->hi + 1);
    if (c < f->lo || c > f->hi || !CharBoxes_Hard(x, y - c - 1)) {
        return FALSE;
    }
    for (s32 dx = -f->r; dx <= f->r; dx += 2) {
        if (!CharBoxes_FloorAt(x + dx, y) || CharBoxes_Air(x + dx, y, f->hi + 1) != c || !CharBoxes_Hard(x + dx, y - c - 1)) {
            return FALSE;
        }
    }
    f->out->found = TRUE, f->out->x = x, f->out->y = y, f->out->a = y - c - 1; /* a: the ceiling's lowest row */
    return TRUE;
}

/* From an open floor at (x, y), right along the same row: the first column that is not open floor
 * with `air` rows of air, or -1 when there is none within `max`. */
static s32 CharBoxes_RunRight(s32 x, s32 y, s32 air, s32 max)
{
    for (s32 xx = x; xx < x + max; xx++) {
        if (!CharBoxes_FloorAt(xx, y) || CharBoxes_Air(xx, y, air) < air) {
            return xx;
        }
    }
    return -1;
}

/* The height of the vertical face at column xw rising from row y (solid on both layers). */
static s32 CharBoxes_FaceHeight(s32 xw, s32 y, s32 max)
{
    s32 k = 1;
    while (k <= max && CharBoxes_Hard(xw, y - k)) {
        k++;
    }
    return k - 1;
}

static bool32 CharBoxes_FindWall(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    s32 xw, face;
    if (y < f->air + 8 || CharBoxes_Air(x, y, f->air) < f->air) {
        return FALSE;
    }
    xw = CharBoxes_RunRight(x, y, f->air, f->approach + 64);
    if (xw < 0 || xw - x < f->approach || !CharBoxes_Hard(xw, y)) {
        return FALSE;
    }
    face = CharBoxes_FaceHeight(xw, y, (f->hi > 0) ? f->hi + 1 : f->lo);
    if (face < f->lo || (f->hi > 0 && face > f->hi)) {
        return FALSE;
    }
    if (f->hi > 0) {
        /* a step: a flat top 24 px long with air above it */
        for (s32 dx = 2; dx <= 24; dx += 2) {
            if (!CharBoxes_FloorAt(xw + dx, y - face) || CharBoxes_Air(xw + dx, y - face, 96) < 96) {
                return FALSE;
            }
        }
    }
    f->out->found = TRUE, f->out->x = xw, f->out->y = y, f->out->a = x, f->out->b = face;
    return TRUE;
}

/* The floor top nearest row y in column x (within 4 rows), or -1. */
static s32 CharBoxes_FloorNear(s32 x, s32 y)
{
    for (s32 d = 0; d <= 4; d++) {
        if (CharBoxes_FloorAt(x, y - d)) {
            return y - d;
        }
        if (d > 0 && CharBoxes_FloorAt(x, y + d)) {
            return y + d;
        }
    }
    return -1;
}

/* A floor rising to the right from (x, y): over f->len columns its top rises f->lo..f->hi rows, never
 * going down, at least a quarter of the rise in each half (a slope, not a step), with air above. */
static bool32 CharBoxes_FindSlope(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    s32 yy = y, mid = y;
    if (y < f->air + 64 || CharBoxes_Air(x, y, f->air) < f->air) {
        return FALSE;
    }
    for (s32 xx = x + 1; xx <= x + f->len; xx++) {
        s32 n = CharBoxes_FloorNear(xx, yy);
        if (n < 0 || n > yy || yy - n > 3 || CharBoxes_Air(xx, n, f->air) < f->air) {
            return FALSE; /* not rising steadily, or no room */
        }
        yy = n;
        if (xx == x + f->len / 2) {
            mid = yy;
        }
    }
    if (y - yy < f->lo || y - yy > f->hi || (y - mid) * 4 < (y - yy) || (mid - yy) * 4 < (y - yy)) {
        return FALSE;
    }
    f->out->found = TRUE, f->out->x = x, f->out->y = y, f->out->a = x + f->len, f->out->b = yy;
    return TRUE;
}

/* From an open floor at (x, y), walking in direction d (+1 right, -1 left): f->approach px of floor
 * with 44 px of air, then a ceiling f->lo..f->hi px above the same floor for 24 px. x: where the
 * ceiling starts, a: where the approach starts, b: d. */
static bool32 CharBoxes_FindLowDir(s32 x, s32 y, CbFind *f, s32 d)
{
    s32 x1 = -100000;
    if (y < 80 || CharBoxes_Air(x, y, 44) < 44) {
        return FALSE;
    }
    for (s32 k = 0; k < f->approach + 64; k++) {
        s32 xx = x + d * k;
        if (!CharBoxes_FloorAt(xx, y)) {
            return FALSE;
        }
        if (CharBoxes_Air(xx, y, 44) <= 35) {
            x1 = xx;
            break;
        }
    }
    if (x1 == -100000 || (x1 - x) * d < f->approach) {
        return FALSE;
    }
    for (s32 k = 0; k <= 24; k++) {
        s32 xx = x1 + d * k, c = CharBoxes_Air(xx, y, 44);
        if (!CharBoxes_FloorAt(xx, y) || c < f->lo || c > f->hi || !CharBoxes_Hard(xx, y - c - 1)) {
            return FALSE;
        }
    }
    f->out->found = TRUE, f->out->x = x1, f->out->y = y, f->out->a = x, f->out->b = d;
    return TRUE;
}

static bool32 CharBoxes_FindLow(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    return CharBoxes_FindLowDir(x, y, f, +1) || CharBoxes_FindLowDir(x, y, f, -1);
}

static bool32 CharBoxes_FindGap(s32 x, s32 y, void *ud)
{
    CbFind *f = (CbFind *)ud;
    s32 x1 = -1, x2 = -1, y2 = -1;
    if (y < f->air + 8) {
        return FALSE;
    }
    for (s32 xx = x; xx < x + f->len + 8; xx++) {
        if (!CharBoxes_FloorAt(xx, y) || CharBoxes_Air(xx, y, f->air) < f->air) {
            x1 = xx;
            break;
        }
    }
    if (x1 < 0 || x1 - x < f->len || CharBoxes_Solid(x1, y)) {
        return FALSE; /* no hole right after the floor */
    }
    for (s32 xx = x1; xx <= x1 + f->hi && x2 < 0; xx++) {
        for (s32 d = -4; d <= 4; d++) {
            if (CharBoxes_FloorAt(xx, y + d)) {
                x2 = xx, y2 = y + d;
                break;
            }
        }
        if (x2 < 0) {
            for (s32 k = -4; k < 40; k += 2) {
                if (CharBoxes_Solid(xx, y + k)) {
                    return FALSE; /* not deep */
                }
            }
        }
    }
    if (x2 < 0 || x2 - x1 < f->lo || x2 - x1 > f->hi) {
        return FALSE;
    }
    for (s32 xx = x2; xx < x2 + f->len; xx += 2) {
        if (!CharBoxes_FloorAt(xx, y2) || CharBoxes_Air(xx, y2, f->air) < f->air) {
            return FALSE;
        }
    }
    f->out->found = TRUE, f->out->x = x1, f->out->y = y, f->out->a = x2, f->out->b = y2;
    return TRUE;
}

/* A ring of the level's ring layout (rings_manager.c's format) with air above it. */
static void CharBoxes_FindRing(u16 level, CbSpot *out)
{
    const u8 *src = gSpritePosData_rings[level];
    u32 size;
    u32 *data;
    u32 h, v;
    if (src == NULL) {
        return;
    }
    size = (u32)((src[1]) | (src[2] << 8) | (src[3] << 16)); /* the RL header: the size unpacked */
    if (size < 16 || size > (8u << 20)) {
        return;
    }
    data = (u32 *)calloc(1, size + 16);
    if (data == NULL) {
        return;
    }
    memcpy(data, src + 4, size);
    h = data[1], v = data[2];
    for (u32 ry = 0; ry < v && !out->found && 3 + h * v < size / 4; ry++) {
        for (u32 rx = 0; rx < h && !out->found; rx++) {
            u32 offset = data[3 + h * ry + rx];
            const u8 *r = (const u8 *)(data + 1) + offset;
            if (offset == 0 || offset >= size) {
                continue;
            }
            for (; (const u8 *)r + 1 < (const u8 *)data + size && r[0] != (u8)MAP_ENTITY_STATE_ARRAY_END; r += 2) {
                s32 x = (s32)(rx * CAM_REGION_WIDTH + r[0] * TILE_WIDTH), y = (s32)(ry * CAM_REGION_WIDTH + r[1] * TILE_WIDTH);
                bool32 clear = y > 140;
                for (s32 k = -8; clear && k < 112; k += 2) {
                    clear = !CharBoxes_Solid(x - 8, y - k) && !CharBoxes_Solid(x, y - k) && !CharBoxes_Solid(x + 8, y - k);
                }
                if (clear) {
                    out->found = TRUE, out->x = x, out->y = y;
                    break;
                }
            }
        }
    }
    free(data);
}

/* Every spot in the level whose collision gRefCollision is; returns how many were found. */
static int CharBoxes_FindSpots(u16 level)
{
    int n = 0;
    CbFind f;
#define CB_FIND(spot, fn, ...)                                                                                                             \
    do {                                                                                                                                   \
        if (!sCbSpots[spot].found) {                                                                                                       \
            memset(&f, 0, sizeof(f));                                                                                                      \
            f.out = &sCbSpots[spot];                                                                                                       \
            { __VA_ARGS__; }                                                                                                               \
            CharBoxes_ForFloors(64, 8, fn, &f);                                                                                            \
            sCbSpots[spot].level = level;                                                                                                  \
            sCbSpots[spot].layer = -1;                                                                                                     \
        }                                                                                                                                  \
    } while (0)
    CB_FIND(CB_SPOT_FLAT, CharBoxes_FindFlat, f.r = 48, f.air = 120);
    CB_FIND(CB_SPOT_CEIL, CharBoxes_FindCeil, f.r = 16, f.lo = 44, f.hi = 72);
    CB_FIND(CB_SPOT_WALL, CharBoxes_FindWall, f.lo = 40, f.approach = 48, f.air = 48);
    CB_FIND(CB_SPOT_SLOPE, CharBoxes_FindSlope, f.len = 64, f.lo = 16, f.hi = 32, f.air = 48);
    /* low: a ceiling the crawler's standing box (12 x 36) walks into and its crawl box (24 x 14) passes under */
    CB_FIND(CB_SPOT_LOW, CharBoxes_FindLow, f.lo = 16, f.hi = 35, f.approach = 40);
    /* a low ceiling on one layer only (the player is put on that layer) */
    for (s32 layer = 0; layer < 2 && !sCbSpots[CB_SPOT_LOW].found; layer++) {
        sCbOneLayer = layer;
        CB_FIND(CB_SPOT_LOW, CharBoxes_FindLow, f.lo = 16, f.hi = 35, f.approach = 40);
        sCbOneLayer = -1;
        if (sCbSpots[CB_SPOT_LOW].found) {
            sCbSpots[CB_SPOT_LOW].layer = (s8)layer;
        }
    }
    CB_FIND(CB_SPOT_GAP, CharBoxes_FindGap, f.lo = 16, f.hi = 62, f.len = 72, f.air = 84);
    CB_FIND(CB_SPOT_STEP, CharBoxes_FindWall, f.lo = 48, f.hi = 76, f.approach = 100, f.air = 100);
    CB_FIND(CB_SPOT_WALL_BIG, CharBoxes_FindWall, f.lo = 96, f.approach = 100, f.air = 100);
    CB_FIND(CB_SPOT_SLOPE_BIG, CharBoxes_FindSlope, f.len = 96, f.lo = 16, f.hi = 48, f.air = 84);
    CB_FIND(CB_SPOT_FLAT_BIG, CharBoxes_FindFlat, f.r = 60, f.air = 100);
    CB_FIND(CB_SPOT_FLAT_HUGE, CharBoxes_FindFlat, f.r = 140, f.air = 250);
    CB_FIND(CB_SPOT_WALL_HUGE, CharBoxes_FindWall, f.lo = 112, f.approach = 210, f.air = 244);
#undef CB_FIND
    if (!sCbSpots[CB_SPOT_RING].found) {
        CharBoxes_FindRing(level, &sCbSpots[CB_SPOT_RING]);
        sCbSpots[CB_SPOT_RING].level = level;
    }
    for (int i = 0; i < CB_SPOT_COUNT; i++) {
        n += sCbSpots[i].found ? 1 : 0;
    }
    return n;
}

/* The levels in order, 1-1 first: the first with every spot is played (else the one with the most). */
static void CharBoxes_ChooseLevel(void)
{
    const Collision *was = gRefCollision;
    int n = 0;
    memset(sCbSpots, 0, sizeof(sCbSpots));
    for (int zone = ZONE_1; zone <= ZONE_7 && n < CB_SPOT_COUNT; zone++) {
        for (int act = ACT_1; act <= ACT_3 && n < CB_SPOT_COUNT; act++) {
            u16 level = (u16)LEVEL_INDEX(zone, act);
            if (gCollisionTable[level] == NULL || gCollisionTable[level]->pxWidth < 512) {
                continue;
            }
            gRefCollision = gCollisionTable[level];
            n = CharBoxes_FindSpots(level);
        }
    }
    gRefCollision = was;
    printf("[CHARBOXES] spots:");
    for (int i = 0; i < CB_SPOT_COUNT; i++) {
        if (sCbSpots[i].found) {
            printf(" %s %d-%d (%d, %d)", kCbSpotNames[i], sCbSpots[i].level / ACT_SLOTS_PER_ZONE + 1, sCbSpots[i].level % ACT_SLOTS_PER_ZONE - ACT_1 + 1,
                   (int)sCbSpots[i].x, (int)sCbSpots[i].y);
        }
    }
    printf("\n");
    for (int i = 0; i < CB_SPOT_COUNT; i++) {
        CB_EXPECT(sCbSpots[i].found, "no level has a '%s' spot (the check's terrain finder; see the comment above it)", kCbSpotNames[i]);
    }
    sCbLevel = sCbSpots[CB_SPOT_FLAT].found ? sCbSpots[CB_SPOT_FLAT].level : (u16)LEVEL_INDEX(ZONE_1, ACT_1);
}

/* ---- the players ---- */

static s32 CharBoxes_Feet(const Player *p)
{
    return (p->moveState & MOVESTATE_GRAVITY_SWITCHED) ? I(p->qWorldY) - p->spriteOffsetY : I(p->qWorldY) + p->spriteOffsetY;
}
static s32 CharBoxes_Head(const Player *p)
{
    return (p->moveState & MOVESTATE_GRAVITY_SWITCHED) ? I(p->qWorldY) + p->spriteOffsetY : I(p->qWorldY) - p->spriteOffsetY;
}
static bool32 CharBoxes_OnGround(const Player *p) { return !(p->moveState & MOVESTATE_IN_AIR); }
static bool32 CharBoxes_StateIs(const Player *p, const char *prefix)
{
    const char *name = ModPlayerState_ActiveName(p);
    return name != NULL && strncmp(name, prefix, strlen(prefix)) == 0;
}

/* Puts p in the air at x with the bottom of its box (the top with gravity switched) at feet, still,
 * facing right; the camera follows the leader. */
static void CharBoxes_Put(Player *p, s32 x, s32 feet, bool32 switched)
{
    if (switched) {
        p->moveState |= MOVESTATE_GRAVITY_SWITCHED;
    } else {
        p->moveState &= ~MOVESTATE_GRAVITY_SWITCHED;
    }
    p->moveState &= ~(MOVESTATE_FACING_LEFT | MOVESTATE_COLLIDING_ENT | MOVESTATE_GRINDING);
    p->sprColliding = NULL;
    p->layer = sCbLayer;
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    p->moveState |= MOVESTATE_IN_AIR;
    p->qWorldX = Q(x);
    p->qWorldY = Q(switched ? feet + p->spriteOffsetY : feet - p->spriteOffsetY);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    if (p == &gPlayers[gStageData.playerIndex]) {
        gCamera.x = x - DISPLAY_CENTER_X;
        gCamera.SA2_LABEL(unk10) = gCamera.x;
        gCamera.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCamera.SA2_LABEL(unk14) = gCamera.y;
    }
}

/* Terrain inside p's box, above its step depth (the band at the feet where a slope under a corner is
 * floor): sampled every 4 px, 2 px in from each side. Upright (in the air or on the floor) only. */
static int CharBoxes_Inside(const Player *p)
{
    s32 x = I(p->qWorldX), y = I(p->qWorldY), hw = p->spriteOffsetX, hh = p->spriteOffsetY;
    s32 depth = MAX(14, hw + 8);
    int n = 0;
    if (!(p->moveState & MOVESTATE_IN_AIR) && ((u8)(p->unk26 + 0x20) >> 6) != 0) {
        return 0;
    }
    for (s32 yy = y - hh + 2; yy < y + hh - depth; yy += 4) {
        for (s32 xx = x - hw + 2; xx <= x + hw - 2; xx += 4) {
            n += CharBoxes_SolidIn(xx, yy, p->layer) ? 1 : 0;
        }
    }
    return n;
}

/* The bottom of the picture the body sprite shows, in the world (no flip). */
static s32 CharBoxes_PictureBottom(const Player *p)
{
    const Sprite *s = (const Sprite *)&p->spriteInfoBody->s;
    const SpriteFrame *f = SpriteGetFrame(s);
    if (f == NULL) {
        return -100000;
    }
    return gCamera.y + s->y - f->originY + f->height;
}

/* The box in force against a size (and a shape of the player's own character by name, NULL: any). */
static bool32 CharBoxes_BoxIs(const Player *p, u16 w, u16 h, const char *shape, int from)
{
    u16 bw, bh;
    int idx, bfrom;
    const ModCharDef *def = ModChar_GetForPlayer(p);
    Player_GetBox(p, &bw, &bh, &idx, &bfrom, NULL, NULL, NULL);
    if (bw != w || bh != h || (from >= 0 && bfrom != from)) {
        return FALSE;
    }
    return shape == NULL || (def != NULL && idx >= 0 && idx == ModChar_FindShape(def, shape));
}

/* ---- storage ---- */

static JsonValue *CharBoxes_Storage(void)
{
    char rel[256], path[1024];
    snprintf(rel, sizeof(rel), "mod_data/%s.json", CB_MAIN_ID);
    Platform_BuildPrefFilePath(path, sizeof(path), rel);
    return Json_ParseFile(path);
}

static double CharBoxes_StoredNumber(const char *key, double dflt)
{
    JsonValue *root = CharBoxes_Storage();
    double v = Json_GetNumber(root, key, dflt);
    Json_Free(root);
    return v;
}

/* A refusal's message (from the fixture's storage) holds the needle. */
static void CharBoxes_ExpectMessage(const char *what, const char *key, const char *needle)
{
    JsonValue *root = CharBoxes_Storage();
    const char *msg = Json_GetString(root, key, "");
    CB_EXPECT(strstr(msg, needle) != NULL, "%s: the message does not have \"%s\": %s", what, needle, msg[0] ? msg : "(none)");
    Json_Free(root);
}

/* ---- the runs ---- */

enum {
    CB_RUN_VAN,     /* vanilla Sonic: the references */
    CB_RUN_SHORT,   /* b, e, f, g, k */
    CB_RUN_AMY,     /* vanilla Amy: f's reference */
    CB_RUN_TALL,    /* b, e, f */
    CB_RUN_TALLFIX, /* f */
    CB_RUN_BIG,     /* c */
    CB_RUN_HUGE,    /* c */
    CB_RUN_CRAWLER, /* d, f, h */
    CB_RUN_GLIDER,  /* g, h */
    CB_RUN_PAIR,    /* i */
    CB_RUN_TALLER,  /* a */
    CB_RUN_COUNT
};
static const char *const kCbRunNames[CB_RUN_COUNT] = { "sonic", "short", "amy", "tall", "tall_fixed", "big", "huge", "crawler", "glider", "pair", "taller" };

enum {
    CB_PH_LAND,      /* flat: land */
    CB_PH_ROLL,      /* flat: roll and stop, the feet kept */
    CB_PH_CEIL_JUMP, /* ceiling: a curled jump */
    CB_PH_CEIL_UP,   /* ceiling: launched standing */
    CB_PH_WALL,      /* wall: walked into */
    CB_PH_WALL_ROLL, /* wall: rolled into */
    CB_PH_SLOPE,     /* slope: landed on and walked up */
    CB_PH_GRAV,      /* ceiling, gravity switched: land on it, jump to the floor */
    CB_PH_RING,
    CB_PH_SPRING,
    CB_PH_SPIKES,
    CB_PH_ITEMBOX,
    CB_PH_RAMP,
    CB_PH_RAIL,
    CB_PH_SEESAW,
    CB_PH_BRIDGE,
    CB_PH_BUBBLE,
    CB_PH_DUST,
    CB_PH_HURT,      /* f: the attack test of the run */
    CB_PH_PICTURE,   /* g: the picture on the ground */
    CB_PH_VIEW,      /* k */
    CB_PH_LOOPFIND,  /* the vanilla run that finds the loop */
    CB_PH_GAP,       /* c */
    CB_PH_WALL_BIG,
    CB_PH_STEP,
    CB_PH_SLOPE_BIG,
    CB_PH_LOOP,
    CB_PH_HUGE,      /* c: walk, jump, land */
    CB_PH_WALL_HUGE,
    CB_PH_LOW,       /* d */
    CB_PH_WIDE,
    CB_PH_POSES,     /* d, f */
    CB_PH_CRAWL,     /* h */
    CB_PH_GLIDE,     /* g, h */
    CB_PH_PAIR,      /* i */
    CB_PH_TALLER,    /* a */
    CB_PH_END
};
static const char *const kCbPhaseNames[CB_PH_END] = {
    "land", "roll", "ceiling_jump", "ceiling_launch", "wall", "wall_roll", "slope", "gravity", "ring", "spring", "spikes", "item_box",
    "ramp", "grind_rail", "seesaw", "bridge", "air_bubble", "dust", "hurt", "picture", "box_view", "loop_find", "gap", "wall_big",
    "step", "slope_big", "loop", "huge", "wall_huge", "low", "wide", "poses", "crawl_shape", "glide", "pair", "taller",
};

#define CB_TERRAIN CB_PH_LAND, CB_PH_ROLL, CB_PH_CEIL_JUMP, CB_PH_CEIL_UP, CB_PH_WALL, CB_PH_WALL_ROLL, CB_PH_SLOPE, CB_PH_GRAV
#define CB_OBJECTS                                                                                                                         \
    CB_PH_RING, CB_PH_SPRING, CB_PH_SPIKES, CB_PH_ITEMBOX, CB_PH_RAMP, CB_PH_RAIL, CB_PH_SEESAW, CB_PH_BRIDGE, CB_PH_BUBBLE, CB_PH_DUST
static const u8 kCbVan[] = { CB_TERRAIN, CB_OBJECTS, CB_PH_HURT, CB_PH_PICTURE, CB_PH_LOOPFIND, CB_PH_END };
static const u8 kCbShort[] = { CB_TERRAIN, CB_OBJECTS, CB_PH_HURT, CB_PH_PICTURE, CB_PH_VIEW, CB_PH_END };
static const u8 kCbAmy[] = { CB_PH_LAND, CB_PH_HURT, CB_PH_END };
static const u8 kCbTall[] = { CB_TERRAIN, CB_OBJECTS, CB_PH_HURT, CB_PH_END };
static const u8 kCbTallFix[] = { CB_PH_LAND, CB_PH_HURT, CB_PH_END };
static const u8 kCbBig[] = { CB_PH_LAND, CB_PH_GAP, CB_PH_WALL_BIG, CB_PH_STEP, CB_PH_SLOPE_BIG, CB_PH_LOOP, CB_PH_END };
static const u8 kCbHuge[] = { CB_PH_LAND, CB_PH_HUGE, CB_PH_WALL_HUGE, CB_PH_END };
static const u8 kCbCrawler[] = { CB_PH_LAND, CB_PH_LOW, CB_PH_WIDE, CB_PH_POSES, CB_PH_CRAWL, CB_PH_END };
static const u8 kCbGlider[] = { CB_PH_LAND, CB_PH_GLIDE, CB_PH_END };
static const u8 kCbPair[] = { CB_PH_PAIR, CB_PH_END };
static const u8 kCbTaller[] = { CB_PH_TALLER, CB_PH_LAND, CB_PH_CEIL_UP, CB_PH_END };
static const u8 *const kCbPhases[CB_RUN_COUNT] = { kCbVan, kCbShort, kCbAmy, kCbTall, kCbTallFix, kCbBig, kCbHuge, kCbCrawler, kCbGlider, kCbPair, kCbTaller };

/* The measurements: one number per run and phase (and a second where a phase has two). */
#define CB_NONE (-0x7FFFFFFF)
static s32 sCbM[CB_RUN_COUNT][CB_PH_END];
static s32 sCbM2[CB_RUN_COUNT][CB_PH_END];
static s32 sCbSlope[CB_RUN_COUNT][128]; /* the bottom of the box over each column of the slope */

static int sCbRun = -1;
static int sCbT;       /* frames since the run's stage started */
static int sCbControl; /* sCbT when control came, -1 before */
static int sCbRoster, sCbPartner;
static int sCbPhase;   /* index in kCbPhases[sCbRun] */
static int sCbPhT;     /* frames in the phase */
static int sCbSub, sCbSubT, sCbSettle;
static s32 sCbA, sCbB, sCbC, sCbPrevFeet;
static int sCbInside;  /* frames a big box had terrain inside */
static MapEntity sCbMe;
static struct Task *sCbTask;
static WaterRange sCbWater;
static WaterRange *sCbWaterWas;
static u8 sCbWaterCountWas;
static bool8 sCbWaterOn;
static s32 sCbStartX, sCbStartFeet;
/* the references: vanilla Sonic's and Amy's hurtbox tops above the feet, Amy's hurtbox, Sonic's
 * picture bottom below the feet; the loop's entry */
static s32 sCbSonicTop = CB_NONE, sCbAmyTop = CB_NONE, sCbSonicPic = CB_NONE;
static Rect16 sCbAmyHurt;
static bool8 sCbLoopFound;
static u16 sCbLoopLevel;
static u8 sCbLoopLayer;
static s32 sCbLoopX, sCbLoopFeet;
static s16 sCbLoopSpeed;
static s32 sCbLoopTrace[64][5]; /* x, feet, speed, upright on the ground: the last frames of the find */

static void CharBoxes_Dump(const char *what)
{
    char name[96];
    if (sHeadlessRender) {
        snprintf(name, sizeof(name), "charboxes_%s_%s.png", kCbRunNames[sCbRun], what);
        DumpHeadlessNamedPng(name);
    }
}

static int CharBoxes_PhaseId(void) { return kCbPhases[sCbRun][sCbPhase]; }

/* The spot a phase plays on (-1: the flat one of the run, or none). */
static int CharBoxes_PhaseSpot(int ph)
{
    switch (ph) {
        case CB_PH_CEIL_JUMP:
        case CB_PH_CEIL_UP:
        case CB_PH_GRAV:
            return CB_SPOT_CEIL;
        case CB_PH_WALL:
        case CB_PH_WALL_ROLL:
        case CB_PH_WIDE:
            return CB_SPOT_WALL;
        case CB_PH_SLOPE:
            return CB_SPOT_SLOPE;
        case CB_PH_RING:
            return CB_SPOT_RING;
        case CB_PH_GAP:
            return CB_SPOT_GAP;
        case CB_PH_WALL_BIG:
            return CB_SPOT_WALL_BIG;
        case CB_PH_STEP:
            return CB_SPOT_STEP;
        case CB_PH_SLOPE_BIG:
            return CB_SPOT_SLOPE_BIG;
        case CB_PH_HUGE:
            return CB_SPOT_FLAT_HUGE;
        case CB_PH_WALL_HUGE:
            return CB_SPOT_WALL_HUGE;
        case CB_PH_LOW:
            return CB_SPOT_LOW;
        case CB_PH_PAIR:
            return CB_SPOT_FLAT_BIG;
        default:
            return (sCbRun == CB_RUN_BIG || sCbRun == CB_RUN_GLIDER) ? CB_SPOT_FLAT_BIG
                   : (sCbRun == CB_RUN_HUGE)                         ? CB_SPOT_FLAT_HUGE
                                                                     : CB_SPOT_FLAT;
    }
}

static void CharBoxes_Record(s32 v) { sCbM[sCbRun][CharBoxes_PhaseId()] = v; }
static void CharBoxes_Record2(s32 v) { sCbM2[sCbRun][CharBoxes_PhaseId()] = v; }

/* Counts frames on the ground in a row; TRUE once there `frames` frames. */
static bool32 CharBoxes_Settled(const Player *p, int frames)
{
    sCbSettle = CharBoxes_OnGround(p) ? sCbSettle + 1 : 0;
    return sCbSettle >= frames;
}

static void CharBoxes_NextSub(void)
{
    sCbSub++;
    sCbSubT = 0;
    sCbSettle = 0;
}

/* The task a create function made, for taking the object away later. */
static struct Task *CharBoxes_Spawn(struct Task *(*create)(MapEntity *, u16, u16, u8), s32 x, s32 y)
{
    u16 rx = (u16)(x / CAM_REGION_WIDTH), ry = (u16)(y / CAM_REGION_WIDTH);
    sCbMe.x = (u8)((x % CAM_REGION_WIDTH) / TILE_WIDTH);
    sCbMe.y = (u8)((y % CAM_REGION_WIDTH) / TILE_WIDTH);
    return create(&sCbMe, rx, ry, 0);
}

/* Takes away the live task spawned by CharBoxes_Spawn (and any C task holding a pointer to sCbMe). */
static void CharBoxes_Unspawn(void)
{
    struct Task *mine[16];
    int n = 0;
    const MapEntity *me = &sCbMe;
    for (struct Task *t = gTaskPtrs[0]; !TASK_IS_NULL(t) && n < (int)ARRAY_COUNT(mine); t = TASK_NEXT(t)) {
        if (sCbTask != NULL && t == sCbTask) {
            mine[n++] = t;
            continue;
        }
        const u8 *d = (const u8 *)TASK_DATA(t);
        u32 size = MIN(t->dataSize, 32u);
        for (u32 k = 0; d != NULL && k + sizeof(void *) <= size; k += sizeof(void *)) {
            const MapEntity *v;
            memcpy(&v, d + k, sizeof(v));
            if (v == me) {
                mine[n++] = t;
                break;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        TaskDestroy(mine[i]);
    }
    sCbTask = NULL;
    if (sCbWaterOn) {
        gStageData.waterRanges = sCbWaterWas;
        gStageData.waterRangesCount = sCbWaterCountWas;
        sCbWaterOn = FALSE;
    }
}

static s32 CharBoxes_WorldY(s32 spawnY) { return (spawnY / CAM_REGION_WIDTH) * CAM_REGION_WIDTH + ((spawnY % CAM_REGION_WIDTH) / TILE_WIDTH) * TILE_WIDTH; }

/* A fake attacker or enemy: a sprite with box 0 at (l, t, r, b). */
static Sprite *CharBoxes_FakeSprite(s16 l, s16 t, s16 r, s16 b)
{
    static Sprite s;
    memset(&s, 0, sizeof(s));
    s.hitboxes[0].index = 0;
    s.hitboxes[0].b.left = l;
    s.hitboxes[0].b.top = t;
    s.hitboxes[0].b.right = r;
    s.hitboxes[0].b.bottom = b;
    return &s;
}

/* ---- (k): the box view in the pixels ---- */

static bool32 CharBoxes_OnOutline(s32 x, s32 y, s32 l, s32 t, s32 r, s32 b)
{
    return ((x == l || x == r) && y >= t && y <= b) || ((y == t || y == b) && x >= l && x <= r);
}

/* What colour the view gives the screen pixel (x, y) from player p alone (computed here, not from
 * box_view.c): the collision box, then the hurtbox and attack box, then the test points over them.
 * 0xFFFF: none of them. */
static u16 CharBoxes_ViewColour(const Player *p, s32 x, s32 y)
{
    s32 px = I(p->qWorldX) - gCamera.x, py = I(p->qWorldY) - gCamera.y, hw = p->spriteOffsetX, hh = p->spriteOffsetY;
    const Sprite2 *s = &p->spriteInfoBody->s;
    static const s32 kPts[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 } };
    u16 c = 0xFFFF;
    if (CharBoxes_OnOutline(x, y, px - hw, py - hh, px + hw - 1, py + hh - 1)) {
        c = BOX_VIEW_COLOR_COLLISION;
    }
    for (int k = 0; k < 2; k++) {
        const Hitbox *hb = &s->hitboxes[k];
        if (HITBOX_IS_ACTIVE(*hb)
            && CharBoxes_OnOutline(x, y, px + gCamera.unk6A + hb->b.left, py + hb->b.top, px + gCamera.unk6A + hb->b.right, py + hb->b.bottom)) {
            c = k == 0 ? BOX_VIEW_COLOR_HURTBOX : BOX_VIEW_COLOR_ATTACK;
        }
    }
    for (int i = 0; i < 6; i++) { /* the vanilla six (a 12-wide box, no taller than 28: no others) */
        s32 cx = px + kPts[i][0] * (hw + 2), cy = py + kPts[i][1] * hh;
        if ((x == cx && ABS(y - cy) <= 1) || (y == cy && ABS(x - cx) <= 1)) {
            c = BOX_VIEW_COLOR_POINT;
        }
    }
    return c;
}

static void CharBoxes_CheckView(const Player *p)
{
    s32 px = I(p->qWorldX) - gCamera.x, py = I(p->qWorldY) - gCamera.y, hw = p->spriteOffsetX, hh = p->spriteOffsetY;
    const Sprite2 *s = &p->spriteInfoBody->s;
    int checked = 0, wrong = 0;
    s32 pts[64][2];
    int n = 0;
    /* along the collision box, every 3 px; the hurtbox's corners; the test points' centres */
    for (s32 x = px - hw; x <= px + hw - 1 && n < 60; x += 3) {
        pts[n][0] = x, pts[n++][1] = py - hh;
        pts[n][0] = x, pts[n++][1] = py + hh - 1;
    }
    for (s32 y = py - hh; y <= py + hh - 1 && n < 60; y += 3) {
        pts[n][0] = px - hw, pts[n++][1] = y;
        pts[n][0] = px + hw - 1, pts[n++][1] = y;
    }
    if (HITBOX_IS_ACTIVE(s->hitboxes[0]) && n + 4 <= 64) {
        const Rect16 *b = &s->hitboxes[0].b;
        pts[n][0] = px + gCamera.unk6A + b->left, pts[n++][1] = py + b->top;
        pts[n][0] = px + gCamera.unk6A + b->right, pts[n++][1] = py + b->top;
        pts[n][0] = px + gCamera.unk6A + b->left, pts[n++][1] = py + b->bottom;
        pts[n][0] = px + gCamera.unk6A + b->right, pts[n++][1] = py + b->bottom;
    }
    CB_EXPECT(HITBOX_IS_ACTIVE(s->hitboxes[0]), "(k) the short character has no hurtbox standing");
    DrawFrame(gameImage);
    for (int i = 0; i < n; i++) {
        u16 want = CharBoxes_ViewColour(p, pts[i][0], pts[i][1]), got = 0;
        if (want == 0xFFFF || !SpriteReadWorldRgb555(pts[i][0], pts[i][1], &got)) {
            continue;
        }
        checked++;
        if ((got & 0x7FFF) != want) {
            if (wrong < 4) {
                printf("[CHARBOXES] (k) pixel (%d, %d): 0x%04X, the view's colour there is 0x%04X\n", (int)pts[i][0], (int)pts[i][1], got & 0x7FFF, want);
            }
            wrong++;
        }
    }
    for (int i = 0; i < 6; i++) {
        static const s32 kPts[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 } };
        u16 got = 0;
        s32 cx = px + kPts[i][0] * (hw + 2), cy = py + kPts[i][1] * hh;
        if (SpriteReadWorldRgb555(cx, cy, &got)) {
            checked++;
            wrong += ((got & 0x7FFF) != BOX_VIEW_COLOR_POINT) ? 1 : 0;
        }
    }
    CB_EXPECT(checked >= 30 && wrong == 0, "(k) %d of %d pixels of the box view are not where the check computes the boxes", wrong, checked);
}

/* ---- one frame of a phase; TRUE when it is over ---- */

static bool32 CharBoxes_Phase(Player *p, u16 *keys)
{
    const u16 jump = gStageData.buttonConfig.jump;
    const int ph = CharBoxes_PhaseId();
    const CbSpot *flat = &sCbSpots[(sCbRun == CB_RUN_BIG || sCbRun == CB_RUN_GLIDER) ? CB_SPOT_FLAT_BIG : sCbRun == CB_RUN_HUGE ? CB_SPOT_FLAT_HUGE : CB_SPOT_FLAT];
    const CbSpot *cl = &sCbSpots[CB_SPOT_CEIL], *wall = &sCbSpots[CB_SPOT_WALL], *slope = &sCbSpots[CB_SPOT_SLOPE];
    const ModCharDef *def = ModChar_GetForPlayer(p);
    const s32 feet = CharBoxes_Feet(p), x = I(p->qWorldX), hw = p->spriteOffsetX;
    bool32 done = FALSE;

    if (!sCbSpots[CharBoxes_PhaseSpot(ph)].found) {
        return TRUE; /* its spot is missing: reported when the level was chosen */
    }
    sCbSubT++;
    switch (ph) {
        case CB_PH_LAND:
            if (sCbPhT == 0) {
                CharBoxes_Put(p, flat->x, flat->y - 24, FALSE);
            } else if (CharBoxes_Settled(p, 20)) {
                CharBoxes_Record(flat->y - feet);
                CharBoxes_Dump("land");
                done = TRUE;
            }
            break;

        case CB_PH_ROLL: /* roll on the flat and stop: the feet where the standing box had them, every frame */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, flat->x - 40, flat->y - 4, FALSE);
                    sCbA = 0;
                    sCbB = 0;
                } else if (CharBoxes_Settled(p, 10)) {
                    p->qSpeedGround = Q(3);
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (sCbSubT < 6) ? DPAD_RIGHT : (sCbSubT < 12) ? DPAD_DOWN : 0;
                if (CharBoxes_OnGround(p) && CharBoxes_FloorAt(x - hw - 2, flat->y) && CharBoxes_FloorAt(x + hw + 2, flat->y)) {
                    u16 cw = 0, ch = 0;
                    sCbA = MAX(sCbA, ABS((flat->y - feet) - sCbM[sCbRun][CB_PH_LAND]));
                    sCbB |= (ModChar_PlayerShape(p, "curled", &cw, &ch) && 2 * p->spriteOffsetY == ch) ? 1 : 0;
                }
                if (sCbSubT >= 120) {
                    CharBoxes_Record(sCbA);
                    CharBoxes_Record2(sCbB);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_CEIL_JUMP: /* a jump (curled) into the ceiling: the top of the box at it */
        case CB_PH_CEIL_UP:   /* launched up, uncurled */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, cl->x, cl->y - 4, FALSE);
                    sCbA = 100000;
                } else if (CharBoxes_Settled(p, 10)) {
                    if (ph == CB_PH_CEIL_UP) {
                        p->qSpeedAirY = -Q(7);
                        CB_EXPECT(ModPlayerState_Enter(p, "spring_launch_up"), "%s run: the spring launch cannot be entered", kCbRunNames[sCbRun]);
                    }
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (ph == CB_PH_CEIL_JUMP && sCbSubT < 25) ? jump : 0;
                if (!CharBoxes_OnGround(p)) {
                    sCbA = MIN(sCbA, CharBoxes_Head(p) - (cl->a + 1));
                }
                if ((sCbSubT > 15 && CharBoxes_OnGround(p)) || sCbSubT > 150) {
                    CharBoxes_Record(sCbA);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_WALL:
        case CB_PH_WALL_ROLL:
        case CB_PH_WALL_BIG:
        case CB_PH_WALL_HUGE: {
            const CbSpot *w = (ph == CB_PH_WALL_BIG) ? &sCbSpots[CB_SPOT_WALL_BIG] : (ph == CB_PH_WALL_HUGE) ? &sCbSpots[CB_SPOT_WALL_HUGE] : wall;
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, MAX(w->a + hw + 4, w->x - hw - 34), w->y - 4, FALSE);
                    sCbA = 100000;
                } else if (CharBoxes_Settled(p, 10)) {
                    if (ph == CB_PH_WALL_ROLL) {
                        p->qSpeedGround = Q(4);
                    }
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (ph == CB_PH_WALL_ROLL) ? ((sCbSubT < 4) ? DPAD_RIGHT : (sCbSubT < 12) ? DPAD_DOWN : 0) : DPAD_RIGHT;
                sCbA = MIN(sCbA, w->x - (x + hw));
                if (sCbSubT >= ((ph == CB_PH_WALL_HUGE) ? 200 : 110)) {
                    CharBoxes_Record(w->x - (x + hw));
                    CharBoxes_Record2(sCbA);
                    CharBoxes_Dump(kCbPhaseNames[ph]);
                    done = TRUE;
                }
            }
            break;
        }

        case CB_PH_SLOPE: /* land on the slope, then walk up it: the bottom of the box over each column */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    for (int i = 0; i < 128; i++) {
                        sCbSlope[sCbRun][i] = CB_NONE;
                    }
                    CharBoxes_Put(p, slope->x + 24, slope->y - 60, FALSE);
                } else if (CharBoxes_OnGround(p)) {
                    CharBoxes_Record(feet);  /* landing on the slope */
                    CharBoxes_Record2(x);
                    CharBoxes_NextSub();
                } else if (sCbSubT > 200) {
                    done = TRUE;
                }
            } else {
                *keys = (sCbSubT > 10) ? DPAD_RIGHT : 0;
                if (CharBoxes_OnGround(p) && x >= slope->x && x < slope->x + 128 && sCbSlope[sCbRun][x - slope->x] == CB_NONE) {
                    sCbSlope[sCbRun][x - slope->x] = feet;
                }
                if (sCbSubT == 1) {
                    /* start again from the bottom, walking */
                    CharBoxes_Put(p, slope->x - 8, slope->y - 4, FALSE);
                }
                if (x > slope->a + 16 || sCbSubT > 180) {
                    done = TRUE;
                }
            }
            break;

        case CB_PH_GRAV: /* gravity switched at the ceiling spot: land on the ceiling, then jump to the floor */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, cl->x, cl->a + 1 + 6, TRUE);
                    sCbA = 100000;
                } else if (CharBoxes_Settled(p, 20)) {
                    CharBoxes_Record(feet - (cl->a + 1));
                    CharBoxes_NextSub();
                } else if (sCbSubT > 200) {
                    CB_EXPECT(FALSE, "%s run: with gravity switched it never landed on the ceiling", kCbRunNames[sCbRun]);
                    CharBoxes_Put(p, cl->x, cl->y - 4, FALSE);
                    done = TRUE;
                }
            } else {
                *keys = (sCbSubT < 25) ? jump : 0;
                if (!CharBoxes_OnGround(p)) {
                    sCbA = MIN(sCbA, cl->y - CharBoxes_Head(p));
                }
                if ((sCbSubT > 15 && CharBoxes_OnGround(p)) || sCbSubT > 150) {
                    CharBoxes_Record2(sCbA);
                    CharBoxes_Put(p, cl->x, cl->y - 4, FALSE);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_RING: { /* dropped slowly onto a ring of the stage: the bottom of the box when it is taken */
            const CbSpot *r = &sCbSpots[CB_SPOT_RING];
            if (sCbPhT == 0) {
                sCbA = gStageData.rings;
                CharBoxes_Put(p, r->x, r->y - 40, FALSE);
            } else {
                if (p->qSpeedAirY > Q(1)) {
                    p->qSpeedAirY = Q(1);
                }
                if (gStageData.rings != sCbA) {
                    CharBoxes_Record(feet - r->y);
                    done = TRUE;
                } else if (sCbPhT > 200) {
                    CB_EXPECT(FALSE, "(e) %s run: the ring at (%d, %d) was never taken", kCbRunNames[sCbRun], (int)r->x, (int)r->y);
                    done = TRUE;
                }
            }
            break;
        }

        case CB_PH_SPRING:
        case CB_PH_SPIKES:
        case CB_PH_ITEMBOX:
        case CB_PH_RAMP:
        case CB_PH_RAIL:
        case CB_PH_SEESAW:
        case CB_PH_BRIDGE: { /* dropped slowly onto the object: the bottom of the box when it makes contact */
            s32 oy = flat->y - ((ph == CB_PH_BRIDGE) ? 24 : 8);
            bool32 contact;
            if (sCbPhT == 0) {
                CharBoxes_Unspawn();
                memset(&sCbMe, 0, sizeof(sCbMe));
                sCbMe.d.uData[4] = 1;
                switch (ph) {
                    case CB_PH_SPRING:
                        sCbTask = CharBoxes_Spawn(TestSpawn_SpringUp, flat->x, oy);
                        break;
                    case CB_PH_SPIKES:
                        sCbTask = CharBoxes_Spawn(TestSpawn_SpikesUp, flat->x, oy);
                        break;
                    case CB_PH_ITEMBOX:
                        sCbMe.index = 0; /* a 1-up */
                        sCbTask = CharBoxes_Spawn(TestSpawn_ItemBox, flat->x, oy);
                        break;
                    case CB_PH_RAMP:
                        sCbMe.d.uData[4] = 0;
                        sCbTask = CharBoxes_Spawn(TestSpawn_Ramp, flat->x, oy);
                        break;
                    case CB_PH_RAIL: /* a rail area 64 px wide from 64 px above the floor to it */
                        sCbMe.d.sData[0] = -4, sCbMe.d.sData[1] = -8, sCbMe.d.uData[2] = 8, sCbMe.d.uData[3] = 9;
                        sCbTask = CharBoxes_Spawn(TestSpawn_GrindRail0, flat->x, oy);
                        break;
                    case CB_PH_SEESAW:
                        sCbMe.d.uData[4] = 0;
                        sCbTask = CharBoxes_Spawn(TestSpawn_Seesaw, flat->x, oy);
                        break;
                    case CB_PH_BRIDGE: /* 96 px long, sagging 8 */
                        sCbMe.d.sData[0] = -6, sCbMe.d.sData[1] = 0, sCbMe.d.uData[2] = 12, sCbMe.d.uData[3] = 1;
                        sCbTask = CharBoxes_Spawn(TestSpawn_SunsetBridge, flat->x, oy);
                        break;
                }
                CharBoxes_Put(p, flat->x + ((ph == CB_PH_SEESAW) ? 20 : 0), flat->y - 72, FALSE);
                sCbPrevFeet = CharBoxes_Feet(p);
                break;
            }
            switch (ph) {
                case CB_PH_SPRING:
                    contact = p->qSpeedAirY < -Q(2);
                    break;
                case CB_PH_RAIL:
                    contact = (p->moveState & MOVESTATE_GRINDING) != 0;
                    break;
                default:
                    contact = (p->moveState & MOVESTATE_COLLIDING_ENT) != 0 || CharBoxes_OnGround(p);
                    break;
            }
            if (contact) {
                /* the spring has already thrown the player: where it was the frame before */
                CharBoxes_Record(((ph == CB_PH_SPRING) ? sCbPrevFeet : feet) - CharBoxes_WorldY(oy));
                CharBoxes_Dump(kCbPhaseNames[ph]);
                done = TRUE;
            } else if (sCbPhT > 240) {
                CB_EXPECT(FALSE, "(e) %s run: the %s never made contact", kCbRunNames[sCbRun], kCbPhaseNames[ph]);
                done = TRUE;
            } else if (p->qSpeedAirY > Q(1) && ph != CB_PH_RAIL) {
                /* slowly, so the contact frame is exact; the rail takes a player only when its feet
                 * reach the rail within the frame's fall, so it is dropped at the game's own speed */
                p->qSpeedAirY = Q(1);
            }
            sCbPrevFeet = feet;
            if (done) {
                CharBoxes_Unspawn();
            }
            break;
        }

        case CB_PH_BUBBLE: { /* held under water over the air bubbles: where a bubble is taken */
            s32 oy = flat->y - 8;
            if (sCbPhT == 0) {
                CharBoxes_Unspawn();
                sCbWater.minX = (u16)(flat->x - 160), sCbWater.minY = (u16)(flat->y - 200);
                sCbWater.maxX = (u16)(flat->x + 160), sCbWater.maxY = (u16)(flat->y + 16);
                sCbWaterWas = gStageData.waterRanges;
                sCbWaterCountWas = gStageData.waterRangesCount;
                gStageData.waterRanges = &sCbWater;
                gStageData.waterRangesCount = 1;
                sCbWaterOn = TRUE;
                memset(&sCbMe, 0, sizeof(sCbMe));
                sCbTask = CharBoxes_Spawn(TestSpawn_AirBubbles, flat->x, oy);
                p->unk56 = 10; /* the breath left (seconds); a bubble puts it back to 14 */
                sCbC = CB_NONE;
            } else if (p->unk56 == 14 || p->callback == sub_800BBA0) {
                /* taken (sub_8016D04 puts the breath back to 14 seconds): the bubble is gone this
                 * frame, so the one seen the frame before, nearest the feet */
                CB_EXPECT(sCbC != CB_NONE, "(e) %s run: the air bubble taken was not among the sprites drawn", kCbRunNames[sCbRun]);
                if (sCbC != CB_NONE) {
                    CharBoxes_Record(sCbC - sCbPrevFeet);
                }
                CharBoxes_Unspawn();
                CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
                done = TRUE;
                break;
            } else if (sCbPhT > CB_PHASE_MAX - 20) {
                CB_EXPECT(FALSE, "(e) %s run: no air bubble was taken", kCbRunNames[sCbRun]);
                CharBoxes_Unspawn();
                done = TRUE;
                break;
            }
            CharBoxes_Put(p, flat->x, flat->y - 48, FALSE);
            sCbPrevFeet = CharBoxes_Feet(p);
            {
                /* the rising bubble nearest the feet now (its hurtbox top), for the frame it is taken */
                s16 bx, by;
                Rect16 hb;
                sCbC = (BoxView_FindNoted(ANIM_AIR_BUBBLES, flat->x - gCamera.x, sCbPrevFeet - gCamera.y, &bx, &by, &hb) == 2)
                    ? by + gCamera.y + hb.top
                    : CB_NONE;
            }
            break;
        }

        case CB_PH_DUST: /* run, then skid: the dust appears at the feet */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, flat->x - 46, flat->y - 4, FALSE);
                    sCbA = CB_NONE;
                } else if (CharBoxes_Settled(p, 10)) {
                    p->qSpeedGround = Q(5);
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (sCbSubT < 4) ? DPAD_RIGHT : DPAD_LEFT;
                for (int i = 0; i < BoxView_NotedCount() && sCbA == CB_NONE; i++) {
                    u16 anim;
                    s16 sx, sy;
                    if (BoxView_NotedSprite(i, &anim, &sx, &sy) && anim == ANIM_SMALL_DUST_PARTICLE && ABS(sx + gCamera.x - x) <= 48
                        && ABS(sy + gCamera.y - feet) <= 24) {
                        sCbA = sy + gCamera.y - feet;
                        CharBoxes_Dump("dust");
                    }
                }
                if (sCbA != CB_NONE || sCbSubT > 60) {
                    CB_EXPECT(sCbA != CB_NONE, "(e) %s run: no skid dust (ANIM_SMALL_DUST_PARTICLE) near the feet when braking", kCbRunNames[sCbRun]);
                    CharBoxes_Record(sCbA);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_HURT: /* standing on the flat: the attack test of the run */
            if (sCbPhT == 0) {
                CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
            } else if (CharBoxes_Settled(p, 30)) {
                const Hitbox *hb = &p->spriteInfoBody->s.hitboxes[0];
                s32 y = I(p->qWorldY);
                bool32 active = HITBOX_IS_ACTIVE(*hb);
                CB_EXPECT(active, "(f) %s run: no hurtbox standing", kCbRunNames[sCbRun]);
                if (!active) {
                    done = TRUE;
                    break;
                }
                switch (sCbRun) {
                    case CB_RUN_VAN: /* the reference: an attack just touching the top of Sonic's hurtbox hits him */
                        sCbSonicTop = y + hb->b.top - feet;
                        CB_EXPECT(sub_8010184(CharBoxes_FakeSprite(-4, -6, 4, 0), x, y + hb->b.top, 0, p),
                                  "(f) an attack just touching the top of vanilla Sonic's hurtbox does not hit him");
                        break;
                    case CB_RUN_SHORT:
                        CB_EXPECT(sCbSonicTop != CB_NONE && !sub_8010184(CharBoxes_FakeSprite(-4, -6, 4, 0), x, feet + sCbSonicTop, 0, p),
                                  "(f) the short character (12 x 22, Sonic's animations) is hit by an attack that just touches the top of vanilla "
                                  "Sonic (its hurtbox top %d above the feet, Sonic's %d)",
                                  (int)(feet - (y + hb->b.top)), (int)-sCbSonicTop);
                        break;
                    case CB_RUN_AMY: /* the reference: 4 px above vanilla Amy's hurtbox passes over her */
                        sCbAmyTop = y + hb->b.top - feet;
                        sCbAmyHurt = hb->b;
                        CB_EXPECT(!sub_8010184(CharBoxes_FakeSprite(-4, -6, 4, 0), x, feet + sCbAmyTop - 4, 0, p),
                                  "(f) an attack 4 px above vanilla Amy's hurtbox hits her");
                        break;
                    case CB_RUN_TALL:
                        CB_EXPECT(sCbAmyTop != CB_NONE && sub_8010184(CharBoxes_FakeSprite(-4, -6, 4, 0), x, feet + sCbAmyTop - 4, 0, p),
                                  "(f) the tall character (12 x 36, Amy's animations) is not hit by an attack 4 px above vanilla Amy's hurtbox "
                                  "(its hurtbox top %d above the feet, Amy's %d)",
                                  (int)(feet - (y + hb->b.top)), (int)-sCbAmyTop);
                        break;
                    case CB_RUN_TALLFIX:
                        CB_EXPECT(hb->b.left == sCbAmyHurt.left && hb->b.top == sCbAmyHurt.top && hb->b.right == sCbAmyHurt.right
                                      && hb->b.bottom == sCbAmyHurt.bottom,
                                  "(f) boxes_follow_collision = false: the hurtbox is (%d, %d, %d, %d), Amy's as written is (%d, %d, %d, %d)",
                                  hb->b.left, hb->b.top, hb->b.right, hb->b.bottom, sCbAmyHurt.left, sCbAmyHurt.top, sCbAmyHurt.right,
                                  sCbAmyHurt.bottom);
                        break;
                }
                done = TRUE;
            }
            break;

        case CB_PH_PICTURE: /* standing on the flat: the bottom of the picture against the feet */
            if (sCbPhT == 0) {
                CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
            } else if (CharBoxes_Settled(p, 30)) {
                s32 gap = CharBoxes_PictureBottom(p) - feet;
                if (sCbRun == CB_RUN_VAN) {
                    sCbSonicPic = gap;
                } else {
                    CB_EXPECT(sCbSonicPic != CB_NONE && ABS(gap - sCbSonicPic) <= 1,
                              "(g) the short character's borrowed pose (%s) ends %d px below its feet, Sonic's on him %d",
                              SpriteStore_AnimName(p->spriteInfoBody->s.anim), (int)gap, (int)sCbSonicPic);
                }
                CharBoxes_Dump("idle");
                done = TRUE;
            }
            break;

        case CB_PH_VIEW:
            if (sCbPhT == 0) {
                CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
            } else if (CharBoxes_Settled(p, 30)) {
                CharBoxes_CheckView(p);
                CharBoxes_Dump("box_view");
                done = TRUE;
            }
            break;

        case CB_PH_LOOPFIND: /* vanilla Sonic runs the level from its start until he runs upside down */
            if (sCbPhT == 0) {
                CharBoxes_Put(p, sCbStartX, sCbStartFeet - 4, FALSE);
                sCbA = 0; /* frames slow */
                sCbB = 0; /* spin dash (or jump) frames left */
                sCbC = 0; /* stuck in a row at the same place */
                sCbPrevFeet = -100000; /* x where it was stuck last */
                memset(sCbLoopTrace, 0, sizeof(sCbLoopTrace));
                break;
            }
            {
                s32 *tr = sCbLoopTrace[sCbPhT % 64];
                u8 rot = p->unk26;
                bool32 upright = CharBoxes_OnGround(p) && (rot <= 8 || rot >= 0xF8);
                tr[0] = x, tr[1] = feet, tr[2] = p->qSpeedGround, tr[3] = upright, tr[4] = p->layer;
                if (CharBoxes_OnGround(p) && rot >= 0x60 && rot <= 0xA0) {
                    /* upside down: the entry is the last upright, fast frame 20..63 frames before */
                    for (int back = 20; back < 64 && !sCbLoopFound; back++) {
                        const s32 *e = sCbLoopTrace[(sCbPhT - back + 6400) % 64];
                        if (e[3] && e[2] >= Q(3)) {
                            sCbLoopFound = TRUE;
                            sCbLoopLevel = sCbLevel;
                            sCbLoopLayer = (u8)e[4];
                            sCbLoopX = e[0], sCbLoopFeet = e[1], sCbLoopSpeed = (s16)e[2];
                        }
                    }
                    if (sCbLoopFound) {
                        printf("[CHARBOXES] loop: entered at (%d, %d) at speed %d/256\n", (int)sCbLoopX, (int)sCbLoopFeet, (int)sCbLoopSpeed);
                        done = TRUE;
                        break;
                    }
                }
                if (sCbB > 100) { /* a running jump: right and jump held */
                    sCbB--;
                    *keys = DPAD_RIGHT | jump;
                    if (sCbB == 100) {
                        sCbB = 0;
                    }
                } else if (sCbB > 0) { /* a spin dash: down alone (crouch), then jump tapped with down held, then let go */
                    sCbB--;
                    *keys = (sCbB >= 22) ? DPAD_DOWN : (sCbB >= 6) ? (DPAD_DOWN | ((((sCbB / 3) & 1) != 0) ? jump : 0)) : 0;
                } else {
                    *keys = DPAD_RIGHT;
                    sCbA = (CharBoxes_OnGround(p) && ABS(p->qSpeedGround) < Q(1)) ? sCbA + 1 : 0;
                    if (sCbA > 20) {
                        sCbA = 0;
                        sCbC = (ABS(x - sCbPrevFeet) < 32) ? sCbC + 1 : 0;
                        sCbPrevFeet = x;
                        /* stuck: spin dash; stuck again at the same place: jump over it instead */
                        sCbB = (sCbC % 2 == 1) ? 130 : 30;
                    }
                }
                if (sCbPhT > 6000) {
                    CB_EXPECT(FALSE, "(c) vanilla Sonic ran the level for 6000 frames without running upside down: no loop for the big box");
                    done = TRUE;
                }
            }
            break;

        case CB_PH_GAP: { /* the big box walks over a gap narrower than itself */
            const CbSpot *g = &sCbSpots[CB_SPOT_GAP];
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, g->x - hw - 8, g->y - 4, FALSE);
                    sCbA = 0;
                } else if (CharBoxes_Settled(p, 10)) {
                    CharBoxes_NextSub();
                }
            } else {
                *keys = DPAD_RIGHT;
                if (x >= g->x && x <= g->a && feet > MAX(g->y, g->b) + 2) {
                    sCbA = 1;
                }
                if (x > g->a + 40 || sCbSubT > 300) {
                    CB_EXPECT(!sCbA && x > g->a + 40, "(c) the big box (64 x 80) dropped into the gap %d px wide at (%d, %d), or did not cross it",
                              (int)(g->a - g->x), (int)g->x, (int)g->y);
                    CharBoxes_Dump("gap");
                    done = TRUE;
                }
            }
            break;
        }

        case CB_PH_STEP: { /* the big box is stopped by a step lower than itself but higher than its step depth */
            const CbSpot *s = &sCbSpots[CB_SPOT_STEP];
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, MAX(s->a + hw + 4, s->x - hw - 40), s->y - 4, FALSE);
                } else if (CharBoxes_Settled(p, 10)) {
                    CharBoxes_NextSub();
                }
            } else {
                *keys = DPAD_RIGHT;
                if (sCbSubT >= 120) {
                    CB_EXPECT(x + hw <= s->x + 1 && feet >= s->y - 2, "(c) the big box climbed a step %d px high (its side at %d, the step at %d)",
                              (int)s->b, (int)(x + hw), (int)s->x);
                    CharBoxes_Dump("step");
                    done = TRUE;
                }
            }
            break;
        }

        case CB_PH_SLOPE_BIG: { /* the big box walks up a slope */
            const CbSpot *s = &sCbSpots[CB_SPOT_SLOPE_BIG];
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, s->x, s->y - 8, FALSE);
                } else if (CharBoxes_Settled(p, 10)) {
                    sCbA = x;
                    CharBoxes_NextSub();
                }
            } else {
                *keys = DPAD_RIGHT;
                if (x >= sCbA + 48 || sCbSubT > 300) {
                    CB_EXPECT(x >= sCbA + 48, "(c) the big box did not walk up the slope at (%d, %d) (%d px)", (int)s->x, (int)s->y, (int)(x - sCbA));
                    CharBoxes_Dump("slope");
                    done = TRUE;
                }
            }
            break;
        }

        case CB_PH_LOOP: /* the big box runs round the loop vanilla Sonic found */
            if (!sCbLoopFound) {
                CB_EXPECT(FALSE, "(c) no loop to run (vanilla Sonic found none)");
                done = TRUE;
                break;
            }
            if (sCbPhT == 0) {
                CharBoxes_Put(p, sCbLoopX, sCbLoopFeet - 2, FALSE);
                p->layer = sCbLoopLayer; /* the layer Sonic ran it on */
                sCbA = 0;
            } else {
                *keys = DPAD_RIGHT;
                if (sCbA == 0 && CharBoxes_OnGround(p)) { /* down on the floor: Sonic's speed there */
                    p->qSpeedGround = sCbLoopSpeed;
                    sCbA = 1;
                }
                if (CharBoxes_OnGround(p) && p->unk26 >= 0x60 && p->unk26 <= 0xA0) {
                    CharBoxes_Dump("loop");
                    done = TRUE;
                } else if (sCbPhT > 300) {
                    CB_EXPECT(FALSE, "(c) the big box did not run round the loop entered at (%d, %d)", (int)sCbLoopX, (int)sCbLoopFeet);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_HUGE: /* the huge box walks, jumps and lands on the flat */
            if (sCbSub == 0) {
                *keys = DPAD_RIGHT;
                if (sCbSubT == 1) {
                    sCbA = x;
                }
                if (sCbSubT >= 60) {
                    CB_EXPECT(x >= sCbA + 20, "(c) the huge box did not walk on the flat (%d px)", (int)(x - sCbA));
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (sCbSubT < 10) ? jump : 0;
                if (sCbSubT == 8) {
                    CB_EXPECT(!CharBoxes_OnGround(p), "(c) the huge box did not jump");
                    CharBoxes_Dump("jump");
                }
                if (sCbSubT > 20 && CharBoxes_Settled(p, 10)) {
                    CB_EXPECT(flat->y - feet == sCbM[CB_RUN_VAN][CB_PH_LAND], "(c) the huge box landed with its bottom %d px above the floor, Sonic's %d",
                              (int)(flat->y - feet), (int)sCbM[CB_RUN_VAN][CB_PH_LAND]);
                    done = TRUE;
                } else if (sCbSubT > 240) {
                    CB_EXPECT(FALSE, "(c) the huge box did not land after its jump");
                    done = TRUE;
                }
            }
            break;

        case CB_PH_LOW: { /* the crawler under the low ceiling */
            const CbSpot *l = &sCbSpots[CB_SPOT_LOW];
            const s32 d = l->b; /* the way in: +1 right, -1 left */
            const u16 fwd = (d > 0) ? DPAD_RIGHT : DPAD_LEFT, back = (d > 0) ? DPAD_LEFT : DPAD_RIGHT;
            switch (sCbSub) {
                case 0:
                    if (sCbSubT == 1) {
                        CharBoxes_Put(p, l->x - 40 * d, l->y - 4, FALSE);
                        if (l->layer >= 0) {
                            p->layer = (u8)l->layer;
                        }
                    } else if (CharBoxes_Settled(p, 10)) {
                        CB_EXPECT(ModPlayerState_Enter(p, "charboxes.walk"), "(d) the move charboxes.walk cannot be entered");
                        CharBoxes_NextSub();
                    }
                    break;
                case 1: /* standing (12 x 36): stopped by the ceiling */
                    *keys = fwd;
                    if (sCbSubT >= 90) {
                        CB_EXPECT((d > 0) ? (x + hw <= l->x + 1) : (x - hw >= l->x - 1), "(d) the crawler's standing box went under a ceiling %d..%d px high (its side at %d, the ceiling from %d)",
                                  16, 35, (int)(x + d * hw), (int)l->x);
                        CharBoxes_NextSub();
                    }
                    break;
                case 2: /* crawling (24 x 14): passes under */
                    *keys = fwd | L_BUTTON;
                    if (sCbSubT > 4 && sCbB == 0) {
                        sCbB = 1;
                        CB_EXPECT(CharBoxes_BoxIs(p, 24, 14, NULL, PLAYER_BOX_FROM_POSE), "(d) the crawl pose does not give a 24 x 14 box (%d x %d)",
                                  2 * p->spriteOffsetX, 2 * p->spriteOffsetY);
                    }
                    if ((x - l->x) * d >= 12 || sCbSubT > 200) {
                        CB_EXPECT((x - l->x) * d >= 12, "(d) the crawl pose (24 x 14) did not pass under the ceiling at (%d, %d)", (int)l->x, (int)l->y);
                        CharBoxes_Dump("crawl");
                        sCbB = 0;
                        CharBoxes_NextSub();
                    }
                    break;
                case 3: { /* the standing pose under the ceiling: its box waits, the crawl box stays */
                    bool32 waiting = FALSE;
                    u16 ww = 0, wh = 0;
                    *keys = (sCbSubT == 12) ? B_BUTTON : 0;
                    if (sCbSubT == 10) {
                        Player_GetBox(p, NULL, NULL, NULL, NULL, &waiting, &ww, &wh);
                        CB_EXPECT(waiting && ww == 12 && wh == 36 && p->spriteOffsetX == 12 && p->spriteOffsetY == 7,
                                  "(d) under the ceiling the standing box (12 x 36) does not wait (waiting %d, %d x %d; in force %d x %d)", (int)waiting,
                                  ww, wh, 2 * p->spriteOffsetX, 2 * p->spriteOffsetY);
                    }
                    if (sCbSubT == 30) {
                        JsonValue *root = CharBoxes_Storage();
                        char key[32];
                        const JsonValue *rec;
                        snprintf(key, sizeof(key), "rec%d", (int)Json_GetNumber(root, "rec_count", 0));
                        rec = Json_Get(root, key);
                        CB_EXPECT(rec != NULL && Json_GetBool(rec, "waiting", FALSE) && strcmp(Json_GetString(rec, "wait_shape", ""), "standing") == 0
                                      && Json_GetNumber(rec, "width", 0) == 24 && Json_GetNumber(rec, "height", 0) == 14
                                      && Json_GetNumber(rec, "wait_width", 0) == 12 && Json_GetNumber(rec, "wait_height", 0) == 36,
                                  "(d) player.collision under the ceiling does not report the crawl box in force and the standing box waiting");
                        Json_Free(root);
                        CharBoxes_NextSub();
                    }
                    break;
                }
                case 4: /* out from under it: the standing box comes back */
                    *keys = back;
                    if ((x - l->x) * d < -24 || sCbSubT > 200) {
                        CB_EXPECT((x - l->x) * d < -24, "(d) the crawler did not walk out from under the ceiling");
                        CharBoxes_NextSub();
                    }
                    break;
                default:
                    if (sCbSubT == 10) {
                        CB_EXPECT(CharBoxes_BoxIs(p, 12, 36, "standing", -1), "(d) out from under the ceiling the box is %d x %d, not the standing 12 x 36",
                                  2 * p->spriteOffsetX, 2 * p->spriteOffsetY);
                    }
                    *keys = (sCbSubT > 12) ? SELECT_BUTTON : 0;
                    done = sCbSubT > 16;
                    break;
            }
            break;
        }

        case CB_PH_WIDE: /* the wide pose (40 x 28) stops 14 px sooner at the wall than the standing one */
            if (sCbSub == 0 || sCbSub == 2) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, wall->x - 40, wall->y - 4, FALSE);
                } else if (CharBoxes_Settled(p, 10)) {
                    CB_EXPECT(ModPlayerState_Enter(p, "charboxes.walk"), "(d) the move charboxes.walk cannot be entered");
                    CharBoxes_NextSub();
                }
            } else {
                *keys = DPAD_RIGHT | ((sCbSub == 3) ? R_BUTTON : 0);
                if (sCbSubT == 90) {
                    if (sCbSub == 1) {
                        sCbA = x;
                    } else {
                        CB_EXPECT(CharBoxes_BoxIs(p, 40, 28, NULL, PLAYER_BOX_FROM_POSE), "(d) the wide pose does not give a 40 x 28 box");
                        CB_EXPECT(ABS((sCbA - x) - 14) <= 1, "(d) the wide pose stopped %d px sooner at the wall, not 14", (int)(sCbA - x));
                        CharBoxes_Dump("wide");
                    }
                }
                if (sCbSubT >= 92) {
                    *keys = SELECT_BUTTON;
                    if (sCbSubT >= 96) {
                        if (sCbSub == 3) {
                            done = TRUE;
                        } else {
                            CharBoxes_NextSub();
                        }
                    }
                }
            }
            break;

        case CB_PH_POSES: /* the crawler's poses on the flat */
            switch (sCbSub) {
                case 0:
                    if (sCbSubT == 1) {
                        CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
                    } else if (CharBoxes_Settled(p, 10)) {
                        CB_EXPECT(ModPlayerState_Enter(p, "charboxes.walk"), "(d) the move charboxes.walk cannot be entered");
                        CharBoxes_NextSub();
                    }
                    break;
                case 1: /* another character's animation naming "curled": this character's curled */
                    *keys = DPAD_DOWN;
                    if (sCbSubT == 10) {
                        CB_EXPECT(CharBoxes_BoxIs(p, 12, 24, "curled", PLAYER_BOX_FROM_POSE),
                                  "(d) charboxes.short.ball (\"curled\") on the crawler gives %d x %d, not its own curled 12 x 24", 2 * p->spriteOffsetX,
                                  2 * p->spriteOffsetY);
                        CharBoxes_Dump("ball");
                    }
                    if (sCbSubT >= 12) {
                        CharBoxes_NextSub();
                    }
                    break;
                case 2: /* the taller pose in the open */
                    *keys = DPAD_UP;
                    if (sCbSubT == 10) {
                        CB_EXPECT(CharBoxes_BoxIs(p, 12, 48, NULL, PLAYER_BOX_FROM_POSE), "(d) the high pose gives %d x %d, not 12 x 48", 2 * p->spriteOffsetX,
                                  2 * p->spriteOffsetY);
                        CharBoxes_NextSub();
                    }
                    break;
                case 3: /* its own steps.lua: a box per step, as written */
                    *keys = L_BUTTON | DPAD_UP;
                    sCbA |= CharBoxes_BoxIs(p, 20, 30, NULL, PLAYER_BOX_FROM_POSE) ? 1 : 0;
                    sCbA |= CharBoxes_BoxIs(p, 16, 20, NULL, PLAYER_BOX_FROM_POSE) ? 2 : 0;
                    if (sCbSubT >= 75) {
                        CB_EXPECT(sCbA == 3, "(d) the crawler's steps.lua did not give both its boxes, 20 x 30 and 16 x 20 (seen 0x%X)", (unsigned)sCbA);
                        CharBoxes_NextSub();
                    }
                    break;
                case 4: { /* its own animation: hurt and attack boxes as written */
                    const Sprite2 *s = &p->spriteInfoBody->s;
                    *keys = L_BUTTON | R_BUTTON | ((sCbSubT == 12) ? B_BUTTON : 0);
                    if (sCbSubT == 10) {
                        const Rect16 *h = &s->hitboxes[0].b, *a = &s->hitboxes[1].b;
                        CB_EXPECT(HITBOX_IS_ACTIVE(s->hitboxes[0]) && h->left == -9 && h->top == -20 && h->right == 9 && h->bottom == 18,
                                  "(f) the crawler's own hurtbox is (%d, %d, %d, %d), written (-9, -20, 9, 18)", h->left, h->top, h->right, h->bottom);
                        /* written (-16, -6, -4, 6), as the pose is drawn (facing left); facing right the game mirrors it */
                        s16 wl = (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? 4 : -16, wr = (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? 16 : -4;
                        CB_EXPECT(HITBOX_IS_ACTIVE(s->hitboxes[1]) && a->left == wl && a->top == -6 && a->right == wr && a->bottom == 6,
                                  "(f) the crawler's own attack box is (%d, %d, %d, %d), written (-16, -6, -4, 6): (%d, -6, %d, 6) facing %s", a->left,
                                  a->top, a->right, a->bottom, wl, wr, (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? "right" : "left");
                    }
                    if (sCbSubT == 30) {
                        JsonValue *root = CharBoxes_Storage();
                        char key[32];
                        const JsonValue *rec, *h;
                        snprintf(key, sizeof(key), "rec%d", (int)Json_GetNumber(root, "rec_count", 0));
                        rec = Json_Get(root, key);
                        h = (rec != NULL) ? Json_Get(rec, "hurtbox") : NULL;
                        CB_EXPECT(h != NULL && h->type == JSON_ARRAY && h->count == 4 && h->items[0]->numVal == -9 && h->items[1]->numVal == -20
                                      && h->items[2]->numVal == 9 && h->items[3]->numVal == 18,
                                  "(f) player:box(\"hurtbox\") does not give the crawler's own hurtbox as written");
                        Json_Free(root);
                        CharBoxes_NextSub();
                    }
                    break;
                }
                case 5: /* the 300 px attack box: an enemy 290 px ahead is hit */
                    *keys = R_BUTTON | DPAD_UP;
                    if (sCbSubT == 6) {
                        s32 ex = x + 290, ey = I(p->qWorldY);
                        sCbC = (s32)CharBoxes_StoredNumber("enemies_defeated", 0);
                        CB_EXPECT(sub_8010288(CharBoxes_FakeSprite(-4, -4, 4, 4), ex + 4, ey, 0, p),
                                  "(f) the attack box reaching 300 px does not touch a box 290..298 px ahead");
                        memset(&sCbMe, 0, sizeof(sCbMe));
                        sCbMe.x = (u8)((ex % CAM_REGION_WIDTH) / TILE_WIDTH);
                        sCbMe.y = (u8)((ey % CAM_REGION_WIDTH) / TILE_WIDTH);
                        TestSpawn_Buzzer(&sCbMe, (u16)(ex / CAM_REGION_WIDTH), (u16)(ey / CAM_REGION_WIDTH), 0);
                    }
                    if (sCbSubT == 40) {
                        CharBoxes_Dump("reach");
                    }
                    if (sCbSubT > 10 && (sCbSubT % 10) == 0) {
                        if (CharBoxes_StoredNumber("enemies_defeated", 0) > sCbC) {
                            CharBoxes_NextSub();
                            break;
                        }
                    }
                    if (sCbSubT > 120) {
                        CB_EXPECT(FALSE, "(f) the enemy 290 px ahead was not defeated by the 300 px attack box");
                        CharBoxes_NextSub();
                    }
                    break;
                default:
                    *keys = (sCbSubT < 6) ? SELECT_BUTTON : 0;
                    done = sCbSubT > 10;
                    break;
            }
            break;

        case CB_PH_CRAWL: /* (h) player:set_collision("crawl") from a Lua move keeps the feet */
            if (sCbSub == 0) {
                if (sCbSubT == 1) {
                    CharBoxes_Put(p, flat->x, flat->y - 4, FALSE);
                } else if (CharBoxes_Settled(p, 10)) {
                    sCbA = feet;
                    CB_EXPECT(ModPlayerState_Enter(p, "charboxes.crawl_shape"), "(h) the move charboxes.crawl_shape cannot be entered");
                    CharBoxes_NextSub();
                }
            } else if (sCbSub == 1) {
                if (sCbSubT == 2) {
                    CB_EXPECT(CharBoxes_BoxIs(p, 24, 14, "crawl", PLAYER_BOX_FROM_MOVE) && feet == sCbA,
                              "(h) after player:set_collision(\"crawl\") the box is %d x %d with the feet at %d (before: 12 x 36, %d)", 2 * p->spriteOffsetX,
                              2 * p->spriteOffsetY, (int)feet, (int)sCbA);
                    CharBoxes_Dump("crawl_shape");
                }
                if (sCbSubT == 30) {
                    JsonValue *root = CharBoxes_Storage();
                    CB_EXPECT(Json_GetBool(root, "crawl_set", FALSE) && strcmp(Json_GetString(root, "crawl_shape", ""), "crawl") == 0
                                  && Json_GetNumber(root, "crawl_width", 0) == 24 && Json_GetNumber(root, "crawl_height", 0) == 14
                                  && strcmp(Json_GetString(root, "crawl_from", ""), "move") == 0
                                  && Json_GetNumber(root, "crawl_feet_before", -1) == Json_GetNumber(root, "crawl_feet_after", -2)
                                  && strcmp(Json_GetString(root, "crawl_later_shape", ""), "crawl") == 0
                                  && Json_GetNumber(root, "crawl_later_feet", -1) == Json_GetNumber(root, "crawl_feet_before", -2)
                                  && Json_GetBool(root, "crawl_unknown_refused", FALSE),
                              "(h) player.collision in the Lua move does not report the crawl shape in force with the feet kept (or an unknown "
                              "shape was taken)");
                    Json_Free(root);
                    CharBoxes_NextSub();
                }
            } else {
                *keys = (sCbSubT < 4) ? SELECT_BUTTON : 0;
                if (sCbSubT == 10) {
                    CB_EXPECT(CharBoxes_BoxIs(p, 12, 36, "standing", -1) && feet == sCbA,
                              "(h) back in the ground state the box is %d x %d with the feet at %d (the standing 12 x 36 at %d)", 2 * p->spriteOffsetX,
                              2 * p->spriteOffsetY, (int)feet, (int)sCbA);
                    done = TRUE;
                }
            }
            break;

        case CB_PH_GLIDE: /* Knuckles' glide on the glider: its glide shape, its own pose on it */
            if (sCbPhT == 0) {
                CharBoxes_Put(p, flat->x - 40, flat->y - 4, FALSE);
                sCbA = 0;
                break;
            }
            if (sCbSub == 0) {
                if (CharBoxes_Settled(p, 10)) {
                    CharBoxes_NextSub();
                }
                break;
            }
            *keys = (sCbSubT <= 4) ? jump : (sCbSubT >= 14 && sCbSubT < 70) ? (jump | DPAD_RIGHT) : 0;
            if (CharBoxes_StateIs(p, "knuckles.glide") && sCbA == 0 && sCbSubT > 20) {
                const char *name = NULL;
                int idx = -1;
                s32 gap = CharBoxes_PictureBottom(p) - feet;
                Player_GetBox(p, NULL, NULL, &idx, NULL, NULL, NULL, NULL);
                name = (def != NULL && ModChar_ShapeAt(def, idx) != NULL) ? ModChar_ShapeAt(def, idx)->name : "";
                sCbA = 1;
                CB_EXPECT(CharBoxes_BoxIs(p, 20, 20, "glide", -1), "(h) gliding, the glider's box is %d x %d (shape '%s'), not its own glide 20 x 20",
                          2 * p->spriteOffsetX, 2 * p->spriteOffsetY, name);
                CB_EXPECT(ABS(gap) <= 1, "(g) gliding, the glider's own pose ends %d px from the bottom of its box", (int)gap);
                CharBoxes_Dump("glide");
            }
            if (sCbSubT > 90) {
                CB_EXPECT(sCbA, "(h) the glider never glided (Knuckles' glide on jump in the air)");
                done = TRUE;
            }
            break;

        case CB_PH_PAIR: { /* the tall partner follows the short leader, both on the ground */
            Player *q = &gPlayers[p->charFlags.partnerIndex];
            const CbSpot *f = &sCbSpots[CB_SPOT_FLAT_BIG];
            if (sCbPhT == 0) {
                CharBoxes_Put(p, f->x - 30, f->y - 4, FALSE);
                CharBoxes_Put(q, f->x - 50, f->y - 4, FALSE);
                sCbA = 0;
                sCbB = 0;
                break;
            }
            *keys = (sCbPhT > 90 && sCbPhT < 110) ? DPAD_RIGHT : 0;
            if (sCbPhT > 60 && CharBoxes_OnGround(p) && CharBoxes_OnGround(q) && ABS(I(q->qWorldX) - f->x) < 56 && ABS(x - f->x) < 56) {
                s32 lg = f->y - CharBoxes_Feet(p), pg = f->y - CharBoxes_Feet(q);
                sCbA++;
                if (ABS(lg - sCbM[CB_RUN_VAN][CB_PH_LAND]) > 1 || ABS(pg - sCbM[CB_RUN_VAN][CB_PH_LAND]) > 1) {
                    sCbB++;
                    if (sCbB == 1) {
                        printf("[CHARBOXES] (i) frame %d: the leader's box %d px above the floor, the partner's %d (Sonic's %d)\n", sCbPhT, (int)lg,
                               (int)pg, (int)sCbM[CB_RUN_VAN][CB_PH_LAND]);
                    }
                }
            }
            if (sCbPhT == 150) {
                CharBoxes_Dump("pair");
            }
            if (sCbPhT >= 200) {
                CB_EXPECT(sCbA >= 30 && sCbB == 0, "(i) the short leader and the tall partner were both on the flat %d frames, %d of them not with the "
                                                   "bottom of the box on the floor",
                          sCbA, sCbB);
                done = TRUE;
            }
            break;
        }

        case CB_PH_TALLER: /* (a) Sonic from charboxes.taller's characters/sonic.lua */
            CB_EXPECT(CharBoxes_BoxIs(p, 12, CB_TALLER_H, "standing", -1), "(a) Sonic's box with the test copy of sonic.lua is %d x %d, not 12 x %d",
                      2 * p->spriteOffsetX, 2 * p->spriteOffsetY, CB_TALLER_H);
            done = TRUE;
            break;

        default:
            done = TRUE;
            break;
    }
    if (sCbPhT >= CB_PHASE_MAX && !done && ph != CB_PH_LOOPFIND) {
        CB_EXPECT(FALSE, "%s run: phase %s did not finish in %d frames", kCbRunNames[sCbRun], kCbPhaseNames[ph], CB_PHASE_MAX);
        done = TRUE;
    }
    if (ph == CB_PH_LOOPFIND && sCbPhT > 6100) {
        done = TRUE;
    }
    return done;
}

/* ---- the comparisons with vanilla Sonic, after the runs ---- */

static void CharBoxes_Compare(int run, int ph, s32 tol, const char *what)
{
    s32 v = sCbM[CB_RUN_VAN][ph], m = sCbM[run][ph];
    CB_EXPECT(v != CB_NONE && m != CB_NONE && ABS(m - v) <= tol, "%s: %s run %d px, vanilla Sonic %d px", what, kCbRunNames[run], (int)m, (int)v);
}

static void CharBoxes_CompareRun(int run)
{
    CharBoxes_Compare(run, CB_PH_LAND, 0, "(b) landing on flat ground: the floor below the bottom of the box");
    CharBoxes_Compare(run, CB_PH_ROLL, 0, "(b) curling and uncurling on the flat: the feet moved by");
    CB_EXPECT(sCbM2[run][CB_PH_ROLL] == 1, "(b) %s run: it never rolled (down while running)", kCbRunNames[run]);
    CharBoxes_Compare(run, CB_PH_CEIL_JUMP, 1, "(b) jumping (curled) into a ceiling: the top of the box below the ceiling");
    CharBoxes_Compare(run, CB_PH_CEIL_UP, 1, "(b) launched (standing) into a ceiling: the top of the box below the ceiling");
    CharBoxes_Compare(run, CB_PH_WALL, 1, "(b) walked into a wall: the side of the box from the wall");
    CB_EXPECT(sCbM2[run][CB_PH_WALL] >= sCbM2[CB_RUN_VAN][CB_PH_WALL] - 1, "(b) %s run: the side of the box went %d px into the wall",
              kCbRunNames[run], (int)-sCbM2[run][CB_PH_WALL]);
    CharBoxes_Compare(run, CB_PH_WALL_ROLL, 1, "(b) rolled into a wall: the side of the box from the wall");
    {
        /* landing on the slope where Sonic landed (the same x: the same box width) */
        s32 dv = sCbM[CB_RUN_VAN][CB_PH_SLOPE], dm = sCbM[run][CB_PH_SLOPE];
        CB_EXPECT(dv != CB_NONE && dm != CB_NONE && sCbM2[run][CB_PH_SLOPE] == sCbM2[CB_RUN_VAN][CB_PH_SLOPE] && ABS(dm - dv) <= 1,
                  "(b) landing on the slope: the bottom of the box at %d (x %d), Sonic's at %d (x %d)", (int)dm, (int)sCbM2[run][CB_PH_SLOPE], (int)dv,
                  (int)sCbM2[CB_RUN_VAN][CB_PH_SLOPE]);
    }
    {
        int common = 0, off = 0;
        for (int i = 0; i < 128; i++) {
            if (sCbSlope[run][i] != CB_NONE && sCbSlope[CB_RUN_VAN][i] != CB_NONE) {
                common++;
                if (ABS(sCbSlope[run][i] - sCbSlope[CB_RUN_VAN][i]) > 1) {
                    off++;
                }
            }
        }
        CB_EXPECT(common >= 16 && off == 0, "(b) walking up the slope: %d of %d columns with the bottom of the box not where Sonic's was", off, common);
    }
    CharBoxes_Compare(run, CB_PH_GRAV, 0, "(b) gravity switched, landing on the ceiling: the ceiling from the box");
    {
        s32 v = sCbM2[CB_RUN_VAN][CB_PH_GRAV], m = sCbM2[run][CB_PH_GRAV];
        CB_EXPECT(v != CB_NONE && m != CB_NONE && ABS(m - v) <= 1, "(b) gravity switched, jumping into the floor: %s run %d px, Sonic %d px",
                  kCbRunNames[run], (int)m, (int)v);
    }
    CharBoxes_Compare(run, CB_PH_RING, 1, "(e) a ring taken: the bottom of the box against the ring");
    CharBoxes_Compare(run, CB_PH_SPRING, 1, "(e) a spring: the bottom of the box when it throws");
    CharBoxes_Compare(run, CB_PH_SPIKES, 1, "(e) spikes: the bottom of the box on them");
    CharBoxes_Compare(run, CB_PH_ITEMBOX, 1, "(e) an item box: the bottom of the box on it");
    CharBoxes_Compare(run, CB_PH_RAMP, 1, "(e) a ramp: the bottom of the box on it");
    CharBoxes_Compare(run, CB_PH_RAIL, 1, "(e) a grind rail: the bottom of the box on it");
    CharBoxes_Compare(run, CB_PH_SEESAW, 1, "(e) a seesaw: the bottom of the box on it");
    CharBoxes_Compare(run, CB_PH_BRIDGE, 1, "(e) a bridge: the bottom of the box on it");
    CharBoxes_Compare(run, CB_PH_BUBBLE, 2, "(e) an air bubble taken: the bubble's top against the bottom of the box");
    CharBoxes_Compare(run, CB_PH_DUST, 2, "(e) skid dust: below the bottom of the box by");
}

/* ---- the fixtures ---- */

static void CharBoxes_RemoveFiles(void)
{
    ModLoader_RemoveFixtureMod(CB_MAIN_DIR);
    ModLoader_RemoveFixtureMod(CB_TALLER_DIR);
}

/* charboxes.taller: the folder, and characters/sonic.lua made from the game's file with the standing
 * height changed (so it never falls behind the game's file). */
static bool32 CharBoxes_InstallTaller(void)
{
    char dir[1024], path[1200];
    FILE *in, *out;
    char *src;
    long size;
    char *at;
    const char *kFrom = "standing = { 12, 28 }";
    bool32 ok = FALSE;
    if (!ModLoader_InstallFixtureMod("tests/mods/charboxes_taller", CB_TALLER_DIR)) {
        return FALSE;
    }
    in = fopen("data/lua/characters/sonic.lua", "rb");
    if (in == NULL) {
        return FALSE;
    }
    fseek(in, 0, SEEK_END);
    size = ftell(in);
    fseek(in, 0, SEEK_SET);
    src = (char *)calloc(1, (size_t)size + 1);
    if (src != NULL && fread(src, 1, (size_t)size, in) == (size_t)size && (at = strstr(src, kFrom)) != NULL) {
        ModLoader_GetModsDir(dir, sizeof(dir));
        snprintf(path, sizeof(path), "%s/%s/characters", dir, CB_TALLER_DIR);
        mkdir(path, 0755);
        snprintf(path, sizeof(path), "%s/%s/characters/sonic.lua", dir, CB_TALLER_DIR);
        out = fopen(path, "wb");
        if (out != NULL) {
            fwrite(src, 1, (size_t)(at - src), out);
            fprintf(out, "standing = { 12, %d }", CB_TALLER_H);
            fputs(at + strlen(kFrom), out);
            ok = fclose(out) == 0;
        }
    }
    free(src);
    fclose(in);
    return ok;
}

static void CharBoxes_Restore(void)
{
    char path[1024], rel[256];
    static const char *const kIds[] = { CB_MAIN_ID, CB_TALLER_ID };
    CharBoxes_Unspawn();
    CharBoxes_RemoveFiles();
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    ModLoader_RestoreEnabled(&sCbSaved);
    ModLoader_SaveOrder();
    ModLoader_Reload();
    for (size_t k = 0; k < ARRAY_COUNT(kIds); k++) {
        snprintf(rel, sizeof(rel), "mod_data/%s.json", kIds[k]);
        Platform_BuildPrefFilePath(path, sizeof(path), rel);
        remove(path);
    }
}

/* Before the runs: the fixture loads; the refusals and the warning (h, j); the spots. */
static void CharBoxes_Begin(void)
{
    static const char *const kChars[] = { "charboxes.short", "charboxes.tall", "charboxes.tall_fixed", "charboxes.big", "charboxes.huge",
                                          "charboxes.crawler", "charboxes.glider", "charboxes.odd" };
    for (int r = 0; r < CB_RUN_COUNT; r++) {
        for (int i = 0; i < CB_PH_END; i++) {
            sCbM[r][i] = CB_NONE;
            sCbM2[r][i] = CB_NONE;
        }
        for (int i = 0; i < 128; i++) {
            sCbSlope[r][i] = CB_NONE;
        }
    }
    sCbSonicTop = sCbAmyTop = sCbSonicPic = CB_NONE;
    sCbLoopFound = FALSE;
    BoxView_Set(TRUE); /* the noted sprites (dust, bubbles) and case k */

    ModConsole_Clear();
    CB_EXPECT(ModLoader_InstallFixtureMod("tests/mods/charboxes", CB_MAIN_DIR), "could not install the fixture from tests/mods (run from the repository root)");
    CB_EXPECT(Check_ApplyOnly(CB_MAIN_ID), "charboxes.main is not in the mods folder");
    CB_EXPECT(ModLua_FindMod(CB_MAIN_ID) >= 0 && ModLua_IsModActive(ModLua_FindMod(CB_MAIN_ID)), "charboxes.main did not load");
    for (size_t i = 0; i < ARRAY_COUNT(kChars); i++) {
        CB_EXPECT(ModChar_Find(kChars[i]) >= NUM_CHARACTERS, "the fixture's character %s was not added", kChars[i]);
    }

    /* (h) the move without its shape; (j) the refusals and the warning */
    CB_EXPECT(ModChar_Find("charboxes.noglide") < 0, "(h) charboxes.noglide, Knuckles' glide without a glide shape, was added");
    CB_EXPECT(ModConsole_Has("characters/charboxes/noglide.lua"), "(h) the console does not report characters/charboxes/noglide.lua");
    CharBoxes_ExpectMessage("(h) Knuckles' glide without a glide shape", "err_noglide", CB_MSG_NOGLIDE_SHAPE);
    CharBoxes_ExpectMessage("(h) Knuckles' glide without a glide shape", "err_noglide", CB_MSG_NOGLIDE_MOVE);
    CharBoxes_ExpectMessage("(j) a size past its limit", "err_size", CB_MSG_SIZE);
    CharBoxes_ExpectMessage("(j) an unknown shape name", "err_shape", CB_MSG_SHAPE);
    CharBoxes_ExpectMessage("(j) a box edge past its limit", "err_edge", CB_MSG_EDGE);
    CharBoxes_ExpectMessage("(j) a collision size past its limit in an animation", "err_anim_size", CB_MSG_ANIM_SIZE);
    CharBoxes_ExpectMessage("(j) the old name hitbox", "err_oldname", CB_MSG_OLDNAME);
    CB_EXPECT(ModConsole_Has(CB_MSG_ODD), "(j) an odd size gives no warning (\"" CB_MSG_ODD "\")");
    {
        int odd = ModChar_Find("charboxes.odd");
        const ModCharDef *d = (odd >= 0) ? ModChar_Get(odd) : NULL;
        int idx = (d != NULL) ? ModChar_FindShape(d, "standing") : -1;
        CB_EXPECT(idx >= 0 && d->shapes[idx].w == 14 && d->shapes[idx].h == 28, "(j) the odd standing width 13 was not rounded up to 14");
        CB_EXPECT(CharBoxes_StoredNumber("odd_width", 0) == 14, "(j) sa3.characters.get gives the odd width as %g, not 14",
                  CharBoxes_StoredNumber("odd_width", 0));
    }
    CharBoxes_ChooseLevel();
}

/* Starts run `run` as `rosterId` with partner `partnerId` (-1: Tails). */
static void CharBoxes_StartRun(int run, int rosterId, int partnerId)
{
    sCbRun = run;
    sCbT = 0;
    sCbControl = -1;
    sCbRoster = rosterId;
    sCbPartner = (partnerId >= 0) ? partnerId : ModChar_Find("tails");
    sCbPhase = 0;
    sCbPhT = 0;
    sCbSub = 0;
    sCbSubT = 0;
    sCbSettle = 0;
    sCbInside = 0;
    sCbTask = NULL;
    CB_EXPECT(rosterId >= 0, "%s run: its character is not there", kCbRunNames[run]);
    PrepareTestStageWithPair(sCbLevel, ASPECT_3_2, 1.0f, (u8)MAX(rosterId, 0), (u8)sCbPartner);
    ModChar_SetPlayerChar(PLAYER_1, MAX(rosterId, 0));
    ModChar_SetPlayerChar(PLAYER_2, sCbPartner);
    gPseudoRandom = 0x5A3C3;
}

/* The checks between the runs and after the last; FALSE when the check is over. */
static bool32 CharBoxes_NextRun(void)
{
    switch (sCbRun) {
        case -1:
            CharBoxes_Begin();
            CharBoxes_StartRun(CB_RUN_VAN, CHARACTER_SONIC, -1);
            return TRUE;
        case CB_RUN_VAN:
            CharBoxes_StartRun(CB_RUN_SHORT, ModChar_Find("charboxes.short"), -1);
            return TRUE;
        case CB_RUN_SHORT:
            CharBoxes_CompareRun(CB_RUN_SHORT);
            CharBoxes_StartRun(CB_RUN_AMY, CHARACTER_AMY, -1);
            return TRUE;
        case CB_RUN_AMY:
            CharBoxes_StartRun(CB_RUN_TALL, ModChar_Find("charboxes.tall"), -1);
            return TRUE;
        case CB_RUN_TALL:
            CharBoxes_CompareRun(CB_RUN_TALL);
            CharBoxes_StartRun(CB_RUN_TALLFIX, ModChar_Find("charboxes.tall_fixed"), -1);
            return TRUE;
        case CB_RUN_TALLFIX:
            CharBoxes_StartRun(CB_RUN_BIG, ModChar_Find("charboxes.big"), -1);
            return TRUE;
        case CB_RUN_BIG:
            CharBoxes_Compare(CB_RUN_BIG, CB_PH_LAND, 0, "(c) the big box landing on flat ground: the floor below the bottom of the box");
            sCbM[CB_RUN_VAN][CB_PH_WALL_BIG] = sCbM[CB_RUN_VAN][CB_PH_WALL];
            CharBoxes_Compare(CB_RUN_BIG, CB_PH_WALL_BIG, 1, "(c) the big box walked into a wall: the side of the box from the wall");
            CB_EXPECT(sCbInside == 0, "(c) the big box had terrain inside it on %d frames", sCbInside);
            CharBoxes_StartRun(CB_RUN_HUGE, ModChar_Find("charboxes.huge"), -1);
            return TRUE;
        case CB_RUN_HUGE:
            CharBoxes_Compare(CB_RUN_HUGE, CB_PH_LAND, 0, "(c) the huge box landing on flat ground: the floor below the bottom of the box");
            sCbM[CB_RUN_VAN][CB_PH_WALL_HUGE] = sCbM[CB_RUN_VAN][CB_PH_WALL];
            CharBoxes_Compare(CB_RUN_HUGE, CB_PH_WALL_HUGE, 2, "(c) the huge box walked into a wall: the side of the box from the wall");
            CB_EXPECT(sCbInside == 0, "(c) the huge box had terrain inside it on %d frames", sCbInside);
            CharBoxes_StartRun(CB_RUN_CRAWLER, ModChar_Find("charboxes.crawler"), -1);
            return TRUE;
        case CB_RUN_CRAWLER:
            CharBoxes_Compare(CB_RUN_CRAWLER, CB_PH_LAND, 0, "(d) the crawler landing: the floor below the bottom of the box");
            CharBoxes_ExpectMessage("(j) player:hitbox", "err_player_hitbox", CB_MSG_PLAYER_HITBOX);
            CharBoxes_ExpectMessage("(j) player.sprite_offset_x", "err_sprite_offset", CB_MSG_SPRITE_OFFSET);
            CharBoxes_StartRun(CB_RUN_GLIDER, ModChar_Find("charboxes.glider"), -1);
            return TRUE;
        case CB_RUN_GLIDER:
            CharBoxes_StartRun(CB_RUN_PAIR, ModChar_Find("charboxes.short"), ModChar_Find("charboxes.tall"));
            return TRUE;
        case CB_RUN_PAIR:
            /* (a) Sonic's file with another standing height, from a folder: no rebuild */
            Check_StopGame();
            CB_EXPECT(CharBoxes_InstallTaller(), "(a) could not make charboxes.taller from data/lua/characters/sonic.lua (no \"standing = { 12, 28 }\")");
            CB_EXPECT(Check_ApplyOnly(CB_TALLER_ID), "(a) charboxes.taller is not in the mods folder");
            CharBoxes_StartRun(CB_RUN_TALLER, CHARACTER_SONIC, -1);
            return TRUE;
        case CB_RUN_TALLER:
            CharBoxes_Compare(CB_RUN_TALLER, CB_PH_LAND, 0, "(a) Sonic 12 x 34 landing: the floor below the bottom of the box");
            /* launched into the ceiling: the top of the 34 px box at it, as the 28 px box's is */
            CharBoxes_Compare(CB_RUN_TALLER, CB_PH_CEIL_UP, 1, "(a) Sonic 12 x 34 launched into a ceiling: the top of the box below the ceiling");
            /* a reset without the fixtures: the game's content as it was */
            CharBoxes_RemoveFiles();
            ModConsole_Clear();
            Check_ApplyOnly(NULL);
            {
                const ModCharDef *sonic = ModChar_Get(CHARACTER_SONIC);
                int idx = (sonic != NULL) ? ModChar_FindShape(sonic, "standing") : -1;
                CB_EXPECT(ModChar_GetCount() == NUM_CHARACTERS && ModChar_Find("charboxes.short") < 0,
                          "after a reset without the fixtures: %d characters, or a fixture's character is left", ModChar_GetCount());
                CB_EXPECT(idx >= 0 && sonic->shapes[idx].w == 12 && sonic->shapes[idx].h == 28, "after a reset without the fixtures Sonic is not 12 x 28 standing");
                CB_EXPECT(ModChar_FindShapeName("crawl") < 0 && SpriteStore_FindAnim("charboxes.crawler.crawl") < 0 && ModChar_FindSlot("walk_crawl") < 0,
                          "after a reset without the fixtures the fixture's shape, animations or slots are left");
                CB_EXPECT(ModConsole_ErrorCount() == 0, "%d errors in the console after a reset without the fixtures", ModConsole_ErrorCount());
            }
            return FALSE;
    }
    return FALSE;
}

/* Returns -1 while running, else 1 (pass) / 0 (fail). */
static int RunHeadlessCharBoxesStep(int frame, u16 *outKeys)
{
    Player *p = &gPlayers[PLAYER_1];
    bool32 control;

    if (frame == 0) {
        sCbOk = TRUE;
        sCbRun = -1;
        ModLoader_SnapshotEnabled(&sCbSaved);
        Check_StopGame();
        CharBoxes_NextRun();
        if (!sCbOk && sCbRun == CB_RUN_VAN && ModChar_Find("charboxes.short") < 0) {
            CharBoxes_Restore();
            return 0;
        }
        return -1;
    }

    sCbT++;
    control = sCbT > 150 && gInGameplayStage && !(p->moveState & MOVESTATE_IGNORE_INPUT);
    if (sCbControl < 0) {
        if (control && CharBoxes_OnGround(p)) {
            sCbControl = sCbT;
            sCbStartX = I(p->qWorldX);
            sCbStartFeet = CharBoxes_Feet(p);
            sCbLayer = p->layer;
            gStageData.rings = 10;
            CB_EXPECT(ModChar_GetPlayerChar(p) == sCbRoster, "%s run: player 1 is character %d, expected %d", kCbRunNames[sCbRun], ModChar_GetPlayerChar(p),
                      sCbRoster);
        } else if (sCbT > 900) {
            CB_EXPECT(FALSE, "%s run: never got control of the player", kCbRunNames[sCbRun]);
            CharBoxes_Restore();
            return 0;
        }
        return -1;
    }

    /* the stage's enemies leave the players alone; the partner waits out of the way (but in case i) */
    p->framesInvulnerable = 60;
    if (sCbRun != CB_RUN_PAIR) {
        Player *q = &gPlayers[p->charFlags.partnerIndex];
        q->qWorldX = p->qWorldX - Q(320);
        q->qWorldY = p->qWorldY - Q(200);
        q->qSpeedAirX = q->qSpeedAirY = q->qSpeedGround = 0;
    } else {
        gPlayers[p->charFlags.partnerIndex].framesInvulnerable = 60;
    }
    if (sCbRun == CB_RUN_BIG || sCbRun == CB_RUN_HUGE) {
        int n = CharBoxes_Inside(p);
        if (n > 0 && CharBoxes_PhaseId() != CB_PH_LOOP && sCbPhT > 0) {
            if (sCbInside == 0) {
                printf("[CHARBOXES] (c) %s run, %s: terrain inside the box at (%d, %d)\n", kCbRunNames[sCbRun], kCbPhaseNames[CharBoxes_PhaseId()],
                       (int)I(p->qWorldX), (int)I(p->qWorldY));
                CharBoxes_Dump("inside");
            }
            sCbInside++;
        }
    }

    {
        /* each spot is in its own level: a phase on another level starts the run's stage there */
        int ph = CharBoxes_PhaseId(), spot = CharBoxes_PhaseSpot(ph);
        u16 want = (ph == CB_PH_LOOPFIND) ? (u16)LEVEL_INDEX(ZONE_1, ACT_1)
                   : (ph == CB_PH_LOOP)   ? (sCbLoopFound ? sCbLoopLevel : sCbLevel)
                   : sCbSpots[spot].found ? sCbSpots[spot].level
                                          : sCbLevel;
        if (sCbPhT == 0 && sCbSub == 0 && sCbSubT == 0 && want != sCbLevel) {
            int phase = sCbPhase;
            *outKeys = 0;
            CharBoxes_Unspawn();
            Check_StopGame();
            sCbLevel = want;
            CharBoxes_StartRun(sCbRun, sCbRoster, sCbPartner);
            sCbPhase = phase;
            return -1;
        }
    }
    /* The stage's own objects stay away from the spots (the entity manager spawns none while bit 0 of
     * stageFlags is set; those already out despawn as the camera leaves them), except while running
     * the level for its loop, which needs them (layer switches). */
    if (CharBoxes_PhaseId() == CB_PH_LOOPFIND || CharBoxes_PhaseId() == CB_PH_LOOP) {
        gStageData.stageFlags &= ~1;
    } else {
        gStageData.stageFlags |= 1;
    }
    if (p->moveState & MOVESTATE_DEAD) {
        /* a death ends the phase: the run starts its stage again from the next phase */
        int next = sCbPhase + 1, run = sCbRun;
        CB_EXPECT(FALSE, "%s run: the player died in phase %s at (%d, %d)", kCbRunNames[sCbRun], kCbPhaseNames[CharBoxes_PhaseId()],
                  (int)I(p->qWorldX), (int)I(p->qWorldY));
        *outKeys = 0;
        CharBoxes_Unspawn();
        Check_StopGame();
        if (kCbPhases[run][next] != CB_PH_END) {
            CharBoxes_StartRun(run, sCbRoster, sCbPartner);
            sCbPhase = next;
            return -1;
        }
        if (CharBoxes_NextRun()) {
            return -1;
        }
        CharBoxes_Restore();
        return 0;
    }
    *outKeys = 0;
    if (getenv("CHARBOXES_TRACE") != NULL) {
        printf("[CB] %s %s t%d sub%d (%d,%d) feet %d off %d,%d air %d rot %d state %s ms %08X spd %d,%d,%d\n", kCbRunNames[sCbRun],
               kCbPhaseNames[CharBoxes_PhaseId()], sCbPhT, sCbSub, (int)I(p->qWorldX), (int)I(p->qWorldY), (int)CharBoxes_Feet(p),
               p->spriteOffsetX, p->spriteOffsetY, (p->moveState & MOVESTATE_IN_AIR) ? 1 : 0, p->unk26,
               ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "?", (unsigned)p->moveState, p->qSpeedAirX, p->qSpeedAirY,
               p->qSpeedGround);
    }
    if (CharBoxes_Phase(p, outKeys)) {
        if (getenv("CHARBOXES_TRACE") != NULL || sCbPhT >= CB_PHASE_MAX) {
            printf("[CHARBOXES] %s run: %s ends after %d frames at (%d, %d), state %s\n", kCbRunNames[sCbRun], kCbPhaseNames[CharBoxes_PhaseId()],
                   sCbPhT, (int)I(p->qWorldX), (int)I(p->qWorldY), ModPlayerState_ActiveName(p) ? ModPlayerState_ActiveName(p) : "?");
        }
        sCbPhase++;
        sCbPhT = 0;
        sCbSub = 0;
        sCbSubT = 0;
        sCbSettle = 0;
        sCbA = sCbB = sCbC = 0;
        if (kCbPhases[sCbRun][sCbPhase] != CB_PH_END) {
            return -1;
        }
    } else {
        sCbPhT++;
        return -1;
    }

    /* the run is over: the next, or the end */
    *outKeys = 0;
    CharBoxes_Unspawn();
    Check_StopGame();
    if (CharBoxes_NextRun()) {
        return -1;
    }
    CharBoxes_Restore();
    if (sCbOk) {
        printf("[CHARBOXES] PASS (a) Sonic's standing height from a file; (b) short and tall on floors, ceilings, walls, a slope and "
               "with gravity switched; (c) big over a gap, at walls, a step, a slope and a loop, huge on the flat and at a wall; (d) "
               "boxes per pose, waiting, per step; (e) objects and dust; (f) hurt and attack boxes; (g) pictures on the box; (h) a "
               "Lua move's shape, the glide's own shape and its refusal; (i) a tall partner; (j) the messages; (k) the box view\n");
    }
    return sCbOk ? 1 : 0;
}

/*
 * HEADLESS_TEST_CHARMOVES=1 (check CHARMOVES, CHARACTER_LUA_PLAN.md Step 3C4 item 7): case (a), the
 * recorded runs. Each vanilla character plays two scripted runs, "alone" and "partner"; between them
 * they perform every state of the Moves groups of Step 3C3 item 1's table at least once. A run is a list
 * of segments; each segment starts its stage afresh, waits until the player has control, puts the
 * player on a chosen spot (and an object or a stretch of water there, if the segment asks), sets the
 * random seed and plays a fixed list of inputs. Per frame of each segment's script one line is written:
 *
 *   <segment> <frame> <inputs> P1 <state> <x> <y> <ground speed> <air x> <air y> <angle> <animation>/<variant> <box w>x<h>
 *
 * (with "P2 ..." after it in the partner runs): the state by the name it had when the references were
 * recorded (tests/charmoves/state_names.txt maps a state renamed since, CharMoves_StateName), the position, speeds and ground angle in the game's own units
 * (Q 24.8 positions, Q 8.8 speeds, the angle 0..255), the body sprite's animation by name and its
 * variant, and the collision box in force (Player_GetBox). Inputs: R L U D (the d-pad), J (jump), B
 * (attack), T (trick), "-" for none.
 *
 *   alone    the partner is held 320 px behind and 200 px above the leader every frame, out of the way
 *            and never recorded. A pair's ability variant (Player.unkC) decides which of the character's
 *            moves its buttons give, so each segment names the partner character whose variant it needs.
 *   partner  the partner follows (the game's partner AI), both players are recorded, and the leader
 *            dies once (the partner's death state).
 *
 * The references are tests/charmoves/<character>_<alone|partner>.txt, tests/charmoves/coverage.txt
 * (which run performs each move state; the states no vanilla pair can reach are entered by the
 * recorder and say so) and tests/charmoves/state_names.txt. HEADLESS_CHARMOVES_REF=<dir> names the folder; with HEADLESS_CHARMOVES_RECORD=1
 * the files are written there, else each run is compared with its file byte for byte and the first
 * line that differs is reported with both lines. HEADLESS_CHARMOVES_OUT=<dir> also writes what was
 * played. scripts/run_checks.sh runs it in an empty folder of its own (no save, settings or mods).
 * For writing scripts: CHARMOVES_ONLY=<segment>[,<segment>...] or * plays only those (nothing is compared
 * or written), CHARMOVES_TRACE=1 prints every line (2: the lines where a state changes) and
 * CHARMOVES_MAP=x,y,w,h[;...] prints the terrain there at each segment's start.
 *
 * After Step 3C4 the runs and the frame tour must be byte-identical (Step 3C4 item 7 a). Cases (b)-(f)
 * follow in RunHeadlessCharMovesStep after the recorded runs.
 */
#define CM_TAG "[CHARMOVES]"

/* The move states of Step 3C3 item 1's table, by group. */
static const char *const kCmMoveStates[] = {
    /* Sonic */
    "sonic_air_dash", "sonic_air_dash_update", "sonic_skid_attack_update", "sonic_skid_attack_slide", "sonic_trick_up_update",
    "sonic_skid_attack", "sonic_skid_attack_strong", "sonic_air_attack", "sonic_trick_up", "sonic_bound_attack", "sonic_skid_attack_recover",
    "sonic_air_attack_update", "sonic_bound_attack_update", "sonic_bound_attack_fall", "sonic_bound_attack_bounce",
    /* Sonic and Amy (shared tricks) */
    "sonic_amy_trick_up", "sonic_amy_trick_up_update", "sonic_amy_trick_side", "sonic_amy_trick_side_update",
    /* Cream */
    "cream_water_float_enter", "cream_hover_update", "cream_fly_update", "cream_water_float_update", "cream_water_float_look_up",
    "cream_umbrella_glide", "cream_cheese_attack", "cream_cheese_attack_alt", "cream_cheese_attack_variant_c", "cream_cheese_attack_air",
    "cream_cheese_attack_air_alt", "cream_cheese_attack_air_variant_c", "cream_fly", "cream_umbrella_glide_release",
    /* Cream and Tails (shared tricks) */
    "cream_tails_trick_forward", "cream_tails_trick_forward_update", "cream_tails_trick_up", "cream_tails_trick_down",
    "cream_tails_trick_up_update", "down_attack_windup", "down_attack_fall",
    /* Tails */
    "tails_hover", "tails_swim_dash", "tails_tail_swipe_update", "tails_tail_spin_update", "tails_tail_spin_end", "tails_tail_spin_dizzy",
    "tails_air_attack_update", "tails_fly_update", "tails_high_fly_update", "tails_hover_update", "tails_attack_fly_update",
    "tails_swim_update", "tails_swim_dash_update", "tails_tail_swipe", "tails_tail_spin", "tails_air_attack", "tails_fly", "tails_high_fly",
    "tails_attack_fly", "tails_swim", "tails_hover_release_fall",
    /* Knuckles */
    "knuckles_wall_climb_jump_off", "knuckles_water_float", "knuckles_rising_punch", "knuckles_knucklehead", "knuckles_uppercut_windup",
    "knuckles_wall_climb_over_ledge", "knuckles_wall_spin_dash_charge", "knuckles_water_float_update", "knuckles_water_float_look_up",
    "knuckles_glide_update", "knuckles_rising_punch_rise", "knuckles_knucklehead_update", "knuckles_knucklehead_land", "knuckles_punch",
    "knuckles_uppercut", "knuckles_drill_claw", "knuckles_glide", "knuckles_wall_attach", "knuckles_swim", "knuckles_glide_drop_fall",
    "knuckles_punch_first", "knuckles_punch_second", "knuckles_uppercut_rise", "knuckles_drill_claw_windup", "knuckles_drill_claw_dive",
    "knuckles_drill_claw_land", "knuckles_swim_update", "knuckles_rising_punch_hang", "knuckles_rising_punch_glide",
    "knuckles_glide_ground_slide", "knuckles_wall_climb", "knuckles_wall_spin_dash", "knuckles_glide_drop",
    /* Amy */
    "amy_leap", "amy_air_dash", "amy_leap_slide", "amy_spin_dash_charge_update", "amy_hammer_dive_fall", "amy_hammer_attack_air_update",
    "amy_hammer_spin_air_update", "amy_air_hang_jump_update", "amy_hammer_jump_update", "amy_leap_slide_update", "amy_float_fall_update",
    "amy_spin_dash_charge", "amy_big_hammer_attack", "amy_hammer_attack_air", "amy_hammer_spin_air", "amy_hammer_dive", "amy_air_hang_jump",
    "amy_hammer_jump", "amy_float_fall", "amy_leap_update", "amy_big_hammer_attack_update", "amy_hammer_dive_windup", "amy_hammer_dive_bounce",
    "amy_air_hang_jump_rise", "amy_air_dash_update", "amy_air_dash_fall",
    /* attacks every character can bind */
    "homing_attack", "homing_attack_update", "hammer_attack_ground", "hammer_attack_ground_update", "standing_attack_update",
    /* shared */
    "ground", "stand_idle", "run", "run_update", "jump", "jump_no_spin", "air_spin", "jump_no_spin_rise", "launched_air_update", "crouch",
    "crouch_update", "look_up", "look_up_update", "edge_balance_forward_update", "edge_balance_backward_update", "spin_dash_charge",
    "spin_dash_charge_update", "spin_roll", "spin_roll_update", "hurt_knockback", "death", "death_update", "partner_death_update",
    "skid_turn_around", "skid_turn_around_update", "airborne_update", "airborne_update_no_tag_charge", "launched_airborne_update",
    "edge_balance_forward", "edge_balance_backward", "hurt_knockback_update", "spin_jump_rise", "spin_jump_fall", "plain_jump_fall",
};
#define CM_MOVE_COUNT ((int)ARRAY_COUNT(kCmMoveStates))

/* The move states no vanilla pair reaches in play, entered by the recorder ("!" in a script), and why. */
static const struct {
    const char *state;
    const char *why;
} kCmUnreachable[] = {
    { "amy_air_hang_jump", "amy.air_hang_jump is Amy's jump_air variant 2 (unkC & 0x180 == 0x80), which no pair with Amy as leader has (her "
                           "pairs give variants 1, 3 and 4); nothing else enters it" },
    { "amy_air_hang_jump_update", "the follow-up of amy_air_hang_jump only" },
    { "amy_air_hang_jump_rise", "the follow-up of amy_air_hang_jump_update only" },
    { "partner_death_update", "the game puts the partner in it when the leader dies only in the multiplayer modes (Player_HitWithoutRings "
                              "and its hurt counterpart, GAME_MODE_IS_MULTI_PLAYER); entered on the partner the frame after the leader dies" },
};

enum { CM_OBJ_NONE, CM_OBJ_SPRING, CM_OBJ_SPIKES, CM_OBJ_ITEMBOX };

/* One segment: a fresh stage, a spot, a script. */
typedef struct {
    const char *name;
    u8 partner;     /* the partner's character (SONIC..AMY) */
    u8 level;       /* LEVEL_INDEX */
    s16 x, feet;    /* the spot: the player is put in the air with the bottom of its box at feet; x < 0: where the stage starts it */
    u8 left;        /* facing left */
    s16 water;      /* not 0: a stretch of water 800 px wide whose surface is this many px above the spot's feet */
    u8 obj;         /* CM_OBJ_* */
    s16 objX, objY; /* the object's place, from the spot (x, feet) */
    s8 rings;       /* rings at the start (-1: 10) */
    const char *script;
} CmSegment;

typedef struct {
    const char *file; /* tests/charmoves/<file>.txt */
    u8 character;
    bool8 partner; /* the partner follows and is recorded */
    const CmSegment *segs;
    int count;
} CmRun;

#define L11 LEVEL_INDEX(ZONE_1, ACT_1)

/* Scripts: space-separated steps "<frames>:<inputs>" (inputs from R L U D J B T, or - for none) and
 * "!<move id or state name>" / "!2:<...>" (the recorder enters it on the leader / the partner this frame;
 * only for kCmUnreachable). */

/* The spots, all in 1-1 (Route 99): FLAT a floor at y 1344 flat for 240 px right of x 1056; WALL a block
 * whose left face (x 5568) rises 56 px from the floor at y 2456 to its flat top at y 2400 (open air above). */
#define FLAT_X   1104
#define FLAT_F   1340 /* 4 px above the floor */
#define WALL_X   5490 /* 78 px left of the face */
#define WALL_F   2452
#define LEDGE_X  5567 /* on the block's top, at its left edge */
#define LEDGE_F  2396
#define SPRING   CM_OBJ_SPRING, 0, -4 /* under the player, on the floor */
#define AHEAD(o, dx) (o), (dx), -4 /* on the floor dx px ahead */
#define NO_OBJ   CM_OBJ_NONE, 0, 0

static const CmSegment kCmSonicAlone[] = {
    { "s_basics", TAILS, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1,
      "40:- 50:U 20:- 50:D 20:- 70:R 6:L 30:- 4:J 60:- 20:D 4:DJ 4:D 4:DJ 10:D 60:- 40:L 10:LD 60:-" },
    { "s_edge_fwd", TAILS, L11, LEDGE_X, LEDGE_F, 1, 0, NO_OBJ, -1, "60:- 30:L 40:-" },
    { "s_edge_back", TAILS, L11, LEDGE_X, LEDGE_F, 0, 0, NO_OBJ, -1, "60:- 3:L 60:-" },
    { "s_somersault", TAILS, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 3:B 120:-" },
    { "s_strong", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 3:B 120:-" },
    { "s_air_attack", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:B 60:-" },
    { "s_trick_up_b", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:UB 90:-" },
    { "s_bound", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:DB 120:-" },
    { "s_air_dash", CREAM, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 10:- 3:J 70:-" },
    { "s_homing", CREAM, L11, FLAT_X, FLAT_F, 0, 0, AHEAD(CM_OBJ_ITEMBOX, 64), -1, "10:- 4:J 8:- 3:J 60:-" },
    { "s_amy", AMY, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 10:- 3:B 60:- 3:B 60:-" },
    { "s_trick_up", TAILS, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:UT 1:U 80:-" },
    { "s_trick_side", TAILS, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:T 1:- 80:-" },
    { "s_spring_fast", TAILS, L11, FLAT_X, FLAT_F, 0, 0, AHEAD(CM_OBJ_SPRING, 96), -1, "10:- 20:D 3:DJ 10:D 60:-" },
    { "s_hurt", TAILS, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, -1, "10:- 4:RJ 30:R 90:-" },
    { "s_death", TAILS, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 30:R 150:-" },
};
static const CmSegment kCmSonicPartner[] = {
    { "s_follow", TAILS, L11, -1, 0, 0, 0, NO_OBJ, -1, "60:R 4:RJ 60:R 30:- 4:J 60:- 60:R" },
    { "s_partner_death", TAILS, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 32:R !2:partner_death_update 150:-" },
};
static const CmSegment kCmTailsAlone[] = {
    { "t_sonic", SONIC, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 10:- 3:J 90:- 30:- 3:B 60:-" },
    { "t_knuckles", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1,
      "10:- 4:J 10:- 30:J 40:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- "
      "3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 3:B 7:- 160:- 3:B 60:- 4:J 8:- 3:B 60:-" },
    { "t_cream", CREAM, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 10:- 3:J 80:-" },
    { "t_amy", AMY, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 10:- 3:J 20:- 3:B 40:- 60:- 4:J 8:- 3:B 60:-" },
    { "t_swim", SONIC, L11, FLAT_X, FLAT_F, 0, 160, NO_OBJ, -1, "20:- 4:J 10:- 3:J 60:-" },
    { "t_swim_dash", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 160, NO_OBJ, -1, "20:- 4:J 10:- 3:J 20:R 3:RB 40:R 20:-" },
    { "t_trick_up", SONIC, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:UT 1:U 80:-" },
    { "t_trick_fwd", SONIC, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:T 1:- 80:-" },
    { "t_trick_down", SONIC, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:DT 1:D 90:-" },
};
static const CmSegment kCmTailsPartner[] = {
    { "t_follow", KNUCKLES, L11, -1, 0, 0, 0, NO_OBJ, -1, "60:R 4:RJ 60:R 30:- 4:J 60:- 60:R" },
    { "t_partner_death", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 32:R !2:partner_death_update 150:-" },
};
static const CmSegment kCmKnucklesAlone[] = {
    { "k_glide", CREAM, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 40:J 40:- 4:J 3:- 60:J 30:- 3:B 60:-" },
    { "k_wall", CREAM, L11, WALL_X, WALL_F, 0, 0, NO_OBJ, -1, "10:- 4:J 6:- 40:J 60:U 40:-" },
    { "k_wall_jump", CREAM, L11, WALL_X, WALL_F, 0, 0, NO_OBJ, -1, "10:- 4:J 6:- 40:J 20:- 3:J 60:-" },
    { "k_wall_spin", AMY, L11, WALL_X, WALL_F, 0, 0, NO_OBJ, -1, "10:- 4:J 6:- 40:J 20:- 3:RJ 10:R 3:RJ 10:R 40:-" },
    { "k_head", SONIC, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:J 90:-" },
    { "k_tails", TAILS, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:J 30:J 60:- 20:- 3:B 80:-" },
    { "k_drill", AMY, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:DB 90:-" },
    { "k_float", CREAM, L11, FLAT_X, FLAT_F - 150, 0, -100, NO_OBJ, -1, "60:- 50:U 60:-" },
    { "k_swim", CREAM, L11, FLAT_X, FLAT_F, 0, 160, NO_OBJ, -1, "20:- 4:J 10:- 30:J 30:-" },
};
static const CmSegment kCmKnucklesPartner[] = {
    { "k_follow", AMY, L11, -1, 0, 0, 0, NO_OBJ, -1, "60:R 4:RJ 60:R 30:- 4:J 60:- 60:R" },
    { "k_partner_death", AMY, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 32:R !2:partner_death_update 150:-" },
};
static const CmSegment kCmCreamAlone[] = {
    { "c_sonic", SONIC, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 3:B 50:- 4:J 8:- 3:B 60:- 4:J 10:- 3:J 60:- 3:B 60:-" },
    { "c_tails", TAILS, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 40:J 30:- 3:B 50:- 4:J 8:- 3:B 60:-" },
    { "c_knuckles", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 3:B 50:- 4:J 8:- 3:B 60:-" },
    { "c_amy", AMY, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:DB 90:- 3:B 60:-" },
    { "c_trick_up", AMY, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:UT 1:U 80:-" },
    { "c_trick_fwd", AMY, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:T 1:- 80:-" },
    { "c_float", SONIC, L11, FLAT_X, FLAT_F - 150, 0, -100, NO_OBJ, -1, "60:- 50:U 60:-" },
};
static const CmSegment kCmCreamPartner[] = {
    { "c_follow", SONIC, L11, -1, 0, 0, 0, NO_OBJ, -1, "60:R 4:RJ 60:R 30:- 4:J 60:- 60:R" },
    { "c_partner_death", SONIC, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 32:R !2:partner_death_update 150:-" },
};
static const CmSegment kCmAmyAlone[] = {
    { "a_sonic", SONIC, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:J 60:- 4:J 8:- 3:B 50:- 4:J 8:- 3:DB 90:- 3:B 60:-" },
    { "a_cream", CREAM, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 40:J 40:- 20:D 3:DJ 10:- 3:B 80:-" },
    { "a_tails", TAILS, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- 3:B 60:-" },
    { "a_hammer", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 3:B 80:- 10:D 3:DB 60:-" },
    { "a_spin_dash", KNUCKLES, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 20:D 3:DJ 10:D 3:DJ 10:D 60:-" },
    { "a_trick_up", CREAM, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:UT 1:U 80:-" },
    { "a_trick_side", CREAM, L11, FLAT_X, FLAT_F - 40, 0, 0, SPRING, -1, "20:- 2:T 1:- 80:-" },
    { "a_hang", SONIC, L11, FLAT_X, FLAT_F, 0, 0, NO_OBJ, -1, "10:- 4:J 8:- !amy.air_hang_jump 60:-" },
};
static const CmSegment kCmAmyPartner[] = {
    { "a_follow", CREAM, L11, -1, 0, 0, 0, NO_OBJ, -1, "60:R 4:RJ 60:R 30:- 4:J 60:- 60:R" },
    { "a_partner_death", CREAM, L11, FLAT_X, FLAT_F, 0, 0, CM_OBJ_SPIKES, 40, -4, 0, "10:- 4:RJ 32:R !2:partner_death_update 150:-" },
};

static const CmRun kCmRuns[] = {
    { "sonic_alone", SONIC, FALSE, kCmSonicAlone, (int)ARRAY_COUNT(kCmSonicAlone) },
    { "sonic_partner", SONIC, TRUE, kCmSonicPartner, (int)ARRAY_COUNT(kCmSonicPartner) },
    { "tails_alone", TAILS, FALSE, kCmTailsAlone, (int)ARRAY_COUNT(kCmTailsAlone) },
    { "tails_partner", TAILS, TRUE, kCmTailsPartner, (int)ARRAY_COUNT(kCmTailsPartner) },
    { "knuckles_alone", KNUCKLES, FALSE, kCmKnucklesAlone, (int)ARRAY_COUNT(kCmKnucklesAlone) },
    { "knuckles_partner", KNUCKLES, TRUE, kCmKnucklesPartner, (int)ARRAY_COUNT(kCmKnucklesPartner) },
    { "cream_alone", CREAM, FALSE, kCmCreamAlone, (int)ARRAY_COUNT(kCmCreamAlone) },
    { "cream_partner", CREAM, TRUE, kCmCreamPartner, (int)ARRAY_COUNT(kCmCreamPartner) },
    { "amy_alone", AMY, FALSE, kCmAmyAlone, (int)ARRAY_COUNT(kCmAmyAlone) },
    { "amy_partner", AMY, TRUE, kCmAmyPartner, (int)ARRAY_COUNT(kCmAmyPartner) },
};
#define CM_RUN_COUNT ((int)ARRAY_COUNT(kCmRuns))
#define CM_SEED      0x5A3C3 /* gPseudoRandom at the start of every segment's script */
#define CM_LOAD_MAX  900     /* frames a stage may take to give the player control */

static bool32 sCmOk = TRUE;
static bool32 sCmRecord;
static const char *sCmRefDir, *sCmOutDir, *sCmOnly;
static int sCmTrace;
static int sCmRun, sCmSeg, sCmT, sCmScriptT, sCmStep, sCmStepLeft;
static bool32 sCmPlaying;
static u16 sCmPrevKeys;
static char *sCmBuf;
static size_t sCmLen, sCmCap;
static u32 sCmSeen[CM_RUN_COUNT][(CM_MOVE_COUNT + 31) / 32];
static MapEntity sCmMe;
static WaterRange sCmWater;
static const WaterRange *sCmWaterWas;
static u8 sCmWaterCountWas;
static bool32 sCmWaterOn;

/* tests/charmoves/state_names.txt: "<recorded name> <name now>" per line (# comments). The references
 * keep the names the states had when they were recorded (Step 3C4, before the port); a state renamed
 * since (a C state that became a Lua state, "knuckles_glide_update" -> "knuckles.glide_update") is
 * written by its recorded name, so the record stays byte-identical. Starts as identity. */
#define CM_NAMES_MAX 512
static char sCmNameOld[CM_NAMES_MAX][64], sCmNameNew[CM_NAMES_MAX][64];
static int sCmNameCount;

static bool32 CharMoves_LoadNames(void)
{
    char path[1024], line[256];
    FILE *f;
    sCmNameCount = 0;
    snprintf(path, sizeof(path), "%s/state_names.txt", sCmRefDir);
    f = fopen(path, "r");
    if (f == NULL) {
        return FALSE;
    }
    while (fgets(line, sizeof(line), f) != NULL && sCmNameCount < CM_NAMES_MAX) {
        char a[64], b[64];
        if (line[0] == '#' || sscanf(line, "%63s %63s", a, b) != 2) {
            continue;
        }
        snprintf(sCmNameOld[sCmNameCount], 64, "%s", a);
        snprintf(sCmNameNew[sCmNameCount], 64, "%s", b);
        sCmNameCount++;
    }
    fclose(f);
    return TRUE;
}

/* The name of p's state as the record writes it (its recorded name, state_names.txt). */
static void CharMoves_StateName(const Player *p, char *out, size_t size)
{
    const char *name = ModPlayerState_ActiveName(p);
    if (name == NULL) {
        name = "none";
    }
    for (int i = 0; i < sCmNameCount; i++) {
        if (strcmp(sCmNameNew[i], name) == 0) {
            name = sCmNameOld[i];
            break;
        }
    }
    if (strcmp(name, "tails.attack_fly_attack") == 0 || strcmp(name, "amy.leap_slide_recover") == 0) {
        name = "unknown";
    }
    snprintf(out, size, "%s", name);
}

static void CharMoves_Append(const char *s)
{
    size_t n = strlen(s);
    if (sCmLen + n + 1 > sCmCap) {
        size_t cap = sCmCap ? sCmCap * 2 : (1u << 20);
        while (cap < sCmLen + n + 1) {
            cap *= 2;
        }
        sCmBuf = (char *)realloc(sCmBuf, cap);
        sCmCap = cap;
    }
    memcpy(sCmBuf + sCmLen, s, n + 1);
    sCmLen += n;
}

static void CharMoves_Note(int run, const char *state)
{
    for (int i = 0; i < CM_MOVE_COUNT; i++) {
        if (strcmp(kCmMoveStates[i], state) == 0) {
            sCmSeen[run][i / 32] |= 1u << (i % 32);
            return;
        }
    }
}

/* Entry states that hand over to their follow-up within the frame they are entered in (they set the
 * follow-up as the player's state and run it at once), so the state at the end of that frame is the
 * follow-up. The follow-up is entered from nowhere else in these segments: seen in a frame after another
 * state, the entry ran in that frame. Checked against player.c (2026-12-13, Step 3C4 item 7 a). */
static const struct {
    const char *followUp, *entry;
    const char *notAfter; /* a state (by prefix) the follow-up is also entered from, or NULL */
} kCmChained[] = {
    { "sonic_air_dash_update", "sonic_air_dash", NULL },
    { "homing_attack_update", "homing_attack", NULL },
    { "tails_high_fly_update", "tails_high_fly", "tails_swim" }, /* also from the swim, on leaving the water */
    { "amy_air_hang_jump_update", "amy_air_hang_jump", NULL },
    { "hurt_knockback_update", "hurt_knockback", NULL },  /* also from the UFO platform, in no segment here */
    { "death_update", "death", NULL },                    /* also from bosses 5 and final, in no segment here */
};

static char sCmPrevState[2][64];

/* One player's part of a line. */
static void CharMoves_Player(char *out, size_t size, const Player *p)
{
    char state[64];
    int pi = (p == &gPlayers[PLAYER_2]) ? 1 : 0;
    const Sprite2 *s = &p->spriteInfoBody->s;
    const char *anim = (s->anim == 0xFFFF) ? "" : SpriteStore_AnimName(s->anim);
    u16 w = 0, h = 0;
    Player_GetBox(p, &w, &h, NULL, NULL, NULL, NULL, NULL);
    CharMoves_StateName(p, state, sizeof(state));
    CharMoves_Note(sCmRun, state);
    if (strcmp(state, sCmPrevState[pi]) != 0) {
        for (int i = 0; i < (int)ARRAY_COUNT(kCmChained); i++) {
            if (strcmp(kCmChained[i].followUp, state) == 0 && strcmp(kCmChained[i].entry, sCmPrevState[pi]) != 0
                && (kCmChained[i].notAfter == NULL || strncmp(sCmPrevState[pi], kCmChained[i].notAfter, strlen(kCmChained[i].notAfter)) != 0)) {
                CharMoves_Note(sCmRun, kCmChained[i].entry);
            }
        }
        snprintf(sCmPrevState[pi], sizeof(sCmPrevState[pi]), "%s", state);
    }
    snprintf(out, size, "%s %d %d %d %d %d %d %s/%d %dx%d", state, (int)p->qWorldX, (int)p->qWorldY, (int)p->qSpeedGround, (int)p->qSpeedAirX,
             (int)p->qSpeedAirY, (int)p->unk26, (anim != NULL && anim[0] != '\0') ? anim : "none", (int)s->variant, (int)w, (int)h);
}

static void CharMoves_Keys(char *out, u16 keys)
{
    int n = 0;
    const struct {
        u16 key;
        char c;
    } kMap[] = { { DPAD_RIGHT, 'R' }, { DPAD_LEFT, 'L' }, { DPAD_UP, 'U' }, { DPAD_DOWN, 'D' } };
    for (int i = 0; i < 4; i++) {
        if (keys & kMap[i].key) {
            out[n++] = kMap[i].c;
        }
    }
    if (keys & gStageData.buttonConfig.jump) {
        out[n++] = 'J';
    }
    if (keys & gStageData.buttonConfig.attack) {
        out[n++] = 'B';
    }
    if (keys & gStageData.buttonConfig.trick) {
        out[n++] = 'T';
    }
    if (n == 0) {
        out[n++] = '-';
    }
    out[n] = '\0';
}

/* The line of the frame just played. */
static void CharMoves_Line(void)
{
    const CmRun *run = &kCmRuns[sCmRun];
    char keys[16], a[256], b[256], line[640];
    CharMoves_Keys(keys, sCmPrevKeys);
    CharMoves_Player(a, sizeof(a), &gPlayers[PLAYER_1]);
    if (run->partner) {
        CharMoves_Player(b, sizeof(b), &gPlayers[PLAYER_2]);
        snprintf(line, sizeof(line), "%s %d %s P1 %s P2 %s\n", run->segs[sCmSeg].name, sCmScriptT, keys, a, b);
    } else {
        snprintf(line, sizeof(line), "%s %d %s P1 %s\n", run->segs[sCmSeg].name, sCmScriptT, keys, a);
    }
    if (sCmTrace) {
        /* CHARMOVES_TRACE=1: every line; 2: the lines where a player's state changes */
        static char sLast[2][64];
        char s1[64], s2[64];
        CharMoves_StateName(&gPlayers[PLAYER_1], s1, sizeof(s1));
        CharMoves_StateName(&gPlayers[PLAYER_2], s2, sizeof(s2));
        if (!run->partner) {
            s2[0] = '\0';
        }
        if (sCmTrace == 1 || sCmScriptT == 0 || strcmp(sLast[0], s1) != 0 || strcmp(sLast[1], s2) != 0) {
            fputs(line, stdout);
        }
        snprintf(sLast[0], sizeof(sLast[0]), "%s", s1);
        snprintf(sLast[1], sizeof(sLast[1]), "%s", s2);
    }
    CharMoves_Append(line);
}

/* Puts p in the air at x with the bottom of its box at feet, still. */
static void CharMoves_Put(Player *p, s32 x, s32 feet, bool32 left)
{
    p->moveState &= ~(MOVESTATE_FACING_LEFT | MOVESTATE_COLLIDING_ENT | MOVESTATE_GRINDING | MOVESTATE_GRAVITY_SWITCHED);
    p->moveState |= left ? MOVESTATE_FACING_LEFT : 0;
    p->sprColliding = NULL;
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    p->moveState |= MOVESTATE_IN_AIR;
    p->qWorldX = Q(x);
    p->qWorldY = Q(feet - p->spriteOffsetY);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    if (p == &gPlayers[gStageData.playerIndex]) {
        gCamera.x = x - DISPLAY_CENTER_X;
        gCamera.SA2_LABEL(unk10) = gCamera.x;
        gCamera.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCamera.SA2_LABEL(unk14) = gCamera.y;
    }
}

static void CharMoves_Spawn(int kind, s32 x, s32 y)
{
    u16 rx = (u16)(x / CAM_REGION_WIDTH), ry = (u16)(y / CAM_REGION_WIDTH);
    memset(&sCmMe, 0, sizeof(sCmMe));
    sCmMe.x = (u8)((x % CAM_REGION_WIDTH) / TILE_WIDTH);
    sCmMe.y = (u8)((y % CAM_REGION_WIDTH) / TILE_WIDTH);
    sCmMe.d.uData[4] = 1;
    switch (kind) {
        case CM_OBJ_SPRING:
            TestSpawn_SpringUp(&sCmMe, rx, ry, 0);
            break;
        case CM_OBJ_SPIKES:
            TestSpawn_SpikesUp(&sCmMe, rx, ry, 0);
            break;
        case CM_OBJ_ITEMBOX:
            sCmMe.index = 4; /* speed shoes */
            TestSpawn_ItemBox(&sCmMe, rx, ry, 0);
            break;
        default:
            break;
    }
}

static void CharMoves_WaterOff(void)
{
    if (sCmWaterOn) {
        gStageData.waterRanges = (WaterRange *)sCmWaterWas;
        gStageData.waterRangesCount = sCmWaterCountWas;
        sCmWaterOn = FALSE;
    }
}

static void CharMoves_StartSegment(void)
{
    const CmRun *run = &kCmRuns[sCmRun];
    const CmSegment *seg = &run->segs[sCmSeg];
    CharMoves_WaterOff();
    Check_StopGame();
    PrepareTestStageWithPair(seg->level, ASPECT_3_2, 1.0f, run->character, seg->partner);
    ModChar_SetPlayerChar(PLAYER_1, run->character);
    ModChar_SetPlayerChar(PLAYER_2, seg->partner);
    gPseudoRandom = CM_SEED;
    sCmT = 0;
    sCmScriptT = 0;
    sCmStep = 0;
    sCmStepLeft = 0;
    sCmPlaying = FALSE;
    sCmPrevKeys = 0;
    memset(sCmPrevState, 0, sizeof(sCmPrevState));
}

/* The segment's script from here: the inputs of this frame, or FALSE when it is over. */
static bool32 CharMoves_Script(const CmSegment *seg, Player *p, u16 *keys)
{
    const char *s = seg->script;
    for (;;) {
        const char *tok = s;
        int i = 0, frames = 0;
        u16 k = 0;
        /* find step number sCmStep */
        while (*tok == ' ') {
            tok++;
        }
        for (; i < sCmStep && *tok != '\0'; i++) {
            while (*tok != ' ' && *tok != '\0') {
                tok++;
            }
            while (*tok == ' ') {
                tok++;
            }
        }
        if (*tok == '\0') {
            return FALSE;
        }
        if (*tok == '!') {
            char id[64];
            int n = 0;
            Player *who = p;
            tok++;
            if (tok[0] == '2' && tok[1] == ':') {
                who = &gPlayers[PLAYER_2];
                tok += 2;
            }
            while (*tok != ' ' && *tok != '\0' && n < (int)sizeof(id) - 1) {
                id[n++] = *tok++;
            }
            id[n] = '\0';
            for (int i = 0; i < sCmNameCount; i++) { /* a recorded state name: the name it has now */
                if (strcmp(sCmNameOld[i], id) == 0) {
                    snprintf(id, sizeof(id), "%s", sCmNameNew[i]);
                    break;
                }
            }
            if (strcmp(tok - n, "partner_death_update") == 0 || strncmp(tok - n, "partner_death_update ", 21) == 0) {
                /* what the game's entry (Player_8009518, multiplayer only) sets before it: dead, still, 2 s */
                who->moveState |= MOVESTATE_DEAD;
                who->qSpeedAirX = who->qSpeedAirY = who->qSpeedGround = 0;
                who->framesInvulnerable = 120;
            }
            {
                char rec[64];
                snprintf(rec, sizeof(rec), "%.*s", n, tok - n);
                CharMoves_Note(sCmRun, rec); /* its code runs this frame, whatever state it ends the frame in */
            }
            if (!ModPlayerState_Enter(who, id)) {
                printf(CM_TAG " FAIL: %s, segment %s: the move %s could not be entered\n", kCmRuns[sCmRun].file, seg->name, id);
                sCmOk = FALSE;
            }
            sCmStep++;
            sCmStepLeft = 0;
            continue;
        }
        if (sCmStepLeft == 0) {
            frames = atoi(tok);
            sCmStepLeft = frames;
        }
        while (*tok != ':' && *tok != ' ' && *tok != '\0') {
            tok++;
        }
        if (*tok == ':') {
            for (tok++; *tok != ' ' && *tok != '\0'; tok++) {
                switch (*tok) {
                    case 'R': k |= DPAD_RIGHT; break;
                    case 'L': k |= DPAD_LEFT; break;
                    case 'U': k |= DPAD_UP; break;
                    case 'D': k |= DPAD_DOWN; break;
                    case 'J': k |= gStageData.buttonConfig.jump; break;
                    case 'B': k |= gStageData.buttonConfig.attack; break;
                    case 'T': k |= gStageData.buttonConfig.trick; break;
                    default: break;
                }
            }
        }
        if (sCmStepLeft <= 0) {
            sCmStep++;
            sCmStepLeft = 0;
            continue;
        }
        sCmStepLeft--;
        if (sCmStepLeft == 0) {
            sCmStep++;
        }
        *keys = k;
        return TRUE;
    }
}

static bool32 CharMoves_WriteFile(const char *dir, const char *name, const char *text, size_t len)
{
    char path[1024];
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        printf(CM_TAG " FAIL: could not write %s\n", path);
        return FALSE;
    }
    fwrite(text, 1, len, f);
    fclose(f);
    return TRUE;
}

/* Compares text with the reference file: the first line that differs, with both lines. */
static bool32 CharMoves_Compare(const char *name, const char *text, size_t len)
{
    char path[1024];
    FILE *f;
    char *ref;
    long size;
    size_t at = 0, line = 1;
    snprintf(path, sizeof(path), "%s/%s", sCmRefDir, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf(CM_TAG " FAIL: no reference %s (record it with HEADLESS_CHARMOVES_RECORD=1)\n", path);
        return FALSE;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    ref = (char *)malloc((size_t)size + 1);
    size = (long)fread(ref, 1, (size_t)size, f);
    ref[size] = '\0';
    fclose(f);
    while (at < len && at < (size_t)size && text[at] == ref[at]) {
        if (text[at] == '\n') {
            line++;
        }
        at++;
    }
    if (at == len && at == (size_t)size) {
        free(ref);
        return TRUE;
    }
    {
        size_t start = at;
        const char *a, *b;
        int na = 0, nb = 0;
        while (start > 0 && text[start - 1] != '\n') {
            start--;
        }
        a = text + start;
        b = ref + start;
        while (a + na < text + len && a[na] != '\n') {
            na++;
        }
        while (b + nb < ref + size && b[nb] != '\n') {
            nb++;
        }
        printf(CM_TAG " FAIL: %s differs from the reference at line %zu:\n  reference: %.*s\n  this run:  %.*s\n", name, line, nb,
               (start < (size_t)size) ? b : "(end of file)", na, (start < len) ? a : "(end of file)");
    }
    free(ref);
    return FALSE;
}

static void CharMoves_EndRun(void)
{
    char name[128];
    const CmRun *run = &kCmRuns[sCmRun];
    snprintf(name, sizeof(name), "%s.txt", run->file);
    if (sCmOnly != NULL) {
        /* writing a script: nothing is compared */
    } else if (sCmRecord) {
        sCmOk &= CharMoves_WriteFile(sCmRefDir, name, sCmBuf ? sCmBuf : "", sCmLen);
    } else {
        if (sCmOutDir != NULL) {
            CharMoves_WriteFile(sCmOutDir, name, sCmBuf ? sCmBuf : "", sCmLen);
        }
        if (CharMoves_Compare(name, sCmBuf ? sCmBuf : "", sCmLen)) {
            printf(CM_TAG " %s: identical to the reference (%zu bytes)\n", run->file, sCmLen);
        } else {
            sCmOk = FALSE;
        }
    }
    sCmLen = 0;
    if (sCmBuf != NULL) {
        sCmBuf[0] = '\0';
    }
}

/* tests/charmoves/coverage.txt: every move state, the runs that perform it. */
static void CharMoves_Coverage(void)
{
    int missing = 0;
    sCmLen = 0;
    CharMoves_Append("# CHARMOVES coverage (CHARACTER_LUA_PLAN.md Step 3C4 item 7 a): each move state of Step 3C3 item 1's table and\n"
                     "# the recorded runs that perform it. Written by HEADLESS_CHARMOVES_RECORD=1; compared by check CHARMOVES.\n");
    for (int i = 0; i < CM_MOVE_COUNT; i++) {
        char line[512];
        int n = snprintf(line, sizeof(line), "%s:", kCmMoveStates[i]);
        bool32 any = FALSE;
        for (int r = 0; r < CM_RUN_COUNT; r++) {
            if (sCmSeen[r][i / 32] & (1u << (i % 32))) {
                n += snprintf(line + n, sizeof(line) - (size_t)n, " %s", kCmRuns[r].file);
                any = TRUE;
            }
        }
        if (!any) {
            n += snprintf(line + n, sizeof(line) - (size_t)n, " NOT PERFORMED");
            missing++;
        }
        for (int u = 0; u < (int)ARRAY_COUNT(kCmUnreachable); u++) {
            if (strcmp(kCmUnreachable[u].state, kCmMoveStates[i]) == 0) {
                n += snprintf(line + n, sizeof(line) - (size_t)n, " (entered by the recorder: %s)", kCmUnreachable[u].why);
            }
        }
        snprintf(line + n, sizeof(line) - (size_t)n, "\n");
        CharMoves_Append(line);
    }
    if (missing > 0) {
        printf(CM_TAG " FAIL: %d move state(s) are performed by no run (see coverage.txt)\n", missing);
        if (sCmOnly == NULL) {
            sCmOk = FALSE;
        }
    }
    if (sCmOnly != NULL) {
        fputs(sCmBuf, stdout);
    } else if (sCmRecord) {
        sCmOk &= CharMoves_WriteFile(sCmRefDir, "coverage.txt", sCmBuf, sCmLen);
    } else {
        if (sCmOutDir != NULL) {
            CharMoves_WriteFile(sCmOutDir, "coverage.txt", sCmBuf, sCmLen);
        }
        sCmOk &= CharMoves_Compare("coverage.txt", sCmBuf, sCmLen);
    }
}

/* CHARMOVES_ONLY: a segment's name, names separated by commas, or * for all (traced, nothing compared). */
static bool32 CharMoves_Chosen(const char *name)
{
    size_t n = strlen(name);
    const char *at;
    if (sCmOnly == NULL || strcmp(sCmOnly, "*") == 0) {
        return TRUE;
    }
    for (at = sCmOnly; (at = strstr(at, name)) != NULL; at += n) {
        if ((at == sCmOnly || at[-1] == ',') && (at[n] == ',' || at[n] == '\0')) {
            return TRUE;
        }
    }
    return FALSE;
}

/* The next segment to play (CHARMOVES_ONLY: only those); FALSE when every run is over. */
static bool32 CharMoves_Advance(bool32 first)
{
    for (;;) {
        if (first) {
            first = FALSE;
        } else {
            sCmSeg++;
        }
        if (sCmSeg >= kCmRuns[sCmRun].count) {
            CharMoves_EndRun();
            sCmRun++;
            sCmSeg = 0;
            if (sCmRun >= CM_RUN_COUNT) {
                return FALSE;
            }
        }
        if (CharMoves_Chosen(kCmRuns[sCmRun].segs[sCmSeg].name)) {
            CharMoves_StartSegment();
            return TRUE;
        }
    }
}

static double CharMoves_TunableNum(const ModTunable *t)
{
    if (t == NULL) {
        return -999999.0;
    }
    return (t->type == MOD_TUNABLE_INT) ? (double)t->intVal : t->floatVal;
}

static bool32 CharMoves_ApplyTwo(const char *idA, const char *idB)
{
    int found = 0;
    Check_StopGame();
    ModLoader_RefreshDiscovery();
    for (int i = 0; i < ModLoader_GetModCount(); i++) {
        const ModInfo *m = ModLoader_GetMod(i);
        if (m != NULL) {
            bool32 on = !m->missing && (strcmp(m->id, idA) == 0 || strcmp(m->id, idB) == 0);
            ModLoader_SetModEnabled(i, on);
            found += on ? 1 : 0;
        }
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();
    return found == 2;
}

/* Step 3C4 CHARMOVES cases (b)-(g) + Item 7 attack flags. */
static void CharMoves_RunContractCases(void)
{
    Player *p = &gPlayers[PLAYER_1];
    bool32 ok = TRUE;
#define CM_CHECK(cond, ...)                                                                                                                \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf(CM_TAG " FAIL: " __VA_ARGS__);                                                                                          \
            printf("\n");                                                                                                                  \
            ok = FALSE;                                                                                                                    \
        }                                                                                                                                  \
    } while (0)

    /* (b) None of item 1's ported states is still a C function in gModPlayerStates[]. */
    for (int i = 0; i < sCmNameCount; i++) {
        CM_CHECK(ModPlayerState_CanResolve(sCmNameNew[i]), "(b) ported move '%s' does not resolve", sCmNameNew[i]);
        CM_CHECK(ModPlayerState_Find(sCmNameNew[i]) == NULL, "(b) ported move '%s' is still registered as a C state", sCmNameNew[i]);
        if (strcmp(sCmNameOld[i], "unknown") != 0) {
            CM_CHECK(ModPlayerState_Find(sCmNameOld[i]) == NULL, "(b) old C state '%s' is still in gModPlayerStates[]", sCmNameOld[i]);
        }
    }

    /* (d), (e), Item 7: borrowed moves + per-character tuning, copied/replaced move, attack flags. */
    if (!ModLoader_InstallFixtureMod("tests/mods/charmoves_main", "zz_cm_main") || !Check_ApplyOnly("charmoves.main")) {
        CM_CHECK(FALSE, "(d)/(e) failed to load tests/mods/charmoves_main");
    } else {
        int gliderId = ModChar_Find("charmoves.glider");
        int dasherId = ModChar_Find("charmoves.dasher");
        CM_CHECK(gliderId >= NUM_CHARACTERS && dasherId >= NUM_CHARACTERS,
                 "(d)/(e) fixture characters missing (glider=%d dasher=%d)", gliderId, dasherId);
        if (gliderId >= NUM_CHARACTERS) {
            memset(p, 0, sizeof(*p));
            p->charFlags.character = (u16)gliderId;
            CM_CHECK(ModPlayerState_Enter(p, "knuckles.glide") && ModPlayerState_IsActive(p, "knuckles.glide"),
                     "(d) charmoves.glider could not enter knuckles.glide");
            CM_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(p, "speed")) == 6.0,
                     "(d) charmoves.glider tuning.knuckles.glide.speed is %g (expected 6.0)",
                     CharMoves_TunableNum(ModPlayerState_GetTunable(p, "speed")));
            CM_CHECK(ModPlayerState_Enter(p, "tails.fly") && ModPlayerState_IsActive(p, "tails.fly"),
                     "(d) charmoves.glider could not enter tails.fly");

            /* Vanilla Knuckles must keep its own default glide speed (3.0). */
            p->charFlags.character = CHARACTER_KNUCKLES;
            CM_CHECK(ModPlayerState_Enter(p, "knuckles.glide"), "(d) vanilla Knuckles could not enter knuckles.glide");
            CM_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(p, "speed")) == 3.0,
                     "(d) vanilla Knuckles glide speed changed to %g (expected 3.0)",
                     CharMoves_TunableNum(ModPlayerState_GetTunable(p, "speed")));
        }
        if (dasherId >= NUM_CHARACTERS) {
            memset(p, 0, sizeof(*p));
            p->charFlags.character = (u16)dasherId;
            CM_CHECK(ModPlayerState_Enter(p, "charmoves.fast_air_dash") && p->qSpeedAirX == (s16)Q(12.0),
                     "(e) charmoves.fast_air_dash did not set speed_x=12 (got %d)", (int)p->qSpeedAirX);
            p->charFlags.character = CHARACTER_SONIC;
            CM_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(p, "sonic.air_dash.boost_x")) == 4.0,
                     "(e) vanilla sonic.air_dash.boost_x changed to %g (expected 4.0)",
                     CharMoves_TunableNum(ModPlayerState_GetTunable(p, "sonic.air_dash.boost_x")));
        }
        /* Item 7: move-driven no_itembox_bounce & break_tier */
        memset(p, 0, sizeof(*p));
        p->charFlags.character = CHARACTER_SONIC;
        CM_CHECK(ModPlayerState_Enter(p, "charmoves.heavy_strike") && ModPlayerState_NoItemBoxBounce(p) && ModPlayerState_BreakTier(p) == 3,
                 "(item7) charmoves.heavy_strike flags wrong (no_bounce=%d tier=%d)",
                 (int)ModPlayerState_NoItemBoxBounce(p), (int)ModPlayerState_BreakTier(p));
        p->charFlags.character = CHARACTER_KNUCKLES;
        CM_CHECK(ModPlayerState_Enter(p, "knuckles.uppercut") && ModPlayerState_NoItemBoxBounce(p) && ModPlayerState_BreakTier(p) == 3,
                 "(item7) knuckles.uppercut flags wrong (no_bounce=%d tier=%d)",
                 (int)ModPlayerState_NoItemBoxBounce(p), (int)ModPlayerState_BreakTier(p));
        CM_CHECK(ModPlayerState_Enter(p, "shared.ground") && !ModPlayerState_NoItemBoxBounce(p) && ModPlayerState_BreakTier(p) == 1,
                 "(item7) shared.ground flags wrong (no_bounce=%d tier=%d)",
                 (int)ModPlayerState_NoItemBoxBounce(p), (int)ModPlayerState_BreakTier(p));
    }
    ModLoader_RemoveFixtureMod("zz_cm_main");

    /* (c) & (f): sa3.moves.overwrite of shared.jump and knuckles.glide tunables. */
    if (!ModLoader_InstallFixtureMod("tests/mods/charmoves_overwrite", "zz_cm_overwrite") || !Check_ApplyOnly("charmoves.overwrite")) {
        CM_CHECK(FALSE, "(c)/(f) failed to load tests/mods/charmoves_overwrite");
    } else {
        memset(p, 0, sizeof(*p));
        p->charFlags.character = CHARACTER_KNUCKLES;
        CM_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(p, "knuckles.glide.speed")) == 5.0,
                 "(c)/(f) overwrite of knuckles.glide.speed gave %g (expected 5.0)",
                 CharMoves_TunableNum(ModPlayerState_GetTunable(p, "knuckles.glide.speed")));
        p->charFlags.character = CHARACTER_SONIC;
        CM_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(p, "shared.jump.impulse_q")) == (double)0x700,
                 "(c)/(f) overwrite of shared.jump.impulse_q gave %g (expected 1792)",
                 CharMoves_TunableNum(ModPlayerState_GetTunable(p, "shared.jump.impulse_q")));
    }
    ModLoader_RemoveFixtureMod("zz_cm_overwrite");

    /* (f) disabling a move a character binds produces the documented error naming both. */
    ModConsole_Clear();
    if (!ModLoader_InstallFixtureMod("tests/mods/charmoves_disable_err", "zz_cm_disable_err") || !Check_ApplyOnly("charmoves.disable_err")) {
        CM_CHECK(FALSE, "(f) failed to install tests/mods/charmoves_disable_err");
    } else {
        CM_CHECK(ModConsole_Has("knuckles") && ModConsole_Has("knuckles.glide"),
                 "(f) disabling knuckles.glide did not log an error naming both 'knuckles' and 'knuckles.glide'");
    }
    ModLoader_RemoveFixtureMod("zz_cm_disable_err");

    /* (g) deferred move resolution across mods (Item 8). */
    if (!ModLoader_InstallFixtureMod("tests/mods/charmoves_deferred_a", "zz_cm_def_a")
        || !ModLoader_InstallFixtureMod("tests/mods/charmoves_deferred_b", "zz_cm_def_b")) {
        CM_CHECK(FALSE, "(g) failed to install charmoves_deferred_a / _b");
    } else {
        ModConsole_Clear();
        CM_CHECK(CharMoves_ApplyTwo("charmoves.deferred_a", "charmoves.deferred_b"),
                 "(g) failed to apply charmoves.deferred_a + charmoves.deferred_b");
        CM_CHECK(ModChar_Find("charmoves.deferred_char") >= NUM_CHARACTERS && ModPlayerState_CanResolve("charmoves.later_move"),
                 "(g) character binding a move from a later mod failed to resolve");

        ModConsole_Clear();
        Check_ApplyOnly("charmoves.deferred_a");
        CM_CHECK(ModConsole_Has("charmoves.deferred_char") && ModConsole_Has("charmoves.later_move"),
                 "(g) missing move binding did not log an error naming both 'charmoves.deferred_char' and 'charmoves.later_move'");
    }
    ModLoader_RemoveFixtureMod("zz_cm_def_a");
    ModLoader_RemoveFixtureMod("zz_cm_def_b");
    Check_ApplyOnly(NULL);

    if (ok) {
        printf(CM_TAG " PASS (b)-(g) all %d ported states Lua-only, tunables/overwrite/borrow/replace/deferred/attack-flags OK\n",
               sCmNameCount);
    } else {
        sCmOk = FALSE;
    }
#undef CM_CHECK
}

static int RunHeadlessCharMovesStep(int frame, u16 *outKeys)
{
    Player *p = &gPlayers[PLAYER_1];
    Player *q = &gPlayers[PLAYER_2];
    const CmRun *run;
    const CmSegment *seg;

    if (frame == 0) {
        sCmRefDir = getenv("HEADLESS_CHARMOVES_REF");
        sCmOutDir = getenv("HEADLESS_CHARMOVES_OUT");
        sCmOnly = getenv("CHARMOVES_ONLY");
        sCmTrace = getenv("CHARMOVES_TRACE") ? atoi(getenv("CHARMOVES_TRACE")) : 0;
        sCmRecord = getenv("HEADLESS_CHARMOVES_RECORD") != NULL && strcmp(getenv("HEADLESS_CHARMOVES_RECORD"), "1") == 0;
        if (sCmOnly != NULL && sCmOnly[0] == '\0') {
            sCmOnly = NULL;
        }
        if (sCmOutDir != NULL && sCmOutDir[0] != '\0') {
            mkdir(sCmOutDir, 0755);
        } else {
            sCmOutDir = NULL;
        }
        if (sCmRefDir == NULL || sCmRefDir[0] == '\0') {
            printf(CM_TAG " FAIL: HEADLESS_CHARMOVES_REF (the folder of the references) is not set\n");
            return 0;
        }
        if (sCmRecord) {
            mkdir(sCmRefDir, 0755);
        }
        if (!CharMoves_LoadNames()) {
            if (sCmRecord) {
                /* the first recording: every move state under its own name */
                sCmLen = 0;
                CharMoves_Append("# CHARMOVES state names (CHARACTER_LUA_PLAN.md Step 3C4 item 7 a): <name in the references> <name the state has "
                                 "now>.\n# The references keep the names of the recording; a state renamed since is mapped here.\n");
                for (int i = 0; i < CM_MOVE_COUNT; i++) {
                    char line[160];
                    snprintf(line, sizeof(line), "%s %s\n", kCmMoveStates[i], kCmMoveStates[i]);
                    CharMoves_Append(line);
                }
                CharMoves_WriteFile(sCmRefDir, "state_names.txt", sCmBuf, sCmLen);
                sCmLen = 0;
                CharMoves_LoadNames();
            } else if (sCmOnly == NULL) {
                printf(CM_TAG " FAIL: no %s/state_names.txt\n", sCmRefDir);
                return 0;
            }
        }
        Check_StopGame();
        Check_ApplyOnly(NULL); /* the game's own content only */
        sCmOk = TRUE;
        sCmRun = 0;
        sCmSeg = 0;
        memset(sCmSeen, 0, sizeof(sCmSeen));
        if (!CharMoves_Advance(TRUE)) {
            printf(CM_TAG " FAIL: CHARMOVES_ONLY=%s names no segment\n", sCmOnly ? sCmOnly : "");
            return 0;
        }
        return -1;
    }

    run = &kCmRuns[sCmRun];
    seg = &run->segs[sCmSeg];
    sCmT++;
    if (!sCmPlaying) {
        bool32 control = sCmT > 150 && gInGameplayStage && !(p->moveState & MOVESTATE_IGNORE_INPUT) && !(p->moveState & MOVESTATE_IN_AIR);
        if (!control) {
            if (sCmT > CM_LOAD_MAX) {
                printf(CM_TAG " FAIL: %s, segment %s: never got control of the player\n", run->file, seg->name);
                sCmOk = FALSE;
                goto next;
            }
            return -1;
        }
        /* the segment starts: its spot, objects and water, the same random seed */
        gStageData.stageFlags |= 1; /* the stage's own objects stay away */
        gStageData.rings = (seg->rings >= 0) ? seg->rings : 10;
        if (seg->x >= 0) {
            CharMoves_Put(p, seg->x, seg->feet, seg->left);
            CharMoves_Put(q, seg->x + (seg->left ? 24 : -24), seg->feet, seg->left);
        }
        if (seg->water != 0) {
            s32 wx = (seg->x >= 0) ? seg->x : I(p->qWorldX);
            s32 wy = ((seg->x >= 0) ? seg->feet : I(p->qWorldY)) - seg->water;
            sCmWater.minX = (u16)(wx - 400), sCmWater.maxX = (u16)(wx + 400);
            sCmWater.minY = (u16)wy, sCmWater.maxY = (u16)(wy + 600);
            sCmWaterWas = gStageData.waterRanges;
            sCmWaterCountWas = gStageData.waterRangesCount;
            gStageData.waterRanges = &sCmWater;
            gStageData.waterRangesCount = 1;
            sCmWaterOn = TRUE;
        }
        if (seg->obj != CM_OBJ_NONE) {
            CharMoves_Spawn(seg->obj, ((seg->x >= 0) ? seg->x : I(p->qWorldX)) + seg->objX, ((seg->x >= 0) ? seg->feet : I(p->qWorldY)) + seg->objY);
        }
        if (getenv("CHARMOVES_MAP") != NULL) {
            /* writing scripts: the terrain around a point, 4 px a character (# solid on both layers, + on one) */
            const char *spec = getenv("CHARMOVES_MAP");
            int mx = 0, my = 0, mw = 480, mh = 240;
            for (; spec != NULL && sscanf(spec, "%d,%d,%d,%d", &mx, &my, &mw, &mh) == 4; spec = strchr(spec, ';') ? strchr(spec, ';') + 1 : NULL) {
            printf("map around (%d, %d), %d x %d, x from %d, y from %d\n", mx, my, mw, mh, mx - mw / 2, my - mh / 2);
            for (int yy = my - mh / 2; yy < my + mh / 2; yy += 4) {
                char row[512];
                int n = 0;
                for (int xx = mx - mw / 2; xx < mx + mw / 2 && n < 500; xx += 4) {
                    bool32 a = CharBoxes_SolidIn(xx, yy, 0), b = CharBoxes_SolidIn(xx, yy, 1);
                    row[n++] = (a && b) ? '#' : (a || b) ? '+' : '.';
                }
                row[n] = '\0';
                printf("%6d %s\n", yy, row);
            }
            }
        }
        gPseudoRandom = CM_SEED;
        sCmPlaying = TRUE;
        sCmScriptT = 0;
    } else {
        CharMoves_Line();
        sCmScriptT++;
    }

    /* a stretch of water: the water surface is on, as a stage with water has it (WaterEffects sets it there) */
    if (sCmWaterOn) {
        gCamera.unk69 = 1;
    }
    /* the partner out of the way in the alone runs */
    if (!run->partner) {
        q->qWorldX = p->qWorldX - Q(320);
        q->qWorldY = p->qWorldY - Q(200);
        q->qSpeedAirX = q->qSpeedAirY = q->qSpeedGround = 0;
    }
    if (CharMoves_Script(seg, p, outKeys)) {
        sCmPrevKeys = *outKeys;
        return -1;
    }

next:
    *outKeys = 0;
    sCmPrevKeys = 0;
    CharMoves_WaterOff();
    Check_StopGame();
    if (CharMoves_Advance(FALSE)) {
        return -1;
    }
    CharMoves_Coverage();
    if (sCmBuf != NULL) {
        free(sCmBuf);
        sCmBuf = NULL;
        sCmLen = sCmCap = 0;
    }
    if (sCmOnly == NULL && !sCmRecord) {
        CharMoves_RunContractCases();
    }
    if (sCmOk && sCmOnly == NULL) {
        printf(CM_TAG " PASS (a)-(g) %d runs %s, every move state performed (tests/charmoves/coverage.txt)\n", CM_RUN_COUNT, sCmRecord ? "recorded as the references" : "identical to the references");
    }
    return sCmOk ? 1 : 0;
}

/* ==========================================================================
 * HEADLESS_TEST_TEAMUPS=1 (check TEAMUPS, plan/spec/characters.md Step 3D):
 * Verifies 25-pair ability/team_type parity, custom char X+Sonic (both orders,
 * custom tag actions, pair animations, on_pair_init/update, custom tag sound,
 * companion spawn & attack), unlisted char Y (anyone only), targeted overwrites,
 * pair moves/tricks, disabling all 5 vanilla characters with X+Y, no-rebuild
 * tunable edits, and clean reset.
 * ========================================================================== */
#define TU_TAG "[TEAMUPS]"
static bool32 sTuOk = TRUE;
static int sTuPhase = 0;
static int sTuFrames = 0;
static int sTuCharX = -1;
static int sTuCharY = -1;
static bool32 sTuCheeseAttacked = FALSE;

extern void sub_801EBC0(s16 arg0, Player *p);

static int RunHeadlessTeamupsStep(int frame, u16 *outKeys)
{
    static const u32 kWantBits[NUM_CHARACTERS][NUM_CHARACTERS] = {
        [SONIC]    = { 0x43u, 0x40343u, 0x800043u, 0x3804bu, 0x601bu },
        [CREAM]    = { 0x8814bu, 0x43u, 0x40c2u, 0xc1d2u, 0x82611au },
        [TAILS]    = { 0xa00043u, 0x200342u, 0x43u, 0x4080cau, 0x20619au },
        [KNUCKLES] = { 0x100943u, 0x100cc2u, 0x1009cau, 0x43u, 0x12709au },
        [AMY]      = { 0x2615bu, 0x80619cu, 0xa19cu, 0x26026u, 0x43u },
    };
    static const u8 kWantType[NUM_CHARACTERS][NUM_CHARACTERS] = {
        [SONIC]    = { (u8)-1, 0, 0, 0, 0 },
        [CREAM]    = { 0, (u8)-1, 2, 1, 2 },
        [TAILS]    = { 0, 2, (u8)-1, 1, 2 },
        [KNUCKLES] = { 0, 1, 1, (u8)-1, 1 },
        [AMY]      = { 0, 2, 2, 1, (u8)-1 },
    };
#define TU_CHECK(cond, ...)                                                                                                                \
    do {                                                                                                                                   \
        if (!(cond)) {                                                                                                                     \
            printf(TU_TAG " FAIL: ");                                                                                                      \
            printf(__VA_ARGS__);                                                                                                           \
            printf("\n");                                                                                                                  \
            sTuOk = FALSE;                                                                                                                 \
        }                                                                                                                                  \
    } while (0)

    *outKeys = 0;

    if (sTuPhase == 0) {
        (void)frame;
        /* 1. 25-pair ability_bits & team_type parity + vanilla partner_ai & companion */
        for (int l = 0; l < NUM_CHARACTERS; l++) {
            for (int pr = 0; pr < NUM_CHARACTERS; pr++) {
                u32 gotBits = ModChar_GetPairAbilityFlags(l, pr);
                u8 gotType = ModChar_TeamTypeVariant(l, pr);
                TU_CHECK(gotBits == kWantBits[l][pr], "pair (%d,%d) ability_bits=0x%x want 0x%x", l, pr, (unsigned)gotBits,
                         (unsigned)kWantBits[l][pr]);
                TU_CHECK(gotType == kWantType[l][pr], "pair (%d,%d) team_type=%u want %u", l, pr, (unsigned)gotType,
                         (unsigned)kWantType[l][pr]);
            }
        }
        TU_CHECK(ModChar_HasAttackCompanionById(CREAM) && strcmp(ModChar_GetCompanion(CREAM), "cheese") == 0,
                 "Cream companion should be 'cheese'");
        TU_CHECK(!ModChar_HasAttackCompanionById(SONIC) && ModChar_GetCompanion(SONIC) == NULL, "Sonic should not have companion");
        TU_CHECK(strcmp(ModChar_GetPartnerAI(SONIC, TAILS), "vanilla_close") == 0, "Sonic+Tails partner_ai should be vanilla_close");
        TU_CHECK(strcmp(ModChar_GetPartnerAI(KNUCKLES, TAILS), "vanilla") == 0, "Knuckles+Tails partner_ai should be vanilla");
        TU_CHECK(strcmp(ModChar_GetPartnerAI(SONIC, CREAM), "vanilla_close") == 0, "Sonic+Cream partner_ai should be vanilla_close");

        /* 2. Custom char X + Sonic (both orders) + unlisted char Y (anyone only) */
        ModConsole_Clear();
        if (!ModLoader_InstallFixtureMod("tests/mods/teamups_main", "zz_tu_main") || !Check_ApplyOnly("teamups.main")) {
            TU_CHECK(FALSE, "failed to install/apply tests/mods/teamups_main");
            return 0;
        }
        sTuCharX = ModChar_Find("teamups.char_x");
        sTuCharY = ModChar_Find("teamups.char_y");
        TU_CHECK(sTuCharX >= NUM_CHARACTERS && sTuCharY >= NUM_CHARACTERS, "fixture chars missing (X=%d Y=%d)", sTuCharX, sTuCharY);
        TU_CHECK(!ModConsole_Has("nonexistent_ghost_partner"), "unknown partner in interactions should not log error");

        if (sTuCharX >= NUM_CHARACTERS && sTuCharY >= NUM_CHARACTERS) {
            /* X + Sonic: ability_bits, team_type, team_name, tag_action, pair anims, pair sound, companion */
            TU_CHECK(ModChar_TeamTypeVariant(sTuCharX, SONIC) == 1, "X+Sonic team_type=%u want 1 (power)",
                     (unsigned)ModChar_TeamTypeVariant(sTuCharX, SONIC));
            TU_CHECK(strcmp(ModChar_TeamName(sTuCharX, SONIC), "X-SONIC") == 0, "X+Sonic team_name wrong");
            TU_CHECK(ModChar_GetPairAbilityFlags(sTuCharX, SONIC) == 0x800041u, "X+Sonic bits=0x%x want 0x800041",
                     (unsigned)ModChar_GetPairAbilityFlags(sTuCharX, SONIC));
            TU_CHECK(ModChar_HasAttackCompanionById(sTuCharX) && strcmp(ModChar_GetCompanion(sTuCharX), "cheese") == 0,
                     "char_x should have cheese companion");

            const char *xGroundTag = ModChar_GetPairTagAction(SONIC, sTuCharX, FALSE);
            TU_CHECK(xGroundTag != NULL && strcmp(xGroundTag, "teamups.x_tag_ground") == 0, "Sonic+X ground tag='%s'",
                     xGroundTag ? xGroundTag : "(null)");
            TU_CHECK(ModChar_PairTagActionIsFn(SONIC, sTuCharX, TRUE), "Sonic+X air tag should be a Lua function");

            s16 animA = -1, animB = -1;
            u16 varA = 0, varB = 0;
            TU_CHECK(ModChar_ResolvePairSlot(sTuCharX, SONIC, TRUE, MOD_SLOT_IDLE, &animA, &varA)
                         && animA == (s16)SpriteStore_FindAnim("sonic.await_input_a"),
                     "X as partner of Sonic idle pair anim mismatch (got %d)", (int)animA);
            TU_CHECK(ModChar_ResolvePairSlot(SONIC, sTuCharX, TRUE, MOD_SLOT_IDLE, &animB, &varB)
                         && animB == (s16)SpriteStore_FindAnim("sonic.await_input_b"),
                     "Sonic overwritten as partner of X idle pair anim mismatch (got %d)", (int)animB);

            u16 tagSound = ModChar_SoundCueForPair(sTuCharX, SONIC, FALSE, MOD_SND_TAG_GROUND, 0);
            TU_CHECK(tagSound != 0 && tagSound == (u16)ModAudio_FindCue("se.spin_release"), "X+Sonic tag_ground sound=%u want se.spin_release",
                     (unsigned)tagSound);

            /* Unlisted Y (anyone only): as partner with Sonic & as leader with Tails */
            const char *yTagG = ModChar_GetPairTagAction(SONIC, sTuCharY, FALSE);
            const char *tailsTagG = ModChar_GetPairTagAction(sTuCharY, TAILS, FALSE);
            TU_CHECK(yTagG != NULL && strcmp(yTagG, "teamups.y_tag_ground") == 0, "Sonic+Y ground tag='%s'", yTagG ? yTagG : "(null)");
            TU_CHECK(tailsTagG != NULL && strcmp(tailsTagG, "tag.tails_ground") == 0, "Y+Tails ground tag='%s'",
                     tailsTagG ? tailsTagG : "(null)");
            TU_CHECK(ModChar_GetPairAbilityFlags(sTuCharY, TAILS) == 0x800043u, "Y+Tails bits=0x%x want 0x800043",
                     (unsigned)ModChar_GetPairAbilityFlags(sTuCharY, TAILS));
        }

        /* Enter live stage with X leading Sonic to verify on_pair_init/update, companion spawn & attack, tag fn */
        Check_StopGame();
        PrepareTestStageWithPair(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f, sTuCharX, SONIC);
        ModChar_SetPlayerChar(PLAYER_1, sTuCharX);
        ModChar_SetPlayerChar(PLAYER_2, SONIC);
        sTuPhase = 1;
        sTuFrames = 0;
        sTuCheeseAttacked = FALSE;
        return -1;
    }

    if (sTuPhase == 1) {
        sTuFrames++;
        if (sTuFrames == 25) {
            Player *p1 = &gPlayers[PLAYER_1];
            Player *p2 = &gPlayers[PLAYER_2];
            TU_CHECK(ModChar_HasAttackCompanion(p1), "live stage char_x p1 should have attack companion");
            TU_CHECK(gStageData.taskCheese != NULL, "live stage char_x did not spawn Cheese companion task");
            if (gStageData.taskCheese != NULL) {
                p1->unkBC = 64;
                p1->unkB0 = p1->qWorldX + Q(48);
                p1->unkB4 = p1->qWorldY;
                sub_801EBC0(9, p1);
            }
            /* Also test Lua tag-action function invocation (Sonic leading X, in air) */
            TU_CHECK(ModChar_InvokePairTagActionFn(p2, p1, TRUE), "Sonic+X Lua air tag fn invocation failed");
        } else if (sTuFrames == 28) {
            if (gStageData.taskCheese != NULL) {
                Cheese *c = (Cheese *)TASK_DATA(gStageData.taskCheese);
                sTuCheeseAttacked = ((c->moveState & 2) != 0);
            }
            TU_CHECK(sTuCheeseAttacked, "Cheese companion did not enter attacking state for custom char_x");
            TU_CHECK(ModConsole_Has("TEAMUPS_X_LEADER_INIT"), "char_x on_pair_init did not run");
            TU_CHECK(ModConsole_Has("TEAMUPS_X_LEADER_UPDATE_5"), "char_x on_pair_update did not run every frame");
            TU_CHECK(ModConsole_Has("TEAMUPS_X_TAG_AIR_FN"), "char_x Lua air tag fn did not run");
            Check_StopGame();
            sTuPhase = 2;
        }
        return -1;
    }

    /* Phase 2: targeted overwrites, pair moves/tricks, no-rebuild tunables, disable-all-5, clean reset */
    {
        Player tmp[2];
        if (!ModLoader_InstallFixtureMod("tests/mods/teamups_overwrite", "zz_tu_overwrite")
            || !CharMoves_ApplyTwo("teamups.main", "teamups.overwrite")) {
            TU_CHECK(FALSE, "failed to apply teamups.main + teamups.overwrite");
        } else {
            s16 animT = -1;
            u16 varT = 0;
            int charX = ModChar_Find("teamups.char_x");
            int charY = ModChar_Find("teamups.char_y");
            /* Targeted overwrite: Tails+Sonic changed, Tails+Knuckles untouched */
            TU_CHECK(ModChar_ResolvePairSlot(TAILS, SONIC, TRUE, MOD_SLOT_IDLE, &animT, &varT)
                         && animT == (s16)SpriteStore_FindAnim("tails.await_input_a"),
                     "Tails+Sonic targeted anim overwrite failed (got %d)", (int)animT);
            TU_CHECK(strcmp(ModChar_GetPartnerAI(SONIC, TAILS), "vanilla") == 0, "Tails+Sonic partner_ai overwrite failed");
            TU_CHECK(!ModChar_ResolvePairSlot(TAILS, KNUCKLES, TRUE, MOD_SLOT_IDLE, &animT, &varT),
                     "Tails+Knuckles should not get Tails+Sonic idle override");

            /* Knuckles anyone overwrite vs Sonic+Knuckles vanilla */
            const char *kAnyTag = ModChar_GetPairTagAction(charY, KNUCKLES, FALSE);
            const char *kSonTag = ModChar_GetPairTagAction(SONIC, KNUCKLES, FALSE);
            TU_CHECK(kAnyTag != NULL && strcmp(kAnyTag, "teamups.knux_anyone_tag") == 0, "Y+Knuckles anyone tag='%s'",
                     kAnyTag ? kAnyTag : "(null)");
            TU_CHECK(kSonTag != NULL && strcmp(kSonTag, "tag.knuckles_ground") == 0, "Sonic+Knuckles tag changed to '%s'",
                     kSonTag ? kSonTag : "(null)");

            /* Pair moves/tricks: Knuckles+char_x only, not Knuckles+Tails */
            memset(tmp, 0, sizeof(tmp));
            gPlayers[0].charFlags.character = KNUCKLES;
            gPlayers[0].charFlags.partnerIndex = 1;
            gPlayers[1].charFlags.character = (u16)charX;
            bool32 spec = FALSE;
            const char *mTrick = ModChar_ResolvePairMove(&gPlayers[0], MOD_PAIR_MOVE_TRICK_UP, &spec);
            const char *mAtk = ModChar_ResolvePairMove(&gPlayers[0], MOD_PAIR_MOVE_ATTACK_AIR, &spec);
            TU_CHECK(mTrick != NULL && strcmp(mTrick, "teamups.pair_trick_up") == 0, "Knuckles+X trick_up='%s'",
                     mTrick ? mTrick : "(null)");
            TU_CHECK(mAtk != NULL && strcmp(mAtk, "teamups.pair_atk_air") == 0, "Knuckles+X attack_air='%s'",
                     mAtk ? mAtk : "(null)");
            gPlayers[1].charFlags.character = TAILS;
            const char *mTailsTrick = ModChar_ResolvePairMove(&gPlayers[0], MOD_PAIR_MOVE_TRICK_UP, &spec);
            TU_CHECK(mTailsTrick == NULL || strcmp(mTailsTrick, "teamups.pair_trick_up") != 0,
                     "Knuckles+Tails should not get Knuckles+X pair trick_up");

            /* No-rebuild tunable edit on tag.hold_jump */
            gPlayers[0].charFlags.character = SONIC;
            TU_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(&gPlayers[0], "tag.hold_jump.impulse_q")) == (double)0x600,
                     "tag.hold_jump.impulse_q overwrite failed (got %g)",
                     CharMoves_TunableNum(ModPlayerState_GetTunable(&gPlayers[0], "tag.hold_jump.impulse_q")));
        }
        ModLoader_RemoveFixtureMod("zz_tu_overwrite");

        /* Disable all 5 vanilla characters with X + Y */
        if (!ModLoader_InstallFixtureMod("tests/mods/teamups_disable_all", "zz_tu_disall")
            || !CharMoves_ApplyTwo("teamups.main", "teamups.disable_all")) {
            TU_CHECK(FALSE, "failed to apply teamups.main + teamups.disable_all");
        } else {
            int charX = ModChar_Find("teamups.char_x");
            int charY = ModChar_Find("teamups.char_y");
            for (int c = 0; c < NUM_CHARACTERS; c++) {
                TU_CHECK(ModChar_IsDisabled(c), "vanilla char %d should be disabled", c);
            }
            TU_CHECK(charX >= NUM_CHARACTERS && charY >= NUM_CHARACTERS, "X/Y missing with all 5 vanilla disabled");
            TU_CHECK(ModChar_GetPairAbilityFlags(charX, charY) != 0 && ModChar_GetPairAbilityFlags(charY, charX) != 0,
                     "X+Y / Y+X ability_bits should resolve with all 5 vanilla disabled");
            TU_CHECK(ModChar_GetPairTagAction(charX, charY, FALSE) != NULL && ModChar_GetPairTagAction(charY, charX, FALSE) != NULL,
                     "X+Y / Y+X tag_action should resolve with all 5 vanilla disabled");
            TU_CHECK(ModChar_HasAttackCompanionById(charX), "char_x companion should work with all 5 vanilla disabled");
        }
        ModLoader_RemoveFixtureMod("zz_tu_disall");
        ModLoader_RemoveFixtureMod("zz_tu_main");
        Check_ApplyOnly(NULL);

        /* Clean reset check */
        for (int c = 0; c < NUM_CHARACTERS; c++) {
            TU_CHECK(!ModChar_IsDisabled(c), "vanilla char %d still disabled after reset", c);
        }
        TU_CHECK(strcmp(ModChar_GetPartnerAI(SONIC, TAILS), "vanilla_close") == 0, "Tails+Sonic partner_ai not restored after reset");
        TU_CHECK(strcmp(ModChar_GetPairTagAction(SONIC, KNUCKLES, FALSE), "tag.knuckles_ground") == 0,
                 "Sonic+Knuckles tag_action not restored after reset");
        gPlayers[0].charFlags.character = SONIC;
        TU_CHECK(CharMoves_TunableNum(ModPlayerState_GetTunable(&gPlayers[0], "tag.hold_jump.impulse_q")) == (double)0x4E0,
                 "tag.hold_jump.impulse_q not restored after reset (got %g)",
                 CharMoves_TunableNum(ModPlayerState_GetTunable(&gPlayers[0], "tag.hold_jump.impulse_q")));
    }

    if (sTuOk) {
        printf(TU_TAG " PASS all Step 3D team-up contract cases (25-pair parity, X+Sonic, Y anyone, overwrites, pair moves, disable-all-5, tunables, companion, reset)\n");
    }
#undef TU_CHECK
    return sTuOk ? 1 : 0;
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
    static u32 sPrePauseTiles[OAM_ENTRY_COUNT];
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
            if (gStageData.taskBoss != NULL) {
                sSub = 2;
                sTimer = 0;
                printf("[BOSS_TEST] Boss5 triggered at frame=%d player=(%ld,%ld) cam=(%ld,%ld)\n", frame,
                       (long)I(gPlayers[0].qWorldX), (long)I(gPlayers[0].qWorldY), (long)gCamera.x, (long)gCamera.y);
            } else if (sTimer > 900) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not trigger within 900 frames (playerX=%ld, taskBoss=%p)\n",
                        (long)I(gPlayers[0].qWorldX), (void *)gStageData.taskBoss);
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
                    sPrePauseTiles[i] = gOamHwExtPic[i].picture;
                    sHasValidPreTile[i] = (isWorldObj && gOamHwExtPic[i].picture != 0);
                }
                sSub = 3;
                sTimer = 0;
            } else if (sTimer > 4500) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 did not complete 2 vertical wraps (wraps=%d bossY=%ld inCombat=%d)\n", sWrapCount,
                        (long)bossY, (int)inCombat);
                exit(1);
            }
        } else if (sSub == 3) {
            /* Pause/Unpause OAM picture preservation check on Boss5 */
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
                    if (sHasValidPreTile[i] && gOamHwExtPic[i].picture != 0) {
                        nonZeroPost++;
                    }
                }
                if (nonZeroPost == 0) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Boss5 lost all active world OAM pictures across pause\n");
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
            if (!ModBosses_SetGemerlState35(sGemerlTask, 40, 80, Q(4), TRUE)) {
                fprintf(stderr, "[BOSS_TEST] FAIL: CreateGemerl did not return Lua Gemerl task\n");
                exit(1);
            }
            sSub = 2;
            sTimer = 0;
        } else if (sSub == 2) {
            s32 stateId = 35;
            u8 atkSlot = 0;
            gPlayers[0].qWorldX = Q(1280);
            gPlayers[1].qWorldX = Q(1280);
            ModBosses_InspectGemerl(sGemerlTask, &stateId, &atkSlot);
            if (atkSlot >= 10) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 unk2F=%u overflowed at 426x240\n", (unsigned)atkSlot);
                exit(1);
            }
            if ((sTimer >= 2 && stateId != 35) || sTimer > 200) {
                if (stateId == 35) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 softlocked at 426x240 (unk2F=%u)\n", (unsigned)atkSlot);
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
                ModBosses_SetGemerlState35(sGemerlTask, 984, 80, -Q(6), FALSE);
                sSub = 3;
                sTimer = 0;
            }
        } else if (sSub == 3) {
            s32 stateId = 35;
            u8 atkSlot = 0;
            gPlayers[0].qWorldX = Q(1280);
            gPlayers[1].qWorldX = Q(1280);
            ModBosses_InspectGemerl(sGemerlTask, &stateId, &atkSlot);
            if (atkSlot >= 10) {
                fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 unk2F=%u overflowed at 1024x480\n", (unsigned)atkSlot);
                exit(1);
            }
            if (sTimer == 30) {
                DumpHeadlessNamedPng("gemerl_state35.png");
            }
            if ((sTimer >= 2 && stateId != 35) || sTimer > 300) {
                if (stateId == 35) {
                    fprintf(stderr, "[BOSS_TEST] FAIL: Gemerl_State_35 softlocked at 1024x480 (unk2F=%u)\n", (unsigned)atkSlot);
                    exit(1);
                }
                printf("[BOSS_TEST] Gemerl_State_35 426x240 & 1024x480 PASSED (unk2F=%u)\n", (unsigned)atkSlot);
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
            StoreSaveFile();
            ModLoader_Shutdown();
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
    static u32 sPrePauseTiles[OAM_ENTRY_COUNT];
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
                        sPrePauseTiles[i] = gOamHwExtPic[i].picture;
                        sHasPreTile[i] = ((gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) && gOamHwExtPic[i].picture != 0);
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
                    sPrePauseTiles[i] = gOamHwExtPic[i].picture;
                    sHasPreTile[i] = ((gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) && gOamHwExtPic[i].picture != 0);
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
                    if (sHasPreTile[i] && gOamHwExtPic[i].picture != 0) {
                        nonZeroPost++;
                    }
                }
                if (nonZeroPost == 0) {
                    fprintf(stderr, "[SPECIAL_TEST] FAIL: Special Stage OAM pictures lost after Pause\n");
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
    StoreSaveFile();
    ModLoader_Shutdown();
    RomLoader_Shutdown();
    exit(0);
}

/*
 * HEADLESS_TEST_RINGS=1 (check RINGS, RING_FIX_PLAN.md Section 2 item 3).
 * (a) Dropped rings on every view: in Zone 1 Act 1, Sonic (partner Tails) is hit holding 50 rings, so
 *     32 rings scatter (the game's cap). The scatter task (gTask_03001CFC) is wrapped for the
 *     observation: before it runs, its rings, the camera, the view size and the stage timer are kept;
 *     after it, the OAM entries it made are the rings it drew. Every ring whose drawn position is
 *     inside the view with the game's margins (x -7..W+7, y -7..H+7) must be drawn, in ring order,
 *     at its position, and no other; the only gaps allowed are the game's blinking (a ring's timer
 *     <= 0x1F on frames with timer & 2). Run at every aspect-ratio preset (Auto with a 1280x544
 *     window), at zoom 0.5 and 2.0, and with the zoom target swinging between 0.5 and 2.0 every 20
 *     frames, so the view changes size on most frames. A ring counts as in the view when the game's
 *     margins hold and its picture overlaps the view (the renderer draws nothing else). Every run whose
 *     view is larger than 240x160 must draw rings outside it (else it proves nothing).
 * (b) The warp-ring sparkle: entering a warp ring (Player_800AD24) and a factory ring
 *     (Player_800AE14) from a stand starts the 12-piece burst with piece 0 at speed (0, 0) and
 *     piece 1 at (11, 0) (the GBA's: COS 2818 and SIN 0, read from ROM past gSineTable, shifted
 *     by 8); pieces 2-11 at the speeds of the spiral (angle 0xDF + 0xE0 per piece), and every piece
 *     moves by its speed each frame.
 */
#define RINGS_PREFIX "[RINGS] "
extern void Task_802B71C(void);
extern void Player_8014550(Player *p);
extern void Player_800AD24(Player *p);
extern void Player_800AE14(Player *p);
extern bool32 Test_GetWarpSparkle(s16 speeds[12][2], s16 offsets[12][2]);

typedef struct {
    const char *name;
    AspectRatioMode aspect;
    f32 zoom;
    bool8 swing; /* the zoom target swings between 0.5 and 2.0 */
} RingsRun;

static const RingsRun kRingsRuns[] = {
    { "3:2", ASPECT_3_2, 1.0f, FALSE },
    { "4:3", ASPECT_4_3, 1.0f, FALSE },
    { "16:10", ASPECT_16_10, 1.0f, FALSE },
    { "16:9", ASPECT_16_9, 1.0f, FALSE },
    { "21:9", ASPECT_21_9, 1.0f, FALSE },
    { "auto 1280x544", ASPECT_AUTO, 1.0f, FALSE },
    { "16:9 zoom 0.5", ASPECT_16_9, 0.5f, FALSE },
    { "16:9 zoom 2.0", ASPECT_16_9, 2.0f, FALSE },
    { "16:9 zoom changing", ASPECT_16_9, 1.0f, TRUE },
};

static bool32 sRgOk = TRUE;
static int sRgFrames, sRgExpected, sRgDrawn, sRgWide, sRgBlinkGaps, sRgSizes;
static int sRgLastW, sRgLastH;
static s32 sRgDx, sRgDy;
static int sRgMismatchReports;

#define RINGS_FAIL(...)                                                                                                                    \
    do {                                                                                                                                   \
        printf(RINGS_PREFIX "FAIL: " __VA_ARGS__);                                                                                         \
        printf("\n");                                                                                                                      \
        sRgOk = FALSE;                                                                                                                     \
    } while (0)

/* Runs in place of the scatter task's own function while a run watches it. */
static void Rings_WatchTask(void)
{
    Strc_3001CFC *strc = TASK_DATA(gCurTask);
    Strc_3001CFC_sub pre[32];
    const s32 camX = gCamera.x, camY = gCamera.y;
    const u32 timer = gStageData.timer;
    const s32 w = DISPLAY_WIDTH, h = DISPLAY_HEIGHT;
    const int from = gOamFreeIndex;
    int to, k;
    bool32 any = FALSE;

    const SpriteFrame *f;
    memcpy(pre, strc->unk28, sizeof(pre));
    Task_802B71C();
    to = gOamFreeIndex;
    /* the ring's picture: drawn at (x - originX, y - originY), and only when it overlaps the view (the
     * renderer's cull, PlaceSprite in sprite.c); the scatter task's own test is the margins */
    f = SpriteGetFrame(&strc->s);
    if (f == NULL) {
        RINGS_FAIL("the scattered ring sprite has no picture");
        return;
    }
    sRgDx = -(s32)f->originX;
    sRgDy = -(s32)f->originY;

    if (w != sRgLastW || h != sRgLastH) {
        sRgSizes++;
        sRgLastW = w;
        sRgLastH = h;
    }
    k = from;
    for (int i = 0; i < 32; i++) {
        const Strc_3001CFC_sub *post = &strc->unk28[i];
        s32 x, y;
        u16 drawC;
        bool32 inView, blink;
        if (pre[i].unkC == 0) {
            continue;
        }
        any = TRUE;
        x = I(pre[i].qWorldX + pre[i].unk8) - camX;
        y = I(pre[i].qWorldY + pre[i].unkA) - camY;
        drawC = (post->unkC == 0) ? 1 : pre[i].unkC; /* a ring collected this frame is drawn with timer 1 */
        inView = (x >= -7) && (x <= w + 7) && (y >= -7) && (y <= h + 7) && (x + sRgDx + f->width >= 0) && (x + sRgDx <= w)
                 && (y + sRgDy + f->height >= 0) && (y + sRgDy <= h);
        blink = (drawC <= 0x1F) && (timer & 2);
        if (!inView) {
            continue;
        }
        if (blink) {
            sRgBlinkGaps++;
            continue;
        }
        sRgExpected++;
        if (k >= to) {
            if (sRgMismatchReports++ < 8) {
                RINGS_FAIL("ring %d at (%d, %d) in the %dx%d view (timer %u) was not drawn", i, (int)x, (int)y, (int)w, (int)h, (unsigned)drawC);
            }
            continue;
        }
        if (gOamMallocExtX[k] - x != sRgDx || gOamMallocExtY[k] - y != sRgDy) {
            if (sRgMismatchReports++ < 8) {
                RINGS_FAIL("ring %d at (%d, %d) in the %dx%d view: drawn entry %d at (%d, %d), not the ring's place", i, (int)x, (int)y,
                           (int)w, (int)h, k, gOamMallocExtX[k], gOamMallocExtY[k]);
            }
        } else {
            sRgDrawn++;
            if (x > 247 || y > 167) {
                sRgWide++;
            }
        }
        k++;
    }
    if (k != to && sRgMismatchReports++ < 8) {
        RINGS_FAIL("%d OAM entries drawn by the scatter task, %d rings expected", to - from, k - from);
    }
    if (any) {
        sRgFrames++;
    }
}

static bool32 Rings_SparkleCheck(const char *what, int frames, s16 speeds[12][2], s16 offsets[12][2])
{
    bool32 ok = TRUE;
    u16 theta = 0xDF;
    if (speeds[0][0] != 0 || speeds[0][1] != 0) {
        RINGS_FAIL("%s: sparkle piece 0 speed (%d, %d), expected (0, 0)", what, speeds[0][0], speeds[0][1]);
        ok = FALSE;
    }
    if (speeds[1][0] != 11 || speeds[1][1] != 0) {
        RINGS_FAIL("%s: sparkle piece 1 speed (%d, %d), expected the GBA's (11, 0)", what, speeds[1][0], speeds[1][1]);
        ok = FALSE;
    }
    for (int k = 2; k < 12; k++) {
        s16 ex = COS(theta) >> ((k >> 2) + 8);
        s16 ey = SIN(theta) >> ((k >> 2) + 8);
        if (speeds[k][0] != ex || speeds[k][1] != ey) {
            RINGS_FAIL("%s: sparkle piece %d speed (%d, %d), expected (%d, %d)", what, k, speeds[k][0], speeds[k][1], ex, ey);
            ok = FALSE;
        }
        theta = (theta + 0xE0) & 0x3FF;
    }
    for (int k = 0; k < 12; k++) {
        if (offsets[k][0] != speeds[k][0] * frames || offsets[k][1] != speeds[k][1] * frames) {
            RINGS_FAIL("%s: sparkle piece %d moved (%d, %d) in %d frames at speed (%d, %d)", what, k, offsets[k][0], offsets[k][1], frames,
                       speeds[k][0], speeds[k][1]);
            ok = FALSE;
        }
    }
    return ok;
}

static int RunHeadlessRingsStep(int frame, u16 *outKeys)
{
    static int sPhase = 0, sRun = 0, sStart = 0, sWatchStart = 0, sSparkle = 0;
    Player *p = &gPlayers[PLAYER_1];
    const int nRuns = (int)ARRAY_COUNT(kRingsRuns);
    (void)outKeys;

    switch (sPhase) {
        case 0: /* start the run's stage */
            if (sRun < nRuns) {
                const RingsRun *r = &kRingsRuns[sRun];
                if (r->aspect == ASPECT_AUTO) {
                    VideoConfig_OnWindowResized(1280, 544);
                }
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), r->aspect, r->zoom);
            } else {
                PrepareSinglePlayerTestStage(LEVEL_INDEX(ZONE_1, ACT_1), ASPECT_3_2, 1.0f);
            }
            sStart = frame;
            sPhase = 1;
            return -1;
        case 1: /* wait for control, standing */
            if (frame - sStart > 900) {
                RINGS_FAIL("run %d: never got control of the player", sRun);
                return 0;
            }
            if (frame - sStart < 200 || !gInGameplayStage || (p->moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IN_AIR))) {
                return -1;
            }
            if (sRun >= nRuns) {
                s16 speeds[12][2], offsets[12][2];
                if (sSparkle == 0) {
                    Player_800AD24(p);
                } else {
                    Player_800AE14(p);
                }
                if (!Test_GetWarpSparkle(speeds, offsets)) {
                    RINGS_FAIL("%s: no sparkle burst running after the entry", sSparkle == 0 ? "warp ring" : "factory ring");
                    return 0;
                }
                sWatchStart = frame;
                sPhase = 3;
                return -1;
            }
            if (gTask_03001CFC == NULL || gTask_03001CFC->main != Task_802B71C) {
                RINGS_FAIL("run %d: the scatter task is missing or not the single-player one", sRun);
                return 0;
            }
            p->framesInvulnerable = 0;
            p->framesInvincible = 0;
            gStageData.rings = 50;
            Player_8014550(p);
            {
                Strc_3001CFC *strc = TASK_DATA(gTask_03001CFC);
                int active = 0;
                for (int i = 0; i < 32; i++) {
                    active += strc->unk28[i].unkC != 0;
                }
                if (active != 32) {
                    RINGS_FAIL("run %d: %d rings scattered, expected 32", sRun, active);
                    return 0;
                }
            }
            gTask_03001CFC->main = Rings_WatchTask;
            sRgFrames = sRgExpected = sRgDrawn = sRgWide = sRgBlinkGaps = sRgSizes = 0;
            sRgLastW = sRgLastH = -1;
            sRgMismatchReports = 0;
            sWatchStart = frame;
            sPhase = 2;
            return -1;
        case 2: { /* watch until every ring is gone */
            const RingsRun *r = &kRingsRuns[sRun];
            Strc_3001CFC *strc = TASK_DATA(gTask_03001CFC);
            int active = 0;
            if (r->swing && ((frame - sWatchStart) % 20) == 0) {
                VideoConfig_SetCameraZoom((((frame - sWatchStart) / 20) % 2 == 0) ? 0.5f : 2.0f);
            }
            for (int i = 0; i < 32; i++) {
                active += strc->unk28[i].unkC != 0;
            }
            if (active != 0 && frame - sWatchStart < 400) {
                return -1;
            }
            gTask_03001CFC->main = Task_802B71C;
            printf(RINGS_PREFIX "(a) %-18s view %ux%u: %d frames, %d view sizes, %d ring draws expected, %d drawn (%d outside 240x160), "
                               "%d blink gaps\n",
                   r->name, gDisplayWidth, gDisplayHeight, sRgFrames, sRgSizes, sRgExpected, sRgDrawn, sRgWide, sRgBlinkGaps);
            if (active != 0) {
                RINGS_FAIL("%s: %d rings still out after 400 frames", r->name, active);
            }
            if (sRgFrames < 100 || sRgExpected == 0 || sRgDrawn != sRgExpected) {
                RINGS_FAIL("%s: %d of %d expected ring draws over %d frames", r->name, sRgDrawn, sRgExpected, sRgFrames);
            }
            if ((gDisplayWidth > 240 || gDisplayHeight > 160) && sRgWide == 0) {
                RINGS_FAIL("%s: no ring was drawn outside the GBA's 240x160, so the run proves nothing", r->name);
            }
            if (r->swing && sRgSizes < 20) {
                RINGS_FAIL("%s: the view changed size only %d times", r->name, sRgSizes);
            }
            sRun++;
            sPhase = 0;
            return -1;
        }
        case 3: { /* the burst: speeds now, movement after 20 frames */
            s16 speeds[12][2], offsets[12][2];
            const char *what = sSparkle == 0 ? "warp ring" : "factory ring";
            if (frame - sWatchStart < 20) {
                return -1;
            }
            if (!Test_GetWarpSparkle(speeds, offsets)) {
                RINGS_FAIL("%s: the sparkle burst ended within 20 frames", what);
                return 0;
            }
            if (Rings_SparkleCheck(what, 20, speeds, offsets)) {
                printf(RINGS_PREFIX "(b) %s: piece 0 (%d, %d), piece 1 (%d, %d), pieces 2-11 as the spiral; moved by their speeds over 20 "
                                   "frames\n",
                       what, speeds[0][0], speeds[0][1], speeds[1][0], speeds[1][1]);
            }
            if (++sSparkle < 2) {
                sPhase = 0;
                return -1;
            }
            Check_StopGame();
            printf(RINGS_PREFIX "%s\n", sRgOk ? "PASS" : "FAIL");
            return sRgOk ? 1 : 0;
        }
    }
    return -1;
}

static bool TasReplay_Load(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        fprintf(stderr, "[TAS] FAIL: cannot open %s\n", path);
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long fsize = ftell(fp);
    if (fsize < 2) {
        fprintf(stderr, "[TAS] FAIL: %s is empty (%ld bytes)\n", path, fsize);
        fclose(fp);
        return false;
    }
    rewind(fp);
    u8 *buf = (u8 *)malloc((size_t)fsize);
    if (buf == NULL || fread(buf, 1, (size_t)fsize, fp) != (size_t)fsize) {
        free(buf);
        fclose(fp);
        return false;
    }
    fclose(fp);

    u32 ctrlOffset = 0;
    u32 stride = 2;
    if (fsize >= 256 && memcmp(buf, "VBM\x1a", 4) == 0) {
        u8 ctrlFlags = buf[0x15];
        u32 numCtrls = 0;
        for (int b = 0; b < 4; b++) {
            if (ctrlFlags & (1u << b)) numCtrls++;
        }
        if (numCtrls == 0) numCtrls = 1;
        stride = 2u * numCtrls;
        ctrlOffset = (u32)buf[0x3C] | ((u32)buf[0x3D] << 8) | ((u32)buf[0x3E] << 16) | ((u32)buf[0x3F] << 24);
        if (ctrlOffset >= (u32)fsize) {
            fprintf(stderr, "[TAS] FAIL: invalid VBM ctrl_offset=%u (size=%ld)\n", ctrlOffset, fsize);
            free(buf);
            return false;
        }
    }

    u32 totalSamples = ((u32)fsize - ctrlOffset) / stride;
    if (sTasStartFrame >= totalSamples) {
        fprintf(stderr, "[TAS] FAIL: start frame %u >= total samples %u\n", sTasStartFrame, totalSamples);
        free(buf);
        return false;
    }
    u32 avail = totalSamples - sTasStartFrame;
    u32 count = (sTasMaxFrames > 0 && sTasMaxFrames < avail) ? sTasMaxFrames : avail;
    sTasKeys = (u16 *)malloc((size_t)count * sizeof(u16));
    if (sTasKeys == NULL) {
        free(buf);
        return false;
    }
    for (u32 i = 0; i < count; i++) {
        size_t off = (size_t)ctrlOffset + (size_t)(sTasStartFrame + i) * (size_t)stride;
        sTasKeys[i] = (u16)((u16)buf[off] | ((u16)buf[off + 1] << 8)) & KEYS_MASK;
    }
    sTasLen = count;
    sTasPos = 0;
    free(buf);

    if (sTasLogPath != NULL && sTasLogPath[0] != '\0') {
        sTasLogFile = fopen(sTasLogPath, "w");
    }
    printf("[TAS] loaded %u frames from %s (start=%u, level=%d, chars=%d,%d, seed=0x%x, muted=%d)\n",
           sTasLen, path, sTasStartFrame, sTasLevel, sTasLeader, sTasPartner, sTasSeed, sMuteAudio ? 1 : 0);
    return true;
}

static void TasReplay_LogCheckpoint(const char *tag, u32 frame)
{
    FILE *out = sTasLogFile != NULL ? sTasLogFile : stdout;
    const Player *p = &gPlayers[gStageData.playerIndex];
    fprintf(out, "[TAS] %-5s frame=%u level=%u x=%d y=%d rings=%u timer=%u flags=0x%04x rng=0x%08x\n",
            tag, frame, (unsigned)gStageData.currentLevel, (int)I(p->qWorldX), (int)I(p->qWorldY),
            (unsigned)gStageData.rings, (unsigned)gStageData.levelTimer, (unsigned)gStageData.stageFlags,
            (unsigned)gPseudoRandom);
    fflush(out);
}

static void TasReplay_Step(u16 *outKeys)
{
    if (sTasLevel >= 0 && !sTasStageLaunched && sHeadlessFrameCount >= 5) {
        Check_StopGame();
        PrepareTestStageWithPair((u16)sTasLevel, ASPECT_3_2, 1.0f, (u16)sTasLeader, (u16)sTasPartner);
        ModChar_SetPlayerChar(PLAYER_1, (u16)sTasLeader);
        ModChar_SetPlayerChar(PLAYER_2, (u16)sTasPartner);
        gPseudoRandom = sTasSeed;
        sTasStageLaunched = true;
        TasReplay_LogCheckpoint("start", 0);
    }
    if (sTasLevel >= 0 && !sTasStageLaunched) {
        *outKeys = 0;
        return;
    }
    if (sTasPos >= sTasLen) {
        TasReplay_LogCheckpoint("done", sTasPos);
        if (sTasLogFile != NULL) {
            fclose(sTasLogFile);
            sTasLogFile = NULL;
        }
        free(sTasKeys);
        sTasKeys = NULL;
        ModLoader_Shutdown();
        RomLoader_Shutdown();
        exit(0);
    }
    *outKeys = sTasKeys[sTasPos++];
    if ((sTasPos % 600u) == 0u) {
        TasReplay_LogCheckpoint("tick", sTasPos);
    }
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
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestMods && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessModsSelfTest();
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestSave && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessSaveTest();
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestAssets && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessAssetsTest();
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestVerbs && sHeadlessFrameCount == 0) {
            bool32 ok = RunHeadlessVerbsCheck();
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sHeadlessTestLua) {
            int result = RunHeadlessLuaGateStep(sHeadlessFrameCount);
            if (result >= 0) {
                Settings_Save();
                StoreSaveFile();
                ModLoader_Shutdown();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
            }
        }
        if (sHeadlessTestPictures) {
            int result = RunHeadlessPicturesStep(sHeadlessFrameCount);
            if (result >= 0) {
                Settings_Save();
                StoreSaveFile();
                ModLoader_Shutdown();
                RomLoader_Shutdown();
                exit(result ? 0 : 1);
            }
        }
        if (sHeadlessTestSprites) {
            int result = RunHeadlessSpriteStep(sHeadlessFrameCount);
            if (result >= 0) {
                Settings_Save();
                StoreSaveFile();
                ModLoader_Shutdown();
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
                    printf("[FIXES_TEST] Boss1 spawned at frame=%d (playerX=%ld)\n", sHeadlessFrameCount, (long)I(gPlayers[0].qWorldX));
                }
                if (sBossSpawnFrame > 0 && sHeadlessFrameCount == sBossSpawnFrame + 30) {
                    VideoConfig_SetCameraZoom(2.00f);
                    gCameraZoomCurrent = gCameraZoomTarget;
                    VideoConfig_RecalculateViewport();
                    printf("[FIXES_TEST] Switched Boss1 to 2.00x FOV (%ux%u)\n", gDisplayWidth, gDisplayHeight);
                }
            } else if (sHeadlessFrameCount == 650) {
                if (gStageData.currentLevel != LEVEL_INDEX(ZONE_1, ACT_BOSS) || gStageData.taskBoss == NULL) {
                    fprintf(stderr, "[FIXES_TEST] FAIL: Boss1 state level=%u taskBoss=%p playerX=%ld\n", (unsigned)gStageData.currentLevel,
                            (void *)gStageData.taskBoss, (long)I(gPlayers[0].qWorldX));
                    exit(1);
                }
                printf("[FIXES_TEST] ZONE_1 ACT_BOSS spawned & survived (taskBoss=%p, size=%ux%u)\n", (void *)gStageData.taskBoss,
                       gDisplayWidth, gDisplayHeight);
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
        if (sHeadlessTestChars || sHeadlessTestChars3c || sHeadlessTestCharLooks || sHeadlessTestCharBoxes || sHeadlessTestLimits || sHeadlessTestCharMoves || sHeadlessTestTeamups || sHeadlessTestRings || sHeadlessTestApi || sHeadlessTestAudioSfx || sHeadlessTestAudioStream
            || sHeadlessTestR8) {
            u16 charKeys = 0;
            int result = sHeadlessTestR8 ? RunHeadlessAudioR8Step(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioStream ? RunHeadlessAudioStreamStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSfx ? RunHeadlessAudioSfxStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestApi ? RunHeadlessApiStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars ? RunHeadlessCharStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharLooks ? RunHeadlessCharLooksStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharBoxes ? RunHeadlessCharBoxesStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestLimits ? RunHeadlessLimitsStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharMoves ? RunHeadlessCharMovesStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestTeamups ? RunHeadlessTeamupsStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestRings ? RunHeadlessRingsStep(sHeadlessFrameCount, &charKeys)
                                              : RunHeadlessChar3CStep(sHeadlessFrameCount, &charKeys);
            REG_KEYINPUT = KEYS_MASK ^ charKeys ^ Platform_GetKeyInput();
            if (result >= 0) {
                Settings_Save();
                StoreSaveFile();
                ModLoader_Shutdown();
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
        static bool8 sTourDone = FALSE;
        if (sTourDir != NULL) {
            u16 tourKeys = 0;
            if (RunHeadlessTourStep(&tourKeys) > 0) {
                sTourDone = TRUE;
            }
            REG_KEYINPUT = KEYS_MASK ^ tourKeys;
        }
        static int sPalFilesResult = -1;
        if (sHeadlessTestPalFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessPalFilesStep();
            REG_KEYINPUT = KEYS_MASK;
        }
        if (sHeadlessTestSpriteFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessSpriteFilesStep(); /* ends the run as PALFILES does */
            REG_KEYINPUT = KEYS_MASK;
        }
        if (sHeadlessTestTilemapFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessTilemapFilesStep(); /* ends the run as PALFILES does */
            REG_KEYINPUT = KEYS_MASK;
        }
        if (sHeadlessTestStageFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessStageFilesStep(); /* ends the run as PALFILES does */
            REG_KEYINPUT = KEYS_MASK;
        }
        if (sHeadlessTestMiscFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessMiscFilesStep(); /* ends the run as PALFILES does */
            REG_KEYINPUT = KEYS_MASK;
        }
        if (sHeadlessTestTableFiles && sPalFilesResult < 0) {
            sPalFilesResult = RunHeadlessTableFilesStep(); /* ends the run as PALFILES does */
            REG_KEYINPUT = KEYS_MASK;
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
        if (sTasKeys != NULL) {
            u16 tasKeys = 0;
            TasReplay_Step(&tasKeys);
            REG_KEYINPUT = KEYS_MASK ^ tasKeys;
        }
        if ((sHeadlessTestAudioApi || sHeadlessTestSoundFiles || sHeadlessTestAudio || sHeadlessTestAudioOut || sHeadlessTestAudioThread)
            && sHeadlessFrameCount == 30) {
            /* stop the game's own screens so nothing else starts a sound, then run the check */
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
            m4aMPlayAllStop();
            bool32 ok = sHeadlessTestSoundFiles  ? RunHeadlessSoundFiles()
                      : sHeadlessTestAudio       ? RunHeadlessAudioFeatures()
                      : sHeadlessTestAudioOut    ? RunHeadlessAudioOut()
                      : sHeadlessTestAudioThread ? RunHeadlessAudioThread()
                                                 : RunHeadlessAudioApi();
            Settings_Save();
            if (sAudioDevice != 0) {
                SDL_CloseAudioDevice(sAudioDevice);
                sAudioDevice = 0;
            }
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(ok ? 0 : 1);
        }
        if (sAudioDumpDir != NULL && AudioDump_Step(sHeadlessFrameCount)) {
            printf("[AUDIO_DUMP] songs %d-%d written to %s\n", sAudioDumpFirst, sAudioDumpLast, sAudioDumpDir);
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(0);
        }
        VideoConfig_TickCameraZoom();
        Input_TickFrame();
        ModLoader_FireOnFrameUpdate();
        if (ModSpecialStage_IsActive() || ModBonusGame_IsActive()) {
            ModSpecialStage_Tick();
        }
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
            if (sTourDir != NULL && sTourDumpName[0] != '\0') {
                TourWriteFrame(hasHudOverlay);
            }
            if (sPalFilesCaptureColor >= 0) {
                PalFilesCapture(hasHudOverlay);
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
        if (sPalFilesResult >= 0) {
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(sPalFilesResult > 0 ? 0 : 1);
        }
        if (sTourDone) {
            FinishHeadlessTour();
            Settings_Save();
            StoreSaveFile();
            ModLoader_Shutdown();
            RomLoader_Shutdown();
            exit(0);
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
            if (sTasReplayPath == NULL) {
                Settings_Save();
                StoreSaveFile();
            }
            ModLoader_Shutdown();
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
                if (sHeadlessTestChars || sHeadlessTestChars3c || sHeadlessTestCharLooks || sHeadlessTestCharBoxes || sHeadlessTestLimits || sHeadlessTestCharMoves || sHeadlessTestTeamups || sHeadlessTestRings || sHeadlessTestApi || sHeadlessTestAudioSfx || sHeadlessTestAudioStream
            || sHeadlessTestR8) {
            u16 charKeys = 0;
            int result = sHeadlessTestR8 ? RunHeadlessAudioR8Step(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioStream ? RunHeadlessAudioStreamStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestAudioSfx ? RunHeadlessAudioSfxStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestApi ? RunHeadlessApiStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestChars ? RunHeadlessCharStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharLooks ? RunHeadlessCharLooksStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharBoxes ? RunHeadlessCharBoxesStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestLimits ? RunHeadlessLimitsStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestCharMoves ? RunHeadlessCharMovesStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestTeamups ? RunHeadlessTeamupsStep(sHeadlessFrameCount, &charKeys)
                         : sHeadlessTestRings ? RunHeadlessRingsStep(sHeadlessFrameCount, &charKeys)
                                              : RunHeadlessChar3CStep(sHeadlessFrameCount, &charKeys);
            REG_KEYINPUT = KEYS_MASK ^ charKeys ^ Platform_GetKeyInput();
            if (result >= 0) {
                Settings_Save();
                StoreSaveFile();
                ModLoader_Shutdown();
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
        if (sTasKeys != NULL) {
            u16 tasKeys = 0;
            TasReplay_Step(&tasKeys);
            REG_KEYINPUT = KEYS_MASK ^ tasKeys;
        } else if (sHeadlessScript > 0) {
                    REG_KEYINPUT = KEYS_MASK ^ GetScriptedKeysForFrame(sHeadlessScript, sHeadlessFrameCount);
                    RunScriptedFrameHooks(sHeadlessScript, sHeadlessFrameCount);
                } else {
                    REG_KEYINPUT = KEYS_MASK ^ Platform_GetKeyInput();
                }
                VideoConfig_TickCameraZoom();
                ModLoader_FireOnFrameUpdate();
                if (ModSpecialStage_IsActive() || ModBonusGame_IsActive()) {
                    ModSpecialStage_Tick();
                }
                if (frameAvailable) {
                    Platform_SyncVideoSurface();
                    VDraw(sdlTexture);
                    frameAvailable = FALSE;
                    didStep = true;

                    HANDLE_VBLANK_INTRS();
                    Platform_LogAudioTelemetryIfNeeded();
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
            if (sBgNativeMode) {
                SDL_RenderCopy(sdlRenderer, sdlBgTexture, NULL, &worldDstRect);
            } else {
                SDL_Rect bgSrcRect;
                VideoConfig_GetBgSrcRect(worldDstRect.w, worldDstRect.h, &bgSrcRect.x, &bgSrcRect.y, &bgSrcRect.w, &bgSrcRect.h);
                SDL_RenderCopy(sdlRenderer, sdlBgTexture, &bgSrcRect, &worldDstRect);
            }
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
                    int retRow = OverlayMenu_GetReturnToTitleRow();
                    for (int d = 0; d < retRow; d++) {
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
                    int retRow = OverlayMenu_GetReturnToTitleRow();
                    for (int d = 0; d < retRow; d++) {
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

    if (sTasReplayPath == NULL) {
        Settings_Save();
    }
    if (sAudioDevice != 0) {
        SDL_CloseAudioDevice(sAudioDevice);
        sAudioDevice = 0;
    }
    if (sTasReplayPath == NULL) {
        StoreSaveFile();
    }
    ModLoader_Shutdown();
    RomLoader_Shutdown();
    Input_Shutdown();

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

static void StoreSaveFile(void)
{
    if (sTasReplayPath != NULL) {
        return;
    }
    ModSave_FlushIfDirty();
}

void Platform_StoreSaveFile(void) { StoreSaveFile(); }

u32 fullScreenFlags = 0;
static SDL_DisplayMode sdlDispMode = { 0 };

void Platform_LockAudio(void)
{
    if (sAudioDevice != 0) {
        SDL_LockAudioDevice(sAudioDevice);
    }
}

void Platform_UnlockAudio(void)
{
    if (sAudioDevice != 0) {
        SDL_UnlockAudioDevice(sAudioDevice);
    }
}

bool32 Platform_AudioThreadActive(void)
{
    return (sAudioDevice != 0) ? TRUE : FALSE;
}

float Platform_AudioSpeedScale(void)
{
    return speedUp ? SPEEDUP_SCALE : 1.0f;
}

static u32 Platform_RequestCoreAudioBufferFrames(u32 requestedFrames)
{
    AudioDeviceID devId = kAudioObjectUnknown;
    UInt32 size = sizeof(devId);
    AudioObjectPropertyAddress addr = {
        kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain,
    };
    OSStatus err = AudioObjectGetPropertyData(kAudioObjectSystemObject, &addr, 0, NULL, &size, &devId);
    if (err != noErr || devId == kAudioObjectUnknown) {
        return 0;
    }

    AudioObjectPropertyAddress bufAddr = {
        kAudioDevicePropertyBufferFrameSize,
        kAudioDevicePropertyScopeOutput,
        kAudioObjectPropertyElementMain,
    };
    UInt32 req = requestedFrames;
    (void)AudioObjectSetPropertyData(devId, &bufAddr, 0, NULL, sizeof(req), &req);

    UInt32 achieved = 0;
    size = sizeof(achieved);
    err = AudioObjectGetPropertyData(devId, &bufAddr, 0, NULL, &size, &achieved);
    if (err != noErr) {
        return 0;
    }
    return (u32)achieved;
}

static void Platform_AudioCallback(void *userdata, Uint8 *stream, int len)
{
    (void)userdata;
    if (len <= 0) {
        return;
    }
    u32 outFrames = (u32)len / (2u * (u32)sizeof(float));
    AudioOut_PullFloat(AudioOut_GetGlobal(), ModAudio_GetFrameQueue(), (float *)stream, outFrames);
}

static void Platform_LogAudioTelemetryIfNeeded(void)
{
    if (sKeyScriptCount <= 0 || sAudioDevice == 0) {
        return;
    }
    static u32 sLogMin = 0xFFFFFFFFu, sLogMax = 0, sLogNext = 0;
    AudioOutStats st;
    AudioOut_GetStats(AudioOut_GetGlobal(), &st);
    u32 nowMs = SDL_GetTicks();
    if (st.queuedFrames < sLogMin) {
        sLogMin = st.queuedFrames;
    }
    if (st.queuedFrames > sLogMax) {
        sLogMax = st.queuedFrames;
    }
    if (nowMs >= sLogNext) {
        printf("[AUDIO_OUT] t=%u ms queue %u..%u frames, run_ons %u, ran_dry %u, dropped %u, adjusted %u, speed %s\n",
               nowMs - sKeyScriptStart, sLogMin, sLogMax, st.runOns, st.underruns, st.blocksDropped, st.blocksAdjusted,
               speedUp ? "fast" : "1");
        sLogMin = 0xFFFFFFFFu;
        sLogMax = 0;
        sLogNext = nowMs + 1000;
    }
}

void Platform_QueueAudio(const void *data, uint32_t bytesCount)
{
    (void)data;
    (void)bytesCount;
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
            case SDL_TEXTINPUT:
                if (ModConsole_IsOpen()) {
                    ModConsole_TypeText(event.text.text);
                }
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
                } else if (ModConsole_IsOpen() && keyCode != SDLK_F3) {
                    /* the mod console's command line takes the keyboard while it is open (text: SDL_TEXTINPUT) */
                    if (keyCode == SDLK_RETURN || keyCode == SDLK_KP_ENTER) {
                        ModConsole_Submit();
                    } else if (keyCode == SDLK_BACKSPACE) {
                        ModConsole_Backspace();
                    } else if (keyCode == SDLK_ESCAPE) {
                        ModConsole_Toggle();
                        SDL_StopTextInput();
                    }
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
                                if (ModConsole_IsOpen()) {
                                    SDL_StartTextInput();
                                } else {
                                    SDL_StopTextInput();
                                }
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

static void RenderPictureBGScanline(int bgNum, uint16_t control, uint16_t hoffs, uint16_t voffs, int lineNum, uint16_t *line,
                                    unsigned int viewWidth, const uint16_t *pal, const BgPicture *pic, u8 frameIdx)
{
    const u8 *frame = (frameIdx < pic->frameCount) ? pic->frames[frameIdx] : pic->frames[0];
    if (frame == NULL || pic->width == 0 || pic->height == 0) {
        return;
    }

    unsigned int mapWidth = bgMapSizes[control >> 14][0];
    unsigned int mapHeight = bgMapSizes[control >> 14][1];
    unsigned int mapPixelWidth = mapWidth * TILE_WIDTH;
    unsigned int mapPixelHeight = mapHeight * TILE_WIDTH;
    bool isUiOverlay = (gInGameplayStage && (gUiOverlayBgMask & (1 << bgNum)) != 0);
    int uiOffX = 0;
    int uiOffY = 0;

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

    const BgPictureRuntimeOpts *rt = (bgNum >= 0 && bgNum < 4) ? &gBgLayerRuntimeOpts[bgNum] : NULL;
    bool wrapX = (rt != NULL && rt->hasWrapX) ? (rt->wrapX != 0) : (pic->noWrapX == 0);
    bool wrapY = (rt != NULL && rt->hasWrapY) ? (rt->wrapY != 0) : (pic->noWrapY == 0);
    u16 cfgWrapW = (rt != NULL && rt->hasWrapWidth) ? rt->wrapWidth : pic->wrapWidth;
    u16 cfgWrapH = (rt != NULL && rt->hasWrapHeight) ? rt->wrapHeight : pic->wrapHeight;
    bool hasCustomScrollX = (rt != NULL && rt->hasScrollX);
    bool hasCustomScrollY = (rt != NULL && rt->hasScrollY);
    f32 scrollScaleX = (rt != NULL && rt->hasScrollScaleX) ? rt->scrollScaleX : (pic->hasScrollScale ? pic->scrollScaleX : 1.0f);
    f32 scrollScaleY = (rt != NULL && rt->hasScrollScaleY) ? rt->scrollScaleY : (pic->hasScrollScale ? pic->scrollScaleY : 1.0f);

    /* Exact vanilla GBA fast path when using vanilla defaults (keeps TOUR 217/217 bit-exact). */
    if (wrapX && wrapY && cfgWrapW == 0 && cfgWrapH == 0 && pic->width <= mapPixelWidth && pic->height <= mapPixelHeight
        && !hasCustomScrollX && !hasCustomScrollY && scrollScaleX == 1.0f && scrollScaleY == 1.0f) {
        hoffs &= 0x1FF;
        voffs &= 0x1FF;

        unsigned int yy = ((unsigned int)lineNum + voffs) & (mapPixelHeight - 1);
        if (yy >= pic->height) {
            return;
        }
        const u8 *row = frame + (size_t)yy * pic->width;

        for (unsigned int x = 0; x < viewWidth; x++) {
            unsigned int xx;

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
                if (control & BGCNT_MOSAIC) {
                    xx = applyBGHorizontalMosaicEffect(x) + hoffs;
                } else {
                    xx = x + hoffs;
                }
            }

            xx &= (mapPixelWidth - 1);
            if (xx < pic->width) {
                u8 idx = row[xx];
                if (idx != 0) {
                    line[x] = pal[idx] | 0x8000;
                }
            }
        }
        return;
    }

    unsigned int wrapW = (cfgWrapW > 0) ? (unsigned int)cfgWrapW : ((pic->width <= mapPixelWidth) ? mapPixelWidth : (unsigned int)pic->width);
    unsigned int wrapH = (cfgWrapH > 0) ? (unsigned int)cfgWrapH : ((pic->height <= mapPixelHeight) ? mapPixelHeight : (unsigned int)pic->height);

    s64 sx;
    if (hasCustomScrollX) {
        sx = (s64)rt->scrollX;
    } else {
        u32 rawH = (wrapW > 512u) ? (u32)hoffs : (u32)(hoffs & 0x1FFu);
        if (scrollScaleX == 1.0f) {
            sx = (s64)rawH;
        } else {
            double scaled = (double)rawH * (double)scrollScaleX;
            sx = (s64)(scaled >= 0.0 ? (scaled + 0.5) : (scaled - 0.5));
        }
    }

    s64 sy;
    if (hasCustomScrollY) {
        sy = (s64)rt->scrollY;
    } else {
        u32 rawV = (wrapH > 512u) ? (u32)voffs : (u32)(voffs & 0x1FFu);
        if (scrollScaleY == 1.0f) {
            sy = (s64)rawV;
        } else {
            double scaled = (double)rawV * (double)scrollScaleY;
            sy = (s64)(scaled >= 0.0 ? (scaled + 0.5) : (scaled - 0.5));
        }
    }

    s64 srcY = (s64)lineNum + sy;
    unsigned int yy;
    if (!wrapY) {
        if (srcY < 0 || srcY >= (s64)pic->height) {
            return;
        }
        yy = (unsigned int)srcY;
    } else {
        s64 modY = srcY % (s64)wrapH;
        if (modY < 0) {
            modY += (s64)wrapH;
        }
        yy = (unsigned int)modY;
        if (yy >= pic->height) {
            return;
        }
    }

    const u8 *row = frame + (size_t)yy * pic->width;

    for (unsigned int x = 0; x < viewWidth; x++) {
        unsigned int baseX;
        if (isUiOverlay) {
            int localX = (int)x - uiOffX;
            if (localX < 0 || localX >= BG_NATIVE_WIDTH) {
                continue;
            }
            baseX = (control & BGCNT_MOSAIC) ? applyBGHorizontalMosaicEffect((unsigned int)localX) : (unsigned int)localX;
        } else {
            baseX = (control & BGCNT_MOSAIC) ? applyBGHorizontalMosaicEffect(x) : x;
        }

        s64 srcX = (s64)baseX + sx;
        unsigned int xx;
        if (!wrapX) {
            if (srcX < 0 || srcX >= (s64)pic->width) {
                continue;
            }
            xx = (unsigned int)srcX;
        } else {
            s64 modX = srcX % (s64)wrapW;
            if (modX < 0) {
                modX += (s64)wrapW;
            }
            xx = (unsigned int)modX;
            if (xx >= pic->width) {
                continue;
            }
        }

        u8 idx = row[xx];
        if (idx != 0) {
            line[x] = pal[idx] | 0x8000;
        }
    }
}

// NOTE: This is the corrected function.
static void RenderBGScanline(int bgNum, uint16_t control, uint16_t hoffs, uint16_t voffs, int lineNum, uint16_t *line,
                             unsigned int viewWidth, const uint16_t *pal)
{
    if (bgNum >= 0 && bgNum < 4 && gBgPictureLayers[bgNum].pic != NULL) {
        RenderPictureBGScanline(bgNum, control, hoffs, voffs, lineNum, line, viewWidth, pal, gBgPictureLayers[bgNum].pic,
                                gBgPictureLayers[bgNum].frameIdx);
        return;
    }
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

static void ReadBldAlphaClamped(uint16_t bldAlpha, unsigned int *outEva, unsigned int *outEvb)
{
    unsigned int eva = bldAlpha & 0x1Fu;
    unsigned int evb = (bldAlpha >> 8) & 0x1Fu;
    if (eva > 16)
        eva = 16;
    if (evb > 16)
        evb = 16;
    *outEva = eva;
    *outEvb = evb;
}

static uint16_t alphaBlendColorWithAlpha(uint16_t targetA, uint16_t targetB, uint16_t bldAlpha)
{
    unsigned int eva, evb;
    ReadBldAlphaClamped(bldAlpha, &eva, &evb);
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
    if (evy > 16)
        evy = 16;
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
    if (evy > 16)
        evy = 16;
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

/*
 * The colours one OAM entry draws with on this line: its picture's colour list (or the picture's
 * own colours), its look, the underwater colours below the water line and the colour-setting
 * filter. Kept per entry and recomputed when anything that decides them changes.
 */
typedef struct {
    u32 stamp;
    u32 picture;
    u16 list, look, stateLook, underwaterColors, underwaterLook;
    u8 water, masked;
    bool hasTrue;
    u16 c555[256];
    u32 rgba[256];
    u8 isTrue[256];
} SpriteColors;

static SpriteColors sSpriteColors[OAM_ENTRY_COUNT];
static u32 sSpriteColorStamp = 1;

static inline u16 MaskRgbMap(u16 c)
{
    return gRgbMap[0][(R_MASK & c) >> R_SHIFT] | gRgbMap[1][(G_MASK & c) >> G_SHIFT] | gRgbMap[2][(B_MASK & c) >> B_SHIFT];
}

/* The underwater choice for one colour list: the sprite's own list to swap to and look to put on top
 * (either or both), else its list's underwater list, else the zone's water look. */
static void SpriteWaterChoice(u16 underwaterColors, u16 underwaterLook, u16 list, u16 *outList, u16 *outLook)
{
    *outList = list;
    *outLook = LOOK_NONE;
    if (underwaterColors != COLORS_NONE || underwaterLook != LOOK_NONE) {
        if (underwaterColors != COLORS_NONE) {
            *outList = underwaterColors;
        }
        *outLook = underwaterLook;
    } else {
        u16 uw = Colors_Underwater(list, gSpriteWaterZone);
        const ColorList *l = Colors_Get(list);
        if (uw != COLORS_NONE) {
            *outList = uw;
        } else if (l == NULL || l->modId[0] != '\0' || !l->game) {
            /* a picture in its own colours or a mod's list: the zone's water look */
            *outLook = gSpriteWaterLook;
        }
        /* a game list without underwater colours: the game did not change that row under water */
    }
}

/* One colour through the looks and the filter: its 15-bit form and, where 15 bits lose something, rgba. */
static inline bool SpriteColorThrough(u32 rgba, u16 c555, bool exact555, const u16 looks[3], bool masked, u16 *out555, u32 *outRgba)
{
    for (int k = 0; k < 3; k++) {
        if (looks[k] == LOOK_NONE) {
            continue;
        }
        u16 o;
        if (exact555 && Look_Apply555(looks[k], c555, &o)) {
            c555 = o;
            rgba = Rgba_From555(o) & 0x00FFFFFFu;
            rgba |= 0xFF000000u;
        } else {
            u32 a = rgba & 0xFF000000u;
            rgba = Look_Apply(looks[k], rgba);
            (void)a;
            c555 = Rgba_To555(rgba);
            exact555 = (Rgba_From555(c555) & 0x00FFFFFFu) == (rgba & 0x00FFFFFFu);
        }
    }
    if (masked) {
        c555 = MaskRgbMap(c555);
        rgba = (Rgba_From555(c555) & 0x00FFFFFFu) | (rgba & 0xFF000000u);
        exact555 = true;
    }
    *out555 = c555;
    *outRgba = rgba;
    return !exact555 || ((rgba >> 24) != 255);
}

/*
 * The list a picture is drawn in, and the look a state adds (LUA_MOD_PLAN.md Section 3.2, the
 * renderer contract). The game's pictures follow the sprite's list as the game had them. A mod's
 * picture: a full-colour one keeps its colours and takes a state's look; an indexed one in a list
 * follows the sprite's list where the list is its own or a state of its own, and otherwise keeps
 * its list and takes the state's look; one with its own colours keeps them, unless the sprite
 * chose the list itself or the list is a recolour (Colors_SetRecolor), and takes a state's look.
 */
static u16 SpriteListFor(const OamPicture *op, const Picture *p, u16 *outStateLook)
{
    u16 want = Colors_Resolve(op->colors);
    *outStateLook = LOOK_NONE;
    if (want == COLORS_NONE) {
        return Colors_Resolve(p->list);
    }
    if (p->modId[0] == '\0' && !p->fullColor) {
        if (p->colorCount > 16 && !p->canvas) {
            return Colors_Resolve(Colors_RowsAll(op->colors)); /* an 8-bit pose: every row of the screen */
        }
        return p->gameRow ? Colors_Resolve(Colors_RowPast(want, p->gameRow)) : want;
    }
    if (p->fullColor) {
        *outStateLook = Colors_StateLook(want);
        return COLORS_NONE;
    }
    if (p->list == want) {
        return want;
    }
    if (Colors_StateBase(want) != COLORS_NONE) {
        if (p->list != COLORS_NONE && Colors_StateBase(want) == p->list) {
            return want;
        }
        *outStateLook = Colors_StateLook(want);
        return p->list;
    }
    if (p->list != COLORS_NONE || (op->flags & OAM_PICTURE_CHOSEN_COLORS) || Colors_IsRecolor(want)) {
        const ColorList *l = Colors_Get(want);
        return (l != NULL && l->count >= p->colorCount) ? want : p->list;
    }
    return COLORS_NONE;
}

static const SpriteColors *SpriteColorsFor(int i, const Picture *p, bool allowWater)
{
    const OamPicture *op = &gOamHwExtPic[i];
    SpriteColors *sc = &sSpriteColors[i];
    u16 stateLook;
    u16 list = SpriteListFor(op, p, &stateLook);
    u16 waterLook = LOOK_NONE;
    u8 water = (allowWater && gSpriteUnderwaterNow) ? 1 : 0;
    u8 masked = (gFlags & FLAGS_20000) ? 1 : 0;
    if (water) {
        SpriteWaterChoice(op->underwaterColors, op->underwaterLook, list, &list, &waterLook);
        list = Colors_Resolve(list);
    }
    u16 looks[3] = { op->look, stateLook, waterLook };
    if (sc->stamp == sSpriteColorStamp && sc->picture == op->picture && sc->list == list && sc->look == op->look
        && sc->stateLook == stateLook && sc->underwaterColors == op->underwaterColors
        && sc->underwaterLook == op->underwaterLook && sc->water == water && sc->masked == masked) {
        return sc;
    }
    sc->stateLook = stateLook;
    sc->stamp = sSpriteColorStamp;
    sc->picture = op->picture;
    sc->list = list;
    sc->look = op->look;
    sc->underwaterColors = op->underwaterColors;
    sc->underwaterLook = op->underwaterLook;
    sc->water = water;
    sc->masked = masked;
    sc->hasTrue = false;
    if (p->fullColor) {
        return sc; /* full-colour pictures go pixel by pixel */
    }
    const ColorList *l = Colors_Get(list);
    for (int c = 0; c < 256; c++) {
        u16 c555;
        u32 rgba;
        bool exact;
        if (l != NULL) {
            if (c >= l->count) {
                c555 = 0;
                rgba = 0xFF000000u;
                exact = true;
            } else {
                c555 = l->c555[c];
                rgba = l->rgba[c];
                exact = !l->trueColor || (Rgba_From555(c555) & 0x00FFFFFFu) == (rgba & 0x00FFFFFFu);
            }
            if (p->palette != NULL && c < p->colorCount && (p->palette[c] >> 24) < 255) {
                /* the picture's own see-through colours stay see-through */
                u32 a = ((rgba >> 24) * (p->palette[c] >> 24) + 127) / 255;
                rgba = (rgba & 0x00FFFFFFu) | (a << 24);
            }
        } else if (p->palette555 != NULL && c < p->colorCount) {
            c555 = p->palette555[c];
            rgba = p->palette ? p->palette[c] : Rgba_From555(c555);
            exact = (Rgba_From555(c555) & 0x00FFFFFFu) == (rgba & 0x00FFFFFFu);
        } else {
            c555 = 0;
            rgba = 0xFF000000u;
            exact = true;
        }
        sc->isTrue[c] = SpriteColorThrough(rgba, c555, exact, looks, masked, &sc->c555[c], &sc->rgba[c]);
        sc->hasTrue |= (sc->isTrue[c] != 0) && c != 0;
    }
    return sc;
}

static inline uint32_t RgbaOverAbgr(uint32_t src, uint32_t dst)
{
    uint32_t a = src >> 24;
    if (a >= 255 || (dst >> 24) == 0) {
        return src;
    }
    uint32_t ia = 255 - a;
    uint32_t r = ((src & 0xFF) * a + (dst & 0xFF) * ia + 127) / 255;
    uint32_t g = (((src >> 8) & 0xFF) * a + ((dst >> 8) & 0xFF) * ia + 127) / 255;
    uint32_t b = (((src >> 16) & 0xFF) * a + ((dst >> 16) & 0xFF) * ia + 127) / 255;
    uint32_t outA = a + (((dst >> 24) * ia + 127) / 255);
    return (outA << 24) | (b << 16) | (g << 8) | r;
}

// Draws each OAM entry's picture (LUA_MOD_PLAN.md Section 3.2, the renderer contract). Parts of
// this code heavily borrowed from NanoboyAdvance.
static void DrawOamSprites(struct scanlineData *scanline, uint16_t vcount, bool windowsEnabled, int pass, u16 viewWidth,
                           u16 viewHeight, u8 activeParallaxMask, bool separateBg)
{
    int i;
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    bool winShouldBlendPixel = true;
    bool separateHud = VideoConfig_IsHudOverlayActive();

    int16_t matrix[2][2] = {};
    (void)viewHeight;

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
        if (!(gOamHwExtFlags[i] & OAM_EXT_FLAG_PICTURE)) {
            continue;
        }
        const Picture *pic = Picture_Get(gOamHwExtPic[i].picture);
        if (pic == NULL || pic->width == 0 || pic->height == 0) {
            continue;
        }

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

        int width = pic->width;
        int height = pic->height;
        int rect_width = width;
        int rect_height = height;

        uint16_t *pixels = scanline->spriteLayers[oam->split.priority];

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
            }
        } else {
            matrix[0][0] = 0x100;
            matrix[0][1] = 0;
            matrix[1][0] = 0;
            matrix[1][1] = 0x100;
        }

        int half_width = rect_width / 2;
        int half_height = rect_height / 2;
        x += half_width;
        y += half_height;

        // Does this sprite actually draw on this scanline?
        if (!((int)vcount >= (y - half_height) && (int)vcount < (y - half_height + rect_height))) {
            continue;
        }
        int local_y = (oam->split.mosaic == 1) ? applySpriteVerticalMosaicEffect(vcount) - y : vcount - y;
        bool flipX = !isAffine && ((oam->split.matrixNum >> 3) & 1);
        bool flipY = !isAffine && ((oam->split.matrixNum >> 4) & 1);
        bool allowWater = (pass != OAM_PASS_HUD && !isHudEntry);
        const SpriteColors *sc = SpriteColorsFor(i, pic, allowWater);
        u16 fullLooks[3] = { gOamHwExtPic[i].look, sc->stateLook, LOOK_NONE };
        if (pic->fullColor && allowWater && gSpriteUnderwaterNow) {
            u16 unusedList;
            SpriteWaterChoice(gOamHwExtPic[i].underwaterColors, gOamHwExtPic[i].underwaterLook, COLORS_NONE, &unusedList, &fullLooks[2]);
        }

        for (int local_x = -half_width; local_x < rect_width - half_width; local_x++) {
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

            if (tex_x >= width || tex_y >= height || tex_x < 0 || tex_y < 0)
                continue;

            if (flipX)
                tex_x = width - tex_x - 1;
            if (flipY)
                tex_y = height - tex_y - 1;

            uint16_t color;
            uint32_t trueRgba = 0;
            if (pic->fullColor) {
                uint32_t src = pic->rgba[tex_y * width + tex_x];
                if ((src >> 24) == 0)
                    continue;
                u16 c555 = Rgba_To555(src);
                bool exact = (Rgba_From555(c555) & 0x00FFFFFFu) == (src & 0x00FFFFFFu);
                uint32_t outRgba;
                if (SpriteColorThrough(src, c555, exact, fullLooks, (gFlags & FLAGS_20000) != 0, &color, &outRgba)) {
                    if ((outRgba >> 24) == 0)
                        continue;
                    trueRgba = outRgba;
                }
            } else {
                uint8_t index = pic->pixels[tex_y * width + tex_x];
                if (index == 0)
                    continue;
                if (sc->isTrue[index]) {
                    if ((sc->rgba[index] >> 24) == 0)
                        continue;
                    trueRgba = sc->rgba[index];
                }
                color = sc->c555[index];
            }

            // if sprite mode is 2 then write to the window mask instead
            if (pass == OAM_PASS_OBJWIN) {
                if (scanline->winMask[global_x] & WINMASK_WINOUT)
                    scanline->winMask[global_x] = (REG_WINOUT >> 8) & 0x3F;
                continue;
            }
            if (pass == OAM_PASS_HUD && trueRgba != 0 && (trueRgba >> 24) < 128) {
                /* the HUD layer is 15-bit: half-clear pixels stay clear */
                continue;
            }

            // check if its enabled in the window (if window is enabled)
            winShouldBlendPixel = (windowsEnabled == false || scanline->winMask[global_x] & WINMASK_CLR);

            // has to be separated from the blend mode switch statement
            // because of OBJ semi transparancy feature
            uint8_t sprAlpha = 0;
            bool objAlphaBlended = false;
            if (pass != OAM_PASS_HUD && winShouldBlendPixel
                && ((blendMode == 1 && (REG_BLDCNT & BLDCNT_TGT1_OBJ)) || isSemiTransparent)) {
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
                        unsigned int eva, evb;
                        ReadBldAlphaClamped(REG_BLDALPHA, &eva, &evb);
                        if (evb == 0) {
                            color = alphaBlendColor(targetA, 0);
                        } else if (eva + evb <= 16) {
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
                        trueRgba = 0;
                        break;
                    case 3:
                        color = alphaBrightnessDecrease(color);
                        trueRgba = 0;
                        break;
                }
            }
            if (objAlphaBlended && sprAlpha == 0) {
                trueRgba = 0; /* mixed with what lies below in 15 bits, as the game's blending is */
            }

            // write pixel to pixel framebuffer
            pixels[global_x] = color | (1 << 15);
            if (pass != OAM_PASS_HUD) {
                scanline->spriteRgba[oam->split.priority][global_x] = trueRgba;
                scanline->spriteRgbaAny |= (trueRgba != 0);
            }
            if (separateBg) {
                scanline->spriteAlpha[oam->split.priority][global_x] = sprAlpha;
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
        memset(scanline.spriteRgba[l], 0, DISPLAY_WIDTH * sizeof(uint32_t));
        if (separateBg) {
            memset(scanline.spriteAlpha[l], 0, DISPLAY_WIDTH * sizeof(uint8_t));
        }
    }
    scanline.spriteRgbaAny = false;
    uint32_t *trueRow = &sWorldTrue[vcount * DISPLAY_WIDTH];
    uint16_t trueRow15[MAX_DISPLAY_WIDTH];
    bool trueRowAny = false;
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
                                        unsigned int eva, evb;
                                        ReadBldAlphaClamped(REG_BLDALPHA, &eva, &evb);
                                        if (evb == 0) {
                                            color = alphaBlendColor(targetA, 0);
                                        } else if (eva + evb <= 16) {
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
                uint32_t own = scanline.spriteRgbaAny ? scanline.spriteRgba[prnum][xpos] : 0;
                if (separateBg) {
                    uint8_t sa = scanline.spriteAlpha[prnum][xpos];
                    if (own != 0) {
                        /* 8 bits a channel and soft edges, over what lies below */
                        if (sa != 0 && sa != 255) {
                            own = (own & 0x00FFFFFFu) | ((((own >> 24) * sa + 127) / 255) << 24);
                        }
                        worldRowRgba[xpos] = RgbaOverAbgr(own, worldRowRgba[xpos]);
                        additiveRow[xpos] = 0;
                    } else if (sa == 0) {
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
                    if (own != 0) {
                        trueRow[xpos] = RgbaOverAbgr(own, Bgr555ToAbgr8888(pixels[xpos], 255));
                        trueRow15[xpos] = src[xpos] & 0x7FFF;
                        trueRowAny = true;
                    } else if (trueRowAny) {
                        trueRow[xpos] = 0;
                    }
                    pixels[xpos] = src[xpos];
                }
            }
        }
    }

    if (!separateBg) {
        if (trueRowAny) {
            /* a layer drawn over the sprite later takes the pixel back */
            for (xpos = 0; xpos < DISPLAY_WIDTH; xpos++) {
                if (trueRow[xpos] != 0 && (pixels[xpos] & 0x7FFF) != trueRow15[xpos]) {
                    trueRow[xpos] = 0;
                }
            }
            sWorldTrueAny = true;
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
    unsigned int blendMode = (REG_BLDCNT >> 6) & 3;
    bool deferWindowFade = (REG_DISPCNT & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON)) != 0;

    memcpy(curHofs, initHofs, sizeof(curHofs));
    memcpy(curVofs, initVofs, sizeof(curVofs));

    sBgNativeMode = false;
    for (int b = 0; b < 4; b++) {
        bgcnts[b] = *(uint16_t *)(REG_ADDR_BG0CNT + b * 2);
        if (activeParallaxMask & (1 << b)) {
            int pr = bgcnts[b] & 3;
            prioSorted[pr][(int)prioCount[pr]] = (char)b;
            prioCount[pr]++;
            if (isbgEnabled(b)) {
                u8 sm = BG_SCALE_GBA_STRETCH;
                if (gBgLayerRuntimeOpts[b].hasScaleMode) {
                    sm = gBgLayerRuntimeOpts[b].scaleMode;
                } else if (gBgPictureLayers[b].pic != NULL) {
                    sm = gBgPictureLayers[b].pic->scaleMode;
                }
                if (sm == BG_SCALE_NATIVE) {
                    sBgNativeMode = true;
                }
            }
        }
    }

    int bgW = sBgNativeMode ? (int)DISPLAY_WIDTH : BG_NATIVE_WIDTH;
    int bgH = sBgNativeMode ? (int)DISPLAY_HEIGHT : BG_NATIVE_HEIGHT;
    if (bgW < 1)
        bgW = 1;
    if (bgW > MAX_DISPLAY_WIDTH)
        bgW = MAX_DISPLAY_WIDTH;
    if (bgH < 1)
        bgH = 1;
    if (bgH > MAX_DISPLAY_HEIGHT)
        bgH = MAX_DISPLAY_HEIGHT;
    sBgWidth = bgW;
    sBgHeight = bgH;

    int bgWaterY = (vcountWaterLine >= 0) ? (sBgNativeMode ? vcountWaterLine : VideoConfig_WorldYToBgY(vcountWaterLine)) : -1;

    for (int bgY = 0; bgY < bgH; bgY++) {
        const uint16_t *linePal = (bgWaterY >= 0 && bgY >= bgWaterY) ? plttAfterWater : plttBeforeWater;
        uint16_t *dstLine = &bgImage[bgY * bgW];
        uint16_t layers[4][MAX_DISPLAY_WIDTH];

        uint16_t bdColor = linePal[0];
        if (!deferWindowFade && (blendMode == 2 || blendMode == 3) && (REG_BLDCNT & BLDCNT_TGT1_BD)) {
            bdColor = (blendMode == 2) ? alphaBrightnessIncrease(bdColor) : alphaBrightnessDecrease(bdColor);
        }
        for (int x = 0; x < bgW; x++) {
            dstLine[x] = bdColor;
        }

        for (int b = 0; b < 4; b++) {
            if ((activeParallaxMask & (1 << b)) && isbgEnabled(b)) {
                memset(layers[b], 0, (size_t)bgW * sizeof(uint16_t));
                RenderBGScanline(b, bgcnts[b], curHofs[b], curVofs[b], bgY, layers[b], (unsigned int)bgW, linePal);
            }
        }

        for (int pr = 3; pr >= 0; pr--) {
            for (int prsub = prioCount[pr] - 1; prsub >= 0; prsub--) {
                int b = prioSorted[pr][prsub];
                if (!(isbgEnabled(b)))
                    continue;
                uint16_t *src = layers[b];
                for (int x = 0; x < bgW; x++) {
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

    ModStageFx_OnDrawBg(bgImage, bgW, bgH);

    for (size_t i = 0; i < (size_t)bgW * (size_t)bgH; i++) {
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

/* One pixel of the box view over the finished world frame (the world layer when the background is
 * drawn apart, else the frame itself). */
static void BoxViewPlot(uint16_t *pixels, int x, int y, u16 c555)
{
    if (x < 0 || y < 0 || x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT) {
        return;
    }
    if (sHasSeparateBg) {
        sWorldRgba[y * DISPLAY_WIDTH + x] = Bgr555ToAbgr8888(c555, 255);
    } else {
        pixels[y * DISPLAY_WIDTH + x] = c555;
        sWorldTrue[y * DISPLAY_WIDTH + x] = 0; /* not a full-colour sprite's pixel any more */
    }
}

/* The box view (box_view.h; CHARACTER_LUA_PLAN.md Step 3C2 item 9): every box over the world. */
static void DrawBoxView(uint16_t *pixels)
{
    static BoxViewItem items[1024];
    int n;
    if (!gBoxViewOn) {
        return;
    }
    n = BoxView_Collect(items, (int)ARRAY_COUNT(items));
    for (int k = 0; k < n; k++) {
        const BoxViewItem *it = &items[k];
        if (it->kind == BOX_VIEW_POINT) {
            BoxViewPlot(pixels, it->l, it->t, it->color);
            BoxViewPlot(pixels, it->l - 1, it->t, it->color);
            BoxViewPlot(pixels, it->l + 1, it->t, it->color);
            BoxViewPlot(pixels, it->l, it->t - 1, it->color);
            BoxViewPlot(pixels, it->l, it->t + 1, it->color);
            continue;
        }
        for (int x = MAX(it->l, -1); x <= MIN(it->r, DISPLAY_WIDTH); x++) {
            BoxViewPlot(pixels, x, it->t, it->color);
            BoxViewPlot(pixels, x, it->b, it->color);
        }
        for (int y = MAX(it->t, -1); y <= MIN(it->b, DISPLAY_HEIGHT); y++) {
            BoxViewPlot(pixels, it->l, y, it->color);
            BoxViewPlot(pixels, it->r, y, it->color);
        }
    }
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

    sSpriteColorStamp++;
    if (sWorldTrueAny) {
        memset(sWorldTrue, 0, sizeof(sWorldTrue));
        sWorldTrueAny = false;
    }

    if (REG_DISPCNT & DISPCNT_FORCED_BLANK) {
        sHasSeparateBg = false;
        sBgNativeMode = false;
        sBgWidth = BG_NATIVE_WIDTH;
        sBgHeight = BG_NATIVE_HEIGHT;
        gSpriteUnderwaterNow = FALSE;
        for (size_t k = 0; k < (size_t)DISPLAY_WIDTH * DISPLAY_HEIGHT; k++) {
            pixels[k] = 0xFFFFu;
        }
        OverlayMenu_RenderInEngine(pixels, DISPLAY_WIDTH, DISPLAY_HEIGHT);
        return;
    }

    {
        static bool sWasInGameplayStage = false;
        if (!gInGameplayStage) {
            if (sWasInGameplayStage) {
                TilemapStore_ResetBgLayerRuntimeOpts();
                sWasInGameplayStage = false;
            }
        } else {
            sWasInGameplayStage = true;
        }
    }

    sHasSeparateBg = (gInGameplayStage && gParallaxBgMask != 0);
    if (!sHasSeparateBg) {
        sBgNativeMode = false;
        sBgWidth = BG_NATIVE_WIDTH;
        sBgHeight = BG_NATIVE_HEIGHT;
    }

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
            if (sBgNativeMode) {
                bx = 0;
                by = 0;
                bw = sBgWidth;
                bh = sBgHeight;
            } else {
                VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
            }
            for (i = 0; i < DISPLAY_HEIGHT; i++) {
                int bgY = sBgNativeMode ? i : (by + (int)(((long long)i * bh) / DISPLAY_HEIGHT));
                if (bgY < 0)
                    bgY = 0;
                if (bgY >= sBgHeight)
                    bgY = sBgHeight - 1;
                uint16_t bldAlpha = sWorldAdditiveBldAlpha[i];
                for (j = 0; j < DISPLAY_WIDTH; j++) {
                    size_t idx = (size_t)i * DISPLAY_WIDTH + (size_t)j;
                    uint16_t targetA = sWorldAdditiveColor[idx];
                    if (targetA & 0x8000u) {
                        int bgX = sBgNativeMode ? j : (bx + (int)(((long long)j * bw) / DISPLAY_WIDTH));
                        if (bgX < 0)
                            bgX = 0;
                        if (bgX >= sBgWidth)
                            bgX = sBgWidth - 1;
                        uint16_t targetB = bgImage[bgY * sBgWidth + bgX];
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
    }
    DrawBoxView(pixels);
    if (!sHasSeparateBg) {
        OverlayMenu_RenderInEngine(pixels, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    }
    gSpriteUnderwaterNow = FALSE;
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
        hudScanline.spriteRgbaAny = false;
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
        SyncBgTextureSize();
        if (sdlBgTexture != NULL) {
            SDL_UpdateTexture(sdlBgTexture, NULL, sBgRgba, sBgWidth * sizeof(uint32_t));
        }
    } else {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        for (size_t i = 0; i < worldPixels; i++) {
            sWorldRgba[i] = (sWorldTrueAny && sWorldTrue[i] != 0) ? sWorldTrue[i] : Bgr555ToAbgr8888(gameImage[i], 255);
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
