/*
 * First-Run ROM Boot Screen (Phase 8B).
 *
 * Strictly OS-agnostic C99: verifies GBA header ("CHARACTER_SONIC ADVANC" / "B3SP") and
 * SHA-1 (sa3.sha1 = 685af3a2dc0f1b3f8922e73ec42c1dc92e210e39), extracts vanilla
 * assets via CExtractor_EnsureVanilla, frees the ROM buffer via RomLoader_Shutdown,
 * and renders via UiDraw_* (built-in 1bpp font in sa3_ui_assets.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/shared/boot_rom_screen.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/ui_draw.h"

/* Expected GBA header fields (offset 0xA0..0xAF) and SHA-1 from sa3.sha1. */
#define GBA_HDR_TITLE_OFFSET 0xA0U
#define GBA_HDR_CODE_OFFSET  0xACU
static const char kExpectedTitle[12] = { 'S', 'O', 'N', 'I', 'C', ' ', 'A', 'D', 'V', 'A', 'N', 'C' };
static const char kExpectedCode[4]   = { 'B', '3', 'S', 'P' };
static const char kExpectedSha1Hex[] = "685af3a2dc0f1b3f8922e73ec42c1dc92e210e39";

/* ============================== FIPS 180-4 SHA-1 ============================== */

typedef struct {
    u32 state[5];
    u64 bitCount;
    u8 buf[64];
    size_t bufLen;
} Sha1Ctx;

static inline u32 Sha1Rol(u32 v, unsigned int n)
{
    return (v << n) | (v >> (32U - n));
}

static void Sha1Transform(u32 state[5], const u8 block[64])
{
    u32 w[80];
    u32 a, b, c, d, e;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((u32)block[i * 4 + 0] << 24)
             | ((u32)block[i * 4 + 1] << 16)
             | ((u32)block[i * 4 + 2] << 8)
             | ((u32)block[i * 4 + 3]);
    }
    for (i = 16; i < 80; i++) {
        w[i] = Sha1Rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1U);
    }

    a = state[0];
    b = state[1];
    c = state[2];
    d = state[3];
    e = state[4];

    for (i = 0; i < 80; i++) {
        u32 f, k, temp;
        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999U;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1U;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCU;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6U;
        }
        temp = Sha1Rol(a, 5U) + f + e + k + w[i];
        e = d;
        d = c;
        c = Sha1Rol(b, 30U);
        b = a;
        a = temp;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void Sha1Init(Sha1Ctx *ctx)
{
    ctx->state[0] = 0x67452301U;
    ctx->state[1] = 0xEFCDAB89U;
    ctx->state[2] = 0x98BADCFEU;
    ctx->state[3] = 0x10325476U;
    ctx->state[4] = 0xC3D2E1F0U;
    ctx->bitCount = 0;
    ctx->bufLen = 0;
}

static void Sha1Update(Sha1Ctx *ctx, const u8 *data, size_t len)
{
    size_t i = 0;
    ctx->bitCount += (u64)len * 8ULL;

    if (ctx->bufLen > 0) {
        size_t need = 64U - ctx->bufLen;
        size_t take = (len < need) ? len : need;
        memcpy(ctx->buf + ctx->bufLen, data, take);
        ctx->bufLen += take;
        i += take;
        if (ctx->bufLen == 64U) {
            Sha1Transform(ctx->state, ctx->buf);
            ctx->bufLen = 0;
        }
    }
    while (i + 64U <= len) {
        Sha1Transform(ctx->state, data + i);
        i += 64U;
    }
    if (i < len) {
        ctx->bufLen = len - i;
        memcpy(ctx->buf, data + i, ctx->bufLen);
    }
}

static void Sha1FinalHex(Sha1Ctx *ctx, char outHex[41])
{
    static const char kHex[] = "0123456789abcdef";
    u64 totalBits = ctx->bitCount;
    u8 pad = 0x80U;
    u8 zero = 0x00U;
    u8 lenBytes[8];
    int i;

    Sha1Update(ctx, &pad, 1U);
    while (ctx->bufLen != 56U) {
        Sha1Update(ctx, &zero, 1U);
    }
    for (i = 0; i < 8; i++) {
        lenBytes[i] = (u8)((totalBits >> (56 - i * 8)) & 0xFFU);
    }
    Sha1Update(ctx, lenBytes, 8U);

    for (i = 0; i < 5; i++) {
        u32 v = ctx->state[i];
        outHex[i * 8 + 0] = kHex[(v >> 28) & 0xFU];
        outHex[i * 8 + 1] = kHex[(v >> 24) & 0xFU];
        outHex[i * 8 + 2] = kHex[(v >> 20) & 0xFU];
        outHex[i * 8 + 3] = kHex[(v >> 16) & 0xFU];
        outHex[i * 8 + 4] = kHex[(v >> 12) & 0xFU];
        outHex[i * 8 + 5] = kHex[(v >> 8) & 0xFU];
        outHex[i * 8 + 6] = kHex[(v >> 4) & 0xFU];
        outHex[i * 8 + 7] = kHex[v & 0xFU];
    }
    outHex[40] = '\0';
}

