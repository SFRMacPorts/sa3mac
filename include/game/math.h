#ifndef INC_GAME_MATH_H
#define INC_GAME_MATH_H

#include "global.h"

/* NOTE: Module imported from SA2 */

// Might be equivalent to MathGeomVecQuatMatrix?
struct MathGeomMatrix {
    s16 reserved00;
    s16 qBasis[9];
    s32 translateX;
    s32 translateY;
    s32 translateZ;
};

struct MathGeomNode {
    struct MathGeomNode *parent;
    u8 treeLinks[8];
    u32 flags;
    s32 localMatrixMode;
    struct MathGeomMatrix worldMatrix;
    struct MathGeomMatrix localMatrix;

    s16 angleY;
    s16 angleX;
    s16 angleZ;
    u8 pad5A[2];

    s16 qScaleX;
    s16 qScaleY;
    s16 qScaleZ;
    u8 pad62[2];

    s32 posX;
    s32 posY;
    s32 posZ;

    u8 pad70[4];
};

// Returns a 16-bit pseudorandom number
u16 Rng_NextValue(void);

// Returns a 32-bit pseudorandom number
#define RANDOM_U32() ((Rng_NextValue() << 16) | Rng_NextValue())

#define RNG_RESEED_SHUFFLE()                                                                                                                   \
    ({                                                                                                                                     \
        u32 rand1, rand2, rand3;                                                                                                           \
        rand1 ^= (Rng_NextValue() << 16);                                                                                                         \
        rand1 ^= Rng_NextValue();                                                                                                                 \
        rand3 ^= rand1;                                                                                                                    \
        Rng_SetSeed(rand2, rand3);                                                                                                             \
        rand1 ^= (Rng_NextValue() << 16);                                                                                                         \
        rand1 ^= Rng_NextValue();                                                                                                                 \
        rand2 ^= rand1;                                                                                                                    \
        Rng_SetSeed(rand2, rand3);                                                                                                             \
    })

// Sets the initial seed values of the pseudorandom number generator
void Rng_SetSeed(u32 a, u32 b);

struct MathGeomMatrix *MathGeom_UpdateNodeLocalMatrix(struct MathGeomNode *node);

u32 MathGeom_LargerMagnitude(s32 a, s32 b);
// AbsSumMul
u32 MathGeom_EstimateLength2d(s32 dx, s32 dy);
s16 MathInterp_GetShortestAngleDelta(u16 a, u16 b, u8 c);
u32 MathInterp_LerpValue(s32 from, s32 to, s32 factor, u8 fracBits);
s32 MathInterp_LerpByPoweredFactor(s32 base, s32 value, s32 factor, u8 fracBits, u8 extraSteps);
s32 MathInterp_LerpValueRepeated(s32, s32, s32, u8, u8);

// used by boss 7
u16 MathInterp_SampleBSplineWrap10(s16 *, u16);

#endif // INC_GAME_MATH_H
