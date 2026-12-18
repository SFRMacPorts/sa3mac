#include <math.h>
#include <string.h>
#include "global.h"
#include "platform/shared/audio/audio_out.h"

/* Drift compensation & queue bounds (in game-frame units).
 * Positive tolerance (+0.55 frames) absorbs VSync/CoreAudio jitter without Catmull-Rom cubic
 * filtering during steady 1.0x gameplay; negative tolerance (-0.18 frames) engages before the
 * 800-sample sawtooth trough hits zero (320 samples headroom at 720 target) so -0.4% drift
 * recovers with zero run-ons. */
#define TOLERANCE_POS    0.55f  /* +0.55 game frames (+440 samples above 720 target) */
#define TOLERANCE_NEG    0.18f  /* -0.18 game frames (-144 samples below 720 target) */
#define ADJUST_PER_BLOCK 0.020f /* reaches +/-0.4% at +/-0.20 frames */
#define ADJUST_MIN       0.0005f
#define AVERAGE_STEP     0.05f  /* EMA step per nominal game frame (800 samples) */
#define SETTLE_RATE      1.002f /* gentle rate to snap back onto whole samples before passthrough */
#define BOUND_BLOCKS_1X  10u    /* drop excess blocks beyond 10 frames (~167 ms) at 1x speed */
#define LIMITER_KNEE     0.95f  /* protect against Catmull-Rom overshoot without double-compressing mix */

static AudioOut sGlobalAudioOut;

AudioOut *AudioOut_GetGlobal(void) { return &sGlobalAudioOut; }

static inline float TargetAverage(const AudioOut *ao)
{
    /* AUDIO_OUT_BUFFER_MS (15 ms = 720 samples at 48 kHz) is the total buffer target, NOT extra
     * delay added on top of a game frame. At 800-sample frames, the sawtooth trough sits around
     * 320 samples (6.7 ms) — enough to absorb +/-0.4% drift without underruns. */
    return (float)ao->bufferSamples;
}

static inline float SoftLimit(float x)
{
    float a = fabsf(x);
    if (a <= LIMITER_KNEE) {
        return x;
    }
    a = LIMITER_KNEE + (1.0f - LIMITER_KNEE) * tanhf((a - LIMITER_KNEE) / (1.0f - LIMITER_KNEE));
    return (x < 0.0f) ? -a : a;
}

static inline s16 FloatToS16(float x)
{
    float s = SoftLimit(x);
    if (s > 1.0f) {
        s = 1.0f;
    } else if (s < -1.0f) {
        s = -1.0f;
    }
    float scaled = s * 32767.0f;
    return (s16)(scaled >= 0.0f ? (scaled + 0.5f) : (scaled - 0.5f));
}

void AudioOut_Init(AudioOut *ao, u32 sampleRate, u32 framesPerGameFrame)
{
    if (ao == NULL) {
        return;
    }
    memset(ao, 0, sizeof(*ao));
    ao->sampleRate = (sampleRate > 0u) ? sampleRate : 48000u;
    ao->blockFrames = (framesPerGameFrame > 0u && framesPerGameFrame <= AUDIO_OUT_MAX_BLOCK) ? framesPerGameFrame : SOUND_FRAME_SAMPLES;
    ao->bufferSamples = (ao->sampleRate * AUDIO_OUT_BUFFER_MS) / 1000u;
    ao->runOnLimitSamples = (ao->sampleRate * AUDIO_OUT_RUNON_LIMIT_MS) / 1000u;
    ao->fadeSamples = (ao->sampleRate * AUDIO_OUT_FADE_MS) / 1000u;
    if (ao->fadeSamples == 0u) {
        ao->fadeSamples = 1u;
    }
    ao->curSpeed = 1.0f;
    ao->fadeGain = 1.0f;
    ao->avgQueue = 0.5f * (float)ao->blockFrames;

    atomic_init(&ao->framesIn, 0u);
    atomic_init(&ao->framesOut, 0u);
    atomic_init(&ao->framesRunOn, 0u);
    atomic_init(&ao->framesFadedOut, 0u);
    atomic_init(&ao->runOns, 0u);
    atomic_init(&ao->underruns, 0u);
    atomic_init(&ao->blocksDropped, 0u);
    atomic_init(&ao->blocksAdjusted, 0u);
    atomic_init(&ao->queuedFrames, 0u);
}

