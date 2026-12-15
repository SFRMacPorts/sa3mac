#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"

#define ROM_BASE          0x08000000U
#define VG_START          0x000E3610U
#define VG_END            0x000EB5D8U
#define KS_START          0x000EB5D8U
#define KS_END            0x000EB6ECU
#define CGB_WAVE_START    0x000EB6ECU
#define CGB_WAVE_END      0x000EB77CU
#define SONG_TABLE_START  0x000EB7ACU
#define SONG_TABLE_END    0x000ED194U
#define SAMPLES_START     0x000ED198U
#define SAMPLES_END       0x0026402CU
#define TRACKS_START      0x0026402CU
#define SOUND_END         0x002B483CU

#define SAMPLES_PER_FRAME   800U
#define DS_FRAME_SAMPLES    176U
#define DS_MIX_RATE         10512U
#define PCM_DMA_BUF_SIZE    4907U
#define FRAMES_PER_DMA      (PCM_DMA_BUF_SIZE / DS_FRAME_SAMPLES)
#define MAX_DS_CHANS        12
#define MAX_TRACKS          16

#define CGB_OVERSAMPLE      8
#define CGB_FIR_TAPS        96
#define CGB_NOISE_HOLD_RATE 65536.0f

#define GBA_RC_CUTOFF_HZ    13500.0
#define GBA_DAC_CUTOFF_HZ   19000.0
#define GBA_LPF_BIQUADS     3

#define TONEDATA_TYPE_CGB   0x07
#define TONEDATA_TYPE_FIX   0x08
#define TONEDATA_TYPE_SPL   0x40
#define TONEDATA_TYPE_RHY   0x80

#define SF_START            0x80
#define SF_STOP             0x40
#define SF_LOOP             0x10
#define SF_IEC              0x04
#define SF_ENV              0x03
#define SF_ENV_ATTACK       0x03
#define SF_ENV_DECAY        0x02
#define SF_ENV_SUSTAIN      0x01
#define SF_ENV_RELEASE      0x00
#define SF_ON               (SF_START | SF_STOP | SF_IEC | SF_ENV)

#define MPT_FLG_VOLSET      0x01
#define MPT_FLG_VOLCHG      0x03
#define MPT_FLG_PITSET      0x04
#define MPT_FLG_PITCHG      0x0C
#define MPT_FLG_START       0x40
#define MPT_FLG_EXIST       0x80

#define PLAYER_PAUSED       0x80000000U
#define MAX_ONESHOT_FRAMES  3600U
#define MAX_LOOP_FRAMES     24000U
#define LOOP_TAIL_FRAMES    (24000U / SAMPLES_PER_FRAME)
#define MASTER_VOL_REDUCE   0.4f

#define NR_NR10 0x00
#define NR_NR11 0x02
#define NR_NR12 0x03
#define NR_NR13 0x04
#define NR_NR14 0x05
#define NR_NR21 0x08
#define NR_NR22 0x09
#define NR_NR23 0x0C
#define NR_NR24 0x0D
#define NR_NR30 0x10
#define NR_NR31 0x12
#define NR_NR32 0x13
#define NR_NR33 0x14
#define NR_NR34 0x15
#define NR_NR41 0x18
#define NR_NR42 0x19
#define NR_NR43 0x1C
#define NR_NR44 0x1D
#define NR_NR50 0x20
#define NR_NR51 0x21
#define NR_NR52 0x24
#define NR_BIAS 0x29

#define VISIT_CAP 16384U

static inline u16 ReadLe16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }

static inline u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline bool32 RomAddrToOff(u32 addr, size_t romSize, u32 *outOff)
{
    if (addr < ROM_BASE) {
        return FALSE;
    }
    u32 off = addr - ROM_BASE;
    if ((size_t)off >= romSize) {
        return FALSE;
    }
    *outOff = off;
    return TRUE;
}

static inline u32 UMul3232H32(u32 a, u32 b) { return (u32)(((u64)a * (u64)b) >> 32); }

static inline s32 FloorDivPow2(s32 a, s32 b) { return (a >= 0) ? (a / b) : ((a + 1 - b) / b); }

static const u8 kClockTable[49] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x1C, 0x1E, 0x20, 0x24, 0x28, 0x2A, 0x2C, 0x30, 0x34,
    0x36, 0x38, 0x3C, 0x40, 0x42, 0x44, 0x48, 0x4C, 0x4E, 0x50, 0x54, 0x58, 0x5A, 0x5C, 0x60,
};

static const u8 kScaleTable[180] = {
    0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7,
    0xD8, 0xD9, 0xDA, 0xDB, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xB0, 0xB1, 0xB2, 0xB3,
    0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xBB, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB,
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x8A, 0x8B, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x60, 0x61, 0x62, 0x63,
    0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B,
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3A, 0x3B, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x10, 0x11, 0x12, 0x13,
    0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,
};

static const u32 kFreqTable[12] = {
    2147483648U, 2275179671U, 2410468894U, 2553802834U, 2705659852U, 2866546760U,
    3037000500U, 3217589947U, 3408917802U, 3611622603U, 3826380858U, 4053909305U,
};

static const u16 kPcmSamplesPerVBlank[12] = {
    96, 132, 176, 224, 264, 304, 352, 448, 528, 608, 672, 704,
};

static const u8 kCgbScaleTable[132] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19,
    0x1A, 0x1B, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3A, 0x3B, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55,
    0x56, 0x57, 0x58, 0x59, 0x5A, 0x5B, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x70, 0x71, 0x72, 0x73,
    0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x90, 0x91,
    0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0x9B, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB,
};

static const s16 kCgbFreqTable[12] = {
    -2004, -1891, -1785, -1685, -1591, -1501, -1417, -1337, -1262, -1192, -1125, -1062,
};

static const u8 kNoiseTable[60] = {
    0xD7, 0xD6, 0xD5, 0xD4, 0xC7, 0xC6, 0xC5, 0xC4, 0xB7, 0xB6, 0xB5, 0xB4, 0xA7, 0xA6, 0xA5, 0xA4, 0x97, 0x96, 0x95, 0x94,
    0x87, 0x86, 0x85, 0x84, 0x77, 0x76, 0x75, 0x74, 0x67, 0x66, 0x65, 0x64, 0x57, 0x56, 0x55, 0x54, 0x47, 0x46, 0x45, 0x44,
    0x37, 0x36, 0x35, 0x34, 0x27, 0x26, 0x25, 0x24, 0x17, 0x16, 0x15, 0x14, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00,
};

static const u8 kCgb3Vol[16] = {
    0x00, 0x00, 0x60, 0x60, 0x60, 0x60, 0x40, 0x40, 0x40, 0x40, 0x80, 0x80, 0x80, 0x80, 0x20, 0x20,
};

static const s16 kPu[4][32] = {
    { 1, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1, -1 },
    { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1 },
};

typedef struct {
    float b0;
    float b1;
    float b2;
    float a1;
    float a2;
} OutputBiquad;

static bool8 sSharedTablesInit = FALSE;
static u32 sCgbFreqStepFixed[2048];
static float sCgbNoiseStepLut[256];
static float sFirCoeff[CGB_FIR_TAPS];
static float sGbaRcB;
static float sGbaRcA;
static OutputBiquad sGbaDacBq[GBA_LPF_BIQUADS];

static OutputBiquad MakeLowpassBiquad(double fc, double fs, double q)
{
    double w0 = 2.0 * 3.14159265358979323846 * fc / fs;
    double cw = cos(w0);
    double sw = sin(w0);
    double alpha = sw / (2.0 * q);
    double a0 = 1.0 + alpha;
    OutputBiquad bq;
    bq.b0 = (float)(((1.0 - cw) * 0.5) / a0);
    bq.b1 = (float)((1.0 - cw) / a0);
    bq.b2 = bq.b0;
    bq.a1 = (float)((-2.0 * cw) / a0);
    bq.a2 = (float)((1.0 - alpha) / a0);
    return bq;
}

void CExtractorSynth_Init(void)
{
    const float pi = 3.14159265358979f;
    float cutoff = 0.45f / (float)CGB_OVERSAMPLE;
    float sum = 0.0f;
    const double freqScale = ((double)C_EXTRACTOR_SAMPLE_RATE / 32.0) * (double)CGB_OVERSAMPLE;
    const double noiseScale = (double)C_EXTRACTOR_SAMPLE_RATE * (double)CGB_OVERSAMPLE;
    static const double kButterworthQ[GBA_LPF_BIQUADS] = {
        0.5176380902050415,
        0.7071067811865476,
        1.9318516525781366,
    };
    if (sSharedTablesInit) {
        return;
    }
    for (int i = 0; i < 2048; i++) {
        double step = (65536.0 / (double)(2048 - i)) / freqScale;
        /* Fixed-point 5.27: 32.0 maps to 2^32 so wrap-around is free u32 overflow. */
        sCgbFreqStepFixed[i] = (u32)(step * 134217728.0 + 0.5);
    }
    for (int val = 0; val < 256; val++) {
        int r = val & 7;
        int s = (val >> 4) & 15;
        double div = ((r == 0) ? 0.5 : (double)r) * (double)(1U << (s + 1));
        sCgbNoiseStepLut[val] = (float)((524288.0 / div) / noiseScale);
    }
    for (int i = 0; i < CGB_FIR_TAPS; i++) {
        float x = (float)i - (float)(CGB_FIR_TAPS - 1) / 2.0f;
        float sinc = (x == 0.0f) ? (2.0f * cutoff) : (sinf(2.0f * pi * cutoff * x) / (pi * x));
        float window = 0.42f - 0.5f * cosf(2.0f * pi * (float)i / (float)(CGB_FIR_TAPS - 1))
                       + 0.08f * cosf(4.0f * pi * (float)i / (float)(CGB_FIR_TAPS - 1));
        sFirCoeff[i] = sinc * window;
        sum += sFirCoeff[i];
    }
    for (int i = 0; i < CGB_FIR_TAPS; i++) {
        sFirCoeff[i] /= sum;
    }
    {
        double kRc = tan(3.14159265358979323846 * GBA_RC_CUTOFF_HZ / (double)C_EXTRACTOR_SAMPLE_RATE);
        sGbaRcB = (float)(kRc / (1.0 + kRc));
        sGbaRcA = (float)((kRc - 1.0) / (1.0 + kRc));
    }
    for (int s = 0; s < GBA_LPF_BIQUADS; s++) {
        sGbaDacBq[s] = MakeLowpassBiquad(GBA_DAC_CUTOFF_HZ, (double)C_EXTRACTOR_SAMPLE_RATE, kButterworthQ[s]);
    }
    sSharedTablesInit = TRUE;
}

typedef struct {
    u8 type;
    u8 drumKey;
    u8 cgbLength;
    u8 panSweep;
    u32 w1;
    u32 w2;
    u8 attack;
    u8 decay;
    u8 sustain;
    u8 release;
} SynthVoice;

typedef struct SynthChan SynthChan;
typedef struct SynthTrack SynthTrack;

