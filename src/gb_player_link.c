#include "global.h"
#include "core.h"
#include "flags.h"
#include "color.h"
#include "multi_sio.h"

// (Data from GBATEK: https://problemkaputt.de/gbatek.htm#gbagameboyplayer )
// This is the usual handshaking values:
// Received Response
//    ||       ||
// 0000494E 494EB6B1
// xxxx494E 494EB6B1
// B6B1494E 544EB6B1
// B6B1544E 544EABB1
// ABB1544E 4E45ABB1
// ABB14E45 4E45B1BA
// B1BA4E45 4F44B1BA
// B1BA4F44 4F44B0BB
// B0BB4F44 8000B0BB
// B0BB8002 10000010
// 10000010 20000013
// 20000013 40000004
// 30000003 40000004
// 30000003 40000004
// 30000003 40000004
// 30000003 400000yy
// 30000003 40000004
//
// yy =
// Rumble Off : 0x04
// Rumble On  : 0x2A (0b00101010)

#define GBP_HELLO_TERMINATOR_ID 0x8002
#define GBP_REPLY_TERMINATOR_ID 0x8000

typedef struct GbPlayerHandshake {
    bool8 swapHalves; // always 0
    u8 pad01;
    u16 identStep;
    u16 lastIdentSent;
    u16 lastComplementSent; // TODO: Name | It is the bitwise NOT of the previous message, not a sum
    u16 pad08;
    u16 finalIdent;
} GbPlayerHandshake;

typedef enum {
    GBP_STAGE_IDENT_SWAP,
    GBP_STAGE_STEP_1,
    GBP_STAGE_STEP_2,
    GBP_STAGE_STEP_3,
    GBP_STAGE_STEP_4,
    GBP_STAGE_STEP_5,
} GbPlayerHandshakeStage;

static GbPlayerHandshake sGbpHandshake = { 0 };
static s32 sGbpLastSent = 0;
static u32 sGbpLastRecv = 0;
static u32 sGbPlayerMsgLatch = 0;

extern void Core_PollInput(void);
extern u8 gGbPlayerRumbleFramesLeft;
extern u8 gGbPlayerRumbleCommand;
extern GbPlayerHandshakeStage sGBPInterruptState;
static const u16 kGbpIdentWords[4] ALIGNED(4) = { 0x494E, 0x544E, 0x4E45, 0x4F44 }; // string identifier encoded as u16

// Used as font for BgText_DrawString,
// but the data was removed in production builds
// It is curious that it is located here...
extern const u8 kLinkDebugAsciiGlyphs[];

extern ColorBits kGbPlayerLogoPalette[0x100]; /* read from extracted/assets at start (palette_store.c) */
extern u8 kGbPlayerLogoTiles[0x4000];
extern const u16 kGbPlayerLogoTilemap[0x280];

void GbPlayer_StartHandshake(void);
void GbPlayer_HandleSioInterrupt();
static bool32 GbPlayer_IsMessageUnexpected(GbPlayerHandshakeStage stateIndex);
bool8 GbPlayer_HasBadChecksum();
s32 GbPlayer_BuildResponse(GbPlayerHandshakeStage state_index);
s32 GbPlayer_StepRumbleScript(void);
static void GbPlayer_InstallInterrupt();

static inline void GbPlayer_SendResponse(GbPlayerHandshakeStage state_index)
{
    sGbpLastSent = GbPlayer_BuildResponse(state_index);
    REG_SIODATA32 = sGbpLastSent;
}

// Called in "BATTLE" mode enable, SinglePak and MultiPak
void LinkInit_ResetMultiSio(void)
{
    DmaFill32(3, 0, &gLinkSioOutbox, sizeof(gLinkSioOutbox));
    DmaFill32(3, 0, &gLinkSioInbox, sizeof(gLinkSioInbox));

    gLinkSioStatus = 0;
    gLinkSioActive = FALSE;

    LinkSio_Setup(0U);
}

