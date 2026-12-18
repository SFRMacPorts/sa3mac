#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mod_audio_internal.h"

#define MOD_WSOLA_WIN      960u /* 20 ms at 48 kHz (Hann COLA window) */
#define MOD_WSOLA_HOP      480u /* 50% overlap (10 ms at 48 kHz) */
#define MOD_WSOLA_SEARCH   480  /* +/-10 ms search (covers down to ~100 Hz period) */
#define MOD_WSOLA_CORR_LEN 240  /* 5 ms normalized correlation window */
#define MOD_WSOLA_SPAN     (MOD_WSOLA_SEARCH * 2 + MOD_WSOLA_CORR_LEN)

static float sStretchHann[MOD_WSOLA_WIN];
static bool8 sStretchHannReady;

void ModAudioInt_EnsureStretchHann(void)
{
    if (sStretchHannReady) {
        return;
    }
    for (u32 k = 0; k < MOD_WSOLA_WIN; k++) {
        sStretchHann[k] = 0.5f * (1.0f - cosf((float)(2.0 * 3.14159265358979323846 * (double)k / (double)MOD_WSOLA_WIN)));
    }
    sStretchHannReady = TRUE;
}

/* ---------- the mix ---------- */

static float SoftLimit(float x)
{
    float a = fabsf(x);
    if (a <= LIMITER_KNEE) {
        return x;
    }
    a = LIMITER_KNEE + (1.0f - LIMITER_KNEE) * tanhf((a - LIMITER_KNEE) / (1.0f - LIMITER_KNEE));
    return (x < 0.0f) ? -a : a;
}

/* The cue a sound on the music player reads while the game's tempo is raised (speed_up = { cue }),
 * or the cue slot itself when that one is not there. */
static int SpeedCueOf(int slot)
{
    Cue *cue = &gModAudioCues[slot];
    int other = (cue->speedCue != NULL) ? ModAudioInt_FindSlot(cue->speedCue) : -1;
    if (other >= 0 && other != slot && gModAudioCues[other].state == CUE_LOADED && gModAudioCues[other].frames > 0) {
        return other;
    }
    if (!cue->speedReported) {
        cue->speedReported = TRUE;
        fprintf(stderr, "[audio] cue '%s': its speed_up cue '%s' is not a loaded sound; it keeps playing its own file\n", cue->name,
                (cue->speedCue != NULL) ? cue->speedCue : "?");
    }
    return slot;
}

/* Loop-seam micro-crossfade (~0.67 ms at 48 kHz) blending the post-loopEnd tail into
 * [loopStart, loopStart + xfade) after each wrap for vanilla ROM cues (`ownerMod < 0`).
 * Bit 0 of cmd->loop is loop enable; bit 1 signals an active post-wrap crossfade;
 * bit 2 enables crossfading; bit 3 preserves ZOH nearest-sample lookup for vanilla cues. */
#define MOD_LOOP_XFADE_FRAMES     32u
#define MOD_LOOP_BIT_FLAG         0x01u
#define MOD_LOOP_XFADE_FLAG       0x02u
#define MOD_LOOP_ALLOW_XFADE_FLAG 0x04u
#define MOD_CMD_NEAREST_FLAG      0x08u

static u32 LoopXfadeLen(bool8 allowXfade, u32 frames, u32 loopStart, u32 end)
{
    u32 tail, loopLen, xfade;
    if (!allowXfade || end <= loopStart || frames <= end) {
        return 0u;
    }
    tail = frames - end;
    loopLen = end - loopStart;
    xfade = MOD_LOOP_XFADE_FRAMES;
    if (tail < xfade) {
        xfade = tail;
    }
    if (loopLen / 2u < xfade) {
        xfade = loopLen / 2u;
    }
    return xfade;
}

static void ReadPcmSample(const ModVoiceCmd *cmd, u32 at, u32 next, float frac, bool8 nearest, float out[2])
{
    if (frac == 0.0f || nearest) {
        u32 idx = (nearest && frac >= 0.5f) ? next : at;
        if (cmd->pcm16 != NULL) {
            if (cmd->channels == 2) {
                out[0] = (float)cmd->pcm16[(size_t)idx * 2] * MOD_PCM16_INV_SCALE;
                out[1] = (float)cmd->pcm16[(size_t)idx * 2 + 1] * MOD_PCM16_INV_SCALE;
            } else {
                out[0] = out[1] = (float)cmd->pcm16[idx] * MOD_PCM16_INV_SCALE;
            }
        } else if (cmd->pcm != NULL) {
            if (cmd->channels == 2) {
                out[0] = cmd->pcm[(size_t)idx * 2];
                out[1] = cmd->pcm[(size_t)idx * 2 + 1];
            } else {
                out[0] = out[1] = cmd->pcm[idx];
            }
        } else {
            out[0] = out[1] = 0.0f;
        }
        return;
    }

    if (cmd->pcm16 != NULL) {
        if (cmd->channels == 2) {
            float a0 = (float)cmd->pcm16[(size_t)at * 2] * MOD_PCM16_INV_SCALE;
            float a1 = (float)cmd->pcm16[(size_t)at * 2 + 1] * MOD_PCM16_INV_SCALE;
            float b0 = (float)cmd->pcm16[(size_t)next * 2] * MOD_PCM16_INV_SCALE;
            float b1 = (float)cmd->pcm16[(size_t)next * 2 + 1] * MOD_PCM16_INV_SCALE;
            out[0] = a0 + (b0 - a0) * frac;
            out[1] = a1 + (b1 - a1) * frac;
        } else {
            float a0 = (float)cmd->pcm16[at] * MOD_PCM16_INV_SCALE;
            float b0 = (float)cmd->pcm16[next] * MOD_PCM16_INV_SCALE;
            out[0] = out[1] = a0 + (b0 - a0) * frac;
        }
    } else if (cmd->pcm != NULL) {
        if (cmd->channels == 2) {
            float a0 = cmd->pcm[(size_t)at * 2];
            float a1 = cmd->pcm[(size_t)at * 2 + 1];
            float b0 = cmd->pcm[(size_t)next * 2];
            float b1 = cmd->pcm[(size_t)next * 2 + 1];
            out[0] = a0 + (b0 - a0) * frac;
            out[1] = a1 + (b1 - a1) * frac;
        } else {
            float a0 = cmd->pcm[at];
            float b0 = cmd->pcm[next];
            out[0] = out[1] = a0 + (b0 - a0) * frac;
        }
    } else {
        out[0] = out[1] = 0.0f;
    }
}

