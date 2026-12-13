/* The game's sound tables, built in RAM from the extracted files. See sound_store.h. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "global.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"
#include "platform/shared/audio/sound_store.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_audio.h"

#define SOUND_DIR "extracted/assets/sound"

extern struct MP2KPlayerState gMPlayInfo_BGM, gMPlayInfo_SE1, gMPlayInfo_SE2, gMPlayInfo_SE3;
extern struct MP2KTrack gMPlayTrack_BGM[16], gMPlayTrack_SE1[16], gMPlayTrack_SE2[16], gMPlayTrack_SE3[16];

struct MusicPlayer gMPlayTable[NUM_MUSIC_PLAYERS];
struct Song *gSongTable = NULL;
u16 gSongCount = 0;

typedef struct {
    char *name;
    struct WaveData *wave;
} StoreSample;

typedef struct {
    char *file; /* as songs.json names it */
    struct MP2KSongHeader *header;
    struct SoundStoreSong *song;
} StoreSong;

typedef struct {
    int number;
    char *path;
    bool8 loop;
    double loopStart, loopEnd; /* seconds; -1: left out */
} StoreAudioFile;

static char sDir[1024];
static StoreSample *sSamples;
static int sSampleCount;
static struct MP2KVoiceGroup *sVoices;
static int sVoiceCount;
static u8 *sKeySplit;
static int sKeySplitSize;
static u8 (*sWaves)[16];
static int sWaveCount;
static StoreSong *sSongs;
static int sSongCount;
static StoreAudioFile *sAudioFiles;
static int sAudioFileCount;
static struct MP2KSongHeader sEmptySong; /* a number the game has no sound for: no tracks */

static const u8 kClockTable[] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x1C, 0x1E, 0x20, 0x24, 0x28, 0x2A, 0x2C, 0x30, 0x34,
    0x36, 0x38, 0x3C, 0x40, 0x42, 0x44, 0x48, 0x4C, 0x4E, 0x50, 0x54, 0x58, 0x5A, 0x5C, 0x60,
};

static bool32 Fail(const char *what, const char *detail)
{
    fprintf(stderr, "[SOUND] %s%s%s\n", what, (detail != NULL) ? ": " : "", (detail != NULL) ? detail : "");
    return FALSE;
}

static bool32 DirHasSongTable(const char *dir)
{
    char path[1200];
    FILE *fp;
    snprintf(path, sizeof(path), "%s/songs.json", dir);
    fp = fopen(path, "rb");
    if (fp != NULL) {
        fclose(fp);
    }
    return fp != NULL;
}

/* The working directory, then beside the program, then beside the .app the program is in. */
static bool32 FindDir(void)
{
    char *base;
    const char *given = getenv("SA3_SOUND_DIR"); /* another folder with the same files */
    if (given != NULL && given[0] != '\0') {
        snprintf(sDir, sizeof(sDir), "%s", given);
        return DirHasSongTable(sDir);
    }
    snprintf(sDir, sizeof(sDir), "%s", SOUND_DIR);
    if (DirHasSongTable(sDir)) {
        return TRUE;
    }
    base = SDL_GetBasePath();
    if (base != NULL) {
        bool32 found;
        snprintf(sDir, sizeof(sDir), "%s%s", base, SOUND_DIR);
        found = DirHasSongTable(sDir);
        if (!found) {
            snprintf(sDir, sizeof(sDir), "%s../../../%s", base, SOUND_DIR);
            found = DirHasSongTable(sDir);
        }
        SDL_free(base);
        return found;
    }
    return FALSE;
}

static JsonValue *LoadJson(const char *file)
{
    char path[1400];
    JsonValue *v;
    snprintf(path, sizeof(path), "%s/%s", sDir, file);
    v = Json_ParseFile(path);
    if (v == NULL) {
        Fail("cannot read", path);
    }
    return v;
}

static bool32 HasSuffix(const char *s, const char *suffix)
{
    size_t n = strlen(s), k = strlen(suffix);
    return n >= k && SDL_strcasecmp(s + n - k, suffix) == 0;
}

/* ---------- samples ---------- */

static u32 Le32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

static u8 *ReadWhole(const char *path, size_t *size)
{
    FILE *fp = fopen(path, "rb");
    u8 *data = NULL;
    long length;
    *size = 0;
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) == 0 && (length = ftell(fp)) >= 0 && fseek(fp, 0, SEEK_SET) == 0) {
        data = (u8 *)malloc((size_t)length + 1);
        if (data != NULL && fread(data, 1, (size_t)length, fp) == (size_t)length) {
            *size = (size_t)length;
        } else {
            free(data);
            data = NULL;
        }
    }
    fclose(fp);
    return data;
}

static struct WaveData *NewWave(u32 size, u32 tail)
{
    /* room after the last sample: the mixer may look one past the end */
    struct WaveData *w = (struct WaveData *)calloc(1, offsetof(struct WaveData, data) + (size_t)size + tail + 4);
    if (w != NULL) {
        w->size = size;
    }
    return w;
}

/* The file exactly as extracted: 8-bit mono PCM .wav of `size` samples. NULL when it is not. */
static struct WaveData *LoadExact(const u8 *d, size_t length, u32 size, u32 tailCount)
{
    size_t at = 12;
    bool32 plain = FALSE;
    if (length < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) {
        return NULL;
    }
    while (at + 8 <= length) {
        u32 chunk = Le32(d + at + 4);
        const u8 *body = d + at + 8;
        if (chunk > length - at - 8) {
            return NULL;
        }
        if (memcmp(d + at, "fmt ", 4) == 0 && chunk >= 16) {
            plain = (body[0] == 1 && body[1] == 0 && body[2] == 1 && body[3] == 0 && body[14] == 8 && body[15] == 0);
        } else if (memcmp(d + at, "data", 4) == 0) {
            struct WaveData *w;
            if (!plain || chunk != size) {
                return NULL;
            }
            w = NewWave(size, tailCount);
            for (u32 i = 0; w != NULL && i < size; i++) {
                w->data[i] = (s8)(body[i] ^ 0x80); /* a .wav holds 8-bit sound unsigned */
            }
            return w;
        }
        at += 8 + (size_t)chunk + (chunk & 1);
    }
    return NULL;
}

