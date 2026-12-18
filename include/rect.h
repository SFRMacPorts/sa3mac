#ifndef INC_RECT_H
#define INC_RECT_H

typedef struct HitRect8 {
    /* 0x00 */ s8 xMin;
    /* 0x01 */ s8 yMin;
    /* 0x02 */ s8 xMax;
    /* 0x03 */ s8 yMax;
} HitRect8;

/* A sprite's box (HitboxSlot::b): edges in pixels around the sprite's position, -1024..1024 (Step 3C2:
 * no 8-bit limit). The macros below work on either type. */
typedef struct Rect16 {
    /* 0x00 */ s16 xMin;
    /* 0x02 */ s16 yMin;
    /* 0x04 */ s16 xMax;
    /* 0x06 */ s16 yMax;
} Rect16;
#define RECT16_EDGE_MAX 1024

// TODO: Maybe the integer- and FP-macros can be merged somehow?

/* Rect collision checks using integer values */
#define BOX_SPAN_X(hb)     ((hb)->xMax - (hb)->xMin)
#define BOX_SPAN_Y(hb)    ((hb)->yMax - (hb)->yMin)
#define BOX_EDGE_MIN_X(x, hb)   ((x) + (hb)->xMin)
#define BOX_EDGE_MAX_X(x, hb)  (BOX_EDGE_MIN_X(x, hb) + BOX_SPAN_X(hb))
#define BOX_EDGE_MIN_Y(y, hb)    ((y) + (hb)->yMin)
#define BOX_EDGE_MAX_Y(y, hb) (BOX_EDGE_MIN_Y(y, hb) + BOX_SPAN_Y(hb))

#define BOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1) (BOX_EDGE_MIN_X(x0, hb0) <= BOX_EDGE_MIN_X(x1, hb1) && BOX_EDGE_MAX_X(x0, hb0) >= BOX_EDGE_MIN_X(x1, hb1))
#define BOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1) (BOX_EDGE_MIN_X(x0, hb0) >= BOX_EDGE_MIN_X(x1, hb1) && BOX_EDGE_MAX_X(x1, hb1) >= BOX_EDGE_MIN_X(x0, hb0))
#define BOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1) (BOX_EDGE_MIN_Y((y0), hb0) <= BOX_EDGE_MIN_Y((y1), hb1) && BOX_EDGE_MAX_Y((y0), hb0) >= BOX_EDGE_MIN_Y((y1), hb1))
#define BOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1) (BOX_EDGE_MIN_Y((y0), hb0) >= BOX_EDGE_MIN_Y((y1), hb1) && BOX_EDGE_MAX_Y((y1), hb1) >= BOX_EDGE_MIN_Y((y0), hb0))

#define BOX_OVERLAP_X(x0, hb0, x1, hb1) (BOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1) || BOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1))
#define BOX_OVERLAP_Y(y0, hb0, y1, hb1) (BOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1) || BOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1))

#define BOX_OVERLAP(x0, y0, hb0, x1, y1, hb1) (BOX_OVERLAP_X(x0, hb0, x1, hb1) && BOX_OVERLAP_Y(y0, hb0, y1, hb1))

/* Rect collision checks using Fixed-point values */
#define QBOX_SPAN_X(hb)      FIXED_SHL_SHORT(BOX_SPAN_X(hb))
#define QBOX_SPAN_Y(hb)     FIXED_SHL_SHORT(BOX_SPAN_Y(hb))
#define QBOX_EDGE_MIN_X(x, hb)    ((x) + Q((hb)->left))
#define QBOX_EDGE_MIN_X_FROM_INT(x, hb)   FIXED_SHL_SHORT((hb)->left + (x))
#define QBOX_EDGE_MAX_X(x, hb)   (QBOX_EDGE_MIN_X(x, hb) + QBOX_SPAN_X(hb))
#define QBOX_EDGE_MAX_X_FROM_INT(x, hb)  (QBOX_EDGE_MIN_X_FROM_INT(x, hb) + QBOX_SPAN_X(hb))
#define QBOX_EDGE_MIN_Y(y, hb)     (((y) + Q((hb)->top)))
#define QBOX_EDGE_MIN_Y_FROM_INT(y, hb)    FIXED_SHL_SHORT(((hb)->top) + (y))
#define QBOX_EDGE_MAX_Y(y, hb)  (QBOX_EDGE_MIN_Y(y, hb) + QBOX_SPAN_Y(hb))
#define QBOX_EDGE_MAX_Y_FROM_INT(y, hb) (QBOX_EDGE_MIN_Y_FROM_INT(y, hb) + QBOX_SPAN_Y(hb))