struct SynthChan {
    u8 status;
    u8 type;
    u8 rightVol;
    u8 leftVol;
    /* shared note params */
    u8 attack, decay, sustain, release;
    u8 key, envelopeVol;
    u8 echoVol, echoLen;
    u8 gateTime, untransposedKey, velocity, priority;
    s8 rhythmPan;
    /* DS playback */
    u32 wavOff;
    u16 wavStatus;
    u32 wavFreq;
    u32 wavLoopStart;
    u32 wavSize;
    u32 curPos;
    u32 samplesLeft;
    u64 fw;
    u32 freq;
    /* CGB playback */
    u8 envelopeGoal, envelopeCtr, sustainGoal, nrx4, pan, panMask, cgbStatus, length, sweep;
    u32 cgbParam;
    u32 currentWaveOff;
    u32 cgbFreq;
    SynthTrack *track;
    SynthChan *prev;
    SynthChan *next;
};

struct SynthTrack {
    u8 status;
    u8 wait;
    u8 patternLevel;
    u8 repeatCount;
    u8 gateTime;
    u8 key;
    u8 velocity;
    u8 runningStatus;
    s8 keyShiftCalculated;
    u8 pitchCalculated;
    s8 keyShift;
    s8 keyShiftPublic;
    s8 tune;
    u8 pitchPublic;
    s8 bend;
    u8 bendRange;
    u8 volRightCalculated;
    u8 volLeftCalculated;
    u8 vol;
    u8 volPublic;
    s8 pan;
    s8 panPublic;
    s8 modCalculated;
    u8 modDepth;
    u8 modType;
    u8 lfoSpeed;
    u8 lfoSpeedCounter;
    u8 lfoDelay;
    u8 lfoDelayCounter;
    u8 priority;
    u8 echoVolume;
    u8 echoLength;
    SynthChan *chan;
    SynthVoice voicegroup;
    u32 cmdOff;
    u32 patternStack[3];
};

typedef struct {
    u32 key;
    u32 frame;
    bool8 used;
} VisitEntry;

typedef struct {
    const u8 *rom;
    size_t romSize;

    /* Player */
    u32 status;
    u8 trackCount;
    u8 priority;
    u32 vgOff;
    u32 clock;
    u16 tempoRawBPM;
    u16 tempoScale;
    u16 tempoInterval;
    u16 tempoCounter;
    u8 memAccArea[16];
    SynthTrack tracks[MAX_TRACKS];

    /* Mixer */
    u8 dmaCounter;
    u8 reverb;
    u8 numChans;
    u8 masterVol;
    u8 freqOption;
    u8 cgbCounter15;
    float pcmBuffer[PCM_DMA_BUF_SIZE * 2];
    SynthChan chans[MAX_DS_CHANS];
    SynthChan cgbChans[4];

    /* CGB APU */
    u8 nr[0x40];
    u16 ch1Freq;
    u8 ch1SweepCounter, ch1SweepCounterI, ch1SweepDir, ch1SweepShift;
    u8 cgbVol[4], cgbVolI[4], cgbLen[4], cgbLenI[4], cgbEnvCtr[4], cgbEnvCtrI[4];
    bool8 cgbLenOn[4], cgbEnvDir[4], cgbDAC[4];
    u32 soundChannelPos[4];
    float wavRam[32];
    u16 ch4LFSR[2];
    u32 apuFrame;
    u8 apuCycle;
    float cgbSubBuf[2][CGB_FIR_TAPS + SAMPLES_PER_FRAME * CGB_OVERSAMPLE];
    int cgbFirZeroCount;
    float sNoiseHoldPhase;
    u8 sNoiseHeldBit;
    u8 sNoiseBit;
    float ch4Samples;
    float cgbOut[SAMPLES_PER_FRAME * 2];

    /* AC-coupling 14 Hz DC-block HPF & GBA hardware output lowpass */
    float dcIn[2], dcOut[2], dcKeep;
    float lpfRcX[2], lpfRcY[2];
    float lpfBqZ1[GBA_LPF_BIQUADS][2], lpfBqZ2[GBA_LPF_BIQUADS][2];

    /* Loop tracking for track 0 */
    u32 currentFrame;
    VisitEntry *visits;
    bool32 loopDetected;
    u32 loopStartFrame;
    u32 loopEndFrame;
} SynthEngine;

static void VisitInsertFirst(SynthEngine *e, u32 off, u32 frame)
{
    u32 idx = (off * 2654435761U) & (VISIT_CAP - 1U);
    for (u32 step = 0; step < VISIT_CAP; step++) {
        VisitEntry *ent = &e->visits[idx];
        if (!ent->used) {
            ent->used = TRUE;
            ent->key = off;
            ent->frame = frame;
            return;
        }
        if (ent->key == off) {
            return; /* keep earliest visit frame */
        }
        idx = (idx + 1U) & (VISIT_CAP - 1U);
    }
}

static bool32 VisitFind(const SynthEngine *e, u32 off, u32 *outFrame)
{
    u32 idx = (off * 2654435761U) & (VISIT_CAP - 1U);
    for (u32 step = 0; step < VISIT_CAP; step++) {
        const VisitEntry *ent = &e->visits[idx];
        if (!ent->used) {
            return FALSE;
        }
        if (ent->key == off) {
            *outFrame = ent->frame;
            return TRUE;
        }
        idx = (idx + 1U) & (VISIT_CAP - 1U);
    }
    return FALSE;
}

static void LoadVoice(const u8 *rom, u32 vgEntryOff, SynthVoice *out)
{
    const u8 *p = rom + vgEntryOff;
    out->type = p[0];
    out->drumKey = p[1];
    out->cgbLength = p[2];
    out->panSweep = p[3];
    out->w1 = ReadLe32(p + 4);
    out->w2 = ReadLe32(p + 8);
    out->attack = p[8];
    out->decay = p[9];
    out->sustain = p[10];
    out->release = p[11];
}

static u32 MidiKeyToFreqRom(u32 wavFreq, u8 key, u8 fineAdjust)
{
    u32 val1, val2;
    u32 fineAdjustShifted = (u32)fineAdjust << 24;
    if (key > 178) {
        key = 178;
        fineAdjustShifted = 255U << 24;
    }
    val1 = kScaleTable[key];
    val1 = kFreqTable[val1 & 0xF] >> (val1 >> 4);
    val2 = kScaleTable[key + 1];
    val2 = kFreqTable[val2 & 0xF] >> (val2 >> 4);
    return UMul3232H32(wavFreq, val1 + UMul3232H32(val2 - val1, fineAdjustShifted));
}

static u32 SampledChannelFreq(const SynthEngine *e, const SynthChan *chan, s32 key, u8 fineAdjust)
{
    if (chan->type & TONEDATA_TYPE_FIX) {
        u32 option = e->freqOption;
        if (option >= 1 && option <= 12) {
            return (597275U * (u32)kPcmSamplesPerVBlank[option - 1] + 5000U) / 10000U;
        }
    }
    return MidiKeyToFreqRom(chan->wavFreq, (u8)key, fineAdjust);
}

static u32 MidiKeyToCgbFreq(u8 chanNum, u8 key, u8 fineAdjust)
{
    if (chanNum == 4) {
        if (key <= 20) {
            key = 0;
        } else {
            key -= 21;
            if (key > 59) {
                key = 59;
            }
        }
        return kNoiseTable[key];
    } else {
        s32 val1, val2;
        if (key <= 35) {
            fineAdjust = 0;
            key = 0;
        } else {
            key -= 36;
            if (key > 130) {
                key = 130;
                fineAdjust = 255;
            }
        }
        val1 = kCgbScaleTable[key];
        val1 = kCgbFreqTable[val1 & 0xF] >> (val1 >> 4);
        val2 = kCgbScaleTable[key + 1];
        val2 = kCgbFreqTable[val2 & 0xF] >> (val2 >> 4);
        return (u32)(val1 + (((s32)fineAdjust * (val2 - val1)) >> 8) + 2048);
    }
}

static void ClearChain(SynthChan *chan)
{
    SynthTrack *track = chan->track;
    SynthChan *next;
    SynthChan *prev;
    if (track == NULL) {
        return;
    }
    next = chan->next;
    prev = chan->prev;
    if (prev != NULL) {
        prev->next = next;
    } else {
        track->chan = next;
    }
    if (next != NULL) {
        next->prev = prev;
    }
    chan->track = NULL;
}

static void CgbSetSweep(SynthEngine *e, u8 sweep)
{
    e->ch1SweepDir = (sweep & 0x08) >> 3;
    e->ch1SweepCounter = e->ch1SweepCounterI = (sweep & 0x70) >> 4;
    e->ch1SweepShift = (sweep & 0x07);
}

static void CgbSetWavRam(SynthEngine *e)
{
    for (u8 i = 0; i < 16; i++) {
        u8 b = e->nr[0x30 + i];
        e->wavRam[i * 2] = (float)((b & 0xF0) >> 4) / 7.5f;
        e->wavRam[i * 2 + 1] = (float)(b & 0x0F) / 7.5f;
    }
}

static void CgbSetEnvelope(SynthEngine *e, u8 channel, u8 envelope)
{
    if (channel == 2) {
        switch (envelope & 0xE0) {
            case 0x00:
                e->cgbVol[2] = e->cgbVolI[2] = 0;
                break;
            case 0x20:
                e->cgbVol[2] = e->cgbVolI[2] = 4;
                break;
            case 0x40:
                e->cgbVol[2] = e->cgbVolI[2] = 2;
                break;
            case 0x60:
                e->cgbVol[2] = e->cgbVolI[2] = 1;
                break;
            case 0x80:
                e->cgbVol[2] = e->cgbVolI[2] = 3;
                break;
        }
    } else {
        e->cgbDAC[channel] = (envelope & 0xF8) > 0;
        e->cgbVol[channel] = e->cgbVolI[channel] = (envelope & 0xF0) >> 4;
        e->cgbEnvDir[channel] = (envelope & 0x08) >> 3;
        e->cgbEnvCtr[channel] = e->cgbEnvCtrI[channel] = (envelope & 0x07);
    }
}

static void CgbTriggerNote(SynthEngine *e, u8 channel)
{
    e->nr[NR_NR52] |= (u8)(1U << channel);
    e->cgbVol[channel] = e->cgbVolI[channel];
    e->cgbLen[channel] = e->cgbLenI[channel];
    if (channel != 2) {
        e->cgbEnvCtr[channel] = e->cgbEnvCtrI[channel];
    }
    if (channel == 3) {
        e->ch4LFSR[0] = 0x7FFF;
        e->ch4LFSR[1] = 0x7F;
    }
}

static void CgbOscOff(SynthEngine *e, u8 chanNum)
{
    switch (chanNum) {
        case 1:
            e->nr[NR_NR12] = 8;
            e->nr[NR_NR14] = 0x80;
            break;
        case 2:
            e->nr[NR_NR22] = 8;
            e->nr[NR_NR24] = 0x80;
            break;
        case 3:
            e->nr[NR_NR30] = 0;
            break;
        default:
            e->nr[NR_NR42] = 8;
            e->nr[NR_NR44] = 0x80;
            break;
    }
    CgbSetEnvelope(e, (u8)(chanNum - 1), 8);
    CgbTriggerNote(e, (u8)(chanNum - 1));
}

