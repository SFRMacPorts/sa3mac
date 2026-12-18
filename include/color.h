#ifndef INC_COLOR_H
#define INC_COLOR_H

#define COLOR_IS_RGB555_FORMAT (RENDERER == RENDERER_SOFTWARE)

#if COLOR_IS_RGB555_FORMAT
// ABGR_1555
typedef uint16_t ColorBits;
typedef int16_t ColorBitsSigned;
typedef union PaletteColor {
    struct {
        uint16_t red : 5;
        uint16_t green : 5;
        uint16_t blue : 5;
        uint16_t alpha : 1;
    } channels;

    ColorBits packed;
} PaletteColor;

#define COLOR_BITS_BYTES 2

#define COLOR_RED_SHIFT          0
#define COLOR_GREEN_SHIFT        5
#define COLOR_BLUE_SHIFT         10
#define COLOR_ALPHA_SHIFT        15
#define CHANNEL_VALUE_MASK       0x1F
#define CHANNEL_ALPHA_VALUE_MASK 0x1
#else
// RGBA_8888
typedef uint32_t ColorBits;
typedef int32_t ColorBitsSigned;
typedef union PaletteColor {
    struct {
        uint8_t r;
        uint8_t g;
        uint8_t b;
        uint8_t a;
    } split;

    ColorBits raw;
} PaletteColor;

#define COLOR_BITS_BYTES 4

// TODO: This should be correct on little endian platforms
#define COLOR_RED_SHIFT          24
#define COLOR_GREEN_SHIFT        16
#define COLOR_BLUE_SHIFT         8
#define COLOR_ALPHA_SHIFT        0
#define CHANNEL_VALUE_MASK       0xFF
#define CHANNEL_ALPHA_VALUE_MASK 0xFF
#endif

#define COLOR_RED_FIELD (CHANNEL_VALUE_MASK << COLOR_RED_SHIFT)
#define COLOR_GREEN_FIELD (CHANNEL_VALUE_MASK << COLOR_GREEN_SHIFT)
#define COLOR_BLUE_FIELD (CHANNEL_VALUE_MASK << COLOR_BLUE_SHIFT)
#define COLOR_ALPHA_FIELD (CHANNEL_ALPHA_VALUE_MASK << COLOR_ALPHA_SHIFT)

#define COLOR_EXTRACT_RED(color) ((COLOR_RED_FIELD & (color)) >> COLOR_RED_SHIFT)
#define COLOR_EXTRACT_GREEN(color) ((COLOR_GREEN_FIELD & (color)) >> COLOR_GREEN_SHIFT)
#define COLOR_EXTRACT_BLUE(color) ((COLOR_BLUE_FIELD & (color)) >> COLOR_BLUE_SHIFT)
#define COLOR_EXTRACT_ALPHA(color) ((COLOR_ALPHA_FIELD & (color)) >> COLOR_ALPHA_SHIFT)

// NOTE: Variants required to match in some places
#define COLOR_UNPACK_RED_SHIFT_FIRST(color) (((color) >> COLOR_RED_SHIFT) & CHANNEL_VALUE_MASK)
#define COLOR_UNPACK_GREEN_SHIFT_FIRST(color) (((color) >> COLOR_GREEN_SHIFT) & CHANNEL_VALUE_MASK)
#define COLOR_UNPACK_BLUE_SHIFT_FIRST(color) (((color) >> COLOR_BLUE_SHIFT) & CHANNEL_VALUE_MASK)
#define COLOR_UNPACK_ALPHA_SHIFT_FIRST(color) (((color) >> COLOR_ALPHA_SHIFT) & CHANNEL_VALUE_MASK)

#define CHANNEL_INDEX_RED   0
#define CHANNEL_INDEX_GREEN 1
#define CHANNEL_INDEX_BLUE  2
#define CHANNEL_INDEX_ALPHA 3
#define COLOR_CHANNELS_RGB  3
#define COLOR_CHANNELS_RGBA (COLOR_CHANNELS_RGB + 1)

#endif // INC_COLOR_H