static void ReadLoopTailLinear(const ModVoiceCmd *cmd, double tailPos, bool8 nearest, float out[2])
{
    u32 at, next;
    float frac;
    if (cmd->frames == 0) {
        out[0] = out[1] = 0.0f;
        return;
    }
    at = (tailPos >= 0.0) ? (u32)tailPos : 0u;
    if (at >= cmd->frames) {
        at = cmd->frames - 1u;
    }
    frac = (float)(tailPos - (double)at);
    if (frac < 0.0f) {
        frac = 0.0f;
    } else if (frac > 1.0f) {
        frac = 1.0f;
    }
    next = (at + 1u < cmd->frames) ? (at + 1u) : at;
    if (cmd->pcm16 != NULL || cmd->pcm != NULL) {
        ReadPcmSample(cmd, at, next, frac, nearest, out);
    } else {
        float a[2], b[2];
        if (frac == 0.0f || nearest) {
            ModAudioInt_StreamSample(cmd->stream, (nearest && frac >= 0.5f) ? next : at, out);
        } else {
            ModAudioInt_StreamSample(cmd->stream, at, a);
            if (next == at) {
                out[0] = a[0];
                out[1] = a[1];
            } else {
                ModAudioInt_StreamSample(cmd->stream, next, b);
                out[0] = a[0] + (b[0] - a[0]) * frac;
                out[1] = a[1] + (b[1] - a[1]) * frac;
            }
        }
    }
}

/* The sound goes on reading another cue's file, at the same relative position. */
void ModAudioInt_SwitchSource(Voice *v, int to)
{
    const Cue *from = &gModAudioCues[v->src];
    double relative = (from->frames > 0) ? v->pos / (double)from->frames : 0.0;
    if (v->stream != NULL) {
        ModAudioInt_RetireStreamDecoder(v->stream);
        v->stream = NULL;
    }
    v->pos = relative * (double)gModAudioCues[to].frames;
    v->src = to;
    v->loopWrapped = FALSE;
    v->stream = ModAudioInt_StreamDecoderOpenForVoice(&gModAudioCues[to]);
}

static bool32 BlockPushCmd(SoundFrameBlock *blk, const ModVoiceCmd *cmd)
{
    if (blk->cmdCount == blk->cmdCap) {
        u32 cap = blk->cmdCap ? blk->cmdCap * 2 : 16;
        ModVoiceCmd *grown = (ModVoiceCmd *)realloc(blk->cmds, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            return FALSE;
        }
        blk->cmds = grown;
        blk->cmdCap = cap;
    }
    blk->cmds[blk->cmdCount++] = *cmd;
    return TRUE;
}

/* Game thread: advance deterministic voice state for `frames` output samples and snapshot
 * every audible/fading voice into `blk` for the sound thread (or headless synchronous render). */
