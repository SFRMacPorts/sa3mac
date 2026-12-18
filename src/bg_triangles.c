#include <stdlib.h> // abs()
#include <string.h>

#include "global.h"
#include "core.h"
#include "trig.h"
#include "flags.h"

/* TODO: Rename this module to something background-related */
#include "bg_triangles.h"

/* No asm block needed, better for optimization */
#define CODEGEN_BARRIER

#define HBLANK_ROW_ADVANCE(cur, offset) (int_vcount *)(((u8 *)(cur)) + (offset))

#if 0 // SA1
#elif 0 // SA2
const u16 kHBlankFxPerZoneWords[] = {
    // ZONE_LOOP_VAR 1
    0x0001,
    0x0001,
    0x2430,
    0x0000,

    // ZONE_LOOP_VAR 2
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // ZONE_LOOP_VAR 3
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // ZONE_LOOP_VAR 4
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // ZONE_LOOP_VAR 5
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // ZONE_LOOP_VAR 6
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // ZONE_LOOP_VAR 7
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // ZONE_LOOP_VAR Extra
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
} HBlankFxPoint;

void HBlankFx_ScaleBgVertically(u8 bg, u16 srcRowTop, u16 srcRowBottom, u8 topY, u8 bottomY, s16 qScale, u16 srcRowPivot, u8 pivotY, u16 scrollX)
{
    s8 dir = 1;
    s16 qScaleAbs = qScale;
    s16 dx1, dx2;
    u16 *cursor;
    u16 val;
    s16 rem;

    if (qScale == 0 || qScale == 0x100) {
        gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
        return;
    }

    dx1 = srcRowPivot - srcRowTop;
    dx2 = srcRowBottom - srcRowPivot;

    if (qScale < 0) {
        dir = -1;
        qScaleAbs = -qScale;
        srcRowBottom = srcRowPivot + dx1;
        srcRowTop = srcRowPivot - dx2;
        dx1 ^= dx2;
        dx2 ^= dx1;
        dx1 ^= dx2;
    }

    {
        s32 prod1 = ((s16)dx1 * (s16)qScaleAbs) >> 8;
        if (prod1 < (pivotY - topY)) {
            u8 endY = (s16)pivotY - (((((s16)qScaleAbs << 8) * (s16)dx1) << 8) >> 24);
            cursor = &((u16 *)gHBlankScrollFront)[topY * 2];
            val = (srcRowTop - topY) & 0x1FF;
            for (; topY < endY; topY++) {
                *cursor++ = scrollX;
                *cursor++ = val--;
            }
        }
    }

    if (((s16)dx2 * (s16)qScaleAbs) >> 8 < (bottomY - pivotY)) {
        u8 y = (s16)pivotY + (((((s16)qScaleAbs << 8) * (s16)dx2) << 8) >> 24);
        u8 end = bottomY;
        bottomY = y;
        cursor = &((u16 *)gHBlankScrollFront)[y * 2];
        val = (srcRowBottom - y) & 0x1FF;
        for (; y < end; y++) {
            *cursor++ = scrollX;
            *cursor++ = val--;
        }
    }

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)((u8 *)&REG_BG0HOFS + (bg << 2));
    gHBlankDmaBytes = 4;

    {
        s32 dy = pivotY - topY;
        s32 dy8;
        s32 divRes;
        s32 xBase;
        u8 y;

        cursor = &((u16 *)gHBlankScrollFront)[topY * 2];
        dy8 = dy << 8;
        divRes = ((dy << 16) / (s16)qScaleAbs) >> 8;

        if (dir != -1) {
            xBase = srcRowPivot - divRes;
        } else {
            xBase = srcRowPivot + divRes;
        }

        val = (xBase - topY) & 0x1FF;
        rem = dy8 - (s16)qScaleAbs * divRes;
        if ((s16)rem != 0) {
            val -= dir;
            rem = (s16)qScaleAbs - (s16)rem;
        }

        if ((s16)qScaleAbs > 256) {
            for (y = topY; y < bottomY; y++) {
                *cursor++ = scrollX;
                *cursor++ = val;
                val--;
                rem += 256;
                while ((s16)rem > (s16)qScaleAbs) {
                    val += dir;
                    rem -= (s16)qScaleAbs;
                }
                val &= 0x1FF;
            }
        } else {
            s16 step;
            u32 d = ((u32)0x10000 / (u32)(s16)qScaleAbs) >> 8;
            u16 d16;
            d &= 0xFF;
            step = 256 - d * (s16)qScaleAbs;
            d16 = d - 1;
            if (dir == -1) {
                d16 = -(((s32)d16 << 16) + 0x20000) >> 16;
            }
            for (y = topY; y < bottomY; y++) {
                *cursor++ = scrollX;
                *cursor++ = val;
                val += d16;
                rem += step;
                while ((s16)rem > (s16)qScaleAbs) {
                    val += dir;
                    rem -= (s16)qScaleAbs;
                }
                val &= 0x1FF;
            }
        }
    }
}

