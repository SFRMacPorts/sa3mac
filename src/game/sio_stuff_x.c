#include "global.h"
#include "core.h"
#include "multi_sio_stuff.h"
#include "game/game.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/tilemap_table.h"
#include "lib/m4a/m4a.h"

// TODO: Merge with "./src/sio_stuff_x.c"

// TODO: Improve names
// TODO: Unsure whether this is the same as SA1/SA2, but it is used the same way, kinda.
//       If it is the same, rename this module to mp_event_mgr.c (but it seems *very* different)
//       Maybe all the extra stuff is just for the Story Coop Mode?
#define MPEVTMGR_RECV(v) (0x6C00 | (v))

typedef struct {
    ScreenFade fade;
    Background bgC;
    Background bg4C;
    u16 unk8C;
} SioStuffX_90; /* 0x90 */

typedef struct {
    s32 unk0;
    s32 unk4;
    s32 unk8;
    s32 unkC;
    s32 unk10;
} StuffXUnkStrc;

void sub_8024314();
void sub_8024324();
void sub_8024354(u8 arg0, u8 arg1);
void sub_8024374(u8 arg0, u8 arg1);
void sub_8024394(u8 arg0, u8 arg1);
void sub_80243C4(u8 arg0, u8 arg1);
void sub_80243E4(u8 unlockedStagesZone2);
void sub_80243F8(u8 unlockedStagesZone2);
void sub_8024304(void);
void sub_8024334(void);
void sub_80243B4(void);
void sub_8025714(u8);
void sub_8025770(void);
void sub_80257AC(u8);
void sub_8025808(u8);
void sub_8025874(u8);
void sub_8025BA0(void);
void sub_8025BB0(void);
void sub_8025BEC(u8);
void sub_8025C20(u8);
void sub_8025C64(u8);
void sub_8025C8C(u8);
void sub_8025CD8();
s16 sub_8025D58(void);
void sub_8025D00(void);
void sub_8025D10(void);
void sub_8025D20(u8);
void sub_8025D34(u8);
void sub_8025D48(void);
void sub_8025BC0(void);
void sub_80260F0(void);
s16 sub_802610C();
void Task_90_8026080(void);
void Task_90_802618C(void);

void Task_8026178(void);
void sub_8026720(void);
void sub_8026AB8(StuffXUnkStrc *arg0);
extern s32 Player_8015D7C(Player *p);

extern void sub_8001D58(VoidFn voidFn, u16 color);
extern s16 sub_8001E84(void);
extern void LaunchTitleScreen(void);

extern u32 gUnknown_0300106C[MULTI_SIO_PLAYERS_MAX];
extern u16 gUnknown_0300107C[MULTI_SIO_PLAYERS_MAX][6];
extern u16 gMultiplayerUserNames[MULTI_SIO_PLAYERS_MAX][6]; // gMultiplayerUserNames
extern u8 gUnknown_030010AC[];
extern u8 gUnknown_03001CC0[8][5];

// Used in the Coop Multiplayer Connection-Waitscreen
s16 sub_8023A88()
{
    s32 var_r0;
    s16 var_r1;
    s16 zoneId;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex != 0) {
        return 0U;
    }
    var_r0 = sub_802610C();
    if (var_r0 >= 0) {
        if (gMultiSioStatusFlags & 0xC0C) {
            var_r0 = -4;
        } else {
            union MultiSioData *send = &gMultiSioSend;
            send->patStuffX.unk2 = 0;
            for (var_r1 = 0; var_r1 < 2; var_r1++) {
                if (CheckBit(gMultiSioStatusFlags, var_r1)) {
                    union MultiSioData *recv = &gMultiSioRecv[var_r1];
                    if (recv->patStuffX.unk0 == MPEVTMGR_RECV(1)) {
                        send->patStuffX.unk2 |= 1 << var_r1;
                        send->patStuffX.unlockedCharacters = LOADED_SAVE->unlockedCharacters;
                        send->patStuffX.unlockedZones = LOADED_SAVE->unlockedZones;
                        send->patStuffX.saveGameUnk36 = LOADED_SAVE->unk36;

                        for (zoneId = 0; zoneId < (s32)ARRAY_COUNT(send->patStuffX.unlockedStages); zoneId++) {
                            send->patStuffX.unlockedStages[zoneId] = LOADED_SAVE->unlockedStages[zoneId];
                        }

                        send->patStuffX.unkD = 1;
                        send->patStuffX.difficulty = LOADED_SAVE->difficulty;
                        send->patStuffX.disableTimeLimit = LOADED_SAVE->disableTimeLimit;
                        send->patStuffX.collectedEmeralds = LOADED_SAVE->collectedEmeralds;
                        send->patStuffX.saveGameUnk34 = LOADED_SAVE->unk34;
                    }
                }
            }

            sub_8024314();
            var_r0 = send->pat0.unk2;
        }
    }
    return var_r0;
}

// Used in the Coop Multiplayer Connection-Waitscreen, upon successful connection.
// TODO: External func references this as s16, maybe it's the actual return type?
//       That does not match, though... but this does seem pretty hacked in the first place...
s32 sub_8023BB0(void)
{
    s32 temp_r0;
    s16 temp_r2;
    s16 var_r0;
    s16 var_r1;
    u16 temp_r0_2;
    s32 temp_r4;
    s32 r1;
    s32 r3;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    if (gMultiSioStatusFlags & 0xC0C) {
        return -4;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        Struct_03001060 *tgt = &gUnknown_03001060;
        temp_r4 = send->patStuffX.unk2;
        tgt->unk7 = temp_r4;
        temp_r4 <<= 24;
        temp_r4 = ((u32)temp_r4) >> 24;
        sub_8024324();
        temp_r4 <<= 16;
        temp_r0 = (s32)temp_r4 >> 16;
        if (temp_r0 != 3) {
            return temp_r0;
        }

        for (var_r1 = 0, r3 = 3; var_r1 < 2; var_r1++) {
            if (GetBit(r3, var_r1)) {
                union MultiSioData *recv = &gMultiSioRecv[var_r1];
                if (recv->patStuffX.unk0 != MPEVTMGR_RECV(2)) {
                    return r3;
                }
            }
        }
    }
    r1 = 0x10;
    return r1 | (temp_r4 >> 16);
}

