#ifndef INC_GLOBAL_H
#define INC_GLOBAL_H

// TODO/BUG: genctx.py generates a cycle-error, when this is #included, but config.h doesn't include global.h?
#include "config.h"
#include "gba/gba.h"

// TODO: Move this out of here, into a different file, for general config?
#define PATCH_SUPER_SONIC_DASH_DIAGONAL !TRUE

// NOTE: Highest bit set
#define POINTER_HIGH_BIT_SENTINEL (void *)((uintptr_t)__INTPTR_MAX__ + 1)

// #include "types.h"
// #include "variables.h"

#define SIO_MULTI_CNT ((volatile struct SioMultiCnt *)REG_ADDR_SIOCNT)

typedef void (*NoArgCallback)(void);

// helper macros

// Use STRINGIFY(<macro>) to turn the macro's *content* into a string
#define STRINGIFY_RAW(x) #x
#define STRINGIFY(x)  STRINGIFY_RAW(x)

// NOTE: This has to be kept as-is.
//       If casted it to be signed,
//          dataIndex = (dataIndex + 1) % ARRAY_COUNT(data)
//       wouldn't match.
#define ARRAY_COUNT(array)  (sizeof(array) / sizeof((array)[0]))
#define ARRAY_LEN_2D(arr) ((u16)(sizeof(arr) / sizeof((arr)[0][0])))
#define ARRAY_LEN_3D(arr) ((u16)(sizeof(arr) / sizeof((arr)[0][0][0])))

// Converts a number to Q8.8 fixed-point format
#define Q_8_8(n) ((s16)((n)*256))

// Converts a number to Q16.16 fixed-point format (<< 0x10)
#define Q_16_16(n) ((s32)((n)*0x10000))

// Converts a number to Q4.12 fixed-point format
#define Q4P12_ENCODE(n) ((s16)((n)*4096))

// Converts a number to Q2.14 fixed-point format
#define Q2P14_ENCODE(n) ((s16)((n)*0x4000))

// Converts a number to Q20.12 fixed-point format
#define Q20P12_ENCODE(n) ((s32)((n)*4096))

// Converts a number to Q24.8 fixed-point format
#define Q_24_8(n)      ((s32)((n)*256))
#define FIXED_24_8_LOW_BYTE(n) ((u8)(n))

// This may be the "real" version as we are seeing better matches with
// it in some cases
#define FIXED_24_8_SHIFT(n) ((s32)((n) << 8))

// Converts a Q8.8 fixed-point format number to a regular integer
#define FIXED_8_8_TRUNC(n) ((int)((n) >> 8))

// Converts a Q4.12 fixed-point format number to a regular integer
#define FIXED_4_12_TRUNC(n) ((int)((n) >> 12))

// Converts a Q2.12 fixed-point format number to a regular integer
#define FIXED_2_14_TRUNC(n) ((int)((n) >> 14))

// Converts a Q24.8 fixed-point format number to a regular integer
#define FIXED_24_8_TRUNC(n) ((int)((n) >> 8))

// Converts a Q20.12 fixed-point format number to a regular integer
#define FIXED_20_12_TRUNC(n) ((int)((n) >> 12))

// Converts a Q16.16 fixed-point format number to a regular integer
#define FIXED_16_16_TRUNC(n) ((int)((n) >> 0x10))

// Converts a Q2.12 fixed-point format number to a Q24.8 fixed point number
#define FIXED_2_14_RESCALE_24_8(n) ((int)((n) >> 6))

#define FIXED_24_8_SCALE_INT(intVal, floatVal) FIXED_24_8_TRUNC((intVal)*Q_24_8(floatVal))

// Multiplies two Q values
#define FIXED_MUL_8(qValA, qValB)         ((qValA * qValB) >> 8)
#define FIXED_SQR_8(qVal)              FIXED_MUL_8(qVal, qVal)
#define FIXED_DIV_8(qValA, qValB)         Div((qValA << 8), qValB)
#define FIXED_DIV_8_RAW(qValA, qValB)        ((qValA << 8) / qValB)
#define FIXED_MUL_BY_LITERAL(qVal, floatVal) FIXED_MUL_8(qVal, Q(floatVal))
#define FIXED_MUL_2_14_DIVIDE(qValA, qValB)    (((qValA) * (qValB)) / 0x4000)
#define FIXED_MUL_2_14_SHIFT(qValA, qValB)  (((qValA) * (qValB)) >> 14)

