#include "global.h"
#include "game/game.h"
#include "multi_sio.h"
#include "sio32_multi_load.h"

static const char sMultiSioLibVer[] = "MultiSio4Sio32Load010528";

u32 gLinkSioIrqRamCopy[0x120 / 4] = {}; // Interrupt Routine RAM Execution Buffer

struct MultiSioArea gLinkSioState = {};

u32 gLinkSioSwapRamCopy[0x40 / 4] = {}; // Receive Data/Check Buffer Change Routine RAM Execution Buffer

/*------------------------------------------------------------------*/
/*                      Multi-play Communication Initialization     */
/*------------------------------------------------------------------*/
extern u32 MultiSioRecvBufChange(void);

void LinkSio_Setup(u32 connectedFlags)
{
    s32 i;

    REG_IME = 0;
    REG_IE &= ~(INTR_FLAG_SERIAL // Disable SIO & Timer Interrupt
                | MULTI_SIO_TIMER_INTR_FLAG);
    REG_IME = 1;
    REG_RCNT = ST_R_SIO_MASTER_MODE;
    *(vu32 *)REG_ADDR_SIOCNT = SIO_MULTI_MODE;
    REG_SIOCNT |= SIO_INTR_ENABLE | MULTI_SIO_BAUD_RATE_NO;
    CpuFill32(0, &gLinkSioState,
              sizeof(struct MultiSioArea)); // Clear Multi-play Communication Work Area
    CpuCopy32(MultiSioRecvBufChange, gLinkSioSwapRamCopy, sizeof(gLinkSioSwapRamCopy));
    CpuCopy32(MultiSioIntr, gLinkSioIrqRamCopy, sizeof(gLinkSioIrqRamCopy));
    gLinkSioState.connectedFlags = connectedFlags;
    gLinkSioState.sendBufCounter = 15;
    gLinkSioState.nextSendBufp = (u16 *)&gLinkSioState.sendBuf[0]; // Set Send Buffer Pointer
    gLinkSioState.currentSendBufp = (u16 *)&gLinkSioState.sendBuf[1];
    for (i = 0; i < 4; ++i) { // Set Receive Buffer Pointer
        gLinkSioState.currentRecvBufp[i] = (u16 *)&gLinkSioState.recvBuf[i][0];
        gLinkSioState.lastRecvBufp[i] = (u16 *)&gLinkSioState.recvBuf[i][1];
        gLinkSioState.recvCheckBufp[i] = (u16 *)&gLinkSioState.recvBuf[i][2];
    }
    REG_IME = 0;
    REG_IE |= INTR_FLAG_SERIAL; // Enable SIO Interrupt
    REG_IME = 1;
}

/*------------------------------------------------------------------*/
/*                      Multi-play Communication Main               */
/*------------------------------------------------------------------*/

u32 LinkSio_Poll(void *sendp, void *recvp, u32 loadRequest)
{
    struct SioMultiCnt sioCntBak;
    UNUSED s32 i, ii; // declared in SDK

    sioCntBak = *(struct SioMultiCnt *)REG_ADDR_SIOCNT; // Check Connection
    switch (gLinkSioState.state) {
        case 0:
            if (!sioCntBak.id) {
                if (!sioCntBak.sd || sioCntBak.enable)
                    break;
                if (!sioCntBak.si && gLinkSioState.sendBufCounter == 15) {
                    REG_IME = 0;
                    REG_IE &= ~INTR_FLAG_SERIAL; // Disable SIO Interrupt
                    REG_IE |= MULTI_SIO_TIMER_INTR_FLAG; // Enable Timer Interrupt
                    REG_IME = 1;
                    ((struct SioMultiCnt *)REG_ADDR_SIOCNT)->ifEnable = 0; // Reset SIO-IFE
                    REG_IF = INTR_FLAG_SERIAL | MULTI_SIO_TIMER_INTR_FLAG;
                    REG_MULTI_SIO_TIMER = MULTI_SIO_TIMER_COUNT; // Timer Initialization
                    gLinkSioState.type = SIO_MULTI_PARENT;
                    ((struct SioMultiCnt *)REG_ADDR_SIOCNT)->enable = 1; // Start Send
                }
            }
            gLinkSioState.state = 1;
            // fallthrough
        case 1:
            LinkSio_ValidateReceived(recvp); // Check Receive Data
            LinkSio_QueueOutgoing(sendp, loadRequest); // Set Send Data
            break;
    }
    ++gLinkSioState.sendFrameCounter;
    return gLinkSioState.recvSuccessFlags | gLinkSioState.loadEnable << 4 | gLinkSioState.loadRequest << 5
        | gLinkSioState.loadSuccessFlag << 6 | (gLinkSioState.type == SIO_MULTI_PARENT) << 7 | gLinkSioState.connectedFlags << 8
        | (gLinkSioState.hardError != 0) << 12 | (sioCntBak.id >= MULTI_SIO_PLAYERS_MAX) << 13;
}

/*------------------------------------------------------------------*/
/*                      Set Send Data                               */
/*------------------------------------------------------------------*/