s16 sub_8023C5C(void)
{
    s16 var_r0;
    u8 i;
    u8 result;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex == 0) {
        return 0;
    } else {
        var_r0 = sub_802610C();
        if (var_r0 < 0) {
            return var_r0;
        } else {
            if (0xC0C & gMultiSioStatusFlags) {
                return -4;
            }
            if (!(gMultiSioStatusFlags & 1)) {
                return 0;
            }
            {
                union MultiSioData *send = &gMultiSioSend;
                union MultiSioData *recv = &gMultiSioRecv[0];
                if (((0xFF00 & recv->patStuffX.unk0) != MPEVTMGR_RECV(0)) && (recv->patStuffX.unk0 != 0)) {
                    return -5;
                }
                result = send->patStuffX.unk2 = recv->patStuffX.unk2;
                if (recv->patStuffX.unk0 == MPEVTMGR_RECV(2)) {
                    result |= 0x10;
                } else if (recv->patStuffX.unk0 == MPEVTMGR_RECV(1)) {
                    LOADED_SAVE->unlockedCharacters = recv->patStuffX.unlockedCharacters;
                    LOADED_SAVE->unlockedZones = recv->patStuffX.unlockedZones;
                    LOADED_SAVE->unk36 = recv->patStuffX.saveGameUnk36;

                    for (i = 0; i < NUM_COURSE_ZONES; i++) {
                        LOADED_SAVE->unlockedStages[i] = recv->patStuffX.unlockedStages[i];
                    }

                    gStageData.zone = 1;
                    LOADED_SAVE->difficulty = recv->patStuffX.difficulty;
                    LOADED_SAVE->disableTimeLimit = recv->patStuffX.disableTimeLimit;
                    LOADED_SAVE->collectedEmeralds = recv->patStuffX.collectedEmeralds;
                    LOADED_SAVE->unk34 = recv->patStuffX.saveGameUnk34;
                }

                sub_8024314();
            }
        }
    }

    return result;
}

// TODO: Fake-match!
s16 sub_8023D60(void)
{
    s16 var_r0;
    u8 temp_r0;
    s16 var_r4;

    gStageData.playerIndex = (u8)(SIO_MULTI_CNT->id);
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 1)) {
            return 0;
        }

        {
            union MultiSioData *send = &gMultiSioSend;
            union MultiSioData *recv = &gMultiSioRecv[0];
            s16 unk0;
            var_r4 = 0;

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(2) || recv->patStuffX.unk0 == MPEVTMGR_RECV(3)) {
                s32 r0;
                u32 unk2;
                Struct_03001060 *unk3001060 = &gUnknown_03001060;
                send->patStuffX.unk2 = unk2 = gMultiSioRecv->patStuffX.unk2;

                r0 = 0xFF;
                var_r4 = unk3001060->unk7 = r0 & unk2;
            }
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(3)) {
                var_r4 |= 0x10;
            }
            sub_8024324();
        }
    }

    return var_r4;
}

s16 sub_8023E04(void)
{

    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 1)) {
            return 0;
        }
        {
            union MultiSioData *recv = &gMultiSioRecv[0];
            result = 0;
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(3) || recv->patStuffX.unk0 == MPEVTMGR_RECV(4)) {
                result = recv->patStuffX.unlockedZones + 1;
            }

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(4)) {
                result |= 0x10;
            }
            sub_8024354(1, 0xFF);
        }

        return result;
    }
}

s16 sub_8023E80(void)
{

    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 2)) {
            return 0;
        }
        {
            union MultiSioData *recv = &gMultiSioRecv[1];
            result = 0;
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(7) || recv->patStuffX.unk0 == MPEVTMGR_RECV(8)) {
                result = recv->patStuffX.unlockedZones + 1;
            }

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(8)) {
                result |= 0x10;
            }
            sub_8024394(0, 0xFF);
        }

        return result;
    }
}

s16 sub_8023EFC(void)
{

    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 2)) {
            return 0;
        }
        {
            union MultiSioData *recv = &gMultiSioRecv[1];
            result = 0;

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(8) || recv->patStuffX.unk0 == MPEVTMGR_RECV(10)) {
                result = 0x10;
            }
            sub_80243C4(0, 0xFF);
        }

        return result;
    }
}

s16 sub_8023F60(void)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 1)) {
            return 0;
        }
        {
            union MultiSioData *recv = &gMultiSioRecv[0];
            result = 0;
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(11) || recv->patStuffX.unk0 == MPEVTMGR_RECV(12)) {
                result = recv->patStuffX.unlockedStages[ZONE_2];
            }
            sub_80243E4(result);

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(12)) {
                result |= 0x1000;
            }
        }

        return result;
    }
}

s16 sub_8023FE0(void)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 1)) {
            return 0;
        }
        {
            union MultiSioData *recv = &gMultiSioRecv[0];
            result = 0;

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(12)) {
                result |= recv->patStuffX.unlockedStages[1];
                result |= 0x1000;
            }
            sub_80243F8(recv->patStuffX.unlockedStages[1]);
        }

        return result;
    }
}

s16 sub_8024040(void)
{
    s16 playerIndex = sub_8025D58();

    sub_8024304();
    gUnknown_03001060.unk7 = 0;

    return playerIndex;
}

void sub_8024068(void) { sub_8024334(); }

s16 sub_8024074(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else if (0xC0C & gMultiSioStatusFlags) {
        return -4;
    } else {
        sub_8024354(0, arg0);
        return 0;
    }
}

s16 sub_80240B4(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else if (0xC0C & gMultiSioStatusFlags) {
        return -4;
    } else {
        sub_8024374(0, arg0);
        return 0;
    }
}

s16 sub_80240F4(void)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else if (0xC0C & gMultiSioStatusFlags) {
        return -4;
    } else if (gMultiSioStatusFlags & 1) {
        sub_8024374(1, 0xFF);
    }
    return 0;
}

s16 sub_8024130(void)
{
    s16 var_r0;
    s16 var_r4;

    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 2)) {
            return 0;
        }

        {
            union MultiSioData *recv = &gMultiSioRecv[1];
            var_r4 = 0;
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(10)) {
                var_r4 = 0x10;
            }
            sub_80243B4();

            return var_r4;
        }
    }
}

s16 sub_8024188(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        sub_8024394(1, arg0);
        return 0;
    }
}

s16 sub_80241AC(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }

        result = 0;
        {
            union MultiSioData *recv = &gMultiSioRecv[0];

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(8) || recv->patStuffX.unk0 == MPEVTMGR_RECV(11)) {
                result |= 0x10;
            }
            sub_80243C4(1, arg0);
        }

        return result;
    }
}

s16 sub_8024208(void)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 result;

        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }

        result = 0;
        {
            union MultiSioData *recv = &gMultiSioRecv[0];

            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(10)) {
                result |= 0x10;
            }
            sub_80243B4();
        }

        return result;
    }
}

s16 sub_8024254(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else if (0xC0C & gMultiSioStatusFlags) {
        return -4;
    } else if (gMultiSioStatusFlags & 2) {
        sub_80243E4(arg0);
    }
    return 0;
}