/*
 * Aliases for common macros
 */

// Converts a number to Q24.8 fixed-point format
#define Q(n) Q_24_8(n)

// Converts a number to Q24.8 fixed-point format
#define FIXED_SHL_SHORT(n) FIXED_24_8_SHIFT(n)

// Converts a Q24.8 fixed-point format number to a regular integer
#define I(n) FIXED_24_8_TRUNC(n)

#define PAL555_RED_OF(color)   (((color) >> 0) & 0x1F)
#define PAL555_GREEN_OF(color) (((color) >> 5) & 0x1F)
#define PAL555_BLUE_OF(color)  (((color) >> 10) & 0x1F)

#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))

#define CLAMP(value, min, max)                                                                                                             \
    ({                                                                                                                                     \
        s32 clamped;                                                                                                                       \
        if ((value) < (min)) {                                                                                                             \
            clamped = (min);                                                                                                               \
        } else {                                                                                                                           \
            clamped = (value) > (max) ? (max) : (value);                                                                                   \
        }                                                                                                                                  \
        clamped;                                                                                                                           \
    })

#define CLAMP_AS_TYPE(type, value, min, max)                                                                                                     \
    ({                                                                                                                                     \
        type clamped;                                                                                                                      \
        if ((value) >= (min)) {                                                                                                            \
            clamped = (value) > (max) ? (max) : (value);                                                                                   \
        } else {                                                                                                                           \
            clamped = (min);                                                                                                               \
        }                                                                                                                                  \
        clamped;                                                                                                                           \
    })

#define CLAMP_TO_S16(value, min, max) CLAMP_AS_TYPE(s16, value, min, max)
#define CLAMP_TO_S32(value, min, max) CLAMP_AS_TYPE(s32, value, min, max)

#define CLAMP_IN_PLACE_ELSEIF(var, min, max)                                                                                                        \
    ({                                                                                                                                     \
        if ((var) < (min)) {                                                                                                               \
            var = (min);                                                                                                                   \
        } else if ((var) > (max)) {                                                                                                        \
            var = (max);                                                                                                                   \
        }                                                                                                                                  \
    })

#define CLAMP_IN_PLACE_LOW_THEN_HIGH(var, min, max)                                                                                                \
    ({                                                                                                                                     \
        if ((var) < (min)) {                                                                                                               \
            var = (min);                                                                                                                   \
        }                                                                                                                                  \
                                                                                                                                           \
        if ((var) > (max)) {                                                                                                               \
            var = (max);                                                                                                                   \
        }                                                                                                                                  \
    })

#define CLAMP_IN_PLACE_HIGH_THEN_LOW(var, min, max)                                                                                              \
    ({                                                                                                                                     \
        if ((var) > (max)) {                                                                                                               \
            var = (max);                                                                                                                   \
        }                                                                                                                                  \
                                                                                                                                           \
        if ((var) < (min)) {                                                                                                               \
            var = (min);                                                                                                                   \
        }                                                                                                                                  \
    })

#define CLAMP_IN_PLACE_HIGH_ELSEIF(var, min, max)                                                                                                       \
    ({                                                                                                                                     \
        if ((var) > (max)) {                                                                                                               \
            var = (max);                                                                                                                   \
        } else if ((var) < (min)) {                                                                                                        \
            var = (min);                                                                                                                   \
        }                                                                                                                                  \
    })

#define ABS(aValue) ((aValue) >= 0 ? (aValue) : -(aValue))

#define MANHATTAN_DISTANCE(aXA, aYA, aXB, aYB) (ABS((aXA) - (aXB)) + ABS((aYA) - (aYB)))

