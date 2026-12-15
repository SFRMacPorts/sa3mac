#ifndef GUARD_SOUND_FRAME_H
#define GUARD_SOUND_FRAME_H

#include <stdatomic.h>
#include <stddef.h>
#include <string.h>
#include "global.h"

/*
 * Lock-free SPSC frame-block contract between the game thread (mod_audio.c) and the sound
 * thread (audio_out.c / SDL audio callback). Strictly portable C99 + C11 <stdatomic.h>, with
 * zero OS or SDL headers.
 *
 * Ownership & lifetime rules:
 *  - Game thread allocates and opens ModStreamDecoder (lazy-loading ownedEnc when unloaded,
 *    Sa3Vorbis_Open + decode buffer) when a stream voice starts or switches source.
 *  - While a voice is active, the game thread never reads or writes ModStreamDecoder's mutable
 *    decode state; only ModAudio_RenderBlock (sound thread, or game thread in headless mode)
 *    touches it.
 *  - When a stream voice ends, switches source, or is unregistered, its ModStreamDecoder * is
 *    appended to the next SoundFrameBlock's retired[] list (never freed while the sound thread
 *    may still reference it).
 *  - When the game thread recycles a consumed SoundFrameBlock slot via BeginWrite (or flushes
 *    the queue under Platform_LockAudio() on reset), it reclaims every retired[] decoder on
 *    the game thread (closing Vorbis and freeing ownedEnc).
 *  - ModAudio_RenderBlock mutates blk->cmds[] in-place so the sound thread can call it again
 *    with isRunOn = TRUE on the active (unconsumed) slot if the next game frame arrives late,
 *    continuing voice positions, loops, fades, and streams seamlessly with zero allocations.
 */

#define SOUND_FRAME_SAMPLES 800
#define SOUND_QUEUE_CAP     32u /* power of 2 */
#define SOUND_QUEUE_MASK    (SOUND_QUEUE_CAP - 1u)
#define SOUND_STREAM_SLOTS  2u
#define SOUND_STRETCH_WIN   1536u /* 32 ms at 48 kHz (Hann COLA window) */
#define SOUND_STRETCH_HOP   768u  /* 50% overlap (16 ms at 48 kHz) */

enum {
    SOUND_ENC_NONE = 0,
    SOUND_ENC_WAV  = 1,
    SOUND_ENC_OGG  = 2,
};

typedef struct ModStretchState {
    double posA;        /* current source frame of grain A */
    double posB;        /* current source frame of grain B */
    double expectedPos; /* logical pos at end of previous render call */
    u32 phase;          /* output sample counter within grain [0, SOUND_STRETCH_WIN) */
    bool8 active;       /* TRUE while grain positions are tracking */
    u8 exitLock;        /* 0=normal, 1=exiting (waiting for zero grain), 2=grain A locked to pos, 3=grain B locked to pos */
} ModStretchState;

typedef struct ModStreamDecoder {
    /* Immutable cue stream metadata copied on the game thread at open time (sound thread
     * never touches sCues[]). */
    const u8 *enc;
    u8 *ownedEnc;    /* non-NULL when lazy-loaded on open; freed on game thread in StreamDecoder_Free */
    size_t encSize;
    u8 encKind;      /* SOUND_ENC_* */
    u8 channels;     /* 1 or 2 */
    u8 wavBits;      /* SOUND_ENC_WAV: 8, 16, 24, or 32 */
    bool8 wavFloat;  /* SOUND_ENC_WAV: 32-bit IEEE float */
    bool8 countOpen; /* TRUE when counted in ModAudio_OpenStreamCount() (MOD_AUDIO_KIND_STREAM) */
    u32 wavOffset;   /* SOUND_ENC_WAV: byte offset of first sample in enc */
    u32 frames;      /* total source frames in stream */

    /* Sound-thread mutable decode state (strictly zero heap allocations after open). */
    void *vorbis;    /* SOUND_ENC_OGG: open Sa3Vorbis handle */
    float *buf;      /* MOD_AUDIO_STREAM_BLOCK * 2 interleaved floats (2 LRU slots of 2048 frames each) */
    u32 slotStart[SOUND_STREAM_SLOTS];
    u32 slotCount[SOUND_STREAM_SLOTS];
    u32 slotTick[SOUND_STREAM_SLOTS];
    u32 slotClock;
    u32 cursor;
    float cur[2];
    float nxt[2];
    u32 curIdx;
    u32 nxtIdx;
    bool8 haveCur;
    bool8 haveNxt;

    /* Sound-thread mutable WSOLA pitch-preserving time-stretch state (zero heap allocs). */
    ModStretchState stretch;
} ModStreamDecoder;