static void TrkVolPitSet(SynthTrack *track)
{
    if (track->status & MPT_FLG_VOLSET) {
        s32 x = ((u32)track->vol * (u32)track->volPublic) >> 5;
        s32 y;
        if (track->modType == 1) {
            x = (s32)(((u32)x * (u32)(track->modCalculated + 128)) >> 7);
        }
        y = 2 * track->pan + track->panPublic;
        if (track->modType == 2) {
            y += track->modCalculated;
        }
        if (y < -128) {
            y = -128;
        } else if (y > 127) {
            y = 127;
        }
        track->volRightCalculated = (u8)(((u32)(y + 128) * (u32)x) >> 8);
        track->volLeftCalculated = (u8)(((u32)(127 - y) * (u32)x) >> 8);
    }
    if (track->status & MPT_FLG_PITSET) {
        s32 bend = track->bend * track->bendRange;
        s32 x = (track->tune + bend) * 4 + (track->keyShift << 8) + (track->keyShiftPublic << 8) + track->pitchPublic;
        if (track->modType == 0) {
            x += 16 * track->modCalculated;
        }
        track->keyShiftCalculated = (s8)(x >> 8);
        track->pitchCalculated = (u8)x;
    }
    track->status &= ~(MPT_FLG_PITSET | MPT_FLG_VOLSET);
}

static void ChnVolSet(SynthChan *chan, const SynthTrack *track)
{
    s8 forcedPan = chan->rhythmPan;
    u32 rightVolume = (u32)(u8)(forcedPan + 128) * chan->velocity * track->volRightCalculated / 128U / 128U;
    u32 leftVolume = (u32)(u8)(127 - forcedPan) * chan->velocity * track->volLeftCalculated / 128U / 128U;
    chan->rightVol = (u8)((rightVolume > 0xFFU) ? 0xFFU : rightVolume);
    chan->leftVol = (u8)((leftVolume > 0xFFU) ? 0xFFU : leftVolume);
}

static void NoteLoopIfTrack0(SynthEngine *e, const SynthTrack *track, u32 targetOff)
{
    u32 startFrame;
    if (track != &e->tracks[0] || e->loopDetected) {
        return;
    }
    if (VisitFind(e, targetOff, &startFrame) && e->currentFrame > startFrame) {
        e->loopDetected = TRUE;
        e->loopStartFrame = startFrame;
        e->loopEndFrame = e->currentFrame;
    }
}

static void EventFine(SynthEngine *e, SynthTrack *track)
{
    for (SynthChan *chan = track->chan; chan != NULL; chan = chan->next) {
        if (chan->status & 0xC7) {
            chan->status |= 0x40;
        }
        ClearChain(chan);
    }
    track->status = 0;
    (void)e;
}

static bool32 ReadJumpTarget(const SynthEngine *e, u32 atOff, u32 *outTarget)
{
    if ((size_t)atOff + 4 > e->romSize) {
        return FALSE;
    }
    return RomAddrToOff(ReadLe32(e->rom + atOff), e->romSize, outTarget);
}

static void EventNote(SynthEngine *e, u8 clock, SynthTrack *track)
{
    s8 forcedPan = 0;
    SynthVoice vg;
    u8 key;
    u8 type;
    u16 priority;
    u8 cgbType;
    SynthChan *chan = NULL;

    track->gateTime = kClockTable[clock];
    if (e->rom[track->cmdOff] < 0x80) {
        track->key = e->rom[track->cmdOff++];
        if (e->rom[track->cmdOff] < 0x80) {
            track->velocity = e->rom[track->cmdOff++];
            if (e->rom[track->cmdOff] < 0x80) {
                track->gateTime = (u8)(track->gateTime + e->rom[track->cmdOff++]);
            }
        }
    }

    vg = track->voicegroup;
    key = track->key;
    type = vg.type;

    if (type & (TONEDATA_TYPE_RHY | TONEDATA_TYPE_SPL)) {
        u8 vgIdx = (type & TONEDATA_TYPE_SPL) ? e->rom[(vg.w2 - ROM_BASE) + track->key] : track->key;
        u32 subOff;
        if (!RomAddrToOff(vg.w1, e->romSize, &subOff)) {
            return;
        }
        subOff += (u32)vgIdx * 12U;
        if (subOff < VG_START || subOff + 12U > VG_END) {
            return;
        }
        LoadVoice(e->rom, subOff, &vg);
        if (vg.type & (TONEDATA_TYPE_RHY | TONEDATA_TYPE_SPL)) {
            return;
        }
        if (type & TONEDATA_TYPE_RHY) {
            if (vg.panSweep & 0x80) {
                forcedPan = (s8)(((s8)(vg.panSweep & 0x7F) - 0x40) * 2);
            }
            key = vg.drumKey;
        }
    }

    priority = (u16)(e->priority + track->priority);
    if (priority > 0xFFU) {
        priority = 0xFFU;
    }

    cgbType = vg.type & TONEDATA_TYPE_CGB;
    if (cgbType != 0) {
        chan = &e->cgbChans[cgbType - 1];
        if ((chan->status & SF_ON) && (chan->status & SF_STOP) == 0) {
            if (chan->priority > priority || (chan->priority == priority && chan->track < track)) {
                return;
            }
        }
    } else {
        u16 p = priority;
        SynthTrack *t = track;
        bool32 foundStopping = FALSE;
        for (u8 i = 0; i < e->numChans; i++) {
            SynthChan *c = &e->chans[i];
            if ((c->status & SF_ON) == 0) {
                chan = c;
                break;
            }
            if ((c->status & SF_STOP) && !foundStopping) {
                foundStopping = TRUE;
                p = c->priority;
                t = c->track;
                chan = c;
            } else if (((c->status & SF_STOP) && foundStopping) || (!(c->status & SF_STOP) && !foundStopping)) {
                if (c->priority < p) {
                    p = c->priority;
                    t = c->track;
                    chan = c;
                } else if (c->priority == p && c->track >= t) {
                    t = c->track;
                    chan = c;
                }
            }
        }
        if (chan != NULL && vg.w1 == 0) {
            return;
        }
    }

    if (chan == NULL) {
        return;
    }

    ClearChain(chan);
    chan->prev = NULL;
    chan->next = track->chan;
    if (track->chan != NULL) {
        track->chan->prev = chan;
    }
    track->chan = chan;
    chan->track = track;

    track->lfoDelayCounter = track->lfoDelay;
    if (track->lfoDelay != 0) {
        track->lfoSpeedCounter = 0;
        track->modCalculated = 0;
        track->status |= (track->modType == 0) ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
    }
    TrkVolPitSet(track);

    chan->gateTime = track->gateTime;
    chan->untransposedKey = track->key;
    chan->velocity = track->velocity;
    chan->priority = (u8)priority;
    chan->key = key;
    chan->rhythmPan = forcedPan;
    chan->type = vg.type;
    chan->attack = vg.attack;
    chan->decay = vg.decay;
    chan->sustain = vg.sustain;
    chan->release = vg.release;
    chan->echoVol = track->echoVolume;
    chan->echoLen = track->echoLength;
    ChnVolSet(chan, track);

    s16 transposedKey = (s16)chan->key + track->keyShiftCalculated;
    if (transposedKey < 0) {
        transposedKey = 0;
    }

    if (cgbType != 0) {
        chan->cgbParam = vg.w1;
        chan->length = vg.cgbLength;
        chan->sweep = (vg.panSweep & 0x80 || (vg.panSweep & 0x70) == 0) ? 8 : vg.panSweep;
        chan->cgbFreq = MidiKeyToCgbFreq(cgbType, (u8)transposedKey, track->pitchCalculated);
    } else {
        u32 wavOff = 0;
        if (!RomAddrToOff(vg.w1, e->romSize, &wavOff) || wavOff + 16U > e->romSize) {
            ClearChain(chan);
            chan->status = 0;
            return;
        }
        chan->wavOff = wavOff;
        chan->wavStatus = ReadLe16(e->rom + wavOff + 2);
        chan->wavFreq = ReadLe32(e->rom + wavOff + 4);
        chan->wavLoopStart = ReadLe32(e->rom + wavOff + 8);
        chan->wavSize = ReadLe32(e->rom + wavOff + 12);
        chan->freq = SampledChannelFreq(e, chan, transposedKey, track->pitchCalculated);
    }

    chan->status = SF_START;
    track->status &= ~0x0F;
}