static bool32 LoadSamples(void)
{
    JsonValue *list = LoadJson("samples.json");
    bool32 ok = TRUE;
    if (list == NULL) {
        return FALSE;
    }
    if (list->type != JSON_ARRAY || list->count == 0) {
        Json_Free(list);
        return Fail("samples.json is not a list of samples", NULL);
    }
    sSamples = (StoreSample *)calloc(list->count, sizeof(StoreSample));
    for (size_t i = 0; ok && sSamples != NULL && i < list->count; i++) {
        const JsonValue *row = list->items[i];
        const char *name = Json_GetString(row, "name", NULL);
        const char *file = Json_GetString(row, "file", NULL);
        const JsonValue *tail = Json_Get(row, "tail");
        u32 size = (u32)Json_GetNumber(row, "size", 0), pitch = (u32)Json_GetNumber(row, "pitch", 0);
        u32 loopStart = (u32)Json_GetNumber(row, "loop_start", 0), rate = (u32)Json_GetNumber(row, "rate", 0);
        u32 tailCount = (tail != NULL && tail->type == JSON_ARRAY) ? (u32)tail->count : 0;
        bool32 loop = Json_GetBool(row, "loop", FALSE);
        struct WaveData *w = NULL;
        char path[1400], err[256] = "";
        size_t length = 0;
        u8 *data;
        if (name == NULL || file == NULL) {
            ok = Fail("samples.json: an entry has no \"name\" or no \"file\"", NULL);
            break;
        }
        snprintf(path, sizeof(path), "%s/%s", sDir, file);
        data = ReadWhole(path, &length);
        if (data == NULL) {
            ok = Fail("cannot read", path);
            break;
        }
        w = LoadExact(data, length, size, tailCount);
        free(data);
        if (w != NULL) {
            w->freq = pitch;
            w->loopStart = loopStart;
            w->status = loop ? 0x4000 : 0;
            for (u32 k = 0; k < tailCount; k++) {
                w->data[size + k] = (s8)(u8)tail->items[k]->numVal;
            }
        } else {
            /* an edited file: whatever the cue registry can decode, brought to 8-bit mono */
            float *mono = NULL;
            u32 frames = 0, fileRate = 0;
            if (!ModAudio_DecodeFileMono(path, &mono, &frames, &fileRate, err, sizeof(err)) || frames == 0) {
                free(mono);
                fprintf(stderr, "[SOUND] %s: %s\n", path, (err[0] != '\0') ? err : "no sound in the file");
                ok = FALSE;
                break;
            }
            w = NewWave(frames, 1);
            if (w != NULL) {
                for (u32 k = 0; k < frames; k++) {
                    float x = mono[k] * 128.0f;
                    w->data[k] = (s8)((x > 127.0f) ? 127 : (x < -128.0f) ? -128 : (int)(x < 0 ? x - 0.5f : x + 0.5f));
                }
                w->freq = fileRate * 1024u;
                if (loop && rate != 0) {
                    u64 start = (u64)loopStart * fileRate / rate;
                    w->loopStart = (start < frames) ? (u32)start : 0;
                    w->status = 0x4000;
                    w->data[frames] = w->data[w->loopStart];
                }
            }
            free(mono);
        }
        if (w == NULL) {
            ok = Fail("out of memory for a sample", NULL);
            break;
        }
        sSamples[i].name = SDL_strdup(name);
        sSamples[i].wave = w;
        sSampleCount = (int)i + 1;
    }
    Json_Free(list);
    return ok && sSamples != NULL;
}

