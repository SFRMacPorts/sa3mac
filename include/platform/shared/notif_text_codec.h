#ifndef GUARD_PLATFORM_SHARED_NOTIF_TEXT_CODEC_H
#define GUARD_PLATFORM_SHARED_NOTIF_TEXT_CODEC_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "gba/types.h"

/*
 * Reversible UTF-8 <-> SA3 stage notification glyph codec (Phase 3T Step T6).
 * Shared by c_extractor_tables.c and tables_store.c.
 *
 * Control words:
 *   0x0151 <arg> : {sp:<arg>}   (horizontal space in px; plain ' ' decodes to 0x0151, 4)
 *   0x0152 <arg> : {spd:<arg>}  (typewriter delay / speed)
 *   0x0153       : \n           (line break)
 *   0x0154       : \f           (page break)
 *   0x0155       : terminator   (auto-appended by NotifText_DecodeUtf8)
 *   0x0156 <arg> : {y:<arg>}    (vertical offset / cursor control)
 *   0x0157 <arg> : {u:<arg>}    (unknown 1-arg control)
 *   0x0159..0x015C : {dir:0}..{dir:3}
 *
 * Mapped ASCII glyphs (exact SA3 notification font indices):
 *   0x00C8..0x00D1 : '0'..'9'
 *   0x00D3..0x00EC : 'A'..'Z'
 *   0x00F3..0x010C : 'a'..'z'
 *   0x00B3:'!'  0x00B4:'"'  0x00B9:'\''  0x00BE:','  0x00BF:'-'  0x00C0:'.'  0x0110:'?'
 * Any other glyph encodes as {g:<decimal>}.
 */

#define NOTIF_CTRL_SPACE 0x0151U
#define NOTIF_CTRL_SPEED 0x0152U
#define NOTIF_CTRL_NL    0x0153U
#define NOTIF_CTRL_PAGE  0x0154U
#define NOTIF_CTRL_END   0x0155U
#define NOTIF_CTRL_Y     0x0156U
#define NOTIF_CTRL_U     0x0157U
#define NOTIF_CTRL_DIR0  0x0159U
#define NOTIF_CTRL_DIR3  0x015CU

static inline char NotifText_GlyphToAscii(u16 g)
{
    if (g >= 0x00C8U && g <= 0x00D1U) {
        return (char)('0' + (g - 0x00C8U));
    }
    if (g >= 0x00D3U && g <= 0x00ECU) {
        return (char)('A' + (g - 0x00D3U));
    }
    if (g >= 0x00F3U && g <= 0x010CU) {
        return (char)('a' + (g - 0x00F3U));
    }
    switch (g) {
        case 0x00B3U: return '!';
        case 0x00B4U: return '"';
        case 0x00B9U: return '\'';
        case 0x00BEU: return ',';
        case 0x00BFU: return '-';
        case 0x00C0U: return '.';
        case 0x0110U: return '?';
        default: return '\0';
    }
}

static inline int NotifText_AsciiToGlyph(char c)
{
    if (c >= '0' && c <= '9') {
        return (int)(0x00C8U + (unsigned)(c - '0'));
    }
    if (c >= 'A' && c <= 'Z') {
        return (int)(0x00D3U + (unsigned)(c - 'A'));
    }
    if (c >= 'a' && c <= 'z') {
        return (int)(0x00F3U + (unsigned)(c - 'a'));
    }
    switch (c) {
        case '!': return 0x00B3;
        case '"': return 0x00B4;
        case '\'': return 0x00B9;
        case ',': return 0x00BE;
        case '-': return 0x00BF;
        case '.': return 0x00C0;
        case '?': return 0x0110;
        default: return -1;
    }
}

/* Encodes a 0x0155-terminated glyph sequence into a UTF-8 string.
 * Returns TRUE if it fit cleanly in outSize, FALSE on truncation. */
