#include "gba/gba.h"
#include "lib/agb_flash/flash_internal.h"

static const char AgbLibFlashVersion[] = "FLASH512_V131";

extern const struct FlashSetupInfo SST39VF512;
extern const struct FlashSetupInfo UnkFlashChipInfo_0;
extern const struct FlashSetupInfo UnkFlashChipInfo_3;
extern const struct FlashSetupInfo UnkFlashChipInfo_4;

const struct FlashSetupInfo *const sSetupInfos[] = {
    &SST39VF512,
    &UnkFlashChipInfo_4,
    &UnkFlashChipInfo_3,
    &UnkFlashChipInfo_0,
};

u16 IdentifyFlash(void)
{
    ProgramFlashSector = ProgramFlashSector_Portable;
    EraseFlashChip = EraseFlashChip_Portable;
    EraseFlashSector = EraseFlashSector_Portable;
    WaitForFlashWrite = NULL;
    gFlashMaxTime = SST39VF512.maxTime;
    gFlash = &SST39VF512.type;
    return 0;
}

u16 WaitForFlashWrite_Common(u8 phase, u8 *addr, u8 lastData)
{
    u16 result = 0;
    u8 status;

    StartFlashTimer(phase);

    while ((status = PollFlashStatus(addr)) != lastData) {
        if (gFlashTimeoutFlag) {
            if (PollFlashStatus(addr) == lastData)
                break;

            if (gFlash->ids.separate.makerId == 0xC2)
                FLASH_WRITE(0x5555, 0xF0);

            result = phase | 0xC000u;
            break;
        }
    }

    StopFlashTimer();

    return result;
}
