#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vorbis/vorbisenc.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/c_extractor_sprites.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"

#define AUDIO_MANIFEST_VERSION 4
#define AUDIO_MANIFEST_FILE    ".audio_manifest"
#define EXPECTED_ACTIVE_CUES   309

static const char *const kPlayerNames[4] = { "bgm", "se1", "se2", "se3" };

static void EnsureParentDir(const char *filePath)
{
    char dir[1536];
    char *slash;
    snprintf(dir, sizeof(dir), "%s", filePath);
    slash = strrchr(dir, '/');
    if (slash != NULL && slash != dir) {
        *slash = '\0';
        Platform_EnsureDir(dir);
    }
}

typedef struct {
    char *name;
    bool32 isDir;
} DirEntryCopy;

typedef struct {
    DirEntryCopy *items;
    size_t count;
    size_t cap;
} DirEntryList;

static void CollectDirEntry(const char *name, bool32 isDir, void *user)
{
    DirEntryList *list = (DirEntryList *)user;
    size_t len;
    char *copy;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return;
    }
    if (list->count == list->cap) {
        size_t nextCap = list->cap ? list->cap * 2 : 32;
        DirEntryCopy *grown = (DirEntryCopy *)realloc(list->items, nextCap * sizeof(*grown));
        if (grown == NULL) {
            return;
        }
        list->items = grown;
        list->cap = nextCap;
    }
    len = strlen(name) + 1;
    copy = (char *)malloc(len);
    if (copy == NULL) {
        return;
    }
    memcpy(copy, name, len);
    list->items[list->count].name = copy;
    list->items[list->count].isDir = isDir;
    list->count++;
}

static void PurgeDirContents(const char *dirPath)
{
    DirEntryList list;
    if (!Platform_IsRealDir(dirPath)) {
        return;
    }
    memset(&list, 0, sizeof(list));
    Platform_ListDir(dirPath, CollectDirEntry, &list);
    for (size_t i = 0; i < list.count; i++) {
        char child[1536];
        snprintf(child, sizeof(child), "%s/%s", dirPath, list.items[i].name);
        if (list.items[i].isDir && Platform_IsRealDir(child)) {
            PurgeDirContents(child);
            Platform_RemoveEmptyDir(child);
        } else {
            Platform_RemoveFile(child);
        }
        free(list.items[i].name);
    }
    free(list.items);
}

/* ---------- data/lua -> vanilla/ incremental sync ---------- */

typedef struct {
    const char *srcDir;
    const char *dstDir;
    bool32 ok;
} SyncCtx;

static void SyncDirCallback(const char *name, bool32 isDir, void *user)
{
    SyncCtx *ctx = (SyncCtx *)user;
    char srcPath[1536];
    char dstPath[1536];

    if (name[0] == '.') {
        return;
    }
    snprintf(srcPath, sizeof(srcPath), "%s/%s", ctx->srcDir, name);
    snprintf(dstPath, sizeof(dstPath), "%s/%s", ctx->dstDir, name);

    if (isDir) {
        SyncCtx child;
        if (!Platform_EnsureDir(dstPath)) {
            ctx->ok = FALSE;
            return;
        }
        child.srcDir = srcPath;
        child.dstDir = dstPath;
        child.ok = TRUE;
        if (!Platform_ListDir(srcPath, SyncDirCallback, &child) || !child.ok) {
            ctx->ok = FALSE;
        }
    } else if (Platform_FileIsNewer(srcPath, dstPath)) {
        if (!Platform_CopyFile(srcPath, dstPath)) {
            fprintf(stderr, "[EXTRACTOR] Failed to copy '%s' -> '%s'\n", srcPath, dstPath);
            ctx->ok = FALSE;
        }
    }
}

