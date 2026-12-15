#ifndef GUARD_PLATFORM_SHARED_C_EXTRACTOR_H
#define GUARD_PLATFORM_SHARED_C_EXTRACTOR_H

#include <stddef.h>

#include "gba/types.h"

#define C_EXTRACTOR_SAMPLE_RATE 48000U
#define C_EXTRACTOR_NUM_SONGS   829U

/* Ensures <vanilla>/ exists with synced data/lua/, extracted audio cues, and
 * extracted stage foregrounds, stage background pictures, and menu/cutscene tilemaps.
 * When forceReextract is TRUE or manifests are missing/outdated, loads baserom_sa3.gba
 * via RomLoader and extracts missing assets into <vanilla>/. */
bool32 CExtractor_EnsureVanilla(bool32 forceReextract);

/* TRUE if <vanilla>/.audio_manifest is missing or out of date. */
bool32 CExtractor_NeedsAudioExtract(void);

/* TRUE if <vanilla>/.bg_manifest is missing or out of date. */
bool32 CExtractor_NeedsBgExtract(void);

/* TRUE if <vanilla>/.stage_manifest is missing or out of date. */
bool32 CExtractor_NeedsStageExtract(void);

/* TRUE if <vanilla>/.misc_manifest is missing or out of date. */
bool32 CExtractor_NeedsMiscExtract(void);

/* TRUE if <vanilla>/.tables_manifest is missing or out of date. */
bool32 CExtractor_NeedsTablesExtract(void);

/* Extracts all stage foregrounds, stage background picture layers, menu/title/cutscene
 * tilemaps, GB Player map, and tilemaps/index.lua from raw ROM bytes into <vanillaDir>.
 * Parallelized via Platform_RunParallel. Returns TRUE on success. */
bool32 CExtractorBg_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

/* Extracts all 48 stage entity/ring placement files (stages/<name>/entities.tmj) and
 * stages/contents.lua from raw ROM bytes into <vanillaDir>. Parallelized via
 * Platform_RunParallel. Returns TRUE on success. */
bool32 CExtractorStage_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

/* Extracts GB Player gfx/pal, debug ASCII, LZ77-decompressed demos, special stage
 * courses/HUD, bonus capsule, player tile info, and char select palettes into <vanillaDir>.
 * Parallelized via Platform_RunParallel. Returns TRUE on success. */
bool32 CExtractorMisc_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

/* Extracts all 16 remaining game table/text Lua files (under tables/ and tables/notifications/)
 * and 6 palettes into <vanillaDir>. Parallelized via Platform_RunParallel. */
bool32 CExtractorTables_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

/* Output of rendering a single ROM song ID in c_extractor_synth.c. */
typedef struct {
    bool32 active;            /* FALSE when song header has 0 tracks (empty slot) */
    u8 player;                /* 0..3 from ROM song table (bgm, se1, se2, se3) */
    bool32 loops;             /* TRUE if song contains an infinite loop (GOTO / REPT 0) */
    u32 loopStartSamples;     /* [loopStartSamples, loopEndSamples) in 48 kHz frames */
    u32 loopEndSamples;
    float *pcm;               /* malloc'd interleaved stereo float at 48 kHz; caller frees */
    u32 totalFrames;          /* number of stereo sample frames in pcm */
} CExtractorRenderedCue;

/* Initializes shared read-only synth lookup tables. Must be called once on the
 * main thread before invoking CExtractorSynth_RenderCue from worker threads. */
void CExtractorSynth_Init(void);

/* Renders one ROM song ID from raw ROM bytes using the unsmoothed GBA MP2K+CGB
 * synthesizer. Returns FALSE on allocation/ROM bounds failure. */
bool32 CExtractorSynth_RenderCue(const u8 *rom, size_t romSize, u16 songId, CExtractorRenderedCue *out);

#endif // GUARD_PLATFORM_SHARED_C_EXTRACTOR_H
