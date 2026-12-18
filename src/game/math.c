#include <string.h>
#include "game/math.h"

#include "trig.h"

/* NOTE: Module imported from SA2 */

struct MathGeomMatrix *MathGeom_RefreshNodeWorldMatrix(struct MathGeomNode *node);

// TODO: This is just MathGeomMatrix
typedef struct {
    s16 x;
    s16 yOrM00;
    s16 zOrM01;
    s16 wOrM02;
    u16 m10;
    u16 m11;
    u16 m12;
    u16 m20;
    u16 m21;
    u16 m22;
    u32 translateX;
    u32 translateY;
    u32 translateZ;
} MathGeomVecQuatMatrix;

// EggescRigHeader different?
typedef struct {
    u16 angle;
    s16 qScaleX;
    s16 qScaleY;
    s16 pad06;
    s32 posX;
    s32 posY;
    u16 pad10;
    u16 pad12;
    u32 pad14;
    u32 pad18;
    u32 pad1C;
} MathGeomTransform2d;

// Only used in here
u32 gRngOlderWord = 0;
u32 gRngNewerWord = 0;

const u16 kMathInterpBSplineBasisConstants[] = { 0x0AAA, 0x02AA };

typedef struct {
    void *parent;
    void *firstChild;
    void *nextSibling;
    void *flags;
} MathGeomNodeLinks;

bool8 MathGeom_RemoveChildNode(MathGeomNodeLinks *parentNode, MathGeomNodeLinks *childNode);

#define RNG_ADD_CONSTANT               0x37119371;
#define FIXED10_MULTIPLY(qValA, qValB) ((qValA * qValB) >> 10)

s32 MathInterp_EvalCubicBezier(s32 p0, s32 p1, s32 p2, s32 p3, s32 t, u8 fracBits)
{
    s64 t64 = t;
    s32 t3_s;
    s32 t2 = (t64 * t64) >> fracBits;
    s64 t3 = ((s64)t2 * t64) >> fracBits;
    s32 u;
    s32 u2;
    s64 acc;
    t3_s = t3;
    u = (1 << fracBits) - t;
    u2 = ((s64)u * (s64)u) >> fracBits;
    acc = (s64)(s32)(((s64)u2 * (s64)u) >> fracBits) * p0;
    acc += (((s64)u2 * t64) >> fracBits) * p1 * 3;
    acc += (((s64)u * (s64)t2) >> fracBits) * p2 * 3;
    acc += (s64)t3_s * p3;
    return acc >> fracBits;
}

s32 MathInterp_EvalCubicHermite(s32 p0, s32 tangent0, s32 tangent1, s32 p1, s32 t, u8 fracBits)
{
    s32 tSquared = ((s64)t * (s64)t) >> fracBits;
    s32 tCubed = ((s64)tSquared * (s64)t) >> fracBits;
    s64 acc = (s64)p0 * (((tCubed << 1) - tSquared - tSquared) - tSquared + (1 << fracBits));
    acc += (s64)tangent0 * (((tCubed - tSquared) - tSquared) + t);
    acc += (s64)p1 * ((tSquared * 2 + tSquared) - tCubed - tCubed);
    acc += (s64)tangent1 * (tCubed - tSquared);
    return acc >> fracBits;
}

void MathGeom_ComposeTransform2d(MathGeomTransform2d *child, MathGeomTransform2d *parent, MathGeomTransform2d *out)
{
    s32 scaledX, scaledY;

    if (parent->qScaleX != 0x400) {
        scaledX = (parent->qScaleX * child->posX) >> 0xA;
        out->qScaleX = ((parent->qScaleX * child->qScaleX) >> 0xA);
    } else {
        scaledX = child->posX;
    }
    if (parent->qScaleY != 0x400) {
        scaledY = (parent->qScaleY * child->posY) >> 0xA;
        out->qScaleY = ((parent->qScaleY * child->qScaleY) >> 0xA);
    } else {
        scaledY = child->posY;
    }

    if (parent->angle != 0) {
        out->posX = (parent->posX + (((scaledX * (COS(parent->angle) >> 6)) >> 8) - ((scaledY * (SIN(parent->angle) >> 6)) >> 8)));
        out->posY = parent->posY + (((scaledX * (SIN(parent->angle) >> 6)) >> 8) + ((scaledY * (COS(parent->angle) >> 6)) >> 8));
    } else {
        out->posX = (parent->posX + scaledX);
        out->posY = parent->posY + scaledY;
    }
    out->angle = ((child->angle + parent->angle) & (TRIG_STEPS_PER_TURN - 1));
}

// This is used in this file, but it's not used by the game
void MathGeom_ComposeTransform2dIntoChild(MathGeomTransform2d *child, MathGeomTransform2d *parent)
{
    s32 scaledX, scaledY;

    if (parent->qScaleX != 0x400) {
        scaledX = (s32)(parent->qScaleX * child->posX) >> 0xA;
        child->qScaleX = (s16)((s32)(parent->qScaleX * child->qScaleX) >> 0xA);
    } else {
        scaledX = child->posX;
    }
    if (parent->qScaleY != 0x400) {
        scaledY = (s32)(parent->qScaleY * child->posY) >> 0xA;
        child->qScaleY = (s16)((s32)(parent->qScaleY * child->qScaleY) >> 0xA);
    } else {
        scaledY = child->posY;
    }
    if (parent->angle != 0) {
        child->posX = (parent->posX + (((scaledX * (COS(parent->angle) >> 6)) >> 8) - ((scaledY * (SIN(parent->angle) >> 6)) >> 8)));
        child->posY = parent->posY + (((scaledX * (SIN(parent->angle) >> 6)) >> 8) + ((scaledY * (COS(parent->angle) >> 6)) >> 8));
    } else {
        child->posX = (s32)(parent->posX + scaledX);
        child->posY = parent->posY + scaledY;
    }
    child->angle = ((child->angle + parent->angle) & (TRIG_STEPS_PER_TURN - 1));
}

void MathGeom_ComposeTransform2dIntoParent(MathGeomTransform2d *child, MathGeomTransform2d *parent)
{
    s32 scaledX, scaledY;

    if (parent->qScaleX != 0x400) {
        scaledX = (s32)(parent->qScaleX * child->posX) >> 0xA;
        parent->qScaleX = (s16)((s32)(parent->qScaleX * child->qScaleX) >> 0xA);
    } else {
        scaledX = child->posX;
    }
    if (parent->qScaleY != 0x400) {
        scaledY = (s32)(parent->qScaleY * child->posY) >> 0xA;
        parent->qScaleY = (s16)((s32)(parent->qScaleY * child->qScaleY) >> 0xA);
    } else {
        scaledY = child->posY;
    }
    if (parent->angle != 0) {
        parent->posX = (parent->posX + (((scaledX * (COS(parent->angle) >> 6)) >> 8) - ((scaledY * (SIN(parent->angle) >> 6)) >> 8)));
        parent->posY = parent->posY + (((scaledX * (SIN(parent->angle) >> 6)) >> 8) + ((scaledY * (COS(parent->angle) >> 6)) >> 8));
    } else {
        parent->posX = (s32)(parent->posX + scaledX);
        parent->posY = parent->posY + scaledY;
    }
    parent->angle = ((child->angle + parent->angle) & (TRIG_STEPS_PER_TURN - 1));
}

void MathGeom_InvertTransform2d(MathGeomTransform2d *xform)
{
    u16 negAngle;

    if (xform->qScaleX != 0x400) {
        xform->qScaleX = Div(0x100000, xform->qScaleX);
        xform->posX = (xform->qScaleX * xform->posX) >> 0xA;
    }
    if (xform->qScaleY != 0x400) {
        xform->qScaleY = Div(0x100000, xform->qScaleY);
        xform->posY = (xform->qScaleY * xform->posY) >> 0xA;
    }
    negAngle = (0x400 - xform->angle) & 0x3FF;
    xform->angle = negAngle;
    if (negAngle != 0) {
        s32 rotatedX, rotatedY;
        rotatedX = ((-xform->posX * (COS(xform->angle) >> 6)) >> 8) - ((-xform->posY * (SIN(xform->angle) >> 6)) >> 8);
        rotatedY = ((-xform->posX * (SIN(xform->angle) >> 6)) >> 8) + ((-xform->posY * (COS(xform->angle) >> 6)) >> 8);

        xform->posY = rotatedY;
        xform->posX = rotatedX;
        return;
    }
    xform->posX = (0 - xform->posX);
    xform->posY = (0 - xform->posY);
}

