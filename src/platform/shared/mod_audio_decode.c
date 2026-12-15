#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mod_audio_internal.h"

/* ---------- decoding: everything becomes interleaved float, 1 or 2 channels ---------- */

static s16 FloatToPcm16(float v)
{
    float scaled;
    if (!(v == v)) {
        return 0;
    }
    scaled = v * 32768.0f;
    if (scaled >= 32767.0f) {
        return 32767;
    }
    if (scaled <= -32768.0f) {
        return -32768;
    }
    return (s16)(scaled >= 0.0f ? (scaled + 0.5f) : (scaled - 0.5f));
}

static u32 Le16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 Le32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u32 Be16(const u8 *p) { return ((u32)p[0] << 8) | (u32)p[1]; }
static u32 Be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3]; }

static bool32 OverCap(u64 frames, int channels, size_t budget, char *err, size_t errSize)
{
    u64 bytes = frames * (u64)channels * sizeof(float);
    if (bytes > (u64)budget) {
        snprintf(err, errSize, "too large: %llu bytes decoded, %llu of the mod's %llu are left", (unsigned long long)bytes,
                 (unsigned long long)budget, (unsigned long long)MOD_AUDIO_SAMPLE_CAP_BYTES);
        return TRUE;
    }
    return FALSE;
}

/* One stored sample to float. bits: 8, 16, 24 or 32; isFloat: 32-bit IEEE; 8-bit is unsigned unless signed8. */
static float PcmSample(const u8 *p, int bits, bool32 bigEndian, bool32 isFloat, bool32 signed8)
{
    float v;
    if (bits == 8) {
        v = signed8 ? (float)(s8)p[0] / 128.0f : ((float)p[0] - 128.0f) / 128.0f;
    } else if (bits == 16) {
        v = (float)(s16)(bigEndian ? Be16(p) : Le16(p)) / 32768.0f;
    } else if (bits == 24) {
        u32 u = bigEndian ? (((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2]) : ((u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16));
        s32 s = (s32)(u ^ 0x800000u) - 0x800000;
        v = (float)s / 8388608.0f;
    } else {
        u32 u = bigEndian ? Be32(p) : Le32(p);
        if (isFloat) {
            memcpy(&v, &u, sizeof(v));
            if (!(v == v) || v > 8.0f || v < -8.0f) {
                v = 0.0f;
            }
        } else {
            v = (float)((double)(s32)u / 2147483648.0);
        }
    }
    return v;
}

/* PCM bytes to float. */
static bool32 ConvertPcm(const u8 *src, u64 frames, int channels, int bits, bool32 bigEndian, bool32 isFloat, bool32 signed8, AudioDecoded *out)
{
    size_t count = (size_t)frames * (size_t)channels;
    float *pcm = (float *)malloc(count * sizeof(float));
    if (pcm == NULL) {
        return FALSE;
    }
    for (size_t i = 0; i < count; i++) {
        pcm[i] = PcmSample(src + i * (size_t)(bits / 8), bits, bigEndian, isFloat, signed8);
    }
    out->pcm = pcm;
    out->frames = (u32)frames;
    out->channels = channels;
    return TRUE;
}

typedef struct {
    const u8 *data; /* the first sample */
    u32 frames, rate;
    int channels, bits;
    bool8 isFloat;
} WavInfo;

/* What a .wav holds, without decoding it. */
static bool32 ParseWav(const u8 *d, size_t size, WavInfo *out, char *err, size_t errSize)
{
    const u8 *fmt = NULL, *data = NULL;
    u32 fmtSize = 0, dataSize = 0;
    u32 tag, channels, rate, bits, block;
    size_t at = 12;
    if (size < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) {
        snprintf(err, errSize, "malformed WAV: no RIFF/WAVE header");
        return FALSE;
    }
    while (at + 8 <= size) {
        u32 len = Le32(d + at + 4);
        size_t left = size - at - 8;
        if (memcmp(d + at, "fmt ", 4) == 0 && fmt == NULL) {
            fmt = d + at + 8;
            fmtSize = (len <= left) ? len : (u32)left;
        } else if (memcmp(d + at, "data", 4) == 0 && data == NULL) {
            data = d + at + 8;
            dataSize = (len <= left) ? len : (u32)left; /* a data chunk cut short plays what is there */
        }
        if ((size_t)len > left) {
            break;
        }
        at += 8 + (size_t)len + (len & 1);
    }
    if (fmt == NULL || fmtSize < 16) {
        snprintf(err, errSize, "malformed WAV: no format chunk");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "malformed WAV: no data chunk");
        return FALSE;
    }
    tag = Le16(fmt);
    channels = Le16(fmt + 2);
    rate = Le32(fmt + 4);
    block = Le16(fmt + 12);
    bits = Le16(fmt + 14);
    if (tag == 0xFFFE && fmtSize >= 26) {
        tag = Le16(fmt + 24); /* WAVE_FORMAT_EXTENSIBLE: the first two bytes of the sub-format */
    }
    if (tag != 1 && tag != 3) {
        snprintf(err, errSize, "unsupported WAV: format tag %u (only PCM and 32-bit float)", (unsigned)tag);
        return FALSE;
    }
    if (channels < 1 || channels > 2) {
        snprintf(err, errSize, "unsupported WAV: %u channels (only mono and stereo)", (unsigned)channels);
        return FALSE;
    }
    if ((tag == 1 && bits != 8 && bits != 16 && bits != 24 && bits != 32) || (tag == 3 && bits != 32)) {
        snprintf(err, errSize, "unsupported WAV: %u bits per sample", (unsigned)bits);
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        snprintf(err, errSize, "malformed WAV: sample rate %u", (unsigned)rate);
        return FALSE;
    }
    if (block != channels * (bits / 8)) {
        snprintf(err, errSize, "malformed WAV: block size %u for %u channels of %u bits", (unsigned)block, (unsigned)channels, (unsigned)bits);
        return FALSE;
    }
    if (dataSize / block == 0) {
        snprintf(err, errSize, "malformed WAV: no samples");
        return FALSE;
    }
    out->data = data;
    out->frames = dataSize / block;
    out->rate = rate;
    out->channels = (int)channels;
    out->bits = (int)bits;
    out->isFloat = (tag == 3);
    return TRUE;
}