void LinkSio_QueueOutgoing(void *sendp, u32 loadRequest)
{
    s32 checkSum = 0;
    s32 i;

    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->loadRequest = loadRequest;
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->downloadSuccessFlag = gSio32LoadState.downloadSuccessFlag;
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->loadSuccessFlag = gLinkSioState.loadSuccessFlag;
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->frameCounter = (u8)gLinkSioState.sendFrameCounter;
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->recvErrorFlags = gLinkSioState.connectedFlags ^ gLinkSioState.recvSuccessFlags;
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->checkSum = 0;
    CpuCopy32(sendp, &gLinkSioState.nextSendBufp[2],
              MULTI_SIO_BLOCK_SIZE); // Set Send Data
    for (i = 0; i < sizeof(struct MultiSioPacket) / 2 - 2; ++i) // Calculate Checksum Send Data
        checkSum += gLinkSioState.nextSendBufp[i];
    ((struct MultiSioPacket *)gLinkSioState.nextSendBufp)->checkSum = ~checkSum;
    if (gLinkSioState.type)
        REG_MULTI_SIO_TIMER_H = 0; // Stop Timer
    gLinkSioState.sendBufCounter = -1;
    if (gLinkSioState.type && gLinkSioState.startFlag)
        REG_MULTI_SIO_TIMER_H = TIMER_1CLK | TIMER_INTR_ENABLE | TIMER_ENABLE; // Start Timer
}

/*------------------------------------------------------------------*/
/*                     Check Receive Data                           */
/*------------------------------------------------------------------*/

u32 LinkSio_ValidateReceived(void *recvp)
{
    u32 (*multiSioRecvBufChangeOnRam)(void) = (u32(*)(void))gLinkSioSwapRamCopy;
    s32 checkSum;
    vu32 UNUSED recvCheck = 0;
    u8 syncRecvFlagBak[4];
    s32 i, ii;

    *(u32 *)syncRecvFlagBak = multiSioRecvBufChangeOnRam();
    gLinkSioState.recvSuccessFlags = 0;
    for (i = 0; i < 4; ++i) {
        checkSum = 0; // Calculate Checksum Receive Data
        for (ii = 0; ii < sizeof(struct MultiSioPacket) / 2 - 2; ++ii)
            checkSum += gLinkSioState.recvCheckBufp[i][ii];
        if (syncRecvFlagBak[i]) // Receive Success Confirmation
            if ((s16)checkSum == -1) {
                gLinkSioState.recvSuccessFlags |= 1 << i;
                gLinkSioState.downloadSuccessFlags |= ((struct MultiSioPacket *)gLinkSioState.recvCheckBufp[i])->downloadSuccessFlag << i;
                CpuCopy32(&((u8 *)gLinkSioState.recvCheckBufp[i])[4], &((u8 *)recvp)[i * MULTI_SIO_BLOCK_SIZE], MULTI_SIO_BLOCK_SIZE);
            }
        CpuFill32(0, &((u8 *)gLinkSioState.recvCheckBufp[i])[4], MULTI_SIO_BLOCK_SIZE);
    }
    gLinkSioState.connectedFlags |= gLinkSioState.recvSuccessFlags; // Set Connect Complete Flag
    if (gLinkSioState.recvSuccessFlags & 1) {

        if (gLinkSioState.type == SIO_MULTI_PARENT) {
            if (gLinkSioState.recvSuccessFlags & 0x3) // Enable Load
                if (gLinkSioState.recvSuccessFlags == gLinkSioState.connectedFlags)
                    gLinkSioState.loadEnable = 1;
            if ((gLinkSioState.downloadSuccessFlags & 0xe) == (gLinkSioState.connectedFlags & 0xe)) // Check Load
                gLinkSioState.loadSuccessFlag = 1;
        } else
            gLinkSioState.loadSuccessFlag |= ((struct MultiSioPacket *)gLinkSioState.recvCheckBufp[0])->loadSuccessFlag;
        gLinkSioState.loadRequest |= ((struct MultiSioPacket *)gLinkSioState.recvCheckBufp[0])->loadRequest; // Request Load
    }
    return gLinkSioState.recvSuccessFlags;
}

/*------------------------------------------------------------------*/
/*                      Start Multi-play Communication              */
/*------------------------------------------------------------------*/

void LinkSio_ArmParentSend(void)
{
    if (gLinkSioState.type)
        gLinkSioState.startFlag = 1; // Set Start Flag
}

/*------------------------------------------------------------------*/
/*                      Stop Multi-play Communication               */
/*------------------------------------------------------------------*/

void LinkSio_Shutdown(void)
{
    REG_IME = 0;
    REG_IE &= ~(INTR_FLAG_SERIAL | MULTI_SIO_TIMER_INTR_FLAG); // Disable SIO & Timer Interrupt
    REG_IME = 1;
    REG_SIOCNT = SIO_MULTI_MODE | MULTI_SIO_BAUD_RATE_NO; // Stop SIO
    REG_MULTI_SIO_TIMER = MULTI_SIO_TIMER_COUNT; // Stop Timer
    REG_IF = INTR_FLAG_SERIAL | MULTI_SIO_TIMER_INTR_FLAG; // Reset IF
    gLinkSioState.startFlag = 0; // Reset Start Flag
}

/*==================================================================*/
/*                  Multi-play Communication Interrupt Routine      */
/*==================================================================*/

