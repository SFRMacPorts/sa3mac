#include <string.h>

#include "global.h"
#include "constants/anim_commands.h"
#include "platform/shared/sa3_ui_assets.h"

#define SA3_UI_FONT_ANIM_ID    1028
#define SA3_OPTIONS_ROW_ANIM   1085
#define SA3_OPTIONS_ROW_WIDTH  200
#define SA3_OPTIONS_ROW_HEIGHT 16

Sa3UiGlyph gSa3UiFont[SA3_UI_FONT_COUNT];
Sa3UiPalette gSa3UiPal;
u8 gSa3OptionsDisplayTiles[SA3_OPTIONS_ROW_TILE_BYTES];
u8 gSa3OptionsModsTiles[SA3_OPTIONS_ROW_TILE_BYTES];

static Sa3UiGlyph sFallbackFont[SA3_UI_FONT_COUNT];
static bool8 sFallbackBuilt = FALSE;
static bool8 sInitialized = FALSE;
static bool8 sUsingFallback = TRUE;

static const Sa3UiPalette sFallbackPal = {
    .yellowStripeLight = 0x07DF,
    .yellowStripeDark = 0x02FF,
    .cardBorder = 0x033F,
    .cardBorderDark = 0x02BF,
    .goldBar = 0x02FF,
    .goldBarText = 0x2DCE,
    .activePillFill = 0x7FFF,
    .activePillTextTop = 0x017F,
    .activePillTextBot = 0x027F,
    .flashPillFill = 0x037F,
    .greenPillFill = 0x1F4A,
    .greenPillText = 0x1A46,
    .darkGreenBadge = 0x1224,
    .darkGreenText = 0x05A1,
    .cyanOuter = 0x7FC0,
    .cyanInner = 0x5680,
    .redDot = 0x001F,
    .white = 0x7FFF,
    .black = 0x0000,
};