void AudioOut_Reset(AudioOut *ao)
{
    if (ao == NULL) {
        return;
    }
    AudioOut_Init(ao, ao->sampleRate, ao->blockFrames);
}

void AudioOut_GetStats(const AudioOut *ao, AudioOutStats *out)
{
    if (ao == NULL || out == NULL) {
        return;
    }
    out->framesIn = atomic_load_explicit(&ao->framesIn, memory_order_relaxed);
    out->framesOut = atomic_load_explicit(&ao->framesOut, memory_order_relaxed);
    out->framesRunOn = atomic_load_explicit(&ao->framesRunOn, memory_order_relaxed);
    out->framesFadedOut = atomic_load_explicit(&ao->framesFadedOut, memory_order_relaxed);
    out->runOns = atomic_load_explicit(&ao->runOns, memory_order_relaxed);
    out->underruns = atomic_load_explicit(&ao->underruns, memory_order_relaxed);
    out->blocksDropped = atomic_load_explicit(&ao->blocksDropped, memory_order_relaxed);
    out->blocksAdjusted = atomic_load_explicit(&ao->blocksAdjusted, memory_order_relaxed);
    out->queuedFrames = atomic_load_explicit(&ao->queuedFrames, memory_order_relaxed);
}

/* Sample k of the stream seen from the current inBuf: -AUDIO_OUT_HISTORY .. inFrames-1. */
static inline const float *At(const AudioOut *ao, s32 k)
{
    if (k < 0) {
        s32 idx = AUDIO_OUT_HISTORY + k;
        if (idx < 0) {
            idx = 0;
        }
        return ao->history[idx];
    }
    return &ao->inBuf[(u32)k * 2u];
}

/* Save the last AUDIO_OUT_HISTORY samples of the finished inBuf into history[] and wrap pos. */
static void ShiftHistory(AudioOut *ao)
{
    if (ao->inFrames == 0u) {
        ao->pos = 0.0;
        return;
    }
    float keep[AUDIO_OUT_HISTORY][2];
    for (s32 h = 0; h < AUDIO_OUT_HISTORY; h++) {
        const float *s = At(ao, (s32)ao->inFrames - AUDIO_OUT_HISTORY + h);
        keep[h][0] = s[0];
        keep[h][1] = s[1];
    }
    memcpy(ao->history, keep, sizeof(ao->history));
    ao->pos -= (double)ao->inFrames;
    if (ao->pos < 0.0) {
        ao->pos = 0.0;
    }
    ao->inFrames = 0u;
}

/* Refill ao->inBuf from either a newly arrived SoundFrameBlock or a run-on render of the held slot.
 * Returns TRUE if ao->inBuf now holds playable samples, FALSE if silent (faded out or no slot). */