static int FindSample(const char *name)
{
    for (int i = 0; i < sSampleCount; i++) {
        if (strcmp(sSamples[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

/* ---------- voices ---------- */

/* What the voices of one table may name. The game's table (voices.json) names the game's
 * samples, waves and key splits; a song's own table (sound_store.h, "a song's own instruments")
 * names its own first, and the game's samples by name. */
typedef struct {
    struct MP2KVoiceGroup *table; /* "voices" of a key split or drum kit index into this */
    int count;
    u8 *keySplit;
    int keySplitSize;
    u8 (*waves)[16];
    int waveCount;
    char **ownNames; /* the song's own samples */
    struct WaveData **ownWaves;
    int ownCount;
} VoiceScope;

static void SetErr(char *err, size_t errSize, const char *where, const char *what)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, "%s: %s", where, what);
    }
}

static struct WaveData *ScopeSample(const VoiceScope *s, const char *name)
{
    int index;
    for (int i = 0; i < s->ownCount; i++) {
        if (strcmp(s->ownNames[i], name) == 0) {
            return s->ownWaves[i];
        }
    }
    index = FindSample(name);
    return (index >= 0) ? sSamples[index].wave : NULL;
}

/* One entry of a voice table, in the format of voices.json. */
static bool32 ParseVoice(const JsonValue *v, const VoiceScope *s, struct MP2KVoiceGroup *out, const char *where, char *err, size_t errSize)
{
    if (v == NULL || v->type != JSON_OBJECT) {
        SetErr(err, errSize, where, "is not an object");
        return FALSE;
    }
    out->type = (u8)Json_GetInt(v, "type", 0);
    out->drumKey = (u8)Json_GetInt(v, "key", 0);
    out->cgbLength = (u8)Json_GetInt(v, "length", 0);
    out->pan_sweep = (u8)Json_GetInt(v, "pan", 0);
    if (out->type == 0x40 || out->type == 0x80) {
        int sub = Json_GetInt(v, "voices", -1), table = Json_GetInt(v, "keysplit", 0);
        if (sub < 0 || sub >= s->count || table < 0 || table >= s->keySplitSize + 1) {
            SetErr(err, errSize, where, "\"voices\" or \"keysplit\" is outside the table");
            return FALSE;
        }
        out->data.keySplit.group = &s->table[sub];
        out->data.keySplit.keySplitTable = (out->type == 0x40) ? &s->keySplit[table] : NULL;
    } else {
        const JsonValue *adsr = Json_Get(v, "adsr");
        const char *sample = Json_GetString(v, "sample", NULL);
        const JsonValue *wave = Json_Get(v, "wave"), *param = Json_Get(v, "param");
        if (sample != NULL) {
            out->data.sound.wav = ScopeSample(s, sample);
            if (out->data.sound.wav == NULL) {
                SetErr(err, errSize, where, (s->ownNames != NULL) ? "names a sample that neither the song's \"samples\" nor samples.json has"
                                                                  : "names a sample that samples.json does not have");
                return FALSE;
            }
        } else if (wave != NULL && wave->type == JSON_NUMBER) {
            int index = (int)wave->numVal;
            if (index < 0 || index >= s->waveCount) {
                SetErr(err, errSize, where, "\"wave\" is outside the list of waves");
                return FALSE;
            }
            out->data.sound.wav = (struct WaveData *)s->waves[index];
        } else if (param != NULL && param->type == JSON_NUMBER) {
            /* square and noise voices keep a setting where sampled ones keep their sample */
            out->data.sound.wav = (struct WaveData *)(uintptr_t)(u32)param->numVal;
        }
        if (adsr != NULL && adsr->type == JSON_ARRAY && adsr->count == 4) {
            out->data.sound.attack = (u8)adsr->items[0]->numVal;
            out->data.sound.decay = (u8)adsr->items[1]->numVal;
            out->data.sound.sustain = (u8)adsr->items[2]->numVal;
            out->data.sound.release = (u8)adsr->items[3]->numVal;
        }
    }
    return TRUE;
}

/* "waves" (lists of 16 numbers) and "keysplit" (numbers) of voices.json or of a song. */
static bool32 ParseTables(const JsonValue *root, VoiceScope *s, const char *where, char *err, size_t errSize)
{
    const JsonValue *waves = Json_Get(root, "waves"), *ks = Json_Get(root, "keysplit");
    s->waveCount = (waves != NULL && waves->type == JSON_ARRAY) ? (int)waves->count : 0;
    s->waves = (u8(*)[16])calloc((size_t)s->waveCount + 1, 16);
    s->keySplitSize = (ks != NULL && ks->type == JSON_ARRAY) ? (int)ks->count : 0;
    /* a key split table is indexed by key (0 .. 127) from wherever a voice points into this */
    s->keySplit = (u8 *)calloc((size_t)s->keySplitSize + 128, 1);
    if (s->waves == NULL || s->keySplit == NULL) {
        SetErr(err, errSize, where, "out of memory for the voices");
        return FALSE;
    }
    for (int i = 0; i < s->waveCount; i++) {
        const JsonValue *w = waves->items[i];
        if (w->type != JSON_ARRAY || w->count != 16) {
            SetErr(err, errSize, where, "an entry of \"waves\" is not a list of 16 numbers");
            return FALSE;
        }
        for (size_t k = 0; k < 16; k++) {
            if (w->items[k]->type != JSON_NUMBER || w->items[k]->numVal < 0 || w->items[k]->numVal > 255) {
                SetErr(err, errSize, where, "an entry of \"waves\" holds a value that is not a number 0 .. 255");
                return FALSE;
            }
            s->waves[i][k] = (u8)w->items[k]->numVal;
        }
    }
    for (int i = 0; i < s->keySplitSize; i++) {
        if (ks->items[i]->type != JSON_NUMBER || ks->items[i]->numVal < 0 || ks->items[i]->numVal > 127) {
            SetErr(err, errSize, where, "\"keysplit\" holds a value that is not a number 0 .. 127");
            return FALSE;
        }
        s->keySplit[i] = (u8)ks->items[i]->numVal;
    }
    return TRUE;
}

static bool32 LoadVoices(void)
{
    JsonValue *root = LoadJson("voices.json");
    const JsonValue *voices;
    VoiceScope scope;
    char err[300];
    bool32 ok = TRUE;
    if (root == NULL) {
        return FALSE;
    }
    voices = Json_Get(root, "voices");
    if (voices == NULL || voices->type != JSON_ARRAY || voices->count == 0) {
        Json_Free(root);
        return Fail("voices.json has no \"voices\" list", NULL);
    }
    memset(&scope, 0, sizeof(scope));
    if (!ParseTables(root, &scope, "voices.json", err, sizeof(err))) {
        free(scope.waves);
        free(scope.keySplit);
        Json_Free(root);
        return Fail(err, NULL);
    }
    sWaves = scope.waves;
    sWaveCount = scope.waveCount;
    sKeySplit = scope.keySplit;
    sKeySplitSize = scope.keySplitSize;
    sVoiceCount = (int)voices->count;
    /* a song may address 128 voices from its first one: the table is followed by silent ones */
    sVoices = (struct MP2KVoiceGroup *)calloc((size_t)sVoiceCount + 128, sizeof(struct MP2KVoiceGroup));
    if (sVoices == NULL) {
        Json_Free(root);
        return Fail("out of memory for the voices", NULL);
    }
    scope.table = sVoices;
    scope.count = sVoiceCount;
    for (int i = 0; ok && i < sVoiceCount; i++) {
        char where[64];
        snprintf(where, sizeof(where), "voices.json, voice %d", i);
        ok = ParseVoice(voices->items[i], &scope, &sVoices[i], where, err, sizeof(err));
        if (!ok) {
            Fail(err, NULL);
        }
    }
    Json_Free(root);
    return ok;
}

/* ---------- songs ---------- */

#define MAX_TOKENS 6
typedef struct {
    char word[MAX_TOKENS][64];
    int count;
} Line;

static void Split(const char *text, Line *line)
{
    line->count = 0;
    while (*text != '\0' && line->count < MAX_TOKENS) {
        size_t n = 0;
        while (*text == ' ') {
            text++;
        }
        while (text[n] != '\0' && text[n] != ' ') {
            n++;
        }
        if (n == 0) {
            break;
        }
        snprintf(line->word[line->count], sizeof(line->word[0]), "%.*s", (int)((n < 63) ? n : 63), text);
        line->count++;
        text += n;
    }
    while (*text == ' ') {
        text++;
    }
    if (*text != '\0') {
        line->count = MAX_TOKENS + 1; /* more words than any command has */
    }
}

static bool32 Number(const char *word, int low, int high, int *out)
{
    char *end = NULL;
    long v = strtol(word, &end, 10);
    if (end == word || *end != '\0' || v < low || v > high) {
        return FALSE;
    }
    *out = (int)v;
    return TRUE;
}

static int ClockIndex(int ticks)
{
    for (int i = 0; i < (int)ARRAY_COUNT(kClockTable); i++) {
        if (kClockTable[i] == ticks) {
            return i;
        }
    }
    return -1;
}

static const struct {
    const char *name;
    u8 code;
} kOneArg[] = {
    { "PRIO", 0xBA }, { "TEMPO", 0xBB }, { "KEYSH", 0xBC }, { "VOICE", 0xBD }, { "VOL", 0xBE }, { "PAN", 0xBF }, { "BEND", 0xC0 },
    { "BENDR", 0xC1 }, { "LFOS", 0xC2 },  { "LFODL", 0xC3 }, { "MOD", 0xC4 },   { "MODT", 0xC5 }, { "TUNE", 0xC8 },
};

typedef struct {
    const char *name; /* in the parsed file */
    size_t at;
} Label;

/* One command as the sequencer reads it. A jump's address is left as `sizeof(u8 *)` zero bytes
 * and `*jump` names its label. Returns the length, 0 for a line that is not a command. */
static size_t Encode(const Line *l, u8 *out, const char **jump, size_t *jumpAt)
{
    const char *op = l->word[0];
    size_t n = 0;
    int v[4], args = l->count - 1;
    *jump = NULL;
    if (l->count == 0 || l->count > MAX_TOKENS) {
        return 0;
    }
    if ((op[0] == 'W' || op[0] == 'N') && op[1] >= '0' && op[1] <= '9') {
        int ticks, index;
        if (!Number(op + 1, 0, 96, &ticks) || (index = ClockIndex(ticks)) < 0) {
            return 0;
        }
        if (op[0] == 'W') {
            out[n++] = (u8)(0x80 + index);
            return (args == 0) ? n : 0;
        }
        if (index == 0 || args > 3) {
            return 0;
        }
        out[n++] = (u8)(0xCF + index);
    } else if (strcmp(op, "TIE") == 0) {
        if (args > 3) {
            return 0;
        }
        out[n++] = 0xCF;
    } else if (strcmp(op, "EOT") == 0) {
        if (args > 1) {
            return 0;
        }
        out[n++] = 0xCE;
    } else if (strcmp(op, "FINE") == 0 || strcmp(op, "PEND") == 0) {
        out[n++] = (op[0] == 'F') ? 0xB1 : 0xB4;
        return (args == 0) ? n : 0;
    } else if (strcmp(op, "GOTO") == 0 || strcmp(op, "PATT") == 0) {
        if (args != 1) {
            return 0;
        }
        out[n++] = (op[0] == 'G') ? 0xB2 : 0xB3;
        *jump = l->word[1];
        *jumpAt = n;
        return n + sizeof(u8 *);
    } else if (strcmp(op, "REPT") == 0) {
        if (args != 2 || !Number(l->word[1], 0, 255, &v[0])) {
            return 0;
        }
        out[n++] = 0xB5;
        out[n++] = (u8)v[0];
        *jump = l->word[2];
        *jumpAt = n;
        return n + sizeof(u8 *);
    } else if (strcmp(op, "MEMACC") == 0) {
        if (args < 3 || !Number(l->word[1], 0, 17, &v[0]) || !Number(l->word[2], 0, 255, &v[1]) || !Number(l->word[3], 0, 255, &v[2])) {
            return 0;
        }
        if ((v[0] >= 6) != (args == 4)) {
            return 0; /* the conditional forms (6 .. 17), and only they, jump */
        }
        out[n++] = 0xB9;
        out[n++] = (u8)v[0];
        out[n++] = (u8)v[1];
        out[n++] = (u8)v[2];
        if (args == 4) {
            *jump = l->word[4];
            *jumpAt = n;
            n += sizeof(u8 *);
        }
        return n;
    } else if (strcmp(op, "PORT") == 0 || strcmp(op, "XCMD") == 0) {
        bool32 port = (op[0] == 'P');
        if (args != 2 || !Number(l->word[1], port ? 0 : 4, port ? 255 : 11, &v[0]) || !Number(l->word[2], 0, 255, &v[1])) {
            return 0;
        }
        out[n++] = port ? 0xCC : 0xCD;
        out[n++] = (u8)v[0];
        out[n++] = (u8)v[1];
        return n;
    } else {
        for (size_t i = 0; i < ARRAY_COUNT(kOneArg); i++) {
            if (strcmp(op, kOneArg[i].name) == 0) {
                if (args != 1 || !Number(l->word[1], 0, 255, &v[0])) {
                    return 0;
                }
                out[n++] = kOneArg[i].code;
                out[n++] = (u8)v[0];
                return n;
            }
        }
        return 0;
    }
    /* notes, TIE, EOT: their optional values, each below 128 */
    for (int i = 0; i < args; i++) {
        if (!Number(l->word[1 + i], 0, 127, &v[0])) {
            return 0;
        }
        out[n++] = (u8)v[0];
    }
    return n;
}

static bool32 FindLabel(const Label *labels, int count, const char *name, size_t *at)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(labels[i].name, name) == 0) {
            *at = labels[i].at;
            return TRUE;
        }
    }
    return FALSE;
}