void LinkInit_EnableMultiSio(void)
{
    if (gCoreFlags & SYS_FLAG_GB_PLAYER_HOST) {
        REG_IME = 0;
        REG_IE &= ~INTR_FLAG_TIMER3;
        REG_IME = 1;

        REG_IME = 0;
        gIrqVectorTable[INTR_INDEX_SIO] = (void *)gLinkSioIrqRamCopy;
        REG_IME = 1;

        LinkSio_Setup(0U);
    }

    gLinkSioActive = TRUE;
}

void LinkInit_DisableMultiSio(void)
{
    gLinkSioActive = FALSE;
    gCoreFlags &= ~FLAGS_PALETTE_FILTER_BG;
    LinkSio_Shutdown();

    LinkSio_Setup(0U);

    if (gCoreFlags & SYS_FLAG_GB_PLAYER_HOST) {
        GbPlayer_InstallInterrupt();
    }
}

void GbPlayer_StartHandshake(void)
{
    u8 siocnt;
    s32 mask;
    REG_IME = 0;
    REG_IE &= ~(INTR_FLAG_TIMER3 | INTR_FLAG_SERIAL);
    REG_IME = 1;
    REG_RCNT = 0;
    REG_SIOCNT = SIO_32BIT_MODE | SIO_ACK_SEND;
    REG_SIOCNT |= SIO_INTR_ENABLE;
    REG_IF = (INTR_FLAG_TIMER3 | INTR_FLAG_SERIAL);
    REG_IME = 0;
    REG_IE |= (INTR_FLAG_TIMER3 | INTR_FLAG_SERIAL);
    REG_IME = 1;
    // TODO: Make this work without these casts!
    siocnt = *(vu8 *)&REG_SIOCNT;
    mask = ~1;
    *(vu8 *)&REG_SIOCNT = siocnt & mask;
    sGBPInterruptState = 0;
    CpuFill32(0, &sGbpHandshake, sizeof(sGbpHandshake));
    REG_IME = 0;
    REG_SIOCNT |= SIO_START;
    REG_IME = 1;
    REG_TM3CNT_L = 0x8000;
    REG_TM3CNT_H = TIMER_ENABLE | TIMER_INTR_ENABLE | TIMER_64CLK;
}