#define QBOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1)                                                                                             \
    (QBOX_EDGE_MIN_X_FROM_INT(x0, hb0) <= QBOX_EDGE_MIN_X(x1, hb1) && QBOX_EDGE_MAX_X_FROM_INT(x0, hb0) >= QBOX_EDGE_MIN_X(x1, hb1))
#define QBOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1)                                                                                             \
    (QBOX_EDGE_MIN_X_FROM_INT(x0, hb0) >= QBOX_EDGE_MIN_X(x1, hb1) && QBOX_EDGE_MAX_X(x1, hb1) >= QBOX_EDGE_MIN_X_FROM_INT(x0, hb0))
#define QBOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1)                                                                                             \
    (QBOX_EDGE_MIN_Y_FROM_INT((y0), hb0) <= QBOX_EDGE_MIN_Y((y1), hb1) && QBOX_EDGE_MAX_Y_FROM_INT((y0), hb0) >= QBOX_EDGE_MIN_Y((y1), hb1))
#define QBOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1)                                                                                             \
    (QBOX_EDGE_MIN_Y_FROM_INT((y0), hb0) >= QBOX_EDGE_MIN_Y((y1), hb1) && QBOX_EDGE_MAX_Y((y1), hb1) >= QBOX_EDGE_MIN_Y_FROM_INT((y0), hb0))

#define QBOX_OVERLAP_X(x0, hb0, x1, hb1) (QBOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1) || QBOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1))
#define QBOX_OVERLAP_Y(y0, hb0, y1, hb1) (QBOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1) || QBOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1))

#define QBOX_OVERLAP(x0, y0, hb0, x1, y1, hb1) (QBOX_OVERLAP_X(x0, hb0, x1, hb1) && QBOX_OVERLAP_Y(y0, hb0, y1, hb1))

/* Rect collision checks using integer values
   Clones of the RECT_ ,macros that access values directly */
#define DBOX_SPAN_X(hb)     ((hb).xMax - (hb).xMin)
#define DBOX_SPAN_Y(hb)    ((hb).yMax - (hb).yMin)
#define DBOX_EDGE_MIN_X(x, hb)   ((x) + hb.xMin)
#define DBOX_EDGE_MAX_X(x, hb)  (DBOX_EDGE_MIN_X((x), (hb)) + DBOX_SPAN_X(hb))
#define DBOX_EDGE_MIN_Y(y, hb)    ((y) + hb.yMin)
#define DBOX_EDGE_MAX_Y(y, hb) (DBOX_EDGE_MIN_Y(y, hb) + DBOX_SPAN_Y(hb))

#define DBOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1) (DBOX_EDGE_MIN_X(x0, hb0) <= DBOX_EDGE_MIN_X(x1, hb1) && DBOX_EDGE_MAX_X(x0, hb0) >= DBOX_EDGE_MIN_X(x1, hb1))
#define DBOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1) (DBOX_EDGE_MIN_X(x0, hb0) >= DBOX_EDGE_MIN_X(x1, hb1) && DBOX_EDGE_MAX_X(x1, hb1) >= DBOX_EDGE_MIN_X(x0, hb0))
#define DBOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1) (DBOX_EDGE_MIN_Y((y0), hb0) <= DBOX_EDGE_MIN_Y((y1), hb1) && DBOX_EDGE_MAX_Y((y0), hb0) >= DBOX_EDGE_MIN_Y((y1), hb1))
#define DBOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1) (DBOX_EDGE_MIN_Y((y0), hb0) >= DBOX_EDGE_MIN_Y((y1), hb1) && DBOX_EDGE_MAX_Y((y1), hb1) >= DBOX_EDGE_MIN_Y((y0), hb0))

#define DBOX_OVERLAP_X(x0, hb0, x1, hb1) (DBOX_X_B_STARTS_IN_A(x0, hb0, x1, hb1) || DBOX_X_A_STARTS_IN_B(x0, hb0, x1, hb1))
#define DBOX_OVERLAP_Y(y0, hb0, y1, hb1) (DBOX_Y_B_STARTS_IN_A(y0, hb0, y1, hb1) || DBOX_Y_A_STARTS_IN_B(y0, hb0, y1, hb1))

#define DBOX_OVERLAP(x0, y0, hb0, x1, y1, hb1) (DBOX_OVERLAP_X(x0, hb0, x1, hb1) && DBOX_OVERLAP_Y(y0, hb0, y1, hb1))

#endif // INC_RECT_H
