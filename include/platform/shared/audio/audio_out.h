#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include "global.h"

// Output stage: sits between the mixer (one block of sound per game frame) and the sound device's
// queue. It replaces "skip silent frames, pause the device, clear the queue when it gets long":
//  - every frame goes through, so the stream is unbroken;
//  - the queue is kept near a target length by playing very slightly faster or slower (at most
//    1 %) when it drifts; inside the tolerance the samples pass through untouched;
//  - after the queue has run dry (start, a stall) a short run of silence rebuilds the target, so
//    sound does not stutter while the queue refills;
//  - fast-forward plays the sound at the game's speed instead of muting it;
//  - a silent block is left out when the queue is above its target (brings it back without a sound);
//  - if the queue is far too long the frame is left out (bounded), the queue is never thrown away.
// No SDL in here: the caller says how much the device still holds and queues what comes back,
// which is what lets the AUDIOOUT check run it against a simulated device.

#define AUDIO_OUT_MAX_BLOCK 2048 // most sample frames one call may be given
#define AUDIO_OUT_MAX_OUT   8192 // sample frames of room the caller must provide

struct AudioOutStats {
    u64 framesIn; // sample frames received
    u64 framesOut; // sample frames handed to the device, padding included
    u64 framesPadded; // silence added after the queue ran dry
    u64 framesTrimmed; // silent blocks left out while the queue was above its target
    u32 underruns; // times the queue was found empty
    u32 blocksLeftOut; // blocks left out because the queue was over its bound
    u32 blocksAdjusted; // blocks played slightly faster or slower
};

void AudioOut_Init(u32 sampleRate, u32 framesPerGameFrame);
// in: stereo float, `frames` sample frames. speed: 1 normally, the fast-forward factor otherwise.
// queuedFrames: sample frames the device has not played yet. Returns the sample frames written to out.
u32 AudioOut_Process(const float *in, u32 frames, float speed, u32 queuedFrames, float *out);
const struct AudioOutStats *AudioOut_GetStats(void);

#endif