static bool32 FindDataLuaDir(char *out, size_t outSize)
{
    char exeDir[1024];
    char probe[1280];

    if (Platform_FileExists("data/lua/characters/sonic.lua")) {
        snprintf(out, outSize, "data/lua");
        return TRUE;
    }
    if (Platform_GetExeDir(exeDir, sizeof(exeDir))) {
        snprintf(out, outSize, "%s/data/lua", exeDir);
        snprintf(probe, sizeof(probe), "%s/characters/sonic.lua", out);
        if (Platform_FileExists(probe)) {
            return TRUE;
        }
        snprintf(out, outSize, "%s/../../../data/lua", exeDir);
        snprintf(probe, sizeof(probe), "%s/characters/sonic.lua", out);
        if (Platform_FileExists(probe)) {
            return TRUE;
        }
    }
    return FALSE;
}

static bool32 SyncDataLuaToVanilla(const char *vanillaDir)
{
    char dataLuaDir[1280];
    SyncCtx ctx;

    if (!FindDataLuaDir(dataLuaDir, sizeof(dataLuaDir))) {
        return TRUE; /* Packaged release without separate data/lua/ tree */
    }
    ctx.srcDir = dataLuaDir;
    ctx.dstDir = vanillaDir;
    ctx.ok = TRUE;
    if (!Platform_ListDir(dataLuaDir, SyncDirCallback, &ctx)) {
        return FALSE;
    }
    return ctx.ok;
}

/* ---------- WAV / Ogg Vorbis writers ---------- */

static void PutLe16(u8 *dst, u16 v)
{
    dst[0] = (u8)(v & 0xFFU);
    dst[1] = (u8)((v >> 8) & 0xFFU);
}

static void PutLe32(u8 *dst, u32 v)
{
    dst[0] = (u8)(v & 0xFFU);
    dst[1] = (u8)((v >> 8) & 0xFFU);
    dst[2] = (u8)((v >> 16) & 0xFFU);
    dst[3] = (u8)((v >> 24) & 0xFFU);
}

static bool32 WriteWavFile(const char *path, const float *pcm, u32 totalFrames)
{
    FILE *fp;
    u8 hdr[44];
    u32 dataBytes = totalFrames * 4U;
    s16 buf[16384];
    u32 pos = 0;

    EnsureParentDir(path);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }

    memcpy(hdr + 0, "RIFF", 4);
    PutLe32(hdr + 4, 36U + dataBytes);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    PutLe32(hdr + 16, 16U);
    PutLe16(hdr + 20, 1U); /* PCM */
    PutLe16(hdr + 22, 2U); /* stereo */
    PutLe32(hdr + 24, C_EXTRACTOR_SAMPLE_RATE);
    PutLe32(hdr + 28, C_EXTRACTOR_SAMPLE_RATE * 4U);
    PutLe16(hdr + 32, 4U);  /* block align */
    PutLe16(hdr + 34, 16U); /* bits per sample */
    memcpy(hdr + 36, "data", 4);
    PutLe32(hdr + 40, dataBytes);

    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return FALSE;
    }

    while (pos < totalFrames) {
        u32 chunk = totalFrames - pos;
        const float *src = pcm + (size_t)pos * 2U;
        if (chunk > 8192U) {
            chunk = 8192U;
        }
        for (u32 i = 0; i < chunk * 2U; i++) {
            float x = src[i] * 32767.0f;
            int s = (int)(x + (x >= 0.0f ? 0.5f : -0.5f));
            if (s > 32767) {
                s = 32767;
            } else if (s < -32768) {
                s = -32768;
            }
            buf[i] = (s16)s;
        }
        if (fwrite(buf, sizeof(s16), (size_t)chunk * 2U, fp) != (size_t)chunk * 2U) {
            fclose(fp);
            return FALSE;
        }
        pos += chunk;
    }

    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

static bool32 DrainVorbisPages(ogg_stream_state *os, vorbis_dsp_state *vd, vorbis_block *vb, FILE *fp, int *eos)
{
    ogg_packet op;
    ogg_page og;
    while (vorbis_analysis_blockout(vd, vb) == 1) {
        vorbis_analysis(vb, &op);
        ogg_stream_packetin(os, &op);
        while (!(*eos)) {
            if (ogg_stream_pageout(os, &og) == 0) {
                break;
            }
            if (fwrite(og.header, 1, (size_t)og.header_len, fp) != (size_t)og.header_len
                || fwrite(og.body, 1, (size_t)og.body_len, fp) != (size_t)og.body_len) {
                return FALSE;
            }
            if (ogg_page_eos(&og)) {
                *eos = 1;
            }
        }
    }
    return TRUE;
}

