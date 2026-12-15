#include "global.h"

/*
 * Portable C data & cross-file pointer tables parked here until Step T6 moves
 * their target tables out of compiled C (extracted/data/data_*.c).
 * Dead GBA Single-Pak MultiBoot ARM slave binaries were removed in Step T5.
 */

const u16 gUnknown_080CEF2C[6][3] = {
    { 0x03EF, 0x0000, 0x2E }, // ANIM_TITLE_PRESS_START_JP
    { 0x03F1, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_EN
    { 0x03F2, 0x0000, 0x22 }, // ANIM_TITLE_PRESS_START_DE
    { 0x03F3, 0x0000, 0x2E }, // ANIM_TITLE_PRESS_START_FR
    { 0x03F4, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_ES
    { 0x03F5, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_IT
};

const u16 gUnknown_080CEF50[4] = {
    0x0000,
    0x0146,
    0x01E9,
    0x028C,
};

const u32 gUnknown_08358528[] = { 0 };

/* ---- Cross-file pointer tables into Step T6 files (moved from data3.c) ---- */

extern const u8 gUnknown_080CFBD4[];
extern const u8 gUnknown_080CFBF8[];
extern const u8 gUnknown_080CFC0A[];
extern const u8 gUnknown_080CFC2E[];
extern const u8 gUnknown_080CFC40[];
extern const u8 gUnknown_080CFC70[];
extern const u8 gUnknown_080CFC8E[];
extern const u8 gUnknown_080CFCB2[];
extern const u8 gUnknown_080CFCD0[];
extern const u8 gUnknown_080CFCE8[];
extern const u8 gUnknown_080CFD06[];
extern const u8 gUnknown_080CFD42[];
extern const u8 gUnknown_080CFD60[];
extern const u8 gUnknown_080CFD78[];
extern const u8 gUnknown_080CFDBA[];
extern const u8 gUnknown_080CFDDE[];
extern const u8 gUnknown_080CFDF0[];
extern const u8 gUnknown_080CFE14[];
extern const u8 gUnknown_080CFE26[];
extern const u8 gUnknown_080CFE44[];
extern const u8 gUnknown_080CFE56[];
extern const u8 gUnknown_080CFE6E[];
extern const u8 gUnknown_080CFE8C[];
extern const u8 gUnknown_080CFEAA[];
extern const u8 gUnknown_080CFEC8[];
extern const u8 gUnknown_080CFEEC[];
extern const u8 gUnknown_080CFF0A[];
extern const u8 gUnknown_080CFF22[];
extern const u8 gUnknown_080CFF46[];
extern const u8 gUnknown_080CFF5E[];
extern const u8 gUnknown_080CFF7C[];
extern const u8 gUnknown_080CFF8E[];
extern const u8 gUnknown_080CFFAC[];
extern const u8 gUnknown_080CFFC4[];
extern const u8 gUnknown_080CFFD6[];
extern const u8 gUnknown_080CFFF4[];
extern const u8 gUnknown_080D0006[];
extern const u8 gUnknown_080D0018[];
extern const u8 gUnknown_080D002A[];
extern const u8 gUnknown_080D0054[];
extern const u8 gUnknown_080D0072[];
extern const u8 gUnknown_080D008A[];
extern const u8 gUnknown_080D00B4[];
extern const u8 gUnknown_080D00CC[];
extern const u8 gUnknown_080D00DE[];
extern const u8 gUnknown_080D00FC[];
extern const u8 gUnknown_080D010E[];
extern const u8 gUnknown_080D0132[];

extern const u8 gUnknown_080D1B64[];
extern const u8 gUnknown_080D1B70[];
extern const u8 gUnknown_080D1B7C[];
extern const u8 gUnknown_080D1B88[];
extern const u8 gUnknown_080D1B94[];
extern const u8 gUnknown_080D1BA0[];
extern const u8 gUnknown_080D1BAC[];
extern const u8 gUnknown_080D1BB8[];

extern const u8 gUnknown_080D22C8[];
extern const u8 gUnknown_080D23E8[];
extern const u8 gUnknown_080D2834[];
extern const u8 gUnknown_080D2D44[];
extern const u8 gUnknown_080D2F88[];
extern const u8 gUnknown_080D3804[];
extern const u8 gUnknown_080D3DD8[];
extern const u8 gUnknown_080D50F8[];
extern const u8 gUnknown_080D51A0[];
extern const u8 gUnknown_080D523C[];

extern const u8 gUnknown_080D9578[];
extern const u8 gUnknown_080D95D8[];
extern const u8 gUnknown_080D9598[];
extern const u8 gUnknown_080D95B8[];
extern const u8 gUnknown_080D95F8[];
extern const u8 gUnknown_080DBB98[];
extern const u8 gUnknown_080DBC18[];
extern const u8 gUnknown_080DBBD8[];
extern const u8 gUnknown_080DBC58[];
extern const u8 gUnknown_080DBB78[];
extern const u8 gUnknown_080DBBF8[];
extern const u8 gUnknown_080DBBB8[];
extern const u8 gUnknown_080DBC38[];
extern const u8 gUnknown_080DBCB2[];
extern const u8 gUnknown_080DBCB5[];
extern const u8 gUnknown_080DBCB7[];
extern const u8 gUnknown_080DBCB9[];
extern const u8 gUnknown_080DBAB4[];
extern const u8 gUnknown_080DBAC0[];
extern const u8 gUnknown_080DBAD0[];
extern const u8 gUnknown_080DBAC8[];
extern u16 gPalette_080DBD90[0x20];
extern u16 gPalette_080DBDD0[0x20];
extern u16 gPalette_080DBE10[0x20];
extern const u8 gUnknown_080DBFE8[];

const void *const gUnknown_08E2EB9C[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFBD4,
    (const void *)gUnknown_080CFBF8,
};

const void *const gUnknown_08E2EBA4[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFC0A,
    (const void *)gUnknown_080CFC2E,
};

const void *const gUnknown_08E2EBAC[10] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFC40,
    (const void *)gUnknown_080CFC70,
    (const void *)gUnknown_080CFC8E,
    (const void *)gUnknown_080CFCB2,
    (const void *)gUnknown_080CFCD0,
    (const void *)gUnknown_080CFCE8,
    (const void *)gUnknown_080CFD06,
    (const void *)gUnknown_080CFD42,
    (const void *)gUnknown_080CFD60,
    (const void *)gUnknown_080CFD78,
};

const void *const gUnknown_08E2EBD4[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFDBA,
    (const void *)gUnknown_080CFDDE,
};

const void *const gUnknown_08E2EBDC[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFDF0,
    (const void *)gUnknown_080CFE14,
};

const void *const gUnknown_08E2EBE4[28] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080CFE26,
    (const void *)gUnknown_080CFE44,
    (const void *)gUnknown_080CFE56,
    (const void *)gUnknown_080CFE6E,
    (const void *)gUnknown_080CFE8C,
    (const void *)gUnknown_080CFEAA,
    (const void *)gUnknown_080CFEC8,
    (const void *)gUnknown_080CFEEC,
    (const void *)gUnknown_080CFF0A,
    (const void *)gUnknown_080CFF22,
    (const void *)gUnknown_080CFF46,
    (const void *)gUnknown_080CFF5E,
    (const void *)gUnknown_080CFF7C,
    (const void *)gUnknown_080CFF8E,
    (const void *)gUnknown_080CFFAC,
    (const void *)gUnknown_080CFFC4,
    (const void *)gUnknown_080CFFD6,
    (const void *)gUnknown_080CFFF4,
    (const void *)gUnknown_080D0006,
    (const void *)gUnknown_080D0018,
    (const void *)gUnknown_080D002A,
    (const void *)gUnknown_080D0054,
    (const void *)gUnknown_080D0072,
    (const void *)gUnknown_080D008A,
    (const void *)gUnknown_080D00B4,
    (const void *)gUnknown_080D00CC,
    (const void *)gUnknown_080D00DE,
    (const void *)gUnknown_080D00FC,
};

const void *const gUnknown_08E2EC54[2] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D010E,
    (const void *)gUnknown_080D0132,
};