/* A song in RAM (sound_store.h, "a song file"). */
struct SoundStoreSong {
    struct MP2KSongHeader *header;
    u8 *data; /* the song's commands, all tracks */
    size_t dataSize;
    /* its own instruments; voices is NULL when it uses the game's (voices.json) */
    struct MP2KVoiceGroup *voices;
    int voiceCount;
    u8 *keySplit;
    int keySplitSize;
    u8 (*waves)[16];
    int waveCount;
    char **sampleNames;
    struct WaveData **samples;
    u32 *sampleBytes;
    int sampleCount;
    size_t bytes;
};

/* A sample made from a sound file at its own rate: 8-bit mono, as the sequencer plays it.
 * `freq` is the exact pitch value (sound_store.h). */
static struct WaveData *WaveFromMono(const float *mono, u32 frames, u32 freq, bool32 loop, u32 loopStart)
{
    struct WaveData *w = NewWave(frames, 1);
    if (w == NULL) {
        return NULL;
    }
    for (u32 k = 0; k < frames; k++) {
        float x = mono[k] * 128.0f;
        w->data[k] = (s8)((x > 127.0f) ? 127 : (x < -128.0f) ? -128 : (int)(x < 0 ? x - 0.5f : x + 0.5f));
    }
    w->freq = freq;
    if (loop) {
        w->loopStart = (loopStart < frames) ? loopStart : 0;
        w->status = 0x4000;
        w->data[frames] = w->data[w->loopStart]; /* the mixer looks one past the end */
    }
    return w;
}