// TODO: Fake-match
// (100.00%) https://decomp.me/scratch/jPYr4
void GbPlayer_HandleSioInterrupt(void)
{
    s32 discardedValue;
    s32 prevRecvLo;
    u16 expectedEcho;
    u16 unusedWord;
    u32 echoedChecksum;
    u32 echoedChecksumCopy;
    bool8 applyHwordShift; // always 0
    s32 sioCntValue;

    sGbpLastRecv = REG_SIODATA32;
    REG_TM3CNT_H = 0;
    REG_TM3CNT_L = 0x8000;
    switch (sGBPInterruptState) {
        case GBP_STAGE_IDENT_SWAP: {
            prevRecvLo = REG_SIODATA32;
            applyHwordShift = sGbpHandshake.swapHalves;
            echoedChecksum = (u32)(prevRecvLo << (applyHwordShift * 0x10)) >> 0x10;
            prevRecvLo = (u32)(prevRecvLo << ((1 - applyHwordShift) * 0x10)) >> 0x10;

            if (sGbpHandshake.finalIdent == 0) {
                expectedEcho = sGbpHandshake.lastComplementSent;
                echoedChecksumCopy = echoedChecksum;
                if (echoedChecksumCopy == expectedEcho) {
                    if (sGbpHandshake.identStep < ARRAY_COUNT(kGbpIdentWords)) {
                        if ((echoedChecksumCopy == (u16)~sGbpHandshake.lastIdentSent) && (prevRecvLo == (u16)~expectedEcho)) {
                            sGbpHandshake.identStep++;
                        }
                    } else {
                        sGbpHandshake.finalIdent = prevRecvLo;
                        if (prevRecvLo == GBP_HELLO_TERMINATOR_ID) {
                            sGBPInterruptState = GBP_STAGE_STEP_1;
                            GbPlayer_SendResponse(sGBPInterruptState);
                            sGbpHandshake.identStep = 0;

                            break;
                        } else {
                            sGbpHandshake.finalIdent = 0;
                            sGbpHandshake.identStep = 0;
                        }
                    }
                } else {
                    sGbpHandshake.identStep = 0;
                }
            }
            {
                u16 identIndex = sGbpHandshake.identStep;
                if (sGbpHandshake.identStep < ARRAY_COUNT(kGbpIdentWords)) {
                    s32 forMatching = identIndex * 2;
                    sGbpHandshake.lastIdentSent = kGbpIdentWords[identIndex];
                } else {
                    sGbpHandshake.lastIdentSent = GBP_REPLY_TERMINATOR_ID;
                }

                sGbpHandshake.lastComplementSent = (u16)~prevRecvLo;
                REG_SIODATA32 = ((sGbpHandshake.lastIdentSent << ((1 - sGbpHandshake.swapHalves) << 4))
                                 + (sGbpHandshake.lastComplementSent << (sGbpHandshake.swapHalves << 4)));
            }

        } break;

        case GBP_STAGE_STEP_1: {
            if (GbPlayer_IsMessageUnexpected(sGBPInterruptState)) {
                sGbpHandshake.identStep = 0U;
                CpuFill32(0, &sGbpHandshake, sizeof(sGbpHandshake));
                sGBPInterruptState = GBP_STAGE_IDENT_SWAP;
            } else {
                sGBPInterruptState = GBP_STAGE_STEP_2;
            }

            GbPlayer_SendResponse(sGBPInterruptState);
        } break;

        case GBP_STAGE_STEP_2: {
            if (GbPlayer_IsMessageUnexpected(sGBPInterruptState)) {
                sGbpHandshake.identStep = 0U;
                CpuFill32(0, &sGbpHandshake, sizeof(sGbpHandshake));
                sGBPInterruptState = GBP_STAGE_IDENT_SWAP;
            } else {
                sGBPInterruptState = GBP_STAGE_STEP_3;
            }

            GbPlayer_SendResponse(sGBPInterruptState);
        } break;

        case GBP_STAGE_STEP_3: {
            if (GbPlayer_IsMessageUnexpected(sGBPInterruptState)) {
                sGbpHandshake.identStep = 0U;
                CpuFill32(0, &sGbpHandshake, sizeof(sGbpHandshake));
                sGBPInterruptState = GBP_STAGE_IDENT_SWAP;
            }

            GbPlayer_SendResponse(sGBPInterruptState);
        } break;

        case GBP_STAGE_STEP_4:
        case GBP_STAGE_STEP_5:
        default:
            REG_IME = 0;
            REG_IE &= ~INTR_FLAG_SERIAL;
            REG_IME = 1;
            return;
    }

    REG_SIOCNT |= SIO_START;
    REG_TM3CNT_H = TIMER_ENABLE | TIMER_INTR_ENABLE | TIMER_64CLK;
}

static bool32 GbPlayer_IsMessageUnexpected(GbPlayerHandshakeStage stateIndex)
{
    u32 highDigit = sGbpLastRecv >> 28;

    if (!GbPlayer_HasBadChecksum()) {
        switch (stateIndex) {
            case GBP_STAGE_STEP_1: {
                sGbPlayerMsgLatch = ((sGbpLastRecv << 4) >> 8) & 0x1;
                if (highDigit != 1) {
                    return TRUE;
                }
            } break;

            default:
                return TRUE;

            case GBP_STAGE_STEP_2:
                if (highDigit == 2) {
                    if (sGbPlayerMsgLatch == ((sGbpLastRecv << 4) >> 8)) {
                        break;
                    }
                }
                return TRUE;

            case GBP_STAGE_STEP_3:
                if (highDigit != 3) {
                    return TRUE;
                }
                break;
        }
    } else {
        return TRUE;
    }

    return FALSE;
}

