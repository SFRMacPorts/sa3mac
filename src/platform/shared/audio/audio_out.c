#include <math.h>
#include <string.h>
#include "global.h"
#include "platform/shared/audio/audio_out.h"

#define HISTORY        8 // input samples kept from the previous block (4-point interpolation; fast-forward's average reaches further back)
// The queue length seen at one call swings by more than a game frame either way (the device takes
// its sound in chunks, frames do not arrive evenly), so the length is averaged over about a third
// of a second before it is compared with the target.
#define TARGET_BLOCKS  2.5f // average queue length aimed for, in game frames (42 ms)
#define TOLERANCE      0.5f // drift of the average either way, in game frames, that is left alone
#define BOUND_BLOCKS   10.0f // a block is left out when the queue is longer than this
#define ADJUST_PER_BLOCK 0.004f // speed change per game frame of drift beyond the tolerance
#define ADJUST_MAX     0.005f // at most half a percent (under a tenth of a semitone)
#define ADJUST_MIN     0.001f
#define AVERAGE_STEP   0.05f
#define START_PAD_BLOCKS 1.0f // silence queued before the very first block
#define DRY_PAD_BLOCKS 1.5f // silence queued after the queue ran dry
#define SETTLE_RATE    1.002f // used to get back onto whole samples before passing through again

static u32 sBlock = 800;
static bool8 sStarted;
static float sAverageQueue; // sample frames
static s8 sCorrecting; // +1 playing faster, -1 slower, 0 passing through
static bool8 sResampling; // FALSE: samples pass through untouched
static double sPos; // read position in the current block, in input samples
static float sHistory[HISTORY][2]; // last input samples of the previous block
static struct AudioOutStats sStats;

void AudioOut_Init(u32 sampleRate, u32 framesPerGameFrame)
{
    (void)sampleRate;
    sBlock = framesPerGameFrame;
    sStarted = FALSE;
    sAverageQueue = 0;
    sCorrecting = 0;
    sResampling = FALSE;
    sPos = 0;
    memset(sHistory, 0, sizeof(sHistory));
    memset(&sStats, 0, sizeof(sStats));
}

const struct AudioOutStats *AudioOut_GetStats(void) { return &sStats; }

// Sample k of the stream seen from the current block: -HISTORY .. frames-1.
static inline const float *At(const float *in, s32 k) { return (k < 0) ? sHistory[HISTORY + k] : &in[k * 2]; }