static void ExecTrackCmd(SynthEngine *e, SynthTrack *track, u8 event)
{
    switch (event) {
        case 0xB1:
        case 0xB6:
        case 0xB7:
        case 0xB8:
        case 0xC6:
        case 0xC7:
        case 0xC9:
        case 0xCA:
        case 0xCB:
            EventFine(e, track);
            break;
        case 0xB2: {
            u32 target = 0;
            if (ReadJumpTarget(e, track->cmdOff, &target)) {
                NoteLoopIfTrack0(e, track, target);
                track->cmdOff = target;
            } else {
                EventFine(e, track);
            }
            break;
        }
        case 0xB3: {
            u32 target = 0;
            if (track->patternLevel < 3 && ReadJumpTarget(e, track->cmdOff, &target)) {
                track->patternStack[track->patternLevel++] = track->cmdOff + 4U;
                track->cmdOff = target;
            } else {
                EventFine(e, track);
            }
            break;
        }
        case 0xB4:
            if (track->patternLevel != 0) {
                track->cmdOff = track->patternStack[--track->patternLevel];
            }
            break;
        case 0xB5: {
            u8 count = e->rom[track->cmdOff];
            u32 target = 0;
            if (count == 0) {
                track->cmdOff++;
                if (ReadJumpTarget(e, track->cmdOff, &target)) {
                    NoteLoopIfTrack0(e, track, target);
                    track->cmdOff = target;
                } else {
                    EventFine(e, track);
                }
            } else {
                u8 rep = ++track->repeatCount;
                if (rep < e->rom[track->cmdOff++]) {
                    if (ReadJumpTarget(e, track->cmdOff, &target)) {
                        track->cmdOff = target;
                    } else {
                        EventFine(e, track);
                    }
                } else {
                    track->repeatCount = 0;
                    track->cmdOff += 4U;
                }
            }
            break;
        }
        case 0xB9: {
            u8 op = e->rom[track->cmdOff++];
            u8 addrIdx = e->rom[track->cmdOff++] & 0x0F;
            u8 data = e->rom[track->cmdOff++];
            u8 *addr = &e->memAccArea[addrIdx];
            bool32 cond = FALSE;
            switch (op) {
                case 0: *addr = data; return;
                case 1: *addr = (u8)(*addr + data); return;
                case 2: *addr = (u8)(*addr - data); return;
                case 3: *addr = e->memAccArea[data & 0x0F]; return;
                case 4: *addr = (u8)(*addr + e->memAccArea[data & 0x0F]); return;
                case 5: *addr = (u8)(*addr - e->memAccArea[data & 0x0F]); return;
                case 6: cond = (*addr == data); break;
                case 7: cond = (*addr != data); break;
                case 8: cond = (*addr > data); break;
                case 9: cond = (*addr >= data); break;
                case 10: cond = (*addr <= data); break;
                case 11: cond = (*addr < data); break;
                case 12: cond = (*addr == e->memAccArea[data & 0x0F]); break;
                case 13: cond = (*addr != e->memAccArea[data & 0x0F]); break;
                case 14: cond = (*addr > e->memAccArea[data & 0x0F]); break;
                case 15: cond = (*addr >= e->memAccArea[data & 0x0F]); break;
                case 16: cond = (*addr <= e->memAccArea[data & 0x0F]); break;
                case 17: cond = (*addr < e->memAccArea[data & 0x0F]); break;
                default: return;
            }
            if (cond) {
                u32 target = 0;
                if (ReadJumpTarget(e, track->cmdOff, &target)) {
                    NoteLoopIfTrack0(e, track, target);
                    track->cmdOff = target;
                } else {
                    EventFine(e, track);
                }
            } else {
                track->cmdOff += 4U;
            }
            break;
        }
        case 0xBA:
            track->priority = e->rom[track->cmdOff++];
            break;
        case 0xBB: {
            u16 bpm = (u16)e->rom[track->cmdOff++] * 2U;
            e->tempoRawBPM = bpm;
            e->tempoInterval = (u16)((bpm * e->tempoScale) / 256U);
            break;
        }
        case 0xBC:
            track->keyShift = (s8)e->rom[track->cmdOff++];
            track->status |= 0x0C;
            break;
        case 0xBD: {
            u8 voice = e->rom[track->cmdOff++];
            u32 entryOff = e->vgOff + (u32)voice * 12U;
            if (entryOff + 12U <= VG_END) {
                LoadVoice(e->rom, entryOff, &track->voicegroup);
            }
            break;
        }
        case 0xBE:
            track->vol = e->rom[track->cmdOff++];
            track->status |= 0x03;
            break;
        case 0xBF:
            track->pan = (s8)((s32)e->rom[track->cmdOff++] - 0x40);
            track->status |= 0x03;
            break;
        case 0xC0:
            track->bend = (s8)((s32)e->rom[track->cmdOff++] - 0x40);
            track->status |= 0x0C;
            break;
        case 0xC1:
            track->bendRange = e->rom[track->cmdOff++];
            track->status |= 0x0C;
            break;
        case 0xC2:
            track->lfoSpeed = e->rom[track->cmdOff++];
            if (track->lfoSpeed == 0) {
                track->lfoSpeedCounter = 0;
                track->modCalculated = 0;
                track->status |= (track->modType == 0) ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
            }
            break;
        case 0xC3:
            track->lfoDelay = e->rom[track->cmdOff++];
            break;
        case 0xC4:
            track->modDepth = e->rom[track->cmdOff++];
            if (track->modDepth == 0) {
                track->lfoSpeedCounter = 0;
                track->modCalculated = 0;
                track->status |= (track->modType == 0) ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
            }
            break;
        case 0xC5: {
            u8 t = e->rom[track->cmdOff++];
            if (t != track->modType) {
                track->modType = t;
                track->status |= 0x0F;
            }
            break;
        }
        case 0xC8:
            track->tune = (s8)((s32)e->rom[track->cmdOff++] - 0x40);
            track->status |= 0x0C;
            break;
        case 0xCC: {
            u8 regOff = e->rom[track->cmdOff++];
            u8 val = e->rom[track->cmdOff++];
            if (regOff < sizeof(e->nr)) {
                e->nr[regOff] = val;
            }
            break;
        }
        case 0xCD: {
            u8 sub = e->rom[track->cmdOff++];
            switch (sub) {
                case 1:
                    track->voicegroup.w1 = ReadLe32(e->rom + track->cmdOff);
                    track->cmdOff += 4U;
                    break;
                case 2:
                    track->voicegroup.type = e->rom[track->cmdOff++];
                    break;
                case 4:
                    track->voicegroup.attack = e->rom[track->cmdOff++];
                    break;
                case 5:
                    track->voicegroup.decay = e->rom[track->cmdOff++];
                    break;
                case 6:
                    track->voicegroup.sustain = e->rom[track->cmdOff++];
                    break;
                case 7:
                    track->voicegroup.release = e->rom[track->cmdOff++];
                    break;
                case 8:
                    track->echoVolume = e->rom[track->cmdOff++];
                    break;
                case 9:
                    track->echoLength = e->rom[track->cmdOff++];
                    break;
                case 10:
                    track->voicegroup.cgbLength = e->rom[track->cmdOff++];
                    break;
                case 11:
                    track->voicegroup.panSweep = e->rom[track->cmdOff++];
                    break;
                default:
                    EventFine(e, track);
                    break;
            }
            break;
        }
        case 0xCE: {
            u8 key = e->rom[track->cmdOff];
            if (key < 0x80) {
                track->key = key;
                track->cmdOff++;
            } else {
                key = track->key;
            }
            for (SynthChan *chan = track->chan; chan != NULL; chan = chan->next) {
                if ((chan->status & 0x83) && (chan->status & 0x40) == 0 && chan->untransposedKey == key) {
                    chan->status |= 0x40;
                    break;
                }
            }
            break;
        }
        default:
            EventFine(e, track);
            break;
    }
}

static void StepPlayer(SynthEngine *e)
{
    if (e->status & PLAYER_PAUSED) {
        return;
    }
    e->tempoCounter = (u16)(e->tempoCounter + e->tempoInterval);
    while (e->tempoCounter >= 150) {
        u32 trackBits = 0;
        for (u32 i = 0; i < e->trackCount; i++) {
            SynthTrack *track = &e->tracks[i];
            SynthChan *chan;
            if ((track->status & MPT_FLG_EXIST) == 0) {
                continue;
            }
            trackBits |= (1U << i);

            chan = track->chan;
            while (chan != NULL) {
                if ((chan->status & SF_ON) == 0) {
                    ClearChain(chan);
                } else if (chan->gateTime != 0 && --chan->gateTime == 0) {
                    chan->status |= SF_STOP;
                }
                chan = chan->next;
            }

            if (track->status & MPT_FLG_START) {
                u32 savedCmdOff = track->cmdOff;
                memset(track, 0, sizeof(*track));
                track->cmdOff = savedCmdOff;
                track->status = MPT_FLG_EXIST;
                track->bendRange = 2;
                track->volPublic = 64;
                track->lfoSpeed = 22;
                track->voicegroup.type = 1;
            }

            while (track->wait == 0) {
                u8 event;
                if (i == 0 && !e->loopDetected && track->cmdOff >= TRACKS_START && track->cmdOff < SOUND_END) {
                    VisitInsertFirst(e, track->cmdOff, e->currentFrame);
                }
                if ((size_t)track->cmdOff >= e->romSize) {
                    EventFine(e, track);
                    break;
                }
                event = e->rom[track->cmdOff];
                if (event < 0x80) {
                    event = track->runningStatus;
                } else {
                    track->cmdOff++;
                    if (event >= 0xBD) {
                        track->runningStatus = event;
                    }
                }
                if (event >= 0xCF) {
                    EventNote(e, (u8)(event - 0xCF), track);
                } else if (event >= 0xB1) {
                    ExecTrackCmd(e, track, event);
                    if (track->status == 0) {
                        goto nextTrack;
                    }
                } else {
                    track->wait = kClockTable[event - 0x80];
                }
            }

            track->wait--;

            if (track->lfoSpeed != 0 && track->modDepth != 0) {
                s8 r;
                if (track->lfoDelayCounter != 0) {
                    track->lfoDelayCounter--;
                    goto nextTrack;
                }
                track->lfoSpeedCounter = (u8)(track->lfoSpeedCounter + track->lfoSpeed);
                if (track->lfoSpeedCounter >= 0x40U && track->lfoSpeedCounter < 0xC0U) {
                    r = (s8)(128 - (s32)track->lfoSpeedCounter);
                } else if (track->lfoSpeedCounter >= 0xC0U) {
                    r = (s8)((s32)track->lfoSpeedCounter - 256);
                } else {
                    r = (s8)track->lfoSpeedCounter;
                }
                r = (s8)FloorDivPow2((s32)track->modDepth * (s32)r, 64);
                if (r != track->modCalculated) {
                    track->modCalculated = r;
                    track->status |= (track->modType == 0) ? MPT_FLG_PITCHG : MPT_FLG_VOLCHG;
                }
            }

        nextTrack:;
        }

        e->clock++;
        if (trackBits == 0) {
            e->status = PLAYER_PAUSED;
            return;
        }
        e->status = trackBits;
        e->tempoCounter = (u16)(e->tempoCounter - 150U);
    }

    for (u32 i = 0; i < e->trackCount; i++) {
        SynthTrack *track = &e->tracks[i];
        if ((track->status & MPT_FLG_EXIST) == 0 || (track->status & 0x0F) == 0) {
            continue;
        }
        TrkVolPitSet(track);
        for (SynthChan *chan = track->chan; chan != NULL; chan = chan->next) {
            u8 cgbType;
            if ((chan->status & 0xC7) == 0) {
                ClearChain(chan);
                continue;
            }
            cgbType = chan->type & TONEDATA_TYPE_CGB;
            if (track->status & MPT_FLG_VOLCHG) {
                ChnVolSet(chan, track);
                if (cgbType != 0) {
                    chan->cgbStatus |= 1;
                }
            }
            if (track->status & MPT_FLG_PITCHG) {
                s32 key = (s32)chan->key + track->keyShiftCalculated;
                if (key < 0) {
                    key = 0;
                }
                if (cgbType != 0) {
                    chan->cgbFreq = MidiKeyToCgbFreq(cgbType, (u8)key, track->pitchCalculated);
                    chan->cgbStatus |= 0x02;
                } else {
                    chan->freq = SampledChannelFreq(e, chan, key, track->pitchCalculated);
                }
            }
        }
        track->status &= ~0x0F;
    }
}

static int CgbPan(SynthChan *chan)
{
    u32 rightVol = chan->rightVol;
    u32 leftVol = chan->leftVol;
    if (rightVol >= leftVol) {
        if (rightVol / 2 >= leftVol) {
            chan->pan = 0x0F;
            return 1;
        }
    } else {
        if (leftVol / 2 >= rightVol) {
            chan->pan = 0xF0;
            return 1;
        }
    }
    return 0;
}

static void CgbModVol(SynthChan *chan)
{
    if (!CgbPan(chan)) {
        chan->pan = 0xFF;
    }
    chan->envelopeGoal = (u8)(((u32)chan->rightVol + (u32)chan->leftVol) / 16U);
    if (chan->envelopeGoal > 15) {
        chan->envelopeGoal = 15;
    }
    chan->sustainGoal = (u8)((chan->envelopeGoal * chan->sustain + 15U) >> 4);
    chan->pan &= chan->panMask;
}

