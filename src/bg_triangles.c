#include <stdlib.h> // abs()
#include <string.h>

#include "global.h"
#include "core.h"
#include "trig.h"
#include "flags.h"

/* TODO: Rename this module to something background-related */
#include "bg_triangles.h"

/* No asm block needed, better for optimization */
#define MATCH_BREAK

#define IncCursor(cur, offset) (int_vcount *)(((u8 *)(cur)) + (offset))

#if 0 // SA1
#elif 0 // SA2
const u16 gUnknown_080984F4[] = {
    // Zone 1
    0x0001,
    0x0001,
    0x2430,
    0x0000,

    // Zone 2
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 3
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone 4
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 5
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone 6
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 7
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone Extra
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Dummies?
    0x0200,
    0x0098,
};
#else // SA3
#endif

typedef struct {
    s16 x;
    s16 y;
} Unknown;

void sa2__sub_8005C54(u8 bg, u16 arg1, u16 arg2, u8 arg3, u8 arg4, s16 arg5, u16 arg6, u8 arg7, u16 arg8)
{
    s8 dir = 1;
    s16 uArg5 = arg5;
    s16 dx1, dx2;
    u16 *cursor;
    u16 val;
    s16 rem;

    if (arg5 == 0 || arg5 == 0x100) {
        gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
        return;
    }

    dx1 = arg6 - arg1;
    dx2 = arg2 - arg6;

    if (arg5 < 0) {
        dir = -1;
        uArg5 = -arg5;
        arg2 = arg6 + dx1;
        arg1 = arg6 - dx2;
        dx1 ^= dx2;
        dx2 ^= dx1;
        dx1 ^= dx2;
    }

    {
        s32 prod1 = ((s16)dx1 * (s16)uArg5) >> 8;
        if (prod1 < (arg7 - arg3)) {
            u8 endY = (s16)arg7 - (((((s16)uArg5 << 8) * (s16)dx1) << 8) >> 24);
            cursor = &((u16 *)gBgOffsetsHBlankPrimary)[arg3 * 2];
            val = (arg1 - arg3) & 0x1FF;
            for (; arg3 < endY; arg3++) {
                *cursor++ = arg8;
                *cursor++ = val--;
            }
        }
    }

    if (((s16)dx2 * (s16)uArg5) >> 8 < (arg4 - arg7)) {
        u8 y = (s16)arg7 + (((((s16)uArg5 << 8) * (s16)dx2) << 8) >> 24);
        u8 end = arg4;
        arg4 = y;
        cursor = &((u16 *)gBgOffsetsHBlankPrimary)[y * 2];
        val = (arg2 - y) & 0x1FF;
        for (; y < end; y++) {
            *cursor++ = arg8;
            *cursor++ = val--;
        }
    }

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = (void *)((u8 *)&REG_BG0HOFS + (bg << 2));
    gHBlankCopySize = 4;

    {
        s32 dy = arg7 - arg3;
        s32 dy8;
        s32 divRes;
        s32 xBase;
        u8 y;

        cursor = &((u16 *)gBgOffsetsHBlankPrimary)[arg3 * 2];
        dy8 = dy << 8;
        divRes = ((dy << 16) / (s16)uArg5) >> 8;

        if (dir != -1) {
            xBase = arg6 - divRes;
        } else {
            xBase = arg6 + divRes;
        }

        val = (xBase - arg3) & 0x1FF;
        rem = dy8 - (s16)uArg5 * divRes;
        if ((s16)rem != 0) {
            val -= dir;
            rem = (s16)uArg5 - (s16)rem;
        }

        if ((s16)uArg5 > 256) {
            for (y = arg3; y < arg4; y++) {
                *cursor++ = arg8;
                *cursor++ = val;
                val--;
                rem += 256;
                while ((s16)rem > (s16)uArg5) {
                    val += dir;
                    rem -= (s16)uArg5;
                }
                val &= 0x1FF;
            }
        } else {
            s16 step;
            u32 d = ((u32)0x10000 / (u32)(s16)uArg5) >> 8;
            u16 d16;
            d &= 0xFF;
            step = 256 - d * (s16)uArg5;
            d16 = d - 1;
            if (dir == -1) {
                d16 = -(((s32)d16 << 16) + 0x20000) >> 16;
            }
            for (y = arg3; y < arg4; y++) {
                *cursor++ = arg8;
                *cursor++ = val;
                val += d16;
                rem += step;
                while ((s16)rem > (s16)uArg5) {
                    val += dir;
                    rem -= (s16)uArg5;
                }
                val &= 0x1FF;
            }
        }
    }
}

