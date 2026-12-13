#include <math.h>
#include "global.h"
#include "platform/shared/audio/cgb_audio.h"
#include "platform/shared/audio/cgb_tables.h"

static struct AudioCGB gb;
static float soundChannelPos[4];
static const s16 *PU1Table;
static const s16 *PU2Table;
static u32 apuFrame;
static u8 apuCycle;
static u32 sampleRate;

// Oversampling of the four channels (see the sound generation loop).
#define CGB_OVERSAMPLE 8
#define CGB_FIR_TAPS   96
static float sFirCoeff[CGB_FIR_TAPS];
static float sFirHistory[2][CGB_FIR_TAPS];
static int sFirPos;
// Rate at which the noise bit is read and held (see the sound generation loop).
#ifndef CGB_NOISE_HOLD_RATE
#define CGB_NOISE_HOLD_RATE 65536
#endif
// Per channel: 0 playing, 1 fading out (then held), 2 held silent, 3 fading back in.
static u8 sHold[4];
static float sNoiseHoldPhase;
static float sNoiseHeld = 0.0f;
static u8 sNoiseBit; // output of the last shift register step

// Low-pass for the step down to the output rate: windowed sinc, cut-off at 0.45 of the output rate.
static void cgb_fir_init(void)
{
    const float pi = 3.14159265358979f;
    float cutoff = 0.45f / CGB_OVERSAMPLE; // in cycles per oversampled sample
    float sum = 0;
    for (int i = 0; i < CGB_FIR_TAPS; i++) {
        float x = i - (CGB_FIR_TAPS - 1) / 2.0f;
        float sinc = (x == 0) ? 2 * cutoff : sinf(2 * pi * cutoff * x) / (pi * x);
        float window = 0.42f - 0.5f * cosf(2 * pi * i / (CGB_FIR_TAPS - 1)) + 0.08f * cosf(4 * pi * i / (CGB_FIR_TAPS - 1));
        sFirCoeff[i] = sinc * window;
        sum += sFirCoeff[i];
    }
    for (int i = 0; i < CGB_FIR_TAPS; i++) {
        sFirCoeff[i] /= sum;
        sFirHistory[0][i] = 0;
        sFirHistory[1][i] = 0;
    }
    sFirPos = 0;
}
static u16 lfsrMax[2];
float ch4Samples;

void cgb_audio_init(u32 rate)
{
    gb.ch1Freq = 0;
    gb.ch1SweepCounter = 0;
    gb.ch1SweepCounterI = 0;
    gb.ch1SweepDir = 0;
    gb.ch1SweepShift = 0;
    for (u8 ch = 0; ch < 4; ch++) {
        gb.Vol[ch] = 0;
        gb.VolI[ch] = 0;
        gb.Len[ch] = 0;
        gb.LenI[ch] = 0;
        gb.LenOn[ch] = 0;
        gb.EnvCounter[ch] = 0;
        gb.EnvCounterI[ch] = 0;
        gb.EnvDir[ch] = 0;
        gb.DAC[ch] = 0;
        soundChannelPos[ch] = 0;
    }
    soundChannelPos[1] = 1;
    PU1Table = PU0;
    PU2Table = PU0;
    sampleRate = rate;
    cgb_fir_init();
    gb.ch4LFSR[0] = 0x7FFF;
    gb.ch4LFSR[1] = 0x7F;
    lfsrMax[0] = 0x6000;
    lfsrMax[1] = 0x60;
    sNoiseBit = 0;
    ch4Samples = 0.0f;
}

void cgb_set_sweep(u8 sweep)
{
    gb.ch1SweepDir = (sweep & 0x08) >> 3;
    gb.ch1SweepCounter = gb.ch1SweepCounterI = (sweep & 0x70) >> 4;
    gb.ch1SweepShift = (sweep & 0x07);
}