void MathGeom_NormalizeQuaternion(MathGeomVecQuatMatrix *quat)
{
    u16 dist = Sqrt(quat->x * quat->x + quat->yOrM00 * quat->yOrM00 + quat->zOrM01 * quat->zOrM01 + quat->wOrM02 * quat->wOrM02);
    s32 inv = 0x100000 / dist;
    quat->x = (inv * quat->x) >> 10;
    quat->yOrM00 = (inv * quat->yOrM00) >> 10;
    quat->zOrM01 = (inv * quat->zOrM01) >> 10;
    quat->wOrM02 = (inv * quat->wOrM02) >> 10;
}

void MathGeom_MultiplyQuaternions(MathGeomVecQuatMatrix *lhs, MathGeomVecQuatMatrix *rhs, MathGeomVecQuatMatrix *out)
{
    out->x = (((lhs->wOrM02 * rhs->x) + (lhs->x * rhs->wOrM02) + (lhs->yOrM00 * rhs->zOrM01)) - (lhs->zOrM01 * rhs->yOrM00)) >> 0xA;
    out->yOrM00 = (((lhs->wOrM02 * rhs->yOrM00) - (lhs->x * rhs->zOrM01)) + (lhs->yOrM00 * rhs->wOrM02) + (lhs->zOrM01 * rhs->x)) >> 0xA;
    out->zOrM01 = ((((lhs->wOrM02 * rhs->zOrM01) + (lhs->x * rhs->yOrM00)) - (lhs->yOrM00 * rhs->x)) + (lhs->zOrM01 * rhs->wOrM02)) >> 0xA;
    out->wOrM02 = ((((lhs->wOrM02 * rhs->wOrM02) - (lhs->x * rhs->x)) - (lhs->yOrM00 * rhs->yOrM00)) - (lhs->zOrM01 * rhs->zOrM01)) >> 0xA;
}

void MathGeom_MultiplyQuaternionIntoLeft(MathGeomVecQuatMatrix *lhs, MathGeomVecQuatMatrix *rhs)
{
    s16 lhsX = lhs->x;
    s16 lhsY = lhs->yOrM00;
    s16 lhsZ = lhs->zOrM01;
    lhs->x = (((lhs->wOrM02 * rhs->x) + (lhsX * rhs->wOrM02) + (lhsY * rhs->zOrM01)) - (lhsZ * rhs->yOrM00)) >> 10;
    lhs->yOrM00 = (((lhs->wOrM02 * rhs->yOrM00) - (lhsX * rhs->zOrM01)) + (lhsY * rhs->wOrM02) + (lhsZ * rhs->x)) >> 10;
    lhs->zOrM01 = ((((lhs->wOrM02 * rhs->zOrM01) + (lhsX * rhs->yOrM00)) - (lhsY * rhs->x)) + (lhsZ * rhs->wOrM02)) >> 10;
    lhs->wOrM02 = ((((lhs->wOrM02 * rhs->wOrM02) - (lhsX * rhs->x)) - (lhsY * rhs->yOrM00)) - (lhsZ * rhs->zOrM01)) >> 10;
}

void MathGeom_MultiplyQuaternionIntoRight(MathGeomVecQuatMatrix *lhs, MathGeomVecQuatMatrix *rhs)
{
    s16 rhsX = rhs->x;
    s16 rhsY = rhs->yOrM00;
    s16 rhsZ = rhs->zOrM01;
    rhs->x = (((lhs->wOrM02 * rhsX) + (lhs->x * rhs->wOrM02) + (lhs->yOrM00 * rhsZ)) - (lhs->zOrM01 * rhsY)) >> 10;
    rhs->yOrM00 = (((lhs->wOrM02 * rhsY) - (lhs->x * rhsZ)) + (lhs->yOrM00 * rhs->wOrM02) + (lhs->zOrM01 * rhsX)) >> 10;
    rhs->zOrM01 = ((((lhs->wOrM02 * rhsZ) + (lhs->x * rhsY)) - (lhs->yOrM00 * rhsX)) + (lhs->zOrM01 * rhs->wOrM02)) >> 10;
    rhs->wOrM02 = ((((lhs->wOrM02 * rhs->wOrM02) - (lhs->x * rhsX)) - (lhs->yOrM00 * rhsY)) - (lhs->zOrM01 * rhsZ)) >> 10;
}

void MathGeom_InvertQuaternion(MathGeomVecQuatMatrix *quat)
{
    u16 dist = Sqrt(quat->x * quat->x + quat->yOrM00 * quat->yOrM00 + quat->zOrM01 * quat->zOrM01 + quat->wOrM02 * quat->wOrM02);
    s32 inv = 0x100000 / dist;
    quat->x = (inv * -quat->x) >> 10;
    quat->yOrM00 = (inv * -quat->yOrM00) >> 10;
    quat->zOrM01 = (inv * -quat->zOrM01) >> 10;
    quat->wOrM02 = (inv * quat->wOrM02) >> 10;
}

void MathGeom_MultiplyMatrices(struct MathGeomMatrix *lhs, struct MathGeomMatrix *rhs, struct MathGeomMatrix *out)
{
    out->qBasis[0] = (lhs->qBasis[0] * rhs->qBasis[0] + lhs->qBasis[1] * rhs->qBasis[3] + lhs->qBasis[2] * rhs->qBasis[6]) >> 10;
    out->qBasis[1] = (lhs->qBasis[0] * rhs->qBasis[1] + lhs->qBasis[1] * rhs->qBasis[4] + lhs->qBasis[2] * rhs->qBasis[7]) >> 10;
    out->qBasis[2] = (lhs->qBasis[0] * rhs->qBasis[2] + lhs->qBasis[1] * rhs->qBasis[5] + lhs->qBasis[2] * rhs->qBasis[8]) >> 10;

    out->qBasis[3] = (lhs->qBasis[3] * rhs->qBasis[0] + lhs->qBasis[4] * rhs->qBasis[3] + lhs->qBasis[5] * rhs->qBasis[6]) >> 10;
    out->qBasis[4] = (lhs->qBasis[3] * rhs->qBasis[1] + lhs->qBasis[4] * rhs->qBasis[4] + lhs->qBasis[5] * rhs->qBasis[7]) >> 10;
    out->qBasis[5] = (lhs->qBasis[3] * rhs->qBasis[2] + lhs->qBasis[4] * rhs->qBasis[5] + lhs->qBasis[5] * rhs->qBasis[8]) >> 10;

    out->qBasis[6] = (lhs->qBasis[6] * rhs->qBasis[0] + lhs->qBasis[7] * rhs->qBasis[3] + lhs->qBasis[8] * rhs->qBasis[6]) >> 10;
    out->qBasis[7] = (lhs->qBasis[6] * rhs->qBasis[1] + lhs->qBasis[7] * rhs->qBasis[4] + lhs->qBasis[8] * rhs->qBasis[7]) >> 10;
    out->qBasis[8] = (lhs->qBasis[6] * rhs->qBasis[2] + lhs->qBasis[7] * rhs->qBasis[5] + lhs->qBasis[8] * rhs->qBasis[8]) >> 10;

    out->translateX = ((s64)lhs->translateX * rhs->qBasis[0] + (s64)lhs->translateY * rhs->qBasis[3] + (s64)lhs->translateZ * rhs->qBasis[6] + rhs->translateX) >> 10;
    out->translateY = ((s64)lhs->translateX * rhs->qBasis[1] + (s64)lhs->translateY * rhs->qBasis[4] + (s64)lhs->translateZ * rhs->qBasis[7] + rhs->translateY) >> 10;
    out->translateZ = ((s64)lhs->translateX * rhs->qBasis[2] + (s64)lhs->translateY * rhs->qBasis[5] + (s64)lhs->translateZ * rhs->qBasis[8] + rhs->translateZ) >> 10;
}