static void ModAudio_BuildFrameBlock(SoundFrameBlock *blk, int frames, bool32 silent, float speedScale)
{
    float master = ModAudioInt_BusGain(MOD_AUDIO_BUS_MASTER);
    blk->cmdCount = 0;
    blk->frames = (frames > 0) ? (u32)frames : SOUND_FRAME_SAMPLES;
    blk->speed = (speedScale > 0.0f) ? speedScale : 1.0f;

    if (!gModAudioReady || frames <= 0 || silent) {
        blk->masterStart = gModAudioMasterPrev;
        blk->masterEnd = gModAudioMasterPrev;
        blk->silent = TRUE;
        ModAudioInt_AttachPendingRetired(blk);
        return;
    }

    for (u32 i = 0; i < gModAudioVoiceList.count; i++) {
        Voice *v = VOICE(i);
        const Cue *cue, *src;
        ModVoiceCmd cmd;
        float targetL, targetR, gL, gR, stepL, stepR, pan, distance = 1.0f, level = 1.0f, speed = 1.0f, stretchRatio = 1.0f;
        double step, pitchStep;
        u32 end, loopStart, xfade;
        int start = 0;
        bool32 over = FALSE, looped = FALSE;
        bool8 postWrapStart;
        if (!v->active) {
            continue;
        }
        cue = &gModAudioCues[v->cue];
        if (cue->state != CUE_LOADED || !ModAudioInt_CueHasAudio(cue)) {
            if (!v->ending) {
                ModAudioInt_VoiceStopEvent(v, MOD_AUDIO_REASON_STOP);
            }
            ModAudioInt_EndVoice(v);
            continue;
        }
        pan = v->pan;
        if (v->host >= 0) {
            const NativePlayer *pl = &gModAudioPlayers[v->host];
            if (pl->slot < 0 || v->serial != pl->voice) {
                ModAudioInt_LetGoOfPlayer(v);
                if (!v->active) {
                    continue;
                }
            } else {
                v->paused = pl->paused;
                level = pl->volume * pl->fade;
                pan = ModAudioInt_Clamp(pan + pl->pan, -1.0f, 1.0f);
                if (pl->pitchSemis != 0.0f) {
                    speed *= powf(2.0f, pl->pitchSemis / 12.0f);
                }
                if (v->host == 0) {
                    float game = (float)pl->rawTempo / 256.0f;
                    int want = (cue->speedUp == MOD_AUDIO_SPEED_CUE && game > 1.0f) ? SpeedCueOf(v->cue) : v->cue;
                    if (want != v->src) {
                        ModAudioInt_SwitchSource(v, want);
                    }
                    level *= gModAudioMusicVolume;
                    speed *= gModAudioMusicTempo;
                    if (cue->speedUp == MOD_AUDIO_SPEED_TEMPO) {
                        speed *= game;
                    } else if (cue->speedUp == MOD_AUDIO_SPEED_STRETCH) {
                        stretchRatio = game;
                    }
                }
            }
        }
        if (v->src < 0 || v->src >= gModAudioCueCount || gModAudioCues[v->src].state != CUE_LOADED
            || !ModAudioInt_CueHasAudio(&gModAudioCues[v->src])) {
            if (v->stream != NULL) {
                ModAudioInt_RetireStreamDecoder(v->stream);
                v->stream = NULL;
            }
            v->src = v->cue;
            v->loopWrapped = FALSE;
            v->stream = ModAudioInt_StreamDecoderOpenForVoice(&gModAudioCues[v->src]);
        }
        src = &gModAudioCues[v->src];
        if ((v->paused || v->held) && (v->resting || !v->hasGain)) {
            continue;
        }
        if (v->delay > 0 && !v->paused && !v->held) {
            if (v->delay >= frames) {
                v->delay -= frames;
                continue;
            }
            start = v->delay;
            v->delay = 0;
        } else if (v->delay > 0) {
            continue;
        }
        if (v->positional) {
            ModAudioInt_Positional(v, &pan, &distance);
        }
        targetL = MOD_AUDIO_VOICE_GAIN * cue->volume * v->volume * ModAudioInt_BusGain(v->bus) * distance * level;
        targetR = targetL;
        if (pan > 0.0f) {
            targetL *= 1.0f - pan;
        } else {
            targetR *= 1.0f + pan;
        }
        if (v->paused || v->held) {
            targetL = targetR = 0.0f; /* one frame down to silence, then it rests where it is */
        }
        gL = v->hasGain ? v->gainL : targetL;
        gR = v->hasGain ? v->gainR : targetR;
        stepL = (targetL - gL) / (float)(frames - start);
        stepR = (targetR - gR) / (float)(frames - start);
        pitchStep = (double)v->pitch * (double)v->variance * (double)speed * (double)src->rate / (double)MOD_AUDIO_OUTPUT_RATE;
        step = pitchStep * (double)stretchRatio;
        /* a looping sound repeats [loopStart, end); any other plays to the end of the file */
        loopStart = v->loop ? src->loopStart : 0;
        end = (v->loop && src->loopEnd > loopStart && src->loopEnd <= src->frames) ? src->loopEnd : src->frames;
        if (loopStart >= end) {
            loopStart = 0;
        }
        {
            bool8 isVanilla = (src->ownerMod < 0 && src->rate == MOD_AUDIO_OUTPUT_RATE) ? TRUE : FALSE;
            bool8 allowXfade = (v->loop && src->ownerMod < 0) ? TRUE : FALSE;
            if (allowXfade && src->pcm16 != NULL && end < src->frames && end > loopStart) {
                int ch = src->pcmChannels;
                s32 d0 = abs((int)src->pcm16[(size_t)end * ch] - (int)src->pcm16[(size_t)loopStart * ch]);
                s32 d1 = (ch == 2) ? abs((int)src->pcm16[(size_t)end * ch + 1] - (int)src->pcm16[(size_t)loopStart * ch + 1]) : 0;
                s32 p0 = abs((int)src->pcm16[(size_t)(end - 1u) * ch] - (int)src->pcm16[(size_t)loopStart * ch]);
                s32 p1 = (ch == 2) ? abs((int)src->pcm16[(size_t)(end - 1u) * ch + 1] - (int)src->pcm16[(size_t)loopStart * ch + 1]) : 0;
                if (d0 <= 328 && d1 <= 328 && p0 <= 328 && p1 <= 328) {
                    allowXfade = FALSE;
                }
            }
            xfade = LoopXfadeLen(allowXfade, src->frames, loopStart, end);
            if (xfade == 0u || v->pos < (double)loopStart || v->pos >= (double)(loopStart + xfade)) {
                v->loopWrapped = FALSE;
            }
            postWrapStart = v->loopWrapped;

            /* Snapshot voice command BEFORE advancing logical position/fade for this frame. */
            cmd.pcm = NULL;
            cmd.pcm16 = src->pcm16;
            cmd.stream = v->stream;
            cmd.frames = src->frames;
            cmd.loopStart = loopStart;
            cmd.loopEnd = end;
            cmd.channels = (src->pcm16 != NULL) ? src->pcmChannels : src->channels;
            cmd.loop = (u8)((v->loop ? (MOD_LOOP_BIT_FLAG | (allowXfade ? MOD_LOOP_ALLOW_XFADE_FLAG : 0u)
                                        | (postWrapStart ? MOD_LOOP_XFADE_FLAG : 0u))
                                     : 0u)
                            | (isVanilla ? MOD_CMD_NEAREST_FLAG : 0u));
        }
        cmd.endOnZeroFade = TRUE;
        cmd.ended = FALSE;
        cmd.stretch = (v->stream != NULL && fabsf(stretchRatio - 1.0f) > 1e-4f) ? TRUE : FALSE;
        cmd.posStart = v->pos;
        cmd.step = step;
        cmd.pitchStep = pitchStep;
        cmd.startSample = start;
        cmd.gL = gL;
        cmd.gR = gR;
        cmd.stepL = stepL;
        cmd.stepR = stepR;
        cmd.fadeStart = v->fade;
        cmd.fadeStep = v->fadeStep;
        BlockPushCmd(blk, &cmd);

        /* Advance deterministic logical state on the game thread. */
        for (int n = start; n < frames; n++) {
            u32 at = (u32)v->pos;
            if (at >= end) {
                if (!v->loop) {
                    over = TRUE;
                    break;
                }
                v->pos = (double)loopStart; /* put past the loop from outside: it goes on from the loop's start */
                v->loopWrapped = (xfade > 0u) ? TRUE : FALSE;
            }
            v->played++;
            v->pos += step;
            if (v->pos >= (double)end) {
                if (v->loop) {
                    double length = (double)(end - loopStart);
                    v->pos = (double)loopStart + fmod(v->pos - (double)end, length);
                    v->loopWrapped = (xfade > 0u && v->pos < (double)(loopStart + xfade)) ? TRUE : FALSE;
                    looped = TRUE;
                } else {
                    over = TRUE;
                    break;
                }
            } else if (v->loopWrapped && v->pos >= (double)(loopStart + xfade)) {
                v->loopWrapped = FALSE;
            }
            if (v->fadeStep != 0.0f) {
                v->fade += v->fadeStep;
                if (v->fade >= 1.0f) {
                    v->fade = 1.0f;
                    v->fadeStep = 0.0f;
                } else if (v->fade <= 0.0f) {
                    ModAudioInt_EndVoice(v);
                    break;
                }
            }
        }
        if (over) {
            if (!v->ending) {
                ModAudioInt_VoiceStopEvent(v, MOD_AUDIO_REASON_END);
            }
            ModAudioInt_EndVoice(v);
        } else if (looped && !v->ending) {
            ModAudioInt_QueueEvent(MOD_AUDIO_EV_LOOP, v->cue, 0, -1);
        }
        v->gainL = targetL;
        v->gainR = targetR;
        v->hasGain = TRUE;
        v->resting = (v->paused || v->held);
    }

    blk->masterStart = gModAudioMasterPrev;
    blk->masterEnd = master;
    gModAudioMasterPrev = master;
    blk->silent = (blk->cmdCount == 0) ? TRUE : FALSE;
    ModAudioInt_AttachPendingRetired(blk);
}