/* The song's own "samples" (sound_store.h). */
static bool32 LoadOwnSamples(SoundStoreSong *song, const JsonValue *list, const char *where, SoundStoreReadFn read, void *ctx, size_t budget,
                             char *err, size_t errSize)
{
    if (list->type != JSON_ARRAY) {
        SetErr(err, errSize, where, "\"samples\" is not a list");
        return FALSE;
    }
    song->sampleNames = (char **)calloc(list->count + 1, sizeof(char *));
    song->samples = (struct WaveData **)calloc(list->count + 1, sizeof(struct WaveData *));
    song->sampleBytes = (u32 *)calloc(list->count + 1, sizeof(u32));
    if (song->sampleNames == NULL || song->samples == NULL || song->sampleBytes == NULL) {
        SetErr(err, errSize, where, "out of memory for its samples");
        return FALSE;
    }
    for (size_t i = 0; i < list->count; i++) {
        const JsonValue *row = list->items[i];
        const char *name = Json_GetString(row, "name", NULL), *file = Json_GetString(row, "file", NULL);
        const JsonValue *key = Json_Get(row, "key"), *pitch = Json_Get(row, "pitch"), *start = Json_Get(row, "loop_start");
        bool32 loop = Json_GetBool(row, "loop", FALSE);
        char here[400], reason[256] = "";
        float *mono = NULL;
        u32 frames = 0, rate = 0, freq;
        size_t size = 0, stored;
        u8 *bytes;
        snprintf(here, sizeof(here), "%s, samples[%zu]", where, i);
        if (row->type != JSON_OBJECT || name == NULL || name[0] == '\0' || file == NULL) {
            SetErr(err, errSize, here, "needs \"name\" and \"file\" (a .wav, .aif or .ogg)");
            return FALSE;
        }
        for (int k = 0; k < song->sampleCount; k++) {
            if (strcmp(song->sampleNames[k], name) == 0) {
                SetErr(err, errSize, here, "has the name of an earlier sample of the song");
                return FALSE;
            }
        }
        if ((key != NULL && (key->type != JSON_NUMBER || key->numVal < 0 || key->numVal > 127 || key->numVal != (int)key->numVal))
            || (pitch != NULL && (pitch->type != JSON_NUMBER || pitch->numVal < 1 || pitch->numVal > 4294967295.0))
            || (start != NULL && (start->type != JSON_NUMBER || start->numVal < 0 || start->numVal > 4294967295.0))) {
            SetErr(err, errSize, here, "\"key\" must be 0 .. 127, \"pitch\" a positive number, \"loop_start\" a sample frame of the file");
            return FALSE;
        }
        snprintf(here, sizeof(here), "%s, samples[%zu] \"%s\"", where, i, file);
        bytes = (read != NULL) ? read(ctx, file, &size) : NULL;
        if (!ModAudio_DecodeDataMono(bytes, size, file, &mono, &frames, &rate, reason, sizeof(reason)) || frames == 0) {
            free(mono);
            SetErr(err, errSize, here, (reason[0] != '\0') ? reason : "no sound in the file");
            return FALSE;
        }
        free(bytes);
        stored = offsetof(struct WaveData, data) + (size_t)frames + 5;
        if (stored > budget || song->bytes > budget - stored) {
            char why[256];
            free(mono);
            snprintf(why, sizeof(why), "too large: its samples come to more than the %llu bytes the song may use",
                     (unsigned long long)budget);
            SetErr(err, errSize, here, why);
            return FALSE;
        }
        if (start != NULL && (u32)start->numVal >= frames) {
            char why[160];
            free(mono);
            snprintf(why, sizeof(why), "\"loop_start\" is frame %.0f of a file of %u frames", start->numVal, (unsigned)frames);
            SetErr(err, errSize, here, why);
            return FALSE;
        }
        if (pitch != NULL) {
            freq = (u32)pitch->numVal;
        } else {
            /* the file plays at its own rate on `key` (C4, 60, when left out) */
            double base = (key != NULL) ? key->numVal : 60.0;
            freq = (u32)((double)rate * 1024.0 * pow(2.0, (60.0 - base) / 12.0) + 0.5);
        }
        song->samples[i] = WaveFromMono(mono, frames, freq, loop, (start != NULL) ? (u32)start->numVal : 0);
        free(mono);
        song->sampleNames[i] = SDL_strdup(name);
        song->sampleCount = (int)i + 1;
        if (song->samples[i] == NULL || song->sampleNames[i] == NULL) {
            SetErr(err, errSize, here, "out of memory for the sample");
            return FALSE;
        }
        song->sampleBytes[i] = (u32)(offsetof(struct WaveData, data) + (size_t)frames + 5);
        song->bytes += stored;
    }
    return TRUE;
}

