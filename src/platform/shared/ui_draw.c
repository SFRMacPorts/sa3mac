#include <string.h>

#include "global.h"
#include "platform/shared/sa3_ui_assets.h"
#include "platform/shared/ui_draw.h"

u16 *gUiDrawAlphaFb = NULL;
u8 *gUiDrawAlpha = NULL;

void UiDraw_BindAlphaPlane(u16 *fb, u8 *alpha)
{
    gUiDrawAlphaFb = (alpha != NULL) ? fb : NULL;
    gUiDrawAlpha = alpha;
}

void UiDraw_FillRect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u16 opaqueMask)
{
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > fbW) ? fbW : x + w;
    int y1 = (y + h > fbH) ? fbH : y + h;
    u16 px = (u16)(bgr555 | opaqueMask);
    for (int ry = y0; ry < y1; ry++) {
        u16 *row = &fb[ry * fbW];
        for (int rx = x0; rx < x1; rx++) {
            row[rx] = px;
        }
        if (fb == gUiDrawAlphaFb && x1 > x0) {
            memset(&gUiDrawAlpha[ry * fbW + x0], 255, (size_t)(x1 - x0));
        }
    }
}

void UiDraw_PutPxAlpha(u16 *fb, int fbW, int fbH, int x, int y, u16 bgr555, u32 a)
{
    if (x < 0 || x >= fbW || y < 0 || y >= fbH || a == 0) {
        return;
    }
    size_t i = (size_t)y * fbW + x;
    u8 *alpha = UiDraw_AlphaPlaneFor(fb);
    u16 dst = fb[i];
    if (a >= 255 || !(dst & UI_DRAW_OPAQUE)) {
        /* solid, or nothing on the surface here yet: the pixel carries its own opacity */
        fb[i] = (u16)((bgr555 & 0x7FFF) | UI_DRAW_OPAQUE);
        if (alpha != NULL) {
            alpha[i] = (u8)((a >= 255) ? 255 : a);
        }
        return;
    }
    u32 dstA = (alpha != NULL) ? alpha[i] : 255;
    u32 outA = a + (dstA * (255 - a) + 127) / 255;
    u32 out = 0;
    for (int k = 0; k < 3; k++) {
        u32 sc = (bgr555 >> (5 * k)) & 0x1F;
        u32 dc = (dst >> (5 * k)) & 0x1F;
        /* "over" with non-premultiplied colours */
        u32 c = (sc * a * 255 + dc * dstA * (255 - a) + (outA * 255) / 2) / (outA * 255);
        out |= ((c > 31) ? 31 : c) << (5 * k);
    }
    fb[i] = (u16)(out | UI_DRAW_OPAQUE);
    if (alpha != NULL) {
        alpha[i] = (u8)outA;
    }
}

void UiDraw_FillRectAlpha(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u32 a)
{
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > fbW) ? fbW : x + w;
    int y1 = (y + h > fbH) ? fbH : y + h;
    for (int ry = y0; ry < y1; ry++) {
        for (int rx = x0; rx < x1; rx++) {
            UiDraw_PutPxAlpha(fb, fbW, fbH, rx, ry, bgr555, a);
        }
    }
}

void UiDraw_Rect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u16 opaqueMask)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    UiDraw_FillRect(fb, fbW, fbH, x, y, w, 1, bgr555, opaqueMask);
    UiDraw_FillRect(fb, fbW, fbH, x, y + h - 1, w, 1, bgr555, opaqueMask);
    UiDraw_FillRect(fb, fbW, fbH, x, y, 1, h, bgr555, opaqueMask);
    UiDraw_FillRect(fb, fbW, fbH, x + w - 1, y, 1, h, bgr555, opaqueMask);
}

int UiDraw_MeasureTextWithFont(const Sa3UiGlyph *font, const char *str)
{
    int total = 0;
    if (font == NULL || str == NULL) {
        return 0;
    }
    for (const char *p = str; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < SA3_UI_FONT_FIRST || c > SA3_UI_FONT_LAST) {
            c = ' ';
        }
        total += font[c - SA3_UI_FONT_FIRST].advance;
    }
    return total;
}

int UiDraw_MeasureText(const char *str)
{
    Sa3UiAssets_EnsureInitialized();
    return UiDraw_MeasureTextWithFont(gSa3UiFont, str);
}

void UiDraw_TextWithFont(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const Sa3UiGlyph *font, const char *str, u16 bodyTop,
                         u16 bodyBot, u16 outlineCol, bool drawOutline, u16 opaqueMask)
{
    if (font == NULL || str == NULL || maxRightX <= x) {
        return;
    }
    int cx = x;
    for (const char *p = str; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < SA3_UI_FONT_FIRST || c > SA3_UI_FONT_LAST) {
            c = ' ';
        }
        const Sa3UiGlyph *g = &font[c - SA3_UI_FONT_FIRST];
        if (cx + g->width > maxRightX) {
            break;
        }
        for (int ry = 0; ry < SA3_UI_FONT_HEIGHT; ry++) {
            u16 body = g->bodyRows[ry];
            u16 outl = g->outlineRows[ry];
            if (body == 0 && (!drawOutline || outl == 0)) {
                continue;
            }
            u16 bodyCol = (ry >= 5) ? bodyBot : bodyTop;
            for (int rx = 0; rx < g->width; rx++) {
                u16 bit = (u16)(1u << rx);
                if (body & bit) {
                    UiDraw_PutPx(fb, fbW, fbH, cx + rx, y + ry, bodyCol, opaqueMask);
                } else if (drawOutline && (outl & bit)) {
                    UiDraw_PutPx(fb, fbW, fbH, cx + rx, y + ry, outlineCol, opaqueMask);
                }
            }
        }
        cx += g->advance;
    }
}

void UiDraw_Text(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const char *str, u16 bodyTop, u16 bodyBot, u16 outlineCol,
                 bool drawOutline, u16 opaqueMask)
{
    Sa3UiAssets_EnsureInitialized();
    UiDraw_TextWithFont(fb, fbW, fbH, x, y, maxRightX, gSa3UiFont, str, bodyTop, bodyBot, outlineCol, drawOutline, opaqueMask);
}