/* ============================== ROM Verification ============================== */

bool32 BootRomScreen_VerifyRomFile(const char *path, char *errBuf, size_t errSize)
{
    FILE *fp;
    u8 *chunk;
    u8 header[0xC0];
    size_t totalRead = 0;
    size_t n;
    Sha1Ctx sha;
    char hex[41];

    if (errBuf != NULL && errSize > 0) {
        errBuf[0] = '\0';
    }
    if (path == NULL || path[0] == '\0') {
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "No ROM file path provided.");
        }
        return FALSE;
    }

    fp = fopen(path, "rb");
    if (fp == NULL) {
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "Could not open file.");
        }
        return FALSE;
    }

    if (fread(header, 1U, sizeof(header), fp) != sizeof(header)) {
        fclose(fp);
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "File is too small to be a GBA ROM.");
        }
        return FALSE;
    }

    if (memcmp(header + GBA_HDR_TITLE_OFFSET, kExpectedTitle, sizeof(kExpectedTitle)) != 0
        || memcmp(header + GBA_HDR_CODE_OFFSET, kExpectedCode, sizeof(kExpectedCode)) != 0) {
        fclose(fp);
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "Not a Sonic Advance 3 (B3SP / EU) GBA ROM.");
        }
        return FALSE;
    }

    chunk = (u8 *)malloc(65536U);
    if (chunk == NULL) {
        fclose(fp);
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "Out of memory while verifying ROM.");
        }
        return FALSE;
    }

    Sha1Init(&sha);
    Sha1Update(&sha, header, sizeof(header));
    totalRead = sizeof(header);

    while ((n = fread(chunk, 1U, 65536U, fp)) > 0) {
        Sha1Update(&sha, chunk, n);
        totalRead += n;
        if (totalRead > SA3_ROM_SIZE_BYTES) {
            break;
        }
    }
    free(chunk);
    fclose(fp);

    if (totalRead != SA3_ROM_SIZE_BYTES) {
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "Invalid ROM size (expected 16 MiB).");
        }
        return FALSE;
    }

    Sha1FinalHex(&sha, hex);
    if (strcmp(hex, kExpectedSha1Hex) != 0) {
        if (errBuf != NULL && errSize > 0) {
            snprintf(errBuf, errSize, "ROM SHA-1 mismatch (expected Sonic Advance 3 EU).");
        }
        return FALSE;
    }

    return TRUE;
}

/* ============================== Boot Screen State ============================== */

void BootRomScreen_Init(BootRomScreen *s)
{
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->state = BOOT_ROM_PROMPT;
    s->progressPct = 0;
    s->browseFocused = TRUE;
    snprintf(s->statusText, sizeof(s->statusText), "Waiting for baserom_sa3.gba...");
}

bool32 BootRomScreen_SubmitPath(BootRomScreen *s, const char *path)
{
    char prefRom[1024];
    char *romArgs[3];

    if (s == NULL || path == NULL || path[0] == '\0') {
        return FALSE;
    }

    snprintf(s->selectedPath, sizeof(s->selectedPath), "%s", path);
    s->state = BOOT_ROM_VERIFYING;
    s->progressPct = 10;
    s->errorText[0] = '\0';
    snprintf(s->statusText, sizeof(s->statusText), "Verifying ROM header & SHA-1...");

    if (!BootRomScreen_VerifyRomFile(path, s->errorText, sizeof(s->errorText))) {
        s->state = BOOT_ROM_ERROR;
        s->progressPct = 0;
        snprintf(s->statusText, sizeof(s->statusText), "ROM verification failed.");
        return FALSE;
    }

    s->state = BOOT_ROM_EXTRACTING;
    s->progressPct = 35;
    snprintf(s->statusText, sizeof(s->statusText), "Extracting game assets...");

    /* Copy verified ROM into pref dir so future runs find it automatically if needed. */
    Platform_BuildPrefFilePath(prefRom, sizeof(prefRom), "baserom_sa3.gba");
    if (strcmp(path, prefRom) != 0 && !Platform_FileExists(prefRom)) {
        Platform_CopyFile(path, prefRom);
    }

    romArgs[0] = "sa3";
    romArgs[1] = "--rom";
    romArgs[2] = s->selectedPath;
    RomLoader_SetArgs(3, romArgs);

    if (!CExtractor_EnsureVanilla(FALSE)) {
        RomLoader_Shutdown();
        s->state = BOOT_ROM_ERROR;
        s->progressPct = 0;
        snprintf(s->errorText, sizeof(s->errorText), "Asset extraction failed. Check disk space.");
        snprintf(s->statusText, sizeof(s->statusText), "Extraction error.");
        return FALSE;
    }

    /* Free raw ROM buffer once vanilla assets are extracted. */
    RomLoader_Shutdown();
    s->progressPct = 100;
    s->state = BOOT_ROM_READY;
    snprintf(s->statusText, sizeof(s->statusText), "Ready!");
    return TRUE;
}