/* The song's own instrument table: "voices" given as a list (sound_store.h). */
static bool32 LoadOwnVoices(SoundStoreSong *song, const JsonValue *root, const JsonValue *list, const char *where, char *err, size_t errSize)
{
    VoiceScope scope;
    memset(&scope, 0, sizeof(scope));
    if (list->count == 0 || list->count > 128) {
        SetErr(err, errSize, where, "\"voices\" as a list holds 1 to 128 instruments");
        return FALSE;
    }
    if (!ParseTables(root, &scope, where, err, errSize)) {
        song->waves = scope.waves;
        song->keySplit = scope.keySplit;
        return FALSE;
    }
    song->waves = scope.waves;
    song->waveCount = scope.waveCount;
    song->keySplit = scope.keySplit;
    song->keySplitSize = scope.keySplitSize;
    song->voiceCount = (int)list->count;
    song->voices = (struct MP2KVoiceGroup *)calloc((size_t)song->voiceCount + 128, sizeof(struct MP2KVoiceGroup));
    if (song->voices == NULL) {
        SetErr(err, errSize, where, "out of memory for the voices");
        return FALSE;
    }
    song->bytes += ((size_t)song->voiceCount + 128) * sizeof(struct MP2KVoiceGroup) + (size_t)scope.waveCount * 16 + (size_t)scope.keySplitSize + 128;
    scope.table = song->voices;
    scope.count = song->voiceCount;
    scope.ownNames = song->sampleNames;
    scope.ownWaves = song->samples;
    scope.ownCount = song->sampleCount;
    for (int i = 0; i < song->voiceCount; i++) {
        const JsonValue *v = list->items[i];
        const JsonValue *game = (v->type == JSON_OBJECT) ? Json_Get(v, "voice") : NULL;
        char here[400];
        snprintf(here, sizeof(here), "%s, voices[%d]", where, i);
        if (game != NULL) {
            /* one of the game's instruments, as it is */
            if (game->type != JSON_NUMBER || game->numVal < 0 || game->numVal >= sVoiceCount || game->numVal != (int)game->numVal) {
                char why[96];
                snprintf(why, sizeof(why), "\"voice\" must be an instrument of voices.json, 0 .. %d", sVoiceCount - 1);
                SetErr(err, errSize, here, why);
                return FALSE;
            }
            song->voices[i] = sVoices[(int)game->numVal];
        } else if (!ParseVoice(v, &scope, &song->voices[i], here, err, errSize)) {
            return FALSE;
        }
    }
    return TRUE;
}

void SoundStore_FreeSong(SoundStoreSong *song)
{
    if (song == NULL) {
        return;
    }
    for (int i = 0; i < song->sampleCount; i++) {
        if (song->samples[i] != NULL) {
            m4aSoundReleaseWave(song->samples[i], song->sampleBytes[i]); /* a note may still be reading it */
        }
        free(song->samples[i]);
        SDL_free(song->sampleNames[i]);
    }
    for (int i = 0; i < song->waveCount; i++) {
        m4aSoundReleaseWave(song->waves[i], 16);
    }
    free(song->samples);
    free(song->sampleNames);
    free(song->sampleBytes);
    free(song->voices);
    free(song->keySplit);
    free(song->waves);
    free(song->header);
    free(song->data);
    free(song);
}