void MathGeom_MultiplyMatrixIntoLeft(struct MathGeomMatrix *lhs, struct MathGeomMatrix *rhs)
{
    s32 lhs0, lhs1, lhs2;

    lhs0 = lhs->qBasis[0];
    lhs1 = lhs->qBasis[1];
    lhs2 = lhs->qBasis[2];
    lhs->qBasis[0] = (lhs0 * rhs->qBasis[0] + lhs1 * rhs->qBasis[3] + lhs2 * rhs->qBasis[6]) >> 10;
    lhs->qBasis[1] = (lhs0 * rhs->qBasis[1] + lhs1 * rhs->qBasis[4] + lhs2 * rhs->qBasis[7]) >> 10;
    lhs->qBasis[2] = (lhs0 * rhs->qBasis[2] + lhs1 * rhs->qBasis[5] + lhs2 * rhs->qBasis[8]) >> 10;

    lhs0 = lhs->qBasis[3];
    lhs1 = lhs->qBasis[4];
    lhs2 = lhs->qBasis[5];
    lhs->qBasis[3] = (lhs0 * rhs->qBasis[0] + lhs1 * rhs->qBasis[3] + lhs2 * rhs->qBasis[6]) >> 10;
    lhs->qBasis[4] = (lhs0 * rhs->qBasis[1] + lhs1 * rhs->qBasis[4] + lhs2 * rhs->qBasis[7]) >> 10;
    lhs->qBasis[5] = (lhs0 * rhs->qBasis[2] + lhs1 * rhs->qBasis[5] + lhs2 * rhs->qBasis[8]) >> 10;

    lhs0 = lhs->qBasis[6];
    lhs1 = lhs->qBasis[7];
    lhs2 = lhs->qBasis[8];
    lhs->qBasis[6] = (lhs0 * rhs->qBasis[0] + lhs1 * rhs->qBasis[3] + lhs2 * rhs->qBasis[6]) >> 10;
    lhs->qBasis[7] = (lhs0 * rhs->qBasis[1] + lhs1 * rhs->qBasis[4] + lhs2 * rhs->qBasis[7]) >> 10;
    lhs->qBasis[8] = (lhs0 * rhs->qBasis[2] + lhs1 * rhs->qBasis[5] + lhs2 * rhs->qBasis[8]) >> 10;

    lhs0 = lhs->translateX;
    lhs1 = lhs->translateY;
    lhs2 = lhs->translateZ;
    lhs->translateX = ((s64)lhs0 * rhs->qBasis[0] + (s64)lhs1 * rhs->qBasis[3] + (s64)lhs2 * rhs->qBasis[6] + rhs->translateX) >> 10;
    lhs->translateY = ((s64)lhs0 * rhs->qBasis[1] + (s64)lhs1 * rhs->qBasis[4] + (s64)lhs2 * rhs->qBasis[7] + rhs->translateY) >> 10;
    lhs->translateZ = ((s64)lhs0 * rhs->qBasis[2] + (s64)lhs1 * rhs->qBasis[5] + (s64)lhs2 * rhs->qBasis[8] + rhs->translateZ) >> 10;
}

void MathGeom_MultiplyMatrixIntoRight(struct MathGeomMatrix *lhs, struct MathGeomMatrix *rhs)
{
    s32 rhs0, rhs1, rhs2;

    rhs->translateX = ((s64)lhs->translateX * rhs->qBasis[0] + (s64)lhs->translateY * rhs->qBasis[3] + (s64)lhs->translateZ * rhs->qBasis[6] + rhs->translateX) >> 10;
    rhs->translateY = ((s64)lhs->translateX * rhs->qBasis[1] + (s64)lhs->translateY * rhs->qBasis[4] + (s64)lhs->translateZ * rhs->qBasis[7] + rhs->translateY) >> 10;
    rhs->translateZ = ((s64)lhs->translateX * rhs->qBasis[2] + (s64)lhs->translateY * rhs->qBasis[5] + (s64)lhs->translateZ * rhs->qBasis[8] + rhs->translateZ) >> 10;

    rhs0 = rhs->qBasis[0];
    rhs1 = rhs->qBasis[3];
    rhs2 = rhs->qBasis[6];
    rhs->qBasis[0] = (rhs0 * lhs->qBasis[0] + rhs1 * lhs->qBasis[1] + rhs2 * lhs->qBasis[2]) >> 10;
    rhs->qBasis[3] = (rhs0 * lhs->qBasis[3] + rhs1 * lhs->qBasis[4] + rhs2 * lhs->qBasis[5]) >> 10;
    rhs->qBasis[6] = (rhs0 * lhs->qBasis[6] + rhs1 * lhs->qBasis[7] + rhs2 * lhs->qBasis[8]) >> 10;

    rhs0 = rhs->qBasis[1];
    rhs1 = rhs->qBasis[4];
    rhs2 = rhs->qBasis[7];
    rhs->qBasis[1] = (rhs0 * lhs->qBasis[0] + rhs1 * lhs->qBasis[1] + rhs2 * lhs->qBasis[2]) >> 10;
    rhs->qBasis[4] = (rhs0 * lhs->qBasis[3] + rhs1 * lhs->qBasis[4] + rhs2 * lhs->qBasis[5]) >> 10;
    rhs->qBasis[7] = (rhs0 * lhs->qBasis[6] + rhs1 * lhs->qBasis[7] + rhs2 * lhs->qBasis[8]) >> 10;

    rhs0 = rhs->qBasis[2];
    rhs1 = rhs->qBasis[5];
    rhs2 = rhs->qBasis[8];
    rhs->qBasis[2] = (rhs0 * lhs->qBasis[0] + rhs1 * lhs->qBasis[1] + rhs2 * lhs->qBasis[2]) >> 10;
    rhs->qBasis[5] = (rhs0 * lhs->qBasis[3] + rhs1 * lhs->qBasis[4] + rhs2 * lhs->qBasis[5]) >> 10;
    rhs->qBasis[8] = (rhs0 * lhs->qBasis[6] + rhs1 * lhs->qBasis[7] + rhs2 * lhs->qBasis[8]) >> 10;
}

void MathGeom_TransformPoint(s32 *src, struct MathGeomMatrix *m, s32 *dst)
{
    dst[0] = ((s64)src[0] * m->qBasis[0] + (s64)src[1] * m->qBasis[3] + (s64)src[2] * m->qBasis[6] + m->translateX) >> 10;
    dst[1] = ((s64)src[0] * m->qBasis[1] + (s64)src[1] * m->qBasis[4] + (s64)src[2] * m->qBasis[7] + m->translateY) >> 10;
    dst[2] = ((s64)src[0] * m->qBasis[2] + (s64)src[1] * m->qBasis[5] + (s64)src[2] * m->qBasis[8] + m->translateZ) >> 10;
}

void MathGeom_TransformPointInPlace(s32 *vec, struct MathGeomMatrix *m)
{
    vec[0] = ((s64)vec[0] * m->qBasis[0] + (s64)vec[1] * m->qBasis[3] + (s64)vec[2] * m->qBasis[6] + m->translateX) >> 10;
    vec[1] = ((s64)vec[0] * m->qBasis[1] + (s64)vec[1] * m->qBasis[4] + (s64)vec[2] * m->qBasis[7] + m->translateY) >> 10;
    vec[2] = ((s64)vec[0] * m->qBasis[2] + (s64)vec[1] * m->qBasis[5] + (s64)vec[2] * m->qBasis[8] + m->translateZ) >> 10;
}

void MathGeom_ProjectPoint(struct MathGeomMatrix *m, s32 *src, s32 *dst)
{
    s32 w = (s64)0x100000 / (((s64)src[0] * m->translateX + (s64)src[1] * m->translateY + (s64)src[2] * m->translateZ + 0x100000) >> 10);
    dst[0] = ((((s64)src[0] * m->qBasis[0] + (s64)src[1] * m->qBasis[1] + (s64)src[2] * m->qBasis[2]) >> 10) * (s64)w) >> 10;
    dst[1] = ((((s64)src[0] * m->qBasis[3] + (s64)src[1] * m->qBasis[4] + (s64)src[2] * m->qBasis[5]) >> 10) * (s64)w) >> 10;
    dst[2] = ((((s64)src[0] * m->qBasis[6] + (s64)src[1] * m->qBasis[7] + (s64)src[2] * m->qBasis[8]) >> 10) * (s64)w) >> 10;
}

void MathGeom_ProjectPointInPlace(struct MathGeomMatrix *m, s32 *vec)
{
    s32 x = vec[0];
    s32 y = vec[1];
    s32 w = 0x100000 / ((x * m->translateX + y * m->translateY + vec[2] * m->translateZ + 0x100000) >> 10);
    vec[0] = ((((s64)x * m->qBasis[0] + (s64)y * m->qBasis[1] + (s64)vec[2] * m->qBasis[2]) >> 10) * (s64)w) >> 10;
    vec[1] = ((((s64)x * m->qBasis[3] + (s64)y * m->qBasis[4] + (s64)vec[2] * m->qBasis[5]) >> 10) * (s64)w) >> 10;
    vec[2] = ((((s64)x * m->qBasis[6] + (s64)y * m->qBasis[7] + (s64)vec[2] * m->qBasis[8]) >> 10) * (s64)w) >> 10;
}