static bool8 RefillBuffer(AudioOut *ao, SoundFrameQueue *q, u32 outRem, double rate)
{
    u32 pending = SoundFrameQueue_PendingCount(q);
    bool8 freshAvailable = ao->hasActiveSlot ? (pending >= 2u) : (pending >= 1u);

    if (freshAvailable) {
        float crossBuf[AUDIO_OUT_MAX_FADE_FRAMES * 2];
        u32 crossLen = 0u;
        bool8 doCrossfade = FALSE;
        bool8 wasFadedOut = ao->fadedOut;

        /* Enforce bounded queue ceiling so the SPSC ring never overflows under >0.5% positive drift. */
        u32 boundBlocks = (ao->curSpeed > 1.5f) ? (SOUND_QUEUE_CAP - 4u) : BOUND_BLOCKS_1X;
        u32 maxAllowed = boundBlocks + (ao->hasActiveSlot ? 1u : 0u);
        if (pending > maxAllowed) {
            u32 toDrop = pending - maxAllowed;
            if (ao->hasActiveSlot) {
                SoundFrameQueue_ConsumeRead(q);
                ao->hasActiveSlot = FALSE;
                toDrop--;
                /* Note: releasing the already-played active slot is not a dropped block; only
                 * unplayed blocks skipped below count as blocksDropped. */
            }
            for (u32 d = 0u; d < toDrop; d++) {
                SoundFrameQueue_ConsumeRead(q);
            }
            if (toDrop > 0u) {
                atomic_fetch_add_explicit(&ao->blocksDropped, toDrop, memory_order_relaxed);
            }
        }

        /* Release the previous active slot; if recovering from live run-on, capture a 5 ms
         * crossfade tail from the old slot BEFORE consuming it (and before rendering the new
         * slot, so shared ModStreamDecoder pointers stay strictly sequential). */
        if (ao->hasActiveSlot) {
            if (ao->inRunOn && !wasFadedOut && ao->fadeGain > 0.0f) {
                SoundFrameBlock *oldBlk = SoundFrameQueue_PeekRead(q);
                if (oldBlk != NULL) {
                    crossLen = ao->fadeSamples;
                    if (crossLen > AUDIO_OUT_MAX_FADE_FRAMES) {
                        crossLen = AUDIO_OUT_MAX_FADE_FRAMES;
                    }
                    ModAudio_RenderBlock(oldBlk, crossBuf, crossLen, TRUE);
                    doCrossfade = TRUE;
                }
            }
            SoundFrameQueue_ConsumeRead(q);
            ao->hasActiveSlot = FALSE;
        }

        SoundFrameBlock *blk = SoundFrameQueue_PeekRead(q);
        if (blk == NULL) {
            return FALSE;
        }
        ao->hasActiveSlot = TRUE;

        if (wasFadedOut) {
            memset(ao->history, 0, sizeof(ao->history));
            ao->pos = 0.0;
            ao->inFrames = 0u;
        } else {
            ShiftHistory(ao);
        }

        u32 n = blk->frames;
        if (n == 0u) {
            n = ao->blockFrames;
        }
        if (n > AUDIO_OUT_MAX_BLOCK) {
            n = AUDIO_OUT_MAX_BLOCK;
        }
        ModAudio_RenderBlock(blk, ao->inBuf, n, FALSE);

        if (doCrossfade && crossLen > 0u) {
            u32 blendLen = (crossLen < n) ? crossLen : n;
            float inv = 1.0f / (float)(blendLen + 1u);
            for (u32 i = 0u; i < blendLen; i++) {
                float w = (float)(i + 1u) * inv;
                float omw = 1.0f - w;
                ao->inBuf[i * 2u] = crossBuf[i * 2u] * omw + ao->inBuf[i * 2u] * w;
                ao->inBuf[i * 2u + 1u] = crossBuf[i * 2u + 1u] * omw + ao->inBuf[i * 2u + 1u] * w;
            }
        }

        ao->inFrames = n;
        ao->curSpeed = (blk->speed > 0.0f) ? blk->speed : 1.0f;
        atomic_fetch_add_explicit(&ao->framesIn, (u64)n, memory_order_relaxed);

        if (ao->inRunOn || wasFadedOut || ao->fadeGain < 1.0f) {
            ao->inRunOn = FALSE;
            ao->runOnSamples = 0u;
            ao->fadedOut = FALSE;
            if (ao->fadeGain < 1.0f) {
                ao->fadeStep = 1.0f / (float)ao->fadeSamples;
            } else {
                ao->fadeStep = 0.0f;
            }
            if (wasFadedOut) {
                ao->avgQueue = TargetAverage(ao);
                ao->correcting = 0;
            }
        }
        return TRUE;
    }

    /* No fresh block available: run on from the held active slot up to AUDIO_OUT_RUNON_LIMIT_MS,
     * then linearly fade out over AUDIO_OUT_FADE_MS to silence. */
    if (!ao->hasActiveSlot || ao->fadedOut) {
        return FALSE;
    }

    SoundFrameBlock *held = SoundFrameQueue_PeekRead(q);
    if (held == NULL) {
        ao->hasActiveSlot = FALSE;
        return FALSE;
    }

    if (!ao->inRunOn) {
        ao->inRunOn = TRUE;
        ao->runOnSamples = 0u;
        atomic_fetch_add_explicit(&ao->runOns, 1u, memory_order_relaxed);
    }

    ShiftHistory(ao);

    /* Render just enough run-on samples for the remainder of this pull (with small lookahead
     * margin for resampling) so a newly arriving block is picked up promptly on the next pull. */
    u32 chunk = (u32)((double)outRem * rate) + 8u;
    if (chunk < 16u) {
        chunk = 16u;
    }
    if (chunk > 256u) {
        chunk = 256u;
    }
    ModAudio_RenderBlock(held, ao->inBuf, chunk, TRUE);
    ao->inFrames = chunk;
    atomic_fetch_add_explicit(&ao->framesRunOn, (u64)chunk, memory_order_relaxed);
    return TRUE;
}