static void StepCgbSound(SynthEngine *e)
{
    if (e->cgbCounter15) {
        e->cgbCounter15--;
    } else {
        e->cgbCounter15 = 14;
    }

    for (u8 ch = 1; ch <= 4; ch++) {
        SynthChan *chan = &e->cgbChans[ch - 1];
        u8 nrx0Idx, nrx1Idx, nrx2Idx, nrx3Idx, nrx4Idx;
        u8 prevC15;
        s32 envStepDir;

        if (!(chan->status & SF_ON)) {
            continue;
        }
        switch (ch) {
            case 1: nrx0Idx = NR_NR10; nrx1Idx = NR_NR11; nrx2Idx = NR_NR12; nrx3Idx = NR_NR13; nrx4Idx = NR_NR14; break;
            case 2: nrx0Idx = 0x06;    nrx1Idx = NR_NR21; nrx2Idx = NR_NR22; nrx3Idx = NR_NR23; nrx4Idx = NR_NR24; break;
            case 3: nrx0Idx = NR_NR30; nrx1Idx = NR_NR31; nrx2Idx = NR_NR32; nrx3Idx = NR_NR33; nrx4Idx = NR_NR34; break;
            default: nrx0Idx = 0x16;   nrx1Idx = NR_NR41; nrx2Idx = NR_NR42; nrx3Idx = NR_NR43; nrx4Idx = NR_NR44; break;
        }

        prevC15 = e->cgbCounter15;
        envStepDir = e->nr[nrx2Idx];

        if (chan->status & SF_START) {
            if (!(chan->status & SF_STOP)) {
                chan->status = SF_ENV_ATTACK;
                chan->cgbStatus = 0x03;
                CgbModVol(chan);
                switch (ch) {
                    case 1:
                        e->nr[nrx0Idx] = chan->sweep;
                        CgbSetSweep(e, chan->sweep);
                        /* fallthrough */
                    case 2:
                        e->nr[nrx1Idx] = (u8)(((chan->cgbParam & 0x03U) << 6) + chan->length);
                        envStepDir = chan->attack + 0x08;
                        chan->nrx4 = chan->length ? 0x40 : 0x00;
                        break;
                    case 3: {
                        u32 waveOff = 0;
                        if (RomAddrToOff(chan->cgbParam, e->romSize, &waveOff) && waveOff != chan->currentWaveOff
                            && waveOff + 16U <= e->romSize) {
                            e->nr[nrx0Idx] = 0x40;
                            memcpy(&e->nr[0x30], e->rom + waveOff, 16);
                            chan->currentWaveOff = waveOff;
                            CgbSetWavRam(e);
                        }
                        e->nr[nrx0Idx] = 0;
                        e->nr[nrx1Idx] = chan->length;
                        chan->nrx4 = chan->length ? 0xC0 : 0x80;
                        break;
                    }
                    default:
                        e->nr[nrx1Idx] = chan->length;
                        e->nr[nrx3Idx] = (u8)(chan->cgbParam << 3);
                        envStepDir = chan->attack + 0x08;
                        chan->nrx4 = chan->length ? 0x40 : 0x00;
                        break;
                }
                e->cgbLen[ch - 1] = e->cgbLenI[ch - 1] = chan->length;
                chan->envelopeCtr = chan->attack;
                if ((s8)chan->attack != 0) {
                    chan->envelopeVol = 0;
                    goto env_step_complete;
                } else {
                    goto env_decay_start;
                }
            } else {
                goto osc_off;
            }
        } else if (chan->status & SF_IEC) {
            chan->echoLen--;
            if ((s8)chan->echoLen <= 0) {
            osc_off:
                CgbOscOff(e, ch);
                chan->status = 0;
                goto chan_complete;
            }
            goto env_complete;
        } else if ((chan->status & SF_STOP) && (chan->status & SF_ENV)) {
            chan->status &= ~SF_ENV;
            chan->envelopeCtr = chan->release;
            if ((s8)chan->release != 0) {
                chan->cgbStatus |= 0x01;
                if (ch != 3) {
                    envStepDir = chan->release;
                }
                goto env_step_complete;
            } else {
                goto env_pseudoecho_start;
            }
        } else {
        env_step_repeat:
            if (chan->envelopeCtr == 0) {
                if (ch == 3) {
                    chan->cgbStatus |= 0x01;
                }
                CgbModVol(chan);
                if ((chan->status & SF_ENV) == SF_ENV_RELEASE) {
                    chan->envelopeVol--;
                    if ((s8)chan->envelopeVol <= 0) {
                    env_pseudoecho_start:
                        chan->envelopeVol = (u8)(((chan->envelopeGoal * chan->echoVol) + 0xFF) >> 8);
                        if (chan->envelopeVol) {
                            chan->status |= SF_IEC;
                            chan->cgbStatus |= 0x01;
                            if (ch != 3) {
                                envStepDir = 0x08;
                            }
                            goto env_complete;
                        } else {
                            goto osc_off;
                        }
                    } else {
                        chan->envelopeCtr = chan->release;
                    }
                } else if ((chan->status & SF_ENV) == SF_ENV_SUSTAIN) {
                env_sustain:
                    chan->envelopeVol = chan->sustainGoal;
                    chan->envelopeCtr = 7;
                } else if ((chan->status & SF_ENV) == SF_ENV_DECAY) {
                    s8 envV, susG;
                    chan->envelopeVol--;
                    envV = (s8)chan->envelopeVol;
                    susG = (s8)chan->sustainGoal;
                    if (envV <= susG) {
                    env_sustain_start:
                        if (chan->sustain == 0) {
                            chan->status &= ~SF_ENV;
                            goto env_pseudoecho_start;
                        } else {
                            chan->status--;
                            chan->cgbStatus |= 0x01;
                            if (ch != 3) {
                                envStepDir = 0x08;
                            }
                            goto env_sustain;
                        }
                    } else {
                        chan->envelopeCtr = chan->decay;
                    }
                } else {
                    chan->envelopeVol++;
                    if (chan->envelopeVol >= chan->envelopeGoal) {
                    env_decay_start:
                        chan->status--;
                        chan->envelopeCtr = chan->decay;
                        if (chan->envelopeCtr != 0) {
                            chan->cgbStatus |= 0x01;
                            chan->envelopeVol = chan->envelopeGoal;
                            if (ch != 3) {
                                envStepDir = chan->decay;
                            }
                        } else {
                            goto env_sustain_start;
                        }
                    } else {
                        chan->envelopeCtr = chan->attack;
                    }
                }
            }
        }

    env_step_complete:
        chan->envelopeCtr--;
        if (prevC15 == 0) {
            prevC15--;
            goto env_step_repeat;
        }

    env_complete:
        if (chan->cgbStatus & 0x02) {
            if (ch < 4 && (chan->type & TONEDATA_TYPE_FIX)) {
                u8 dacPwm = e->nr[NR_BIAS];
                if (dacPwm < 0x40) {
                    chan->cgbFreq = (chan->cgbFreq + 2U) & 0x7FCU;
                } else if (dacPwm < 0x80) {
                    chan->cgbFreq = (chan->cgbFreq + 1U) & 0x7FEU;
                }
            }
            if (ch != 4) {
                e->nr[nrx3Idx] = (u8)chan->cgbFreq;
            } else {
                e->nr[nrx3Idx] = (u8)((e->nr[nrx3Idx] & 0x08) | chan->cgbFreq);
            }
            chan->nrx4 = (u8)((chan->nrx4 & 0xC0) + ((chan->cgbFreq >> 8) & 0xFF));
            e->nr[nrx4Idx] = chan->nrx4;
        }

        if (chan->cgbStatus & 0x01) {
            e->nr[NR_NR51] = (u8)((e->nr[NR_NR51] & ~chan->panMask) | chan->pan);
            if (ch == 3) {
                e->nr[nrx2Idx] = kCgb3Vol[chan->envelopeVol & 0x0F];
                if (chan->nrx4 & 0x80) {
                    e->nr[nrx0Idx] = 0x80;
                    e->nr[nrx4Idx] = chan->nrx4;
                    chan->nrx4 &= 0x7F;
                }
            } else {
                e->nr[nrx2Idx] = (u8)((envStepDir & 0x0F) + (chan->envelopeVol << 4));
                e->nr[nrx4Idx] = (u8)(chan->nrx4 | 0x80);
            }
            CgbSetEnvelope(e, (u8)(ch - 1), e->nr[nrx2Idx]);
            e->cgbLenOn[ch - 1] = ((e->nr[nrx4Idx] & 0x40) != 0) ? TRUE : FALSE;
            CgbTriggerNote(e, (u8)(ch - 1));
        }

    chan_complete:
        chan->cgbStatus = 0;
    }
}

static bool32 TickEnvelope(SynthChan *chan)
{
    u8 status = chan->status;
    u8 env = 0;
    if ((status & 0xC7) == 0) {
        return FALSE;
    }
    if ((status & 0x80) == 0) {
        env = chan->envelopeVol;
        if (status & 4) {
            if (--chan->echoVol <= 0) {
                chan->status = 0;
                return FALSE;
            }
            return TRUE;
        } else if (status & 0x40) {
            chan->envelopeVol = (u8)(env * chan->release / 256U);
            if (chan->envelopeVol > chan->echoVol) {
                return TRUE;
            } else if (chan->echoVol == 0) {
                chan->status = 0;
                return FALSE;
            } else {
                chan->status |= 4;
                return TRUE;
            }
        }
        switch (status & 3) {
            case 2: {
                u8 sustain = chan->sustain;
                chan->envelopeVol = (u8)(env * chan->decay / 256U);
                if (chan->envelopeVol <= sustain && sustain == 0) {
                    if (chan->echoVol == 0) {
                        chan->status = 0;
                        return FALSE;
                    } else {
                        chan->status |= 4;
                        return TRUE;
                    }
                } else if (chan->envelopeVol <= sustain) {
                    chan->envelopeVol = sustain;
                    --chan->status;
                }
                break;
            }
            case 3:
            attack: {
                u16 newEnv = (u16)env + chan->attack;
                if (newEnv > 0xFFU) {
                    chan->envelopeVol = 0xFF;
                    --chan->status;
                } else {
                    chan->envelopeVol = (u8)newEnv;
                }
                break;
            }
            default:
                break;
        }
        return TRUE;
    } else if (status & 0x40) {
        chan->status = 0;
        return FALSE;
    } else {
        chan->status = 3;
        chan->curPos = 0;
        chan->samplesLeft = chan->wavSize;
        chan->fw = 0;
        chan->envelopeVol = 0;
        if ((chan->wavStatus >> 8) & 0xC0) {
            chan->status |= 0x10;
        }
        goto attack;
    }
}