static bool32 WriteOggFile(const char *path, const float *pcm, u32 totalFrames, u32 serialSeed)
{
    FILE *fp;
    ogg_stream_state os;
    ogg_page og;
    ogg_packet header, headerComm, headerCode;
    vorbis_info vi;
    vorbis_comment vc;
    vorbis_dsp_state vd;
    vorbis_block vb;
    u32 pos = 0;
    int eos = 0;
    bool32 ok = TRUE;

    EnsureParentDir(path);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }

    vorbis_info_init(&vi);
    if (vorbis_encode_init_vbr(&vi, 2, (long)C_EXTRACTOR_SAMPLE_RATE, 0.9f) != 0) {
        vorbis_info_clear(&vi);
        fclose(fp);
        return FALSE;
    }

    vorbis_comment_init(&vc);
    vorbis_comment_add_tag(&vc, "ENCODER", "sa3mac");
    vorbis_analysis_init(&vd, &vi);
    vorbis_block_init(&vd, &vb);
    ogg_stream_init(&os, (int)(0x53413300U ^ serialSeed));

    vorbis_analysis_headerout(&vd, &vc, &header, &headerComm, &headerCode);
    ogg_stream_packetin(&os, &header);
    ogg_stream_packetin(&os, &headerComm);
    ogg_stream_packetin(&os, &headerCode);
    while (ogg_stream_flush(&os, &og) != 0) {
        if (fwrite(og.header, 1, (size_t)og.header_len, fp) != (size_t)og.header_len
            || fwrite(og.body, 1, (size_t)og.body_len, fp) != (size_t)og.body_len) {
            ok = FALSE;
            break;
        }
    }

    while (ok && pos < totalFrames) {
        u32 chunk = totalFrames - pos;
        float **buf;
        if (chunk > 4096U) {
            chunk = 4096U;
        }
        buf = vorbis_analysis_buffer(&vd, (int)chunk);
        for (u32 i = 0; i < chunk; i++) {
            float l = pcm[(size_t)(pos + i) * 2U];
            float r = pcm[(size_t)(pos + i) * 2U + 1U];
            buf[0][i] = (l > 1.0f) ? 1.0f : (l < -1.0f) ? -1.0f : l;
            buf[1][i] = (r > 1.0f) ? 1.0f : (r < -1.0f) ? -1.0f : r;
        }
        vorbis_analysis_wrote(&vd, (int)chunk);
        if (!DrainVorbisPages(&os, &vd, &vb, fp, &eos)) {
            ok = FALSE;
            break;
        }
        pos += chunk;
    }

    if (ok) {
        vorbis_analysis_wrote(&vd, 0);
        if (!DrainVorbisPages(&os, &vd, &vb, fp, &eos)) {
            ok = FALSE;
        }
        while (ok && !eos && ogg_stream_flush(&os, &og) != 0) {
            if (fwrite(og.header, 1, (size_t)og.header_len, fp) != (size_t)og.header_len
                || fwrite(og.body, 1, (size_t)og.body_len, fp) != (size_t)og.body_len) {
                ok = FALSE;
                break;
            }
            if (ogg_page_eos(&og)) {
                eos = 1;
            }
        }
    }

    ogg_stream_clear(&os);
    vorbis_block_clear(&vb);
    vorbis_dsp_clear(&vd);
    vorbis_comment_clear(&vc);
    vorbis_info_clear(&vi);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

/* ---------- Cue naming & Lua metadata ---------- */

static const ModAudioRomName *FindPrimaryRomName(u16 songId)
{
    for (int i = 0; i < gModAudioRomNameCount; i++) {
        if (gModAudioRomNames[i].number == songId && !gModAudioRomNames[i].alias) {
            return &gModAudioRomNames[i];
        }
    }
    return NULL;
}