static bool32 DecodeWav(const u8 *d, size_t size, size_t budget, AudioDecoded *out, char *err, size_t errSize)
{
    WavInfo wav;
    if (!ParseWav(d, size, &wav, err, errSize)) {
        return FALSE;
    }
    if (OverCap(wav.frames, wav.channels, budget, err, errSize)) {
        return FALSE;
    }
    if (!ConvertPcm(wav.data, wav.frames, wav.channels, wav.bits, FALSE, wav.isFloat, FALSE, out)) {
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    out->rate = wav.rate;
    return TRUE;
}

/* 80-bit extended (the sample rate of an AIFF) to a whole number of Hz; 0 when out of range. */
static u32 Extended80(const u8 *p)
{
    int exponent = (int)(((u32)(p[0] & 0x7F) << 8) | p[1]) - 16383;
    u64 mantissa = ((u64)Be32(p + 2) << 32) | Be32(p + 6);
    if (exponent < 0 || exponent > 30) {
        return 0;
    }
    return (u32)(mantissa >> (63 - exponent));
}

static bool32 DecodeAiff(const u8 *d, size_t size, size_t budget, AudioDecoded *out, char *err, size_t errSize)
{
    const u8 *comm = NULL, *ssnd = NULL;
    u32 commSize = 0, ssndSize = 0;
    u32 channels, frames, bits, rate, offset, bytesPer;
    bool32 aifc, littleEndian = FALSE, isFloat = FALSE;
    size_t at = 12;
    if (size < 12 || memcmp(d, "FORM", 4) != 0 || (memcmp(d + 8, "AIFF", 4) != 0 && memcmp(d + 8, "AIFC", 4) != 0)) {
        snprintf(err, errSize, "malformed AIFF: no FORM/AIFF header");
        return FALSE;
    }
    aifc = (memcmp(d + 8, "AIFC", 4) == 0);
    while (at + 8 <= size) {
        u32 len = Be32(d + at + 4);
        size_t left = size - at - 8;
        if (memcmp(d + at, "COMM", 4) == 0 && comm == NULL) {
            comm = d + at + 8;
            commSize = (len <= left) ? len : (u32)left;
        } else if (memcmp(d + at, "SSND", 4) == 0 && ssnd == NULL) {
            ssnd = d + at + 8;
            ssndSize = (len <= left) ? len : (u32)left;
        }
        if ((size_t)len > left) {
            break;
        }
        at += 8 + (size_t)len + (len & 1);
    }
    if (comm == NULL || commSize < 18) {
        snprintf(err, errSize, "malformed AIFF: no COMM chunk");
        return FALSE;
    }
    if (ssnd == NULL || ssndSize < 8) {
        snprintf(err, errSize, "malformed AIFF: no SSND chunk");
        return FALSE;
    }
    channels = Be16(comm);
    frames = Be32(comm + 2);
    bits = Be16(comm + 6);
    rate = Extended80(comm + 8);
    if (aifc) {
        if (commSize < 22) {
            snprintf(err, errSize, "malformed AIFF: AIFC without a compression type");
            return FALSE;
        }
        if (memcmp(comm + 18, "sowt", 4) == 0) {
            littleEndian = TRUE;
        } else if (memcmp(comm + 18, "fl32", 4) == 0 || memcmp(comm + 18, "FL32", 4) == 0) {
            isFloat = TRUE;
        } else if (memcmp(comm + 18, "NONE", 4) != 0) {
            snprintf(err, errSize, "unsupported AIFF: compression '%.4s' (only uncompressed)", (const char *)(comm + 18));
            return FALSE;
        }
    }
    if (channels < 1 || channels > 2) {
        snprintf(err, errSize, "unsupported AIFF: %u channels (only mono and stereo)", (unsigned)channels);
        return FALSE;
    }
    if (bits < 1 || bits > 32 || (isFloat && bits != 32)) {
        snprintf(err, errSize, "unsupported AIFF: %u bits per sample", (unsigned)bits);
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        snprintf(err, errSize, "malformed AIFF: sample rate out of range");
        return FALSE;
    }
    bytesPer = (bits + 7) / 8;
    offset = Be32(ssnd);
    if ((u64)offset + 8 > ssndSize) {
        snprintf(err, errSize, "malformed AIFF: sound data offset past the chunk");
        return FALSE;
    }
    if ((u64)frames * channels * bytesPer > ssndSize - 8 - offset) {
        frames = (ssndSize - 8 - offset) / (channels * bytesPer); /* cut short: play what is there */
    }
    if (frames == 0) {
        snprintf(err, errSize, "malformed AIFF: no samples");
        return FALSE;
    }
    if (OverCap(frames, (int)channels, budget, err, errSize)) {
        return FALSE;
    }
    if (!ConvertPcm(ssnd + 8 + offset, frames, (int)channels, (int)bytesPer * 8, !littleEndian, isFloat, TRUE, out)) {
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    out->rate = rate;
    return TRUE;
}

static bool32 DecodeOgg(const u8 *d, size_t size, size_t budget, AudioDecoded *out, char *err, size_t errSize)
{
    int channels = 0, rate = 0, tooBig = 0, stbError = 0;
    unsigned int frames = 0;
    float *pcm;
    if (size < 4 || memcmp(d, "OggS", 4) != 0) {
        snprintf(err, errSize, "malformed Ogg Vorbis: no OggS header");
        return FALSE;
    }
    if (size > 0x7FFFFFFFu) {
        snprintf(err, errSize, "too large: the file itself is over 2 GB");
        return FALSE;
    }
    pcm = Sa3Vorbis_Decode(d, (int)size, &channels, &rate, &frames, (unsigned long long)(budget / sizeof(float)), &tooBig, &stbError);
    if (pcm == NULL) {
        if (tooBig) {
            OverCap(frames, channels, budget, err, errSize);
        } else {
            snprintf(err, errSize, "malformed Ogg Vorbis: decoder error %d (not a Vorbis stream, damaged, or more than two channels)", stbError);
        }
        return FALSE;
    }
    if (rate < 1000 || rate > 384000) {
        free(pcm);
        snprintf(err, errSize, "malformed Ogg Vorbis: sample rate %d", rate);
        return FALSE;
    }
    out->pcm = pcm;
    out->frames = frames;
    out->rate = (u32)rate;
    out->channels = channels;
    return TRUE;
}

bool32 ModAudioInt_HasSuffix(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcasecmp(s + n - m, suffix) == 0;
}

/* PCM bytes to interleaved s16, folding identical L==R stereo to mono storage. */
static bool32 ConvertPcm16(const u8 *src, u64 frames, int channels, int bits, bool32 bigEndian, bool32 isFloat, bool32 signed8,
                           AudioDecoded16 *out)
{
    int pcmChannels = channels;
    size_t nFrames = (size_t)frames;
    s16 *pcm16;

    if (bits == 16 && !isFloat && !bigEndian) {
        if (channels == 2) {
            bool32 same = TRUE;
            for (size_t i = 0; i < nFrames; i++) {
                if (Le16(src + i * 4) != Le16(src + i * 4 + 2)) {
                    same = FALSE;
                    break;
                }
            }
            if (same) {
                pcmChannels = 1;
            }
        }
        pcm16 = (s16 *)malloc(nFrames * (size_t)pcmChannels * sizeof(s16));
        if (pcm16 == NULL) {
            return FALSE;
        }
        if (channels == 2 && pcmChannels == 1) {
            for (size_t i = 0; i < nFrames; i++) {
                pcm16[i] = (s16)Le16(src + i * 4);
            }
        } else {
            size_t count = nFrames * (size_t)channels;
            for (size_t i = 0; i < count; i++) {
                pcm16[i] = (s16)Le16(src + i * 2);
            }
        }
        out->pcm16 = pcm16;
        out->frames = (u32)frames;
        out->channels = channels;
        out->pcmChannels = pcmChannels;
        return TRUE;
    }

    {
        size_t count = nFrames * (size_t)channels;
        size_t stride = (size_t)(bits / 8);
        pcm16 = (s16 *)malloc(count * sizeof(s16));
        if (pcm16 == NULL) {
            return FALSE;
        }
        for (size_t i = 0; i < count; i++) {
            const u8 *p = src + i * stride;
            if (bits == 8) {
                int s = signed8 ? (int)(s8)p[0] : ((int)p[0] - 128);
                pcm16[i] = (s16)(s * 256);
            } else if (bits == 16 && !isFloat) {
                pcm16[i] = (s16)(bigEndian ? Be16(p) : Le16(p));
            } else {
                pcm16[i] = FloatToPcm16(PcmSample(p, bits, bigEndian, isFloat, signed8));
            }
        }
        if (channels == 2) {
            bool32 same = TRUE;
            for (size_t i = 0; i < nFrames; i++) {
                if (pcm16[i * 2] != pcm16[i * 2 + 1]) {
                    same = FALSE;
                    break;
                }
            }
            if (same) {
                s16 *shrunk;
                for (size_t i = 0; i < nFrames; i++) {
                    pcm16[i] = pcm16[i * 2];
                }
                shrunk = (s16 *)realloc(pcm16, nFrames * sizeof(s16));
                if (shrunk != NULL) {
                    pcm16 = shrunk;
                }
                pcmChannels = 1;
            }
        }
        out->pcm16 = pcm16;
        out->frames = (u32)frames;
        out->channels = channels;
        out->pcmChannels = pcmChannels;
        return TRUE;
    }
}

static bool32 PackFloatToPcm16(const AudioDecoded *src, AudioDecoded16 *out)
{
    size_t frames = src->frames;
    int channels = src->channels;
    int pcmChannels = channels;
    s16 *pcm16;
    if (channels == 2) {
        bool32 same = TRUE;
        for (size_t i = 0; i < frames; i++) {
            if (FloatToPcm16(src->pcm[i * 2]) != FloatToPcm16(src->pcm[i * 2 + 1])) {
                same = FALSE;
                break;
            }
        }
        if (same) {
            pcmChannels = 1;
        }
    }
    pcm16 = (s16 *)malloc(frames * (size_t)pcmChannels * sizeof(s16));
    if (pcm16 == NULL) {
        return FALSE;
    }
    if (channels == 2 && pcmChannels == 1) {
        for (size_t i = 0; i < frames; i++) {
            pcm16[i] = FloatToPcm16(src->pcm[i * 2]);
        }
    } else {
        size_t count = frames * (size_t)channels;
        for (size_t i = 0; i < count; i++) {
            pcm16[i] = FloatToPcm16(src->pcm[i]);
        }
    }
    out->pcm16 = pcm16;
    out->frames = src->frames;
    out->rate = src->rate;
    out->channels = channels;
    out->pcmChannels = pcmChannels;
    return TRUE;
}

/* `data` is the file (NULL: it was not found); it is not freed here. */
bool32 ModAudioInt_DecodeDataToPcm16(const u8 *data, size_t size, const char *file, size_t budget, AudioDecoded16 *out, char *err, size_t errSize)
{
    bool32 wav = ModAudioInt_HasSuffix(file, ".wav"), aif = ModAudioInt_HasSuffix(file, ".aif") || ModAudioInt_HasSuffix(file, ".aiff"),
           ogg = ModAudioInt_HasSuffix(file, ".ogg");
    memset(out, 0, sizeof(*out));
    if (!wav && !aif && !ogg) {
        snprintf(err, errSize, "unsupported format (a sound file is .wav, .aif, .aiff or .ogg)");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "file not found");
        return FALSE;
    }
    if (wav) {
        WavInfo info;
        if (!ParseWav(data, size, &info, err, errSize)) {
            return FALSE;
        }
        if (OverCap(info.frames, info.channels, budget, err, errSize)) {
            return FALSE;
        }
        if (!ConvertPcm16(info.data, info.frames, info.channels, info.bits, FALSE, info.isFloat, FALSE, out)) {
            snprintf(err, errSize, "out of memory");
            return FALSE;
        }
        out->rate = info.rate;
        return TRUE;
    }
    {
        AudioDecoded tmp;
        bool32 ok = aif ? DecodeAiff(data, size, budget, &tmp, err, errSize) : DecodeOgg(data, size, budget, &tmp, err, errSize);
        if (!ok) {
            return FALSE;
        }
        ok = PackFloatToPcm16(&tmp, out);
        free(tmp.pcm);
        if (!ok) {
            snprintf(err, errSize, "out of memory");
            return FALSE;
        }
        return TRUE;
    }
}

/* `data` is the file (NULL: it was not found); it is not freed here. */
static bool32 DecodeData(const u8 *data, size_t size, const char *file, size_t budget, AudioDecoded *out, char *err, size_t errSize)
{
    bool32 wav = ModAudioInt_HasSuffix(file, ".wav"), aif = ModAudioInt_HasSuffix(file, ".aif") || ModAudioInt_HasSuffix(file, ".aiff"),
           ogg = ModAudioInt_HasSuffix(file, ".ogg");
    memset(out, 0, sizeof(*out));
    if (!wav && !aif && !ogg) {
        snprintf(err, errSize, "unsupported format (a sound file is .wav, .aif, .aiff or .ogg)");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "file not found");
        return FALSE;
    }
    return wav ? DecodeWav(data, size, budget, out, err, errSize)
           : aif ? DecodeAiff(data, size, budget, out, err, errSize)
                 : DecodeOgg(data, size, budget, out, err, errSize);
}