const void *const sPlatformPathTable[7] __attribute__((aligned(4))) = {
    (const void *)gUnknown_08E2EB9C,
    (const void *)gUnknown_08E2EBA4,
    (const void *)gUnknown_08E2EBAC,
    (const void *)gUnknown_08E2EBD4,
    (const void *)gUnknown_08E2EBDC,
    (const void *)gUnknown_08E2EBE4,
    (const void *)gUnknown_08E2EC54,
};

const void *const gUnknown_08E2EC78[8] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D1B64,
    (const void *)gUnknown_080D1B70,
    (const void *)gUnknown_080D1B7C,
    (const void *)gUnknown_080D1B88,
    (const void *)gUnknown_080D1B94,
    (const void *)gUnknown_080D1BA0,
    (const void *)gUnknown_080D1BAC,
    (const void *)gUnknown_080D1BB8,
};

const void *const gUnknown_08E2EC98[26] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D22C8,
    (const void *)gUnknown_080D23E8,
    (const void *)gUnknown_080D2834,
    (const void *)gUnknown_080D2D44,
    (const void *)gUnknown_080D2F88,
    (const void *)gUnknown_080D3804,
    (const void *)gUnknown_080D3DD8,
    NULL,
    (const void *)gUnknown_080D50F8,
    NULL,
    NULL,
    (const void *)gUnknown_080D51A0,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    (const void *)gUnknown_080D523C,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
};