static u32 StretchWrapIndex(s64 idx, bool32 inLoopRegion, bool8 loop, u32 loopStart, u32 end)
{
    if (end == 0) {
        return 0;
    }
    if (inLoopRegion && end > loopStart) {
        s64 len = (s64)(end - loopStart);
        s64 rel = (idx - (s64)loopStart) % len;
        if (rel < 0) {
            rel += len;
        }
        return loopStart + (u32)rel;
    }
    if (loop && idx >= (s64)end && end > loopStart) {
        s64 len = (s64)(end - loopStart);
        s64 rel = (idx - (s64)loopStart) % len;
        return loopStart + (u32)rel;
    }
    if (idx < 0) {
        return 0;
    }
    if (idx >= (s64)end) {
        return end - 1u;
    }
    return (u32)idx;
}

static double StretchAdvancePos(double p, double delta, bool8 loop, u32 loopStart, u32 end)
{
    if (end == 0) {
        return 0.0;
    }
    p += delta;
    if (p >= (double)end) {
        if (loop && end > loopStart) {
            double len = (double)(end - loopStart);
            p = (double)loopStart + fmod(p - (double)end, len);
        } else {
            p = (double)(end - 1u);
        }
    } else if (p < 0.0) {
        p = 0.0;
    }
    return p;
}

static double StretchWrapCandidate(double cand, double logicalPos, bool8 loop, u32 loopStart, u32 end)
{
    if (end == 0) {
        return 0.0;
    }
    if (loop && logicalPos >= (double)loopStart && end > loopStart) {
        double len = (double)(end - loopStart);
        double rel = fmod(cand - (double)loopStart, len);
        if (rel < 0.0) {
            rel += len;
        }
        return (double)loopStart + rel;
    }
    if (loop && cand >= (double)end && end > loopStart) {
        double len = (double)(end - loopStart);
        return (double)loopStart + fmod(cand - (double)loopStart, len);
    }
    if (cand < 0.0) {
        return 0.0;
    }
    if (cand >= (double)end) {
        return (double)(end - 1u);
    }
    return cand;
}

static double StretchCircularDist(double a, double b, bool8 loop, u32 loopStart, u32 end)
{
    double d = fabs(a - b);
    if (loop && end > loopStart) {
        double len = (double)(end - loopStart);
        if (d > len * 0.5) {
            d = fabs(len - d);
        }
    }
    return d;
}