static inline void WriteWinScanline(int_vcount *baseCursor, s32 y, s16 left, s16 right)
{
    if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
        int_vcount *row = HBLANK_ROW_ADVANCE(baseCursor, y * gHBlankDmaBytes);
        row[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
        row[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
    }
}

void HBlankFx_DrawWindowLine(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gHBlankScrollFront)[2] : &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (void *)&REG_WIN0H;
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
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

void HBlankFx_FillWindowLeftOfLine(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gHBlankScrollFront)[2] : &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (void *)&REG_WIN0H;
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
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

void HBlankFx_FillWindowRightOfLine(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gHBlankScrollFront)[2] : &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (void *)&REG_WIN0H;
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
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

void HBlankFx_FillWindowQuad(u8 bg, HBlankFxTriangleEdges *quad)
{
    s16 edgeDx[2];
    s16 edgeDy[2];
    s16 edgeError[2];
    s16 edgeAbsDx2[2];
    s16 edgeAbsDy2[2];
    int_vcount edgeX[2];
    int_vcount *cursor;
    int_vcount y;
    int_vcount maxVal;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg > 1) {
        gHBlankDmaBytes = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gHBlankScrollFront)[2];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gHBlankScrollFront)[0];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankDmaBytes = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gHBlankScrollFront)[0];

        if (bg & 1) {
            gHBlankDmaDest = (void *)&REG_WIN1H;
        } else {
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    }

    edgeDx[0] = (quad->leftBottomX - quad->leftTopX);
    edgeDy[0] = (quad->leftBottomY - quad->leftTopY);
    edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
    edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
    edgeDx[1] = (quad->rightTopX - quad->leftTopX);
    edgeDy[1] = (quad->rightTopY - quad->leftTopY);
    edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
    // TODO: Fake-match (swaps [sp+0x24]/[sp+0x28] spill slots)
    CODEGEN_BARRIER;
    edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);

    edgeX[1] = quad->leftTopX;
    edgeX[0] = quad->leftTopX;
    y = quad->leftTopY;
    cursor = HBLANK_ROW_ADVANCE(cursor, y * gHBlankDmaBytes);
    edgeError[0] = -edgeDy[0];
    edgeError[1] = -edgeDy[1];

    maxVal = MIN(quad->leftBottomY, quad->rightTopY);

    while (y < maxVal) {
        cursor[0] = edgeX[1];
        cursor[1] = edgeX[0];
        edgeError[0] += edgeAbsDx2[0];
        edgeError[1] += edgeAbsDx2[1];

        while (edgeError[0] >= 0) {
            if (edgeDx[0] > 0) {
                edgeX[0]++;
                edgeError[0] -= edgeAbsDy2[0];
            } else {
                if (edgeX[0] != 0)
                    edgeX[0]--;
                edgeError[0] -= edgeAbsDy2[0];
                if (edgeError[0] >= 0) {
                    cursor[1] = edgeX[0];
                }
            }
            CODEGEN_BARRIER;
        }

        while (edgeError[1] >= 0) {
            if (edgeDx[1] > 0) {
                edgeX[1]++;
                edgeError[1] -= edgeAbsDy2[1];
                if (edgeError[1] >= 0) {
                    cursor[0] = (edgeX[1] + 1);
                }
            } else {
                if (edgeX[1] != 0)
                    edgeX[1]--;
                edgeError[1] -= edgeAbsDy2[1];
            }
            CODEGEN_BARRIER;
        }

        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
        y++;
    }

    if (quad->leftBottomY != quad->rightTopY) {
        if (maxVal == quad->leftBottomY) {
            edgeDx[0] = quad->rightBottomX - quad->leftBottomX;
            edgeDy[0] = quad->rightBottomY - quad->leftBottomY;
            edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
            edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
            edgeError[0] = -edgeDy[0];
            edgeX[0] = quad->leftBottomX;
            maxVal = quad->rightTopY;

            while (y < maxVal) {
                cursor[0] = edgeX[1];
                cursor[1] = edgeX[0];
                edgeError[0] += edgeAbsDx2[0];
                edgeError[1] += edgeAbsDx2[1];

                while (edgeError[0] >= 0) {
                    if (edgeDx[0] > 0) {
                        edgeX[0]++;
                        edgeError[0] -= edgeAbsDy2[0];
                    } else {
                        if (edgeX[0] != 0)
                            edgeX[0]--;
                        edgeError[0] -= edgeAbsDy2[0];
                        if (edgeError[0] >= 0) {
                            cursor[1] = edgeX[0];
                        }
                    }
                    CODEGEN_BARRIER;
                }

                while (edgeError[1] >= 0) {
                    if (edgeDx[1] > 0) {
                        edgeX[1]++;
                        edgeError[1] -= edgeAbsDy2[1];
                        if (edgeError[1] >= 0) {
                            cursor[0] = (edgeX[1] + 1);
                        }
                    } else {
                        if (edgeX[1] != 0)
                            edgeX[1]--;
                        edgeError[1] -= edgeAbsDy2[1];
                    }
                    CODEGEN_BARRIER;
                }

                cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
                y++;
            }

            edgeDx[1] = quad->rightBottomX - quad->rightTopX;
            edgeDy[1] = quad->rightBottomY - quad->rightTopY;
            edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
            CODEGEN_BARRIER;
            edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);
            edgeError[1] = -edgeDy[1];
            edgeX[1] = quad->rightTopX;
            maxVal = quad->rightBottomY;
        } else {
            edgeDx[1] = quad->rightBottomX - quad->rightTopX;
            edgeDy[1] = quad->rightBottomY - quad->rightTopY;
            edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
            CODEGEN_BARRIER;
            edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);
            edgeError[1] = -edgeDy[1];
            edgeX[1] = quad->rightTopX;
            maxVal = quad->leftBottomY;

            while (y < maxVal) {
                cursor[0] = edgeX[1];
                cursor[1] = edgeX[0];
                edgeError[0] += edgeAbsDx2[0];
                edgeError[1] += edgeAbsDx2[1];

                while (edgeError[0] >= 0) {
                    if (edgeDx[0] > 0) {
                        edgeX[0]++;
                        edgeError[0] -= edgeAbsDy2[0];
                    } else {
                        if (edgeX[0] != 0)
                            edgeX[0]--;
                        edgeError[0] -= edgeAbsDy2[0];
                        if (edgeError[0] >= 0) {
                            cursor[1] = edgeX[0];
                        }
                    }
                    CODEGEN_BARRIER;
                }

                while (edgeError[1] >= 0) {
                    if (edgeDx[1] > 0) {
                        edgeX[1]++;
                        edgeError[1] -= edgeAbsDy2[1];
                        if (edgeError[1] >= 0) {
                            cursor[0] = (edgeX[1] + 1);
                        }
                    } else {
                        if (edgeX[1] != 0)
                            edgeX[1]--;
                        edgeError[1] -= edgeAbsDy2[1];
                    }
                    CODEGEN_BARRIER;
                }

                cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
                y++;
            }

            edgeDx[0] = quad->rightBottomX - quad->leftBottomX;
            edgeDy[0] = quad->rightBottomY - quad->leftBottomY;
            edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
            edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
            edgeError[0] = -edgeDy[0];
            edgeX[0] = quad->leftBottomX;
            maxVal = quad->rightBottomY;
        }
    } else {
        edgeDx[0] = quad->rightBottomX - quad->leftBottomX;
        edgeDy[0] = quad->rightBottomY - quad->leftBottomY;
        edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
        edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
        edgeError[0] = -edgeDy[0];
        edgeX[0] = quad->leftBottomX;
        edgeDx[1] = quad->rightBottomX - quad->rightTopX;
        edgeDy[1] = quad->rightBottomY - quad->rightTopY;
        edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
        CODEGEN_BARRIER;
        edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);
        edgeError[1] = -edgeDy[1];
        edgeX[1] = quad->rightTopX;
        maxVal = quad->rightBottomY;
    }

    while (y < maxVal) {
        cursor[0] = edgeX[1];
        cursor[1] = edgeX[0];
        edgeError[0] += edgeAbsDx2[0];
        edgeError[1] += edgeAbsDx2[1];

        while (edgeError[0] >= 0) {
            if (edgeDx[0] > 0) {
                edgeX[0]++;
                edgeError[0] -= edgeAbsDy2[0];
            } else {
                if (edgeX[0] != 0)
                    edgeX[0]--;
                edgeError[0] -= edgeAbsDy2[0];
                if (edgeError[0] >= 0) {
                    cursor[1] = edgeX[0];
                }
            }
            CODEGEN_BARRIER;
        }

        while (edgeError[1] >= 0) {
            if (edgeDx[1] > 0) {
                edgeX[1]++;
                edgeError[1] -= edgeAbsDy2[1];
                if (edgeError[1] >= 0) {
                    cursor[0] = (edgeX[1] + 1);
                }
            } else {
                if (edgeX[1] != 0)
                    edgeX[1]--;
                edgeError[1] -= edgeAbsDy2[1];
            }
            CODEGEN_BARRIER;
        }

        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
        y++;
    }
}

