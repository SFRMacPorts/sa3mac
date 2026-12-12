#include <stddef.h>

#include "platform/shared/mod_api.h"

static const SA3ModAPI *sApi = NULL;
static u32 sFrameCounter = 0;

static void OnFrameUpdate(void *userData)
{
    (void)userData;
    sFrameCounter++;
    if (sFrameCounter == 1 && sApi != NULL && sApi->Log != NULL) {
        sApi->Log("sa3mac.example_mod", "OnFrameUpdate hook fired on frame %u", (unsigned)sFrameCounter);
    }
}

static void OnStageLoad(u16 levelId, void *userData)
{
    (void)userData;
    if (sApi != NULL && sApi->Log != NULL) {
        sApi->Log("sa3mac.example_mod", "OnStageLoad hook fired for levelId=%u", (unsigned)levelId);
    }
}

bool32 SA3Mod_Init(const SA3ModAPI *api)
{
    if (api == NULL || api->apiVersion != SA3_MOD_API_VERSION) {
        return FALSE;
    }
    sApi = api;
    sFrameCounter = 0;

    if (api->RegisterOnFrameUpdate != NULL) {
        api->RegisterOnFrameUpdate(OnFrameUpdate, NULL);
    }
    if (api->RegisterOnStageLoad != NULL) {
        api->RegisterOnStageLoad(OnStageLoad, NULL);
    }
    if (api->Log != NULL) {
        api->Log("sa3mac.example_mod", "SA3Mod_Init succeeded (apiVersion=%u)", (unsigned)api->apiVersion);
    }
    return TRUE;
}

void SA3Mod_Shutdown(void)
{
    if (sApi != NULL && sApi->Log != NULL) {
        sApi->Log("sa3mac.example_mod", "SA3Mod_Shutdown after %u frames", (unsigned)sFrameCounter);
    }
    sApi = NULL;
}