SoundStoreSong *SoundStore_BuildSong(const JsonValue *root, const char *where, SoundStoreReadFn read, void *ctx, size_t budget, char *err,
                                     size_t errSize)
{
    const JsonValue *tracks, *data, *voices, *samples;
    SoundStoreSong *song;
    Label *labels = NULL;
    int labelCount = 0, trackCount;
    size_t length = 0, at = 0;
    bool32 ok = FALSE;
    char here[400];
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (where == NULL) {
        where = "song";
    }
    if (root == NULL || root->type != JSON_OBJECT) {
        SetErr(err, errSize, where, "a song is an object with \"voices\", \"tracks\" and \"data\"");
        return NULL;
    }
    song = (SoundStoreSong *)calloc(1, sizeof(SoundStoreSong));
    if (song == NULL) {
        SetErr(err, errSize, where, "out of memory");
        return NULL;
    }
    tracks = Json_Get(root, "tracks");
    data = Json_Get(root, "data");
    voices = Json_Get(root, "voices");
    samples = Json_Get(root, "samples");
    trackCount = (tracks != NULL && tracks->type == JSON_ARRAY) ? (int)tracks->count : 0;
    if (data == NULL || data->type != JSON_ARRAY || trackCount < 1 || trackCount > 16 || voices == NULL
        || (voices->type != JSON_NUMBER && voices->type != JSON_ARRAY)) {
        SetErr(err, errSize, where, "needs \"voices\" (an index of voices.json, or a list of instruments), 1 to 16 \"tracks\" and \"data\"");
        goto done;
    }
    if (voices->type == JSON_NUMBER && (voices->numVal < 0 || voices->numVal >= sVoiceCount || voices->numVal != (int)voices->numVal)) {
        char why[120];
        snprintf(why, sizeof(why), "\"voices\" is %g; an index of voices.json is 0 .. %d", voices->numVal, sVoiceCount - 1);
        SetErr(err, errSize, where, why);
        goto done;
    }
    if (samples != NULL && voices->type != JSON_ARRAY) {
        SetErr(err, errSize, where, "has \"samples\" of its own but no instruments of its own to use them (\"voices\" as a list)");
        goto done;
    }
    if (samples != NULL && !LoadOwnSamples(song, samples, where, read, ctx, budget, err, errSize)) {
        goto done;
    }
    if (voices->type == JSON_ARRAY && !LoadOwnVoices(song, root, voices, where, err, errSize)) {
        goto done;
    }
    labels = (Label *)calloc(data->count + 1, sizeof(Label));
    if (labels == NULL) {
        SetErr(err, errSize, where, "out of memory");
        goto done;
    }
    /* first pass: where every label lies */
    for (size_t i = 0; i < data->count; i++) {
        const JsonValue *item = data->items[i];
        Line line;
        u8 scratch[16 + sizeof(u8 *)];
        const char *jump;
        size_t jumpAt = 0, n;
        if (item->type != JSON_STRING) {
            snprintf(here, sizeof(here), "%s, data[%zu]", where, i);
            SetErr(err, errSize, here, "is not a string");
            goto done;
        }
        if (item->strVal[0] == ':') {
            if (item->strVal[1] == '\0' || FindLabel(labels, labelCount, item->strVal + 1, &at)) {
                snprintf(here, sizeof(here), "%s, data[%zu] \"%s\"", where, i, item->strVal);
                SetErr(err, errSize, here, (item->strVal[1] == '\0') ? "is a label without a name" : "is a label the song already has");
                goto done;
            }
            labels[labelCount].name = item->strVal + 1;
            labels[labelCount++].at = length;
            continue;
        }
        Split(item->strVal, &line);
        n = Encode(&line, scratch, &jump, &jumpAt);
        if (n == 0) {
            snprintf(here, sizeof(here), "%s, data[%zu] \"%s\"", where, i, item->strVal);
            SetErr(err, errSize, here, "is not a command of the sequencer (see sound_store.h)");
            goto done;
        }
        length += n;
    }
    at = 0;
    song->data = (u8 *)calloc(length + 16, 1); /* ends in FINE whatever the file says */
    song->dataSize = length + 16;
    song->header = (struct MP2KSongHeader *)calloc(1, sizeof(struct MP2KSongHeader) + sizeof(u8 *) * (size_t)trackCount);
    if (song->data == NULL || song->header == NULL) {
        SetErr(err, errSize, where, "out of memory");
        goto done;
    }
    memset(song->data + length, 0xB1, 16);
    for (size_t i = 0; i < data->count; i++) {
        const JsonValue *item = data->items[i];
        Line line;
        const char *jump;
        size_t jumpAt = 0, n, target;
        if (item->strVal[0] == ':') {
            continue;
        }
        Split(item->strVal, &line);
        n = Encode(&line, song->data + at, &jump, &jumpAt);
        if (jump != NULL) {
            u8 *address;
            if (!FindLabel(labels, labelCount, jump, &target)) {
                snprintf(here, sizeof(here), "%s, data[%zu] \"%s\"", where, i, item->strVal);
                SetErr(err, errSize, here, "jumps to a label the song does not have");
                goto done;
            }
            address = song->data + target; /* the sequencer reads a jump's address as a pointer */
            memcpy(song->data + at + jumpAt, &address, sizeof(address));
        }
        at += n;
    }
    song->header->trackCount = (u8)trackCount;
    song->header->blockCount = (u8)Json_GetInt(root, "block_count", 0);
    song->header->priority = (u8)Json_GetInt(root, "priority", 0);
    song->header->reverb = (u8)Json_GetInt(root, "reverb", 0);
    song->header->voicegroup = (song->voices != NULL) ? song->voices : &sVoices[(int)voices->numVal];
    for (int t = 0; t < trackCount; t++) {
        const JsonValue *name = tracks->items[t];
        size_t target;
        if (name->type != JSON_STRING || !FindLabel(labels, labelCount, name->strVal, &target)) {
            snprintf(here, sizeof(here), "%s, tracks[%d]", where, t);
            SetErr(err, errSize, here, "names a label the song does not have");
            goto done;
        }
        song->header->part[t] = song->data + target;
    }
    song->bytes += song->dataSize + sizeof(struct MP2KSongHeader) + sizeof(u8 *) * (size_t)trackCount;
    if (song->bytes > budget) {
        char why[200];
        snprintf(why, sizeof(why), "too large: the song needs %llu bytes, %llu are left", (unsigned long long)song->bytes,
                 (unsigned long long)budget);
        SetErr(err, errSize, where, why);
        goto done;
    }
    ok = TRUE;
done:
    free(labels);
    if (!ok) {
        SoundStore_FreeSong(song);
        return NULL;
    }
    return song;
}

struct MP2KSongHeader *SoundStore_SongHeader(const SoundStoreSong *song) { return (song != NULL) ? song->header : NULL; }

size_t SoundStore_SongBytes(const SoundStoreSong *song) { return (song != NULL) ? song->bytes : 0; }

int SoundStore_SongSampleCount(const SoundStoreSong *song) { return (song != NULL) ? song->sampleCount : 0; }

int SoundStore_VoiceCount(void) { return sVoiceCount; }

/* A file a song of the game's names: in the sound folder. */
static u8 *ReadSoundFile(void *ctx, const char *file, size_t *size)
{
    char path[1400];
    (void)ctx;
    snprintf(path, sizeof(path), "%s/%s", sDir, file);
    return ReadWhole(path, size);
}

static bool32 LoadSong(StoreSong *song)
{
    JsonValue *root = LoadJson(song->file);
    char err[600];
    if (root == NULL) {
        return FALSE;
    }
    song->song = SoundStore_BuildSong(root, song->file, ReadSoundFile, NULL, (size_t)-1, err, sizeof(err));
    Json_Free(root);
    if (song->song == NULL) {
        return Fail(err, NULL);
    }
    song->header = song->song->header;
    return TRUE;
}

static StoreSong *FindSong(const char *file)
{
    for (int i = 0; i < sSongCount; i++) {
        if (strcmp(sSongs[i].file, file) == 0) {
            return &sSongs[i];
        }
    }
    return NULL;
}

