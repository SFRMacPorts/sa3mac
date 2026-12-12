#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#if PLATFORM_SDL
#include <SDL.h>
#endif
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"

#define SA3_HEADER_TITLE_OFFSET 0xA0
#define SA3_HEADER_TITLE_LEN    12
#define SA3_HEADER_CODE_OFFSET  0xAC
#define SA3_HEADER_CODE_LEN     4

static u8 *sRomData = NULL;
static size_t sRomSize = 0;

static bool32 FileExistsReadable(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp != NULL) {
        fclose(fp);
        return TRUE;
    }
    return FALSE;
}

static const char *ResolveRomPath(int argc, char **argv, char *fallbackBuf, size_t fallbackBufSize, bool32 *outBadCliArg)
{
    int i;
    const char *envPath;
    char prefDir[1024];

    *outBadCliArg = FALSE;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rom") == 0) {
            if ((i + 1) >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Error: '--rom' requires a non-empty file path.\n");
                *outBadCliArg = TRUE;
                return NULL;
            }
            return argv[i + 1];
        }
        if (strncmp(argv[i], "--rom=", 6) == 0) {
            if (argv[i][6] == '\0') {
                fprintf(stderr, "Error: '--rom=' requires a non-empty file path.\n");
                *outBadCliArg = TRUE;
                return NULL;
            }
            return argv[i] + 6;
        }
    }

    envPath = getenv("SA3_ROM_PATH");
    if (envPath != NULL && envPath[0] != '\0') {
        return envPath;
    }

    if (FileExistsReadable("baserom_sa3.gba")) {
        return "baserom_sa3.gba";
    }

#if PLATFORM_SDL
    {
        char *basePath = SDL_GetBasePath();
        if (basePath != NULL) {
            snprintf(fallbackBuf, fallbackBufSize, "%sbaserom_sa3.gba", basePath);
            if (FileExistsReadable(fallbackBuf)) {
                SDL_free(basePath);
                return fallbackBuf;
            }
            snprintf(fallbackBuf, fallbackBufSize, "%s../../../baserom_sa3.gba", basePath);
            SDL_free(basePath);
            if (FileExistsReadable(fallbackBuf)) {
                return fallbackBuf;
            }
        }
    }
#endif

    Platform_GetPrefDir(prefDir, sizeof(prefDir), FALSE);
    snprintf(fallbackBuf, fallbackBufSize, "%sbaserom_sa3.gba", prefDir);
    if (FileExistsReadable(fallbackBuf)) {
        return fallbackBuf;
    }

    return "baserom_sa3.gba";
}

static void ShowRomErrorDialog(const char *title, const char *msg)
{
#if PLATFORM_SDL
    const char *headlessEnv = getenv("HEADLESS");
    if (headlessEnv == NULL || strcmp(headlessEnv, "true") != 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, msg, NULL);
    }
#else
    (void)title;
    (void)msg;
#endif
}