static const char *BusNameForGroup(char group, u8 player)
{
    switch (group) {
        case 'm': return "music";
        case 'j': return "jingle";
        case 'v': return "voice";
        case 's': return "sfx";
        default: return (player == 0) ? "music" : "sfx";
    }
}

static void CueIdToRelPath(const char *cueId, char *out, size_t outSize)
{
    size_t i = 0;
    for (; cueId[i] != '\0' && i + 1 < outSize; i++) {
        out[i] = (cueId[i] == '.') ? '/' : cueId[i];
    }
    out[i] = '\0';
}

static bool32 WriteCueLuaFile(const char *luaPath, const char *audioRelPath, bool32 stream, const char *bus, const char *player,
                              const char *speedUp, bool32 loops, u32 loopStartSamples, u32 loopEndSamples)
{
    FILE *fp;
    EnsureParentDir(luaPath);
    fp = fopen(luaPath, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", luaPath);
        return FALSE;
    }
    fprintf(fp,
            "return {\n"
            "    file = \"%s\",\n"
            "    stream = %s,\n"
            "    bus = \"%s\",\n"
            "    player = \"%s\",\n",
            audioRelPath, stream ? "true" : "false", bus, player);
    if (speedUp != NULL) {
        fprintf(fp, "    speed_up = \"%s\",\n", speedUp);
    }
    if (loops) {
        fprintf(fp,
                "    loop = true,\n"
                "    loop_start_samples = %u,\n"
                "    loop_end_samples = %u,\n"
                "}\n",
                (unsigned)loopStartSamples, (unsigned)loopEndSamples);
    } else {
        fprintf(fp,
                "    loop = false,\n"
                "}\n");
    }
    if (fclose(fp) != 0) {
        return FALSE;
    }
    return TRUE;
}

/* ---------- Manifest & Public API ---------- */

bool32 CExtractor_NeedsAudioExtract(void)
{
    char vanillaDir[1024];
    char manifestPath[1280];
    char sampleCuePath[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    int cues = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, AUDIO_MANIFEST_FILE);
    if (!Platform_FileExists(manifestPath)) {
        return TRUE;
    }
    snprintf(sampleCuePath, sizeof(sampleCuePath), "%s/cues/mus/route_99/act_1.lua", vanillaDir);
    if (!Platform_FileExists(sampleCuePath)) {
        return TRUE;
    }

    fp = fopen(manifestPath, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (sscanf(line, "cues=%d", &val) == 1) {
            cues = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == AUDIO_MANIFEST_VERSION && cues == EXPECTED_ACTIVE_CUES && hasRomCode) ? FALSE : TRUE;
}

static bool32 WriteManifest(const char *vanillaDir, int activeCount)
{
    char manifestPath[1280];
    FILE *fp;

    snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, AUDIO_MANIFEST_FILE);
    fp = fopen(manifestPath, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp, "version=%d\nrom_title=SONIC ADVANC\nrom_code=B3SP\ncues=%d\n", AUDIO_MANIFEST_VERSION, activeCount);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u16 songIds[C_EXTRACTOR_NUM_SONGS];
    u8 activeFlags[C_EXTRACTOR_NUM_SONGS];
    u8 failedFlags[C_EXTRACTOR_NUM_SONGS];
} ExtractParallelCtx;

