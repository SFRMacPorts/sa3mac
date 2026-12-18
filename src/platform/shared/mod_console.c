#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "global.h"
#include "core.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "platform/shared/box_view.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/video_config.h"

/*
 * Mod console: the last messages mods printed and the errors the runtime caught, drawn over
 * the game so a mod author sees a failing hook without watching a terminal. While it is open it
 * takes typed commands (the table kCommands below; docs/MODDING_LUA.md section 11).
 */

#define CONSOLE_LINES        64
#define CONSOLE_MAX_TEXT_LEN 16384

typedef struct {
    u8 level;
    u32 frame;
    char mod[40];
    char *text; /* heap-allocated, up to CONSOLE_MAX_TEXT_LEN bytes, preserves '\n' */
} ConsoleLine;

static ConsoleLine sLines[CONSOLE_LINES];
static int sHead = 0; /* next slot to write */
static int sCount = 0;
static int sErrors = 0;
static int sWarnings = 0;
static int sErrorsSeen = 0;
static bool8 sOpen = FALSE;

#define CONSOLE_INPUT_LEN 64
#define MOD_LOG_MAX_BYTES (256u * 1024u)
static char sInput[CONSOLE_INPUT_LEN];
static int sInputLen = 0;

static char sLogPath[1536];
static bool8 sLogInitDone = FALSE;
static FILE *sLogFile = NULL;
static size_t sLogBytes = 0;
static bool8 sLogTruncated = FALSE;
static int sLastLogLevel = -1;
static char sLastLogMod[40];
static char *sLastLogText = NULL;
static u32 sLastRepeatCount = 0;
static u32 sLastRepeatFrame = 0;
static u16 sLastRepeatLevel = 0;
static s32 sLastRepeatX = 0;
static s32 sLastRepeatY = 0;

static void FormatTimestamp(char *buf, size_t size)
{
    time_t now = time(NULL);
    struct tm *tmNow = localtime(&now);
    if (tmNow == NULL || strftime(buf, size, "%Y-%m-%d %H:%M:%S", tmNow) == 0) {
        snprintf(buf, size, "0000-00-00 00:00:00");
    }
}

void ModConsole_InitLog(void)
{
    if (sLogInitDone) {
        return;
    }
    sLogInitDone = TRUE;
    Platform_BuildPrefFilePath(sLogPath, sizeof(sLogPath), "mod_errors.log");
    FILE *existing = fopen(sLogPath, "rb");
    if (existing != NULL) {
        long size = 0;
        if (fseek(existing, 0, SEEK_END) == 0) {
            size = ftell(existing);
        }
        fclose(existing);
        if (size > 0) {
            char prevPath[1536];
            Platform_BuildPrefFilePath(prevPath, sizeof(prevPath), "mod_errors.prev.log");
            rename(sLogPath, prevPath);
        } else {
            remove(sLogPath);
        }
    }
}

static void FlushPendingRepeats(void)
{
    if (sLogFile != NULL && sLastRepeatCount > 0u && !sLogTruncated) {
        int n = fprintf(sLogFile, "  ... repeated %u more time(s) (last frame=%u level=%u pos=(%d,%d))\n",
                        (unsigned)sLastRepeatCount, (unsigned)sLastRepeatFrame, (unsigned)sLastRepeatLevel,
                        (int)sLastRepeatX, (int)sLastRepeatY);
        if (n > 0) {
            sLogBytes += (size_t)n;
        }
        fflush(sLogFile);
    }
    sLastRepeatCount = 0;
}

void ModConsole_CloseLog(void)
{
    FlushPendingRepeats();
    if (sLogFile != NULL) {
        fclose(sLogFile);
        sLogFile = NULL;
    }
    free(sLastLogText);
    sLastLogText = NULL;
    sLastLogLevel = -1;
    sLastLogMod[0] = '\0';
    sLastRepeatCount = 0;
    sLastRepeatFrame = 0;
    sLastRepeatLevel = 0;
    sLastRepeatX = 0;
    sLastRepeatY = 0;
    sLogBytes = 0;
    sLogTruncated = FALSE;
    sLogInitDone = FALSE;
}