void HBlankFx_FillWindowBetweenEdgesClamped(u8 bg, int_vcount *vertexCoords, s32 unused, s32 maxX)
{
    s16 edgeDx[2];
    s16 edgeDy[2] = { 1, 1 };
    s16 edgeError[2];
    s16 edgeAbsDx2[2] = { 0 };
    s16 edgeAbsDy2[2] = { 0 };
    int_vcount edgeX[2];
    int_vcount maxVal;
    int_vcount minVal;
    int_vcount *cursor;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gHBlankScrollFront)[2];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gHBlankScrollFront)[0];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        cursor = &((int_vcount *)gHBlankScrollFront)[0];

        if (bg & 1) {
            gHBlankDmaDest = (void *)&REG_WIN1H;
        } else {
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(vertexCoords[1], vertexCoords[5]);
    maxVal = MAX(vertexCoords[1], vertexCoords[5]);
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }

    cursor = HBLANK_ROW_ADVANCE(cursor, minVal * gHBlankDmaBytes);
    edgeDx[0] = (vertexCoords[2] - vertexCoords[0]);
    edgeDy[0] = (vertexCoords[3] - vertexCoords[1]);
    edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
    edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
    edgeDx[1] = (vertexCoords[6] - vertexCoords[4]);
    edgeDy[1] = (vertexCoords[7] - vertexCoords[5]);

    edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
    edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);
    edgeX[0] = vertexCoords[0];
    edgeX[1] = vertexCoords[4];
    edgeError[0] = -edgeDy[0];
    edgeError[1] = -edgeDy[1];

    if ((minVal != maxVal) && (vertexCoords[1] < vertexCoords[5])) {
        while (minVal < maxVal) {
            cursor[0] = maxX;
            cursor[1] = edgeX[0];
            edgeError[0] += edgeAbsDx2[0];

            while (edgeError[0] >= 0) {
                if (edgeDx[0] > 0) {
                    if (maxX > edgeX[0]) {
                        edgeX[0]++;
                    }
                    edgeError[0] -= edgeAbsDy2[0];
                } else {
                    if (edgeX[0] != 0) {
                        edgeX[0]--;
                    }

                    edgeError[0] -= edgeAbsDy2[0];
                    if (edgeError[0] >= 0) {
                        cursor[1] = edgeX[0];
                    }
                }
                CODEGEN_BARRIER;
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = edgeX[1];
            cursor[1] = 0;
            edgeError[1] += edgeAbsDx2[1];
            if (edgeError[1] >= 0) {
                while (edgeError[1] >= 0) {
                    if (edgeDx[1] > 0) {
                        if (maxX > edgeX[1]) {
                            edgeX[1]++;
                        }

                        edgeError[1] -= edgeAbsDy2[1];
                        if (edgeError[1] >= 0) {
                            cursor[0] = (edgeX[1] + 1);
                        }
                    } else {
                        if (edgeX[1] != 0) {
                            edgeX[1]--;
                        }
                        edgeError[1] -= edgeAbsDy2[1];
                    }

                    CODEGEN_BARRIER;
                }
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    }

    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }
    while (minVal < maxVal) {
        cursor[0] = edgeX[1];
        cursor[1] = edgeX[0];
        edgeError[0] += edgeAbsDx2[0];
        edgeError[1] += edgeAbsDx2[1];

        while (edgeError[0] >= 0) {
            if (edgeDx[0] > 0) {
                if (maxX > edgeX[0]) {
                    edgeX[0]++;
                }
                edgeError[0] -= edgeAbsDy2[0];
            } else {
                if (edgeX[0] != 0) {
                    edgeX[0]--;
                }

                edgeError[0] -= edgeAbsDy2[0];
                if (edgeError[0] >= 0) {
                    cursor[1] = edgeX[0];
                }
            }
            CODEGEN_BARRIER;
        }
        while (edgeError[1] >= 0) {
            if (edgeDx[1] > 0) {
                if (maxX > edgeX[1]) {
                    edgeX[1]++;
                }

                edgeError[1] -= edgeAbsDy2[1];
                if (edgeError[1] >= 0) {
                    cursor[0] = (edgeX[1] + 1);
                }
            } else {
                if (edgeX[1] != 0) {
                    edgeX[1]--;
                }
                edgeError[1] -= edgeAbsDy2[1];
            }
            CODEGEN_BARRIER;
        }

        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
        minVal++;
    }

    maxVal = MAX(vertexCoords[3], vertexCoords[7]);
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }

    if (vertexCoords[3] <= vertexCoords[7]) {
        while (minVal < maxVal) {
            cursor[0] = edgeX[1];
            cursor[1] = 0;
            edgeError[1] += edgeAbsDx2[1];

            while (edgeError[1] >= 0) {
                if (edgeDx[1] > 0) {
                    if (maxX > edgeX[1]) {
                        edgeX[1]++;
                    }
                    edgeError[1] -= edgeAbsDy2[1];
                    if (edgeError[1] >= 0) {
                        cursor[0] = (edgeX[1] + 1);
                    }
                } else {
                    if (edgeX[1] != 0) {
                        edgeX[1]--;
                    }
                    edgeError[1] -= edgeAbsDy2[1];
                }
                CODEGEN_BARRIER;
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = maxX;
            cursor[1] = edgeX[0];
            edgeError[0] += edgeAbsDx2[0];

            while (edgeError[0] >= 0) {
                if (edgeDx[0] > 0) {
                    if (maxX > edgeX[0]) {
                        edgeX[0]++;
                    }
                    edgeError[0] = (edgeError[0] - edgeAbsDy2[0]);
                } else {
                    if (edgeX[0] != 0) {
                        edgeX[0]--;
                    }
                    edgeError[0] -= edgeAbsDy2[0];
                    if (edgeError[0] >= 0) {
                        cursor[1] = edgeX[0];
                    }
                }
                CODEGEN_BARRIER;
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    }
}

// When this function is called, the background layer that is
// "lightened" by spot lights is fully lit.
void HBlankFx_FillWindowBetweenEdges(u8 bg, HBlankFxTriangleEdges *quad)
{
    s16 edgeDx[2];
    s16 edgeDy[2] = { 1, 1 };
    s16 edgeError[2];
    s16 edgeAbsDx2[2] = { 0 };
    s16 edgeAbsDy2[2] = { 0 };
    int_vcount edgeX[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gHBlankScrollFront)[2];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gHBlankScrollFront)[0];
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankDmaBytes = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gHBlankScrollFront)[0];

        if (bg & 1) {
            gHBlankDmaDest = (void *)&REG_WIN1H;
        } else {
            gHBlankDmaDest = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(quad->leftTopY, quad->rightTopY);
    maxVal = MAX(quad->leftTopY, quad->rightTopY);

    cursor = HBLANK_ROW_ADVANCE(cursor, minVal * gHBlankDmaBytes);
    edgeDx[0] = (quad->leftBottomX - quad->leftTopX);
    edgeDy[0] = (quad->leftBottomY - quad->leftTopY);
    edgeAbsDx2[0] = (ABS(edgeDx[0]) * 2);
    edgeAbsDy2[0] = (ABS(edgeDy[0]) * 2);
    edgeDx[1] = (quad->rightBottomX - quad->rightTopX);
    edgeDy[1] = (quad->rightBottomY - quad->rightTopY);

    edgeAbsDx2[1] = (ABS(edgeDx[1]) * 2);
    edgeAbsDy2[1] = (ABS(edgeDy[1]) * 2);
    edgeX[0] = quad->leftTopX;
    edgeX[1] = quad->rightTopX;
    edgeError[0] = -edgeDy[0];
    edgeError[1] = -edgeDy[1];

    if ((minVal != maxVal) && (quad->leftTopY < quad->rightTopY)) {
        while (minVal < maxVal) {
            cursor[0] = DISPLAY_WIDTH;
            cursor[1] = edgeX[0];
            edgeError[0] += edgeAbsDx2[0];

            while (edgeError[0] >= 0) {
                if (edgeDx[0] > 0) {
                    edgeX[0]++;
                    edgeError[0] -= edgeAbsDy2[0];
                } else {
                    edgeX[0]--;

                    edgeError[0] -= edgeAbsDy2[0];
                    if (edgeError[0] >= 0) {
                        cursor[1] = edgeX[0];
                    }
                }
                CODEGEN_BARRIER;
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = edgeX[1];
            cursor[1] = 0;
            edgeError[1] += edgeAbsDx2[1];
            if (edgeError[1] >= 0) {
                while (edgeError[1] >= 0) {
                    if (edgeDx[1] > 0) {
                        edgeX[1]++;

                        edgeError[1] -= edgeAbsDy2[1];
                        if (edgeError[1] >= 0) {
                            cursor[0] = (edgeX[1] + 1);
                        }
                    } else {
                        edgeX[1]--;
                        edgeError[1] -= edgeAbsDy2[1];
                    }

                    CODEGEN_BARRIER;
                }
            }

            cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
            minVal++;
        }
    }

    maxVal = MIN(quad->leftBottomY, quad->rightBottomY);

    while (minVal < maxVal) {
        cursor[0] = edgeX[1];
        cursor[1] = edgeX[0];
        edgeError[0] += edgeAbsDx2[0];
        edgeError[1] += edgeAbsDx2[1];

        while (edgeError[0] >= 0) {
            if (edgeDx[0] > 0) {
                edgeX[0]++;
                edgeError[0] -= edgeAbsDy2[0];
            } else {
                edgeX[0]--;

                edgeError[0] -= edgeAbsDy2[0];
                if (edgeError[0] >= 0) {
                    cursor[1] = edgeX[0];
                }
            }
            CODEGEN_BARRIER;
        }

        while (edgeError[1] >= 0) {
            if (edgeDx[1] > 0) {
                edgeX[1]++;

                edgeError[1] -= edgeAbsDy2[1];
                if (edgeError[1] >= 0) {
                    cursor[0] = (edgeX[1] + 1);
                }
            } else {
                edgeX[1]--;
                edgeError[1] -= edgeAbsDy2[1];
            }
            CODEGEN_BARRIER;
        }

        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
        minVal++;
    }
}

// TODO: param2 might be horizontal
void HBlankFx_FillWindowCircle(u8 bg, s16 topY, s16 bottomY, s16 centerX, s16 centerY, u16 radius)
{
    int_vcount *cursor;
    s32 spanEdgeX;
    u32 radiusSq = (u32)radius * (u32)radius;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gHBlankScrollFront)[2] : &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (void *)&REG_WIN0H;
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        cursor = &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    spanEdgeX = centerY;
    if ((spanEdgeX - topY) > (s32)radius) {
        topY = centerY - radius;
    }
    if ((bottomY - spanEdgeX) > (s32)radius) {
        bottomY = centerY + radius;
    }

    if (topY < 0) {
        topY = 0;
    }
    if (bottomY > (s16)DISPLAY_HEIGHT) {
        bottomY = DISPLAY_HEIGHT;
    }

    cursor = HBLANK_ROW_ADVANCE(cursor, topY * gHBlankDmaBytes);

    for (; topY < bottomY; topY++) {
        s32 num = topY - centerY;
        s32 sqrtRes = Sqrt(radiusSq - (u32)(num * num));

        spanEdgeX = centerX + sqrtRes;
        cursor[0] = (int_vcount)CLAMP(spanEdgeX, 0, (s32)DISPLAY_WIDTH);

        spanEdgeX = centerX - sqrtRes;
        cursor[1] = (int_vcount)CLAMP(spanEdgeX, 0, (s32)DISPLAY_WIDTH);

        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
    }
}

void HBlankFx_FillBgSineWave(u8 bg, int_vcount minY, int_vcount maxY, u16 param3, u8 param4, u8 param5, u16 param6, u8 param7, u8 param8,
                      s16 param9, s16 param10)
{
    u16 *cursor;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    gHBlankDmaDest = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankDmaBytes = 4;

    cursor = &((u16 *)gHBlankScrollFront)[minY * 2];

    while (minY < maxY) {
        *cursor = (((SIN(param3 & TRIG_INDEX_MASK) * param4) >> 14) + param9) & 0x1FF;
        cursor++;
        *cursor = (((SIN(param6 & TRIG_INDEX_MASK) * param7) >> 14) + param10) & 0x1FF;
        cursor++;

        param3 += param5;
        param6 += param8;

        minY++;
    }
}

void HBlankFx_RepeatBgRow(u8 param0, int_vcount minY, int_vcount maxY, u16 param3, u16 param4)
{
    u16 *cursor;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    gHBlankDmaDest = (void *)&((u8 *)&REG_BG0HOFS)[param0 * 4];
    gHBlankDmaBytes = 4;

    cursor = &((u16 *)gHBlankScrollFront)[minY * 2];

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

void HBlankFx_FillBgScroll(u8 bg, int_vcount minY, int_vcount maxY, u16 offsetEven, u16 offsetOdd)
{
    s32 fillVal;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    gHBlankDmaDest = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankDmaBytes = 4;

    if (minY < maxY) {
        fillVal = (offsetEven %= 512u) | ((offsetOdd % 512u) << 16);

        DmaFill32(3, fillVal, &((u16 *)gHBlankScrollFront)[minY * 2], (maxY - minY) * 4);
    }
}

void HBlankFx_FillBgAlternatingShift(u8 bg, int_vcount minY, int_vcount maxY, s16 param3, s8 param4, u16 param5, u16 param6)
{
    u16 *cursor;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    gHBlankDmaDest = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankDmaBytes = 4;

    cursor = &((u16 *)gHBlankScrollFront)[minY * 2];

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

void HBlankFx_FillWindowRect(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *cursor;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;

    if (bg >= 2) {
        gHBlankDmaBytes = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gHBlankScrollFront)[2] : &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (void *)&REG_WIN0H;
    } else {
        gHBlankDmaBytes = sizeof(winreg_t);
        cursor = &((int_vcount *)gHBlankScrollFront)[0];
        gHBlankDmaDest = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    param1 = CLAMP(param1, 0, (s32)DISPLAY_WIDTH);
    param3 = CLAMP(param3, 0, (s32)DISPLAY_WIDTH);
    param2 = CLAMP(param2, 0, (s32)DISPLAY_HEIGHT);
    param4 = CLAMP(param4, 0, (s32)DISPLAY_HEIGHT);

    cursor = HBLANK_ROW_ADVANCE(cursor, param2 * gHBlankDmaBytes);
    while (param2 < param4) {
        cursor[0] = (int_vcount)param3;
        cursor[1] = (int_vcount)param1;
        cursor = HBLANK_ROW_ADVANCE(cursor, gHBlankDmaBytes);
        param2++;
    }
}