void AudioOut_PullFloat(AudioOut *ao, SoundFrameQueue *q, float *outInterleaved, u32 outFrames)
{
    if (outInterleaved == NULL || outFrames == 0u) {
        return;
    }
    if (ao == NULL || q == NULL) {
        memset(outInterleaved, 0, sizeof(float) * 2u * (size_t)outFrames);
        return;
    }

    /* 0. Detect SoundFrameQueue_Reset() (e.g. ModAudio_Reset / ModLoader_Reload) and drop any
     * cached active slot / run-on state cleanly without losing cumulative stats. */
    {
        u32 gen = SoundFrameQueue_Generation(q);
        if (!ao->hasGeneration) {
            ao->lastGeneration = gen;
            ao->hasGeneration = TRUE;
        } else if (gen != ao->lastGeneration) {
            ao->lastGeneration = gen;
            ao->inFrames = 0u;
            ao->pos = 0.0;
            ao->curSpeed = 1.0f;
            ao->hasActiveSlot = FALSE;
            ao->inRunOn = FALSE;
            ao->runOnSamples = 0u;
            ao->fadedOut = FALSE;
            ao->fadeGain = 1.0f;
            ao->fadeStep = 0.0f;
            ao->avgQueue = 0.5f * (float)ao->blockFrames;
            ao->correcting = 0;
            ao->resampling = FALSE;
            memset(ao->history, 0, sizeof(ao->history));
        }
    }

    /* 1. Start playing immediately as soon as the first block arrives (zero priming delay). */
    if (!ao->hasActiveSlot && SoundFrameQueue_PendingCount(q) == 0u) {
        memset(outInterleaved, 0, sizeof(float) * 2u * (size_t)outFrames);
        atomic_store_explicit(&ao->queuedFrames, 0u, memory_order_relaxed);
        atomic_fetch_add_explicit(&ao->framesOut, (u64)outFrames, memory_order_relaxed);
        return;
    }

    /* 2. Measure backlog (in device-time samples) and update drift compensation controller. */
    {
        u32 pending = SoundFrameQueue_PendingCount(q);
        u32 unrendered = (ao->hasActiveSlot && pending > 0u) ? (pending - 1u) : pending;
        double remInBuf = (ao->inFrames > 0u && ao->pos < (double)ao->inFrames) ? ((double)ao->inFrames - ao->pos) : 0.0;
        double backlogInput = ao->inRunOn ? 0.0 : (remInBuf + (double)unrendered * (double)ao->blockFrames);
        float speedForBacklog = (ao->curSpeed > 0.0f) ? ao->curSpeed : 1.0f;
        float backlogDevice = (float)(backlogInput / (double)speedForBacklog);

        atomic_store_explicit(&ao->queuedFrames, (u32)(backlogInput + 0.5), memory_order_relaxed);

        if (!ao->fadedOut) {
            float alpha = AVERAGE_STEP * ((float)outFrames / (float)ao->blockFrames);
            if (alpha > 0.5f) {
                alpha = 0.5f;
            }
            ao->avgQueue += (backlogDevice - ao->avgQueue) * alpha;
        }
    }

    float targetAvg = TargetAverage(ao);
    float drift = (ao->avgQueue - targetAvg) / (float)ao->blockFrames;
    float adjust = 0.0f;

    if (ao->correcting == 0 && (drift > TOLERANCE_POS || drift < -TOLERANCE_NEG)) {
        ao->correcting = (drift > 0.0f) ? 1 : -1;
    } else if ((ao->correcting > 0 && drift <= 0.0f) || (ao->correcting < 0 && drift >= 0.0f)) {
        ao->correcting = 0;
    }

    if (ao->correcting != 0) {
        adjust = drift * ADJUST_PER_BLOCK;
        float least = (float)ao->correcting * ADJUST_MIN;
        if ((ao->correcting > 0 && adjust < least) || (ao->correcting < 0 && adjust > least)) {
            adjust = least;
        }
        if (adjust > AUDIO_OUT_ADJUST_MAX) {
            adjust = AUDIO_OUT_ADJUST_MAX;
        } else if (adjust < -AUDIO_OUT_ADJUST_MAX) {
            adjust = -AUDIO_OUT_ADJUST_MAX;
        }
    }

    bool8 plain = (ao->curSpeed == 1.0f && adjust == 0.0f);
    double rate = (double)ao->curSpeed * (1.0 + (double)adjust);
    if (plain && ao->resampling) {
        rate = SETTLE_RATE;
    }
    if (!plain) {
        ao->resampling = TRUE;
        atomic_fetch_add_explicit(&ao->blocksAdjusted, 1u, memory_order_relaxed);
    }

    /* 3. Produce outFrames stereo samples. */
    u32 produced = 0u;
    while (produced < outFrames) {
        if (ao->fadedOut) {
            u32 pending = SoundFrameQueue_PendingCount(q);
            bool8 fresh = ao->hasActiveSlot ? (pending >= 2u) : (pending >= 1u);
            if (!fresh) {
                u32 rem = outFrames - produced;
                memset(&outInterleaved[produced * 2u], 0, sizeof(float) * 2u * (size_t)rem);
                atomic_fetch_add_explicit(&ao->framesFadedOut, (u64)rem, memory_order_relaxed);
                produced = outFrames;
                break;
            }
            /* Fresh block arrived after fade-out: refill and start 5 ms linear fade-in. */
            if (!RefillBuffer(ao, q, outFrames - produced, rate)) {
                u32 rem = outFrames - produced;
                memset(&outInterleaved[produced * 2u], 0, sizeof(float) * 2u * (size_t)rem);
                atomic_fetch_add_explicit(&ao->framesFadedOut, (u64)rem, memory_order_relaxed);
                produced = outFrames;
                break;
            }
            /* Recompute rate if speed changed on the newly arrived block. */
            plain = (ao->curSpeed == 1.0f && adjust == 0.0f);
            rate = (double)ao->curSpeed * (1.0 + (double)adjust);
            if (plain && ao->resampling) {
                rate = SETTLE_RATE;
            }
            if (!plain) {
                ao->resampling = TRUE;
            }
        }

        if (ao->inFrames == 0u || ao->pos >= (double)ao->inFrames) {
            if (!RefillBuffer(ao, q, outFrames - produced, rate)) {
                u32 rem = outFrames - produced;
                memset(&outInterleaved[produced * 2u], 0, sizeof(float) * 2u * (size_t)rem);
                atomic_fetch_add_explicit(&ao->framesFadedOut, (u64)rem, memory_order_relaxed);
                produced = outFrames;
                break;
            }
            /* Recompute rate in case curSpeed changed (e.g. entering/leaving 5x fast-forward). */
            plain = (ao->curSpeed == 1.0f && adjust == 0.0f);
            rate = (double)ao->curSpeed * (1.0 + (double)adjust);
            if (plain && ao->resampling) {
                rate = SETTLE_RATE;
            }
            if (!plain) {
                ao->resampling = TRUE;
            }
        }

        /* Stream is read two samples late throughout (Catmull-Rom needs two lookahead samples),
         * so switching between passthrough, drift resampling, and 5x box-filter never jumps. */
        while (produced < outFrames && ao->pos < (double)ao->inFrames && !ao->fadedOut) {
            s32 whole = (s32)ao->pos;
            double frac = ao->pos - (double)whole;
            float l, r;

            if (plain && ao->resampling && frac < 0.004) {
                ao->resampling = FALSE;
                ao->pos = (double)whole;
                frac = 0.0;
            }

            if (!ao->resampling) {
                const float *s = At(ao, whole - 2);
                l = s[0];
                r = s[1];
                ao->pos += 1.0;
            } else if (rate > 1.5) {
                /* Fast-forward: centered box-averaging filter over `count` input samples. */
                s32 count = (s32)(rate + 0.5);
                if (count > 2 * (AUDIO_OUT_HISTORY - 2)) {
                    count = 2 * (AUDIO_OUT_HISTORY - 2);
                }
                s32 start = (s32)floor(ao->pos - 2.0 - (double)(count - 1) * 0.5 + 0.5);
                if (start + count - 1 > whole) {
                    start = whole - count + 1;
                }
                l = 0.0f;
                r = 0.0f;
                for (s32 k = start; k < start + count; k++) {
                    const float *s = At(ao, k);
                    l += s[0];
                    r += s[1];
                }
                l /= (float)count;
                r /= (float)count;
                ao->pos += rate;
            } else {
                /* 4-point Catmull-Rom interpolation between samples whole-2 and whole-1. */
                const float *a = At(ao, whole - 3);
                const float *b = At(ao, whole - 2);
                const float *c = At(ao, whole - 1);
                const float *d = At(ao, whole);
                float t = (float)frac;
                float chOut[2];
                for (int ch = 0; ch < 2; ch++) {
                    float c0 = b[ch];
                    float c1 = 0.5f * (c[ch] - a[ch]);
                    float c2 = a[ch] - 2.5f * b[ch] + 2.0f * c[ch] - 0.5f * d[ch];
                    float c3 = 0.5f * (d[ch] - a[ch]) + 1.5f * (b[ch] - c[ch]);
                    chOut[ch] = ((c3 * t + c2) * t + c1) * t + c0;
                }
                l = chOut[0];
                r = chOut[1];
                ao->pos += rate;
            }

            /* Track run-on duration; once AUDIO_OUT_RUNON_LIMIT_MS (50 ms) is reached, trigger
             * linear 5 ms fade-out to silence. */
            if (ao->inRunOn) {
                if (ao->runOnSamples < ao->runOnLimitSamples) {
                    ao->runOnSamples++;
                    if (ao->runOnSamples >= ao->runOnLimitSamples && ao->fadeStep == 0.0f) {
                        ao->fadeStep = -1.0f / (float)ao->fadeSamples;
                        atomic_fetch_add_explicit(&ao->underruns, 1u, memory_order_relaxed);
                    }
                }
            }

            if (ao->fadeStep != 0.0f) {
                ao->fadeGain += ao->fadeStep;
                if (ao->fadeStep < 0.0f && ao->fadeGain <= 0.0f) {
                    ao->fadeGain = 0.0f;
                    ao->fadeStep = 0.0f;
                    ao->fadedOut = TRUE;
                } else if (ao->fadeStep > 0.0f && ao->fadeGain >= 1.0f) {
                    ao->fadeGain = 1.0f;
                    ao->fadeStep = 0.0f;
                }
            }

            outInterleaved[produced * 2u] = SoftLimit(l * ao->fadeGain);
            outInterleaved[produced * 2u + 1u] = SoftLimit(r * ao->fadeGain);
            produced++;
        }
    }

    atomic_fetch_add_explicit(&ao->framesOut, (u64)outFrames, memory_order_relaxed);
}

void AudioOut_Pull(AudioOut *ao, SoundFrameQueue *q, s16 *outInterleaved, u32 outFrames)
{
    float tmp[256 * 2];
    u32 offset = 0u;

    if (outInterleaved == NULL || outFrames == 0u) {
        return;
    }

    while (offset < outFrames) {
        u32 chunk = outFrames - offset;
        if (chunk > 256u) {
            chunk = 256u;
        }
        AudioOut_PullFloat(ao, q, tmp, chunk);
        for (u32 i = 0u; i < chunk * 2u; i++) {
            outInterleaved[offset * 2u + i] = FloatToS16(tmp[i]);
        }
        offset += chunk;
    }
}
