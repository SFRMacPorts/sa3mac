#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include <stdatomic.h>
#include "global.h"
#include "platform/shared/audio/sound_frame.h"

/*
 * Pull-based audio output stage: sits between the lock-free SPSC SoundFrameQueue (produced on
 * the game thread) and the audio callback (sound thread) or unit-test harness.
 *
 * Strictly portable C99 + C11 <stdatomic.h>, with zero OS or SDL headers and zero heap
 * allocations, frees, mutex locks, logs, file I/O, OS calls, or Lua calls inside AudioOut_Pull.
 *
 * Behaviour:
 *  - Starts playback immediately as soon as the first frame block arrives (zero multi-frame
 *    priming delay).
 *  - Targets a 15 ms total processing buffer window (AUDIO_OUT_BUFFER_MS = 15, 720 samples at
 *    48 kHz — NOT extra delay added on top of a game frame) so normal jitter and +/-0.4% drift
 *    are absorbed smoothly.
 *  - Compensates steady clock drift smoothly with Catmull-Rom resampling up to +/-0.5%
 *    (AUDIO_OUT_ADJUST_MAX = 0.005f, under a tenth of a semitone), settling back to exact
 *    passthrough when on target.
 *  - Plays fast-forward (e.g. 5x) with a centered box-averaging filter and transitions smoothly
 *    back to 1x.
 *  - When game frames arrive late, continues rendering running sound via ModAudio_RenderBlock(...,
 *    isRunOn = TRUE) for up to AUDIO_OUT_RUNON_LIMIT_MS (50 ms), then fades out linearly over
 *    AUDIO_OUT_FADE_MS (5 ms) to silence, and fades back in linearly over 5 ms on recovery.
 *    If a new frame arrives before fade-out completes, crossfades smoothly over 5 ms to avoid
 *    any phase jump.
 *  - Drops excess blocks only beyond a bounded ceiling so the SPSC queue never overflows.
 */

/* Owner decision (W8): 15 ms flat CPU processing buffer window — three of the Switch's 5 ms audio
 * steps (for future-proofing for porting). This is the total buffer target, NOT extra software
 * delay baked on top of the game frame. */
#define AUDIO_OUT_BUFFER_MS       15u
#define AUDIO_OUT_RUNON_LIMIT_MS  50u
#define AUDIO_OUT_FADE_MS         5u
#define AUDIO_OUT_ADJUST_MAX      0.005f /* at most 0.5% (under a tenth of a semitone) */
#define AUDIO_OUT_MAX_BLOCK       2048u  /* max input sample frames per SoundFrameBlock */
#define AUDIO_OUT_HISTORY         8      /* input samples kept from previous block for interpolation & 5x filter */
#define AUDIO_OUT_MAX_FADE_FRAMES 512u   /* stack cap for 5 ms crossfade tail (240 at 48 kHz) */

typedef struct AudioOutStats {
    u64 framesIn;       /* input sample frames rendered from queued blocks */
    u64 framesOut;      /* output sample frames written to caller */
    u64 framesRunOn;    /* run-on sample frames rendered during late frames */
    u64 framesFadedOut; /* silent sample frames emitted after run-on limit expired */
    u32 runOns;         /* times the queue ran dry and entered late-frame run-on */
    u32 underruns;      /* times run-on hit the 50 ms limit and faded out (ran_dry) */
    u32 blocksDropped;  /* excess blocks dropped when queue exceeded its bound */
    u32 blocksAdjusted; /* pulls where drift compensation or fast-forward resampled */
    u32 queuedFrames;   /* most recent measured backlog in sample frames */
} AudioOutStats;

typedef struct AudioOut {
    u32 sampleRate;
    u32 blockFrames;       /* nominal sample frames per game frame (800 at 48 kHz / 60 Hz) */
    u32 bufferSamples;     /* (sampleRate * AUDIO_OUT_BUFFER_MS) / 1000 = 720 at 48 kHz */
    u32 runOnLimitSamples; /* (sampleRate * AUDIO_OUT_RUNON_LIMIT_MS) / 1000 */
    u32 fadeSamples;       /* (sampleRate * AUDIO_OUT_FADE_MS) / 1000 */

    /* Active rendered input buffer (interleaved stereo float). */
    float inBuf[AUDIO_OUT_MAX_BLOCK * 2];
    u32 inFrames;
    double pos;
    float curSpeed;
    bool8 hasActiveSlot;
    bool8 hasGeneration;
    u32 lastGeneration;

    /* Late-frame run-on and 5 ms linear fade state. */
    bool8 inRunOn;
    u32 runOnSamples;
    bool8 fadedOut;
    float fadeGain;
    float fadeStep;

    /* Drift compensation & resampler state. */
    float avgQueue;
    s8 correcting;    /* +1 faster, -1 slower, 0 passthrough */
    bool8 resampling; /* FALSE: exact passthrough */
    float history[AUDIO_OUT_HISTORY][2];

    /* Atomic telemetry updated by sound thread, safe to read from game thread. */
    _Atomic u64 framesIn;
    _Atomic u64 framesOut;
    _Atomic u64 framesRunOn;
    _Atomic u64 framesFadedOut;
    _Atomic u32 runOns;
    _Atomic u32 underruns;
    _Atomic u32 blocksDropped;
    _Atomic u32 blocksAdjusted;
    _Atomic u32 queuedFrames;
} AudioOut;

/* Global instance used by the platform audio callback (sdl2.c). */
AudioOut *AudioOut_GetGlobal(void);

/* Initialize an AudioOut instance. Must be called before the audio thread starts or under Platform_LockAudio(). */
void AudioOut_Init(AudioOut *ao, u32 sampleRate, u32 framesPerGameFrame);

/* Reset playback/resampler state and stats (e.g. on soft-reset or mod reload).
 * Caller MUST hold Platform_LockAudio() (or audio thread must be inactive). */
void AudioOut_Reset(AudioOut *ao);

/* Pull `outFrames` interleaved stereo s16 frames (outFrames * 2 s16s) from `q` into `outInterleaved`.
 * Applies soft limiting and float-to-s16 conversion. Real-time safe (zero allocs/locks/logs/OS calls). */
void AudioOut_Pull(AudioOut *ao, SoundFrameQueue *q, s16 *outInterleaved, u32 outFrames);

/* Pull `outFrames` interleaved stereo float frames (outFrames * 2 floats) from `q` into `outInterleaved`.
 * Applies soft limiting. Real-time safe (zero allocs/locks/logs/OS calls). */
void AudioOut_PullFloat(AudioOut *ao, SoundFrameQueue *q, float *outInterleaved, u32 outFrames);

/* Thread-safe snapshot of atomic telemetry counters. Safe to call from the game thread. */
void AudioOut_GetStats(const AudioOut *ao, AudioOutStats *out);

#endif /* AUDIO_OUT_H */