static inline bool32 NotifText_EncodeUtf8(const u16 *glyphs, char *out, size_t outSize)
{
    size_t pos = 0;
    size_t i = 0;

    if (out == NULL || outSize == 0) {
        return FALSE;
    }
    out[0] = '\0';
    if (glyphs == NULL) {
        return TRUE;
    }

    while (glyphs[i] != NOTIF_CTRL_END) {
        u16 g = glyphs[i++];
        char tmp[32];
        size_t len = 0;

        if (g == NOTIF_CTRL_NL) {
            tmp[0] = '\n';
            len = 1;
        } else if (g == NOTIF_CTRL_PAGE) {
            tmp[0] = '\f';
            len = 1;
        } else if (g == NOTIF_CTRL_SPACE || g == NOTIF_CTRL_SPEED || g == NOTIF_CTRL_Y || g == NOTIF_CTRL_U) {
            const char *tag = (g == NOTIF_CTRL_SPACE) ? "sp"
                : (g == NOTIF_CTRL_SPEED)             ? "spd"
                : (g == NOTIF_CTRL_Y)                 ? "y"
                                                      : "u";
            u16 arg = glyphs[i];
            if (arg != NOTIF_CTRL_END) {
                i++;
            } else {
                arg = 0;
            }
            len = (size_t)snprintf(tmp, sizeof(tmp), "{%s:%u}", tag, (unsigned)arg);
        } else if (g >= NOTIF_CTRL_DIR0 && g <= NOTIF_CTRL_DIR3) {
            len = (size_t)snprintf(tmp, sizeof(tmp), "{dir:%u}", (unsigned)(g - NOTIF_CTRL_DIR0));
        } else {
            char ch = NotifText_GlyphToAscii(g);
            if (ch != '\0') {
                tmp[0] = ch;
                len = 1;
            } else {
                len = (size_t)snprintf(tmp, sizeof(tmp), "{g:%u}", (unsigned)g);
            }
        }

        if (pos + len >= outSize) {
            out[pos] = '\0';
            return FALSE;
        }
        memcpy(out + pos, tmp, len);
        pos += len;
    }

    out[pos] = '\0';
    return TRUE;
}

static inline bool32 NotifText_ParseU16(const char *s, size_t len, u16 *out)
{
    u32 v = 0;
    if (len == 0) {
        return FALSE;
    }
    for (size_t i = 0; i < len; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return FALSE;
        }
        v = v * 10U + (u32)(s[i] - '0');
        if (v > 0xFFFFU) {
            return FALSE;
        }
    }
    *out = (u16)v;
    return TRUE;
}

/* Decodes a UTF-8 string into outGlyphs, always appending the 0x0155 terminator.
 * Returns the total number of u16 words written (including 0x0155), or 0 on overflow. */
static inline size_t NotifText_DecodeUtf8(const char *utf8, u16 *outGlyphs, size_t maxGlyphs)
{
    size_t count = 0;
    const char *p = utf8;

    if (outGlyphs == NULL || maxGlyphs == 0) {
        return 0;
    }
    if (p == NULL) {
        outGlyphs[0] = NOTIF_CTRL_END;
        return 1;
    }

    while (*p != '\0') {
        char c = *p;
        if (c == '\n') {
            if (count + 1 >= maxGlyphs) {
                return 0;
            }
            outGlyphs[count++] = NOTIF_CTRL_NL;
            p++;
        } else if (c == '\f') {
            if (count + 1 >= maxGlyphs) {
                return 0;
            }
            outGlyphs[count++] = NOTIF_CTRL_PAGE;
            p++;
        } else if (c == ' ') {
            if (count + 2 >= maxGlyphs) {
                return 0;
            }
            outGlyphs[count++] = NOTIF_CTRL_SPACE;
            outGlyphs[count++] = 4U;
            p++;
        } else if (c == '{') {
            const char *close = strchr(p + 1, '}');
            const char *colon = (close != NULL) ? (const char *)memchr(p + 1, ':', (size_t)(close - (p + 1))) : NULL;
            u16 arg = 0;
            if (close != NULL && colon != NULL && NotifText_ParseU16(colon + 1, (size_t)(close - (colon + 1)), &arg)) {
                size_t tagLen = (size_t)(colon - (p + 1));
                if (tagLen == 2 && memcmp(p + 1, "sp", 2) == 0) {
                    if (count + 2 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = NOTIF_CTRL_SPACE;
                    outGlyphs[count++] = arg;
                } else if (tagLen == 3 && memcmp(p + 1, "spd", 3) == 0) {
                    if (count + 2 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = NOTIF_CTRL_SPEED;
                    outGlyphs[count++] = arg;
                } else if (tagLen == 1 && p[1] == 'y') {
                    if (count + 2 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = NOTIF_CTRL_Y;
                    outGlyphs[count++] = arg;
                } else if (tagLen == 1 && p[1] == 'u') {
                    if (count + 2 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = NOTIF_CTRL_U;
                    outGlyphs[count++] = arg;
                } else if (tagLen == 3 && memcmp(p + 1, "dir", 3) == 0 && arg <= 3U) {
                    if (count + 1 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = (u16)(NOTIF_CTRL_DIR0 + arg);
                } else if (tagLen == 1 && p[1] == 'g') {
                    if (count + 1 >= maxGlyphs) {
                        return 0;
                    }
                    outGlyphs[count++] = arg;
                } else {
                    p++;
                    continue;
                }
                p = close + 1;
                continue;
            }
            p++;
        } else {
            int g = NotifText_AsciiToGlyph(c);
            if (g >= 0) {
                if (count + 1 >= maxGlyphs) {
                    return 0;
                }
                outGlyphs[count++] = (u16)g;
            }
            p++;
        }
    }

    if (count >= maxGlyphs) {
        return 0;
    }
    outGlyphs[count++] = NOTIF_CTRL_END;
    return count;
}

#endif // GUARD_PLATFORM_SHARED_NOTIF_TEXT_CODEC_H