const char *ModConsole_LogPath(void) { return sLogPath; }

static void LogToFile(int level, const char *modStr, const char *textStr)
{
    if (level != MOD_LOG_ERROR && level != MOD_LOG_WARN) {
        return;
    }
    if (!sLogInitDone) {
        ModConsole_InitLog();
    }
    if (sLogTruncated) {
        return;
    }

    u16 lvl = gStageData.mapId;
    u8 zone = gStageData.zone;
    u8 act = gStageData.act;
    u8 mode = gStageData.playMode;
    u8 pidx = (gStageData.playerIndex < MULTI_ROSTER_SIZE) ? gStageData.playerIndex : 0;
    s32 px = gInGameplayStage ? I(gPlayers[pidx].qWorldX) : 0;
    s32 py = gInGameplayStage ? I(gPlayers[pidx].qWorldY) : 0;

    if (level == sLastLogLevel && strcmp(modStr, sLastLogMod) == 0 && sLastLogText != NULL
        && strcmp(textStr, sLastLogText) == 0) {
        sLastRepeatCount++;
        sLastRepeatFrame = gFrameCounter;
        sLastRepeatLevel = lvl;
        sLastRepeatX = px;
        sLastRepeatY = py;
        if (sLogFile != NULL && (sLastRepeatCount % 60u) == 0u) {
            int n = fprintf(sLogFile, "  ... repeated %u times so far (frame=%u level=%u pos=(%d,%d))\n",
                            (unsigned)sLastRepeatCount, (unsigned)sLastRepeatFrame, (unsigned)sLastRepeatLevel,
                            (int)sLastRepeatX, (int)sLastRepeatY);
            if (n > 0) {
                sLogBytes += (size_t)n;
            }
            fflush(sLogFile);
            if (sLogBytes >= MOD_LOG_MAX_BYTES) {
                fprintf(sLogFile, "=== Log size cap (256 KB) reached; further entries suppressed ===\n");
                fflush(sLogFile);
                sLogTruncated = TRUE;
            }
        }
        return;
    }

    FlushPendingRepeats();
    if (sLogFile == NULL) {
        if (sLogPath[0] == '\0') {
            return;
        }
        sLogFile = fopen(sLogPath, "w");
        if (sLogFile == NULL) {
            return;
        }
        char startTs[32];
        FormatTimestamp(startTs, sizeof(startTs));
        int hdr = fprintf(sLogFile, "=== SA3 Mod Error Log (started %s) ===\n", startTs);
        if (hdr > 0) {
            sLogBytes += (size_t)hdr;
        }
    }
    if (sLogBytes >= MOD_LOG_MAX_BYTES) {
        fprintf(sLogFile, "=== Log size cap (256 KB) reached; further entries suppressed ===\n");
        fflush(sLogFile);
        sLogTruncated = TRUE;
        return;
    }

    char ts[32];
    FormatTimestamp(ts, sizeof(ts));
    const char *tag = (level == MOD_LOG_ERROR) ? "ERROR" : "WARN";
    int n = fprintf(sLogFile, "[%s] [%s] [frame=%u inStage=%d level=%u zone=%u act=%u mode=%u pos=(%d,%d)] [mod=%s] %s\n",
                    ts, tag, (unsigned)gFrameCounter, (int)gInGameplayStage, (unsigned)lvl, (unsigned)zone, (unsigned)act,
                    (unsigned)mode, (int)px, (int)py, modStr, textStr);
    if (n > 0) {
        sLogBytes += (size_t)n;
    }
    fflush(sLogFile);
    if (sLogBytes >= MOD_LOG_MAX_BYTES) {
        fprintf(sLogFile, "=== Log size cap (256 KB) reached; further entries suppressed ===\n");
        fflush(sLogFile);
        sLogTruncated = TRUE;
    }

    size_t textLen = strlen(textStr);
    char *copy = (char *)malloc(textLen + 1);
    if (copy != NULL) {
        memcpy(copy, textStr, textLen + 1);
        free(sLastLogText);
        sLastLogText = copy;
        sLastLogLevel = level;
        snprintf(sLastLogMod, sizeof(sLastLogMod), "%s", modStr);
    } else {
        free(sLastLogText);
        sLastLogText = NULL;
        sLastLogLevel = -1;
        sLastLogMod[0] = '\0';
    }
}

