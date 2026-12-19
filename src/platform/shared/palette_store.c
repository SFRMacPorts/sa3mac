/* The palette store: the game's palettes, read from files into the game's tables. See palette_store.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/palette_store.h"

u16 kStageUiSinglePakRivalPalettes[4][16] __attribute__((aligned(4)));
u16 kOptionsMenuBackdropPalette[256] __attribute__((aligned(4)));
u16 kHariisenPalette[16] __attribute__((aligned(4)));
u16 kHariisenFlashPalette[16] __attribute__((aligned(4)));
u16 kNewGameOpeningResultPaletteSlot0[32] __attribute__((aligned(4)));
u16 kNewGameOpeningResultPaletteSlot1[32] __attribute__((aligned(4)));
u16 kNewGameOpeningResultPaletteSlot2[32] __attribute__((aligned(4)));
u16 kGbPlayerLogoPalette[256] __attribute__((aligned(4)));

/* A table and the files it is made of: one file, or `files` numbered ones (`path` then holds %d). */
typedef struct {
    const char *path;
    int files;
    int colors; /* in each file */
    u16 *table;
} PaletteSet;

static const PaletteSet kSets[] = {
    { "stage_ui_singlepak_palettes/char_%d.pal", 4, 16, &kStageUiSinglePakRivalPalettes[0][0] },
    { "data_1_3/kOptionsMenuBackdropPalette.pal", 1, 256, kOptionsMenuBackdropPalette },
    { "data_1_2_2/kHariisenPalette.pal", 1, 16, kHariisenPalette },
    { "data_1_2_2/kHariisenFlashPalette.pal", 1, 16, kHariisenFlashPalette },
    { "data_1_4/kNewGameOpeningResultPaletteSlot0.pal", 1, 32, kNewGameOpeningResultPaletteSlot0 },
    { "data_1_4/kNewGameOpeningResultPaletteSlot1.pal", 1, 32, kNewGameOpeningResultPaletteSlot1 },
    { "data_1_4/kNewGameOpeningResultPaletteSlot2.pal", 1, 32, kNewGameOpeningResultPaletteSlot2 },
    { "gb_player_gfx/kGbPlayerLogoPalette.pal", 1, 256, kGbPlayerLogoPalette },
};

#define FILE_COUNT   (4 + 7)
#define COLOR_COUNT  (4 * 16 + 256 + 16 + 16 + 32 * 3 + 256)

typedef struct {
    char path[64];
    char key[64]; /* the path without ".pal": the mod loader's asset key */
    u16 *colors; /* where they go in the game's table */
    u16 *game;   /* the game's own: in sGameColors */
    u16 count;
    char modId[128]; /* the mod whose file is in force; "" for the game's */
} PaletteFile;

static PaletteFile sFiles[FILE_COUNT];
static u16 sGameColors[COLOR_COUNT];
static int sFileCount = 0;

/* The asset key of a file: its path without ".pal". */
static void KeyOf(const char *path, char *key, size_t keySize)
{
    size_t n = strlen(path);
    snprintf(key, keySize, "%s", path);
    if (n > 4 && n - 4 < keySize && strcmp(path + n - 4, ".pal") == 0) {
        key[n - 4] = '\0';
    }
}

bool32 PaletteStore_Init(void)
{
    u16 *game = sGameColors;
    int n = 0;
    for (size_t s = 0; s < ARRAY_COUNT(kSets); s++) {
        const PaletteSet *set = &kSets[s];
        for (int f = 0; f < set->files; f++) {
            PaletteFile *file = &sFiles[n++];
            int got;
            if (set->files > 1) {
                snprintf(file->path, sizeof(file->path), set->path, f);
            } else {
                snprintf(file->path, sizeof(file->path), "%s", set->path);
            }
            KeyOf(file->path, file->key, sizeof(file->key));
            file->colors = set->table + (size_t)f * (size_t)set->colors;
            file->game = game;
            file->count = (u16)set->colors;
            game += set->colors;
            got = AssetFiles_ReadPal(file->path, file->game, set->colors);
            if (got < 0) {
                return FALSE; /* the reader said why */
            }
            if (got != set->colors) {
                fprintf(stderr, "[ASSETS] %s: %d colours; this palette has %d\n", file->path, got, set->colors);
                return FALSE;
            }
        }
    }
    sFileCount = n;
    PaletteStore_Reset();
    return TRUE;
}

void PaletteStore_Reset(void)
{
    for (int i = 0; i < sFileCount; i++) {
        memcpy(sFiles[i].colors, sFiles[i].game, sFiles[i].count * sizeof(u16));
        sFiles[i].modId[0] = '\0';
    }
}

void PaletteStore_ApplyMods(void)
{
    PaletteStore_Reset();
    for (int i = 0; i < sFileCount; i++) {
        PaletteFile *file = &sFiles[i];
        char reason[200], message[400];
        const char *modId = NULL;
        const char *path;
        u16 colors[256];
        size_t size = 0;
        u8 *data;
        int got;
        path = ModAsset_FilePath(file->key, &modId);
        if (path == NULL) {
            continue;
        }
        data = AssetFiles_ReadFile(path, &size);
        if (data == NULL) {
            snprintf(reason, sizeof(reason), "cannot be read");
            got = -1;
        } else {
            got = AssetFiles_ParsePalReason(data, size, colors, file->count, reason, sizeof(reason));
            free(data);
            if (got >= 0 && got != file->count) {
                snprintf(reason, sizeof(reason), "%d colours; this palette has %d", got, file->count);
                got = -1;
            }
        }
        if (got < 0) {
            /* the console line names the mod and the game's file (a console line is short) */
            snprintf(message, sizeof(message), "%s: %s; the game's colours are kept", file->path, reason);
            fprintf(stderr, "[MOD] %s: %s (in place of the game's %s): %s; the game's colours are kept\n", (modId != NULL) ? modId : "?",
                    path, file->path, reason);
            ModConsole_Add(MOD_LOG_ERROR, modId, message);
            continue;
        }
        memcpy(file->colors, colors, file->count * sizeof(u16));
        snprintf(file->modId, sizeof(file->modId), "%s", (modId != NULL) ? modId : "");
    }
}

int PaletteStore_Count(void) { return sFileCount; }

const char *PaletteStore_Path(int index) { return (index >= 0 && index < sFileCount) ? sFiles[index].path : NULL; }

int PaletteStore_Find(const char *path)
{
    char key[64];
    if (path == NULL || strlen(path) >= sizeof(key)) {
        return -1;
    }
    KeyOf(path, key, sizeof(key));
    for (int i = 0; i < sFileCount; i++) {
        if (strcmp(key, sFiles[i].key) == 0) {
            return i;
        }
    }
    return -1;
}

const u16 *PaletteStore_Colors(int index, int *count, const char **modId)
{
    if (index < 0 || index >= sFileCount) {
        return NULL;
    }
    if (count != NULL) {
        *count = sFiles[index].count;
    }
    if (modId != NULL) {
        *modId = (sFiles[index].modId[0] != '\0') ? sFiles[index].modId : NULL;
    }
    return sFiles[index].colors;
}