static float StretchReadFrameMono(const ModVoiceCmd *cmd, u32 idx)
{
    if (cmd->pcm16 != NULL) {
        if (cmd->channels == 2) {
            return (0.5f * MOD_PCM16_INV_SCALE) * ((float)cmd->pcm16[(size_t)idx * 2] + (float)cmd->pcm16[(size_t)idx * 2 + 1]);
        }
        return (float)cmd->pcm16[idx] * MOD_PCM16_INV_SCALE;
    }
    if (cmd->pcm != NULL) {
        if (cmd->channels == 2) {
            return 0.5f * (cmd->pcm[(size_t)idx * 2] + cmd->pcm[(size_t)idx * 2 + 1]);
        }
        return cmd->pcm[idx];
    }
    {
        float s[2];
        ModAudioInt_StreamSample(cmd->stream, idx, s);
        return 0.5f * (s[0] + s[1]);
    }
}

static void StretchReadSampleInterp(const ModVoiceCmd *cmd, double pos, u32 loopStart, u32 end, bool8 nearest, float *out)
{
    bool8 isLoop = ((cmd->loop & MOD_LOOP_BIT_FLAG) != 0) ? TRUE : FALSE;
    u32 at, next;
    float frac;
    if (end == 0 || pos < 0.0) {
        out[0] = out[1] = 0.0f;
        return;
    }
    if (pos >= (double)end) {
        if (!isLoop) {
            out[0] = out[1] = 0.0f;
            return;
        }
        pos = (double)loopStart + fmod(pos - (double)end, (double)(end - loopStart));
    }
    at = (u32)pos;
    if (at >= end) {
        at = end - 1u;
    }
    frac = (float)(pos - (double)at);
    next = at + 1u;
    if (next >= end) {
        next = isLoop ? loopStart : at;
    }
    if (cmd->pcm16 != NULL || cmd->pcm != NULL) {
        ReadPcmSample(cmd, at, next, frac, nearest, out);
    } else {
        float a[2], b[2];
        if (frac == 0.0f || nearest) {
            ModAudioInt_StreamSample(cmd->stream, (nearest && frac >= 0.5f) ? next : at, out);
        } else {
            ModAudioInt_StreamSample(cmd->stream, at, a);
            if (next == at) {
                out[0] = a[0];
                out[1] = a[1];
            } else {
                ModAudioInt_StreamSample(cmd->stream, next, b);
                out[0] = a[0] + (b[0] - a[0]) * frac;
                out[1] = a[1] + (b[1] - a[1]) * frac;
            }
        }
    }
}

/* Sound thread: WSOLA normalized cross-correlation search (strictly stack-only, zero heap allocs). */
static int StretchFindDelta(const ModVoiceCmd *cmd, double targetPos, double refPos, u32 loopStart, u32 end)
{
    float ref[MOD_WSOLA_CORR_LEN];
    float cand[MOD_WSOLA_SPAN];
    bool8 isLoop = ((cmd->loop & MOD_LOOP_BIT_FLAG) != 0) ? TRUE : FALSE;
    bool32 refInLoop = (isLoop && refPos >= (double)loopStart && end > loopStart) ? TRUE : FALSE;
    bool32 tgtInLoop = (isLoop && targetPos >= (double)loopStart && end > loopStart) ? TRUE : FALSE;
    s64 refBase = (s64)floor(refPos);
    s64 candBase = (s64)floor(targetPos) - MOD_WSOLA_SEARCH;
    float refEnergyCoarse = 0.0f;
    float refEnergyFine = 0.0f;
    float bestScore = -1e30f;
    int bestD = 0;
    int refineLo, refineHi;

    for (int k = 0; k < MOD_WSOLA_CORR_LEN; k++) {
        u32 idx = StretchWrapIndex(refBase + k, refInLoop, isLoop, loopStart, end);
        float s = StretchReadFrameMono(cmd, idx);
        ref[k] = s;
        if ((k & 3) == 0) {
            refEnergyCoarse += s * s;
        }
        if ((k & 1) == 0) {
            refEnergyFine += s * s;
        }
    }
    if (refEnergyFine < 1e-8f) {
        return 0;
    }
    for (int i = 0; i < MOD_WSOLA_SPAN; i++) {
        u32 idx = StretchWrapIndex(candBase + i, tgtInLoop, isLoop, loopStart, end);
        cand[i] = StretchReadFrameMono(cmd, idx);
    }

    for (int d = -MOD_WSOLA_SEARCH; d <= MOD_WSOLA_SEARCH; d += 4) {
        int off = d + MOD_WSOLA_SEARCH;
        float dot = 0.0f, cEnergy = 0.0f, score;
        for (int k = 0; k < MOD_WSOLA_CORR_LEN; k += 4) {
            float r = ref[k];
            float c = cand[off + k];
            dot += r * c;
            cEnergy += c * c;
        }
        score = (2.0f * dot) / (refEnergyCoarse + cEnergy + 1e-8f);
        score -= 1e-3f * fabsf((float)d) / (float)MOD_WSOLA_SEARCH;
        if (score > bestScore) {
            bestScore = score;
            bestD = d;
        }
    }

    refineLo = (bestD - 4 < -MOD_WSOLA_SEARCH) ? -MOD_WSOLA_SEARCH : bestD - 4;
    refineHi = (bestD + 4 > MOD_WSOLA_SEARCH) ? MOD_WSOLA_SEARCH : bestD + 4;
    bestScore = -1e30f;
    for (int d = refineLo; d <= refineHi; d++) {
        int off = d + MOD_WSOLA_SEARCH;
        float dot = 0.0f, cEnergy = 0.0f, score;
        for (int k = 0; k < MOD_WSOLA_CORR_LEN; k += 2) {
            float r = ref[k];
            float c = cand[off + k];
            dot += r * c;
            cEnergy += c * c;
        }
        score = (2.0f * dot) / (refEnergyFine + cEnergy + 1e-8f);
        score -= 1e-3f * fabsf((float)d) / (float)MOD_WSOLA_SEARCH;
        if (score > bestScore) {
            bestScore = score;
            bestD = d;
        }
    }
    return bestD;
}