static void MixDsChannel(const SynthEngine *e, SynthChan *chan, float *pcmBuffer)
{
    u32 v = (u32)chan->envelopeVol * ((u32)e->masterVol + 1U) / 16U;
    s32 envR = (s32)(chan->rightVol * v / 256U);
    s32 envL = (s32)(chan->leftVol * v / 256U);
    float scaleL = (float)envL * (1.0f / 32768.0f);
    float scaleR = (float)envR * (1.0f / 32768.0f);
    s32 loopLen = 0;
    s32 samplesLeft = (s32)chan->samplesLeft;
    u32 pos = chan->curPos;
    const s8 *wavData = (const s8 *)(e->rom + chan->wavOff + 16U);

    if (chan->wavSize == 0) {
        chan->status = 0;
        return;
    }
    if (chan->status & 0x10) {
        loopLen = (s32)(chan->wavSize - chan->wavLoopStart);
    }

    if (chan->type & TONEDATA_TYPE_CGB) {
        for (u32 i = 0; i < DS_FRAME_SAMPLES; i++, pcmBuffer += 2) {
            float c = (float)wavData[pos++];
            pcmBuffer[0] += c * scaleL;
            pcmBuffer[1] += c * scaleR;
            if (--samplesLeft == 0) {
                samplesLeft = loopLen;
                if (loopLen != 0) {
                    pos = chan->wavLoopStart;
                } else {
                    chan->status = 0;
                    return;
                }
            }
        }
        chan->samplesLeft = (u32)samplesLeft;
        chan->curPos = pos;
    } else {
        /* Authentic GBA DirectSound 10512 Hz DMA mixing (176 samples/frame), ZOH-held to 48 kHz in SynthFrame. */
        u64 finePos = chan->fw;
        u64 stepPerOut = (((u64)chan->freq << 32) + (DS_MIX_RATE / 2U)) / DS_MIX_RATE;
        s16 b = wavData[pos];
        float valL = (float)b * scaleL;
        float valR = (float)b * scaleR;
        bool32 silent = (envL == 0 && envR == 0);
        pos++;
        if (silent) {
            for (u32 i = 0; i < DS_FRAME_SAMPLES; i++) {
                u32 coarse;
                finePos += stepPerOut;
                coarse = (u32)(finePos >> 32);
                if (coarse != 0) {
                    finePos &= 0xFFFFFFFFULL;
                    samplesLeft -= (s32)coarse;
                    if (samplesLeft <= 0) {
                        if (loopLen != 0) {
                            u32 intoLoop = (u32)(-samplesLeft);
                            samplesLeft += loopLen;
                            while (samplesLeft <= 0) {
                                intoLoop -= (u32)loopLen;
                                samplesLeft += loopLen;
                            }
                            pos = chan->wavLoopStart + intoLoop + 1U;
                        } else {
                            chan->status = 0;
                            return;
                        }
                    } else {
                        pos += coarse;
                    }
                }
            }
        } else {
            for (u32 i = 0; i < DS_FRAME_SAMPLES; i++, pcmBuffer += 2) {
                u32 coarse;
                pcmBuffer[0] += valL;
                pcmBuffer[1] += valR;
                finePos += stepPerOut;
                coarse = (u32)(finePos >> 32);
                if (coarse != 0) {
                    finePos &= 0xFFFFFFFFULL;
                    samplesLeft -= (s32)coarse;
                    if (samplesLeft <= 0) {
                        if (loopLen != 0) {
                            u32 intoLoop = (u32)(-samplesLeft);
                            samplesLeft += loopLen;
                            while (samplesLeft <= 0) {
                                intoLoop -= (u32)loopLen;
                                samplesLeft += loopLen;
                            }
                            pos = chan->wavLoopStart + intoLoop;
                            b = wavData[pos];
                            pos++;
                            valL = (float)b * scaleL;
                            valR = (float)b * scaleR;
                        } else {
                            chan->status = 0;
                            return;
                        }
                    } else {
                        pos += coarse - 1U;
                        b = wavData[pos];
                        pos++;
                        valL = (float)b * scaleL;
                        valR = (float)b * scaleR;
                    }
                }
            }
        }
        chan->fw = finePos;
        chan->samplesLeft = (u32)samplesLeft;
        chan->curPos = pos - 1U;
    }
}

static void StepCgbApuTick(SynthEngine *e)
{
    e->apuCycle++;

    if ((e->apuCycle & 1) == 0) {
        for (u8 ch = 0; ch < 4; ch++) {
            if (e->cgbLen[ch]) {
                if (--e->cgbLen[ch] == 0 && e->cgbLenOn[ch]) {
                    e->nr[NR_NR52] &= (u8)(0xFF ^ (1U << ch));
                }
            }
        }
    }

    if ((e->apuCycle & 7) == 7) {
        for (u8 ch = 0; ch < 4; ch++) {
            if (ch == 2) {
                continue;
            }
            if (e->cgbEnvCtr[ch]) {
                if (--e->cgbEnvCtr[ch] == 0) {
                    if (e->cgbVol[ch] && !e->cgbEnvDir[ch]) {
                        e->cgbVol[ch]--;
                        e->cgbEnvCtr[ch] = e->cgbEnvCtrI[ch];
                    } else if (e->cgbVol[ch] < 0x0F && e->cgbEnvDir[ch]) {
                        e->cgbVol[ch]++;
                        e->cgbEnvCtr[ch] = e->cgbEnvCtrI[ch];
                    }
                }
            }
        }
    }

    if ((e->apuCycle & 3) == 2) {
        if (e->ch1SweepCounterI && e->ch1SweepShift) {
            if (--e->ch1SweepCounter == 0) {
                e->ch1Freq = (u16)(e->nr[NR_NR13] | ((e->nr[NR_NR14] & 0x07) << 8));
                if (e->ch1SweepDir) {
                    e->ch1Freq = (u16)(e->ch1Freq - (e->ch1Freq >> e->ch1SweepShift));
                    if (e->ch1Freq & 0xF800) {
                        e->ch1Freq = 0;
                    }
                } else {
                    e->ch1Freq = (u16)(e->ch1Freq + (e->ch1Freq >> e->ch1SweepShift));
                    if (e->ch1Freq & 0xF800) {
                        e->ch1Freq = 0;
                        e->cgbEnvCtr[0] = 0;
                        e->cgbVol[0] = 0;
                    }
                }
                e->nr[NR_NR13] = (u8)(e->ch1Freq & 0xFF);
                e->nr[NR_NR14] = (u8)((e->nr[NR_NR14] & 0xF8) + ((e->ch1Freq >> 8) & 0x07));
                e->ch1SweepCounter = e->ch1SweepCounterI;
            }
        }
    }
}