typedef struct ModVoiceCmd {
    const float *pcm;          /* float sample PCM (interleaved), or NULL */
    const s16 *pcm16;          /* s16 sample cue PCM (interleaved), or NULL */
    ModStreamDecoder *stream;  /* stream cue decoder (or stretch-state holder for sample cues), or NULL */
    u32 frames;                /* total source frames */
    u32 loopStart;             /* loop start frame */
    u32 loopEnd;               /* loop end frame (exclusive) */
    u8 channels;               /* 1 or 2 */
    bool8 loop;                /* TRUE if looping [loopStart, loopEnd) */
    bool8 endOnZeroFade;       /* TRUE if voice stops contributing when fade <= 0 */
    bool8 ended;               /* sound-thread state: set TRUE once voice finishes during render/run-on */
    bool8 stretch;             /* TRUE when pitch-preserving time-stretch is active for this block */
    double posStart;           /* source frame position at start of block (advanced in-place by render) */
    double step;               /* logical source frames per output sample (includes tempo stretch) */
    double pitchStep;          /* pitch source frames per output sample (excludes tempo stretch) */
    int startSample;           /* output sample offset within block (delay expiry; 0 on run-on) */
    float gL, gR;              /* start L/R gain (updated to target at end of normal block) */
    float stepL, stepR;        /* per-sample L/R gain ramp (zeroed after normal block for run-on) */
    float fadeStart;           /* start fade gain (advanced in-place by render) */
    float fadeStep;            /* per-sample fade ramp */
} ModVoiceCmd;

typedef struct SoundFrameBlock {
    ModVoiceCmd *cmds;
    u32 cmdCount;
    u32 cmdCap;

    ModStreamDecoder **retired;
    u32 retiredCount;
    u32 retiredCap;

    float masterStart;
    float masterEnd;
    float speed;               /* 1.0f normally, SPEEDUP_SCALE (5.0f) during fast-forward */
    u32 frames;                /* output sample frames for this block (normally SOUND_FRAME_SAMPLES) */
    bool8 silent;              /* TRUE when sSoundVSyncOff or no audible voices */
} SoundFrameBlock;

typedef struct SoundFrameQueue {
    SoundFrameBlock slots[SOUND_QUEUE_CAP];
    _Atomic u32 writeIdx;   /* monotonically increasing; producer release-stores, consumer acquire-loads */
    _Atomic u32 readIdx;    /* monotonically increasing; consumer release-stores, producer acquire-loads */
    _Atomic u32 generation; /* incremented on Reset so AudioOut_Pull drops any cached active slot cleanly */
} SoundFrameQueue;

static inline void SoundFrameQueue_Init(SoundFrameQueue *q)
{
    memset(q->slots, 0, sizeof(q->slots));
    atomic_init(&q->writeIdx, 0u);
    atomic_init(&q->readIdx, 0u);
    atomic_init(&q->generation, 0u);
}

/* Generation counter; increments on every Reset. Safe to call from either thread. */
static inline u32 SoundFrameQueue_Generation(const SoundFrameQueue *q)
{
    return atomic_load_explicit(&q->generation, memory_order_acquire);
}

/* Number of blocks currently queued (unconsumed). Safe to call from either thread. */
static inline u32 SoundFrameQueue_PendingCount(const SoundFrameQueue *q)
{
    u32 w = atomic_load_explicit(&q->writeIdx, memory_order_acquire);
    u32 r = atomic_load_explicit(&q->readIdx, memory_order_acquire);
    return (u32)(w - r);
}