static bool32 DecodeFile(const char *path, const char *file, size_t budget, AudioDecoded *out, char *err, size_t errSize)
{
    size_t size = 0;
    bool32 known = ModAudioInt_HasSuffix(file, ".wav") || ModAudioInt_HasSuffix(file, ".aif") || ModAudioInt_HasSuffix(file, ".aiff")
                   || ModAudioInt_HasSuffix(file, ".ogg");
    u8 *data = (known && path != NULL) ? ModUtil_ReadFile(path, &size) : NULL;
    bool32 ok = DecodeData(data, size, file, budget, out, err, errSize);
    free(data);
    return ok;
}

bool32 ModAudio_DecodeFileMono(const char *path, float **outMono, u32 *outFrames, u32 *outRate, char *err, size_t errSize)
{
    AudioDecoded d;
    *outMono = NULL;
    *outFrames = *outRate = 0;
    if (!DecodeFile(path, path, MOD_AUDIO_SAMPLE_CAP_BYTES, &d, err, errSize)) {
        return FALSE;
    }
    if (d.channels == 2) {
        for (u32 i = 0; i < d.frames; i++) {
            d.pcm[i] = (d.pcm[i * 2] + d.pcm[i * 2 + 1]) * 0.5f;
        }
    }
    *outMono = d.pcm;
    *outFrames = d.frames;
    *outRate = d.rate;
    return TRUE;
}

