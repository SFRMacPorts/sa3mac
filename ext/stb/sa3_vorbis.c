/* The one translation unit that compiles the vendored stb_vorbis.c (public domain, v1.25,
 * https://github.com/nothings/stb). The game sees only Sa3Vorbis_Decode. */
#include <stdlib.h>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#include "stb_vorbis.c"

/* Decodes a whole Ogg Vorbis file held in memory to interleaved float samples (malloc'd; the
 * caller frees). maxSamples: refuse (and set *tooBig) when frames * channels would exceed it.
 * NULL on failure; *stbError is then stb_vorbis's error number (0 when the cause is another). */
float *Sa3Vorbis_Decode(const unsigned char *data, int len, int *channels, int *rate, unsigned int *frames, unsigned long long maxSamples,
                        int *tooBig, int *stbError)
{
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_memory(data, len, &err, NULL);
    stb_vorbis_info info;
    unsigned int total, done = 0;
    float *out;

    *tooBig = 0;
    *stbError = err;
    if (v == NULL) {
        return NULL;
    }
    info = stb_vorbis_get_info(v);
    total = stb_vorbis_stream_length_in_samples(v);
    if (info.channels < 1 || info.channels > 2 || info.sample_rate == 0 || total == 0) {
        *stbError = stb_vorbis_get_error(v);
        stb_vorbis_close(v);
        return NULL;
    }
    if ((unsigned long long)total * (unsigned)info.channels > maxSamples) {
        *tooBig = 1;
        *channels = info.channels;
        *frames = total;
        stb_vorbis_close(v);
        return NULL;
    }
    out = (float *)malloc((size_t)total * (size_t)info.channels * sizeof(float));
    if (out == NULL) {
        stb_vorbis_close(v);
        return NULL;
    }
    while (done < total) {
        int n = stb_vorbis_get_samples_float_interleaved(v, info.channels, out + (size_t)done * info.channels,
                                                         (int)((total - done) * (unsigned)info.channels));
        if (n <= 0) {
            break;
        }
        done += (unsigned)n;
    }
    *stbError = stb_vorbis_get_error(v);
    stb_vorbis_close(v);
    if (done == 0) {
        free(out);
        return NULL;
    }
    *channels = info.channels;
    *rate = (int)info.sample_rate;
    *frames = done;
    return out;
}

/* ---- reading in blocks (stream cues). The data is not copied: it must stay where it is until
 * Sa3Vorbis_Close. ---- */

/* NULL on failure (*stbError says why; 0 when the file is valid but has more than two channels,
 * no rate or no length). */
void *Sa3Vorbis_Open(const unsigned char *data, int len, int *channels, int *rate, unsigned int *frames, int *stbError)
{
    int err = 0;
    stb_vorbis *v = stb_vorbis_open_memory(data, len, &err, NULL);
    stb_vorbis_info info;
    unsigned int total;

    *stbError = err;
    if (v == NULL) {
        return NULL;
    }
    info = stb_vorbis_get_info(v);
    total = stb_vorbis_stream_length_in_samples(v);
    if (info.channels < 1 || info.channels > 2 || info.sample_rate == 0 || total == 0) {
        *stbError = stb_vorbis_get_error(v);
        stb_vorbis_close(v);
        return NULL;
    }
    *channels = info.channels;
    *rate = (int)info.sample_rate;
    *frames = total;
    return v;
}

/* The next read starts at exactly this sample frame. 0 on failure. */
int Sa3Vorbis_Seek(void *v, unsigned int frame) { return stb_vorbis_seek((stb_vorbis *)v, frame); }

/* Up to `frames` sample frames, interleaved; returns how many were delivered (fewer at the end). */
int Sa3Vorbis_Read(void *v, int channels, float *out, int frames)
{
    int done = 0;
    while (done < frames) {
        int n = stb_vorbis_get_samples_float_interleaved((stb_vorbis *)v, channels, out + (size_t)done * (size_t)channels, (frames - done) * channels);
        if (n <= 0) {
            break;
        }
        done += n;
    }
    return done;
}

void Sa3Vorbis_Close(void *v)
{
    if (v != NULL) {
        stb_vorbis_close((stb_vorbis *)v);
    }
}
