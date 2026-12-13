#include <stdio.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/ui_draw.h"

/*
 * Mod console: the last messages mods printed and the errors the runtime caught, drawn over
 * the game so a mod author sees a failing hook without watching a terminal.
 */

#define CONSOLE_LINES    64
#define CONSOLE_TEXT_LEN 200

typedef struct {
    u8 level;
    u32 frame;
    char mod[40];
    char text[CONSOLE_TEXT_LEN];
} ConsoleLine;

static ConsoleLine sLines[CONSOLE_LINES];
static int sHead = 0; /* next slot to write */
static int sCount = 0;
static int sErrors = 0;
static int sErrorsSeen = 0;
static bool8 sOpen = FALSE;

void ModConsole_Add(int level, const char *modId, const char *text)
{
    ConsoleLine *line = &sLines[sHead];
    sHead = (sHead + 1) % CONSOLE_LINES;
    if (sCount < CONSOLE_LINES) {
        sCount++;
    }
    line->level = (u8)level;
    line->frame = gFrameCount;
    snprintf(line->mod, sizeof(line->mod), "%s", (modId != NULL) ? modId : "?");
    /* one console line per message: keep the first line of a traceback */
    size_t n = 0;
    for (; text != NULL && text[n] != '\0' && text[n] != '\n' && n < CONSOLE_TEXT_LEN - 1; n++) {
        line->text[n] = (text[n] == '\t') ? ' ' : text[n];
    }
    line->text[n] = '\0';
    if (level == MOD_LOG_ERROR) {
        sErrors++;
    }
}

void ModConsole_Toggle(void)
{
    sOpen = !sOpen;
    if (sOpen) {
        sErrorsSeen = sErrors;
    }
}

bool32 ModConsole_IsOpen(void) { return sOpen; }

int ModConsole_ErrorCount(void) { return sErrors; }

void ModConsole_Clear(void)
{
    sHead = 0;
    sCount = 0;
    sErrors = 0;
    sErrorsSeen = 0;
}

bool32 ModConsole_Draw(u16 *fb, int fbW, int fbH)
{
    const u16 white = UI_DRAW_RGB(255, 255, 255);
    const u16 black = UI_DRAW_RGB(0, 0, 0);
    const u16 red = UI_DRAW_RGB(255, 96, 96);
    const u16 yellow = UI_DRAW_RGB(255, 224, 96);
    const u16 grey = UI_DRAW_RGB(176, 176, 176);

    if (fb == NULL) {
        return FALSE;
    }
    if (!sOpen) {
        if (sErrors == sErrorsSeen) {
            return FALSE;
        }
        /* unread errors: a small badge in the top-right corner */
        char badge[32];
        snprintf(badge, sizeof(badge), "MOD ERRORS %d", sErrors - sErrorsSeen);
        int w = UiDraw_MeasureText(badge) + 6;
        UiDraw_FillRect(fb, fbW, fbH, fbW - w - 2, 2, w, UI_DRAW_FONT_HEIGHT + 2, UI_DRAW_RGB(96, 0, 0), UI_DRAW_OPAQUE);
        UiDraw_Text(fb, fbW, fbH, fbW - w + 1, 3, fbW, badge, white, white, black, TRUE, UI_DRAW_OPAQUE);
        return TRUE;
    }

    sErrorsSeen = sErrors;
    int rows = (fbH - 4) / UI_DRAW_FONT_HEIGHT - 1;
    /* dim the game and whatever is on the overlay; both stay visible behind the log */
    UiDraw_FillRectAlpha(fb, fbW, fbH, 0, 0, fbW, fbH, black, 176);
    char title[64];
    snprintf(title, sizeof(title), "MOD CONSOLE  %d ERRORS", sErrors);
    UiDraw_Text(fb, fbW, fbH, 3, 2, fbW, title, yellow, yellow, black, TRUE, UI_DRAW_OPAQUE);

    int shown = (sCount < rows) ? sCount : rows;
    for (int i = 0; i < shown; i++) {
        const ConsoleLine *line = &sLines[(sHead - shown + i + CONSOLE_LINES * 2) % CONSOLE_LINES];
        u16 col = (line->level == MOD_LOG_ERROR) ? red : (line->level == MOD_LOG_WARN) ? yellow : (line->level == MOD_LOG_DEBUG) ? grey : white;
        char text[CONSOLE_TEXT_LEN + 48];
        snprintf(text, sizeof(text), "%s: %s", line->mod, line->text);
        UiDraw_Text(fb, fbW, fbH, 3, 2 + (i + 1) * UI_DRAW_FONT_HEIGHT, fbW - 2, text, col, col, black, TRUE, UI_DRAW_OPAQUE);
    }
    return TRUE;
}
