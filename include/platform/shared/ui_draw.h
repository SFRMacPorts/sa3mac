#ifndef GUARD_PLATFORM_SHARED_UI_DRAW_H
#define GUARD_PLATFORM_SHARED_UI_DRAW_H

/*
 * Software drawing into u16 BGR555 surfaces (the overlay menu, the HUD overlay
 * and mod "hud_render" hooks all draw through here; nothing touches SDL).
 *
 * opaqueMask is OR'd into every written pixel: pass UI_DRAW_OPAQUE for the HUD
 * overlay (ABGR1555, bit 15 = visible) and 0 for plain BGR555 surfaces.
 */

#include <stdbool.h>

#include "gba/types.h"
#include "platform/shared/sa3_ui_assets.h"

#define UI_DRAW_OPAQUE      0x8000u
#define UI_DRAW_FONT_HEIGHT 12

/* 8-bit-per-channel RGB -> BGR555 */
#define UI_DRAW_RGB(r, g, b) ((u16)((((r) >> 3) & 0x1F) | ((((g) >> 3) & 0x1F) << 5) | ((((b) >> 3) & 0x1F) << 10)))

/*
 * Optional 8-bit alpha plane of one surface (the HUD overlay). While bound, every pixel
 * written to that surface through UiDraw_* also becomes fully opaque in the plane, so
 * solid UI drawn after a translucent mod drawing is never see-through.
 */
extern u16 *gUiDrawAlphaFb;
extern u8 *gUiDrawAlpha;
void UiDraw_BindAlphaPlane(u16 *fb, u8 *alpha);
static inline u8 *UiDraw_AlphaPlaneFor(const u16 *fb) { return (fb != NULL && fb == gUiDrawAlphaFb) ? gUiDrawAlpha : NULL; }

static inline void UiDraw_PutPx(u16 *fb, int fbW, int fbH, int x, int y, u16 bgr555, u16 opaqueMask)
{
    if (x >= 0 && x < fbW && y >= 0 && y < fbH) {
        fb[y * fbW + x] = (u16)(bgr555 | opaqueMask);
        if (fb == gUiDrawAlphaFb) {
            gUiDrawAlpha[y * fbW + x] = 255;
        }
    }
}

static inline void UiDraw_PutPxBlend50(u16 *fb, int fbW, int fbH, int x, int y, u16 bgr555, u16 opaqueMask)
{
    if (x >= 0 && x < fbW && y >= 0 && y < fbH) {
        u16 dst = fb[y * fbW + x] & 0x7FFFu;
        u32 r = ((dst & 0x1Fu) + (bgr555 & 0x1Fu)) >> 1;
        u32 g = (((dst >> 5) & 0x1Fu) + ((bgr555 >> 5) & 0x1Fu)) >> 1;
        u32 b = (((dst >> 10) & 0x1Fu) + ((bgr555 >> 10) & 0x1Fu)) >> 1;
        fb[y * fbW + x] = (u16)((r | (g << 5) | (b << 10)) | opaqueMask);
        if (fb == gUiDrawAlphaFb) {
            gUiDrawAlpha[y * fbW + x] = 255;
        }
    }
}

/*
 * Composites one colour with opacity a (0..255) over the pixel. On a surface with a bound
 * alpha plane an empty pixel keeps that opacity against whatever is under the surface;
 * without one the result is always solid.
 */
void UiDraw_PutPxAlpha(u16 *fb, int fbW, int fbH, int x, int y, u16 bgr555, u32 a);
void UiDraw_FillRectAlpha(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u32 a);
void UiDraw_FillRect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u16 opaqueMask);
void UiDraw_Rect(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 bgr555, u16 opaqueMask);

/* SA3 UI font (variable width, 12px tall). */
int UiDraw_MeasureText(const char *str);
int UiDraw_MeasureTextWithFont(const Sa3UiGlyph *font, const char *str);
/* Draws until a glyph would cross maxRightX. bodyTop/bodyBot give the two-tone glyph fill. */
void UiDraw_Text(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const char *str, u16 bodyTop, u16 bodyBot, u16 outlineCol,
                 bool drawOutline, u16 opaqueMask);
void UiDraw_TextWithFont(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const Sa3UiGlyph *font, const char *str, u16 bodyTop,
                         u16 bodyBot, u16 outlineCol, bool drawOutline, u16 opaqueMask);

#endif // GUARD_PLATFORM_SHARED_UI_DRAW_H