bool32 BootRomScreen_Browse(BootRomScreen *s)
{
    char chosen[1024];
    if (s == NULL) {
        return FALSE;
    }
    if (!Platform_PickRomFile(chosen, sizeof(chosen))) {
        return FALSE;
    }
    return BootRomScreen_SubmitPath(s, chosen);
}

/* ============================== Software Rendering ============================== */

static void BrowseButtonRect(int fbW, int fbH, int *outX, int *outY, int *outW, int *outH)
{
    int w = 96;
    int h = 22;
    *outW = w;
    *outH = h;
    *outX = (fbW - w) / 2;
    *outY = (fbH / 2) + 18;
}

bool32 BootRomScreen_HitTestBrowse(int fbW, int fbH, int mx, int my)
{
    int bx, by, bw, bh;
    BrowseButtonRect(fbW, fbH, &bx, &by, &bw, &bh);
    return (mx >= bx && mx < bx + bw && my >= by && my < by + bh) ? TRUE : FALSE;
}

static void DrawCenteredText(u16 *fb, int fbW, int fbH, int y, const char *text, u16 topCol, u16 botCol, u16 outlineCol)
{
    int w = UiDraw_MeasureText(text);
    int x = (fbW - w) / 2;
    if (x < 4) {
        x = 4;
    }
    UiDraw_Text(fb, fbW, fbH, x, y, fbW - 4, text, topCol, botCol, outlineCol, true, 0);
}

void BootRomScreen_Render(const BootRomScreen *s, u16 *fb, int fbW, int fbH)
{
    u16 bgCol = UI_DRAW_RGB(14, 24, 52);
    u16 panelCol = UI_DRAW_RGB(22, 38, 82);
    u16 borderCol = UI_DRAW_RGB(96, 168, 255);
    u16 white = UI_DRAW_RGB(255, 255, 255);
    u16 lightBlue = UI_DRAW_RGB(190, 224, 255);
    u16 goldTop = UI_DRAW_RGB(255, 232, 96);
    u16 goldBot = UI_DRAW_RGB(255, 168, 32);
    u16 black = UI_DRAW_RGB(0, 0, 0);
    u16 errCol = UI_DRAW_RGB(255, 96, 96);
    int px, py, pw, ph;
    int bx, by, bw, bh;

    if (s == NULL || fb == NULL || fbW <= 0 || fbH <= 0) {
        return;
    }

    UiDraw_FillRect(fb, fbW, fbH, 0, 0, fbW, fbH, bgCol, 0);

    pw = (fbW > 220) ? 216 : (fbW - 8);
    ph = (fbH > 140) ? 132 : (fbH - 8);
    px = (fbW - pw) / 2;
    py = (fbH - ph) / 2;

    UiDraw_FillRect(fb, fbW, fbH, px, py, pw, ph, panelCol, 0);
    UiDraw_Rect(fb, fbW, fbH, px, py, pw, ph, borderCol, 0);

    DrawCenteredText(fb, fbW, fbH, py + 10, "SONIC ADVANCE 3", goldTop, goldBot, black);
    DrawCenteredText(fb, fbW, fbH, py + 32, "Drop baserom_sa3.gba here", white, lightBlue, black);
    DrawCenteredText(fb, fbW, fbH, py + 48, "or click Browse to locate ROM", white, lightBlue, black);

    if (s->state == BOOT_ROM_VERIFYING || s->state == BOOT_ROM_EXTRACTING) {
        int barW = pw - 32;
        int barH = 12;
        int barX = px + 16;
        int barY = py + 76;
        int fillW = (barW - 2) * s->progressPct / 100;
        if (fillW < 0) fillW = 0;
        if (fillW > barW - 2) fillW = barW - 2;

        DrawCenteredText(fb, fbW, fbH, barY - 16, s->statusText, white, lightBlue, black);
        UiDraw_Rect(fb, fbW, fbH, barX, barY, barW, barH, borderCol, 0);
        if (fillW > 0) {
            UiDraw_FillRect(fb, fbW, fbH, barX + 1, barY + 1, fillW, barH - 2, goldTop, 0);
        }
    } else {
        u16 btnBg = s->browseFocused ? UI_DRAW_RGB(48, 96, 192) : UI_DRAW_RGB(32, 56, 112);
        BrowseButtonRect(fbW, fbH, &bx, &by, &bw, &bh);
        UiDraw_FillRect(fb, fbW, fbH, bx, by, bw, bh, btnBg, 0);
        UiDraw_Rect(fb, fbW, fbH, bx, by, bw, bh, s->browseFocused ? goldTop : borderCol, 0);
        DrawCenteredText(fb, fbW, fbH, by + 5, "Browse...", white, lightBlue, black);

        if (s->state == BOOT_ROM_ERROR && s->errorText[0] != '\0') {
            DrawCenteredText(fb, fbW, fbH, by + bh + 6, s->errorText, errCol, errCol, black);
        } else {
            DrawCenteredText(fb, fbW, fbH, by + bh + 6, s->statusText, lightBlue, lightBlue, black);
        }
    }
}