bool32 ModAudio_DecodeDataMono(const u8 *data, size_t size, const char *file, float **outMono, u32 *outFrames, u32 *outRate, char *err,
                               size_t errSize)
{
    AudioDecoded d;
    *outMono = NULL;
    *outFrames = *outRate = 0;
    if (!DecodeData(data, size, (file != NULL) ? file : "", MOD_AUDIO_SAMPLE_CAP_BYTES, &d, err, errSize)) {
        return FALSE;
    }
    if (d.channels == 2) {
        for (u32 i = 0; i < d.frames; i++) {
            d.pcm[i] = (d.pcm[i * 2] + d.pcm[i * 2 + 1]) * 0.5f;
        }
    }
    *outMono = d.pcm;
    *outFrames = d.frames;
    *outRate = d.rate;
    return TRUE;
}

/* A stream cue keeps the file and reads what it holds: length, rate, channels. `data` is taken
 * over when TRUE is returned. */
bool32 ModAudioInt_LoadStream(Cue *cue, u8 *data, size_t size, const char *file, size_t budget, char *err, size_t errSize)
{
    bool32 wav = ModAudioInt_HasSuffix(file, ".wav"), ogg = ModAudioInt_HasSuffix(file, ".ogg");
    if (!wav && !ogg) {
        snprintf(err, errSize, "unsupported format (a stream is .ogg or .wav)");
        return FALSE;
    }
    if (data == NULL) {
        snprintf(err, errSize, "file not found");
        return FALSE;
    }
    if (size > budget) {
        snprintf(err, errSize, "too large: the file is %llu bytes, %llu of the mod's %llu are left", (unsigned long long)size,
                 (unsigned long long)budget, (unsigned long long)MOD_AUDIO_SAMPLE_CAP_BYTES);
        return FALSE;
    }
    if (wav) {
        WavInfo info;
        if (!ParseWav(data, size, &info, err, errSize)) {
            return FALSE;
        }
        cue->encKind = ENC_WAV;
        cue->wavBits = (u8)info.bits;
        cue->wavFloat = info.isFloat;
        cue->wavOffset = (u32)(info.data - data);
        cue->frames = info.frames;
        cue->rate = info.rate;
        cue->channels = (u8)info.channels;
    } else {
        int channels = 0, rate = 0, stbError = 0;
        unsigned int frames = 0;
        void *vorbis;
        if (size < 4 || memcmp(data, "OggS", 4) != 0) {
            snprintf(err, errSize, "malformed Ogg Vorbis: no OggS header");
            return FALSE;
        }
        if (size > 0x7FFFFFFFu) {
            snprintf(err, errSize, "too large: the file itself is over 2 GB");
            return FALSE;
        }
        vorbis = Sa3Vorbis_Open(data, (int)size, &channels, &rate, &frames, &stbError);
        if (vorbis == NULL) {
            snprintf(err, errSize, "malformed Ogg Vorbis: decoder error %d (not a Vorbis stream, damaged, no length, or more than two channels)",
                     stbError);
            return FALSE;
        }
        Sa3Vorbis_Close(vorbis);
        if (rate < 1000 || rate > 384000) {
            snprintf(err, errSize, "malformed Ogg Vorbis: sample rate %d", rate);
            return FALSE;
        }
        cue->encKind = ENC_OGG;
        cue->frames = frames;
        cue->rate = (u32)rate;
        cue->channels = (u8)channels;
    }
    cue->enc = data;
    cue->encSize = size;
    return TRUE;
}