static inline void WriteWinScanline(int_vcount *baseCursor, s32 y, s16 left, s16 right)
{
    if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
        int_vcount *row = IncCursor(baseCursor, y * gHBlankCopySize);
        row[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
        row[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
    }
}

void sa2__sub_8005FB4(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            s16 startX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, startX, param1);
                    y++;
                    startX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, startX, param1);
        } else {
            s16 endX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param1, endX);
                    y++;
                    endX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, param1, endX);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_8006228)(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param5, param1);
                    y++;
                }
            }
            WriteWinScanline(baseCursor, y, param5, param1);
        } else {
            s16 endX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param5, endX);
                    y++;
                    endX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, param5, endX);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param5, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param5, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_80064A8)(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            s16 startX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, startX, param5);
                    y++;
                    startX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, startX, param5);
        } else {
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param1, param5);
                    y++;
                }
            }
            WriteWinScanline(baseCursor, y, param1, param5);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param5);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param5);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void sa2__sub_800672C(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
    s16 sp4[2];
    s16 sp8[2];
    s16 spC[2];
    s16 sp10[2];
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount y;
    int_vcount maxVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg > 1) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk4 - arg1->unk0);
    sp4[1] = (arg1->unk5 - arg1->unk1);
    spC[1] = (ABS(sp0[1]) * 2);
    // TODO: Fake-match (swaps [sp+0x24]/[sp+0x28] spill slots)
    MATCH_BREAK;
    sp10[1] = (ABS(sp4[1]) * 2);

    sp14[1] = arg1->unk0;
    sp14[0] = arg1->unk0;
    y = arg1->unk1;
    cursor = IncCursor(cursor, y * gHBlankCopySize);
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    maxVal = MIN(arg1->unk3, arg1->unk5);

    while (y < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0)
                    sp14[0]--;
                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;
                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0)
                    sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        y++;
    }

    if (arg1->unk3 != arg1->unk5) {
        if (maxVal == arg1->unk3) {
            sp0[0] = arg1->unk6 - arg1->unk2;
            sp4[0] = arg1->unk7 - arg1->unk3;
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
            maxVal = arg1->unk5;

            while (y < maxVal) {
                cursor[0] = sp14[1];
                cursor[1] = sp14[0];
                sp8[0] += spC[0];
                sp8[1] += spC[1];

                while (sp8[0] >= 0) {
                    if (sp0[0] > 0) {
                        sp14[0]++;
                        sp8[0] -= sp10[0];
                    } else {
                        if (sp14[0] != 0)
                            sp14[0]--;
                        sp8[0] -= sp10[0];
                        if (sp8[0] >= 0) {
                            cursor[1] = sp14[0];
                        }
                    }
                    MATCH_BREAK;
                }

                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;
                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0)
                            sp14[1]--;
                        sp8[1] -= sp10[1];
                    }
                    MATCH_BREAK;
                }

                cursor = IncCursor(cursor, gHBlankCopySize);
                y++;
            }

            sp0[1] = arg1->unk6 - arg1->unk4;
            sp4[1] = arg1->unk7 - arg1->unk5;
            spC[1] = (ABS(sp0[1]) * 2);
            MATCH_BREAK;
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
            maxVal = arg1->unk7;
        } else {
            sp0[1] = arg1->unk6 - arg1->unk4;
            sp4[1] = arg1->unk7 - arg1->unk5;
            spC[1] = (ABS(sp0[1]) * 2);
            MATCH_BREAK;
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
            maxVal = arg1->unk3;

            while (y < maxVal) {
                cursor[0] = sp14[1];
                cursor[1] = sp14[0];
                sp8[0] += spC[0];
                sp8[1] += spC[1];

                while (sp8[0] >= 0) {
                    if (sp0[0] > 0) {
                        sp14[0]++;
                        sp8[0] -= sp10[0];
                    } else {
                        if (sp14[0] != 0)
                            sp14[0]--;
                        sp8[0] -= sp10[0];
                        if (sp8[0] >= 0) {
                            cursor[1] = sp14[0];
                        }
                    }
                    MATCH_BREAK;
                }

                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;
                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0)
                            sp14[1]--;
                        sp8[1] -= sp10[1];
                    }
                    MATCH_BREAK;
                }

                cursor = IncCursor(cursor, gHBlankCopySize);
                y++;
            }

            sp0[0] = arg1->unk6 - arg1->unk2;
            sp4[0] = arg1->unk7 - arg1->unk3;
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
            maxVal = arg1->unk7;
        }
    } else {
        sp0[0] = arg1->unk6 - arg1->unk2;
        sp4[0] = arg1->unk7 - arg1->unk3;
        spC[0] = (ABS(sp0[0]) * 2);
        sp10[0] = (ABS(sp4[0]) * 2);
        sp8[0] = -sp4[0];
        sp14[0] = arg1->unk2;
        sp0[1] = arg1->unk6 - arg1->unk4;
        sp4[1] = arg1->unk7 - arg1->unk5;
        spC[1] = (ABS(sp0[1]) * 2);
        MATCH_BREAK;
        sp10[1] = (ABS(sp4[1]) * 2);
        sp8[1] = -sp4[1];
        sp14[1] = arg1->unk4;
        maxVal = arg1->unk7;
    }

    while (y < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0)
                    sp14[0]--;
                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;
                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0)
                    sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        y++;
    }
}