static const ConsoleLine *LineAt(int chronoIdx)
{
    if (chronoIdx < 0 || chronoIdx >= sCount) {
        return NULL;
    }
    int slot = (sHead - sCount + chronoIdx + CONSOLE_LINES * 2) % CONSOLE_LINES;
    return &sLines[slot];
}

void ModConsole_Add(int level, const char *modId, const char *text)
{
    ConsoleLine *line = &sLines[sHead];
    sHead = (sHead + 1) % CONSOLE_LINES;
    if (sCount < CONSOLE_LINES) {
        sCount++;
    }
    free(line->text);
    line->text = NULL;

    line->level = (u8)level;
    line->frame = gFrameCounter;
    snprintf(line->mod, sizeof(line->mod), "%s", (modId != NULL) ? modId : "?");

    if (text != NULL) {
        size_t srcLen = strlen(text);
        if (srcLen > CONSOLE_MAX_TEXT_LEN) {
            srcLen = CONSOLE_MAX_TEXT_LEN;
        }
        char *buf = (char *)malloc(srcLen + 1);
        if (buf != NULL) {
            size_t out = 0;
            for (size_t i = 0; i < srcLen; i++) {
                char c = text[i];
                if (c == '\r') {
                    continue;
                }
                buf[out++] = (c == '\t') ? ' ' : c;
            }
            buf[out] = '\0';
            line->text = buf;
        }
    }

    if (level == MOD_LOG_ERROR) {
        sErrors++;
    } else if (level == MOD_LOG_WARN) {
        sWarnings++;
    }
    LogToFile(level, line->mod, (line->text != NULL) ? line->text : "");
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

int ModConsole_WarningCount(void) { return sWarnings; }

int ModConsole_Count(void) { return sCount; }

bool32 ModConsole_Get(int idx, int *levelOut, const char **modOut, const char **textOut)
{
    const ConsoleLine *line = LineAt(idx);
    if (line == NULL) {
        return FALSE;
    }
    if (levelOut != NULL) {
        *levelOut = (int)line->level;
    }
    if (modOut != NULL) {
        *modOut = line->mod;
    }
    if (textOut != NULL) {
        *textOut = (line->text != NULL) ? line->text : "";
    }
    return TRUE;
}

bool32 ModConsole_Has(const char *needle)
{
    if (needle == NULL) {
        return FALSE;
    }
    for (int i = 0; i < sCount; i++) {
        const ConsoleLine *line = LineAt(i);
        if (line != NULL && line->text != NULL && strstr(line->text, needle) != NULL) {
            return TRUE;
        }
    }
    return FALSE;
}

void ModConsole_Clear(void)
{
    for (int i = 0; i < CONSOLE_LINES; i++) {
        free(sLines[i].text);
        sLines[i].text = NULL;
    }
    sHead = 0;
    sCount = 0;
    sErrors = 0;
    sWarnings = 0;
    sErrorsSeen = 0;
}

/* ---- Commands ---- */

typedef struct {
    const char *name;
    const char *help;
    void (*run)(const char *args);
} ConsoleCommand;

static void Cmd_Boxes(const char *args);
static void Cmd_Clear(const char *args);
static void Cmd_Help(const char *args);
static void Cmd_Log(const char *args);

static const ConsoleCommand kCommands[] = {
    { "boxes", "boxes [on|off]: draw every collision box (yellow) with its terrain test points (magenta), hurtbox (cyan) and "
               "attack box (red; other numbered boxes orange)",
      Cmd_Boxes },
    { "clear", "clear: empty the console", Cmd_Clear },
    { "log", "log: show the mod_errors.log path", Cmd_Log },
    { "help", "help: the commands", Cmd_Help },
};

static void Cmd_Boxes(const char *args)
{
    bool32 on = !gBoxViewOn;
    if (strcmp(args, "on") == 0) {
        on = TRUE;
    } else if (strcmp(args, "off") == 0) {
        on = FALSE;
    } else if (args[0] != '\0') {
        ModConsole_Add(MOD_LOG_WARN, "console", "boxes [on|off]");
        return;
    }
    BoxView_Set(on);
    ModConsole_Add(MOD_LOG_INFO, "console", on ? "box view on: collision yellow, test points magenta, hurtbox cyan, attack red"
                                               : "box view off");
}

static void Cmd_Clear(const char *args)
{
    (void)args;
    ModConsole_Clear();
}

static void Cmd_Help(const char *args)
{
    (void)args;
    for (size_t i = 0; i < ARRAY_COUNT(kCommands); i++) {
        ModConsole_Add(MOD_LOG_INFO, "console", kCommands[i].help);
    }
}

static void Cmd_Log(const char *args)
{
    (void)args;
    const char *p = ModConsole_LogPath();
    ModConsole_Add(MOD_LOG_INFO, "console", (p != NULL && p[0] != '\0') ? p : "(mod_errors.log not initialized)");
}

bool32 ModConsole_Run(const char *line)
{
    char word[CONSOLE_INPUT_LEN];
    const char *args;
    size_t n = 0;
    while (*line == ' ') {
        line++;
    }
    while (line[n] != '\0' && line[n] != ' ' && n + 1 < sizeof(word)) {
        word[n] = line[n];
        n++;
    }
    word[n] = '\0';
    args = line + n;
    while (*args == ' ') {
        args++;
    }
    if (word[0] == '\0') {
        return TRUE;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kCommands); i++) {
        if (strcmp(word, kCommands[i].name) == 0) {
            kCommands[i].run(args);
            return TRUE;
        }
    }
    {
        char msg[CONSOLE_INPUT_LEN + 48];
        snprintf(msg, sizeof(msg), "no command '%s' (help lists them)", word);
        ModConsole_Add(MOD_LOG_WARN, "console", msg);
    }
    return FALSE;
}