void MathGeom_SetMatrixRotationX(MathGeomVecQuatMatrix *matrix, u16 angle)
{
    u32 *wordCursor;
    s16 cosine;
    s16 sine;
    u8 i;

    wordCursor = (u32 *)matrix;
    for (i = 0; i < sizeof(MathGeomVecQuatMatrix); i += 4) {
        *wordCursor++ = 0;
    };
    ((MathGeomVecQuatMatrix *)wordCursor)->m22 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->m11 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->yOrM00 = 0x400;
    sine = SIN(angle) >> 4;
    cosine = COS(angle) >> 4;
    matrix->m11 = cosine;
    matrix->m12 = sine;
    matrix->m21 = -sine;
    matrix->m22 = cosine;
}

void MathGeom_SetMatrixRotationY(MathGeomVecQuatMatrix *matrix, u16 angle)
{
    u32 *wordCursor;
    s16 cosine;
    s16 sine;
    u8 i;

    wordCursor = (u32 *)matrix;
    for (i = 0; i < sizeof(MathGeomVecQuatMatrix); i += 4) {
        *wordCursor++ = 0;
    };
    ((MathGeomVecQuatMatrix *)wordCursor)->m22 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->m11 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->yOrM00 = 0x400;
    sine = SIN(angle) >> 4;
    cosine = COS(angle) >> 4;
    matrix->yOrM00 = cosine;
    matrix->wOrM02 = -sine;
    matrix->m20 = sine;
    matrix->m22 = cosine;
}

void MathGeom_SetMatrixRotationZ(MathGeomVecQuatMatrix *matrix, u16 angle)
{
    u32 *wordCursor;
    s16 cosine;
    s16 sine;
    u8 i;

    wordCursor = (u32 *)matrix;
    for (i = 0; i < sizeof(MathGeomVecQuatMatrix); i += 4) {
        *wordCursor++ = 0;
    };
    ((MathGeomVecQuatMatrix *)wordCursor)->m22 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->m11 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->yOrM00 = 0x400;
    sine = SIN(angle) >> 4;
    cosine = COS(angle) >> 4;
    matrix->yOrM00 = cosine;
    matrix->zOrM01 = sine;
    matrix->m10 = -sine;
    matrix->m11 = cosine;
}

void MathGeom_SetMatrixAxisAngle(MathGeomVecQuatMatrix *matrix, u16 angle, MathGeomVecQuatMatrix *axis)
{
    u32 *wordCursor;
    u8 i;
    s32 sin, cos;
    s32 oneMinusCos;
    s32 x, y, z;
    s32 xy, yz, zx;
    s32 tmp;

    wordCursor = (u32 *)matrix;
    for (i = 0; i < sizeof(MathGeomVecQuatMatrix); i += 4) {
        *wordCursor++ = 0;
    }
    ((MathGeomVecQuatMatrix *)wordCursor)->m22 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->m11 = 0x400;
    ((MathGeomVecQuatMatrix *)wordCursor)->yOrM00 = 0x400;

    sin = (u16)SIN(angle) << 16;
    cos = COS(angle) >> 4;
    x = axis->x;
    y = axis->yOrM00;
    xy = (((x * y) >> 10) * (oneMinusCos = 0x400 - cos)) << 6;
    z = axis->zOrM01;
    yz = (((y * z) >> 10) * oneMinusCos) << 6;
    zx = (((x * z) >> 10) * oneMinusCos) << 6;

    matrix->yOrM00 = cos + ((((x * x) >> 10) * oneMinusCos) >> 10);
    tmp = (axis->zOrM01 * (sin >> 20)) >> 10;
    matrix->zOrM01 = (xy >> 16) + tmp;
    tmp = (axis->yOrM00 * (sin >> 20)) >> 10;
    matrix->wOrM02 = (zx >> 16) - tmp;
    matrix->m10 = (xy >> 16) - ((axis->zOrM01 * (sin >> 20)) >> 10);
    matrix->m11 = cos + ((((axis->yOrM00 * axis->yOrM00) >> 10) * oneMinusCos) >> 10);
    tmp = (axis->x * (sin >> 20)) >> 10;
    matrix->m12 = (yz >> 16) + tmp;
    matrix->m20 = (zx >> 16) + ((axis->yOrM00 * (sin >> 20)) >> 10);
    matrix->m21 = (yz >> 16) - ((axis->x * (sin >> 20)) >> 10);
    matrix->m22 = cos + ((((axis->zOrM01 * axis->zOrM01) >> 10) * oneMinusCos) >> 10);
}

void MathGeom_SetMatrixFromEuler(struct MathGeomMatrix *matrix, u16 angleY, u16 angleX, u16 angleZ)
{
    s16 sinX = SIN(angleX) >> 4;
    s16 cosX = COS(angleX) >> 4;
    s16 sinY = SIN(angleY) >> 4;
    s16 cosY = COS(angleY) >> 4;
    s16 sinZ = SIN(angleZ) >> 4;
    s16 cosZ = COS(angleZ) >> 4;

    matrix->qBasis[0] = FIXED10_MULTIPLY(cosZ, cosY) + FIXED10_MULTIPLY(FIXED10_MULTIPLY(sinZ, sinX), sinY);
    matrix->qBasis[1] = FIXED10_MULTIPLY(sinZ, cosX);
    matrix->qBasis[2] = FIXED10_MULTIPLY(-cosZ, sinY) + FIXED10_MULTIPLY(FIXED10_MULTIPLY(sinZ, sinX), cosY);
    matrix->qBasis[3] = FIXED10_MULTIPLY(-sinZ, cosY) + FIXED10_MULTIPLY(sinY, FIXED10_MULTIPLY(sinX, cosZ));
    matrix->qBasis[4] = FIXED10_MULTIPLY(cosZ, cosX);
    matrix->qBasis[5] = FIXED10_MULTIPLY(sinY, sinZ) + FIXED10_MULTIPLY(cosY, FIXED10_MULTIPLY(sinX, cosZ));
    matrix->qBasis[6] = FIXED10_MULTIPLY(cosX, sinY);
    matrix->qBasis[7] = -sinX;
    matrix->qBasis[8] = FIXED10_MULTIPLY(cosX, cosY);

    matrix->translateZ = 0;
    matrix->translateY = 0;
    matrix->translateX = 0;
}