/* ---------- stream cues: game-thread open/retire, sound-thread zero-alloc decode ---------- */

static ModStreamDecoder *StreamDecoder_Open(const Cue *cue)
{
    ModStreamDecoder *dec;
    if (cue == NULL || cue->encKind == ENC_NONE || (cue->enc == NULL && !cue->encLazy)) {
        return NULL;
    }
    dec = (ModStreamDecoder *)calloc(1, sizeof(*dec));
    if (dec == NULL) {
        return NULL;
    }
    dec->encKind = cue->encKind;
    dec->channels = cue->channels;
    dec->wavBits = cue->wavBits;
    dec->wavFloat = cue->wavFloat;
    dec->wavOffset = cue->wavOffset;
    dec->frames = cue->frames;
    if (cue->enc != NULL) {
        dec->enc = cue->enc;
        dec->encSize = cue->encSize;
    } else {
        /* Lazy-loaded stream cue: read encoded bytes on the game thread into ownedEnc (freed on retire). */
        size_t loadedSize = 0;
        u8 *buf;
        if (cue->encModId == NULL || cue->file == NULL) {
            free(dec);
            return NULL;
        }
        buf = ModLoader_ReadModFile(cue->encModId, cue->file, &loadedSize);
        if (buf == NULL || loadedSize == 0) {
            free(buf);
            free(dec);
            return NULL;
        }
        if (cue->encKind == ENC_WAV) {
            WavInfo info;
            char parseErr[128];
            if (!ParseWav(buf, loadedSize, &info, parseErr, sizeof(parseErr))) {
                free(buf);
                free(dec);
                return NULL;
            }
            dec->wavBits = (u8)info.bits;
            dec->wavFloat = info.isFloat;
            dec->wavOffset = (u32)(info.data - buf);
            dec->channels = (u8)info.channels;
            dec->frames = info.frames;
        } else if (cue->encKind == ENC_OGG && loadedSize > 0x7FFFFFFFu) {
            free(buf);
            free(dec);
            return NULL;
        }
        dec->ownedEnc = buf;
        dec->enc = buf;
        dec->encSize = loadedSize;
    }
    dec->buf = (float *)malloc((size_t)MOD_AUDIO_STREAM_BLOCK * 2 * sizeof(float));
    if (dec->buf == NULL) {
        free(dec->ownedEnc);
        free(dec);
        return NULL;
    }
    if (cue->encKind == ENC_OGG) {
        int ch = 0, rate = 0, stbError = 0;
        unsigned int frames = 0;
        dec->vorbis = Sa3Vorbis_Open(dec->enc, (int)dec->encSize, &ch, &rate, &frames, &stbError);
        if (dec->vorbis == NULL) {
            free(dec->buf);
            free(dec->ownedEnc);
            free(dec);
            return NULL;
        }
        if (ch >= 1 && ch <= 2) {
            dec->channels = (u8)ch;
        }
        if (frames < dec->frames) {
            dec->frames = frames;
        }
    }
    dec->countOpen = (cue->kind == MOD_AUDIO_KIND_STREAM) ? TRUE : FALSE;
    if (dec->countOpen) {
        gModAudioOpenStreams++;
    }
    return dec;
}