static void ExtractCueWorker(u32 jobIdx, void *user)
{
    ExtractParallelCtx *ctx = (ExtractParallelCtx *)user;
    u16 id = ctx->songIds[jobIdx];
    CExtractorRenderedCue cue;
    const ModAudioRomName *meta;
    char fallbackName[32];
    const char *cueId;
    const char *busName;
    const char *playerName;
    char relPath[256];
    char audioRel[300];
    char audioFull[1536];
    char luaFull[1536];
    bool32 ok;

    if (!CExtractorSynth_RenderCue(ctx->rom, ctx->romSize, id, &cue)) {
        fprintf(stderr, "[EXTRACTOR] Failed to render song %u\n", (unsigned)id);
        ctx->failedFlags[jobIdx] = 1;
        return;
    }
    if (!cue.active) {
        return;
    }

    meta = FindPrimaryRomName(id);
    if (meta != NULL) {
        cueId = meta->name;
        busName = BusNameForGroup(meta->group, cue.player);
    } else {
        snprintf(fallbackName, sizeof(fallbackName), "unnamed.cue_%03u", (unsigned)id);
        cueId = fallbackName;
        busName = BusNameForGroup('\0', cue.player);
    }
    playerName = kPlayerNames[cue.player & 3U];
    CueIdToRelPath(cueId, relPath, sizeof(relPath));

    {
        bool32 isLong = (cue.totalFrames > C_EXTRACTOR_SAMPLE_RATE * 5U) ? TRUE : FALSE;
        bool32 useOgg = (cue.loops || cue.player == 0 || isLong) ? TRUE : FALSE;
        bool32 useStream = (cue.player == 0 || isLong) ? TRUE : FALSE;
        const char *speedUp = (cue.player == 0) ? "stretch" : NULL;

        if (useOgg) {
            snprintf(audioRel, sizeof(audioRel), "cues/%s.ogg", relPath);
            snprintf(audioFull, sizeof(audioFull), "%s/%s", ctx->vanillaDir, audioRel);
            ok = WriteOggFile(audioFull, cue.pcm, cue.totalFrames, (u32)id);
        } else {
            snprintf(audioRel, sizeof(audioRel), "cues/%s.wav", relPath);
            snprintf(audioFull, sizeof(audioFull), "%s/%s", ctx->vanillaDir, audioRel);
            ok = WriteWavFile(audioFull, cue.pcm, cue.totalFrames);
        }
        free(cue.pcm);
        if (!ok) {
            ctx->failedFlags[jobIdx] = 1;
            return;
        }

        snprintf(luaFull, sizeof(luaFull), "%s/cues/%s.lua", ctx->vanillaDir, relPath);
        if (!WriteCueLuaFile(luaFull, audioRel, useStream, busName, playerName, speedUp, cue.loops, cue.loopStartSamples, cue.loopEndSamples)) {
            ctx->failedFlags[jobIdx] = 1;
            return;
        }
    }
    ctx->activeFlags[jobIdx] = 1;
}