/* Sound thread (and headless synchronous render): zero heap allocs, frees, mutex locks, logs,
 * file I/O, OS calls, or Lua calls. */
void ModAudio_RenderBlock(SoundFrameBlock *blk, float *outLR, u32 outFrames, bool8 isRunOn)
{
    bool32 mixed = FALSE;
    float peak = 0.0f;

    if (outLR == NULL || outFrames == 0) {
        return;
    }
    memset(outLR, 0, (size_t)outFrames * 2 * sizeof(float));
    if (blk == NULL || blk->silent || blk->cmdCount == 0) {
        atomic_store_explicit(&gModAudioSoundTestMeterAtomic, 0, memory_order_relaxed);
        return;
    }

    for (u32 i = 0; i < blk->cmdCount; i++) {
        ModVoiceCmd *cmd = &blk->cmds[i];
        int start;
        float gL, gR, stepL, stepR, fade, fadeStep;
        double pos, step, pitchStep;
        u32 loopStart, end, xfade;
        bool8 isLoop = ((cmd->loop & MOD_LOOP_BIT_FLAG) != 0) ? TRUE : FALSE;
        bool8 allowXfade = (isLoop && ((cmd->loop & MOD_LOOP_ALLOW_XFADE_FLAG) != 0)) ? TRUE : FALSE;
        bool8 nearest = ((cmd->loop & MOD_CMD_NEAREST_FLAG) != 0) ? TRUE : FALSE;
        bool8 postWrap;
        bool8 ended = FALSE;
        ModStretchState *st = (cmd->stream != NULL) ? &cmd->stream->stretch : NULL;
        bool8 useStretch;
        bool8 justInitStretch = FALSE;

        if (cmd->ended || (cmd->pcm == NULL && cmd->pcm16 == NULL && (cmd->stream == NULL || cmd->stream->encKind == SOUND_ENC_NONE))) {
            continue;
        }
        start = isRunOn ? 0 : cmd->startSample;
        if (start < 0) {
            start = 0;
        }
        gL = cmd->gL;
        gR = cmd->gR;
        stepL = isRunOn ? 0.0f : cmd->stepL;
        stepR = isRunOn ? 0.0f : cmd->stepR;
        fade = cmd->fadeStart;
        fadeStep = cmd->fadeStep;
        pos = (cmd->posStart >= 0.0) ? cmd->posStart : 0.0;
        step = cmd->step;
        pitchStep = (cmd->pitchStep > 0.0) ? cmd->pitchStep : step;
        loopStart = cmd->loopStart;
        end = cmd->loopEnd;
        xfade = LoopXfadeLen(allowXfade, cmd->frames, loopStart, end);
        postWrap = (xfade > 0u && ((cmd->loop & MOD_LOOP_XFADE_FLAG) != 0) && pos >= (double)loopStart && pos < (double)(loopStart + xfade))
            ? TRUE
            : FALSE;

        useStretch = (st != NULL && (cmd->stretch || st->active)) ? TRUE : FALSE;
        if (useStretch) {
            if (cmd->stretch) {
                st->exitLock = 0;
                if (!st->active || StretchCircularDist(pos, st->expectedPos, isLoop, loopStart, end) > 4096.0) {
                    st->posA = pos;
                    st->posB = pos;
                    st->phase = 0;
                    st->active = TRUE;
                    justInitStretch = TRUE;
                }
            } else {
                if (StretchCircularDist(pos, st->expectedPos, isLoop, loopStart, end) > 4096.0) {
                    st->active = FALSE;
                    st->exitLock = 0;
                    useStretch = FALSE;
                } else if (st->exitLock == 0) {
                    st->exitLock = 1;
                }
            }
        }

        for (int n = start; n < (int)outFrames; n++) {
            u32 at = (u32)pos;
            float sL, sR;

            if (at >= end) {
                if (!isLoop) {
                    ended = TRUE;
                    break;
                }
                pos = (double)loopStart;
                at = loopStart;
                postWrap = (xfade > 0u) ? TRUE : FALSE;
            }

            if (useStretch && st->active) {
                u32 phaseA = st->phase;
                u32 phaseB = (phaseA >= MOD_WSOLA_HOP) ? (phaseA - MOD_WSOLA_HOP) : (phaseA + MOD_WSOLA_HOP);

                if (st->exitLock != 0) {
                    if (phaseA == 0) {
                        if (st->exitLock == 3) {
                            st->active = FALSE;
                            st->exitLock = 0;
                            useStretch = FALSE;
                        } else if (st->exitLock == 1) {
                            st->posA = pos;
                            st->exitLock = 2;
                        }
                    } else if (phaseB == 0) {
                        if (st->exitLock == 2) {
                            st->active = FALSE;
                            st->exitLock = 0;
                            useStretch = FALSE;
                        } else if (st->exitLock == 1) {
                            st->posB = pos;
                            st->exitLock = 3;
                        }
                    }
                } else if (!justInitStretch) {
                    if (phaseA == 0) {
                        int delta = StretchFindDelta(cmd, pos, st->posB, loopStart, end);
                        double refFrac = st->posB - floor(st->posB);
                        st->posA = StretchWrapCandidate(floor(pos) + (double)delta + refFrac, pos, isLoop, loopStart, end);
                    } else if (phaseB == 0) {
                        int delta = StretchFindDelta(cmd, pos, st->posA, loopStart, end);
                        double refFrac = st->posA - floor(st->posA);
                        st->posB = StretchWrapCandidate(floor(pos) + (double)delta + refFrac, pos, isLoop, loopStart, end);
                    }
                }
                justInitStretch = FALSE;
                postWrap = FALSE;

                if (useStretch && st->active) {
                    float wA = sStretchHann[phaseA];
                    float wB = sStretchHann[phaseB];
                    float gA[2] = { 0.0f, 0.0f };
                    float gB[2] = { 0.0f, 0.0f };
                    if (wA > 0.0f) {
                        StretchReadSampleInterp(cmd, st->posA, loopStart, end, nearest, gA);
                    }
                    if (wB > 0.0f) {
                        StretchReadSampleInterp(cmd, st->posB, loopStart, end, nearest, gB);
                    }
                    sL = wA * gA[0] + wB * gB[0];
                    sR = wA * gA[1] + wB * gB[1];
                    st->posA = StretchAdvancePos(st->posA, pitchStep, isLoop, loopStart, end);
                    st->posB = StretchAdvancePos(st->posB, pitchStep, isLoop, loopStart, end);
                    st->phase = (phaseA + 1u < MOD_WSOLA_WIN) ? (phaseA + 1u) : 0u;
                } else {
                    float direct[2];
                    StretchReadSampleInterp(cmd, pos, loopStart, end, nearest, direct);
                    sL = direct[0];
                    sR = direct[1];
                }
            } else {
                u32 next;
                float frac = (float)(pos - (double)at);
                float tail[2] = { 0.0f, 0.0f };
                float head[2];
                float w = 1.0f;
                bool8 doBlend = FALSE;

                if (postWrap) {
                    if (pos >= (double)loopStart && pos < (double)(loopStart + xfade)) {
                        double offset = pos - (double)loopStart;
                        float t = (float)(offset / (double)xfade);
                        w = t * t * (3.0f - 2.0f * t);
                        /* Read post-loopEnd tail BEFORE seeking the stream decoder to loopStart
                         * so sequential reads across loopEnd remain seek-free. */
                        ReadLoopTailLinear(cmd, (double)end + offset, nearest, tail);
                        doBlend = TRUE;
                    } else {
                        postWrap = FALSE;
                    }
                }
                next = at + 1u;
                if (next >= end) {
                    next = isLoop ? loopStart : at;
                }
                if (cmd->pcm16 != NULL || cmd->pcm != NULL) {
                    ReadPcmSample(cmd, at, next, frac, nearest, head);
                } else {
                    const float *a, *b;
                    ModAudioInt_StreamFrames(cmd->stream, at, next, &a, &b);
                    if (frac == 0.0f || nearest) {
                        const float *s = (nearest && frac >= 0.5f) ? b : a;
                        head[0] = s[0];
                        head[1] = s[1];
                    } else {
                        head[0] = a[0] + (b[0] - a[0]) * frac;
                        head[1] = a[1] + (b[1] - a[1]) * frac;
                    }
                }
                if (doBlend) {
                    sL = tail[0] + (head[0] - tail[0]) * w;
                    sR = tail[1] + (head[1] - tail[1]) * w;
                } else {
                    sL = head[0];
                    sR = head[1];
                }
            }

            outLR[n * 2] += sL * gL * fade;
            outLR[n * 2 + 1] += sR * gR * fade;
            gL += stepL;
            gR += stepR;
            pos += step;
            if (pos >= (double)end) {
                if (isLoop) {
                    double length = (double)(end - loopStart);
                    pos = (double)loopStart + fmod(pos - (double)end, length);
                    postWrap = (xfade > 0u && pos < (double)(loopStart + xfade)) ? TRUE : FALSE;
                } else {
                    ended = TRUE;
                    break;
                }
            } else if (postWrap && pos >= (double)(loopStart + xfade)) {
                postWrap = FALSE;
            }
            if (fadeStep != 0.0f) {
                fade += fadeStep;
                if (fade >= 1.0f) {
                    fade = 1.0f;
                    fadeStep = 0.0f;
                } else if (fade <= 0.0f) {
                    fade = 0.0f;
                    if (cmd->endOnZeroFade) {
                        ended = TRUE;
                        break;
                    }
                }
            }
        }

        if (st != NULL) {
            st->expectedPos = pos;
        }
        /* Update in-place so a subsequent run-on call continues seamlessly without clicks. */
        cmd->posStart = pos;
        cmd->loop = (u8)((isLoop ? (MOD_LOOP_BIT_FLAG | (allowXfade ? MOD_LOOP_ALLOW_XFADE_FLAG : 0u)
                                    | (postWrap ? MOD_LOOP_XFADE_FLAG : 0u))
                                 : 0u)
                         | (nearest ? MOD_CMD_NEAREST_FLAG : 0u));
        cmd->fadeStart = fade;
        cmd->fadeStep = fadeStep;
        cmd->ended = ended;
        if (!isRunOn) {
            cmd->gL = (gL > 0.0f) ? gL : 0.0f;
            cmd->gR = (gR > 0.0f) ? gR : 0.0f;
            cmd->stepL = 0.0f;
            cmd->stepR = 0.0f;
            cmd->startSample = 0;
        }
        mixed = TRUE;
    }

    if (!isRunOn && (blk->masterEnd != 1.0f || blk->masterStart != 1.0f)) {
        float g = blk->masterStart;
        float gStep = (blk->masterEnd - blk->masterStart) / (float)outFrames;
        for (u32 n = 0; n < outFrames; n++) {
            outLR[n * 2] *= g;
            outLR[n * 2 + 1] *= g;
            g += gStep;
        }
    } else if (isRunOn && blk->masterEnd != 1.0f) {
        float g = blk->masterEnd;
        for (u32 n = 0; n < outFrames; n++) {
            outLR[n * 2] *= g;
            outLR[n * 2 + 1] *= g;
        }
    }
    if (!isRunOn) {
        blk->masterStart = blk->masterEnd;
    }

    if (mixed) {
        for (u32 n = 0; n < outFrames * 2; n++) {
            float s = SoftLimit(outLR[n]);
            float a = fabsf(s);
            outLR[n] = s;
            if (a > peak) {
                peak = a;
            }
        }
    }
    {
        int meter = (int)(peak * 512.0f + 0.5f);
        u16 clamped = (u16)((meter <= 0) ? 0 : (meter > 0x80) ? 0x80 : meter);
        atomic_store_explicit(&gModAudioSoundTestMeterAtomic, clamped, memory_order_relaxed);
    }
}

