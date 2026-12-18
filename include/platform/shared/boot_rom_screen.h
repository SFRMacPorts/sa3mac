#ifndef GUARD_PLATFORM_SHARED_BOOT_ROM_SCREEN_H
#define GUARD_PLATFORM_SHARED_BOOT_ROM_SCREEN_H

/*
 * First-Run ROM Boot Screen (Phase 8B).
 *
 * Strictly OS-agnostic C99: draws into a u16 BGR555 framebuffer using the
 * built-in 1bpp SA3 UI font (sa3_ui_assets.h / ui_draw.h), verifies the user's
 * GBA ROM header ("CHARACTER_SONIC ADVANC" / "B3SP") and SHA-1 against sa3.sha1, runs
 * CExtractor_EnsureVanilla, and frees the ROM buffer when done.
 */

#include <stddef.h>

#include "gba/types.h"

typedef enum {
    BOOT_ROM_PROMPT = 0,
    BOOT_ROM_VERIFYING,
    BOOT_ROM_EXTRACTING,
    BOOT_ROM_READY,
    BOOT_ROM_ERROR,
} BootRomState;

typedef struct {
    BootRomState state;
    int progressPct;          /* 0..100 */
    bool32 browseFocused;
    char selectedPath[1024];
    char statusText[160];
    char errorText[256];
} BootRomScreen;

/* Initializes boot screen state to BOOT_ROM_PROMPT. */
void BootRomScreen_Init(BootRomScreen *s);

/* Verifies a ROM file's size (16 MiB), GBA header ("CHARACTER_SONIC ADVANC" + "B3SP"),
 * and SHA-1 digest against sa3.sha1. Returns TRUE on match; fills errBuf on failure. */
bool32 BootRomScreen_VerifyRomFile(const char *path, char *errBuf, size_t errSize);

/* Submits a ROM path (from drag-and-drop or Platform_PickRomFile): verifies the ROM,
 * copies it to the user's pref dir if needed, runs CExtractor_EnsureVanilla, and frees
 * the ROM buffer via RomLoader_Shutdown(). Returns TRUE if state reached BOOT_ROM_READY. */
bool32 BootRomScreen_SubmitPath(BootRomScreen *s, const char *path);

/* Opens the OS file dialog via Platform_PickRomFile() and submits the chosen path.
 * Returns TRUE if a valid ROM was chosen and extracted. */
bool32 BootRomScreen_Browse(BootRomScreen *s);

/* Hit-tests a pointer coordinate (mx, my in framebuffer pixels) against the [Browse...] button. */
bool32 BootRomScreen_HitTestBrowse(int fbW, int fbH, int mx, int my);

/* Renders the boot screen into a u16 BGR555 framebuffer (fbW x fbH). */
void BootRomScreen_Render(const BootRomScreen *s, u16 *fb, int fbW, int fbH);

#endif /* GUARD_PLATFORM_SHARED_BOOT_ROM_SCREEN_H */