/* Original 5x7 1bpp ASCII font (printable ASCII 32..126, 5 bits/row MSB-left). */
static const u8 sAscii5x7[SA3_UI_FONT_COUNT][7] = {
    /* 32 ' ' */ { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    /* 33 '!' */ { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 },
    /* 34 '"' */ { 0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00 },
    /* 35 '#' */ { 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A },
    /* 36 '$' */ { 0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04 },
    /* 37 '%' */ { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },
    /* 38 '&' */ { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D },
    /* 39 ''' */ { 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 },
    /* 40 '(' */ { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 },
    /* 41 ')' */ { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 },
    /* 42 '*' */ { 0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00 },
    /* 43 '+' */ { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 },
    /* 44 ',' */ { 0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08 },
    /* 45 '-' */ { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 },
    /* 46 '.' */ { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C },
    /* 47 '/' */ { 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 },
    /* 48 '0' */ { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E },
    /* 49 '1' */ { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },
    /* 50 '2' */ { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },
    /* 51 '3' */ { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E },
    /* 52 '4' */ { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },
    /* 53 '5' */ { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
    /* 54 '6' */ { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },
    /* 55 '7' */ { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
    /* 56 '8' */ { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
    /* 57 '9' */ { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C },
    /* 58 ':' */ { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 },
    /* 59 ';' */ { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x08 },
    /* 60 '<' */ { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 },
    /* 61 '=' */ { 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00 },
    /* 62 '>' */ { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 },
    /* 63 '?' */ { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 },
    /* 64 '@' */ { 0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E },
    /* 65 'A' */ { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    /* 66 'B' */ { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },
    /* 67 'C' */ { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
    /* 68 'D' */ { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C },
    /* 69 'E' */ { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F },
    /* 70 'F' */ { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },
    /* 71 'G' */ { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F },
    /* 72 'H' */ { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    /* 73 'I' */ { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    /* 74 'J' */ { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C },
    /* 75 'K' */ { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },
    /* 76 'L' */ { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },
    /* 77 'M' */ { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 },
    /* 78 'N' */ { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 },
    /* 79 'O' */ { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    /* 80 'P' */ { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 },
    /* 81 'Q' */ { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D },
    /* 82 'R' */ { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },
    /* 83 'S' */ { 0x0E, 0x11, 0x10, 0x0E, 0x01, 0x11, 0x0E },
    /* 84 'T' */ { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    /* 85 'U' */ { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    /* 86 'V' */ { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    /* 87 'W' */ { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 },
    /* 88 'X' */ { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },
    /* 89 'Y' */ { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 },
    /* 90 'Z' */ { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },
    /* 91 '[' */ { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E },
    /* 92 '\' */ { 0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01 },
    /* 93 ']' */ { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E },
    /* 94 '^' */ { 0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00 },
    /* 95 '_' */ { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F },
    /* 96 '`' */ { 0x08, 0x04, 0x02, 0x00, 0x00, 0x00, 0x00 },
    /* 97 'a' */ { 0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F },
    /* 98 'b' */ { 0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E },
    /* 99 'c' */ { 0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E },
    /* 100 'd' */ { 0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F },
    /* 101 'e' */ { 0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E },
    /* 102 'f' */ { 0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08 },
    /* 103 'g' */ { 0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x0E },
    /* 104 'h' */ { 0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11 },
    /* 105 'i' */ { 0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E },
    /* 106 'j' */ { 0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C },
    /* 107 'k' */ { 0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12 },
    /* 108 'l' */ { 0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    /* 109 'm' */ { 0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11 },
    /* 110 'n' */ { 0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11 },
    /* 111 'o' */ { 0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E },
    /* 112 'p' */ { 0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10 },
    /* 113 'q' */ { 0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x01 },
    /* 114 'r' */ { 0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10 },
    /* 115 's' */ { 0x00, 0x00, 0x0E, 0x10, 0x0E, 0x01, 0x1E },
    /* 116 't' */ { 0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06 },
    /* 117 'u' */ { 0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D },
    /* 118 'v' */ { 0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    /* 119 'w' */ { 0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A },
    /* 120 'x' */ { 0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11 },
    /* 121 'y' */ { 0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E },
    /* 122 'z' */ { 0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F },
    /* 123 '{' */ { 0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02 },
    /* 124 '|' */ { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    /* 125 '}' */ { 0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08 },
    /* 126 '~' */ { 0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00 },
};

static void BuildFallbackFont(void)
{
    if (sFallbackBuilt) {
        return;
    }
    memset(sFallbackFont, 0, sizeof(sFallbackFont));
    sFallbackFont[0].width = 3;
    sFallbackFont[0].advance = 4;

    for (int idx = 1; idx < SA3_UI_FONT_COUNT; idx++) {
        Sa3UiGlyph *g = &sFallbackFont[idx];
        int minX = 5;
        int maxX = -1;
        for (int r = 0; r < 7; r++) {
            u8 bits = sAscii5x7[idx][r];
            for (int x = 0; x < 5; x++) {
                if (bits & (1u << (4 - x))) {
                    if (x < minX) {
                        minX = x;
                    }
                    if (x > maxX) {
                        maxX = x;
                    }
                }
            }
        }
        if (maxX < minX) {
            g->width = 3;
            g->advance = 4;
            continue;
        }

        int glyphW = maxX - minX + 1;
        for (int r = 0; r < 7; r++) {
            u8 bits = sAscii5x7[idx][r];
            u16 rowMask = 0;
            for (int x = minX; x <= maxX; x++) {
                if (bits & (1u << (4 - x))) {
                    rowMask |= (u16)(1u << (1 + (x - minX)));
                }
            }
            g->bodyRows[2 + r] = rowMask;
        }
        for (int r = 1; r < SA3_UI_FONT_HEIGHT - 1; r++) {
            u16 dilate = 0;
            for (int dr = -1; dr <= 1; dr++) {
                u16 src = g->bodyRows[r + dr];
                dilate |= src | (u16)(src << 1) | (u16)(src >> 1);
            }
            g->outlineRows[r] = (u16)(dilate & (u16)~g->bodyRows[r]);
        }
        g->width = (u8)(glyphW + 2);
        g->advance = (u8)((glyphW + 1 < 3) ? 3 : (glyphW + 1));
    }
    sFallbackBuilt = TRUE;
}

void Sa3UiAssets_InitFallback(void)
{
    BuildFallbackFont();
    memcpy(gSa3UiFont, sFallbackFont, sizeof(gSa3UiFont));
    gSa3UiPal = sFallbackPal;
    memset(gSa3OptionsDisplayTiles, 0, sizeof(gSa3OptionsDisplayTiles));
    memset(gSa3OptionsModsTiles, 0, sizeof(gSa3OptionsModsTiles));
    sUsingFallback = TRUE;
    sInitialized = TRUE;
}

void Sa3UiAssets_EnsureInitialized(void)
{
    if (!sInitialized) {
        Sa3UiAssets_InitFallback();
    }
}

bool32 Sa3UiAssets_IsUsingFallbackFont(void) { return sUsingFallback; }

const Sa3UiGlyph *Sa3UiAssets_GetFallbackFont(void)
{
    BuildFallbackFont();
    return sFallbackFont;
}

static u16 ReadLe16(const u8 *p) { return (u16)((u16)p[0] | ((u16)p[1] << 8)); }

static u16 ReadPalColor(const u8 *palBytes, int bank, int idx)
{
    return (u16)(ReadLe16(palBytes + ((size_t)bank * 16u + (size_t)idx) * 2u) & 0x7FFFu);
}

static int AnimVariantForAscii(int code)
{
    if (code >= 33 && code <= 47) {
        return 78 + (code - 33);
    }
    if (code >= 48 && code <= 57) {
        return 99 + (code - 48);
    }
    if (code >= 58 && code <= 63) {
        return 93 + (code - 58);
    }
    if (code >= 65 && code <= 90) {
        return 111 + (code - 65);
    }
    if (code >= 97 && code <= 122) {
        return 144 + (code - 97);
    }
    if (code >= 123 && code <= 126) {
        return 170 + (code - 123);
    }
    switch (code) {
        case 64:
            return 110;
        case 91:
            return 137;
        case 93:
            return 139;
        case 94:
            return 140;
        case 95:
            return 141;
        case 96:
            return 143;
        default:
            return -1;
    }
}

static int AnimCmdWords(const s32 *cmd)
{
    switch (cmd[0]) {
        case ANIM_CMD__TILES:
        case ANIM_CMD__PALETTE:
        case ANIM_CMD__HITBOX:
        case ANIM_CMD__8:
            return 3;
        case ANIM_CMD__PLAY_SOUND:
        case ANIM_CMD__TRANSLATE:
        case ANIM_CMD__CHANGE_ANIM:
        case ANIM_CMD__SET_PRIORITY:
        case ANIM_CMD__12:
            return 2;
        case ANIM_CMD__10:
            return 4;
        case ANIM_CMD__JUMP_BACK:
        case ANIM_CMD__END:
            return 0;
        default:
            return (cmd[0] < 0) ? 0 : 2;
    }
}

static bool32 FindFirstTilesCmd(const ACmd *variantScript, u32 *outTileIdx, u32 *outCount)
{
    const s32 *cmd = (const s32 *)variantScript;
    for (int guard = 0; cmd != NULL && guard < 256; guard++) {
        if (cmd[0] == ANIM_CMD__TILES) {
            if (cmd[1] < 0 || cmd[2] <= 0) {
                return FALSE;
            }
            *outTileIdx = (u32)cmd[1];
            *outCount = (u32)cmd[2];
            return TRUE;
        }
        int words = AnimCmdWords(cmd);
        if (words == 0) {
            return FALSE;
        }
        cmd += words;
    }
    return FALSE;
}

static void ExtractGlyphBitmap(const u8 *tiles4bpp, u32 tileIdx, u32 count, int yShift, bool32 mirrorX, Sa3UiGlyph *outGlyph)
{
    u8 grid[16][16];
    memset(grid, 0, sizeof(grid));

    u32 maxTiles = (count < 4u) ? count : 4u;
    for (u32 t = 0; t < maxTiles; t++) {
        int tx = (int)(t % 2u) * 8;
        int ty = (int)(t / 2u) * 8;
        const u8 *tile = tiles4bpp + (size_t)(tileIdx + t) * 32u;
        for (int y = 0; y < 8; y++) {
            int dy = ty + y + yShift;
            if (dy < 0 || dy >= 16) {
                continue;
            }
            for (int x = 0; x < 8; x += 2) {
                u8 b = tile[y * 4 + x / 2];
                grid[dy][tx + x] = (u8)(b & 0xFu);
                grid[dy][tx + x + 1] = (u8)((b >> 4) & 0xFu);
            }
        }
    }

    int minX = 16;
    int maxX = -1;
    int minBodyX = 16;
    int maxBodyX = -1;
    for (int r = 0; r < SA3_UI_FONT_HEIGHT; r++) {
        const u8 *row = grid[2 + r];
        for (int x = 0; x < 16; x++) {
            if (row[x] != 0) {
                if (x < minX) {
                    minX = x;
                }
                if (x > maxX) {
                    maxX = x;
                }
            }
            if (row[x] == 5) {
                if (x < minBodyX) {
                    minBodyX = x;
                }
                if (x > maxBodyX) {
                    maxBodyX = x;
                }
            }
        }
    }

    memset(outGlyph, 0, sizeof(*outGlyph));
    if (maxX < minX) {
        outGlyph->width = 3;
        outGlyph->advance = 3;
        return;
    }

    int w = maxX - minX + 1;
    if (w > 16) {
        w = 16;
    }
    int bodyW = (maxBodyX >= minBodyX) ? (maxBodyX - minBodyX + 1) : w;
    int adv = (bodyW + 1 > w - 1) ? (bodyW + 1) : (w - 1);
    if (adv < 2) {
        adv = 2;
    }

    for (int r = 0; r < SA3_UI_FONT_HEIGHT; r++) {
        const u8 *row = grid[2 + r];
        u16 bMask = 0;
        u16 oMask = 0;
        for (int col = 0; col < w; col++) {
            int sx = mirrorX ? (maxX - col) : (minX + col);
            u8 px = row[sx];
            if (px == 5) {
                bMask |= (u16)(1u << col);
            } else if (px == 1) {
                oMask |= (u16)(1u << col);
            }
        }
        outGlyph->bodyRows[r] = bMask;
        outGlyph->outlineRows[r] = oMask;
    }
    outGlyph->width = (u8)w;
    outGlyph->advance = (u8)adv;
}

static void DecodeOptionsRow200x16(const u8 *tiles4bpp, u32 baseTile, u8 outImg[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH])
{
    u32 t = 0;
    for (int bx = 0; bx < 6; bx++) {
        for (int ty = 0; ty < 2; ty++) {
            for (int tx = 0; tx < 4; tx++) {
                const u8 *tile = tiles4bpp + (size_t)(baseTile + t) * 32u;
                for (int y = 0; y < 8; y++) {
                    for (int x = 0; x < 8; x += 2) {
                        u8 b = tile[y * 4 + x / 2];
                        outImg[ty * 8 + y][bx * 32 + tx * 8 + x] = (u8)(b & 0xFu);
                        outImg[ty * 8 + y][bx * 32 + tx * 8 + x + 1] = (u8)((b >> 4) & 0xFu);
                    }
                }
                t++;
            }
        }
    }
    for (int ty = 0; ty < 2; ty++) {
        const u8 *tile = tiles4bpp + (size_t)(baseTile + t) * 32u;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x += 2) {
                u8 b = tile[y * 4 + x / 2];
                outImg[ty * 8 + y][192 + x] = (u8)(b & 0xFu);
                outImg[ty * 8 + y][192 + x + 1] = (u8)((b >> 4) & 0xFu);
            }
        }
        t++;
    }
}

static void EncodeOptionsRow200x16(const u8 img[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH], u8 outBytes[SA3_OPTIONS_ROW_TILE_BYTES])
{
    u32 t = 0;
    for (int bx = 0; bx < 6; bx++) {
        for (int ty = 0; ty < 2; ty++) {
            for (int tx = 0; tx < 4; tx++) {
                u8 *dst = outBytes + t * 32u;
                for (int y = 0; y < 8; y++) {
                    for (int x = 0; x < 8; x += 2) {
                        u8 lo = (u8)(img[ty * 8 + y][bx * 32 + tx * 8 + x] & 0xFu);
                        u8 hi = (u8)(img[ty * 8 + y][bx * 32 + tx * 8 + x + 1] & 0xFu);
                        dst[y * 4 + x / 2] = (u8)(lo | (hi << 4));
                    }
                }
                t++;
            }
        }
    }
    for (int ty = 0; ty < 2; ty++) {
        u8 *dst = outBytes + t * 32u;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x += 2) {
                u8 lo = (u8)(img[ty * 8 + y][192 + x] & 0xFu);
                u8 hi = (u8)(img[ty * 8 + y][192 + x + 1] & 0xFu);
                dst[y * 4 + x / 2] = (u8)(lo | (hi << 4));
            }
        }
        t++;
    }
}

typedef struct {
    int srcIdx;
    int x0;
    int x1;
    int gap;
} RowGlyphSlice;

static void ComposeOptionsRow(const u8 tmpl[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH],
                              const u8 srcs[3][SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH], const RowGlyphSlice *slices, int sliceCount,
                              u8 outBytes[SA3_OPTIONS_ROW_TILE_BYTES])
{
    u8 img[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    memcpy(img, tmpl, sizeof(img));
    for (int y = 4; y < 12; y++) {
        for (int x = 8; x < 195; x++) {
            img[y][x] = 0xF;
        }
    }
    int cx = 10;
    for (int i = 0; i < sliceCount; i++) {
        int span = slices[i].x1 - slices[i].x0;
        for (int y = 4; y < 12; y++) {
            for (int dx = 0; dx < span; dx++) {
                if (cx + dx < SA3_OPTIONS_ROW_WIDTH) {
                    img[y][cx + dx] = srcs[slices[i].srcIdx][y][slices[i].x0 + dx];
                }
            }
        }
        cx += span + slices[i].gap;
    }
    EncodeOptionsRow200x16(img, outBytes);
}

bool32 Sa3UiAssets_InitFromGameData(const SpriteTables *tables, const u8 *optionsPalBytes, const u8 *optionsBgPalBytes)
{
    BuildFallbackFont();

    if (tables == NULL || tables->animations == NULL || tables->tiles_4bpp == NULL || optionsPalBytes == NULL
        || optionsBgPalBytes == NULL) {
        Sa3UiAssets_InitFallback();
        return FALSE;
    }

    const ACmd *const *fontVariants = (const ACmd *const *)tables->animations[SA3_UI_FONT_ANIM_ID];
    if (fontVariants == NULL) {
        Sa3UiAssets_InitFallback();
        return FALSE;
    }

    Sa3UiGlyph loadedFont[SA3_UI_FONT_COUNT];
    for (int code = SA3_UI_FONT_FIRST; code <= SA3_UI_FONT_LAST; code++) {
        Sa3UiGlyph *dst = &loadedFont[code - SA3_UI_FONT_FIRST];
        if (code == ' ') {
            memset(dst, 0, sizeof(*dst));
            dst->width = 3;
            dst->advance = 3;
            continue;
        }
        bool32 mirror = FALSE;
        int variant = 0;
        if (code == '\\') {
            variant = 92;
            mirror = TRUE;
        } else {
            variant = AnimVariantForAscii(code);
        }
        if (variant < 0 || fontVariants[variant] == NULL) {
            Sa3UiAssets_InitFallback();
            return FALSE;
        }
        u32 tileIdx = 0;
        u32 tileCount = 0;
        if (!FindFirstTilesCmd(fontVariants[variant], &tileIdx, &tileCount)) {
            Sa3UiAssets_InitFallback();
            return FALSE;
        }
        int yShift = (code == ',' || code == '.' || code == '_') ? 7 : 0;
        ExtractGlyphBitmap(tables->tiles_4bpp, tileIdx, tileCount, yShift, mirror, dst);
    }

    const ACmd *const *optVariants = (const ACmd *const *)tables->animations[SA3_OPTIONS_ROW_ANIM];
    if (optVariants == NULL) {
        Sa3UiAssets_InitFallback();
        return FALSE;
    }

    static const int kRowVariantIds[5] = { 0, 1, 2, 6, 7 };
    u32 rowBaseTiles[5];
    for (int i = 0; i < 5; i++) {
        u32 count = 0;
        if (optVariants[kRowVariantIds[i]] == NULL || !FindFirstTilesCmd(optVariants[kRowVariantIds[i]], &rowBaseTiles[i], &count)) {
            Sa3UiAssets_InitFallback();
            return FALSE;
        }
    }

    u8 rowSrcs[3][SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    u8 rowV6[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    u8 rowV7[SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    DecodeOptionsRow200x16(tables->tiles_4bpp, rowBaseTiles[0], rowSrcs[0]); /* v0: PLAYER DATA */
    DecodeOptionsRow200x16(tables->tiles_4bpp, rowBaseTiles[1], rowSrcs[1]); /* v1: DIFFICULTY */
    DecodeOptionsRow200x16(tables->tiles_4bpp, rowBaseTiles[2], rowSrcs[2]); /* v2: TIME LIMIT */
    DecodeOptionsRow200x16(tables->tiles_4bpp, rowBaseTiles[3], rowV6);      /* v6: SOUND TEST */
    DecodeOptionsRow200x16(tables->tiles_4bpp, rowBaseTiles[4], rowV7);      /* v7: EXIT */

    /* Combine v0/v1/v2 with v6 into a 4-entry array via rowSrcs2 for clean slice indexing */
    u8 displaySrcs[3][SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    memcpy(displaySrcs[0], rowSrcs[1], sizeof(rowV6)); /* idx 0 = v1 */
    memcpy(displaySrcs[1], rowV6, sizeof(rowV6));      /* idx 1 = v6 */
    memcpy(displaySrcs[2], rowSrcs[0], sizeof(rowV6)); /* idx 2 = v0 */
    static const RowGlyphSlice kDisplaySlices[3] = {
        { 0, 10, 20, 1 }, /* DI */
        { 1, 10, 17, 1 }, /* S */
        { 2, 10, 43, 0 }, /* PLAY */
    };
    ComposeOptionsRow(rowV7, displaySrcs, kDisplaySlices, 3, gSa3OptionsDisplayTiles);

    u8 modsSrcs[3][SA3_OPTIONS_ROW_HEIGHT][SA3_OPTIONS_ROW_WIDTH];
    memcpy(modsSrcs[0], rowSrcs[2], sizeof(rowV6)); /* idx 0 = v2 */
    memcpy(modsSrcs[1], rowV6, sizeof(rowV6));      /* idx 1 = v6 */
    memcpy(modsSrcs[2], rowSrcs[1], sizeof(rowV6)); /* idx 2 = v1 */
    static const RowGlyphSlice kModsSlices[4] = {
        { 0, 22, 31, 1 }, /* M */
        { 1, 18, 27, 1 }, /* O */
        { 2, 10, 17, 1 }, /* D */
        { 1, 10, 17, 0 }, /* S */
    };
    ComposeOptionsRow(rowV7, modsSrcs, kModsSlices, 4, gSa3OptionsModsTiles);

    memcpy(gSa3UiFont, loadedFont, sizeof(gSa3UiFont));
    gSa3UiPal.yellowStripeLight = ReadPalColor(optionsBgPalBytes, 14, 7);
    gSa3UiPal.yellowStripeDark = ReadPalColor(optionsBgPalBytes, 14, 6);
    gSa3UiPal.cardBorder = ReadPalColor(optionsPalBytes, 5, 11);
    gSa3UiPal.cardBorderDark = ReadPalColor(optionsPalBytes, 5, 8);
    gSa3UiPal.goldBar = ReadPalColor(optionsPalBytes, 2, 15);
    gSa3UiPal.goldBarText = ReadPalColor(optionsPalBytes, 2, 6);
    gSa3UiPal.activePillFill = ReadPalColor(optionsPalBytes, 0, 15);
    gSa3UiPal.activePillTextTop = ReadPalColor(optionsPalBytes, 0, 7);
    gSa3UiPal.activePillTextBot = ReadPalColor(optionsPalBytes, 0, 10);
    gSa3UiPal.flashPillFill = ReadPalColor(optionsPalBytes, 5, 14);
    gSa3UiPal.greenPillFill = ReadPalColor(optionsPalBytes, 1, 15);
    gSa3UiPal.greenPillText = ReadPalColor(optionsPalBytes, 1, 6);
    gSa3UiPal.darkGreenBadge = ReadPalColor(optionsPalBytes, 4, 14);
    gSa3UiPal.darkGreenText = ReadPalColor(optionsPalBytes, 4, 6);
    gSa3UiPal.cyanOuter = ReadPalColor(optionsPalBytes, 7, 13);
    gSa3UiPal.cyanInner = ReadPalColor(optionsPalBytes, 7, 2);
    gSa3UiPal.redDot = ReadPalColor(optionsPalBytes, 7, 4);
    gSa3UiPal.white = ReadPalColor(optionsPalBytes, 0, 15);
    gSa3UiPal.black = ReadPalColor(optionsPalBytes, 0, 1);

    sUsingFallback = FALSE;
    sInitialized = TRUE;
    return TRUE;
}
