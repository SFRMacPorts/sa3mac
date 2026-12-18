#ifndef INC_BG_TRIANGLES_H
#define INC_BG_TRIANGLES_H

typedef struct {
    int_vcount leftTopX;
    int_vcount leftTopY;
    int_vcount leftBottomX;
    int_vcount leftBottomY;
    int_vcount rightTopX;
    int_vcount rightTopY;
    int_vcount rightBottomX;
    int_vcount rightBottomY;
} HBlankFxTriangleEdges;

extern void HBlankFx_FillWindowBetweenEdges(u8 bg, HBlankFxTriangleEdges *param1);
extern void HBlankFx_FillWindowCircle(u8 bg, s16 topY, s16 bottomY, s16 centerX, s16 centerY, u16 radius);
extern void HBlankFx_RepeatBgRow(u8 param0, int_vcount minY, int_vcount maxY, u16 param3, u16 param4);
extern void HBlankFx_FillBgScroll(u8 bg, int_vcount minY, int_vcount maxY, u16 offsetEven, u16 offsetOdd);

#endif