ModStreamDecoder *ModAudioInt_StreamDecoderOpenForVoice(const Cue *cue)
{
    if (cue == NULL) {
        return NULL;
    }
    if (cue->pcm16 == NULL && cue->encKind != ENC_NONE && (cue->enc != NULL || cue->encLazy)) {
        return StreamDecoder_Open(cue);
    }
    if (cue->pcm16 != NULL && cue->speedUp == MOD_AUDIO_SPEED_STRETCH) {
        /* Lightweight stretch-only state holder (encKind == SOUND_ENC_NONE; not counted in sOpenStreams). */
        return (ModStreamDecoder *)calloc(1, sizeof(ModStreamDecoder));
    }
    return NULL;
}

void ModAudioInt_StreamDecoderFree(ModStreamDecoder *dec)
{
    if (dec == NULL) {
        return;
    }
    if (dec->vorbis != NULL) {
        Sa3Vorbis_Close(dec->vorbis);
        dec->vorbis = NULL;
    }
    free(dec->ownedEnc);
    dec->ownedEnc = NULL;
    dec->enc = NULL;
    free(dec->buf);
    free(dec);
}

void ModAudioInt_RetireStreamDecoder(ModStreamDecoder *dec)
{
    if (dec == NULL) {
        return;
    }
    if (dec->countOpen && gModAudioOpenStreams > 0) {
        gModAudioOpenStreams--;
    }
    if (gModAudioPendingRetiredCount == gModAudioPendingRetiredCap) {
        u32 cap = gModAudioPendingRetiredCap ? gModAudioPendingRetiredCap * 2 : 8;
        ModStreamDecoder **grown = (ModStreamDecoder **)realloc(gModAudioPendingRetired, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            if (!Platform_AudioThreadActive()) {
                ModAudioInt_StreamDecoderFree(dec);
            }
            return;
        }
        gModAudioPendingRetired = grown;
        gModAudioPendingRetiredCap = cap;
    }
    gModAudioPendingRetired[gModAudioPendingRetiredCount++] = dec;
}