bool32 CExtractor_EnsureVanilla(bool32 forceReextract)
{
    char vanillaDir[1024];
    bool32 weLoadedRom = FALSE;
    const u8 *rom;
    size_t romSize;
    bool32 needsAudio;
    bool32 needsBg;
    bool32 needsStage;
    bool32 needsMisc;
    bool32 needsTables;
    bool32 needsPalettes;
    bool32 needsSprites;
    bool32 ok = TRUE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    if (!Platform_EnsureDir(vanillaDir)) {
        fprintf(stderr, "[EXTRACTOR] Failed to create vanilla folder '%s'\n", vanillaDir);
        return FALSE;
    }

    if (!SyncDataLuaToVanilla(vanillaDir)) {
        fprintf(stderr, "[EXTRACTOR] Warning: failed to sync data/lua into '%s'\n", vanillaDir);
    }

    needsAudio = forceReextract || CExtractor_NeedsAudioExtract();
    needsBg = forceReextract || CExtractor_NeedsBgExtract();
    needsStage = forceReextract || CExtractor_NeedsStageExtract();
    needsMisc = forceReextract || CExtractor_NeedsMiscExtract();
    needsTables = forceReextract || CExtractor_NeedsTablesExtract();
    needsPalettes = forceReextract || CExtractor_NeedsPalettesExtract();
    needsSprites = forceReextract || CExtractor_NeedsSpritesExtract();
    if (!needsAudio && !needsBg && !needsStage && !needsMisc && !needsTables && !needsPalettes && !needsSprites) {
        return TRUE;
    }

    if (forceReextract) {
        char manifestPath[1280];
        snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, AUDIO_MANIFEST_FILE);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.bg_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.stage_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.misc_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.tables_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.palettes_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
        snprintf(manifestPath, sizeof(manifestPath), "%s/.sprites_manifest", vanillaDir);
        Platform_RemoveFile(manifestPath);
    }

    if (!RomLoader_IsLoaded()) {
        if (!RomLoader_EnsureLoaded()) {
            return FALSE;
        }
        weLoadedRom = TRUE;
    }

    rom = RomLoader_GetData();
    romSize = RomLoader_GetSize();
    if (rom == NULL || romSize == 0) {
        if (weLoadedRom) {
            RomLoader_Shutdown();
        }
        return FALSE;
    }

    if (needsAudio) {
        int activeCount = 0;
        ExtractParallelCtx *ctx;
        u32 jobCount = 0;
        char cuesDir[1280];

        fprintf(stderr, "[EXTRACTOR] Extracting vanilla audio from ROM into '%s/cues/'...\n", vanillaDir);

        snprintf(cuesDir, sizeof(cuesDir), "%s/cues", vanillaDir);
        PurgeDirContents(cuesDir);

        CExtractorSynth_Init();

        ctx = (ExtractParallelCtx *)calloc(1, sizeof(ExtractParallelCtx));
        if (ctx == NULL) {
            ok = FALSE;
        } else {
            ctx->rom = rom;
            ctx->romSize = romSize;
            ctx->vanillaDir = vanillaDir;

            /* Schedule longest cues first (music in descending ID order so the longest
             * ending/staff-roll/stage cues start at t=0, then jingles, then SFX/other)
             * so short cues pack into the tail with minimal straggler wait. */
            for (int id = (int)C_EXTRACTOR_NUM_SONGS - 1; id >= 0; id--) {
                const ModAudioRomName *meta = FindPrimaryRomName((u16)id);
                if (meta != NULL && meta->group == 'm') {
                    ctx->songIds[jobCount++] = (u16)id;
                }
            }
            for (u16 id = 0; id < C_EXTRACTOR_NUM_SONGS; id++) {
                const ModAudioRomName *meta = FindPrimaryRomName(id);
                if (meta != NULL && meta->group == 'j') {
                    ctx->songIds[jobCount++] = id;
                }
            }
            for (u16 id = 0; id < C_EXTRACTOR_NUM_SONGS; id++) {
                const ModAudioRomName *meta = FindPrimaryRomName(id);
                if (meta == NULL || (meta->group != 'm' && meta->group != 'j')) {
                    ctx->songIds[jobCount++] = id;
                }
            }

            Platform_RunParallel(jobCount, ExtractCueWorker, ctx);

            for (u32 i = 0; i < jobCount; i++) {
                if (ctx->failedFlags[i]) {
                    ok = FALSE;
                }
                if (ctx->activeFlags[i]) {
                    activeCount++;
                }
            }
            free(ctx);

            if (ok) {
                ok = WriteManifest(vanillaDir, activeCount);
                fprintf(stderr, "[EXTRACTOR] Extracted %d vanilla audio cues into '%s/cues/'\n", activeCount, vanillaDir);
            }
        }
    }

    if (ok && needsBg) {
        ok = CExtractorBg_ExtractAll(rom, romSize, vanillaDir);
    }

    if (ok && needsStage) {
        ok = CExtractorStage_ExtractAll(rom, romSize, vanillaDir);
    }

    if (ok && needsMisc) {
        ok = CExtractorMisc_ExtractAll(rom, romSize, vanillaDir);
    }

    if (ok && needsTables) {
        ok = CExtractorTables_ExtractAll(rom, romSize, vanillaDir);
    }

    if (ok && needsPalettes) {
        ok = CExtractorPalettes_ExtractAll(rom, romSize, vanillaDir);
    }

    if (ok && needsSprites) {
        ok = CExtractorSprites_ExtractAll(rom, romSize, vanillaDir);
    }

    if (weLoadedRom) {
        RomLoader_Shutdown();
    }
    return ok;
}