bool8 GbPlayer_HasBadChecksum(void)
{
    u32 received;
    s32 payload;
    u8 computedCheck;
    s32 receivedCheck;
    u8 nibbleCount;

    received = sGbpLastRecv;
    payload = sGbpLastRecv >> 4;
    receivedCheck = 0xF;
    receivedCheck &= received;
    computedCheck = payload >> 24;

    for (nibbleCount = 6; nibbleCount != 0; nibbleCount--) {
        computedCheck ^= ((u32)payload >> ((nibbleCount - 1) * 4)) & 0xF;
    }

    if (computedCheck == receivedCheck) {
        return FALSE;
    }
    return TRUE;
}

// (100.00%) https://decomp.me/scratch/dqnxU
s32 GbPlayer_BuildResponse(GbPlayerHandshakeStage stateIndex)
{
    u8 nibbleIdx;
    u32 topNibble;
    u32 checksum;
    u32 message;

    s32 result = 0;

    switch (stateIndex) {
        case GBP_STAGE_STEP_1:
            message = 0x10000010U;
            checksum = 1;
            for (nibbleIdx = 6; nibbleIdx != 0; nibbleIdx--) {
                checksum ^= (message >> (nibbleIdx * 4)) & 0xF;
            }

            result = (0xF & checksum) | message;
            break;
        case GBP_STAGE_STEP_2:
            message = ((sGbPlayerMsgLatch & 0xFFFFFF) << 4) | 0x20000000;
            topNibble = (message >> 28);
            checksum = (u8)topNibble;
            for (nibbleIdx = 6; nibbleIdx != 0; nibbleIdx--) {
                checksum ^= (message >> (nibbleIdx * 4)) & 0xF;
            }
            result = (0xF & checksum) | message;
            break;
        case GBP_STAGE_STEP_3:
            message = (gGbPlayerRumbleCommand << 4) | 0x40000000;
            topNibble = message >> 28;
            checksum = (u8)topNibble;
            for (nibbleIdx = 6; nibbleIdx != 0; nibbleIdx--) {
                checksum ^= (message >> (nibbleIdx * 4)) & 0xF;
            }
            result = (0xF & checksum) | message;
            break;
        case GBP_STAGE_STEP_4:
        case GBP_STAGE_STEP_5:
            message = 0x10000010U;
            checksum = 1;
            for (nibbleIdx = 6; nibbleIdx != 0; nibbleIdx--) {
                checksum ^= (message >> (nibbleIdx * 4)) & 0xF;
            }
            result = (0xF & checksum) | message;
            break;
        case GBP_STAGE_IDENT_SWAP:
            break;
    }
    return result;
}

void GbPlayer_HandleTimer3Interrupt(void)
{
    REG_IME = 0;
    REG_IE &= ~INTR_FLAG_TIMER3;
    REG_IME = 1;
    REG_IME = 0;
    REG_SIOCNT &= ~SIO_START;
    REG_IME = 1;
    REG_TM3CNT_H = 0;
    REG_TM3CNT_L = 0x8000;
    sGBPInterruptState = 5;
}