bool32 RomLoader_Init(int argc, char **argv)
{
    bool32 badCliArg = FALSE;
    char fallbackBuf[1088];
    const char *romPath;
    FILE *fp;
    long fileSizeLong;
    size_t bytesRead;
    u8 *buf;

    RomLoader_Shutdown();

    romPath = ResolveRomPath(argc, argv, fallbackBuf, sizeof(fallbackBuf), &badCliArg);
    if (badCliArg) {
        return FALSE;
    }

    fp = fopen(romPath, "rb");
    if (fp == NULL) {
        char prefDir[1024];
        char msgBuf[1400];
        Platform_GetPrefDir(prefDir, sizeof(prefDir), FALSE);
        Platform_EnsureDir(prefDir);
        snprintf(msgBuf, sizeof(msgBuf),
                 "Could not open Sonic Advance 3 ROM at '%s' (%s).\n\n"
                 "Please place a legally dumped Sonic Advance 3 (Europe) ROM matching sa3.sha1 at:\n"
                 "  %sbaserom_sa3.gba\n\n"
                 "Or pass '--rom <path>' / set 'SA3_ROM_PATH'.",
                 romPath, strerror(errno), prefDir);
        fprintf(stderr, "Error: %s\n", msgBuf);
        ShowRomErrorDialog("Sonic Advance 3 - ROM Required", msgBuf);
        return FALSE;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fprintf(stderr, "Error: Failed to seek ROM file '%s'.\n", romPath);
        fclose(fp);
        return FALSE;
    }

    fileSizeLong = ftell(fp);
    if (fileSizeLong < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Error: Failed to determine size of ROM file '%s'.\n", romPath);
        fclose(fp);
        return FALSE;
    }

    if ((size_t)fileSizeLong != SA3_ROM_SIZE_BYTES) {
        char errBuf[512];
        snprintf(errBuf, sizeof(errBuf),
                 "Invalid ROM size for '%s': expected %u bytes (16 MiB matching sa3.sha1), got %ld bytes.", romPath,
                 (unsigned)SA3_ROM_SIZE_BYTES, fileSizeLong);
        fprintf(stderr, "Error: %s\n", errBuf);
        ShowRomErrorDialog("Sonic Advance 3 - Invalid ROM", errBuf);
        fclose(fp);
        return FALSE;
    }

    buf = (u8 *)malloc(SA3_ROM_SIZE_BYTES);
    if (buf == NULL) {
        fprintf(stderr, "Error: Out of memory allocating %u bytes for ROM '%s'.\n",
                (unsigned)SA3_ROM_SIZE_BYTES, romPath);
        fclose(fp);
        return FALSE;
    }

    bytesRead = fread(buf, 1, SA3_ROM_SIZE_BYTES, fp);
    fclose(fp);
    if (bytesRead != SA3_ROM_SIZE_BYTES) {
        char errBuf[512];
        snprintf(errBuf, sizeof(errBuf), "Short read on ROM file '%s' (%zu of %u bytes read).", romPath, bytesRead,
                 (unsigned)SA3_ROM_SIZE_BYTES);
        fprintf(stderr, "Error: %s\n", errBuf);
        ShowRomErrorDialog("Sonic Advance 3 - Invalid ROM", errBuf);
        free(buf);
        return FALSE;
    }

    if (memcmp(buf + SA3_HEADER_TITLE_OFFSET, "SONIC ADVANC", SA3_HEADER_TITLE_LEN) != 0
        || memcmp(buf + SA3_HEADER_CODE_OFFSET, "B3SP", SA3_HEADER_CODE_LEN) != 0) {
        char errBuf[512];
        snprintf(errBuf, sizeof(errBuf),
                 "ROM header mismatch in '%s'.\n\n"
                 "Expected GBA title 'SONIC ADVANC' and game code 'B3SP' (Sonic Advance 3 Europe, sa3.sha1).",
                 romPath);
        fprintf(stderr, "Error: %s\n", errBuf);
        ShowRomErrorDialog("Sonic Advance 3 - Invalid ROM", errBuf);
        free(buf);
        return FALSE;
    }

    sRomData = buf;
    sRomSize = SA3_ROM_SIZE_BYTES;
    return TRUE;
}

void RomLoader_Shutdown(void)
{
    free(sRomData);
    sRomData = NULL;
    sRomSize = 0;
}

const u8 *RomLoader_GetData(void)
{
    return sRomData;
}

size_t RomLoader_GetSize(void)
{
    return sRomSize;
}

const void *RomLoader_OffsetToPtr(u32 gbaAddrOrOffset)
{
    u32 offset;

    if (sRomData == NULL) {
        return NULL;
    }

    if (gbaAddrOrOffset >= SA3_GBA_ROM_BASE) {
        offset = gbaAddrOrOffset - SA3_GBA_ROM_BASE;
    } else {
        offset = gbaAddrOrOffset;
    }

    if (offset >= sRomSize) {
        return NULL;
    }

    return ModAsset_ResolveRomOffset(offset, sRomData + offset);
}