static bool32 LoadSongTable(void)
{
    static struct MP2KPlayerState *const kInfo[NUM_MUSIC_PLAYERS] = { &gMPlayInfo_BGM, &gMPlayInfo_SE1, &gMPlayInfo_SE2, &gMPlayInfo_SE3 };
    static struct MP2KTrack *const kTracks[NUM_MUSIC_PLAYERS] = { gMPlayTrack_BGM, gMPlayTrack_SE1, gMPlayTrack_SE2, gMPlayTrack_SE3 };
    JsonValue *root = LoadJson("songs.json");
    const JsonValue *players, *songs;
    bool32 ok = TRUE;
    if (root == NULL) {
        return FALSE;
    }
    players = Json_Get(root, "players");
    songs = Json_Get(root, "songs");
    if (songs == NULL || songs->type != JSON_ARRAY || songs->count == 0 || songs->count > 0xFFFF) {
        Json_Free(root);
        return Fail("songs.json has no \"songs\" list", NULL);
    }
    for (int p = 0; p < NUM_MUSIC_PLAYERS; p++) {
        const JsonValue *row = (players != NULL && players->type == JSON_ARRAY && (size_t)p < players->count) ? players->items[p] : NULL;
        int tracks = (row != NULL) ? Json_GetInt(row, "tracks", 16) : 16;
        gMPlayTable[p].info = kInfo[p];
        gMPlayTable[p].track = kTracks[p];
        gMPlayTable[p].numTracks = (u8)((tracks < 1) ? 1 : (tracks > 16) ? 16 : tracks);
        gMPlayTable[p].unk_A = (u16)((row != NULL) ? Json_GetInt(row, "unk_a", 0) : 0);
    }
    gSongTable = (struct Song *)calloc(songs->count, sizeof(struct Song));
    sSongs = (StoreSong *)calloc(songs->count, sizeof(StoreSong));
    sAudioFiles = (StoreAudioFile *)calloc(songs->count, sizeof(StoreAudioFile));
    if (gSongTable == NULL || sSongs == NULL || sAudioFiles == NULL) {
        Json_Free(root);
        return Fail("out of memory for the song table", NULL);
    }
    for (size_t i = 0; ok && i < songs->count; i++) {
        const JsonValue *row = songs->items[i];
        const char *file = Json_GetString(row, "file", NULL);
        int player = Json_GetInt(row, "player", 0);
        gSongTable[i].header = &sEmptySong;
        gSongTable[i].ms = (u16)((player < 0 || player >= NUM_MUSIC_PLAYERS) ? 0 : player);
        gSongTable[i].me = (u16)Json_GetInt(row, "me", 0);
        if (file == NULL) {
            continue;
        }
        if (HasSuffix(file, ".json")) {
            StoreSong *song = FindSong(file); /* several numbers may share one song */
            if (song == NULL) {
                song = &sSongs[sSongCount];
                song->file = SDL_strdup(file);
                ok = LoadSong(song);
                sSongCount++;
            }
            if (ok) {
                gSongTable[i].header = song->header;
            }
        } else {
            /* a sound file in place of a song: the cue registry plays it */
            char path[1400];
            snprintf(path, sizeof(path), "%s/%s", sDir, file);
            sAudioFiles[sAudioFileCount].number = (int)i;
            sAudioFiles[sAudioFileCount].loop = Json_GetBool(row, "loop", FALSE) ? TRUE : FALSE;
            sAudioFiles[sAudioFileCount].loopStart = Json_GetNumber(row, "loop_start", -1.0);
            sAudioFiles[sAudioFileCount].loopEnd = Json_GetNumber(row, "loop_end", -1.0);
            sAudioFiles[sAudioFileCount++].path = SDL_strdup(path);
        }
    }
    gSongCount = ok ? (u16)songs->count : 0;
    Json_Free(root);
    return ok;
}

/* ---------- public ---------- */

bool32 SoundStore_Init(void)
{
    SoundStore_Shutdown();
    if (!FindDir()) {
        fprintf(stderr,
                "[SOUND] The game's sound files were not found (%s/songs.json).\n"
                "        They are made from the ROM by: python3 scripts/extract_assets.py --target sound\n",
                SOUND_DIR);
        return FALSE;
    }
    if (!LoadSamples() || !LoadVoices() || !LoadSongTable()) {
        SoundStore_Shutdown();
        return FALSE;
    }
    return TRUE;
}

void SoundStore_Shutdown(void)
{
    for (int i = 0; i < sSampleCount; i++) {
        SDL_free(sSamples[i].name);
        free(sSamples[i].wave);
    }
    for (int i = 0; i < sSongCount; i++) {
        SDL_free(sSongs[i].file);
        SoundStore_FreeSong(sSongs[i].song);
    }
    for (int i = 0; i < sAudioFileCount; i++) {
        SDL_free(sAudioFiles[i].path);
    }
    free(sSamples);
    free(sVoices);
    free(sKeySplit);
    free(sWaves);
    free(sSongs);
    free(sAudioFiles);
    free(gSongTable);
    sSamples = NULL;
    sVoices = NULL;
    sKeySplit = NULL;
    sWaves = NULL;
    sSongs = NULL;
    sAudioFiles = NULL;
    gSongTable = NULL;
    sSampleCount = sVoiceCount = sKeySplitSize = sWaveCount = sSongCount = sAudioFileCount = 0;
    gSongCount = 0;
}

int SoundStore_SampleCount(void) { return sSampleCount; }

const char *SoundStore_SampleName(int index) { return (index >= 0 && index < sSampleCount) ? sSamples[index].name : NULL; }

struct WaveData *SoundStore_Sample(int index) { return (index >= 0 && index < sSampleCount) ? sSamples[index].wave : NULL; }

int SoundStore_SampleIndex(const struct WaveData *wave)
{
    for (int i = 0; i < sSampleCount; i++) {
        if (sSamples[i].wave == wave) {
            return i;
        }
    }
    return -1;
}

int SoundStore_AudioFileCount(void) { return sAudioFileCount; }

bool32 SoundStore_AudioFile(int index, int *number, const char **path, bool32 *loop, double *loopStart, double *loopEnd)
{
    if (index < 0 || index >= sAudioFileCount) {
        return FALSE;
    }
    *number = sAudioFiles[index].number;
    *path = sAudioFiles[index].path;
    if (loop != NULL) {
        *loop = sAudioFiles[index].loop;
        *loopStart = sAudioFiles[index].loopStart;
        *loopEnd = sAudioFiles[index].loopEnd;
    }
    return TRUE;
}