s16 sub_8024298(u8 arg0)
{
    s16 var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        s16 var_r5 = 0;
        if (0xC0C & gMultiSioStatusFlags) {
            return -4;
        }
        if (!(gMultiSioStatusFlags & 2)) {
            return 0;
        }
        sub_80243F8(arg0);
        {
            union MultiSioData *recv = &gMultiSioRecv[1];
            if (recv->patStuffX.unk0 == MPEVTMGR_RECV(12)) {
                var_r5 |= 0x1000;
            }
        }

        return var_r5;
    }
}

void sub_8024304(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = 0;
    send->patStuffX.unk2 = 0;
}

void sub_8024314(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(1);
}

void sub_8024324(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(2);
}

void sub_8024334(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(3);
    send->patStuffX.unlockedZones = 0;
    send->patStuffX.unlockedCharacters = 0;
    send->patStuffX.saveGameUnk36 = 0xFF;
    send->patStuffX.unlockedStages[0] = 0xFF;
}

// TODO: VERY fake-matched!!!
void sub_8024354(u8 arg0, u8 arg1)
{
    union MultiSioData *send = &gMultiSioSend;
    u8 *dest;
    send->patStuffX2.unk0 = MPEVTMGR_RECV(3);
    send->patStuffX2.unlockedZones = arg1;
    dest = (u8 *)&send->patStuffX2;
    dest += arg0;
    dest[5] = arg1;
}

// TODO: VERY fake-matched!!!
void sub_8024374(u8 arg0, u8 arg1)
{
    union MultiSioData *send = &gMultiSioSend;
    u8 *dest;

    send->patStuffX2.unk0 = MPEVTMGR_RECV(4);
    send->patStuffX2.unlockedZones = arg1;
    dest = (u8 *)&send->patStuffX2;
    dest += arg0;
    dest[5] = arg1;
}

// TODO: VERY fake-matched!!!
void sub_8024394(u8 arg0, u8 arg1)
{
    union MultiSioData *send = &gMultiSioSend;
    u8 *dest;
    send->patStuffX.unk0 = MPEVTMGR_RECV(7);
    send->patStuffX.unlockedZones = arg1;
    dest = (u8 *)&send->patStuffX2;
    dest += arg0;
    dest[5] = arg1;
}

void sub_80243B4(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(10);
}

// TODO: VERY fake-matched!!!
void sub_80243C4(u8 arg0, u8 arg1)
{
    union MultiSioData *send = &gMultiSioSend;
    u8 *dest;

    send->patStuffX.unk0 = MPEVTMGR_RECV(8);
    send->patStuffX.unlockedZones = arg1;
    dest = (u8 *)&send->patStuffX2;
    dest += arg0;
    dest[5] = arg1;
}

void sub_80243E4(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(11);
    send->patStuffX.unlockedStages[1] = arg0;
}

void sub_80243F8(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    send->patStuffX.unk0 = MPEVTMGR_RECV(12);
    send->patStuffX.unlockedStages[1] = arg0;
}

s16 sub_802440C(void)
{
    s16 var_r0;
    s16 i;
    s16 j;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex != 0) {
        return 0;
    }
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        union MultiSioData *send = &gMultiSioSend;
        send->pat0.unk2 = playerIndex;
        for (i = 0; i < 4; i++) {
            if (gMultiSioStatusFlags & (1 << i)) {
                union MultiSioData *recv = &gMultiSioRecv[i];
                if (recv->pat0.unk0 == 0x6601) {
                    u32 *ptr300106C = gUnknown_0300106C;
                    send->pat0.unk2 |= 1 << i;
                    ptr300106C[i] = recv->pat0.unk4;
                    for (j = 0; j < 6; j++) {
                        *(u16 *)((u8 *)gUnknown_0300107C + (i * 12 + j * 2)) = recv->pat0.unk8[j];
                    }
                }
            }
        }

        sub_8025BA0();
        return send->pat0.unk2;
    }
}

s16 sub_80244E4(void)
{
    s16 var_r0;
    s16 flags;
    s16 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        union MultiSioData *send = &gMultiSioSend;
        Struct_03001060 *unk = &gUnknown_03001060;
        flags = unk->unk7 = send->pat0.unk2 = gMultiSioStatusFlags & 0xF;
        sub_8025BB0();
        if (flags != 3 && flags != 7 && flags != 0xF) {
            return flags;
        }
        for (i = 0; i < 4; i++) {
            if ((flags >> i) & 1) {
                union MultiSioData *recv = &gMultiSioRecv[i];
                if (recv->pat0.unk0 != 0x6602) {
                    return flags;
                }
            }
        }
        return flags | 0x10;
    }
}

s16 sub_8024584(void)
{
    s16 var_r0;
    s16 i;
    s16 j;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex == 0) {
        return 0;
    }
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    for (i = 0; i < 4; i++) {
        vu32 *statusPtr = &gMultiSioStatusFlags;
        u32 *ptr300106C = gUnknown_0300106C;
        if (*statusPtr & (1 << i)) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 == 0x6601 || recv->pat0.unk0 == 0x6602) {
                ptr300106C[i] = recv->pat0.unk4;
                for (j = 0; j < 6; j++) {
                    *(u16 *)((u8 *)gUnknown_0300107C + (i * 12 + j * 2)) = recv->pat0.unk8[j];
                }
            }
        }
    }
    if (!(gMultiSioStatusFlags & 1)) {
        return 0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        union MultiSioData *recv = &gMultiSioRecv[0];
        s16 result = 0;
        u16 unk0 = recv->pat0.unk0;
        if (((unk0 & 0xFF00) != 0x6600) && (unk0 != 0)) {
            return -5;
        }
        if (recv->pat0.unk0 == 0x6601 || recv->pat0.unk0 == 0x6602) {
            send->pat0.unk2 = recv->pat0.unk2;
            result = recv->pat0.unk2;
        }
        if (recv->pat0.unk0 == 0x6602) {
            result |= 0x10;
        }
        sub_8025BA0();
        return result;
    }
}

s16 sub_80246B4(void)
{
    s16 var_r0;
    s16 i;
    s16 j;
    s16 result;
    u32 flags;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    for (i = 0; i < 4; i++) {
        vu32 *statusPtr = &gMultiSioStatusFlags;
        u32 *ptr300106C = gUnknown_0300106C;
        if (*statusPtr & (1 << i)) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 == 0x6601 || recv->pat0.unk0 == 0x6602) {
                ptr300106C[i] = recv->pat0.unk4;
                for (j = 0; j < 6; j++) {
                    *(u16 *)((u8 *)gUnknown_0300107C + (i * 12 + j * 2)) = recv->pat0.unk8[j];
                }
            }
        }
    }
    flags = gMultiSioStatusFlags;
    if (!(flags & 1)) {
        return 0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        union MultiSioData *recv = &gMultiSioRecv[0];
        result = 0;
        if (recv->pat0.unk0 == 0x6602 || recv->pat0.unk0 == 0x6603) {
            result = gUnknown_03001060.unk7 = send->pat0.unk2 = recv->pat0.unk2 = flags & 0xF;
        }
        if (recv->pat0.unk0 == 0x6603) {
            result |= 0x10;
        }
        sub_8025BB0();
        return result;
    }
}