void ModConsole_TypeText(const char *text)
{
    for (; sOpen && text != NULL && *text != '\0'; text++) {
        if ((unsigned char)*text >= 0x20 && (unsigned char)*text < 0x7F && sInputLen + 1 < CONSOLE_INPUT_LEN) {
            sInput[sInputLen++] = *text;
            sInput[sInputLen] = '\0';
        }
    }
}

void ModConsole_Backspace(void)
{
    if (sInputLen > 0) {
        sInput[--sInputLen] = '\0';
    }
}

void ModConsole_Submit(void)
{
    char line[CONSOLE_INPUT_LEN + 4];
    if (sInputLen == 0) {
        return;
    }
    snprintf(line, sizeof(line), "> %s", sInput);
    ModConsole_Add(MOD_LOG_DEBUG, "console", line);
    snprintf(line, sizeof(line), "%s", sInput);
    sInputLen = 0;
    sInput[0] = '\0';
    ModConsole_Run(line);
}

/* ---- Wrapped multi-line rendering ---- */

typedef struct {
    u16 col;
    char text[256];
} VisualRow;

static void PushVisualRow(VisualRow *ring, int maxRows, int *totalRows, u16 col, const char *seg, size_t len)
{
    if (maxRows <= 0) {
        return;
    }
    VisualRow *dst = &ring[(*totalRows) % maxRows];
    (*totalRows)++;
    dst->col = col;
    if (len >= sizeof(dst->text)) {
        len = sizeof(dst->text) - 1;
    }
    if (len > 0) {
        memcpy(dst->text, seg, len);
    }
    dst->text[len] = '\0';
}