void GbPlayer_DetectDevice(void)
{
    s32 delayFrames = 0;
    s8 dpadAllDownFrameCount = 0;
    s32 state = 0;
    u16 blendFrames = 0x20;

    DmaCopy16(3, &kGbPlayerLogoTiles, BG_CHAR_ADDR(2), sizeof(kGbPlayerLogoTiles));
    DmaCopy16(3, &kGbPlayerLogoPalette, BG_PLTT, sizeof(kGbPlayerLogoPalette));
    DmaCopy16(3, &kGbPlayerLogoTilemap, BG_SCREEN_ADDR(0), sizeof(kGbPlayerLogoTilemap));
    REG_BG0CNT = BGCNT_SCREENBASE(0) | BGCNT_CHARBASE(2) | BGCNT_256COLOR | BGCNT_TXT256x256 | BGCNT_PRIORITY(0);
    REG_DISPCNT = DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_MODE_0;
    REG_BLDCNT = BLDCNT_EFFECT_LIGHTEN | BLDCNT_TGT1_BG0;
    REG_BLDY = 0x10;
    REG_BG0HOFS = 0;
    REG_BG0VOFS = 0;

    for (;;) {
        Core_PollInput();
        switch (state) {
            case 0:
                REG_BLDY = (s16)(blendFrames >> 1);
                blendFrames -= 1;
                if (blendFrames == 0) {
                    state = 1;
                }
                break;
            case 1:
                REG_BLDY = 0;

                if (delayFrames++ < 120) {
                    state = 2;
                }
                break;
            case 2:
                REG_BLDY = (s16)(blendFrames >> 1);
                blendFrames += 1;
                break;
        }
        if ((DPAD_ANY & gKeysDown) == DPAD_ANY) {
            // NOTE: On a real GBA it's basically physically impossible to push down on
            // all DPAD-directions simultaneously, so the GB PlayerActor uses it to identify itself.
            dpadAllDownFrameCount++;
        }
        if ((blendFrames != 32) || (state != 2)) {
            VBlankIntrWait();
        } else {
            break;
        }
    }

    if (dpadAllDownFrameCount >= 2) {
        gCoreFlags |= SYS_FLAG_GB_PLAYER_HOST;
        GbPlayer_InstallInterrupt();
    }
}

s32 GbPlayer_StepRumbleScript(void)
{
    if (gGbPlayerRumbleScript != NULL) {
        u8 scriptByte = *gGbPlayerRumbleScript;
        u32 opcode = scriptByte >> 6;
        if (opcode != 3) {
            if (gGbPlayerRumbleFramesLeft == 0) {
                gGbPlayerRumbleCommand = opcode | (opcode << 2) | (opcode << 4) | (opcode << 6);
                gGbPlayerRumbleFramesLeft = *gGbPlayerRumbleScript & 0x3F;
                return 1;
            } else {
                gGbPlayerRumbleCommand = opcode | (opcode << 2) | (opcode << 4) | (opcode << 6);

                if (--gGbPlayerRumbleFramesLeft == 0) {
                    gGbPlayerRumbleScript++;
                }
            }
        } else {
            u32 jumpBack = scriptByte & 0x3F;
            if (jumpBack == 0) {
                gGbPlayerRumbleScript = 0;
                gGbPlayerRumbleCommand = 0;
                return 0;
            } else {
                gGbPlayerRumbleScript -= jumpBack;
            }
        }
    }

    return 1;
}

static void GbPlayer_InstallInterrupt(void)
{
    REG_IME = 0;
    gIrqVectorTable[INTR_INDEX_SIO] = GbPlayer_HandleSioInterrupt;
    REG_IME = 1;
    GbPlayer_StartHandshake();
}

void GbPlayer_UpdateFrame(void)
{
    s32 v = (u8)sGBPInterruptState;
    if ((v >= GBP_STAGE_IDENT_SWAP)) {
        if (v > GBP_STAGE_STEP_4) {
            if (v == GBP_STAGE_STEP_5) {
                REG_IME = 0;
                gIrqVectorTable[INTR_INDEX_SIO] = GbPlayer_HandleSioInterrupt;
                REG_IME = 1;
                GbPlayer_StartHandshake();
            }
        }
    }

    if (gCoreFlags & FLAGS_PAUSE_LATCHED) {
        gGbPlayerRumbleCommand = 1 | (1 << 2) | (1 << 4) | (1 << 6);
        return;
    }

    GbPlayer_StepRumbleScript();
}