static bool32 StepCgbAudioGenerate(SynthEngine *e)
{
    const s16 *pu1 = kPu[(e->nr[NR_NR11] >> 6) & 3];
    const s16 *pu2 = kPu[(e->nr[NR_NR21] >> 6) & 3];
    const u8 nr51 = e->nr[NR_NR51];
    const bool32 master = (e->nr[NR_NR52] & 0x80) != 0;
    const bool32 lfsrMode = ((e->nr[NR_NR43] & 0x08) == 8);
    const u16 lfsrMask = lfsrMode ? 0x60U : 0x6000U;
    const float noiseStep = sCgbNoiseStepLut[e->nr[NR_NR43]];
    const float noiseHoldStep = CGB_NOISE_HOLD_RATE / (float)C_EXTRACTOR_SAMPLE_RATE / (float)CGB_OVERSAMPLE;
    u32 idx0 = (u32)(e->nr[NR_NR13] | ((e->nr[NR_NR14] & 0x07) << 8));
    u32 idx1 = (u32)(e->nr[NR_NR23] | ((e->nr[NR_NR24] & 0x07) << 8));
    u32 idx2 = (u32)(e->nr[NR_NR33] | ((e->nr[NR_NR34] & 0x07) << 8));
    u32 stepPos0 = sCgbFreqStepFixed[idx0];
    u32 stepPos1 = sCgbFreqStepFixed[idx1];
    u32 stepPos2 = sCgbFreqStepFixed[idx2];
    bool32 on0 = master && e->cgbDAC[0] && (e->nr[NR_NR52] & 0x01) && (nr51 & 0x11)
                 && (e->cgbVol[0] > 0 || (e->cgbEnvDir[0] && e->cgbEnvCtr[0] > 0));
    bool32 on1 = master && e->cgbDAC[1] && (e->nr[NR_NR52] & 0x02) && (nr51 & 0x22)
                 && (e->cgbVol[1] > 0 || (e->cgbEnvDir[1] && e->cgbEnvCtr[1] > 0));
    bool32 on2 = master && (e->nr[NR_NR30] & 0x80) && (e->nr[NR_NR52] & 0x04) && (nr51 & 0x44) && (e->cgbVol[2] > 0);
    bool32 on3 = master && e->cgbDAC[3] && (e->nr[NR_NR52] & 0x08) && (nr51 & 0x88)
                 && (e->cgbVol[3] > 0 || (e->cgbEnvDir[3] && e->cgbEnvCtr[3] > 0));
    float v0L, v0R, v1L, v1R, v2L, v2R, v3L, v3R;
    float *outBuf = e->cgbOut;
    float *subBufL = e->cgbSubBuf[0];
    float *subBufR = e->cgbSubBuf[1];

    /* Fast path: all 4 CGB channels silent and FIR tail already flushed to zero.
     * APU ticks cannot make a zero-volume non-rising channel audible. */
    if (!on0 && !on1 && !on2 && !on3 && e->cgbFirZeroCount >= CGB_FIR_TAPS) {
        u32 totalTicks = e->apuFrame + SAMPLES_PER_FRAME * 512U;
        u32 steps = totalTicks / C_EXTRACTOR_SAMPLE_RATE;
        e->apuFrame = totalTicks - steps * C_EXTRACTOR_SAMPLE_RATE;
        for (u32 s = 0; s < steps; s++) {
            StepCgbApuTick(e);
        }
        e->soundChannelPos[0] += stepPos0 * (SAMPLES_PER_FRAME * CGB_OVERSAMPLE);
        e->soundChannelPos[1] += stepPos1 * (SAMPLES_PER_FRAME * CGB_OVERSAMPLE);
        e->soundChannelPos[2] += stepPos2 * (SAMPLES_PER_FRAME * CGB_OVERSAMPLE);
        return TRUE;
    }

    v0L = (nr51 & 0x10) ? ((float)e->cgbVol[0] * (2.0f / 15.0f)) : 0.0f;
    v0R = (nr51 & 0x01) ? ((float)e->cgbVol[0] * (2.0f / 15.0f)) : 0.0f;
    v1L = (nr51 & 0x20) ? ((float)e->cgbVol[1] * (2.0f / 15.0f)) : 0.0f;
    v1R = (nr51 & 0x02) ? ((float)e->cgbVol[1] * (2.0f / 15.0f)) : 0.0f;
    v2L = (nr51 & 0x40) ? ((float)e->cgbVol[2] * 0.25f) : 0.0f;
    v2R = (nr51 & 0x04) ? ((float)e->cgbVol[2] * 0.25f) : 0.0f;
    v3L = (nr51 & 0x80) ? ((float)e->cgbVol[3] * (2.0f / 15.0f)) : 0.0f;
    v3R = (nr51 & 0x08) ? ((float)e->cgbVol[3] * (2.0f / 15.0f)) : 0.0f;

    for (u32 i = 0; i < SAMPLES_PER_FRAME; i++, outBuf += 2) {
        float *dstSubL = &subBufL[CGB_FIR_TAPS + i * CGB_OVERSAMPLE];
        float *dstSubR = &subBufR[CGB_FIR_TAPS + i * CGB_OVERSAMPLE];

        e->apuFrame += 512U;
        if (e->apuFrame >= C_EXTRACTOR_SAMPLE_RATE) {
            e->apuFrame -= C_EXTRACTOR_SAMPLE_RATE;
            StepCgbApuTick(e);
            idx0 = (u32)(e->nr[NR_NR13] | ((e->nr[NR_NR14] & 0x07) << 8));
            stepPos0 = sCgbFreqStepFixed[idx0];
            on0 = master && e->cgbDAC[0] && (e->nr[NR_NR52] & 0x01) && (nr51 & 0x11)
                  && (e->cgbVol[0] > 0 || (e->cgbEnvDir[0] && e->cgbEnvCtr[0] > 0));
            on1 = master && e->cgbDAC[1] && (e->nr[NR_NR52] & 0x02) && (nr51 & 0x22)
                  && (e->cgbVol[1] > 0 || (e->cgbEnvDir[1] && e->cgbEnvCtr[1] > 0));
            on2 = master && (e->nr[NR_NR30] & 0x80) && (e->nr[NR_NR52] & 0x04) && (nr51 & 0x44) && (e->cgbVol[2] > 0);
            on3 = master && e->cgbDAC[3] && (e->nr[NR_NR52] & 0x08) && (nr51 & 0x88)
                  && (e->cgbVol[3] > 0 || (e->cgbEnvDir[3] && e->cgbEnvCtr[3] > 0));
            v0L = (nr51 & 0x10) ? ((float)e->cgbVol[0] * (2.0f / 15.0f)) : 0.0f;
            v0R = (nr51 & 0x01) ? ((float)e->cgbVol[0] * (2.0f / 15.0f)) : 0.0f;
            v1L = (nr51 & 0x20) ? ((float)e->cgbVol[1] * (2.0f / 15.0f)) : 0.0f;
            v1R = (nr51 & 0x02) ? ((float)e->cgbVol[1] * (2.0f / 15.0f)) : 0.0f;
            v3L = (nr51 & 0x80) ? ((float)e->cgbVol[3] * (2.0f / 15.0f)) : 0.0f;
            v3R = (nr51 & 0x08) ? ((float)e->cgbVol[3] * (2.0f / 15.0f)) : 0.0f;
        }

        if (!on0 && !on1 && !on2 && !on3) {
            e->soundChannelPos[0] += stepPos0 * CGB_OVERSAMPLE;
            e->soundChannelPos[1] += stepPos1 * CGB_OVERSAMPLE;
            e->soundChannelPos[2] += stepPos2 * CGB_OVERSAMPLE;

            for (int sub = 0; sub < CGB_OVERSAMPLE; sub++) {
                dstSubL[sub] = 0.0f;
                dstSubR[sub] = 0.0f;
            }
            if (e->cgbFirZeroCount >= CGB_FIR_TAPS) {
                outBuf[0] = 0.0f;
                outBuf[1] = 0.0f;
                continue;
            }
            e->cgbFirZeroCount += CGB_OVERSAMPLE;
        } else {
            u32 pos0 = e->soundChannelPos[0];
            u32 pos1 = e->soundChannelPos[1];
            u32 pos2 = e->soundChannelPos[2];

            e->cgbFirZeroCount = 0;

            if (!on0) {
                pos0 += stepPos0 * CGB_OVERSAMPLE;
            }
            if (!on1) {
                pos1 += stepPos1 * CGB_OVERSAMPLE;
            }
            if (!on2) {
                pos2 += stepPos2 * CGB_OVERSAMPLE;
            }

            for (int sub = 0; sub < CGB_OVERSAMPLE; sub++) {
                float subL = 0.0f;
                float subR = 0.0f;

                if (on0) {
                    pos0 += stepPos0;
                    if (pu1[pos0 >> 27] > 0) {
                        subL += v0L;
                        subR += v0R;
                    }
                }
                if (on1) {
                    pos1 += stepPos1;
                    if (pu2[pos1 >> 27] > 0) {
                        subL += v1L;
                        subR += v1R;
                    }
                }
                if (on2) {
                    pos2 += stepPos2;
                    {
                        float w = e->wavRam[pos2 >> 27];
                        subL += w * v2L;
                        subR += w * v2R;
                    }
                }
                if (on3) {
                    e->ch4Samples += noiseStep;
                    while (e->ch4Samples >= 1.0f) {
                        u16 *lfsr = &e->ch4LFSR[lfsrMode ? 1 : 0];
                        e->sNoiseBit = (u8)(*lfsr & 1U);
                        *lfsr >>= 1;
                        if (e->sNoiseBit) {
                            *lfsr ^= lfsrMask;
                        }
                        e->ch4Samples -= 1.0f;
                    }
                    e->sNoiseHoldPhase += noiseHoldStep;
                    if (e->sNoiseHoldPhase >= 1.0f) {
                        e->sNoiseHoldPhase -= 1.0f;
                        e->sNoiseHeldBit = e->sNoiseBit;
                    }
                    if (e->sNoiseHeldBit) {
                        subL += v3L;
                        subR += v3R;
                    }
                }
                dstSubL[sub] = subL;
                dstSubR[sub] = subR;
            }

            e->soundChannelPos[0] = pos0;
            e->soundChannelPos[1] = pos1;
            e->soundChannelPos[2] = pos2;
        }

        {
            const float *hL = &subBufL[(i + 1U) * CGB_OVERSAMPLE];
            const float *hR = &subBufR[(i + 1U) * CGB_OVERSAMPLE];
            float l0 = 0.0f, l1 = 0.0f, l2 = 0.0f, l3 = 0.0f;
            float r0 = 0.0f, r1 = 0.0f, r2 = 0.0f, r3 = 0.0f;
            for (int tap = 0; tap < CGB_FIR_TAPS; tap += 4) {
                float c0 = sFirCoeff[tap + 0];
                float c1 = sFirCoeff[tap + 1];
                float c2 = sFirCoeff[tap + 2];
                float c3 = sFirCoeff[tap + 3];
                l0 += hL[tap + 0] * c0;
                l1 += hL[tap + 1] * c1;
                l2 += hL[tap + 2] * c2;
                l3 += hL[tap + 3] * c3;
                r0 += hR[tap + 0] * c0;
                r1 += hR[tap + 1] * c1;
                r2 += hR[tap + 2] * c2;
                r3 += hR[tap + 3] * c3;
            }
            outBuf[0] = ((l0 + l1) + (l2 + l3)) * 0.25f;
            outBuf[1] = ((r0 + r1) + (r2 + r3)) * 0.25f;
        }
    }

    memcpy(&subBufL[0], &subBufL[SAMPLES_PER_FRAME * CGB_OVERSAMPLE], CGB_FIR_TAPS * sizeof(float));
    memcpy(&subBufR[0], &subBufR[SAMPLES_PER_FRAME * CGB_OVERSAMPLE], CGB_FIR_TAPS * sizeof(float));
    return FALSE;
}

static inline float ApplyGbaOutputFilter(SynthEngine *e, int ch, float x)
{
    float rcY = sGbaRcB * (x + e->lpfRcX[ch]) - sGbaRcA * e->lpfRcY[ch];
    float y;
    e->lpfRcX[ch] = x;
    e->lpfRcY[ch] = (rcY > -1e-12f && rcY < 1e-12f) ? 0.0f : rcY;
    y = e->lpfRcY[ch];
    for (int s = 0; s < GBA_LPF_BIQUADS; s++) {
        const OutputBiquad *bq = &sGbaDacBq[s];
        float out = bq->b0 * y + e->lpfBqZ1[s][ch];
        e->lpfBqZ1[s][ch] = bq->b1 * y - bq->a1 * out + e->lpfBqZ2[s][ch];
        e->lpfBqZ2[s][ch] = bq->b2 * y - bq->a2 * out;
        y = (out > -1e-12f && out < 1e-12f) ? 0.0f : out;
    }
    return y;
}

static inline float ClampDsSample(float x)
{
    if (x > 1.0f) {
        return 1.0f;
    }
    if (x < -1.0f) {
        return -1.0f;
    }
    return x;
}

static void SynthFrame(SynthEngine *e, float *outStereo)
{
    u8 dmaCounter = e->dmaCounter;
    float *pcmBuffer = e->pcmBuffer;
    bool32 cgbSilent;

    StepPlayer(e);
    StepCgbSound(e);

    if (dmaCounter > 1) {
        pcmBuffer += DS_FRAME_SAMPLES * (FRAMES_PER_DMA - (u32)(dmaCounter - 1)) * 2U;
    }

    if (e->reverb) {
        float *tmp1 = pcmBuffer;
        float *tmp2 = (dmaCounter == 2) ? e->pcmBuffer : (pcmBuffer + DS_FRAME_SAMPLES * 2U);
        float revScale = (float)e->reverb * (1.0f / 512.0f);
        for (u32 i = 0; i < DS_FRAME_SAMPLES; i++) {
            float s = (tmp1[0] + tmp1[1] + tmp2[0] + tmp2[1]) * revScale;
            tmp1[0] = tmp1[1] = s;
            tmp1 += 2;
            tmp2 += 2;
        }
    } else {
        memset(pcmBuffer, 0, DS_FRAME_SAMPLES * 2U * sizeof(float));
    }

    for (u8 i = 0; i < e->numChans; i++) {
        SynthChan *chan = &e->chans[i];
        if (TickEnvelope(chan)) {
            MixDsChannel(e, chan, pcmBuffer);
        }
    }

    cgbSilent = StepCgbAudioGenerate(e);

    {
        float dcInL = e->dcIn[0];
        float dcInR = e->dcIn[1];
        float dcOutL = e->dcOut[0];
        float dcOutR = e->dcOut[1];
        const float dcKeep = e->dcKeep;

        if (cgbSilent) {
            for (u32 i = 0; i < SAMPLES_PER_FRAME; i++) {
                u32 d = (i * DS_FRAME_SAMPLES) / SAMPLES_PER_FRAME;
                float inL = ClampDsSample(pcmBuffer[d * 2U]) * MASTER_VOL_REDUCE;
                float inR = ClampDsSample(pcmBuffer[d * 2U + 1U]) * MASTER_VOL_REDUCE;
                float outL = dcKeep * (dcOutL + inL - dcInL);
                float outR = dcKeep * (dcOutR + inR - dcInR);
                dcInL = inL;
                dcInR = inR;
                dcOutL = (outL > -1e-12f && outL < 1e-12f) ? 0.0f : outL;
                dcOutR = (outR > -1e-12f && outR < 1e-12f) ? 0.0f : outR;
                outStereo[i * 2U] = ApplyGbaOutputFilter(e, 0, dcOutL);
                outStereo[i * 2U + 1U] = ApplyGbaOutputFilter(e, 1, dcOutR);
            }
        } else {
            const float *cgb = e->cgbOut;
            for (u32 i = 0; i < SAMPLES_PER_FRAME; i++) {
                u32 d = (i * DS_FRAME_SAMPLES) / SAMPLES_PER_FRAME;
                float dsL = ClampDsSample(pcmBuffer[d * 2U]);
                float dsR = ClampDsSample(pcmBuffer[d * 2U + 1U]);
                float inL = (dsL + cgb[i * 2U]) * MASTER_VOL_REDUCE;
                float inR = (dsR + cgb[i * 2U + 1U]) * MASTER_VOL_REDUCE;
                float outL = dcKeep * (dcOutL + inL - dcInL);
                float outR = dcKeep * (dcOutR + inR - dcInR);
                dcInL = inL;
                dcInR = inR;
                dcOutL = (outL > -1e-12f && outL < 1e-12f) ? 0.0f : outL;
                dcOutR = (outR > -1e-12f && outR < 1e-12f) ? 0.0f : outR;
                outStereo[i * 2U] = ApplyGbaOutputFilter(e, 0, dcOutL);
                outStereo[i * 2U + 1U] = ApplyGbaOutputFilter(e, 1, dcOutR);
            }
        }
        e->dcIn[0] = dcInL;
        e->dcIn[1] = dcInR;
        e->dcOut[0] = dcOutL;
        e->dcOut[1] = dcOutR;
    }

    if ((s8)(--e->dmaCounter) <= 0) {
        e->dmaCounter = FRAMES_PER_DMA;
    }
}