void cgb_set_wavram()
{
    for (u8 wavi = 0; wavi < 0x10; wavi++) {
        // One-sided, like the hardware: a nibble is a level from 0 up, not a swing around zero.
        gb.WAVRAM[(wavi << 1)] = (((*(REG_ADDR_WAVE_RAM0 + wavi)) & 0xF0) >> 4) / 7.5f;
        gb.WAVRAM[(wavi << 1) + 1] = (((*(REG_ADDR_WAVE_RAM0 + wavi)) & 0x0F)) / 7.5f;
    }
}

void cgb_set_hold(u8 channel, bool8 hold, bool8 fade)
{
    if (hold) {
        if (sHold[channel] == 0 || sHold[channel] == 3) {
            sHold[channel] = 1;
        }
    } else if (sHold[channel] == 2 && fade) {
        sHold[channel] = 3;
    } else {
        sHold[channel] = 0;
    }
}

void cgb_toggle_length(u8 channel, bool8 state) { gb.LenOn[channel] = state; }

void cgb_set_length(u8 channel, u8 length) { gb.Len[channel] = gb.LenI[channel] = length; }

void cgb_set_envelope(u8 channel, u8 envelope)
{
    if (channel == 2) {
        switch ((envelope & 0xE0)) {
            case 0x00: // mute
                gb.Vol[2] = gb.VolI[2] = 0;
                break;
            case 0x20: // full
                gb.Vol[2] = gb.VolI[2] = 4;
                break;
            case 0x40: // half
                gb.Vol[2] = gb.VolI[2] = 2;
                break;
            case 0x60: // quarter
                gb.Vol[2] = gb.VolI[2] = 1;
                break;
            case 0x80: // 3 quarters
                gb.Vol[2] = gb.VolI[2] = 3;
                break;
        }
    } else {
        gb.DAC[channel] = (envelope & 0xF8) > 0;
        gb.Vol[channel] = gb.VolI[channel] = (envelope & 0xF0) >> 4;
        gb.EnvDir[channel] = (envelope & 0x08) >> 3;
        gb.EnvCounter[channel] = gb.EnvCounterI[channel] = (envelope & 0x07);
    }
}

void cgb_trigger_note(u8 channel)
{
    gb.Vol[channel] = gb.VolI[channel];
    gb.Len[channel] = gb.LenI[channel];
    if (channel != 2)
        gb.EnvCounter[channel] = gb.EnvCounterI[channel];
    if (channel == 3) {
        // A trigger sets every bit of the shift register, so a note always starts at the same
        // point of the noise sequence: a run of 15 (or 7) high steps. (This used to start from a
        // single set bit, the sparse end of the same sequence, so slow noise began as a few thin
        // clicks where the original has one long pulse.)
        gb.ch4LFSR[0] = 0x7FFF;
        gb.ch4LFSR[1] = 0x7F;
    }
}