#define BIT_MASK_OF(y)      (1 << (y))
#define BIT_TEST_MASK(x, y)   ((x) & (BIT_MASK_OF(y)))
#define BIT_EXTRACT(x, y)     (((x) >> (y)) & 1)
#define BIT_RAISE(x, y)     (x) |= BIT_MASK_OF(y)
#define BIT_ASSIGN_ONLY(x, y) (x) = BIT_MASK_OF(y)
#define BIT_LOWER(x, y)   (x) &= ~BIT_MASK_OF(y)

// TODO: Use instrinsics for these, on platforms that support it!
// Like FIRST_SET_BIT, but an external iterator can be passed.
#define FIRST_SET_BIT_WITH_ITER(value, max, it)                                                                                             \
    ({                                                                                                                                     \
        s32 res;                                                                                                                           \
                                                                                                                                           \
        for (it = 0; it < (max); it++) {                                                                                                   \
            if (BIT_EXTRACT(value, it)) {                                                                                                       \
                break;                                                                                                                     \
            }                                                                                                                              \
        }                                                                                                                                  \
                                                                                                                                           \
        res = it;                                                                                                                          \
    })

// Get the index to the first set bit in a given value.
#define FIRST_SET_BIT(value, max)                                                                                                    \
    ({                                                                                                                                     \
        s16 bit;                                                                                                                           \
                                                                                                                                           \
        bit = FIRST_SET_BIT_WITH_ITER(value, max, bit);                                                                                     \
    })

// Like FIRST_SET_BIT, but expects input value to only have 1 bit set.
#define SOLE_SET_BIT(value, max)                                                                                                     \
    ({                                                                                                                                     \
        s16 bit;                                                                                                                           \
                                                                                                                                           \
        for (bit = 0; bit < (max); bit++) {                                                                                                \
            if ((value) == (1 << bit)) {                                                                                                   \
                break;                                                                                                                     \
            }                                                                                                                              \
        }                                                                                                                                  \
                                                                                                                                           \
        bit;                                                                                                                               \
    })

// 60 is not exactly true as the GBA's FPS, but it's what they went
// with for the calculation
#define NOMINAL_FPS 60

// TODO: fix casts here(?)
#define SWAP_BYTES_XOR(a, b)                                                                                                                     \
    a ^= (u8)b;                                                                                                                            \
    b ^= (u8)a;                                                                                                                            \
    a = ((u8)b ^ (u8)a);

// TODO: fix casts here
#define SWAP_NEGATE_BYTES(a, b)                                                                                                              \
    a ^= (u8)b;                                                                                                                            \
    b ^= (u8)a;                                                                                                                            \
    a = ((u8)b ^ (u8)a) * -1;                                                                                                              \
    b = (u8)b * -1;

#define FLIP_SIGN(var)                                                                                                                        \
    ({                                                                                                                                     \
        s32 temp = var;                                                                                                                    \
        var = -temp;                                                                                                                       \
    })
#define FLIP_SIGN_DIRECT(var) (var = -var;)

#define SHIFT_HALF(var) (var = (var >> 1))

typedef struct {
    s16 x;
    s16 y;
} PointS16;

typedef struct {
    u16 x;
    u16 y;
} PointU16;

typedef struct {
    s32 x;
    s32 y;
} PointS32;

typedef struct {
    u32 reserved : 4;
    u32 codec : 4;
    u32 byteCount : 24;
    /* the compressed bytes follow this 4-byte header */
} RunLengthBlob;

struct BlendRegMirror {
    u16 ctrlBits;
    u16 alphaWeights;
    u16 fadeAmount;
};

// TODO: Should this be in a GBA-specific header file?
#define AFFINE_BG_SLOTS 2
#define BG_SLOT_COUNT   4

// Values to be passed top the affine registers
// (used by BG2/BG3 in affine screen modes)
typedef struct {
    /* 0x00 */ u16 dxPerCol, dxPerRow, dyPerCol, pd;
    /* 0x08 */ u32 x, y;
} BgAffineParams;

// TODO: Find better place for this
typedef void (*HBlankHandler)(int_vcount vcount);
typedef void (*IrqHandler)(void);
typedef bool32 (*VBlankHandler)(void);

extern void *iwram_end;
extern void *ewram_end;

extern void *rom_footer;

#endif // INC_GLOBAL_H