static u32 FindPhaseAlignedLoopEnd(const float *pcm, u32 totalFrames, u32 loopStart, u32 loopEnd)
{
    const u32 win = 32U;
    const s32 searchRadius = 800;
    s32 minEnd = (s32)loopEnd - searchRadius;
    s32 maxEnd = (s32)loopEnd + searchRadius;
    u32 bestEnd = loopEnd;
    double bestCost = 1e30;

    if (minEnd < (s32)loopStart + 64) {
        minEnd = (s32)loopStart + 64;
    }
    if (totalFrames <= win + 1U) {
        return loopEnd;
    }
    if (maxEnd > (s32)(totalFrames - win - 1U)) {
        maxEnd = (s32)(totalFrames - win - 1U);
    }
    if (minEnd > maxEnd) {
        return loopEnd;
    }

    for (s32 le = minEnd; le <= maxEnd; le++) {
        double dl = (double)pcm[(size_t)(le - 1) * 2U] - (double)pcm[(size_t)loopStart * 2U];
        double dr = (double)pcm[(size_t)(le - 1) * 2U + 1U] - (double)pcm[(size_t)loopStart * 2U + 1U];
        double el = (double)pcm[(size_t)le * 2U] - (double)pcm[(size_t)loopStart * 2U];
        double er = (double)pcm[(size_t)le * 2U + 1U] - (double)pcm[(size_t)loopStart * 2U + 1U];
        double err = 4.0 * (dl * dl + dr * dr) + 4.0 * (el * el + er * er);
        double dist = (double)(le - (s32)loopEnd);

        for (u32 k = 0; k < win; k++) {
            double wl = (double)pcm[((size_t)le + k) * 2U] - (double)pcm[((size_t)loopStart + k) * 2U];
            double wr = (double)pcm[((size_t)le + k) * 2U + 1U] - (double)pcm[((size_t)loopStart + k) * 2U + 1U];
            err += (wl * wl + wr * wr) * (1.0 / (double)win);
        }
        if (loopStart >= win) {
            for (u32 k = 1U; k <= win; k++) {
                double wl = (double)pcm[((size_t)le - k) * 2U] - (double)pcm[((size_t)loopStart - k) * 2U];
                double wr = (double)pcm[((size_t)le - k) * 2U + 1U] - (double)pcm[((size_t)loopStart - k) * 2U + 1U];
                err += (wl * wl + wr * wr) * (0.5 / (double)win);
            }
        }
        err += 1e-10 * dist * dist;
        if (err < bestCost) {
            bestCost = err;
            bestEnd = (u32)le;
        }
    }
    return bestEnd;
}

static bool32 AllChannelsSilent(const SynthEngine *e)
{
    for (u8 i = 0; i < e->numChans; i++) {
        if ((e->chans[i].status & 0xC7) != 0) {
            return FALSE;
        }
    }
    for (u8 ch = 0; ch < 4; ch++) {
        if ((e->cgbChans[ch].status & SF_ON) != 0) {
            return FALSE;
        }
    }
    return TRUE;
}

bool32 CExtractorSynth_RenderCue(const u8 *rom, size_t romSize, u16 songId, CExtractorRenderedCue *out)
{
    u32 songEntryOff, hdrPtr, hdrOff, vgPtr, vgOff;
    u8 trackCount, reverb;
    SynthEngine *e;
    float *pcm = NULL;
    u32 capFrames = 0;
    u32 frameCount = 0;
    u32 tailRemaining = 0;
    bool32 tailStarted = FALSE;
    u32 silentTailFrames = 0;

    if (rom == NULL || out == NULL || songId >= C_EXTRACTOR_NUM_SONGS) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    CExtractorSynth_Init();

    songEntryOff = SONG_TABLE_START + (u32)songId * 8U;
    if ((size_t)songEntryOff + 8U > romSize) {
        return FALSE;
    }
    hdrPtr = ReadLe32(rom + songEntryOff);
    out->player = (u8)(ReadLe16(rom + songEntryOff + 4) & 3U);
    if (!RomAddrToOff(hdrPtr, romSize, &hdrOff) || (size_t)hdrOff + 8U > romSize) {
        return FALSE;
    }

    trackCount = rom[hdrOff];
    if (trackCount == 0) {
        out->active = FALSE;
        return TRUE;
    }
    if (trackCount > MAX_TRACKS) {
        trackCount = MAX_TRACKS;
    }

    vgPtr = ReadLe32(rom + hdrOff + 4U);
    if (!RomAddrToOff(vgPtr, romSize, &vgOff) || vgOff < VG_START || vgOff >= VG_END) {
        return FALSE;
    }

    e = (SynthEngine *)calloc(1, sizeof(SynthEngine));
    if (e == NULL) {
        return FALSE;
    }
    e->visits = (VisitEntry *)calloc(VISIT_CAP, sizeof(VisitEntry));
    if (e->visits == NULL) {
        free(e);
        return FALSE;
    }

    e->rom = rom;
    e->romSize = romSize;
    e->masterVol = 10;
    e->freqOption = 3;
    e->numChans = 6;
    e->dmaCounter = 0;
    e->dcKeep = expf(-44100.0f / (512.0f * 48000.0f));

    /* Cgb init */
    e->soundChannelPos[1] = 1U << 27;
    e->cgbFirZeroCount = CGB_FIR_TAPS;
    e->ch4LFSR[0] = 0x7FFF;
    e->ch4LFSR[1] = 0x7F;
    e->nr[NR_NR52] = 0x8F;
    e->nr[NR_NR50] = 0x77;
    e->nr[NR_BIAS] = 0x40;
    e->nr[NR_NR12] = 0x08;
    e->nr[NR_NR22] = 0x08;
    e->nr[NR_NR42] = 0x08;
    e->nr[NR_NR14] = 0x80;
    e->nr[NR_NR24] = 0x80;
    e->nr[NR_NR44] = 0x80;
    for (u8 c = 0; c < 4; c++) {
        CgbSetEnvelope(e, c, 8);
        CgbTriggerNote(e, c);
        e->cgbChans[c].type = (u8)(c + 1);
        e->cgbChans[c].panMask = (u8)(0x11U << c);
    }

    /* MPlayStart */
    e->trackCount = trackCount;
    e->vgOff = vgOff;
    e->priority = rom[hdrOff + 2U];
    e->tempoRawBPM = 150;
    e->tempoScale = 0x100;
    e->tempoInterval = 150;
    e->tempoCounter = 0;
    e->status = 0;
    reverb = rom[hdrOff + 3U];
    if (reverb & 0x80) {
        e->reverb = reverb & 0x7F;
    }
    for (u8 t = 0; t < trackCount; t++) {
        u32 tPtr = ReadLe32(rom + hdrOff + 8U + (u32)t * 4U);
        u32 tOff = 0;
        if (!RomAddrToOff(tPtr, romSize, &tOff) || tOff < TRACKS_START || tOff >= SOUND_END) {
            free(e->visits);
            free(e);
            return FALSE;
        }
        e->tracks[t].status = MPT_FLG_EXIST | MPT_FLG_START;
        e->tracks[t].cmdOff = tOff;
    }

    capFrames = 256U;
    pcm = (float *)malloc((size_t)capFrames * SAMPLES_PER_FRAME * 2U * sizeof(float));
    if (pcm == NULL) {
        free(e->visits);
        free(e);
        return FALSE;
    }

    for (;;) {
        float *dst;
        bool32 frameQuiet = TRUE;
        if (frameCount >= capFrames) {
            u32 newCap = capFrames * 2U;
            float *grown = (float *)realloc(pcm, (size_t)newCap * SAMPLES_PER_FRAME * 2U * sizeof(float));
            if (grown == NULL) {
                free(pcm);
                free(e->visits);
                free(e);
                return FALSE;
            }
            pcm = grown;
            capFrames = newCap;
        }

        e->currentFrame = frameCount;
        dst = pcm + (size_t)frameCount * SAMPLES_PER_FRAME * 2U;
        SynthFrame(e, dst);
        frameCount++;

        if (e->loopDetected) {
            if (!tailStarted) {
                tailStarted = TRUE;
                tailRemaining = LOOP_TAIL_FRAMES;
            } else if (tailRemaining > 0) {
                tailRemaining--;
            }
            if (tailRemaining == 0) {
                break;
            }
        } else {
            if ((e->status & PLAYER_PAUSED) && AllChannelsSilent(e)) {
                for (u32 k = 0; k < SAMPLES_PER_FRAME * 2U; k++) {
                    if (fabsf(dst[k]) > 1e-5f) {
                        frameQuiet = FALSE;
                        break;
                    }
                }
                if (e->reverb == 0) {
                    if (frameQuiet) {
                        break;
                    }
                    silentTailFrames = 0;
                } else {
                    if (frameQuiet) {
                        silentTailFrames++;
                    } else {
                        silentTailFrames = 0;
                    }
                    if (silentTailFrames >= FRAMES_PER_DMA) {
                        break;
                    }
                }
            }
            if ((e->status & PLAYER_PAUSED) && frameCount >= MAX_ONESHOT_FRAMES) {
                break;
            }
        }

        if (!e->loopDetected && frameCount >= MAX_LOOP_FRAMES) {
            break;
        }
    }

    out->active = TRUE;
    out->pcm = pcm;
    out->totalFrames = frameCount * SAMPLES_PER_FRAME;
    if (e->loopDetected) {
        out->loops = TRUE;
        out->loopStartSamples = e->loopStartFrame * SAMPLES_PER_FRAME;
        out->loopEndSamples = FindPhaseAlignedLoopEnd(pcm, out->totalFrames, out->loopStartSamples,
                                                      e->loopEndFrame * SAMPLES_PER_FRAME);
    } else {
        /* Trim trailing near-zero silence while preserving initial onset cleanly. */
        u32 lastNonZero = 0;
        for (u32 s = out->totalFrames; s > 0; s--) {
            float l = pcm[(size_t)(s - 1U) * 2U];
            float r = pcm[(size_t)(s - 1U) * 2U + 1U];
            if (fabsf(l) > 1e-5f || fabsf(r) > 1e-5f) {
                lastNonZero = s;
                break;
            }
        }
        out->totalFrames = (lastNonZero > 0) ? lastNonZero : 1U;
    }

    free(e->visits);
    free(e);
    return TRUE;
}
