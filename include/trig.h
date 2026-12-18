#ifndef INC_TRIG_H
#define INC_TRIG_H

#include "global.h"

extern const s16 kTrigSineSamples[1280];

#define HEADING_UNIT_0_DEG_X   +1.0 // = cos(0°)
#define HEADING_UNIT_0_DEG_Y   +0.0 // = sin(0°)
#define HEADING_UNIT_45_DEG_X  +0.70710678118654752440084436210485 // = cos(45°)
#define HEADING_UNIT_45_DEG_Y  +0.70710678118654752440084436210485 // = sin(45°)
#define HEADING_UNIT_90_DEG_X  +0.0 // = cos(90°)
#define HEADING_UNIT_90_DEG_Y  +1.0 // = sin(90°)
#define HEADING_UNIT_135_DEG_X -0.70710678118654752440084436210485 // = cos(135°)
#define HEADING_UNIT_135_DEG_Y +0.70710678118654752440084436210485 // = sin(135°)
#define HEADING_UNIT_180_DEG_X -1.0 // = cos(180°)
#define HEADING_UNIT_180_DEG_Y -0.0 // = sin(180°)
#define HEADING_UNIT_225_DEG_X -0.70710678118654752440084436210485 // = cos(225°)
#define HEADING_UNIT_225_DEG_Y -0.70710678118654752440084436210485 // = sin(225°)
#define HEADING_UNIT_270_DEG_X +0.0 // = cos(270°)
#define HEADING_UNIT_270_DEG_Y -1.0 // = sin(270°)
#define HEADING_UNIT_315_DEG_X +0.70710678118654752440084436210485 // = cos(315°)
#define HEADING_UNIT_315_DEG_Y -0.70710678118654752440084436210485 // = sin(315°)

#define HEADING_UNIT_X(angle) HEADING_UNIT_##angle##_DEG_X // Counter-clockwise
#define HEADING_UNIT_Y(angle) HEADING_UNIT_##angle##_DEG_Y // Counter-clockwise

#define TRIG_STEPS_PER_TURN 1024u

#define TRIG_WRAP_ANGLE(val)                                                                                                              \
    ({                                                                                                                                     \
        s16 clamped = (val) & (TRIG_STEPS_PER_TURN - 1);                                                                                            \
        clamped;                                                                                                                           \
    })

#define TRIG_INDEX_MASK (TRIG_STEPS_PER_TURN - 1)

#define SIN(radAngle) (kTrigSineSamples[(radAngle)])
#define COS(radAngle) (kTrigSineSamples[(radAngle) + 256])

#define SIN_WHOLE(radAngle) (FIXED_2_14_TRUNC(SIN(radAngle)))
#define COS_WHOLE(radAngle) (FIXED_2_14_TRUNC(COS(radAngle)))

#define SIN_AS_Q8(radAngle) FIXED_2_14_RESCALE_24_8(SIN(radAngle))
#define COS_AS_Q8(radAngle) FIXED_2_14_RESCALE_24_8(COS(radAngle))

#define DEGREES_TO_TRIG_IDX(deg) ((int)((((double)(deg)) / 360.0) * TRIG_STEPS_PER_TURN))

// NOTE: Returns a Q_24_8!
#define SIN_OF_DEGREES(degrees) FIXED_2_14_RESCALE_24_8(kTrigSineSamples[DEGREES_TO_TRIG_IDX(degrees)])
#define COS_OF_DEGREES(degrees) FIXED_2_14_RESCALE_24_8(kTrigSineSamples[DEGREES_TO_TRIG_IDX(degrees) + 256])

#define SQUARED(v) ((v) * (v))
#define CUBED(v)   ((v) * (v) * (v))

#endif // INC_TRIG_H
