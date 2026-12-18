
typedef struct RingBurstParticle {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 qVelX;
    /* 0x0A */ s16 qVelY;
    /* 0x0C */ u16 framesLeft;
    /* 0x0E */ u16 layer;
    /* 0x10 */ u16 phaseFlags;
} RingBurstParticle; /* 0x14 */

typedef struct RingBurstContext {
    /* 0x000 */ SpriteInstance s;
    /* 0x028 */ RingBurstParticle particles[32];
    /* 0x2A8 */ s32 qGravity;
    /* 0x2AC */ s16 pickupMaxFramesLeft;
    /* 0x2AE */ s16 checkCeiling;
    /* 0x2B0 */ u8 gravityFlipped;
} RingBurstContext; /* 0x2B4 */
extern struct TaskNode *gRingBurstTask; // -> RingBurstContext

#define RING_BURST_MAX_PARTICLES   32
#define RING_BURST_LIFETIME_FRAMES 0xB4