u16 sub_80247D4(void)
{
    s32 sp0 = gUnknown_03001060.unk7;
    u8 var_r7 = 0;
    u16 var_r5 = 0;
    union MultiSioData *send = &gMultiSioSend;
    s16 i;

    for (i = 0; i < 4; i++) {
        u8 *sendUnkF = send->pat3_0.unkF;
        u8 *ptr = &sendUnkF[i];
        if (*ptr != 0xFF) {
            var_r7 |= 1 << *ptr;
        }
    }

    for (i = 0; i < 4; i++) {
        u8 *sendUnkF = send->pat3_0.unkF;
        u8 *unkAC = gUnknown_030010AC;
        u32 mask = 0xFF;
        if ((sp0 >> i) & 1) {
            union MultiSioData *recv;
            u8 unk3;
            u16 unk0;
            if (i == 0) {
                recv = send;
            } else {
                recv = &gMultiSioRecv[i];
            }
            unk3 = recv->pat0.unk3;
            unk0 = recv->pat0.unk0;
            if (unk0 == 0x6604 || unk0 == 0x6608) {
                u8 *dst = &unkAC[unk3];
                u8 *dst2 = &sendUnkF[unk3];
                u8 *src = &recv->pat3_0.unkF[unk3];
                *dst2 = *src;
                *dst = mask & *src;
            } else {
                u8 *ptr = &recv->pat3_0.unkF[unk3];
                if (*ptr == 0xFF) {
                    u8 *dst2 = &sendUnkF[unk3];
                    *dst2 |= mask;
                } else {
                    u8 val = *ptr;
                    if (((s32)var_r7 >> val) & 1) {
                        var_r5 |= 0x10 << unk3;
                    } else {
                        u8 *dst;
                        u8 *dst2;
                        var_r5 |= 1 << unk3;
                        dst = &unkAC[unk3];
                        dst2 = &sendUnkF[unk3];
                        *dst2 = val;
                        *dst = mask & *ptr;
                    }
                }
            }
        }
    }
    return var_r5;
}

u16 sub_80248F4(void)
{
    u16 var_r4 = 0;
    u8 unk7 = gUnknown_03001060.unk7;
    union MultiSioData *send = &gMultiSioSend;
    s16 i;

    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            s16 unk3 = recv->pat0.unk3;
            if (recv->pat0.unk0 == 0x6605) {
                var_r4 |= 0x100 << unk3;
                gUnknown_03001060.unk4C[unk3] = (send->pat3_0.unkF[unk3] |= 0xFF, gUnknown_03001060.unk4C[unk3] | 0xFF);
            }
        }
    }

    return var_r4;
}

// TODO: Fake-match
s16 sub_8024984(u8 arg0)
{
    u8 unk7 = gUnknown_03001060.unk7;
    u8 playerIndex = gStageData.playerIndex;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    gMultiSioSend.pat3_0.unkF[playerIndex] = arg0;
    gUnknown_03001060.unk4C[0] = arg0;
    for (i = 0; i < 4; i++) {
        gMultiSioSend.pat3_0.unkF[i] = gUnknown_03001060.unk4C[i];
    }
    gMultiSioSend.pat0.unk8[2] = 0;
    gMultiSioSend.pat0.unk8[2] |= sub_80247D4();
    gMultiSioSend.pat0.unk8[2] |= sub_80248F4();
    sub_8025714(arg0);
    if (unk7 != 3 && unk7 != 7 && unk7 != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 != 0x6604) {
                return 0;
            }
        }
    }
    return 2;
}

s16 sub_8024A4C(u16 arg0)
{
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    } else {
        union MultiSioData *send = &gMultiSioSend;
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x6603 || recv->pat0.unk0 == 0x6604) {
                for (i = 0; i < 4; i++) {
                    send->pat3_0.unkF[i] = recv->pat3_0.unkF[i];
                }
            }
        }
        sub_8025BEC((u8)arg0);
        return 0;
    }
}

s16 sub_8024AC0(u16 arg0)
{
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0;
    s16 i;

    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        union MultiSioData *send = &gMultiSioSend;
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x6603 || recv->pat0.unk0 == 0x6604 || recv->pat0.unk0 == 0x6606) {
                for (i = 0; i < 4; i++) {
                    gUnknown_030010AC[i] = recv->pat3_0.unkF[i];
                }
                if (!((recv->pat0.unk8[2] >> playerIndex) & 1) && (recv->pat0.unk8[2] & (0x10 << playerIndex))) {
                    send->pat3_0.unkF[playerIndex] = 0xFF;
                    return 2;
                }
                result = 1;
            }
        }
        sub_8025C20(arg0);
        return result;
    }
}

s16 sub_8024B84(u16 arg0)
{
    s16 result = 0;
    u8 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0;
    s16 i;

    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    } else {
        union MultiSioData *send = &gMultiSioSend;
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x6603 || recv->pat0.unk0 == 0x6604) {
                for (i = 0; i < 4; i++) {
                    u8 *unkAC = gUnknown_030010AC;
                    u8 *sendUnkF = send->pat3_0.unkF;
                    u8 *recvUnkF = recv->pat3_0.unkF;
                    u32 mask = 0xFF;
                    u8 *dst = &unkAC[i];
                    u8 *dst2 = &sendUnkF[i];
                    u8 *src = &recvUnkF[i];
                    *dst2 = *src;
                    *dst = mask & *src;
                }
                if (recv->pat0.unk8[2] & (0x100 << playerIndex)) {
                    result = 1;
                } else if (recv->pat0.unk8[2] & (0x1000 << playerIndex)) {
                    result = 2;
                }
            }
        }
        sub_8025C64((u8)arg0);
        return result;
    }
}