const void *const gUnknown_08E2EF10[13] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080D9578,
    (const void *)gUnknown_080D95D8,
    (const void *)gUnknown_080D9598,
    (const void *)gUnknown_080D95B8,
    (const void *)gUnknown_080D95F8,
    (const void *)gUnknown_080DBB98,
    (const void *)gUnknown_080DBC18,
    (const void *)gUnknown_080DBBD8,
    (const void *)gUnknown_080DBC58,
    (const void *)gUnknown_080DBB78,
    (const void *)gUnknown_080DBBF8,
    (const void *)gUnknown_080DBBB8,
    (const void *)gUnknown_080DBC38,
};

const void *const gUnknown_08E2EF44[4] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DBCB2,
    (const void *)gUnknown_080DBCB5,
    (const void *)gUnknown_080DBCB7,
    (const void *)gUnknown_080DBCB9,
};

const void *const gUnknown_08E2EF54[4] __attribute__((aligned(4))) = {
    (const void *)gUnknown_080DBAB4,
    (const void *)gUnknown_080DBAC0,
    (const void *)gUnknown_080DBAD0,
    (const void *)gUnknown_080DBAC8,
};

const void *const gUnknown_08E2EF64[10] __attribute__((aligned(4))) = {
    (const void *)gPalette_080DBD90,
    (const void *)gPalette_080DBDD0,
    (const void *)gPalette_080DBE10,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
    (const void *)gUnknown_080DBFE8,
};

/* ---- C function-pointer tables (moved out of extracted/data/ in Step T6) ---- */

extern void CreateEggChaserBoss(void);
extern void CreateEggCube(void);
extern void CreateEggFoot(void);
extern void CreateEggGravity(void);
extern void CreateEggHammerTankIII(void);
extern void CreateEggPinball(void);
extern void CreateEggWheeler(void);
extern void CreateGemerl(void);
extern void CreateGoalRing(void);
extern void CreateHyperEggRoboTask(void);

struct TriggerBossEntry {
    VoidFn fn;
    s32 minX;
    s32 maxX;
    s32 minY;
    s32 maxY;
};

const struct TriggerBossEntry gUnknown_080CFA58[18] __attribute__((aligned(4))) = {
    { CreateGemerl, -1, 7488, 0, 3168 },
    { CreateGemerl, -1, 8160, 0, 2880 },
    { CreateGemerl, -1, 12960, 0, 1632 },
    { CreateGemerl, -1, 2400, -1, -1 },
    { CreateEggHammerTankIII, -1, 2400, -1, -1 },
    { CreateEggWheeler, -1, -1, -1, -1 },
    { CreateEggFoot, -1, -1, -1, -1 },
    { CreateEggCube, -1, 2208, -1, -1 },
    { CreateEggChaserBoss, -1, 2016, -1, -1 },
    { CreateEggPinball, -1, 2496, 0, 480 },
    { CreateEggGravity, -1, 1728, -1, -1 },
    { CreateHyperEggRoboTask, -1, -1, -1, -1 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { CreateGoalRing, -1, -1, -1, -1 },
};

extern void Task_3F0_8088770(void);
extern void Task_3F0_8087B80(void);
extern void Task_3F0_8088440(void);
extern void Task_3F0_80885CC(void);

const void *const gUnknown_080D6758[6] __attribute__((aligned(4))) = {
    (const void *)Task_3F0_8088770,
    (const void *)Task_3F0_8087B80,
    (const void *)Task_3F0_8087B80,
    (const void *)Task_3F0_8087B80,
    (const void *)Task_3F0_8088440,
    (const void *)Task_3F0_80885CC,
};

extern void Options_PlayerData(void);
extern void Options_Difficulty(void);
extern void Options_TimeUp(void);
extern void Options_Language(void);
extern void Options_ButtonConfig(void);
extern void Options_SoundTest(void);
extern void Options_DeleteSaveData(void);

const void *const sOptionsSlideInits[7] __attribute__((aligned(4))) = {
    (const void *)Options_PlayerData,
    (const void *)Options_Difficulty,
    (const void *)Options_TimeUp,
    (const void *)Options_Language,
    (const void *)Options_ButtonConfig,
    (const void *)Options_SoundTest,
    (const void *)Options_DeleteSaveData,
};

extern void sub_808C390(void);
extern void sub_808C424(void);
extern void sub_808C514(void);
extern void sub_808C5D4(void);
extern void sub_808CE88(void);
extern void sub_808C704(void);

const void *const gUnknown_080D6E38[7] __attribute__((aligned(4))) = {
    (const void *)sub_808C390,
    (const void *)sub_808C424,
    (const void *)sub_808C424,
    (const void *)sub_808C514,
    (const void *)sub_808C5D4,
    (const void *)sub_808CE88,
    (const void *)sub_808C704,
};

extern void sub_809508C(void);
extern void sub_809514C(void);
extern void sub_80951B0(void);

const void *const gUnknown_080D8B4C[5] __attribute__((aligned(4))) = {
    (const void *)sub_809508C,
    (const void *)sub_809514C,
    (const void *)sub_80951B0,
    (const void *)sub_809514C,
    (const void *)sub_80951B0,
};