void ModAudioInt_ReclaimBlockRetired(SoundFrameBlock *blk)
{
    for (u32 i = 0; i < blk->retiredCount; i++) {
        ModAudioInt_StreamDecoderFree(blk->retired[i]);
    }
    blk->retiredCount = 0;
}

void ModAudioInt_AttachPendingRetired(SoundFrameBlock *blk)
{
    if (gModAudioPendingRetiredCount == 0) {
        return;
    }
    if (blk->retiredCount + gModAudioPendingRetiredCount > blk->retiredCap) {
        u32 need = blk->retiredCount + gModAudioPendingRetiredCount;
        u32 cap = blk->retiredCap ? blk->retiredCap : 8;
        ModStreamDecoder **grown;
        while (cap < need) {
            cap *= 2;
        }
        grown = (ModStreamDecoder **)realloc(blk->retired, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            return;
        }
        blk->retired = grown;
        blk->retiredCap = cap;
    }
    memcpy(&blk->retired[blk->retiredCount], gModAudioPendingRetired,
           (size_t)gModAudioPendingRetiredCount * sizeof(ModStreamDecoder *));
    blk->retiredCount += gModAudioPendingRetiredCount;
    gModAudioPendingRetiredCount = 0;
}

/* Sound thread: refill one 2048-frame LRU cache slot from `frame`. Strictly zero heap allocations or sCues reads. */
static void StreamFillSlot(ModStreamDecoder *dec, u32 slot, u32 frame)
{
    u32 count = (frame < dec->frames) ? dec->frames - frame : 0;
    size_t channels = dec->channels;
    float *dst;
    if (count > SOUND_STREAM_SLOT_FRAMES) {
        count = SOUND_STREAM_SLOT_FRAMES;
    }
    dec->slotStart[slot] = frame;
    dec->slotCount[slot] = count;
    if (count == 0 || dec->buf == NULL) {
        dec->slotCount[slot] = 0;
        return;
    }
    dst = dec->buf + (size_t)slot * SOUND_STREAM_SLOT_FRAMES * 2;
    if (dec->encKind == ENC_WAV) {
        size_t bytes = (size_t)(dec->wavBits / 8);
        const u8 *p = dec->enc + dec->wavOffset + (size_t)frame * channels * bytes;
        for (size_t i = 0; i < (size_t)count * channels; i++) {
            dst[i] = PcmSample(p + i * bytes, dec->wavBits, FALSE, dec->wavFloat, FALSE);
        }
        dec->cursor = frame + count;
    } else {
        bool32 seekOk = (dec->vorbis != NULL && (dec->cursor == frame || Sa3Vorbis_Seek(dec->vorbis, frame)));
        int got = seekOk ? Sa3Vorbis_Read(dec->vorbis, (int)channels, dst, (int)count) : 0;
        if (got < 0) {
            got = 0;
        }
        if ((u32)got < count) {
            memset(dst + (size_t)got * channels, 0, ((size_t)count - (size_t)got) * channels * sizeof(float));
        }
        dec->cursor = seekOk ? (frame + (u32)got) : 0xFFFFFFFFu;
    }
}