s16 sub_8024C68(u16 arg0)
{
    s16 var_r5 = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        u32 idx;
        if ((u8)(playerIndex - 2) <= 1U) {
            idx = (u8)(playerIndex - 2);
        } else {
            idx = playerIndex;
        }
        gUnknown_03001060.unk4C[idx] = (u8)arg0;
        for (i = 0; i < 4; i++) {
            send->pat3_0.unkF[i] = gUnknown_03001060.unk4C[i];
        }
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (playerIndex <= 1U) {
                if (recv->pat0.unk0 == 0x6603 || recv->pat0.unk0 == 0x6604 || recv->pat0.unk0 == 0x6606) {
                    if (recv->pat0.unk0 == 0x6604) {
                        var_r5 = 1;
                    }
                    if (recv->pat0.unk0 == 0x6606) {
                        var_r5 = 2;
                    }
                }
            } else if ((u8)(playerIndex - 2) <= 1U) {
                recv = &gMultiSioRecv[playerIndex & 1];
                if (recv->pat0.unk0 == 0x6607 || recv->pat0.unk0 == 0x6608 || recv->pat0.unk0 == 0x660A) {
                    var_r5 = 2;
                } else {
                    var_r5 = 1;
                }
            }
        }
        if (playerIndex <= 1U) {
            sub_8025714((u8)arg0);
        } else {
            sub_8025714(0xFF);
        }
        if (playerIndex == 1) {
            return (var_r5 == 2) ? 2 : 0;
        } else if (playerIndex == 2) {
            return var_r5;
        } else if (playerIndex == 3) {
            if (var_r5 == 2) {
                return 2;
            }
            {
                union MultiSioData *recv1 = &gMultiSioRecv[1];
                if (recv1->pat0.unk0 == 0x6604 || recv1->pat0.unk0 == 0x6606) {
                    return 1;
                }
                return 0;
            }
        }
        return var_r5;
    }
}

s16 sub_8024DC8(void)
{
    s16 result = 0;
    s16 var_r0;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    if ((gMultiSioStatusFlags & 1) && (gMultiSioRecv[0].pat0.unk0 == 0x6606)) {
        result = 1;
    }
    sub_8025770();
    return result;
}

// TODO: Fake-match
s16 sub_8024E1C(u8 arg0)
{
    u8 unk7 = gUnknown_03001060.unk7;
    u8 playerIndex = gStageData.playerIndex;
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        u8 var_r4;
        if (playerIndex <= 1 && !((4 << playerIndex) & unk7)) {
            var_r4 = playerIndex + 2;
            send->pat3_0.unkF[var_r4] = arg0;
        } else {
            var_r4 = playerIndex;
        }
        send->pat0.unk8[2] = 0;
        send->pat0.unk8[2] |= sub_80247D4();
        send->pat0.unk8[2] |= sub_80248F4();
        sub_8025874(arg0);
        if (unk7 == 3 || unk7 == 7 || unk7 == 0xF) {
            if (playerIndex <= 1 && var_r4 != playerIndex) {
                s32 bit;
                union MultiSioData *recv;
                if (var_r4 == 2) {
                    bit = (unk7 >> 3) & 1;
                    recv = &gMultiSioRecv[1];
                } else {
                    bit = (unk7 >> 2) & 1;
                    recv = &gMultiSioRecv[0];
                }
                if (bit != 0) {
                    recv += 2;
                }
                if (recv->pat0.unk0 == 0x6608 || recv->pat0.unk0 == 0x660B) {
                    return 1;
                }
            } else {
                union MultiSioData *recv = &gMultiSioRecv[3];
                u16 unk0;
                if (var_r4 == 0) {
                    recv -= 1;
                }
                unk0 = recv->pat0.unk0;
                if (unk0 == 0x660B) {
                    union MultiSioData *recv2 = &gMultiSioRecv[1];
                    if ((unk7 >> 3) & 1) {
                        recv2 += 2;
                    }
                    if (recv2->pat0.unk0 == unk0) {
                        return 1;
                    }
                }
            }
        }
        return 0;
    }
}

s16 sub_8024F1C(u8 arg0)
{
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0;

    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        send->pat3_0.unkF[playerIndex] |= 0xFF;
        send->pat0.unk8[2] = 0;
        send->pat0.unk8[2] |= sub_80247D4();
        send->pat0.unk8[2] |= sub_80248F4();
        sub_8025C8C(arg0);
        return 1;
    }
}

s16 sub_8024F84(u8 arg0)
{
    u8 playerIndex = gStageData.playerIndex;
    union MultiSioData *send = &gMultiSioSend;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    if (gMultiSioStatusFlags & 1) {
        union MultiSioData *recv = &gMultiSioRecv[0];
        if (recv->pat0.unk0 == 0x6607 || recv->pat0.unk0 == 0x6608) {
            for (i = 0; i < 4; i++) {
                gUnknown_030010AC[i] = recv->pat3_0.unkF[i];
            }
            if (!((recv->pat0.unk8[2] >> playerIndex) & 1) && (recv->pat0.unk8[2] & (0x10 << playerIndex))) {
                send->pat3_0.unkF[playerIndex] = 0xFF;
                return 2;
            }
        }
    }
    sub_80257AC(arg0);
    return 0;
}

s16 sub_8025024(u16 arg0)
{
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0;
    s16 i;

    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x6607 || recv->pat0.unk0 == 0x6608) {
                for (i = 0; i < 4; i++) {
                    send->pat3_0.unkF[i] = gUnknown_030010AC[i];
                }
                if (!((recv->pat0.unk8[2] >> playerIndex) & 1) && (recv->pat0.unk8[2] & (0x10 << playerIndex))) {
                    send->pat3_0.unkF[playerIndex] = 0xFF;
                    return 2;
                }
                result = 1;
            }
        }
        sub_8025808((u8)arg0);
        return result;
    }
}

// TODO: Fake-match
s16 sub_80250EC(u8 arg0)
{
    u8 unk7 = gUnknown_03001060.unk7;
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        u8 var_r2;
        if (playerIndex <= 1 && !((4 << playerIndex) & unk7)) {
            var_r2 = playerIndex + 2;
        } else {
            var_r2 = playerIndex;
        }
        if (gMultiSioStatusFlags & 1) {
            if (var_r2 == 2 || var_r2 == 3) {
                union MultiSioData *recv;
                u16 unk0;
                if (var_r2 == 3) {
                    recv = &gMultiSioRecv[2];
                    if (playerIndex <= 1 && !(unk7 & (4 << playerIndex))) {
                        recv -= 2;
                    }
                } else if (playerIndex <= 1 && !((4 << playerIndex) & unk7)) {
                    recv = &gMultiSioRecv[1];
                } else {
                    s32 bit = (unk7 >> 3) & 1;
                    recv = &gMultiSioRecv[3];
                    if (!bit) {
                        recv -= 2;
                    }
                }
                unk0 = recv->pat0.unk0;
                if (unk0 == 0x6607 || unk0 == 0x6608 || unk0 == 0x660B || unk0 == 0x660A) {
                    if (unk0 == 0x6608 || unk0 == 0x660B) {
                        result = 1;
                    }
                }
            } else {
                union MultiSioData *recv2;
                if (playerIndex == 0) {
                    recv2 = &gMultiSioRecv[2];
                    if (recv2->pat0.unk0 == 0x660B) {
                        result = 1;
                    }
                } else if (playerIndex == 1) {
                    recv2 = &gMultiSioRecv[3];
                    if (recv2->pat0.unk0 == 0x660B) {
                        result = 1;
                    }
                }
            }
        }
        sub_8025874(arg0);
        return result;
    }
}