static void AppendWrappedString(VisualRow *ring, int maxRows, int *totalRows, u16 col, int maxPx, const char *str)
{
    if (str == NULL) {
        return;
    }
    const char *p = str;
    while (*p != '\0') {
        const char *nl = strchr(p, '\n');
        size_t segLen = (nl != NULL) ? (size_t)(nl - p) : strlen(p);
        if (segLen == 0) {
            PushVisualRow(ring, maxRows, totalRows, col, "", 0);
        } else {
            size_t pos = 0;
            while (pos < segLen) {
                char probe[256];
                size_t rem = segLen - pos;
                size_t maxChunk = (rem < sizeof(probe) - 1) ? rem : (sizeof(probe) - 1);
                size_t take = 0;
                size_t lastSpace = 0;

                for (size_t k = 1; k <= maxChunk; k++) {
                    probe[k - 1] = p[pos + k - 1];
                    probe[k] = '\0';
                    if (UiDraw_MeasureText(probe) > maxPx && k > 1) {
                        break;
                    }
                    take = k;
                    if (p[pos + k - 1] == ' ') {
                        lastSpace = k;
                    }
                }
                if (take == 0) {
                    take = 1;
                }
                if (pos + take < segLen && lastSpace > 1) {
                    take = lastSpace;
                }
                PushVisualRow(ring, maxRows, totalRows, col, p + pos, take);
                pos += take;
                while (pos < segLen && p[pos] == ' ' && take == lastSpace) {
                    pos++;
                }
            }
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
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
    int rows = (fbH - 4) / UI_DRAW_FONT_HEIGHT - 2; /* the title above, the command line below */
    if (rows < 1) {
        rows = 1;
    }
    /* dim the game and whatever is on the overlay; both stay visible behind the log */
    UiDraw_FillRectAlpha(fb, fbW, fbH, 0, 0, fbW, fbH, black, 176);
    char title[64];
    snprintf(title, sizeof(title), "MOD CONSOLE  %d ERRORS", sErrors);
    UiDraw_Text(fb, fbW, fbH, 3, 2, fbW, title, yellow, yellow, black, TRUE, UI_DRAW_OPAQUE);

    VisualRow *ring = (VisualRow *)calloc((size_t)rows, sizeof(VisualRow));
    if (ring != NULL) {
        int totalRows = 0;
        int maxPx = fbW - 6;
        if (maxPx < 24) {
            maxPx = 24;
        }
        for (int i = 0; i < sCount; i++) {
            const ConsoleLine *line = LineAt(i);
            if (line == NULL) {
                continue;
            }
            u16 col = (line->level == MOD_LOG_ERROR) ? red : (line->level == MOD_LOG_WARN) ? yellow : (line->level == MOD_LOG_DEBUG) ? grey : white;
            const char *txt = (line->text != NULL) ? line->text : "";
            size_t fullLen = strlen(line->mod) + 2 + strlen(txt);
            char *combined = (char *)malloc(fullLen + 1);
            if (combined != NULL) {
                snprintf(combined, fullLen + 1, "%s: %s", line->mod, txt);
                AppendWrappedString(ring, rows, &totalRows, col, maxPx, combined);
                free(combined);
            }
        }

        int shown = (totalRows < rows) ? totalRows : rows;
        int start = (totalRows > rows) ? (totalRows - rows) : 0;
        for (int i = 0; i < shown; i++) {
            const VisualRow *vr = &ring[(start + i) % rows];
            UiDraw_Text(fb, fbW, fbH, 3, 2 + (i + 1) * UI_DRAW_FONT_HEIGHT, fbW - 2, vr->text, vr->col, vr->col, black, TRUE,
                        UI_DRAW_OPAQUE);
        }
        free(ring);
    }

    {
        /* the command line, at the bottom */
        char prompt[CONSOLE_INPUT_LEN + 4];
        snprintf(prompt, sizeof(prompt), "> %s_", sInput);
        UiDraw_Text(fb, fbW, fbH, 3, fbH - UI_DRAW_FONT_HEIGHT - 2, fbW - 2, prompt, yellow, yellow, black, TRUE, UI_DRAW_OPAQUE);
    }
    return TRUE;
}