void MathGeom_SetMatrixLookAt(struct MathGeomMatrix *m, s32 *eye, s32 *target, s16 *up)
{
    s32 sum;

    m->translateX = eye[0];
    m->translateY = eye[1];
    m->translateZ = eye[2];

    {
        s16 *fwd = &m->qBasis[6];
        m->qBasis[6] = target[0] - eye[0];
        fwd[1] = target[1] - eye[1];
        fwd[2] = target[2] - eye[2];
        sum = m->qBasis[6] + m->qBasis[7] + m->qBasis[8];
        if (sum < 0) {
            sum = -sum;
        }
        if (sum > 0x20) {
            s32 inv = 0x100000 / (u16)Sqrt(m->qBasis[6] * m->qBasis[6] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
            m->qBasis[6] = (inv * m->qBasis[6]) >> 10;
            fwd[1] = (inv * fwd[1]) >> 10;
            fwd[2] = (inv * fwd[2]) >> 10;
        } else {
            m->qBasis[6] = 0;
            m->qBasis[7] = 0;
            m->qBasis[8] = 0x400;
        }
    }

    {
        s16 *fwd = &m->qBasis[6];
        s16 *right = &m->qBasis[0];
        m->qBasis[0] = (up[1] * fwd[2] - up[2] * fwd[1]) >> 10;
        right[1] = (up[2] * m->qBasis[6] - up[0] * fwd[2]) >> 10;
        right[2] = (up[0] * fwd[1] - up[1] * m->qBasis[6]) >> 10;
        sum = m->qBasis[0] + m->qBasis[1] + m->qBasis[2];
        if (sum < 0) {
            sum = -sum;
        }
        if (sum > 0x20) {
            s32 inv = 0x100000 / (u16)Sqrt(m->qBasis[0] * m->qBasis[0] + right[1] * right[1] + right[2] * right[2]);
            m->qBasis[0] = (inv * m->qBasis[0]) >> 10;
            right[1] = (inv * right[1]) >> 10;
            right[2] = (inv * right[2]) >> 10;
        } else {
            m->qBasis[0] = 0x400;
            m->qBasis[1] = 0;
            m->qBasis[2] = 0;
        }
    }

    {
        s16 *fwd = &m->qBasis[6];
        s16 *right = &m->qBasis[0];
        s16 *upOut = &m->qBasis[3];
        m->qBasis[3] = (fwd[1] * right[2] - fwd[2] * right[1]) >> 10;
        upOut[1] = (fwd[2] * m->qBasis[0] - m->qBasis[6] * right[2]) >> 10;
        upOut[2] = (m->qBasis[6] * right[1] - fwd[1] * m->qBasis[0]) >> 10;
        sum = m->qBasis[3] + m->qBasis[4] + m->qBasis[5];
        if (sum < 0) {
            sum = -sum;
        }
        if (sum > 0x20) {
            s32 inv = 0x100000 / (u16)Sqrt(m->qBasis[3] * m->qBasis[3] + upOut[1] * upOut[1] + upOut[2] * upOut[2]);
            m->qBasis[3] = (inv * m->qBasis[3]) >> 10;
            upOut[1] = (inv * upOut[1]) >> 10;
            upOut[2] = (inv * upOut[2]) >> 10;
        } else {
            m->qBasis[3] = 0;
            m->qBasis[4] = 0x400;
            m->qBasis[5] = 0;
        }
    }
}

void MathGeom_TransposeMatrix(struct MathGeomMatrix *matrix)
{
    matrix->qBasis[1] ^= matrix->qBasis[3];
    matrix->qBasis[3] ^= matrix->qBasis[1];
    matrix->qBasis[1] ^= matrix->qBasis[3];

    matrix->qBasis[2] ^= matrix->qBasis[6];
    matrix->qBasis[6] ^= matrix->qBasis[2];
    matrix->qBasis[2] ^= matrix->qBasis[6];

    matrix->qBasis[5] ^= matrix->qBasis[7];
    matrix->qBasis[7] ^= matrix->qBasis[5];
    matrix->qBasis[5] ^= matrix->qBasis[7];
}

void MathGeom_InvertMatrix(struct MathGeomMatrix *m)
{
    struct MathGeomMatrix copy;
    s32 invDet;
    s32 negInvDet;

    invDet = 0x100000
        / (m->qBasis[0] * ((m->qBasis[4] * m->qBasis[8] - m->qBasis[5] * m->qBasis[7]) >> 10)
           - m->qBasis[1] * ((m->qBasis[3] * m->qBasis[8] - m->qBasis[5] * m->qBasis[6]) >> 10)
           + m->qBasis[2] * ((m->qBasis[3] * m->qBasis[7] - m->qBasis[4] * m->qBasis[6]) >> 10));

    copy = *m;

    m->qBasis[0] = (invDet * ((copy.qBasis[4] * copy.qBasis[8] - copy.qBasis[5] * copy.qBasis[7]) >> 10)) >> 10;
    negInvDet = -invDet;
    m->qBasis[1] = (negInvDet * ((copy.qBasis[1] * copy.qBasis[8] - copy.qBasis[2] * copy.qBasis[7]) >> 10)) >> 10;
    m->qBasis[2] = (invDet * ((copy.qBasis[1] * copy.qBasis[5] - copy.qBasis[2] * copy.qBasis[4]) >> 10)) >> 10;

    m->qBasis[3] = (negInvDet * ((copy.qBasis[3] * copy.qBasis[8] - copy.qBasis[5] * copy.qBasis[6]) >> 10)) >> 10;
    m->qBasis[4] = (invDet * ((copy.qBasis[0] * copy.qBasis[8] - copy.qBasis[2] * copy.qBasis[6]) >> 10)) >> 10;
    m->qBasis[5] = (negInvDet * ((copy.qBasis[0] * copy.qBasis[5] - copy.qBasis[2] * copy.qBasis[3]) >> 10)) >> 10;

    m->qBasis[6] = (invDet * ((copy.qBasis[3] * copy.qBasis[7] - copy.qBasis[4] * copy.qBasis[6]) >> 10)) >> 10;
    m->qBasis[7] = (negInvDet * ((copy.qBasis[0] * copy.qBasis[7] - copy.qBasis[1] * copy.qBasis[6]) >> 10)) >> 10;
    m->qBasis[8] = (invDet * ((copy.qBasis[0] * copy.qBasis[4] - copy.qBasis[1] * copy.qBasis[3]) >> 10)) >> 10;

    ((s16 *)&m->translateX)[0] = -((s64)copy.translateX * copy.qBasis[0] + (s64)copy.translateY * copy.qBasis[3] + (s64)copy.translateZ * copy.qBasis[6]) >> 10;
    ((s16 *)&m->translateX)[1] = -((s64)copy.translateX * copy.qBasis[1] + (s64)copy.translateY * copy.qBasis[4] + (s64)copy.translateZ * copy.qBasis[7]) >> 10;
    ((s16 *)&m->translateX)[2] = -((s64)copy.translateX * copy.qBasis[2] + (s64)copy.translateY * copy.qBasis[5] + (s64)copy.translateZ * copy.qBasis[8]) >> 10;
}

void MathGeom_InvertRigidMatrix(struct MathGeomMatrix *matrix)
{
    s32 x, y, z;
    MathGeom_TransposeMatrix(matrix);
    x = -matrix->translateX;
    matrix->translateX = x;
    y = -matrix->translateY;
    matrix->translateY = y;
    z = -matrix->translateZ;
    matrix->translateZ = z;
    matrix->translateX = ((s64)x * matrix->qBasis[0] + (s64)y * matrix->qBasis[3] + (s64)z * matrix->qBasis[6]) >> 10;
    matrix->translateY = ((s64)x * matrix->qBasis[1] + (s64)y * matrix->qBasis[4] + (s64)z * matrix->qBasis[7]) >> 10;
    matrix->translateZ = ((s64)x * matrix->qBasis[2] + (s64)y * matrix->qBasis[5] + (s64)z * matrix->qBasis[8]) >> 10;
}

void MathGeom_SetMatrixFromQuaternion(struct MathGeomMatrix *matrix, MathGeomVecQuatMatrix *quat)
{
    s32 twoX = quat->x * 2;
    s32 twoY = quat->yOrM00 * 2;
    s32 twoZ = quat->zOrM01 * 2;
    s32 xw = (twoX * quat->wOrM02) << 6;
    s32 yw = (twoY * quat->wOrM02) << 6;
    s32 zw = (twoZ * quat->wOrM02) << 6;
    s32 xx = (twoX * quat->x) << 6;
    s32 xy = (twoY * quat->x) << 6;
    s32 xz = (twoZ * quat->x) << 6;
    s32 yy = (twoY * quat->yOrM00) << 6;
    s32 yz = (twoZ * quat->yOrM00) << 6;
    s32 zz = (twoZ * quat->zOrM01) << 6;

    matrix->translateX = 0;
    matrix->qBasis[0] = 0x400 - ((yy >> 16) + (zz >> 16));
    matrix->qBasis[1] = (xy >> 16) - (zw >> 16);
    matrix->qBasis[2] = (xz >> 16) + (yw >> 16);
    matrix->qBasis[3] = (xy >> 16) + (zw >> 16);
    matrix->qBasis[4] = 0x400 - ((zz >> 16) + (xx >> 16));
    matrix->qBasis[5] = (yz >> 16) - (xw >> 16);
    matrix->qBasis[6] = (xz >> 16) - (yw >> 16);
    matrix->qBasis[7] = (yz >> 16) + (xw >> 16);
    matrix->qBasis[8] = 0x400 - ((xx >> 16) + (yy >> 16));
    asm("" ::: "memory");
    matrix->translateZ = matrix->translateX;
    matrix->translateY = matrix->translateX;
}

// void sub_8085314(struct MathGeomMatrix *p1, struct MathGeomMatrix *p2)
// {
//     s32 unk0 = p2->unk0 * 2;
//     s32 unk2 = p2->unk2[0] * 2;
//     s32 unk4 = p2->unk2[1] * 2;
//     s32 temp0 = (p2->unk2[0] * unk2 * 0x40) >> 0x10;
//     s32 temp1 = (p2->unk2[1] * unk4 * 0x40) >> 0x10;

//     s16 temp2, temp3, temp4, temp5, temp6;

//     p1->unk14 = 0;
//     p1->unk2[0] = 0x400 - (temp0 + temp1);

//     temp2 = (p2->unk2[2] * unk4 * 0x40) >> 0x10;
//     temp3 = (p2->unk0 * unk2 * 0x40) >> 0x10;

//     p1->unk2[1] = temp3 - temp2;

//     temp4 = (p2->unk0 * unk4 * 0x40) >> 0x10;
//     temp5 = (p2->unk2[2] * unk2 * 0x40) >> 0x10;

//     p1->unk2[2] = temp4 + temp5;
//     p1->unk2[3] = temp3 + temp2;

//     temp3 = (p2->unk0 * unk0 * 0x40) >> 0x10;
//     p1->unk2[4] = 0x400 - (temp1 + temp3);

//     temp1 = (p2->unk2[2] * unk0 * 0x40) >> 0x10;
//     temp6 = (p2->unk2[0] * unk4 * 0x40) >> 0x10;

//     p1->unk2[5] = temp6 - temp1;
//     p1->unk2[6] = temp4 - temp5;
//     p1->unk2[7] = temp6 + temp1;
//     p1->unk2[8] = 0x400 - (temp3 + temp0);
//     p1->unk1C = p1->unk14;
//     p1->unk18 = p1->unk14;
// }

void MathGeom_SetMatrixFromEuler(struct MathGeomMatrix *, u16, u16, u16);

struct MathGeomMatrix *MathGeom_UpdateNodeLocalMatrix(struct MathGeomNode *node)
{
    if (!(node->flags & 1)) {
        if (node->localMatrixMode == 1) {
            MathGeom_SetMatrixFromEuler(&node->localMatrix, node->angleY, node->angleX, node->angleZ);
            node->localMatrix.qBasis[0] = (node->qScaleX * node->localMatrix.qBasis[0]) >> 10;
            node->localMatrix.qBasis[1] = (node->qScaleX * node->localMatrix.qBasis[1]) >> 10;
            node->localMatrix.qBasis[2] = (node->qScaleX * node->localMatrix.qBasis[2]) >> 10;

            node->localMatrix.qBasis[3] = (node->qScaleY * node->localMatrix.qBasis[3]) >> 10;
            node->localMatrix.qBasis[4] = (node->qScaleY * node->localMatrix.qBasis[4]) >> 10;
            node->localMatrix.qBasis[5] = (node->qScaleY * node->localMatrix.qBasis[5]) >> 10;

            node->localMatrix.qBasis[6] = (node->qScaleZ * node->localMatrix.qBasis[6]) >> 10;
            node->localMatrix.qBasis[7] = (node->qScaleZ * node->localMatrix.qBasis[7]) >> 10;
            node->localMatrix.qBasis[8] = (node->qScaleZ * node->localMatrix.qBasis[8]) >> 10;

            node->localMatrix.translateX = node->posX;
            node->localMatrix.translateY = node->posY;
            node->localMatrix.translateZ = node->posZ;
        }
        node->flags |= 1;
    }

    return &node->localMatrix;
}

u16 Rng_NextValue(void)
{
    u32 new;
    // These need to be loaded
    // and referenced as pointers to
    // match asm
    u32 *pPrev = &gRngOlderWord;
    u32 *pCurrent = &gRngNewerWord;

    u32 prev = *pPrev;
    gRngOlderWord = *pCurrent;

    // This calculation has to be done
    // in 2 stages to match asm
    new = prev + RNG_ADD_CONSTANT;
    new += *pCurrent;

    // Could use the pointer here
    // but it's more clear when we assign
    gRngNewerWord = new;

    // Take the top 16 bits
    return ((u16 *)&gRngNewerWord)[1];
}

void Rng_SetSeed(u32 a, u32 b)
{
    gRngOlderWord = a;
    gRngNewerWord = b;
}

u32 MathGeom_LargerMagnitude(s32 a, s32 b)
{
    if (a < 0) {
        a = -a;
    }

    if (b < 0) {
        b = -b;
    }

    if (b < a) {
        return a;
    }
    return b;
}

// AbsSumMul
// NOTE(Jace): Seems to approximate the length of a vector
// If so, 'NormalizeVector' might be a reasonable name?
u32 MathGeom_EstimateLength2d(s32 dx, s32 dy)
{
    if (dx < 0) {
        dx = -dx;
    }

    if (dy < 0) {
        dy = -dy;
    }

    if (dx > dy) {
        return (((u64)dx * Q(0.9609375)) + ((u64)dy * Q(0.3984375))) >> 8;
    } else {
        return (((u64)dy * Q(0.9609375)) + ((u64)dx * Q(0.3984375))) >> 8;
    }
}

s16 MathInterp_GetShortestAngleDelta(u16 angleA, u16 angleB, u8 angleBits)
{
    u32 fullCircle = (1 << angleBits);
    u16 angleMask = fullCircle - 1;

    angleB -= angleA;
    angleB &= angleMask;

    if (angleB <= (fullCircle / 2)) {
        return angleB;
    } else {
        return (angleB - fullCircle);
    }
}

u32 MathInterp_LerpValue(s32 from, s32 to, s32 factor, u8 fracBits)
{
    s64 scaledDelta = (s64)factor * (from - to);

    return from - (scaledDelta >> fracBits);
}

u16 MathInterp_LerpAngle(u16 fromAngle, u16 toAngle, u8 angleBits, s16 factor, u8 factorShift)
{
    u16 wrappedDelta = toAngle;
    u32 fullCircle = (1 << angleBits);
    s32 angleMask = fullCircle - 1;
    u32 rawDelta = wrappedDelta - fromAngle;
    u16 step;
    s32 signedDelta;
    wrappedDelta = (rawDelta & angleMask);
    if (wrappedDelta > fullCircle >> 1) {
        signedDelta = (s16)(wrappedDelta - fullCircle);
    } else {
        signedDelta = (s16)wrappedDelta;
    }
    step = -((factor * -signedDelta) >> factorShift);
    return (fromAngle + step) & ((1 << angleBits) - 1);
}

s32 MathInterp_LerpValueRepeated(s32 value, s32 target, s32 factor, u8 fracBits, u8 extraSteps)
{
    do {
        value -= (((s64)factor * (s64)(value - target))) >> fracBits;
        extraSteps -= 1;
    } while (extraSteps != 0xFF);

    return value;
}

s32 MathInterp_LerpByPoweredFactor(s32 base, s32 value, s32 factor, u8 fracBits, u8 extraSteps)
{
    do {
        value = base - ((((s64)factor * (s64)(base - value))) >> fracBits);
        extraSteps -= 1;
    } while (extraSteps != 0xFF);

    return value;
}

s32 MathInterp_CalcFirstKeyOutHandle(s32 key0, s32 key1, s32 key2) { return (key0 * 7 + key1 * 6 - key2) / 12; }

s32 MathInterp_CalcLastKeyInHandle(s32 key0, s32 key1, s32 key2) { return ((key1 * 6 - key0) + key2 * 7) / 12; }

s32 MathInterp_CalcMidKeyInHandle(s32 prevKey, s32 key, s32 nextKey) { return ((prevKey + key * 8) - nextKey) >> 3; }

s32 MathInterp_CalcMidKeyOutHandle(s32 prevKey, s32 key, s32 nextKey) { return ((key * 8 - prevKey) + nextKey) >> 3; }

s32 MathInterp_CalcChordTangentTensioned(s32 key0, s32 key1, s32 tension, s32 unusedContinuity, u32 unusedBias, u8 fracBits) { return ((s64)(key1 - key0) * (s64)((1 << fracBits) - tension)) >> fracBits; }

s32 MathInterp_CalcChordTangent(s32 key0, s32 key1) { return key1 - key0; }

s32 MathInterp_CalcStartTangentTensioned(s32 key0, s32 neighbourTangent, s32 key1, s32 tension, s32 unusedContinuity, s32 unusedBias, u8 fracBits)
{
    key0 = key1 - key0;
    key0 += key0 >> 1;
    key0 -= (neighbourTangent >> 1);
    return ((s64)(key0) * ((1 << fracBits) - tension)) >> fracBits;
}

s32 MathInterp_CalcStartTangent(s32 key0, s32 neighbourTangent, s32 key1) { return ((key1 - key0) + ((key1 - key0) >> 1)) - (neighbourTangent >> 1); }

// same as MathInterp_CalcStartTangentTensioned
s32 MathInterp_CalcEndTangentTensioned(s32 key0, s32 neighbourTangent, s32 key1, s32 tension, s32 unusedContinuity, s32 unusedBias, u8 fracBits)
{
    key0 = key1 - key0;
    key0 += key0 >> 1;
    key0 -= (neighbourTangent >> 1);
    return ((s64)(key0) * ((1 << fracBits) - tension)) >> fracBits;
}

s32 MathInterp_CalcEndTangent(s32 key0, s32 neighbourTangent, s32 key1) { return ((key1 - key0) + ((key1 - key0) >> 1)) - (neighbourTangent >> 1); }

s32 MathInterp_CalcIncomingTangentTcb(s32 prevKey, s32 key, s32 nextKey, s32 tension, s32 continuity, s32 bias, u8 fracBits)
{
    s32 prevChord = ((s64)(key - prevKey) * (s64)(bias + (1 << fracBits))) >> fracBits;
    s64 nextChord = ((s64)(nextKey - key) * (s64)((1 << fracBits) - bias)) >> fracBits;
    s64 prevChord64 = prevChord;
    s64 blend = ((s32)(nextChord - prevChord) * (s64)((1 << (fracBits - 1)) + (continuity >> 1))) >> fracBits;
    return ((s64)(blend + prevChord64) * (s64)((1 << fracBits) - tension)) >> fracBits;
}

s32 MathInterp_CalcOutgoingTangentTcb(s32 prevKey, s32 key, s32 nextKey, s32 tension, s32 continuity, s32 bias, u8 fracBits)
{
    s32 prevChord = ((s64)(key - prevKey) * (s64)(bias + (1 << fracBits))) >> fracBits;
    s64 nextChord = ((s64)(nextKey - key) * (s64)((1 << fracBits) - bias)) >> fracBits;
    s64 prevChord64 = prevChord;
    s64 blend = ((s32)(nextChord - prevChord) * (s64)((1 << (fracBits - 1)) - (continuity >> 1))) >> fracBits;
    return ((s64)(blend + prevChord64) * (s64)((1 << fracBits) - tension)) >> fracBits;
}

s32 MathInterp_CalcCentralTangent(s32 prevKey, s32 key, s32 nextKey)
{
    s32 prevChord = (key - prevKey);
    s32 halfChordChange = (nextKey - key);
    halfChordChange -= prevChord;
    halfChordChange >>= 1;
    return prevChord + halfChordChange;
}

s16 MathInterp_EvalBSplineSegment(s16 *controlPoints, u16 t)
{
    s32 cubicWeight, tSquared, unusedScratch;
    u32 weightedSum;
    cubicWeight = (4095 - t);

    cubicWeight = (cubicWeight * (SQUARED(cubicWeight) >> 12)) >> 12; // (r7 * ((r7 * r7) / 4096)) / 4096
    weightedSum = (cubicWeight * controlPoints[0] * 171) >> 10; // / 1024
    controlPoints++;

    tSquared = SQUARED(t) >> 12; // (r1 * r1) / 1024
    cubicWeight = (tSquared * t) >> 12; // (r3 * r1) / 1024
    weightedSum += (controlPoints[0] * (((((tSquared * t) >> 13) - tSquared) + kMathInterpBSplineBasisConstants[0])));
    controlPoints++;

    weightedSum += (controlPoints[0] * (((((t + tSquared)) - cubicWeight) >> 1) + kMathInterpBSplineBasisConstants[1]));
    weightedSum += ((cubicWeight * controlPoints[1] * 171) >> 10);

    return weightedSum / 4096;
}

u16 MathInterp_SampleBSplineWrap10(s16 *controlPoints, u16 position)
{
    s32 cubicWeight, tSquared, unusedScratch;
    u32 weightedSum;

    s16 *segmentPoints = &controlPoints[position / 4096];
    u16 t = position % 4096;
    cubicWeight = (4095 - t);

    cubicWeight = (cubicWeight * (SQUARED(cubicWeight) >> 12)) >> 12; // (r7 * ((r7 * r7) / 4096)) / 4096
    weightedSum = (cubicWeight * segmentPoints[0] * 171) >> 10; // / 1024

    tSquared = SQUARED(t) >> 12; // (r1 * r1) / 1024
    cubicWeight = (tSquared * t) >> 12; // (r3 * r1) / 1024

    weightedSum += (segmentPoints[1] * (((((tSquared * t) >> 13) - tSquared) + kMathInterpBSplineBasisConstants[0])));

    segmentPoints += 2;

    weightedSum += (segmentPoints[0] * (((((t + tSquared)) - cubicWeight) >> 1) + kMathInterpBSplineBasisConstants[1]));
    weightedSum += ((cubicWeight * segmentPoints[1] * 171) >> 10);

    weightedSum *= 1024;
    weightedSum /= 1024;
    return weightedSum / 4096;
}

// Found here in SA3
// Almost identical to MathInterp_SampleBSplineWrap10,
// just mul/div by 16 at the end, not 1024.
s16 MathInterp_SampleBSplineS16(s16 *controlPoints, u16 position)
{
    s32 cubicWeight, tSquared, unusedScratch;
    u32 weightedSum;

    s16 *segmentPoints = &controlPoints[position / 4096];
    u16 t = position % 4096;
    cubicWeight = (4095 - t);

    cubicWeight = (cubicWeight * (SQUARED(cubicWeight) >> 12)) >> 12; // (r7 * ((r7 * r7) / 4096)) / 4096
    weightedSum = (cubicWeight * segmentPoints[0] * 171) >> 10; // / 1024

    tSquared = SQUARED(t) >> 12; // (r1 * r1) / 1024
    cubicWeight = (tSquared * t) >> 12; // (r3 * r1) / 1024

    weightedSum += (segmentPoints[1] * (((((tSquared * t) >> 13) - tSquared) + kMathInterpBSplineBasisConstants[0])));

    segmentPoints += 2;

    weightedSum += (segmentPoints[0] * (((((t + tSquared)) - cubicWeight) >> 1) + kMathInterpBSplineBasisConstants[1]));
    weightedSum += ((cubicWeight * segmentPoints[1] * 171) >> 10);

    weightedSum *= 16;
    weightedSum /= 16;
    return weightedSum / 4096;
}

void MathGeom_ResetTransform2d(MathGeomVecQuatMatrix *xform)
{
    xform->x = 0;
    xform->yOrM00 = 0x400;
    xform->zOrM01 = 0x400;
    // TODO: probably wrong type
    *(u32 *)&xform->m10 = 0;
    *(u32 *)&xform->m12 = 0;
}

void MathGeom_NormalizeVector(MathGeomVecQuatMatrix *vec, u8 fracBits)
{
    u16 length = Sqrt(SQUARED(vec->x) + SQUARED(vec->yOrM00) + SQUARED(vec->zOrM01));
    u32 doubleBits = (fracBits << 1);
    s32 invLength = (1 << doubleBits) / length;
    vec->x = (invLength * vec->x) >> fracBits;
    vec->yOrM00 = (invLength * vec->yOrM00) >> fracBits;
    vec->zOrM01 = (invLength * vec->zOrM01) >> fracBits;
}

s32 MathGeom_DotVectors(MathGeomVecQuatMatrix *lhs, MathGeomVecQuatMatrix *rhs, u8 fracBits)
{
    u32 unusedShift = fracBits;
    return ((lhs->x * rhs->x) + (lhs->yOrM00 * rhs->yOrM00) + (lhs->zOrM01 * rhs->zOrM01)) >> fracBits;
}

void MathGeom_CrossVectors(MathGeomVecQuatMatrix *lhs, MathGeomVecQuatMatrix *rhs, MathGeomVecQuatMatrix *out, u8 fracBits)
{
    u32 shift = fracBits;
    out->x = ((lhs->yOrM00 * rhs->zOrM01) - (lhs->zOrM01 * rhs->yOrM00)) >> shift;
    out->yOrM00 = ((lhs->zOrM01 * rhs->x) - (lhs->x * rhs->zOrM01)) >> shift;
    out->zOrM01 = ((lhs->x * rhs->yOrM00) - (lhs->yOrM00 * rhs->x)) >> shift;
}

void MathGeom_SetQuaternionIdentity(MathGeomVecQuatMatrix *quat)
{
    quat->zOrM01 = 0;
    quat->yOrM00 = 0;
    quat->x = 0;

    quat->wOrM02 = 0x400;
}

void MathGeom_ConjugateQuaternion(MathGeomVecQuatMatrix *quat)
{
    quat->x = -quat->x;
    quat->yOrM00 = -quat->yOrM00;
    quat->zOrM01 = -quat->zOrM01;
}

void MathGeom_SetQuaternionRotationX(MathGeomVecQuatMatrix *quat, u16 angle)
{
    s32 sin;
    angle = angle >> 1;
    sin = SIN(angle) >> 4;
    quat->x = sin;
    quat->yOrM00 = 0;
    quat->zOrM01 = 0;
    quat->wOrM02 = COS(angle) >> 4;
}

void MathGeom_SetQuaternionRotationY(MathGeomVecQuatMatrix *quat, u16 angle)
{
    s32 sin;
    angle = angle >> 1;
    sin = SIN(angle) >> 4;
    quat->x = 0;
    quat->yOrM00 = sin;
    quat->zOrM01 = 0;
    quat->wOrM02 = COS(angle) >> 4;
}

void MathGeom_SetQuaternionRotationZ(MathGeomVecQuatMatrix *quat, u16 angle)
{
    s32 sin;
    angle = angle >> 1;
    sin = SIN(angle) >> 4;
    quat->x = 0;
    quat->yOrM00 = 0;
    quat->zOrM01 = sin;
    quat->wOrM02 = COS(angle) >> 4;
}

void MathGeom_SetQuaternionAxisAngle(MathGeomVecQuatMatrix *quat, u16 angle, MathGeomVecQuatMatrix *axis)
{
    s32 sin;
    angle = angle >> 1;
    sin = SIN(angle) >> 4;
    quat->x = (sin * axis->x) >> 10;
    quat->yOrM00 = (sin * axis->yOrM00) >> 10;
    quat->zOrM01 = (sin * axis->zOrM01) >> 10;
    quat->wOrM02 = COS(angle) >> 4;
}

void MathGeom_ClearMatrix(MathGeomVecQuatMatrix *matrix)
{
    u8 i;
    MathGeomVecQuatMatrix *curr = matrix;
    // memset
    for (i = 0; i < 32; i += 4) {
        u32 *p = (u32 *)curr;
        *p = 0;
        p++;
        curr = (MathGeomVecQuatMatrix *)p;
    }
}

void MathGeom_SetMatrixIdentity(MathGeomVecQuatMatrix *matrix)
{
    u8 i;
    MathGeomVecQuatMatrix *curr = matrix;
    // memset
    for (i = 0; i < 32; i += 4) {
        u32 *p = (u32 *)curr;
        *p = 0;
        p++;
        curr = (MathGeomVecQuatMatrix *)p;
    }
    curr->m22 = 0x400;
    curr->m11 = 0x400;
    curr->yOrM00 = 0x400;
}

void MathGeom_SetMatrixTranslation(MathGeomVecQuatMatrix *matrix, u32 x, u32 y, u32 z)
{
    u8 i;
    MathGeomVecQuatMatrix *curr = matrix;
    // memset
    for (i = 0; i < 32; i += 4) {
        u32 *p = (u32 *)curr;
        *p = 0;
        p++;
        curr = (MathGeomVecQuatMatrix *)p;
    }
    curr->m22 = 0x400;
    curr->m11 = 0x400;
    curr->yOrM00 = 0x400;

    matrix->translateX = x;
    matrix->translateY = y;
    matrix->translateZ = z;
}

void MathGeom_SetMatrixScale(MathGeomVecQuatMatrix *matrix, u32 scaleX, u32 scaleY, u32 scaleZ)
{
    u8 i;
    MathGeomVecQuatMatrix *curr = matrix;
    // memset
    for (i = 0; i < 32; i += 4) {
        u32 *p = (u32 *)curr;
        *p = 0;
        p++;
        curr = (MathGeomVecQuatMatrix *)p;
    }
    curr->m22 = 0x400;
    curr->m11 = 0x400;
    curr->yOrM00 = 0x400;

    matrix->yOrM00 = scaleX;
    matrix->m11 = scaleY;
    matrix->m22 = scaleZ;
}

void MathGeom_InitNodeLinks(MathGeomNodeLinks *node)
{
    node->parent = NULL;
    node->firstChild = NULL;
    node->nextSibling = NULL;
    node->flags = NULL;
}

MathGeomNodeLinks *MathGeom_GetRootNode(MathGeomNodeLinks *node)
{
    while (node->parent != NULL) {
        node = node->parent;
    }

    return node;
}

void MathGeom_DetachNode(MathGeomNodeLinks *node)
{
    if (node->parent != NULL) {
        MathGeom_RemoveChildNode(node->parent, node);
    }
}

void MathGeom_AttachChildNode(MathGeomNodeLinks *parentNode, MathGeomNodeLinks *childNode)
{
    if (childNode->parent != NULL) {
        MathGeom_RemoveChildNode(childNode->parent, childNode);
    }
    childNode->parent = parentNode;
    childNode->nextSibling = parentNode->firstChild;
    parentNode->firstChild = childNode;
}

bool8 MathGeom_RemoveChildNode(MathGeomNodeLinks *parentNode, MathGeomNodeLinks *childNode)
{
    MathGeomNodeLinks *curr = parentNode->firstChild;
    MathGeomNodeLinks *prev = NULL;

    while (curr != NULL) {
        if (curr == childNode) {
            if (prev == NULL) {
                parentNode->firstChild = curr->nextSibling;
            } else {
                prev->nextSibling = curr->nextSibling;
            }
            childNode->parent = NULL;
            childNode->nextSibling = NULL;

            return TRUE;
        }
        prev = curr;
        curr = curr->nextSibling;
    }

    return FALSE;
}

u16 MathGeom_CountChildNodes(MathGeomNodeLinks *node)
{
    u16 count = 0;
    node = node->firstChild;
    while (node != NULL) {
        count++;
        node = node->nextSibling;
    }

    return count;
}

MathGeomNodeLinks *MathGeom_GetChildNode(MathGeomNodeLinks *node, u16 childIndex)
{
    node = node->firstChild;
    while (node != NULL && childIndex != 0) {
        childIndex--;
        node = node->nextSibling;
    }

    return node;
}

UNUSED void MathGeom_GetNodeTransform2d(struct MathGeomNode *node, struct MathGeomNode *outXform) { memcpy(outXform, &node->localMatrixMode, 0x10); }

UNUSED void MathGeom_SetNodeTransform2d(struct MathGeomNode *node, struct MathGeomNode *srcXform) { memcpy(&node->localMatrixMode, srcXform, 0x10); }

UNUSED void MathGeom_GetNodeWorldTransform2d(struct MathGeomNode *node, struct MathGeomNode *outXform)
{

    memcpy(outXform, &node->localMatrixMode, 0x10);

    while (node = node->parent, node != NULL) {
        MathGeom_ComposeTransform2dIntoChild((MathGeomTransform2d *)outXform, (MathGeomTransform2d *)&node->localMatrixMode);
    }
}

void MathGeom_SetNodeLocalIdentity(struct MathGeomNode *node)
{
    u8 i;
    struct MathGeomMatrix *curr;
    node->localMatrixMode = 0;

    // memset 0
    curr = &node->localMatrix;
    for (i = 0; i < 0x20; i += 4) {
        u32 *p = (u32 *)curr;
        *p = 0;
        p++;
        curr = (struct MathGeomMatrix *)p;
    }

    curr->qBasis[8] = 0x400;
    curr->qBasis[4] = 0x400;
    curr->qBasis[0] = 0x400;
    node->flags |= 1;
}

void MathGeom_ResetNodeComponents(struct MathGeomNode *node)
{
    node->localMatrixMode = 1;
    node->angleZ = 0;
    node->angleX = 0;
    node->angleY = 0;
    node->posZ = 0;
    node->posY = 0;
    node->posX = 0;
    node->qScaleZ = 0x400;
    node->qScaleY = 0x400;
    node->qScaleX = 0x400;
}

struct MathGeomMatrix *MathGeom_RefreshNodeWorldMatrix(struct MathGeomNode *node)
{
    struct MathGeomMatrix *parentWorld = NULL;

    if (node->parent != NULL) {
        parentWorld = MathGeom_RefreshNodeWorldMatrix(node);
    }

    if ((node->flags & 3) == 3) {
        if (parentWorld == NULL) {
            return NULL;
        }
    } else {
        if (!(node->flags & 1)) {
            MathGeom_UpdateNodeLocalMatrix(node);

            node->flags |= 0x1;
            node->flags &= ~0x2;
        }
    }
    MathGeom_MultiplyMatrices(&node->localMatrix, parentWorld, &node->worldMatrix);
    return &node->worldMatrix;
}

struct MathGeomMatrix *MathGeom_GetNodeWorldMatrix(struct MathGeomNode *node)
{
    struct MathGeomMatrix *parentWorld = NULL;

    if (node->parent != NULL) {
        parentWorld = MathGeom_RefreshNodeWorldMatrix(node);
    }

    if ((node->flags & 3) == 3) {
        if (parentWorld != NULL) {
            MathGeom_MultiplyMatrices(&node->localMatrix, parentWorld, &node->worldMatrix);
        }
    } else {
        if (!(node->flags & 1)) {
            MathGeom_UpdateNodeLocalMatrix(node);

            node->flags |= 0x1;
            node->flags &= ~0x2;
        }

        MathGeom_MultiplyMatrices(&node->localMatrix, parentWorld, &node->worldMatrix);
    }

    return &node->worldMatrix;
}

void MathGeom_DoNothing(void)
{
    // unused
}