s16 sub_80251F8(u16 arg0)
{
    s16 result = 0;
    u8 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x6607 || recv->pat0.unk0 == 0x6608) {
                for (i = 0; i < 4; i++) {
                    u8 *unkAC = gUnknown_030010AC;
                    u8 *sendUnkF = send->pat3_0.unkF;
                    u8 *recvUnkF = recv->pat3_0.unkF;
                    u32 mask = 0xFF;
                    u8 *dst = &unkAC[i];
                    u8 *dst2 = &sendUnkF[i];
                    u8 *src = &recvUnkF[i];
                    *dst2 = *src;
                    *dst = mask & *src;
                }
                if (recv->pat0.unk8[2] & (0x100 << playerIndex)) {
                    result = 1;
                } else if (recv->pat0.unk8[2] & (0x1000 << playerIndex)) {
                    result = 2;
                }
            }
        }
        sub_8025C8C((u8)arg0);
        return result;
    }
}

s16 sub_80252E8(void)
{
    s16 result = 0;
    s16 var_r0;
    s16 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    if (gMultiSioStatusFlags & 1) {
        union MultiSioData *recv = &gMultiSioRecv[0];
        if (recv->pat0.unk0 == 0x660A) {
            for (i = 0; i < 4; i++) {
                gUnknown_030010AC[i] = recv->pat3_0.unkF[i];
            }
            result = 1;
        }
    }
    sub_8025CD8();
    return result;
}

s16 sub_8025360(void)
{
    u8 unk7 = gUnknown_03001060.unk7;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D10();
    if (unk7 != 3 && unk7 != 7 && unk7 != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 != 0x660C) {
                return 0;
            }
        }
    }
    return 1;
}

s16 sub_80253CC(void)
{
    s16 var_r0;
    u8 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D00();
    if (gMultiSioStatusFlags & 1) {
        union MultiSioData *recv = &gMultiSioRecv[0];
        if (recv->pat0.unk0 == 0x660B || recv->pat0.unk0 == 0x660C) {
            Struct_03001060 *unk = &gUnknown_03001060;
            unk->unk4C[0] = recv->pat0.unkF;
            unk->unk4C[1] = recv->pat4.unk10;
            unk->unk4C[2] = recv->pat4.unk11;
            unk->unk4C[3] = recv->pat4.unk12;
            for (i = 0; i <= 3; i++) {
                if (gUnknown_03001060.unk4C[i] > 4) {
                    return 0;
                }
            }
            return 1;
        }
    }
    return 0;
}

s16 sub_8025460(u8 arg0)
{
    Struct_03001060 *unk = &gUnknown_03001060;
    u8 unk7 = unk->unk7;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    unk->unk50 = arg0;
    sub_8025D20(arg0);
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 != 0x660E) {
                return 0;
            }
        }
    }
    return 1;
}

s16 sub_80254CC(void)
{
    Struct_03001060 *unk = &gUnknown_03001060;
    u8 unk7 = unk->unk7;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    unk->unk50 = 0;
    sub_8025D20(0);
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 != 0x660D) {
                return 0;
            }
        }
    }
    return 1;
}

s16 sub_8025534(void)
{
    Struct_03001060 *unk = &gUnknown_03001060;
    u8 unk7 = unk->unk7;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D34(unk->unk50);
    if (unk7 != 3 && unk7 != 7 && unk7 != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            u16 unk0 = recv->pat0.unk0;
            if (unk0 != 0x660E && unk0 != 0x6810) {
                return 0;
            }
        }
    }
    return 1;
}

s16 sub_80255B0(void)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        sub_8025D20(gUnknown_03001060.unk50);
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            if (recv->pat0.unk0 == 0x660D || recv->pat0.unk0 == 0x660E) {
                gUnknown_03001060.unk50 = recv->pat3_0.filler5[0];
                if (recv->pat0.unk0 == 0x660E) {
                    return 1;
                }
            }
        }
        return 0;
    }
}

s16 sub_8025614(void)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        sub_8025D34(gUnknown_03001060.unk50);
        if (gMultiSioStatusFlags & 1) {
            union MultiSioData *recv = &gMultiSioRecv[0];
            u16 unk0 = recv->pat0.unk0;
            if (unk0 == 0x660E || unk0 > 0x680FU) {
                gUnknown_03001060.unk50 = recv->pat3_0.filler5[0];
                if (unk0 == 0x660E) {
                    return 1;
                }
            }
        }
        return 0;
    }
}

s16 sub_8025674(void)
{
    u8 unk7 = gUnknown_03001060.unk7;
    s16 var_r0 = sub_802610C();
    s16 i;

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D48();
    if (unk7 != 3 && unk7 != 7 && unk7 != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((unk7 >> i) & 1) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 != 0x660F) {
                return 0;
            }
        }
    }
    return 1;
}

void MultiSio_SendPlayerName(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->pat0.unk0 = 0;
    send->pat0.unk2 = 0;
    send->pat0.unk4 = LOADED_SAVE->playerId;
    memcpy(send->pat0.unk8, LOADED_SAVE->playerName, sizeof(LOADED_SAVE->playerName));
}

void sub_8025714(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk0 = 0x6604;
    send->pat0.unk3 = playerIndex;
    if (playerIndex <= 1U) {
        send->pat3_0.unkF[playerIndex] = gUnknown_03001060.unk4C[playerIndex];
    } else {
        send->pat3_0.unkF[playerIndex] |= 0xFF;
    }
    send->pat3_0.unk4 = arg0;
}

void sub_8025770(void)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk3 = playerIndex;
    send->pat0.unk0 = 0x6606;
    send->pat0.unkF = gUnknown_03001060.unk4C[0];
    send->pat4.unk10 = gUnknown_03001060.unk4C[1];
}

void sub_80257AC(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unkF = gUnknown_03001060.unk4C[0];
    send->pat4.unk10 = gUnknown_03001060.unk4C[1];
    if (playerIndex <= 1U) {
        playerIndex += 2;
    }
    send->pat3_0.unkF[playerIndex] |= 0xFF;
    send->pat0.unk0 = 0x6607;
    send->pat0.unk3 = playerIndex;
    send->pat3_0.unk4 = arg0;
}