void SA2_LABEL(sub_8006DB4)(u8 bg, int_vcount *arg1, s32 unused, s32 arg3)
{
    s16 sp0[2];
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
    int_vcount sp14[2];
    int_vcount maxVal;
    int_vcount minVal;
    int_vcount *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1[1], arg1[5]);
    maxVal = MAX(arg1[1], arg1[5]);
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1[2] - arg1[0]);
    sp4[0] = (arg1[3] - arg1[1]);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1[6] - arg1[4]);
    sp4[1] = (arg1[7] - arg1[5]);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1[0];
    sp14[1] = arg1[4];
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    if ((minVal != maxVal) && (arg1[1] < arg1[5])) {
        while (minVal < maxVal) {
            cursor[0] = arg3;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    if (arg3 > sp14[0]) {
                        sp14[0]++;
                    }
                    sp8[0] -= sp10[0];
                } else {
                    if (sp14[0] != 0) {
                        sp14[0]--;
                    }

                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];
            if (sp8[1] >= 0) {
                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        if (arg3 > sp14[1]) {
                            sp14[1]++;
                        }

                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0) {
                            sp14[1]--;
                        }
                        sp8[1] -= sp10[1];
                    }

                    MATCH_BREAK;
                }
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }

    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }
    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                if (arg3 > sp14[0]) {
                    sp14[0]++;
                }
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0) {
                    sp14[0]--;
                }

                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }
        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                if (arg3 > sp14[1]) {
                    sp14[1]++;
                }

                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0) {
                    sp14[1]--;
                }
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }

    maxVal = MAX(arg1[3], arg1[7]);
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }

    if (arg1[3] <= arg1[7]) {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];

            while (sp8[1] >= 0) {
                if (sp0[1] > 0) {
                    if (arg3 > sp14[1]) {
                        sp14[1]++;
                    }
                    sp8[1] -= sp10[1];
                    if (sp8[1] >= 0) {
                        cursor[0] = (sp14[1] + 1);
                    }
                } else {
                    if (sp14[1] != 0) {
                        sp14[1]--;
                    }
                    sp8[1] -= sp10[1];
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = arg3;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    if (arg3 > sp14[0]) {
                        sp14[0]++;
                    }
                    sp8[0] = (sp8[0] - sp10[0]);
                } else {
                    if (sp14[0] != 0) {
                        sp14[0]--;
                    }
                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }
}