/* Game thread: acquire the next writable slot, or NULL if the ring is full. */
static inline SoundFrameBlock *SoundFrameQueue_BeginWrite(SoundFrameQueue *q)
{
    u32 w = atomic_load_explicit(&q->writeIdx, memory_order_relaxed);
    u32 r = atomic_load_explicit(&q->readIdx, memory_order_acquire);
    if ((u32)(w - r) >= SOUND_QUEUE_CAP) {
        return NULL;
    }
    return &q->slots[w & SOUND_QUEUE_MASK];
}

/* Game thread: publish the slot returned by BeginWrite to the sound thread. */
static inline void SoundFrameQueue_CommitWrite(SoundFrameQueue *q)
{
    u32 w = atomic_load_explicit(&q->writeIdx, memory_order_relaxed);
    atomic_store_explicit(&q->writeIdx, w + 1u, memory_order_release);
}

/* Sound thread: inspect the oldest unconsumed slot, or NULL if empty. */
static inline SoundFrameBlock *SoundFrameQueue_PeekRead(SoundFrameQueue *q)
{
    u32 r = atomic_load_explicit(&q->readIdx, memory_order_relaxed);
    u32 w = atomic_load_explicit(&q->writeIdx, memory_order_acquire);
    if (r == w) {
        return NULL;
    }
    return &q->slots[r & SOUND_QUEUE_MASK];
}

/* Sound thread: release the slot returned by PeekRead back to the game thread. */
static inline void SoundFrameQueue_ConsumeRead(SoundFrameQueue *q)
{
    u32 r = atomic_load_explicit(&q->readIdx, memory_order_relaxed);
    atomic_store_explicit(&q->readIdx, r + 1u, memory_order_release);
}

/* Reset queue indices and reclaim any retired decoders across all slots.
 * Caller MUST hold Platform_LockAudio() (or audio thread must be inactive). */
static inline void SoundFrameQueue_Reset(SoundFrameQueue *q, void (*freeDecoder)(ModStreamDecoder *))
{
    for (u32 i = 0; i < SOUND_QUEUE_CAP; i++) {
        SoundFrameBlock *blk = &q->slots[i];
        if (freeDecoder != NULL) {
            for (u32 j = 0; j < blk->retiredCount; j++) {
                freeDecoder(blk->retired[j]);
            }
        }
        blk->retiredCount = 0;
        blk->cmdCount = 0;
        blk->silent = TRUE;
    }
    atomic_store_explicit(&q->writeIdx, 0u, memory_order_relaxed);
    atomic_store_explicit(&q->readIdx, 0u, memory_order_relaxed);
    atomic_fetch_add_explicit(&q->generation, 1u, memory_order_release);
}

/*
 * Sound-thread (and headless synchronous) block renderer.
 * Zero heap allocations, frees, mutex locks, logs, file I/O, OS calls, or Lua calls.
 *
 * Writes `outFrames` interleaved stereo float frames (`outFrames * 2` floats) into `outLR`,
 * zeroing `outLR` first. Updates `blk->cmds[]` in-place so subsequent calls with `isRunOn = TRUE`
 * continue active voices smoothly from the end of the previous render without clicks.
 */
void ModAudio_RenderBlock(SoundFrameBlock *blk, float *outLR, u32 outFrames, bool8 isRunOn);

/* Global SPSC frame queue produced by mod_audio.c / m4a_wrapper.c and consumed by AudioOut_Pull. */
SoundFrameQueue *ModAudio_GetFrameQueue(void);

/* Game thread: set playback speed factor (1.0f normal, SPEEDUP_SCALE during fast-forward)
 * stamped into subsequent SoundFrameBlocks. */
void ModAudio_SetPlaybackSpeed(float speed);

/* Game thread (caller MUST hold Platform_LockAudio() or audio thread inactive): flush all
 * pending blocks in the global SoundFrameQueue and reclaim all retired stream decoders. */
void ModAudio_FlushQueueLocked(void);

#endif /* GUARD_SOUND_FRAME_H */