void sub_8025808(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    u8 i;

    if (playerIndex <= 1U && !(gUnknown_03001060.unk7 & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->pat0.unk0 = 0x6607;
    send->pat0.unk3 = playerIndex;
    for (i = 0; i <= 3; i++) {
        send->pat3_0.unkF[i] = gUnknown_030010AC[i];
    }
    send->pat3_0.unk4 = arg0;
}

void sub_8025874(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex <= 1U && !(gUnknown_03001060.unk7 & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->pat0.unk0 = 0x6608;
    send->pat0.unk3 = playerIndex;
    if (playerIndex > 1U) {
        send->pat3_0.unkF[playerIndex] = gUnknown_03001060.unk4C[playerIndex];
    }
    send->pat3_0.unk4 = arg0;
}

s16 sub_80258D4(void)
{
    u16 res = sub_8025D58();

    MultiSio_SendPlayerName();
    gUnknown_03001060.unk7 = 0;
    return (s16)res;
}

void sub_80258FC(void)
{
    sub_8025BC0();
}

s16 sub_8025908(u8 arg0)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        send->pat0.unk8[2] = 0;
        send->pat0.unk8[2] |= sub_80247D4();
        send->pat0.unk8[2] |= sub_80248F4();
        sub_8025BEC(arg0);
        return 0;
    }
}

s16 sub_8025948(u8 arg0)
{
    u8 playerIndex = gStageData.playerIndex;
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        send->pat3_0.unkF[playerIndex] = 0xFF;
        send->pat0.unk8[2] = 0;
        send->pat0.unk8[2] |= sub_80247D4();
        send->pat0.unk8[2] |= sub_80248F4();
        sub_8025C64(arg0);
        return 1;
    }
}

s16 sub_8025998(void)
{
    u8 unk7 = gUnknown_03001060.unk7;
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025770();
    if (unk7 != 3 && unk7 != 7 && unk7 != 0xF) {
        return 0;
    } else {
        union MultiSioData *recv = &gMultiSioRecv[1];
        gUnknown_03001060.unk4C[1] = recv->pat3_0.unk4;
        if (recv->pat0.unk0 == 0x6606 || recv->pat0.unk0 == 0x6607) {
            return 1;
        }
    }
    return 0;
}

void sub_80259EC(void)
{
    sub_8025BC0();
}

s16 sub_80259F8(u8 arg0)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    {
        union MultiSioData *send = &gMultiSioSend;
        send->pat0.unk8[2] = 0;
        send->pat0.unk8[2] |= sub_80247D4();
        send->pat0.unk8[2] |= sub_80248F4();
        sub_80257AC(arg0);
        return 0;
    }
}

s16 sub_8025A38(void)
{
    u8 unk7 = gUnknown_03001060.unk7;
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025CD8();
    if (unk7 == 3 || unk7 == 7 || unk7 == 0xF) {
        s32 bit = (unk7 >> 3) & 1;
        union MultiSioData *recv = &gMultiSioRecv[1];
        if (bit) {
            recv += 2;
        }
        if (recv->pat0.unk0 == 0x660A || recv->pat0.unk0 == 0x660B) {
            return 1;
        }
    }
    return 0;
}

s16 sub_8025A90(void)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D00();
    return 0;
}

s16 sub_8025AA8(void)
{
    s16 var_r0;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    var_r0 = sub_802610C();
    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D10();
    if ((gMultiSioStatusFlags & 1) && (gMultiSioRecv[0].pat0.unk0 == 0x660D)) {
        return 1;
    }
    return 0;
}

s16 sub_8025AFC(void)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D20(gUnknown_03001060.unk50);
    if ((gMultiSioStatusFlags & 1) && (gMultiSioRecv[0].pat0.unk0 == 0x660D)) {
        return 1;
    }
    return 0;
}

s16 sub_8025B48(void)
{
    s16 var_r0 = sub_802610C();

    if (var_r0 < 0) {
        return var_r0;
    }
    sub_8025D48();
    if (gMultiSioRecv[0].pat0.unk0 > 0x660FU) {
        return 1;
    }
    return 0;
}

void sub_8025B78(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->pat0.unk8[2] = 0;
    send->pat0.unk8[2] |= sub_80247D4();
    send->pat0.unk8[2] |= sub_80248F4();
}

void sub_8025BA0(void)
{
    gMultiSioSend.pat0.unk0 = 0x6601;
}

void sub_8025BB0(void)
{
    gMultiSioSend.pat0.unk0 = 0x6602;
}

void sub_8025BC0(void)
{
    union MultiSioData *send = &gMultiSioSend;
    send->pat0.unk0 = 0x6603;
    send->pat0.unk3 = 0;
    send->pat3_0.unk4 = 0;
    send->pat1.unk6 = 0;
    send->pat3.unk8 = 0;
    send->pat0.unk8[2] = 0;
    send->pat0.unkF = 0xFF;
    send->pat4.unk10 = -1;
    send->pat4.unk11 = -1;
    send->pat4.unk12 = -1;
}

void sub_8025BEC(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk0 = 0x6603;
    send->pat0.unk3 = playerIndex;
    send->pat3_0.unkF[playerIndex] = 0xFF;
    send->pat3_0.unk4 = arg0;
}

void sub_8025C20(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk0 = 0x6603;
    send->pat0.unk3 = playerIndex;
    send->pat3_0.unkF[playerIndex] = gUnknown_03001060.unk4C[playerIndex];
    send->pat3_0.unk4 = arg0;
}

void sub_8025C64(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk0 = 0x6605;
    send->pat0.unk3 = playerIndex;
    send->pat3_0.unk4 = arg0;
}