// When this function is called, the background layer that is
// "lightened" by spot lights is fully lit.
void SA2_LABEL(sub_800724C)(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1->unk1, arg1->unk5);
    maxVal = MAX(arg1->unk1, arg1->unk5);

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk6 - arg1->unk4);
    sp4[1] = (arg1->unk7 - arg1->unk5);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1->unk0;
    sp14[1] = arg1->unk4;
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    if ((minVal != maxVal) && (arg1->unk1 < arg1->unk5)) {
        while (minVal < maxVal) {
            cursor[0] = DISPLAY_WIDTH;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    sp14[0]++;
                    sp8[0] -= sp10[0];
                } else {
                    sp14[0]--;

                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];
            if (sp8[1] >= 0) {
                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;

                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        sp14[1]--;
                        sp8[1] -= sp10[1];
                    }

                    MATCH_BREAK;
                }
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }

    maxVal = MIN(arg1->unk3, arg1->unk7);

    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                sp14[0]--;

                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;

                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }
}

// TODO: param2 might be horizontal
void sa2__sub_80075D0(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, u16 param5)
{
    int_vcount *cursor;
    s32 r1;
    u32 sb = (u32)param5 * (u32)param5;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = param4;
    if ((r1 - param1) > (s32)param5) {
        param1 = param4 - param5;
    }
    if ((param2 - r1) > (s32)param5) {
        param2 = param4 + param5;
    }

    if (param1 < 0) {
        param1 = 0;
    }
    if (param2 > (s16)DISPLAY_HEIGHT) {
        param2 = DISPLAY_HEIGHT;
    }

    cursor = IncCursor(cursor, param1 * gHBlankCopySize);

    for (; param1 < param2; param1++) {
        s32 num = param1 - param4;
        s32 sqrtRes = Sqrt(sb - (u32)(num * num));

        r1 = param3 + sqrtRes;
        cursor[0] = (int_vcount)CLAMP(r1, 0, (s32)DISPLAY_WIDTH);

        r1 = param3 - sqrtRes;
        cursor[1] = (int_vcount)CLAMP(r1, 0, (s32)DISPLAY_WIDTH);

        cursor = IncCursor(cursor, gHBlankCopySize);
    }
}

void sa2__sub_8007738(u8 bg, int_vcount minY, int_vcount maxY, u16 param3, u8 param4, u8 param5, u16 param6, u8 param7, u8 param8,
                      s16 param9, s16 param10)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    while (minY < maxY) {
        *cursor = (((SIN(param3 & ONE_CYCLE) * param4) >> 14) + param9) & 0x1FF;
        cursor++;
        *cursor = (((SIN(param6 & ONE_CYCLE) * param7) >> 14) + param10) & 0x1FF;
        cursor++;

        param3 += param5;
        param6 += param8;

        minY++;
    }
}

void sa2__sub_8007858(u8 param0, int_vcount minY, int_vcount maxY, u16 param3, u16 param4)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[param0 * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    param4 = (param4 - minY) & 0x1FF;
    param3 &= 0x1FF;

    while (minY < maxY) {
        *cursor = param3;
        cursor++;
        *cursor = param4--;
        cursor++;

        minY++;
    }
}

void sa2__sub_80078D4(u8 bg, int_vcount minY, int_vcount maxY, u16 offsetEven, u16 offsetOdd)
{
    s32 fillVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    if (minY < maxY) {
        fillVal = (offsetEven %= 512u) | ((offsetOdd % 512u) << 16);

        DmaFill32(3, fillVal, &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2], (maxY - minY) * 4);
    }
}

void sa2__sub_8007958(u8 bg, int_vcount minY, int_vcount maxY, s16 param3, s8 param4, u16 param5, u16 param6)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    while (minY < maxY) {
        *cursor = (param3 + param5) & 0x1FF;
        cursor++;
        *cursor = param6;
        cursor++;

        param3 = -(param3 + param4);
        param4 = -param4;

        minY++;
    }
}

void sa2__sub_8007A08(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    param1 = CLAMP(param1, 0, (s32)DISPLAY_WIDTH);
    param3 = CLAMP(param3, 0, (s32)DISPLAY_WIDTH);
    param2 = CLAMP(param2, 0, (s32)DISPLAY_HEIGHT);
    param4 = CLAMP(param4, 0, (s32)DISPLAY_HEIGHT);

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);
    while (param2 < param4) {
        cursor[0] = (int_vcount)param3;
        cursor[1] = (int_vcount)param1;
        cursor = IncCursor(cursor, gHBlankCopySize);
        param2++;
    }
}