void ModAudio_SubmitFrame(bool32 silent)
{
    ModAudioInt_EnsureFrameQueue();
    if (Platform_AudioThreadActive()) {
        float speed = (gModAudioPlaybackSpeedOverride > 0.0f) ? gModAudioPlaybackSpeedOverride : Platform_AudioSpeedScale();
        SoundFrameBlock *blk = SoundFrameQueue_BeginWrite(&gModAudioFrameQueue);
        if (blk != NULL) {
            ModAudioInt_ReclaimBlockRetired(blk);
            ModAudio_BuildFrameBlock(blk, SOUND_FRAME_SAMPLES, silent, speed);
            SoundFrameQueue_CommitWrite(&gModAudioFrameQueue);
        } else {
            /* Ring full: still advance deterministic game-thread voice state without dropping
             * pending retired decoders (they attach to the next committed block). */
            ModStreamDecoder **savedRetired = gModAudioPendingRetired;
            u32 savedCount = gModAudioPendingRetiredCount;
            u32 savedCap = gModAudioPendingRetiredCap;
            gModAudioPendingRetired = NULL;
            gModAudioPendingRetiredCount = 0;
            gModAudioPendingRetiredCap = 0;
            ModAudio_BuildFrameBlock(&gModAudioSyncBlock, SOUND_FRAME_SAMPLES, silent, speed);
            /* Move any newly retired decoders back to sPendingRetired so they stay alive until
             * the sound thread catches up. */
            if (gModAudioSyncBlock.retiredCount > 0) {
                u32 need = savedCount + gModAudioSyncBlock.retiredCount;
                if (need > savedCap) {
                    u32 cap = savedCap ? savedCap : 8;
                    ModStreamDecoder **grown;
                    while (cap < need) {
                        cap *= 2;
                    }
                    grown = (ModStreamDecoder **)realloc(savedRetired, (size_t)cap * sizeof(*grown));
                    if (grown != NULL) {
                        savedRetired = grown;
                        savedCap = cap;
                    }
                }
                if (savedCount + gModAudioSyncBlock.retiredCount <= savedCap) {
                    memcpy(&savedRetired[savedCount], gModAudioSyncBlock.retired,
                           (size_t)gModAudioSyncBlock.retiredCount * sizeof(ModStreamDecoder *));
                    savedCount += gModAudioSyncBlock.retiredCount;
                }
                gModAudioSyncBlock.retiredCount = 0;
            }
            gModAudioPendingRetired = savedRetired;
            gModAudioPendingRetiredCount = savedCount;
            gModAudioPendingRetiredCap = savedCap;
        }
    } else {
        /* Headless synchronous path: bit-for-bit identical PCM to pre-thread unified mixer. */
        static float sHeadlessBuf[SOUND_FRAME_SAMPLES * 2];
        ModAudio_BuildFrameBlock(&gModAudioSyncBlock, SOUND_FRAME_SAMPLES, silent, 1.0f);
        ModAudio_RenderBlock(&gModAudioSyncBlock, sHeadlessBuf, SOUND_FRAME_SAMPLES, FALSE);
        ModAudioInt_ReclaimBlockRetired(&gModAudioSyncBlock);
        Platform_CaptureAudio(sHeadlessBuf, SOUND_FRAME_SAMPLES * 2);
    }
}

void ModAudio_MixVoices(float *stereo, int frames)
{
    ModAudioInt_EnsureFrameQueue();
    if (!gModAudioReady || frames <= 0 || stereo == NULL) {
        atomic_store_explicit(&gModAudioSoundTestMeterAtomic, 0, memory_order_relaxed);
        return;
    }
    ModAudio_BuildFrameBlock(&gModAudioSyncBlock, frames, FALSE, 1.0f);
    ModAudio_RenderBlock(&gModAudioSyncBlock, stereo, (u32)frames, FALSE);
    ModAudioInt_ReclaimBlockRetired(&gModAudioSyncBlock);
}

SoundFrameQueue *ModAudio_GetFrameQueue(void)
{
    ModAudioInt_EnsureFrameQueue();
    return &gModAudioFrameQueue;
}

void ModAudio_SetPlaybackSpeed(float speed)
{
    gModAudioPlaybackSpeedOverride = (speed > 0.0f) ? speed : 0.0f;
}