void sub_8025C8C(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex <= 1U && !(gUnknown_03001060.unk7 & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->pat0.unk0 = 0x6605;
    send->pat0.unk3 = playerIndex;
    send->pat3_0.unk4 = arg0;
}

void sub_8025CD8(void)
{
    union MultiSioData *send = &gMultiSioSend;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->pat0.unk3 = playerIndex;
    send->pat0.unk0 = 0x660A;
}

void sub_8025D00(void)
{
    gMultiSioSend.pat0.unk0 = 0x660B;
}

void sub_8025D10(void)
{
    gMultiSioSend.pat0.unk0 = 0x660C;
}

void sub_8025D20(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    send->pat0.unk0 = 0x660D;
    send->pat3_0.filler5[0] = arg0;
}

void sub_8025D34(u8 arg0)
{
    union MultiSioData *send = &gMultiSioSend;
    send->pat0.unk0 = 0x660E;
    send->pat3_0.filler5[0] = arg0;
}

void sub_8025D48(void)
{
    gMultiSioSend.pat0.unk0 = 0x660F;
}

s16 sub_8025D58(void)
{
    s16 i;
    u32 flags;

    sub_80260F0();
    DmaFill32(3, 0, &gMultiSioSend, sizeof(gMultiSioSend));
    DmaFill32(3, 0, gMultiSioRecv, sizeof(gMultiSioRecv));
    DmaFill32(3, 0, &gUnknown_03001060, 4);

    for (i = 0; i < 4; i++) {
        gUnknown_03001060.unk4C[i] |= 0xFF;
        gUnknown_03001060.filler0[i] = 0;
    }
    MultiSioInit(0);
    flags = MultiSioMain(&gMultiSioSend, gMultiSioRecv, 0);
    gMultiSioStatusFlags = flags;
    gStageData.playerIndex = SIO_MULTI_CNT->id;
    gMultiSioEnabled = 1;
    if (flags & 0x80) {
        MultiSioStart();
    }
    return gStageData.playerIndex;
}

s16 sub_8025E24(u8 arg0)
{
    Struct_03001060 *strc = &gUnknown_03001060;
    s32 var_r6 = 0;
    u8 unk7;
    union MultiSioData *recv;

    if (0x81 & gMultiSioStatusFlags) {
        if (!(gMultiSioStatusFlags & (1 << arg0))) {
            u8 val = ++strc->filler0[arg0];
            if (val > 0xB4U) {
                return -2;
            }
        } else {
            strc->filler0[arg0] = 0;
        }
    }
    if (0x100 & gMultiSioStatusFlags) {
        var_r6 = 1;
    }
    recv = gMultiSioRecv;
    unk7 = gUnknown_03001060.unk7;
    if ((0x1000 & gMultiSioStatusFlags) || (var_r6 != 0 && !(gMultiSioStatusFlags & 1) && recv->pat0.unk0 != 0)
        || (unk7 != 0 && unk7 != (gMultiSioStatusFlags & 0xF))) {
        strc->filler0[6] += 1;
        if (strc->filler0[6] >= ((s8)strc->filler0[4] + 8)) {
            return -1;
        }
    } else {
        strc->filler0[6] = 0;
    }
    if ((s8)strc->filler0[4] > 0) {
        strc->filler0[4]--;
    } else if ((s8)strc->filler0[4] < 0) {
        strc->filler0[4]++;
    }
    return 0;
}

void sub_8025EEC(void)
{
    SioStuffX_90 *strc90;
    Background *bg;

    gTilemapsRef = (void *)gTilemaps;
    gStageData.language = LOADED_SAVE->language;
    strc90 = TASK_DATA(TaskCreate(Task_90_8026080, sizeof(SioStuffX_90), 0x2000U, 0U, NULL));
    strc90->unk8C = 0x12C;
    gDispCnt = 0x340;
    strc90->fade.window = 0;
    strc90->fade.flags = 2;
    strc90->fade.brightness = 0;
    strc90->fade.speed = 0x400;
    strc90->fade.bldCnt = 0xFF;
    strc90->fade.bldAlpha = 0;
    ScreenFadeUpdateValues(&strc90->fade);
    gBgCntRegs[0] = 0x1F0D;
    gBgCntRegs[1] = 0x1708;
    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBgScrollRegs[1][0] = 0;
    gBgScrollRegs[1][1] = 0;
    bg = &strc90->bg4C;
    bg->graphics.dest = (void *)0x0600C000;
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)0x0600F800;
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = 0x18A;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 0x20;
    bg->targetTilesY = 0x20;
    bg->paletteOffset = 0;
    bg->flags = 0;
    DrawBackground(bg);
    bg = &strc90->bgC;
    bg->graphics.dest = (void *)0x06008000;
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)0x0600B800;
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = gStageData.language + 0x183;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 0x20;
    bg->targetTilesY = 0x20;
    bg->paletteOffset = 0;
    bg->flags = 0x11;
    DrawBackground(bg);
    m4aMPlayAllStop();
    m4aSongNumStart(0x64U);
    gFlags &= ~0x4000;
    gFlags &= ~0x8000;
    m4aSoundVSyncOn();
    sub_8001E84();
    gMultiSioEnabled = 0;
    MultiSioStop();
    MultiSioInit(0U);
}

void Task_90_8026080(void)
{
    SioStuffX_90 *strc90 = TASK_DATA(gCurTask);
    ScreenFade *fade = &strc90->fade;
    s32 temp_r2;

    if ((UpdateScreenFade(fade) << 0x18) != 0) {
        temp_r2 = strc90->unk8C - 1;
        strc90->unk8C = temp_r2;
        if (((3 & gPressedKeys) != 0) || ((temp_r2 << 0x10) == 0)) {
            fade->window = 0;
            fade->flags = 1;
            fade->brightness = 0;
            fade->speed = 0x400;
            fade->bldCnt = 0xFF;
            fade->bldAlpha = 0;
            ScreenFadeUpdateValues(fade);
            gCurTask->main = Task_90_802618C;
        }
    }
}

void sub_80260F0(void)
{
    gMultiSioEnabled = 0;
    MultiSioStop();
    MultiSioInit(0U);
}

s16 sub_802610C(void)
{
    u32 id = SIO_MULTI_CNT->id;

    if (gStageData.playerIndex != id) {
        return -1;
    }
    return sub_8025E24(gStageData.playerIndex);
}

void sub_802613C(void)
{
    gFlags &= 0xFFFFFBFF;
    TaskCreate(Task_8026178, 0U, 0x2000U, 0U, NULL);
}

void sub_802616C(u8 arg0)
{
    gUnknown_03001060.filler0[4] = arg0;
}

void Task_8026178(void)
{
    sub_8001D58(sub_8025EEC, 0);
}

void Task_90_802618C(void)
{
    SioStuffX_90 *strc90 = TASK_DATA(gCurTask);
    if ((UpdateScreenFade(&strc90->fade) << 0x18) != 0) {
        LaunchTitleScreen();
    }
}

// TODO: Fake-match
void sub_80261B0(void)
{
    s16 i;

    gUnknown_03001CC0[0][0] = (gUnknown_03001CC0[0][0] + 1) & 3;
    gUnknown_03001CC0[0][1] = 0;
    for (i = 0; i < 8; i++) {
        gUnknown_03001CC0[i][2] |= 0xFF;
    }
    for (i = 0; i < 4; i++) {
        gPlayers[i].charFlags.unk2C_08 = 0;
        gPlayers[i].charFlags.unk2C_10 = 0;
        gPlayers[i].charFlags.unk2C_20 = 1;
    }
    gMultiSioSend.pat4.unk12 = 0xFF;
    for (i = 0; i < 4; i++) {
        union MultiSioData *recv = &gMultiSioRecv[i];
        recv->pat4.unk12 |= 0xFF;
    }
}