static u32 StreamTouchSlot(ModStreamDecoder *dec, u32 slot)
{
    if (dec->slotClock >= 0x7FFFFFFFu) {
        u32 newer = (dec->slotTick[0] >= dec->slotTick[1]) ? 0u : 1u;
        dec->slotTick[newer] = 2u;
        dec->slotTick[1u - newer] = 1u;
        dec->slotClock = 2u;
    }
    dec->slotTick[slot] = ++dec->slotClock;
    return slot;
}

/* Sound thread: read one stereo sample frame from a stream decoder (2-slot LRU cache, zero allocs). */
void ModAudioInt_StreamSample(ModStreamDecoder *dec, u32 index, float *out)
{
    u32 hit = SOUND_STREAM_SLOTS;
    const float *src;
    if (dec == NULL || dec->buf == NULL || index >= dec->frames) {
        out[0] = out[1] = 0.0f;
        return;
    }
    for (u32 s = 0; s < SOUND_STREAM_SLOTS; s++) {
        if (dec->slotCount[s] > 0 && index >= dec->slotStart[s] && index < dec->slotStart[s] + dec->slotCount[s]) {
            hit = StreamTouchSlot(dec, s);
            break;
        }
    }
    if (hit >= SOUND_STREAM_SLOTS) {
        u32 victim;
        u32 start;
        if (dec->slotCount[0] == 0) {
            victim = 0u;
        } else if (dec->slotCount[1] == 0) {
            victim = 1u;
        } else {
            victim = (dec->slotTick[0] <= dec->slotTick[1]) ? 0u : 1u;
        }
        if (index >= dec->cursor && index < dec->cursor + SOUND_STREAM_SLOT_FRAMES - 256u) {
            start = dec->cursor; /* strictly sequential read, zero Vorbis seeks */
        } else if (index > 256u && dec->slotCount[1u - victim] > 0) {
            start = index - 256u; /* leave lookbehind for WSOLA backward correlation */
        } else {
            start = index;
        }
        StreamFillSlot(dec, victim, start);
        hit = StreamTouchSlot(dec, victim);
    }
    if (index < dec->slotStart[hit] || index >= dec->slotStart[hit] + dec->slotCount[hit]) {
        out[0] = out[1] = 0.0f;
        return;
    }
    src = dec->buf + (size_t)hit * SOUND_STREAM_SLOT_FRAMES * 2;
    if (dec->channels == 2) {
        out[0] = src[(size_t)(index - dec->slotStart[hit]) * 2];
        out[1] = src[(size_t)(index - dec->slotStart[hit]) * 2 + 1];
    } else {
        out[0] = out[1] = src[index - dec->slotStart[hit]];
    }
}

/* Sound thread: read frames `at` and `next` in forward order so the decoder only seeks on loop/seek. */
void ModAudioInt_StreamFrames(ModStreamDecoder *dec, u32 at, u32 next, const float **a, const float **b)
{
    if (!dec->haveCur || dec->curIdx != at) {
        if (dec->haveNxt && dec->nxtIdx == at) {
            dec->cur[0] = dec->nxt[0];
            dec->cur[1] = dec->nxt[1];
        } else {
            ModAudioInt_StreamSample(dec, at, dec->cur);
        }
        dec->curIdx = at;
        dec->haveCur = TRUE;
    }
    if (!dec->haveNxt || dec->nxtIdx != next) {
        if (next == at) {
            dec->nxt[0] = dec->cur[0];
            dec->nxt[1] = dec->cur[1];
        } else {
            ModAudioInt_StreamSample(dec, next, dec->nxt);
        }
        dec->nxtIdx = next;
        dec->haveNxt = TRUE;
    }
    *a = dec->cur;
    *b = dec->nxt;
}

int ModAudio_OpenStreamCount(void) { return gModAudioOpenStreams; }

void ModAudio_FlushQueueLocked(void)
{
    ModAudioInt_EnsureFrameQueue();
    SoundFrameQueue_Reset(&gModAudioFrameQueue, ModAudioInt_StreamDecoderFree);
    ModAudioInt_ReclaimBlockRetired(&gModAudioSyncBlock);
    for (u32 i = 0; i < gModAudioPendingRetiredCount; i++) {
        ModAudioInt_StreamDecoderFree(gModAudioPendingRetired[i]);
    }
    gModAudioPendingRetiredCount = 0;
}