u32 AudioOut_Process(const float *in, u32 frames, float speed, u32 queuedFrames, float *out)
{
    u32 n = 0;

    if (frames == 0 || frames > AUDIO_OUT_MAX_BLOCK) {
        return 0;
    }
    sStats.framesIn += frames;

    // The queue ran dry (or this is the start): rebuild the target with silence first.
    if (queuedFrames == 0) {
        u32 pad = (u32)((sStarted ? DRY_PAD_BLOCKS : START_PAD_BLOCKS) * sBlock);
        if (sStarted) {
            sStats.underruns++;
        }
        memset(out, 0, sizeof(float) * 2 * pad);
        n = pad;
        sStats.framesPadded += pad;
        queuedFrames = pad;
        sAverageQueue = TARGET_BLOCKS * sBlock; // start the average afresh, on target
    }
    sStarted = TRUE;
    sAverageQueue += ((float)queuedFrames - sAverageQueue) * AVERAGE_STEP;

    // A block of pure silence while more than enough is queued: leave it out. Nothing is heard
    // of it, and the queue is back near its target at once (start-up, the pause between two
    // sounds) instead of after seconds of correction.
    if (speed <= 1.0f && !sResampling && (float)queuedFrames > (TARGET_BLOCKS + 1.0f) * sBlock) {
        bool32 silent = TRUE;
        for (u32 i = 0; i < HISTORY * 2 && silent; i++) {
            silent = sHistory[i / 2][i & 1] == 0.0f;
        }
        for (u32 i = 0; i < frames * 2 && silent; i++) {
            silent = in[i] == 0.0f;
        }
        if (silent) {
            sStats.framesTrimmed += frames;
            sStats.framesOut += n;
            return n;
        }
    }

    float drift = sAverageQueue / sBlock - TARGET_BLOCKS; // in game frames
    if ((float)queuedFrames > BOUND_BLOCKS * sBlock && speed <= 1.0f) {
        // Far too much queued: leave this block out. The history still moves on so the next block joins on.
        for (s32 h = 0; h < HISTORY; h++) {
            const float *s = At(in, (s32)frames - HISTORY + h);
            float l = s[0], r = s[1];
            sHistory[h][0] = l;
            sHistory[h][1] = r;
        }
        sStats.blocksLeftOut++;
        sStats.framesOut += n;
        return n;
    }

    // Once the average has left the tolerance, correct until it is back on target, then stop.
    // (Stopping at the tolerance's edge would leave it sitting there, starting and stopping.)
    float adjust = 0.0f;
    if (!sCorrecting && (drift > TOLERANCE || drift < -TOLERANCE)) {
        sCorrecting = drift > 0 ? 1 : -1;
    } else if ((sCorrecting > 0 && drift <= 0) || (sCorrecting < 0 && drift >= 0)) {
        sCorrecting = 0;
    }
    if (sCorrecting) {
        adjust = drift * ADJUST_PER_BLOCK;
        float least = sCorrecting * ADJUST_MIN;
        if ((sCorrecting > 0 && adjust < least) || (sCorrecting < 0 && adjust > least)) {
            adjust = least;
        }
        if (adjust > ADJUST_MAX) {
            adjust = ADJUST_MAX;
        } else if (adjust < -ADJUST_MAX) {
            adjust = -ADJUST_MAX;
        }
    }
    bool32 plain = (speed == 1.0f && adjust == 0.0f);
    double rate = (double)speed * (1.0 + adjust);
    if (plain && sResampling) {
        rate = SETTLE_RATE;
    }
    if (!plain) {
        sResampling = TRUE;
        sStats.blocksAdjusted++;
    }

    // The stream is read two samples late throughout (interpolation needs the two samples after
    // the one being read), so switching between passing through and resampling does not jump.
    while (sPos < (double)frames && n < AUDIO_OUT_MAX_OUT) {
        s32 whole = (s32)sPos;
        double frac = sPos - whole;
        if (plain && sResampling && frac < 0.004) {
            sResampling = FALSE;
            sPos = whole;
            frac = 0;
        }
        if (!sResampling) {
            // pass through, untouched
            const float *s = At(in, whole - 2);
            out[n * 2] = s[0];
            out[n * 2 + 1] = s[1];
            n++;
            sPos += 1.0;
        } else if (rate > 1.5) {
            // fast-forward: the average of as many input samples as each output sample covers,
            // centred on the same point the other two ways read (two samples late), so switching
            // between them does not jump, and always the same number of samples, so neither does a
            // block's edge. It ends at sample `whole` at the latest, which this block has.
            s32 count = (s32)(rate + 0.5);
            if (count > 2 * (HISTORY - 2)) {
                count = 2 * (HISTORY - 2);
            }
            s32 start = (s32)floor(sPos - 2.0 - (count - 1) * 0.5 + 0.5);
            if (start + count - 1 > whole) {
                start = whole - count + 1;
            }
            float l = 0, r = 0;
            for (s32 k = start; k < start + count; k++) {
                const float *s = At(in, k);
                l += s[0];
                r += s[1];
            }
            out[n * 2] = l / count;
            out[n * 2 + 1] = r / count;
            n++;
            sPos += rate;
        } else {
            // 4-point (Catmull-Rom) interpolation between samples whole-2 and whole-1
            const float *a = At(in, whole - 3), *b = At(in, whole - 2), *c = At(in, whole - 1), *d = At(in, whole);
            float t = (float)frac;
            for (int ch = 0; ch < 2; ch++) {
                float c0 = b[ch];
                float c1 = 0.5f * (c[ch] - a[ch]);
                float c2 = a[ch] - 2.5f * b[ch] + 2.0f * c[ch] - 0.5f * d[ch];
                float c3 = 0.5f * (d[ch] - a[ch]) + 1.5f * (b[ch] - c[ch]);
                out[n * 2 + ch] = ((c3 * t + c2) * t + c1) * t + c0;
            }
            n++;
            sPos += rate;
        }
    }
    sPos -= frames;

    float keep[HISTORY][2];
    for (s32 h = 0; h < HISTORY; h++) {
        const float *s = At(in, (s32)frames - HISTORY + h);
        keep[h][0] = s[0];
        keep[h][1] = s[1];
    }
    memcpy(sHistory, keep, sizeof(sHistory));

    sStats.framesOut += n;
    return n;
}