// Gain of a channel over the next frame from the sound buses (mod_audio.c); 1 and 1 by default.
static float sBusGainFrom[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
static float sBusGainTo[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

void cgb_set_gain(u32 channel, float from, float to)
{
    sBusGainFrom[channel] = from;
    sBusGainTo[channel] = to;
}

void cgb_audio_generate(u16 samplesPerFrame)
{
    float *outBuffer = gb.outBuffer;
    switch (REG_NR11 & 0xC0) {
        case 0x00:
            PU1Table = PU0;
            break;
        case 0x40:
            PU1Table = PU1;
            break;
        case 0x80:
            PU1Table = PU2;
            break;
        case 0xC0:
            PU1Table = PU3;
            break;
    }

    switch (REG_NR21 & 0xC0) {
        case 0x00:
            PU2Table = PU0;
            break;
        case 0x40:
            PU2Table = PU1;
            break;
        case 0x80:
            PU2Table = PU2;
            break;
        case 0xC0:
            PU2Table = PU3;
            break;
    }

    // Gain of each channel over this frame: 1 unless the channel is being held (see cgb_set_hold).
    float gain[4], gainStep[4];
    bool8 clocked[4];
    for (u8 ch = 0; ch < 4; ch++) {
        float from = ((sHold[ch] == 0 || sHold[ch] == 1) ? 1.0f : 0.0f) * sBusGainFrom[ch];
        float to = ((sHold[ch] == 0 || sHold[ch] == 3) ? 1.0f : 0.0f) * sBusGainTo[ch];
        gain[ch] = from;
        gainStep[ch] = (to - from) / samplesPerFrame;
        clocked[ch] = (sHold[ch] == 0 || sHold[ch] == 3);
        if (sHold[ch] == 1) {
            sHold[ch] = 2;
        } else if (sHold[ch] == 3) {
            sHold[ch] = 0;
        }
    }

    for (u16 i = 0; i < samplesPerFrame; i++, outBuffer += 2) {
        apuFrame += 512;
        if (apuFrame >= sampleRate) {
            apuFrame -= sampleRate;
            apuCycle++;

            if ((apuCycle & 1) == 0) { // Length
                for (u8 ch = 0; ch < 4; ch++) {
                    if (gb.Len[ch] && clocked[ch]) {
                        if (--gb.Len[ch] == 0 && gb.LenOn[ch]) {
                            REG_NR52 &= (0xFF ^ (1 << ch));
                        }
                    }
                }
            }

            if ((apuCycle & 7) == 7) { // Envelope
                for (u8 ch = 0; ch < 4; ch++) {
                    if (ch == 2)
                        continue; // Skip wave channel
                    if (gb.EnvCounter[ch] && clocked[ch]) {
                        if (--gb.EnvCounter[ch] == 0) {
                            if (gb.Vol[ch] && !gb.EnvDir[ch]) {
                                gb.Vol[ch]--;
                                gb.EnvCounter[ch] = gb.EnvCounterI[ch];
                            } else if (gb.Vol[ch] < 0x0F && gb.EnvDir[ch]) {
                                gb.Vol[ch]++;
                                gb.EnvCounter[ch] = gb.EnvCounterI[ch];
                            }
                        }
                    }
                }
            }

            if ((apuCycle & 3) == 2) { // Sweep
                if (gb.ch1SweepCounterI && gb.ch1SweepShift && clocked[0]) {
                    if (--gb.ch1SweepCounter == 0) {
                        gb.ch1Freq = REG_SOUND1CNT_X & 0x7FF;
                        if (gb.ch1SweepDir) {
                            gb.ch1Freq -= gb.ch1Freq >> gb.ch1SweepShift;
                            if (gb.ch1Freq & 0xF800)
                                gb.ch1Freq = 0;
                        } else {
                            gb.ch1Freq += gb.ch1Freq >> gb.ch1SweepShift;
                            if (gb.ch1Freq & 0xF800) {
                                gb.ch1Freq = 0;
                                gb.EnvCounter[0] = 0;
                                gb.Vol[0] = 0;
                            }
                        }
                        REG_NR13 = gb.ch1Freq & 0xFF;
                        REG_NR14 &= 0xF8;
                        REG_NR14 += (gb.ch1Freq >> 8) & 0x07;
                        gb.ch1SweepCounter = gb.ch1SweepCounterI;
                    }
                }
            }
        }
        // Sound generation loop.
        // The four channels are stepped CGB_OVERSAMPLE times per output sample and brought down to
        // the output rate through a low-pass filter. Reading the 32-step tables once per output
        // sample (as this did before) folds every harmonic above half the output rate back into the
        // audible range as tones that are not in the original sound.
        float stepPos[3];
        stepPos[0] = freqTable[REG_SOUND1CNT_X & 0x7FF] / (sampleRate / 32) / CGB_OVERSAMPLE;
        stepPos[1] = freqTable[REG_SOUND2CNT_H & 0x7FF] / (sampleRate / 32) / CGB_OVERSAMPLE;
        stepPos[2] = freqTable[REG_SOUND3CNT_X & 0x7FF] / (sampleRate / 32) / CGB_OVERSAMPLE;
        bool32 master = (REG_NR52 & 0x80) != 0;
        bool32 on0 = master && gb.DAC[0] && (REG_NR52 & 0x01);
        bool32 on1 = master && gb.DAC[1] && (REG_NR52 & 0x02);
        bool32 on2 = master && (REG_NR30 & 0x80) && (REG_NR52 & 0x04);
        bool32 on3 = master && gb.DAC[3] && (REG_NR52 & 0x08);
        bool32 lfsrMode = ((REG_NR43 & 0x08) == 8);
        float noiseStep = freqTableNSE[REG_SOUND4CNT_H & 0xFF] / sampleRate / CGB_OVERSAMPLE;

        // The channels are one-sided, as on the hardware: a pulse is either 0 or its volume, the
        // noise bit likewise, a wave nibble is 0 to 15. (They used to swing around zero, which gave
        // a narrow pulse a large constant offset for as long as the note lasted; the original has
        // none. That offset was the "3 to 5 dB too loud" of the narrow-pulse effects.) The swing
        // from low to high is unchanged, so the audible level is the same.
        for (int sub = 0; sub < CGB_OVERSAMPLE; sub++) {
            for (int ch = 0; ch < 3; ch++) {
                soundChannelPos[ch] += stepPos[ch];
                while (soundChannelPos[ch] >= 32)
                    soundChannelPos[ch] -= 32;
            }
            float subL = 0;
            float subR = 0;
            if (on0) {
                float v = gain[0] * gb.Vol[0] * (PU1Table[(int)(soundChannelPos[0])] + 1) / 15.0f;
                if (REG_NR51 & 0x10)
                    subL += v;
                if (REG_NR51 & 0x01)
                    subR += v;
            }
            if (on1) {
                float v = gain[1] * gb.Vol[1] * (PU2Table[(int)(soundChannelPos[1])] + 1) / 15.0f;
                if (REG_NR51 & 0x20)
                    subL += v;
                if (REG_NR51 & 0x02)
                    subR += v;
            }
            if (on2) {
                float v = gain[2] * gb.Vol[2] * gb.WAVRAM[(int)(soundChannelPos[2])] / 4.0f;
                if (REG_NR51 & 0x40)
                    subL += v;
                if (REG_NR51 & 0x04)
                    subR += v;
            }
            if (on3) {
                ch4Samples += noiseStep;
                while (ch4Samples >= 1) {
                    // One step: the low bit is the output; it leaves the register and, when set,
                    // flips the two top bits (the same sequence as the hardware's feedback).
                    sNoiseBit = gb.ch4LFSR[lfsrMode] & 1;
                    gb.ch4LFSR[lfsrMode] >>= 1;
                    if (sNoiseBit)
                        gb.ch4LFSR[lfsrMode] ^= lfsrMax[lfsrMode];
                    ch4Samples--;
                }
                // The hardware does not average the noise bit: its output stage reads the bit at its
                // own sample rate and holds it. Read at any higher rate and then filtered, fast
                // noise loses most of its level (found against the original: 4 to 7 dB quiet).
                sNoiseHoldPhase += (float)CGB_NOISE_HOLD_RATE / sampleRate / CGB_OVERSAMPLE;
                if (sNoiseHoldPhase >= 1) {
                    sNoiseHoldPhase -= 1;
                    sNoiseHeld = sNoiseBit ? 2.0f : 0.0f;
                }
                float v = gain[3] * gb.Vol[3] * sNoiseHeld / 15.0f;
                if (REG_NR51 & 0x80)
                    subL += v;
                if (REG_NR51 & 0x08)
                    subR += v;
            }
            sFirHistory[0][sFirPos] = subL;
            sFirHistory[1][sFirPos] = subR;
            sFirPos = (sFirPos + 1) % CGB_FIR_TAPS;
        }
        float outputL = 0;
        float outputR = 0;
        for (int tap = 0, pos = sFirPos; tap < CGB_FIR_TAPS; tap++) {
            outputL += sFirHistory[0][pos] * sFirCoeff[tap];
            outputR += sFirHistory[1][pos] * sFirCoeff[tap];
            pos = (pos + 1) % CGB_FIR_TAPS;
        }
        outBuffer[0] = outputL * 0.25f;
        outBuffer[1] = outputR * 0.25f;
        for (u8 ch = 0; ch < 4; ch++) {
            gain[ch] += gainStep[ch];
        }
    }
}

float *cgb_get_buffer() { return gb.outBuffer; }
