#include "core.h"

extern void Game_BootInit(void);

void Boot_RunEntry(void)
{
    Core_BootEngine();
    Game_BootInit();
    Core_RunFrameLoop();
}
