#include "global.h"
#include "core.h"
#include "flags.h"
#include "multi_boot.h"
#include "multi_sio.h"
#define sub_80275B8 sub_80275B8_hdr
#include "multi_sio_stuff.h"
#undef sub_80275B8
#include "sio32_multi_load.h"
#include "bg_triangles.h"
#include "code_0_1.h"
#include "trig.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"
#include "data/sprite_tables.h"
#include "game/game.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/sa3/bosses/eggman_escape.h"
#include "game/interactables/bonus_game_ui.h"
#include "game/game_over.h"
#include "constants/animations.h"
#include "constants/songs.h"
#include "constants/zones.h"

typedef struct {
    u8 unk0;
    u8 unk1;
    u8 unk2;
    u8 unk3;
} RectU8;

PACKED(Cmd5_80274F4, {
    u8 unk0;
    u16 unk1;
    u16 unk3;
});

PACKED(Cmd5_8027538, {
    u8 unk0;
    s32 unk1;
});

PACKED(Cmd5_8027674, {
    u8 unk0;
    u8 unk1;
    u8 unk2;
    u16 unk3;
});

typedef struct {
    u8 filler0[4];
    s8 *unk4;
    s8 *unk8;
} EntitiesManagerData;

typedef struct {
    /* 0x00 */ u16 cmd;
    /* 0x02 */ u16 timer;
    /* 0x04 */ u16 x;
    /* 0x06 */ u16 y;
    /* 0x08 */ u32 moveState;
    /* 0x0C */ u16 anim2 : 11;
    /* 0x0D */ u16 state1 : 5;
    /* 0x0E */ u16 rings : 10;
    /* 0x0F */ u16 unkE_10 : 5;
    /* 0x0F */ u16 layer : 1;
    /* 0x10 */ u8 unk10;
    /* 0x11 */ u8 unk11;
    /* 0x12 */ u8 unk12;
    /* 0x13 */ u8 unk13;
    /* 0x14 */ u8 raw14[4];
} SioPlayerPacket;

typedef struct {
    u8 unk0;
    u8 unk1;
    u16 unk2;
} UnkSio80278F8;

typedef struct {
    /* 0x00 */ ScreenFade fade;
    /* 0x0C */ Background bgC;
    /* 0x4C */ Background bg4C;
    /* 0x8C */ Sprite s8C;
    /* 0xB4 */ Sprite sB4;
    /* 0xDC */ u8 unkDC;
    /* 0xDD */ u8 unkDD;
    /* 0xDE */ u8 unkDE;
    /* 0xDF */ u8 unkDF;
    /* 0xE0 */ void *unkE0;
    /* 0xE4 */ u32 unkE4;
    /* 0xE8 */ u32 unkE8;
    /* 0xEC */ u32 unkEC;
    /* 0xF0 */ u16 unkF0;
    /* 0xF2 */ u16 unkF2;
} Task_F4_Data; /* size: 0xF4 */

typedef struct {
    /* 0x000 */ Background bg0;
    /* 0x040 */ Background bg40;
    /* 0x080 */ Sprite2 s80[4];
    /* 0x140 */ Sprite s140[4][5];
    /* 0x460 */ Sprite s460;
    /* 0x488 */ s16 unk488;
    /* 0x48A */ u8 unk48A;
    /* 0x48B */ u8 unk48B;
    /* 0x48C */ u8 unk48C;
    /* 0x48D */ u8 unk48D;
    /* 0x48E */ u8 unk48E[4];
    /* 0x492 */ u8 unk492;
} Task_80288F0_Data; /* size: 0x494 */

extern RectU8 gUnknown_03000970[4];
extern const void *const gUnknown_080CEED8[];
extern void *const gUnknown_080CEF08[];
extern const u16 gUnknown_080CEF2C[6][3];
extern const u16 gUnknown_080CEF50[4];
extern Tilemap *gUnknown_080D1C0C[];
extern u8 gUnknown_02035000[0xA000];
extern u8 gUnknown_08E5C244[];
extern u8 gUnknown_08E5F6B0[];
extern u8 gUnknown_03001CC0[8][5];

extern void sub_80C6168(void);
extern void LaunchChaoMenu(s16 arg0, u8 arg1);
extern s16 sub_8025D58(void);
extern void sub_80260F0(void);
extern s16 sub_802610C(void);
extern void sub_802613C(void);
extern void sub_80022E8(s16 level);
extern void sub_8004D30(void);
extern void sub_800341C(void);
extern void sub_8002414(void);
extern void Task_800303C(void);
extern s32 Player_8015D7C(Player *p);
extern void PlayRingCollectSE(void);
extern void AddLives(u16 count);
extern void sub_8017A58(Player *p);
extern void sub_80179BC(Player *p);
extern void sub_800ED50(Player *p);

void sub_8026254(Player *p);
void sub_8026478(void);
s32 sub_80264F0(void);
void sub_8026720(void);
void sub_80267E8(void);
void sub_8026850(void);
u16 sub_80268B8(u16 arg0);
void sub_8026AB8(void *arg0);
void sub_8026B10(s16 arg0);
void sub_80274AC(u16 arg0, u16 arg1);
void sub_8027538(s32 arg0);
void sub_8027578(s32 arg0);
void sub_80275B8(u8 level, u8 arg1, u8 arg2);
void sub_80275F0(u8 arg0, s8 arg1, u8 arg2);
void sub_8027620(u32 arg0, u32 arg1);
void sub_8027658(void);
void sub_802773C(u16 arg0, u16 arg1);
void sub_8027768(u16 arg0, u16 arg1);
void sub_80277AC(u16 arg0, u16 arg1);
void sub_80277F0(u16 arg0, u16 arg1);
void sub_8027834(void);
void sub_802785C(void);
void sub_8027878(u8 arg0);
void sub_802789C(void);
void sub_80278C4(void);
void sub_80278DC(void);
void sub_80278F8(UnkSio80278F8 *arg0);
void sub_8027904(void);
void sub_8027908(void);
void sub_802790C(u16 arg0, u16 arg1);
void sub_8027960(void);
void Task_F4_8027ADC(void);
void sa2__sub_8081604(void);
void sub_8027D3C(void);
void sa2__sub_8081A5C(void);
void Task_F4_8027E70(void);
void sub_8027FD4(Task_F4_Data *data);
void sub_80280AC(Task_F4_Data *data);
void sub_8028160(Task_F4_Data *data);
void sub_8028338(void);
void Task_F4_80283CC(void);
void Task_F4_8028418(void);
void sub_8028448(void);
void sub_8028478(void);
void Task_F4_80284A4(void);
void sub_80284E8(Task_F4_Data *data);
s16 sub_8028530(void);
s8 sa2__sub_8081D70(void);
void sub_80285A0(s16 arg0);
s32 sa2__sub_8081E38(void *unused, u16 arg1);
void sa2__sub_8081E90(Task_F4_Data *arg0);
void sub_8028688(void);
void sub_8028708(void);
void sub_8028770(void);
void sub_80287B8(void);
void sub_80287CC(void);
void sub_8028850(void);
void Task_80288F0(void);
void Task_8028AA4(void);
void sub_8028C94(void);
void sub_8028DEC(Task_80288F0_Data *data);
void sub_8029150(u8 arg0, u8 arg1, s16 arg2);
void sub_80292C8(Task_80288F0_Data *data);
void sub_8029324(void);
s16 sub_8029368(void);
u8 sub_80293BC(void);
void Task_8029648(void);
void TaskDestructor_8029774(Task *t);

void sub_8026254(Player *p)
{
    s32 y;
    s16 i;
    union MultiSioData *send = &gMultiSioSend;

    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK && send->pat0.unk0 == 0x600E) {
        return;
    }
    if (gStageData.unk4 == 4) {
        sub_8026720();
        return;
    }
    if (send->pat0.unk0 == 0x68FC) {
        return;
    }
    if (gStageData.unk4 == 5) {
        if (send->pat0.unk0 != 0x68E0 && send->pat0.unk0 != 0x68E8) {
            send->pat0.unk0 = 0x68E0;
        }
    } else if (gStageData.unk4 == 8) {
        send->pat0.unk0 = 0x68FA;
    } else if (gStageData.unk4 == 1) {
        send->pat0.unk0 = 0x6801;
    } else if (gStageData.unk4 == 2) {
        send->pat0.unk0 = 0x6802;
    } else if (gStageData.unk4 == 7) {
        send->pat0.unk0 = 0x68FE;
    } else {
        send->pat0.unk0 = 0x6810;
    }

    send->pat4.x = gStageData.timer;
    send->pat1.unk4 = (s32)p->qWorldX >> 8;
    y = p->qWorldY;
    if (y < 0) {
        y = 0;
    } else {
        y >>= 8;
    }
    send->pat1.unk6 = y;
    send->pat3.unk8 = p->moveState;
    ((SioPlayerPacket *)send)->anim2 = p->charFlags.anim2;
    ((SioPlayerPacket *)send)->state1 = p->charFlags.state1;
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP && gStageData.act == ACT_BONUS_CAPSULE) {
            ((SioPlayerPacket *)send)->rings = gStageData.unk8C;
        } else {
            ((SioPlayerPacket *)send)->rings = gStageData.rings;
        }
    } else {
        ((SioPlayerPacket *)send)->rings = p->charFlags.anim0;
    }
    ((SioPlayerPacket *)send)->unkE_10 = p->unk13C >> 4;
    ((SioPlayerPacket *)send)->layer = p->layer & 1;
    send->pat4.unk10 = (u16)p->qSpeedGround >> 8;
    send->pat4.unk11 = p->unk26;

    if (send->pat0.unk0 == 0x68E0 || send->pat0.unk0 == 0x68E8) {
        sub_80278C4();
        return;
    }

    if (gUnknown_03001CC0[0][1] == 0) {
        if (gUnknown_03001CC0[0][2] != 0xFF) {
            u8 next = (gUnknown_03001CC0[0][0] + 1) & 3;
            gUnknown_03001CC0[0][0] = next;
            send->pat4.unk12 = (next << 6) | gUnknown_03001CC0[0][2];
            send->pat4.unk13 = gUnknown_03001CC0[0][3];
            send->raw[0x14] = gUnknown_03001CC0[0][4];
            send->raw[0x15] = gUnknown_03001CC0[1][0];
            send->raw[0x16] = gUnknown_03001CC0[1][1];
            gUnknown_03001CC0[0][1] = 6;
            for (i = 0; i <= 6; i++) {
                if (gUnknown_03001CC0[i + 1][2] == 0xFF) {
                    gUnknown_03001CC0[i][2] = 0xFF;
                    break;
                }
                gUnknown_03001CC0[i][2] = gUnknown_03001CC0[i + 1][2];
                gUnknown_03001CC0[i][3] = gUnknown_03001CC0[i + 1][3];
                gUnknown_03001CC0[i][4] = gUnknown_03001CC0[i + 1][4];
#ifndef NON_MATCHING
                gUnknown_03001CC0[i][5] = gUnknown_03001CC0[i + 1][5];
                gUnknown_03001CC0[i][6] = gUnknown_03001CC0[i + 1][6];
#else
                gUnknown_03001CC0[i + 1][0] = gUnknown_03001CC0[i + 2][0];
                gUnknown_03001CC0[i + 1][1] = gUnknown_03001CC0[i + 2][1];
#endif
            }
            gUnknown_03001CC0[7][2] = 0xFF;
            return;
        }
        send->pat4.unk12 = 0xFF;
        return;
    }
    gUnknown_03001CC0[0][1]--;
}

void sub_8026478(void)
{
    if (gStageData.unk4 == 2) {
        if (gStageData.playerIndex == 0) {
            s16 i;
            for (i = 1; i < 4; i++) {
                if ((gUnknown_03001060.unk7 >> i) & 1) {
                    union MultiSioData *recv = &gMultiSioRecv[i];
                    if (recv->pat0.unk0 != 0x6802) {
                        return;
                    }
                }
            }
            gStageData.unk4 = 3;
        } else if (gMultiSioRecv[0].pat0.unk0 == 0x6810) {
            gStageData.unk4 = 3;
        }
    }
}

s32 sub_80264F0(void)
{
#ifndef NON_MATCHING // TODO: Fake-match
    Player *p = &gPlayers[gStageData.playerIndex];
    s16 i;
    register StageData *taskBase asm("r0");
    s32 chk;
    u16 *lt;
    StageData *sd7;

    chk = sub_802610C() << 16;
    asm("" : "+r"(chk));
    {
        register StageData *sd_init asm("r3") = &gStageData;
        asm("" : "+r"(sd_init));
        if (chk != 0) {
            sub_802613C();
            return -1;
        }
        i = 0;
        lt = &sd_init->levelTimer;
        asm("" : "+r"(lt));
        sd7 = sd_init;
        asm("" : "+r"(sd7));
    }
    do {
        Player *pl = &gPlayers[i];
        if ((((u8 *)pl)[0x2B] & 0x1C) == 0xC) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            register StageData *sd3 asm("r3");
            s32 cmd = recv->pat0.unk0;

            if (cmd == 0x68E0) {
                goto case_68E0;
            }
            if (cmd > 0x68E0) {
                goto gt_68E0;
            }
            if (cmd > 0x6802) {
                goto gt_6802;
            }
            {
                register s32 c_01 asm("r0");
                c_01 = 0x6801;
                asm("" : "+r"(c_01));
                if (cmd >= c_01) {
                    return 1;
                }
            }
            if (cmd == 6) {
                goto case_6;
            }
            sd3 = &gStageData;
            asm("" : "+r"(sd3));
            goto check_coop;

gt_6802:
            if (cmd == 0x68D0) {
                goto case_68D0;
            }
            if (cmd == 0x68D1) {
                goto case_68D1;
            }
            sd3 = &gStageData;
            asm("" : "+r"(sd3));
            goto check_coop;

gt_68E0:
            if (cmd == 0x68FC) {
                goto case_68FC;
            }
            if (cmd > 0x68FC) {
                goto gt_68FC;
            }
            if (cmd == 0x68E8) {
                goto case_68E8;
            }
            if (cmd == 0x68FA) {
                goto case_68FA;
            }
            sd3 = &gStageData;
            asm("" : "+r"(sd3));
            goto check_coop;

gt_68FC:
            if (cmd == 0x68FE) {
                goto case_68FE;
            }
            if (cmd == 0x68FF) {
                return 1;
            }
            sd3 = &gStageData;
            asm("" : "+r"(sd3));
            goto check_coop;

case_68FC:
            sub_8004D30();
            return 1;

case_68E0:
            {
                register u32 unk4 asm("r1");
                {
                    register StageData *s0 asm("r0") = &gStageData;
                    asm("" : "+r"(s0));
                    unk4 = s0->unk4;
                    asm("" : "+r"(unk4));
                    sd3 = s0;
                    asm("" : "+r"(sd3));
                }
                if (unk4 <= 1) {
                    return 0;
                }
                if (unk4 <= 4) {
                    sd3->unk4 = 5;
                    if (sd3->gameMode == GAME_MODE_MP_MULTI_PACK) {
                        sd3->unk5 = recv->pat4.unk12;
                        *lt = recv->patU.levelTimer;
                        taskBase = sd3;
                        goto set_task90;
                    } else {
                        *lt = recv->patU.levelTimer;
                        p->qSpeedGround = 0;
                        if (sd3->act == 7) {
                            Player_800613C(p);
                        } else {
                            Player_8005DAC(p);
                        }
                    }
                    return 1;
                }
                if (unk4 == 5) {
                    *lt = recv->patU.levelTimer;
                }
                goto check_coop;
            }

case_6:
            if (sd7->unk4 <= 1) {
                return 0;
            }
            return 1;

case_68E8:
            sd7->unk5 = recv->pat4.unk12;
            taskBase = sd7;
set_task90:
            taskBase->task90->main = Task_800303C;
            return 1;

case_68D0:
            if (gStageData.unk4 == 3) {
                if (gStageData.unkB9 == 0) {
                    gStageData.unkB9 = recv->pat4.unk10;
                    sub_800341C();
                } else {
                    if (gStageData.unkB9 > recv->pat4.unk10 && recv->pat4.unk10 != 0) {
                        gStageData.unkB9 = recv->pat4.unk10;
                    }
                }
            }
case_68D1:
            {
                u8 unk12 = recv->pat4.unk12;
                sd3 = &gStageData;
                asm("" : "+r"(sd3));
                if (unk12 == 0xFF) {
                    *lt = recv->pat4.unk13 | (recv->raw[0x14] << 8);
                }
            }
            goto check_coop;

case_68FE:
            if (sd7->unk4 != 7) {
                sub_8002414();
                SetPlayerCallback(p, Player_800DF9C);
            }
            return 1;

case_68FA:
            if ((u8)(gStageData.unk4 - 3) <= 1) {
                p->qSpeedGround = 0;
                gStageData.unk4 = 8;
                p->moveState &= ~0x10000000;
                SetPlayerCallback(p, Player_800EB4C);
            }
            return 1;

check_coop:
            if (sd3->gameMode == GAME_MODE_MP_STORY_COOP && (recv->pat3.unk8 & 0x100)) {
                return 1;
            }
        }
    } while (++i <= 3);

    return 0;
#else
    Player *p = &gPlayers[gStageData.playerIndex];
    s16 i;
    StageData *taskBase;

    if (sub_802610C() != 0) {
        sub_802613C();
        return -1;
    }

    i = 0;
    do {
        Player *pl = &gPlayers[i];
        if ((((u8 *)pl)[0x2B] & 0x1C) == 0xC) {
            union MultiSioData *recv = &gMultiSioRecv[i];

            switch (recv->pat0.unk0) {
                case 0x6801:
                case 0x6802:
                case 0x68FF:
                    return 1;
                case 0x68FC:
                    sub_8004D30();
                    return 1;
                case 0x68E0:
                    if (gStageData.unk4 <= 1) {
                        return 0;
                    }
                    if (gStageData.unk4 <= 4) {
                        gStageData.unk4 = 5;
                        if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                            gStageData.unk5 = recv->pat4.unk12;
                            gStageData.levelTimer = recv->patU.levelTimer;
                            taskBase = &gStageData;
                            goto set_task90;
                        } else {
                            gStageData.levelTimer = recv->patU.levelTimer;
                            p->qSpeedGround = 0;
                            if (gStageData.act == 7) {
                                Player_800613C(p);
                            } else {
                                Player_8005DAC(p);
                            }
                        }
                        return 1;
                    }
                    if (gStageData.unk4 == 5) {
                        gStageData.levelTimer = recv->patU.levelTimer;
                    }
                    break;
                case 0x6:
                    if (gStageData.unk4 > 1) {
                        return 1;
                    }
                    return 0;
                case 0x68E8:
                    gStageData.unk5 = recv->pat4.unk12;
                    taskBase = &gStageData;
set_task90:
                    taskBase->task90->main = Task_800303C;
                    return 1;
                case 0x68D0:
                    if (gStageData.unk4 == 3) {
                        if (gStageData.unkB9 == 0) {
                            gStageData.unkB9 = recv->pat4.unk10;
                            sub_800341C();
                        } else {
                            if (gStageData.unkB9 > recv->pat4.unk10 && recv->pat4.unk10 != 0) {
                                gStageData.unkB9 = recv->pat4.unk10;
                            }
                        }
                    }
                    if (recv->pat4.unk12 == 0xFF) {
                        gStageData.levelTimer = recv->pat4.unk13 | (recv->raw[0x14] << 8);
                    }
                    break;
                case 0x68D1:
                    if (recv->pat4.unk12 == 0xFF) {
                        gStageData.levelTimer = recv->pat4.unk13 | (recv->raw[0x14] << 8);
                    }
                    break;
                case 0x68FE:
                    if (gStageData.unk4 != 7) {
                        sub_8002414();
                        SetPlayerCallback(p, Player_800DF9C);
                    }
                    return 1;
                case 0x68FA:
                    if ((u8)(gStageData.unk4 - 3) <= 1) {
                        p->qSpeedGround = 0;
                        gStageData.unk4 = 8;
                        p->moveState &= ~0x10000000;
                        SetPlayerCallback(p, Player_800EB4C);
                    }
                    return 1;
            }

            if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP && (recv->pat3.unk8 & 0x100)) {
                return 1;
            }
        }
    } while (++i <= 3);

    return 0;
#endif
}

void sub_8026720(void)
{
    Player *p = &gPlayers[gStageData.playerIndex];
    SioPlayerPacket *send = (SioPlayerPacket *)&gMultiSioSend;

    if (gStageData.unkB9 == (1 << gStageData.playerIndex)) {
        send->cmd = 0x68D0;
    } else {
        send->cmd = 0x68D1;
    }
    send->timer = gStageData.timer;
    send->x = (s32)p->qWorldX >> 8;
    send->y = (s32)p->qWorldY >> 8;
    send->moveState = p->moveState;
    send->anim2 = p->charFlags.anim2;
    send->state1 = p->charFlags.state1;
    send->rings = gStageData.rings;
    send->unkE_10 = 0;
    send->unk10 = gStageData.unkB9;
    send->unk11 = p->unk26;
    if (send->unk12 == 0xFF) {
        send->unk13 = gStageData.levelTimer;
        send->raw14[0] = (u16)gStageData.levelTimer >> 8;
    }
}

void sub_80267E8(void)
{
    u8 sp0[4];
    Player *p = &gPlayers[gStageData.playerIndex];
    u8 res = Player_8015D7C(p);

    sp0[0] = 0x38;
    sp0[1] = 0x22;
    sp0[2] = res;
    sp0[3] = p->layer;
    gUnknown_03001060.unk9 &= ~(1 << (gStageData.playerIndex + 4));
    gUnknown_03001060.unk9 |= (res << (gStageData.playerIndex + 4));
    sub_8026AB8(sp0);
}

void sub_8026850(void)
{
    u8 sp0[4];
    Player *p = &gPlayers[gStageData.playerIndex];
    u8 res = Player_8015D7C(p);

    sp0[0] = 0x38;
    sp0[1] = 0xB;
    sp0[2] = res;
    sp0[3] = p->layer;
    gUnknown_03001060.unk9 &= ~(1 << (gStageData.playerIndex + 4));
    gUnknown_03001060.unk9 |= (res << (gStageData.playerIndex + 4));
    sub_8026AB8(sp0);
}

u16 sub_80268B8(u16 arg0)
{
    s16 idx = arg0;
    union MultiSioData *recv = &gMultiSioRecv[idx];
    Player *p = &gPlayers[idx];
    Player *self = &gPlayers[gStageData.playerIndex];

    if ((recv->pat0.unk0 & 0xFF00) == 0x6800) {
        s32 dx, dy;
        s32 absX, absY;
        s32 speed;

        if (idx == 0 && gStageData.playerIndex != 0) {
#ifndef NON_MATCHING
            // TODO: Fake-match
            asm("" ::: "r3");
#endif
            gStageData.timer = (u16)recv->pat4.x;
        }
        dx = (recv->pat1.unk4 << 8) - p->qWorldX;
        p->qSpeedAirX = dx;
        dy = (recv->pat1.unk6 << 8) - p->qWorldY;
        p->qSpeedAirY = dy;
        absX = p->qSpeedAirX;
        if (absX < 0) {
            absX = -absX;
        }
        absY = p->qSpeedAirY;
        if (absY < 0) {
            absY = -absY;
        }
        speed = dx;
        if (absX < absY) {
            speed = dy;
        }
        p->qSpeedGround = speed;
        if ((s16)speed == 0) {
            p->qSpeedGround = 0x10;
        }
        p->qWorldX = recv->pat1.unk4 << 8;
        p->qWorldY = recv->pat1.unk6 << 8;
        p->charFlags.anim0 = -1;
        p->charFlags.anim2 = ((SioPlayerPacket *)recv)->anim2;
        p->charFlags.state1 = ((SioPlayerPacket *)recv)->state1;
        p->unk26 = recv->pat4.unk11;
        p->qSpeedGround = recv->pat4.unk10 << 8;
        p->moveState = recv->pat3.unk8;
        p->unk13C = (p->unk13C & 0xF) | (((SioPlayerPacket *)recv)->unkE_10 * 0x10);
        p->layer = ((SioPlayerPacket *)recv)->layer;

        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP && gStageData.act == ACT_BONUS_CAPSULE) {
                if (gStageData.unk8C < ((SioPlayerPacket *)recv)->rings) {
                    gStageData.unk8C = ((SioPlayerPacket *)recv)->rings;
                }
            } else if (gStageData.zone == 8) {
                s16 idx2 = arg0;
                if (idx2 == 0) {
                    if (gStageData.rings < ((SioPlayerPacket *)recv)->rings) {
                        PlayRingCollectSE();
                    }
                    gStageData.rings = ((SioPlayerPacket *)recv)->rings;
                }
            } else if (self == p || self == &gPlayers[p->charFlags.partnerIndex]) {
                if (gStageData.unk4 != 1 && gStageData.rings < ((SioPlayerPacket *)recv)->rings && gStageData.unkBB == 0) {
                    u16 oldRings = gStageData.rings;
                    PlayRingCollectSE();
                    gStageData.rings = ((SioPlayerPacket *)recv)->rings;
                    if (gStageData.currentLevel != 0x48) {
                        if (Div(gStageData.rings, 100) != Div(oldRings, 100) && CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                            AddLives(1);
                        }
                    }
                }
            }
        } else {
            p->charFlags.anim0 = ((SioPlayerPacket *)recv)->rings;
        }
        sub_8026B10((s16)arg0);
    }

    return recv->pat0.unk0;
}

void sub_8026AB8(void *arg0)
{
    u8 *src = arg0;
    s16 i = 0;

    do {
        if (gUnknown_03001CC0[i][2] == 0xFF) {
            gUnknown_03001CC0[i][2] = src[0];
            gUnknown_03001CC0[i][3] = src[1];
            gUnknown_03001CC0[i][4] = src[2];
#ifndef NON_MATCHING
            gUnknown_03001CC0[i][5] = src[3];
            gUnknown_03001CC0[i][6] = src[4];
#else
            gUnknown_03001CC0[i + 1][0] = src[3];
            gUnknown_03001CC0[i + 1][1] = src[4];
#endif
            return;
        }
    } while (++i <= 7);
}

// TODO: Fake-match
#ifndef NON_MATCHING
typedef struct {
    u8 pad[0x2C];
    u8 b0 : 3;
    u8 b3 : 3;
    u8 b6 : 2;
} Player2C;

void sub_8026B10(s16 arg0)
{
    union {
        u8 raw[5];
        Cmd5_80274F4 cmd5;
    } sp0;
    u16 idx = arg0;
    union MultiSioData *recv = &gMultiSioRecv[(s16)idx];
    Player *p = &gPlayers[(s16)idx];
    u32 unk12 = recv->pat4.unk12;
    u32 bits67;
    u32 cmd;
    u32 bits02;
    u8 subcmd;

    if ((u8)unk12 == 0xFF) {
        return;
    }

    bits67 = (u8)unk12 >> 6;
    asm("" ::: "r3");
    cmd = unk12 & 0x38;
    bits02 = unk12 & 7;
    subcmd = recv->pat4.unk13;
    if (bits67 == ((Player2C *)p)->b3) {
        return;
    }

    switch (cmd) {
        case 0:
            return;
        case 0x8: {
            u8 *ptr = &recv->pat4.unk12;
            {
                u32 b1 = ptr[1];
                sub_802AE64(p, (s16)((ptr[2] << 8) | b1));
            }
            {
                if (p->charFlags.partnerIndex == gStageData.playerIndex) {
                    Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
                    partnerP->framesInvulnerable += 0x3C;
                    if ((s16)partnerP->framesInvulnerable > 0x78) {
                        partnerP->framesInvulnerable = 0x78;
                    }
                }
            }
        } break;
        case 0x18: {
            u8 *ptr = &recv->pat4.unk12;
            EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
            u32 b1 = ptr[1];
            u32 b2 = (ptr[2] << 8) | b1;
            u32 b3 = (ptr[3] << 16) | b2;
            s32 offset = (ptr[4] << 24) | b3;
            mgr->unk4[offset] = -3;
        } break;
        case 0x20: {
            u8 *ptr = &recv->pat4.unk12;
            EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
            if (gStageData.act == 9) {
                u32 b1 = ptr[1];
                u32 b2 = (ptr[2] << 8) | b1;
                u32 b3 = (ptr[3] << 16) | b2;
                s32 offset = (ptr[4] << 24) | b3;
                if (mgr->unk8[offset] != -2) {
                    gUnknown_03001D00++;
                    m4aSongNumStart(SE_POOF);
                }
            }
            {
                u32 b1 = ptr[1];
                u32 b2 = (ptr[2] << 8) | b1;
                u32 b3 = (ptr[3] << 16) | b2;
                s32 offset = (ptr[4] << 24) | b3;
                mgr->unk8[offset] = idx - 6;
            }
        } break;
        case 0x10: {
            u8 *ptr = &recv->pat4.unk12;
            Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
            if (&gPlayers[gStageData.playerIndex] == partnerP) {
                gStageData.unk21 = bits02;
                gStageData.unk24 = gStageData.levelTimer;
                {
                    u32 b1 = ptr[1];
                    gStageData.respawnX = (ptr[2] << 8) | b1;
                }
                {
                    u32 b1 = ptr[3];
                    gStageData.respawnY = (ptr[4] << 8) | b1;
                }
            }
        } break;
        case 0x30: {
            u8 *ptr = &recv->pat4.unk12;
            Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
            s32 camX;
            s32 camY;
            u32 ms;
            gCamera.x = (camX = ({
                             u32 _x1 = ptr[1];
                             (ptr[2] << 8) | _x1;
                         }));
            gCamera.sa2__unk10 = camX;
            {
                u32 _y1 = ptr[3];
                camY = (ptr[4] << 8) | _y1;
            }
            gCamera.y = camY;
            gCamera.sa2__unk14 = camY;
            partnerP->qWorldX = (({
                                     u32 _a = ptr[1];
                                     (ptr[2] << 8) | _a;
                                 })
                                 + 0x78)
                << 8;
            partnerP->qWorldY = ((({
                                      u32 _b = ptr[3];
                                      (ptr[4] << 8) | _b;
                                  })
                                  - partnerP->spriteOffsetY)
                                 + 0x50)
                << 8;
            ms = partnerP->moveState & ~0x10000;
            partnerP->moveState = ms;
            if ((ms & 0x100) == 0) {
                partnerP->layer = p->layer;
                partnerP->qSpeedAirX = 0x400;
                partnerP->qSpeedGround = 0x400;
                partnerP->moveState &= ~0x10000020;
                ms = partnerP->moveState;
                partnerP->sprColliding = NULL;
                if (ms & 0x800000) {
                    sub_8016F28(partnerP);
                }
                if (!(partnerP->moveState & 0x01000000)) {
                    Player_8005380(partnerP);
                }
            }
            gStageData.unkB7 = 2;
        } break;
        case 0x28: {
            u8 *ptr = &recv->pat4.unk12;
            if (idx == 0 || gStageData.playerIndex == 0) {
                {
                    u32 a = ptr[1];
                    u16 x = (ptr[2] << 8) | a;
                    u32 b = ptr[3];
                    sub_802790C(x, (ptr[4] << 8) | b);
                }
                if (gStageData.playerIndex == 0) {
                    u32 _v1 = ptr[1];
                    u16 v1 = (ptr[2] << 8) | _v1;
                    u8 b3 = ptr[3];
                    u8 b4 = ptr[4];
                    gStageData.unk8F = 1;
                    sp0.cmd5.unk0 = 0x28;
                    sp0.cmd5.unk1 = v1;
                    sp0.raw[3] = b3;
                    sp0.raw[4] = b4;
                    sub_8026AB8(&sp0.cmd5);
                }
            }
        } break;
        case 0x38:
            switch (subcmd - 1) {
                case 0: {
                    u8 *ptr = &recv->pat4.unk12;
                    Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
                    PlayerCallback cb;
                    gStageData.unkC = ptr[2];
                    gStageData.nextMapIndex = ptr[3];
                    partnerP->moveState &= ~0x10000000;
                    if (ptr[3] == 1) {
                        gStageData.zone = ptr[4];
                        cb = Player_800AE14;
                    } else {
                        cb = Player_800AD24;
                    }
                    SetPlayerCallback(partnerP, cb);
                    SetPlayerCallback(p, cb);
                } break;
                case 31: {
                    u8 *ptr = &recv->pat4.unk12;
                    if (gStageData.warpId != ptr[2] || gStageData.currentLevel != ptr[3]
                        || gStageData.zone != ptr[4]) {
                        gStageData.warpId = ptr[2];
                        gStageData.currentLevel = ptr[3];
                        gStageData.zone = ptr[4];
                        sub_8003D2C();
                        WarpToMap(gStageData.currentLevel, gStageData.warpId);
                    }
                } break;
                case 4:
                    gStageData.unkB6 = 1;
                    break;
                case 2: {
                    Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
                    if (!(partnerP->moveState & 0x100)) {
                        Player_8009518(partnerP);
                    }
                } break;
                case 6: {
                    u8 *ptr = &recv->pat4.unk12;
                    s16 i;
                    if ((ptr[2] >> gStageData.playerIndex) & 1) {
                        gStageData.rings += ptr[3];
                    }
                    i = 0;
                    asm("" ::: "r0", "r1", "r2");
                    do {
                        if ((ptr[2] >> (i & 1)) & 1) {
                            sub_8017A58(&gPlayers[i]);
                        }
                    } while (++i <= 3);
                } break;
                case 7: {
                    u8 *ptr = &recv->pat4.unk12;
                    s16 i = 0;
                    asm("" ::: "r0", "r1", "r2");
                    do {
                        if ((ptr[2] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->timerSlowItem = 0x258;
                            pl->timerSpeedup = 0;
                            pl->unk62 = 0;
                            sub_80179BC(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 8: {
                    u8 *ptr = &recv->pat4.unk12;
                    s16 i = 0;
                    asm("" ::: "r0", "r1");
                    do {
                        if ((ptr[2] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->timerSpeedup = 0x4B0;
                            pl->timerSlowItem = 0;
                            pl->unk62 = 0;
                        }
                    } while (++i <= 3);
                } break;
                case 9: {
                    u8 *ptr = &recv->pat4.unk12;
                    s16 i = 0;
                    asm("" ::: "r0", "r1", "r2");
                    do {
                        if ((ptr[2] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->unk62 = 0x258;
                            pl->timerSpeedup = 0;
                            pl->timerSlowItem = 0;
                            sub_80179BC(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 34:
                    gStageData.lives = recv->raw[0x15] - 1;
                    AddLives(1);
                    break;
                case 33:
                    gUnknown_03001060.unk8 = 0;
                    gUnknown_03001060.unk9 = 0;
                    /* fallthrough */
                case 10: {
                    register u8 *ptr asm("r2") = &recv->pat4.unk12;
                    register StageData *sd10 asm("r8") = &gStageData;
                    register u32 pIdx asm("r3") = sd10->playerIndex;
                    register Player *gpl10 asm("r9");
                    u32 selfOff;
                    Player *self;
                    register s32 flag asm("ip");
                    s32 bitSelf;
                    s32 bitHigh;
                    u32 unk9;
                    PlayerCallback cb;
                    selfOff = pIdx * sizeof(Player);
                    gpl10 = gPlayers;
                    self = (Player *)(selfOff + (uintptr_t)gpl10);
                    flag = 1;
                    if ((gUnknown_03001060.unk8 >> pIdx) & 1) {
                        flag = 0;
                    }
                    gUnknown_03001060.unk8 = (gUnknown_03001060.unk8 | (1 << pIdx)) | (bitSelf = 1 << (s16)idx);
                    bitHigh = 1 << ((s16)idx + 4);
                    gUnknown_03001060.unk9 &= ~(bitHigh | bitSelf);
                    unk9 = gUnknown_03001060.unk9;
                    if (ptr[2] != 0) {
                        unk9 |= bitHigh;
                    }
                    gUnknown_03001060.unk9 = unk9;
                    unk9 = gUnknown_03001060.unk9;
                    if (ptr[3] != 0) {
                        unk9 |= bitSelf;
                    }
                    gUnknown_03001060.unk9 = unk9;
                    cb = self->callback;
                    if (cb != Player_8008A8C && cb != Player_800ED80 && flag != 0) {
                        sub_8026850();
                        if (({
                                s32 u9 = gUnknown_03001060.unk9;
                                register StageData *sd2 asm("r2") = sd10;
                                (u9 >> (sd2->playerIndex + 4)) & 1;
                            })) {
                            Player *partnerP;
                            u32 partOff;
                            register Player *gpl_tmp asm("r3");
                            sub_800ED50(self);
                            partOff = self->charFlags.partnerIndex * sizeof(Player);
                            gpl_tmp = gpl10;
                            asm("" : "+r"(gpl_tmp));
                            partnerP = (Player *)(partOff + (uintptr_t)gpl_tmp);
                            if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                                sub_800ED50(partnerP);
                            }
                        }
                    }
                } break;
                case 32: {
                    Player *self = &gPlayers[gStageData.playerIndex];
                    if (self->callback == Player_800ED80) {
                        Player *partnerP;
                        Player_8008C1C(self);
                        partnerP = &gPlayers[self->charFlags.partnerIndex];
                        if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                            Player_8008C1C(partnerP);
                        }
                        sp0.raw[0] = 0x38;
                        sp0.raw[1] = 0x21;
                        sub_8026AB8(sp0.raw);
                    }
                } break;
                case 11:
                    sub_807A0E8(&recv->pat4.unk12, (s16)idx);
                    break;
                case 35:
                    gStageData.lives = recv->raw[0x14];
                    break;
                case 36: {
                    u8 *ptr = &recv->pat4.unk12;
                    gStageData.levelTimer = ({
                        u32 b2 = ptr[2];
                        (ptr[3] << 8) | b2;
                    });
                } break;
                case 5: {
                    u8 *ptr = &recv->pat4.unk12;
                    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                        if (gStageData.taskCheese != NULL) {
                            Player *pl = &gPlayers[ptr[2]];
                            if ((((u8 *)pl)[0x2A] & 0xF) != 1) {
                                pl->unk54 = 0x258;
                            }
                            sub_801EBC0(0, pl);
                        }
                    } else if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK && (idx == 0 || gStageData.playerIndex == 0)) {
                        if (gStageData.playerIndex != 0 || gStageData.levelTimer != 0) {
                            sub_80293E8(&gPlayers[ptr[2]]);
                            gStageData.mpOpponentPlayerIndex = ptr[2];
                        }
                        if (gStageData.playerIndex == 0) {
                            u8 ch = ptr[2];
                            sp0.raw[0] = 0x38;
                            sp0.raw[1] = 6;
                            if (gStageData.levelTimer == 0) {
                                sp0.raw[2] = gStageData.mpOpponentPlayerIndex;
                            } else {
                                sp0.raw[2] = ch;
                                gStageData.mpOpponentPlayerIndex = ch;
                            }
                            sub_8026AB8(sp0.raw);
                        }
                    }
                } break;
            }
            break;
    }

    {
        Player *gpl = gPlayers;
        Player *pl = &gpl[(s16)idx];
        ((Player2C *)pl)->b3 = bits67;
    }
    asm("" :: "r"(idx));
    asm("" :: "r"(idx));
}
#else
void sub_8026B10(s16 arg0)
{
    union {
        u8 raw[5];
        Cmd5_80274F4 cmd5;
    } sp0;
    u16 idx = arg0;
    union MultiSioData *recv = &gMultiSioRecv[(s16)idx];
    Player *p = &gPlayers[(s16)idx];
    u8 unk12 = recv->pat4.unk12;
    u32 bits67;
    u32 cmd;
    u32 bits02;
    u8 subcmd;

    if (unk12 == 0xFF) {
        return;
    }

    bits67 = unk12 >> 6;
    cmd = unk12 & 0x38;
    bits02 = unk12 & 7;
    subcmd = recv->pat4.unk13;
    if (bits67 == (((u8)(((u8 *)p)[0x2C] << 2)) >> 5)) {
        return;
    }

    switch (cmd) {
        case 0:
            return;
        case 0x8:
            sub_802AE64(p, (s16)(recv->pat4.unk13 | (recv->raw[0x14] << 8)));
            {
                u32 partner = p->charFlags.partnerIndex;
                if (partner == gStageData.playerIndex) {
                    Player *partnerP = &gPlayers[partner];
                    s16 inv = partnerP->framesInvulnerable + 0x3C;
                    partnerP->framesInvulnerable = inv;
                    if (inv > 0x78) {
                        partnerP->framesInvulnerable = 0x78;
                    }
                }
            }
            break;
        case 0x18: {
            EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
            s32 offset = recv->pat4.unk13 | (recv->raw[0x14] << 8) | (recv->raw[0x15] << 16) | (recv->raw[0x16] << 24);
            mgr->unk4[offset] = -3;
        } break;
        case 0x20: {
            EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
            if (gStageData.act == 9) {
                s32 offset = recv->pat4.unk13 | (recv->raw[0x14] << 8) | (recv->raw[0x15] << 16) | (recv->raw[0x16] << 24);
                if (mgr->unk8[offset] != -2) {
                    gUnknown_03001D00++;
                    m4aSongNumStart(SE_POOF);
                }
            }
            {
                s32 offset = recv->pat4.unk13 | (recv->raw[0x14] << 8) | (recv->raw[0x15] << 16) | (recv->raw[0x16] << 24);
                mgr->unk8[offset] = idx - 6;
            }
        } break;
        case 0x10:
            if (&gPlayers[gStageData.playerIndex] == &gPlayers[p->charFlags.partnerIndex]) {
                gStageData.unk21 = bits02;
                gStageData.unk24 = gStageData.levelTimer;
                gStageData.respawnX = recv->pat4.unk13 | (recv->raw[0x14] << 8);
                gStageData.respawnY = recv->raw[0x15] | (recv->raw[0x16] << 8);
            }
            break;
        case 0x30: {
            Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
            s32 camX = recv->pat4.unk13 | (recv->raw[0x14] << 8);
            s32 camY;
            u32 ms;
            gCamera.x = camX;
            gCamera.sa2__unk10 = camX;
            camY = recv->raw[0x15] | (recv->raw[0x16] << 8);
            gCamera.y = camY;
            gCamera.sa2__unk14 = camY;
            partnerP->qWorldX = ((recv->pat4.unk13 | (recv->raw[0x14] << 8)) + 0x78) << 8;
            partnerP->qWorldY = (((recv->raw[0x15] | (recv->raw[0x16] << 8)) - partnerP->spriteOffsetY) + 0x50) << 8;
            ms = partnerP->moveState & ~0x10000;
            partnerP->moveState = ms;
            if ((ms & 0x100) == 0) {
                partnerP->layer = p->layer;
                partnerP->qSpeedAirX = 0x400;
                partnerP->qSpeedGround = 0x400;
                ms = partnerP->moveState & ~0x10000020;
                partnerP->moveState = ms;
                partnerP->sprColliding = NULL;
                if (ms & 0x800000) {
                    sub_8016F28(partnerP);
                }
                if (!(partnerP->moveState & 0x01000000)) {
                    Player_8005380(partnerP);
                }
            }
            gStageData.unkB7 = 2;
        } break;
        case 0x28:
            if (idx == 0 || gStageData.playerIndex == 0) {
                sub_802790C(recv->pat4.unk13 | (recv->raw[0x14] << 8), recv->raw[0x15] | (recv->raw[0x16] << 8));
                if (gStageData.playerIndex == 0) {
                    gStageData.unk8F = 1;
                    sp0.cmd5.unk0 = 0x28;
                    sp0.cmd5.unk1 = recv->pat4.unk13 | (recv->raw[0x14] << 8);
                    sp0.cmd5.unk3 = recv->raw[0x15] | (recv->raw[0x16] << 8);
                    sub_8026AB8(&sp0.cmd5);
                }
            }
            break;
        case 0x38:
            switch (subcmd - 1) {
                case 0: {
                    Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
                    PlayerCallback cb;
                    gStageData.unkC = recv->raw[0x14];
                    gStageData.nextMapIndex = recv->raw[0x15];
                    partnerP->moveState &= ~0x10000000;
                    if (recv->raw[0x15] == 1) {
                        gStageData.zone = recv->raw[0x16];
                        cb = Player_800AE14;
                    } else {
                        cb = Player_800AD24;
                    }
                    SetPlayerCallback(partnerP, cb);
                    SetPlayerCallback(p, cb);
                } break;
                case 31:
                    if (gStageData.warpId != recv->raw[0x14] || gStageData.currentLevel != recv->raw[0x15]
                        || gStageData.zone != recv->raw[0x16]) {
                        gStageData.warpId = recv->raw[0x14];
                        gStageData.currentLevel = recv->raw[0x15];
                        gStageData.zone = recv->raw[0x16];
                        sub_8003D2C();
                        WarpToMap(gStageData.currentLevel, gStageData.warpId);
                    }
                    break;
                case 4:
                    gStageData.unkB6 = 1;
                    break;
                case 2: {
                    Player *partnerP = &gPlayers[p->charFlags.partnerIndex];
                    if (!(partnerP->moveState & 0x100)) {
                        Player_8009518(partnerP);
                    }
                } break;
                case 6: {
                    s16 i;
                    if ((recv->raw[0x14] >> gStageData.playerIndex) & 1) {
                        gStageData.rings += recv->raw[0x15];
                    }
                    i = 0;
                    do {
                        if ((recv->raw[0x14] >> (i & 1)) & 1) {
                            sub_8017A58(&gPlayers[i]);
                        }
                    } while (++i <= 3);
                } break;
                case 7: {
                    s16 i = 0;
                    do {
                        if ((recv->raw[0x14] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->timerSlowItem = 0x258;
                            pl->timerSpeedup = 0;
                            pl->unk62 = 0;
                            sub_80179BC(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 8: {
                    s16 i = 0;
                    do {
                        if ((recv->raw[0x14] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->timerSpeedup = 0x4B0;
                            pl->timerSlowItem = 0;
                            pl->unk62 = 0;
                        }
                    } while (++i <= 3);
                } break;
                case 9: {
                    s16 i = 0;
                    do {
                        if ((recv->raw[0x14] >> i) & 1) {
                            Player *pl = &gPlayers[i];
                            pl->unk62 = 0x258;
                            pl->timerSpeedup = 0;
                            pl->timerSlowItem = 0;
                            sub_80179BC(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 34:
                    gStageData.lives = recv->raw[0x15] - 1;
                    AddLives(1);
                    break;
                case 33:
                    gUnknown_03001060.unk8 = 0;
                    gUnknown_03001060.unk9 = 0;
                    /* fallthrough */
                case 10: {
                    Player *self = &gPlayers[gStageData.playerIndex];
                    s32 flag = 1;
                    s32 bitSelf;
                    s32 bitHigh;
                    u8 unk9;
                    PlayerCallback cb;
                    if ((gUnknown_03001060.unk8 >> gStageData.playerIndex) & 1) {
                        flag = 0;
                    }
                    bitSelf = 1 << (s16)idx;
                    gUnknown_03001060.unk8 |= (1 << gStageData.playerIndex) | bitSelf;
                    bitHigh = 1 << ((s16)idx + 4);
                    gUnknown_03001060.unk9 &= ~(bitHigh | bitSelf);
                    unk9 = gUnknown_03001060.unk9;
                    if (recv->raw[0x14] != 0) {
                        unk9 |= bitHigh;
                    }
                    gUnknown_03001060.unk9 = unk9;
                    unk9 = gUnknown_03001060.unk9;
                    if (recv->raw[0x15] != 0) {
                        unk9 |= bitSelf;
                    }
                    gUnknown_03001060.unk9 = unk9;
                    cb = self->callback;
                    if (cb != Player_8008A8C && cb != Player_800ED80 && flag != 0) {
                        sub_8026850();
                        if ((gUnknown_03001060.unk9 >> (gStageData.playerIndex + 4)) & 1) {
                            Player *partnerP;
                            sub_800ED50(self);
                            partnerP = &gPlayers[self->charFlags.partnerIndex];
                            if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                                sub_800ED50(partnerP);
                            }
                        }
                    }
                } break;
                case 32: {
                    Player *self = &gPlayers[gStageData.playerIndex];
                    if (self->callback == Player_800ED80) {
                        Player *partnerP;
                        Player_8008C1C(self);
                        partnerP = &gPlayers[self->charFlags.partnerIndex];
                        if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                            Player_8008C1C(partnerP);
                        }
                        sp0.raw[0] = 0x38;
                        sp0.raw[1] = 0x21;
                        sub_8026AB8(sp0.raw);
                    }
                } break;
                case 11:
                    sub_807A0E8(&recv->pat4.unk12, (s16)idx);
                    break;
                case 35:
                    gStageData.lives = recv->raw[0x14];
                    break;
                case 36:
                    gStageData.levelTimer = recv->raw[0x14] | (recv->raw[0x15] << 8);
                    break;
                case 5:
                    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                        if (gStageData.taskCheese != NULL) {
                            Player *pl = &gPlayers[recv->raw[0x14]];
                            if ((((u8 *)pl)[0x2A] & 0xF) != 1) {
                                pl->unk54 = 0x258;
                            }
                            sub_801EBC0(0, pl);
                        }
                    } else if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK && (idx == 0 || gStageData.playerIndex == 0)) {
                        if (gStageData.playerIndex != 0 || gStageData.levelTimer != 0) {
                            sub_80293E8(&gPlayers[recv->raw[0x14]]);
                            gStageData.mpOpponentPlayerIndex = recv->raw[0x14];
                        }
                        if (gStageData.playerIndex == 0) {
                            u8 ch = recv->raw[0x14];
                            sp0.raw[0] = 0x38;
                            sp0.raw[1] = 6;
                            if (gStageData.levelTimer == 0) {
                                sp0.raw[2] = gStageData.mpOpponentPlayerIndex;
                            } else {
                                sp0.raw[2] = ch;
                                gStageData.mpOpponentPlayerIndex = ch;
                            }
                            sub_8026AB8(sp0.raw);
                        }
                    }
                    break;
            }
            break;
    }

    {
        Player *pl = &gPlayers[(s16)idx];
        ((u8 *)pl)[0x2C] = (((u8 *)pl)[0x2C] & -0x39) | (bits67 * 8);
    }
}
#endif

void sub_80274AC(u16 arg0, u16 arg1)
{
    Cmd5_80274F4 sp0;

    sp0.unk0 = 8;
    sp0.unk1 = arg0;
    sp0.unk3 = arg1;
    gStageData.unkBB = 7;
    sub_8026AB8(&sp0);
}

void sub_80274F4(u8 arg0, u16 x, s16 y)
{
    Cmd5_80274F4 sp0;

    sp0.unk0 = (arg0 & 7) | 0x10;
    sp0.unk1 = x;
    sp0.unk3 = y;
    sub_8026AB8(&sp0);
}

void sub_8027538(s32 arg0)
{
    Cmd5_8027538 sp0;
    EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
    s32 val = arg0 - (s32)(intptr_t)mgr->unk4;

    sp0.unk0 = 0x18;
    sp0.unk1 = val;
    sub_8026AB8(&sp0);
}

void sub_8027578(s32 arg0)
{
    Cmd5_8027538 sp0;
    EntitiesManagerData *mgr = TASK_DATA(gStageData.taskEntitiesManager);
    s32 val = arg0 - (s32)(intptr_t)mgr->unk8;

    sp0.unk0 = 0x20;
    sp0.unk1 = val;
    sub_8026AB8(&sp0);
}

void sub_80275B8(u8 level, u8 arg1, u8 arg2)
{
    u8 sp0[5];

    sp0[0] = 0x38;
    sp0[1] = 1;
    sp0[2] = arg2;
    if (level == 1) {
        sp0[4] = arg1;
    }
    sp0[3] = level;
    sub_8026AB8(sp0);
}

void sub_80275F0(u8 arg0, s8 arg1, u8 arg2)
{
    u8 sp0[5];

    sp0[0] = 0x38;
    sp0[1] = 0x20;
    sp0[2] = arg2;
    sp0[4] = arg1;
    sp0[3] = arg0;
    sub_8026AB8(sp0);
}

void sub_8027620(u32 arg0, u32 arg1)
{
    Cmd5_80274F4 sp0;

    sp0.unk0 = 0x30;
    sp0.unk1 = arg0;
    sp0.unk3 = arg1;
    sub_8026AB8(&sp0);
}

void sub_8027658(void)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 5;
    sub_8026AB8(sp0);
}

void sub_8027674(u8 param0, u16 param1)
{
    Cmd5_8027674 sp0;

    sp0.unk0 = 0x38;
    sp0.unk1 = 0xC;
    sp0.unk2 = param0;
    sp0.unk3 = param1;
    sub_8026AB8(&sp0);
}

void sub_80276A8(u8 charId)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 6;
    if (gStageData.playerIndex == 0 && gStageData.levelTimer == 0) {
        sp0[2] = gStageData.mpOpponentPlayerIndex;
    } else {
        sp0[2] = charId;
        gStageData.mpOpponentPlayerIndex = charId;
    }
    sub_8026AB8(sp0);
}

void sub_80276F4(u16 somePlayerFlags, u16 playerIndex)
{
    Cmd5_80274F4 sp0;

    gStageData.unk8F = 1;
    sp0.unk0 = 0x28;
    sp0.unk1 = somePlayerFlags;
    sp0.unk3 = playerIndex;
    sub_8026AB8(&sp0);
}

void sub_802773C(u16 arg0, u16 arg1)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 7;
    sp0[2] = 1 << arg0;
    sp0[3] = arg1;
    sub_8026AB8(sp0);
}

void sub_8027768(u16 arg0, u16 arg1)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 8;
    if (arg0 & 1) {
        if (arg1 == 0) {
            sp0[2] = 5;
        } else {
            sp0[2] = 0xA;
        }
    } else if (arg1 != 0) {
        sp0[2] = 5;
    } else {
        sp0[2] = 0xA;
    }
    sub_8026AB8(sp0);
}

void sub_80277AC(u16 arg0, u16 arg1)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 9;
    if (arg0 & 1) {
        if (arg1 == 0) {
            sp0[2] = 0xA;
        } else {
            sp0[2] = 5;
        }
    } else if (arg1 != 0) {
        sp0[2] = 0xA;
    } else {
        sp0[2] = 5;
    }
    sub_8026AB8(sp0);
}

void sub_80277F0(u16 arg0, u16 arg1)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 0xA;
    if (arg0 & 1) {
        if (arg1 != 0) {
            sp0[2] = 0xA;
        } else {
            sp0[2] = 5;
        }
    } else if (arg1 != 0) {
        sp0[2] = 5;
    } else {
        sp0[2] = 0xA;
    }
    sub_8026AB8(sp0);
}

void sub_8027834(void)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 0x23;
    sp0[3] = gStageData.lives;
    sub_8026AB8(sp0);
}

void sub_802785C(void)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 0x21;
    sub_8026AB8(sp0);
}

void sub_8027878(u8 arg0)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 0x24;
    sp0[2] = arg0;
    sub_8026AB8(sp0);
}

void sub_802789C(void)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 0x25;
    *(u16 *)&sp0[2] = gStageData.levelTimer;
    sub_8026AB8(sp0);
}

void sub_80278C4(void)
{
    gMultiSioSend.patU.unk12 = gStageData.unk5;
    gMultiSioSend.patU.levelTimer = gStageData.levelTimer;
}

void sub_80278DC(void)
{
    u8 sp0[4];

    sp0[0] = 0x38;
    sp0[1] = 3;
    sub_8026AB8(sp0);
}

void sub_80278F8(UnkSio80278F8 *arg0)
{
    gStageData.nextMapIndex = arg0->unk2;
}

void sub_8027904(void) { }

void sub_8027908(void) { }

void sub_802790C(u16 arg0, u16 arg1)
{
#ifndef NON_MATCHING
    // TODO: Fake-match
    register u32 base asm("r2") = (u32)gPlayers;
    Player *p = (Player *)(arg1 * sizeof(Player) + base);
#else
    Player *p = &gPlayers[arg1];
#endif
    u16 x = arg0;
    p->unk69 = x;
    gStageData.unk8F = 1;
    switch (x & 0xF0) {
        case 0x10:
            p->unk66 = 0x384;
            break;
        case 0x20:
            sub_80296F8((u8)x);
            break;
    }
}

void sub_8027960(void)
{
    s32 res;
    u8 lang;
#if PLATFORM_GBA
    u32 dataOffset;
#else
    IwramData dataOffset;
#endif
    Task_F4_Data *data;
    const void *src;

    gDispCnt = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON | DISPCNT_BG1_ON | DISPCNT_BG0_ON;
    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBgScrollRegs[1][0] = 0;
    gBgScrollRegs[1][1] = 0;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    gBgSprites_Unknown1[2] = 0;
    gBgSprites_Unknown2[2][0] = 0;
    gBgSprites_Unknown2[2][1] = 0;
    gBgSprites_Unknown2[2][2] = 0xFF;
    gBgSprites_Unknown2[2][3] = 0x40;

    gBgSprites_Unknown1[1] = 0;
    gBgSprites_Unknown2[1][0] = 0;
    gBgSprites_Unknown2[1][1] = 0;
    gBgSprites_Unknown2[1][2] = 0xFF;
    gBgSprites_Unknown2[1][3] = 0x40;

    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x40;

    res = sub_8025D58();
    if (res != 0) {
        sub_802613C();
        return;
    }

    lang = LOADED_SAVE->language;
    dataOffset = TaskCreate(Task_F4_80283CC, sizeof(Task_F4_Data), 0x1000, 0, (TaskDestructor)(intptr_t)res)->data;
    data = (Task_F4_Data *)TASK_PTR(dataOffset);
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkF0 = res;
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDC = 0;
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDD = 0;
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE0 = (void *)(src = gUnknown_080CEED8[lang * 2]);
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE4 = (uintptr_t)(gUnknown_080CEED8 + 1)[lang * 2] - (uintptr_t)src;
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE8 = res;
    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkEC = res;

    m4aSongNumStart(MUS_VS_MUSIC_1);
    sub_80280AC(data);
    sub_8027FD4(data);

    data->fade.window = res;
    data->fade.flags = 2;
    data->fade.brightness = res;
    data->fade.speed = 0x200;
    data->fade.bldCnt = 0xFF;
    data->fade.bldAlpha = res;
    ScreenFadeUpdateValues(&data->fade);

    *(s16 *)PLTT = res;
    gUnknown_03001060.filler0[3] = 0;
    gUnknown_03001060.filler0[2] = 0;
    gUnknown_03001060.filler0[1] = 0;
    gUnknown_03001060.filler0[0] = 0;
    sub_80C6168();
}

void Task_F4_8027ADC(void)
{
    Task_F4_Data *data = TASK_DATA(gCurTask);

    gUnknown_03001060.filler0[3] = 0;
    gUnknown_03001060.filler0[2] = 0;
    gUnknown_03001060.filler0[1] = 0;
    gUnknown_03001060.filler0[0] = 0;
    gMultiSioEnabled = FALSE;
    sub_80260F0();

    data->fade.window = 0;
    data->fade.flags = 1;
    data->fade.brightness = 0;
    data->fade.speed = 0x200;
    data->fade.bldCnt = 0xFF;
    data->fade.bldAlpha = 0;
    ScreenFadeUpdateValues(&data->fade);
    gCurTask->main = Task_F4_8028418;
}

void sa2__sub_8081604(void)
{
#if PLATFORM_GBA
    u32 dataOffset = gCurTask->data;
#else
    IwramData dataOffset = gCurTask->data;
#endif
    Task_F4_Data *data = (Task_F4_Data *)TASK_PTR(dataOffset);
    u16 count = sa2__sub_8081D70();
    s8 clientBit;
    s32 res;

    ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDC = count;
    if (SIO_MULTI_CNT->id != 0) {
        sub_802613C();
        return;
    }

    clientBit = gMultiBootParam.client_bit & 0xE;
    if (clientBit != 0) {
        if (gMultiBootParam.probe_count == 0 && (s16)count > 1) {
            sub_80285A0((s16)count);
            if (gPressedKeys & START_BUTTON) {
                ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDD = 1;
                gFlags |= 0x8000;
                gFlags |= 0x4000;
                m4aMPlayAllStop();
                gFlags &= ~4;
                m4aSoundVSyncOff();
                DmaStop(0);
                DmaStop(1);
                DmaStop(2);
                DmaStop(3);
                MultiBootStartMaster(&gMultiBootParam, ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE0 + 0xC0,
                                     ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE4 - 0xC0, 4, 1);
            }
        }
    } else {
        ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDD = clientBit;
        gFlags &= ~0x4000;
        gFlags &= ~0x8000;
        m4aSoundVSyncOn();
    }

    if (data->unkDD == 0 && (gPressedKeys & B_BUTTON)) {
        m4aSongNumStart(SE_ABORT);
        gCurTask->main = Task_F4_8027ADC;
        return;
    }

    res = sub_8028530();
    if (res == 0 && MultiBootCheckComplete(&gMultiBootParam) != 0) {
        union MultiSioData *recv0;
        union MultiSioData *recv1;
        union MultiSioData *recv2;
        union MultiSioData *recv3;
        sub_8028160(data);
        data->unkDE = res;
        gMultiSioSend.pat2.unk0 = res;
        recv0 = &gMultiSioRecv[0];
        recv0->pat2.unk0 = res;
        recv0[1].pat2.unk0 = res;
        recv2 = &recv0[2];
        recv2->pat2.unk0 = res;
        recv3 = &recv0[3];
        recv3->pat2.unk0 = res;
        gMultiSioSend.pat0.unk2 = res;
        gMultiSioSend.pat0.unk0 = 0xF001;
        recv0->pat0.unk2 = 0;
        recv1 = &recv0[1];
        recv1->pat0.unk2 = 0;
        recv2->pat0.unk2 = 0;
        recv3->pat0.unk2 = 0;
        gCurTask->main = sub_8028448;
    }
}

void sub_8027D3C(void)
{
    IwramData dataOffset = gCurTask->data;
    u8 *unkDE;

    MultiSioStop();
    REG_IME = 0;
    gIntrTable[INTR_INDEX_SIO] = Sio32MultiLoadIntr;
    REG_IME = 1;

    unkDE = &((Task_F4_Data *)TASK_PTR(dataOffset))->unkDE;
    if (*unkDE == 4) {
        if (LOADED_SAVE->language != 0) {
            Sio32MultiLoadInit(gMultiSioStatusFlags & 0x80, gUnknown_08E5F6B0);
        } else {
            Sio32MultiLoadInit(gMultiSioStatusFlags & 0x80, gUnknown_08E5C244);
        }
    } else {
        Sio32MultiLoadInit(gMultiSioStatusFlags & 0x80, gUnknown_080CEF08[*unkDE]);
    }

    gCurTask->main = sa2__sub_8081A5C;
    sub_8028338();
}

void sa2__sub_8081A5C(void)
{
#if PLATFORM_GBA
    u32 dataOffset = gCurTask->data;
#else
    IwramData dataOffset = gCurTask->data;
#endif
    Task_F4_Data *data = (Task_F4_Data *)TASK_PTR(dataOffset);
    u32 sp0 = 0;
    u32 *p;

    if (Sio32MultiLoadMain(&sp0) != 0) {
        gCurTask->main = sub_8028478;
    }

    p = &((Task_F4_Data *)TASK_PTR(dataOffset))->unkEC;
    if (sp0 > *p) {
        ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE8 += sp0 - *p;
        *p = sp0;
    } else if (sp0 < *p) {
        u32 v = ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE8 + 0x2000;
        v -= *p;
        ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE8 = v;
        ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE8 = v + sp0;
        *p = sp0;
    }

    sa2__sub_8081E90(data);
    sub_8028338();
}

void Task_F4_8027E70(void)
{
    struct Task *t = gCurTask;
    IwramData dataOffset = t->data;
    Task_F4_Data *data = (Task_F4_Data *)TASK_PTR(dataOffset);
    u32 status;
    s16 i;

    if ((gMultiSioStatusFlags & 0x20) && ((Task_F4_Data *)TASK_PTR(dataOffset))->unkDE <= 8) {
        t->main = sub_8027D3C;
    }

    if (gMultiSioStatusFlags & 0x10) {
        data->unkDD = 1;
    }

    gMultiSioSend.pat2.unk0 = (LOADED_SAVE->language != 0) ? 1 : 0;
    gMultiSioStatusFlags = MultiSioMain(&gMultiSioSend, gMultiSioRecv, data->unkDD);

    if (data->unkDF == 0) {
        MultiSioStart();
        data->unkDF = 1;
    }

    status = (gMultiSioStatusFlags & 0xF00) >> 8;
    for (i = 1; i <= 3; i++) {
        if (sa2__sub_8081E38(data, i) == 0) {
            sub_802613C();
            return;
        }
        if ((status << i) != 0) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 == 0x6001) {
                s16 j;
                for (j = 0; j <= 3; j++) {
                    RectU8 *r = &gUnknown_03000970[j];
                    r->unk0 = 0;
                    r->unk1 = 0;
                    r->unk2 = j;
                    r->unk3 = 0;
                }
                TasksDestroyInPriorityRange(0, 0xFFFF);
                gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
                gBgSpritesCount = 0;
                gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
                sub_8028708();
                return;
            }
        }
    }

    sa2__sub_8081E90(data);
    if (data->unkDE != gMultiSioRecv[0].pat0.unk2) {
        data->unkDE = gMultiSioRecv[0].pat0.unk2;
    }
    sub_8028338();
}

void sub_8027FD4(Task_F4_Data *data)
{
    u16 table[6][3];
    u8 *tiles = (u8 *)OBJ_VRAM0;
    s32 lang;
    Sprite *s;

    memcpy(table, gUnknown_080CEF2C, sizeof(table));
    lang = LOADED_SAVE->language;

    s = &data->s8C;
    s->tiles = tiles;
    s->anim = table[lang][0];
    s->variant = table[lang][1];
    s->prevVariant = -1;
    s->x = 120;
    s->y = 140;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);

    tiles = (table[lang][2] << 5) + tiles;
    s = &data->sB4;
    s->tiles = tiles;
    s->anim = ANIM_MP_TXT_CHARS_AND_ACTS;
    s->variant = 15;
    s->prevVariant = -1;
    s->x = 112;
    s->y = 104;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);
}

void sub_80280AC(Task_F4_Data *data)
{
    Background *bg;

    gBgCntRegs[0] = 0x1E0F;
    gBgCntRegs[1] = 0x1C0A;

    bg = &data->bgC;
    bg->graphics.dest = (void *)BG_CHAR_ADDR(3);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)BG_SCREEN_ADDR(30);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = 0x189;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 0;
    DrawBackground(bg);

    bg = &data->bg4C;
    bg->graphics.dest = (void *)BG_CHAR_ADDR(2);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)BG_SCREEN_ADDR(28);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = LOADED_SAVE->language + 0x177;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 0x11;
    DrawBackground(bg);
}

void sub_8028160(Task_F4_Data *data)
{
    u8 *tiles = (u8 *)OBJ_VRAM0;
    Background *bg;
    Sprite *s;

    gDispCnt |= DISPCNT_WIN0_ON;
    gBgCntRegs[0] = 0x1E0F;
    gBgCntRegs[1] = 0x1C0A;
    gBgScrollRegs[0][0] = 0;
    gBgScrollRegs[0][1] = 0;
    gBgScrollRegs[1][0] = -0x20;
    gBgScrollRegs[1][1] = -0x10;

    DmaFill32(3, 0, (void *)(VRAM + 0x9FE0), 0x20);
    gBgSprites_Unknown1[1] = 0xFF;
    gBgSprites_Unknown2[1][0] = 0;
    gBgSprites_Unknown2[1][1] = 0;
    gBgSprites_Unknown2[1][2] = 0xFF;
    gBgSprites_Unknown2[1][3] = 0x20;

    bg = &data->bgC;
    bg->graphics.dest = (void *)BG_CHAR_ADDR(3);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)BG_SCREEN_ADDR(30);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = 0x18C;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 30;
    bg->targetTilesY = 20;
    bg->paletteOffset = 0;
    bg->flags = 0;
    DrawBackground(bg);

    bg = &data->bg4C;
    bg->graphics.dest = (void *)BG_CHAR_ADDR(2);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)BG_SCREEN_ADDR(28);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = LOADED_SAVE->language + 0x18D;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 14;
    bg->targetTilesY = 3;
    bg->paletteOffset = 0;
    bg->flags = 1;
    DrawBackground(bg);

    gWinRegs[WINREG_WIN0H] = WIN_RANGE(0xB8, 0xD0);
    gWinRegs[WINREG_WIN0V] = WIN_RANGE(0x08, 0x98);
    gWinRegs[WINREG_WININ] = 0;
    gWinRegs[WINREG_WINOUT] = 0x13;

    s = &data->s8C;
    s->tiles = tiles;
    s->anim = ANIM_MP_SINGLEPAK_TRANSFER_SCREEN_CHAO;
    s->variant = 0;
    s->prevVariant = -1;
    s->x = 80;
    s->y = 108;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);

    tiles += 0x600;
    s = &data->sB4;
    s->tiles = tiles;
    s->anim = ANIM_MP_SINGLEPAK_TRANSFER_SCREEN_CHAO;
    s->variant = 1;
    s->prevVariant = -1;
    s->x = 112;
    s->y = 88;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);
}

void sub_8028338(void)
{
    IwramData dataOffset = gCurTask->data;
    u16 *unkF0 = &((Task_F4_Data *)TASK_PTR(dataOffset))->unkF0;
    Sprite *s;
    u16 idx;
#ifndef NON_MATCHING
    // TODO: Fake-match
    s32 tmp = *unkF0 + 1;
    s32 mask;
    asm("" : "=r"(tmp) : "0"(tmp));
    mask = ONE_CYCLE;
    *unkF0 = tmp & mask;
#else
    s32 mask = ONE_CYCLE;
    *unkF0 = (*unkF0 + 1) & mask;
#endif

    idx = (*unkF0 * 8) & mask;
    s = &((Task_F4_Data *)TASK_PTR(dataOffset))->s8C;
    s->y = (((gSineTable[idx] >> 10) + 8) >> 1) + 0x67;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    idx = ((*unkF0 * 8) + 0x20) & mask;
    s = &((Task_F4_Data *)TASK_PTR(dataOffset))->sB4;
    s->y = (((gSineTable[idx] >> 10) + 8) >> 1) + 0x5D;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void Task_F4_80283CC(void)
{
    IwramData dataOffset = gCurTask->data;

    if (UpdateScreenFade((ScreenFade *)TASK_PTR(dataOffset)) != SCREEN_FADE_RUNNING) {
        gMultiBootParam.masterp = ((Task_F4_Data *)TASK_PTR(dataOffset))->unkE0;
        gMultiBootParam.server_type = 0;
        MultiBootInit(&gMultiBootParam);
        gCurTask->main = sa2__sub_8081604;
    }
}

void Task_F4_8028418(void)
{
    if (UpdateScreenFade((ScreenFade *)TASK_DATA(gCurTask)) != SCREEN_FADE_RUNNING) {
        LaunchChaoMenu(1, 4);
        TaskDestroy(gCurTask);
    }
}

void sub_8028448(void)
{
    sub_80284E8(TASK_DATA(gCurTask));
    gCurTask->main = Task_F4_8027E70;
    MultiSioStart();
    sub_8028338();
}

void sub_8028478(void)
{
    sub_80284E8(TASK_DATA(gCurTask));
    gCurTask->main = Task_F4_80284A4;
    sub_8028338();
}

void Task_F4_80284A4(void)
{
    if (gMultiSioStatusFlags & 0x10) {
        if (gMultiSioStatusFlags & 0x40) {
            gMultiSioSend.pat0.unk2++;
        }
        gCurTask->main = Task_F4_8027E70;
    }
    Task_F4_8027E70();
    sub_8028338();
}

void sub_80284E8(Task_F4_Data *data)
{
    REG_IME = 0;
    gIntrTable[INTR_INDEX_SIO] = (IntrFunc)gMultiSioIntrFuncBuf;
    REG_IME = 1;
    MultiSioInit((gMultiSioStatusFlags & 0xF00) >> 8);
    data->unkDD = 0;
    data->unkDF = 0;
    gMultiSioStatusFlags = 0;
}

s16 sub_8028530(void)
{
    s32 res = MultiBootMain(&gMultiBootParam);

    if (res == 0x50 || res == 0x60 || res == 0x70 || res == 0x71) {
        sub_802613C();
        return 1;
    }

    return 0;
}

s8 sa2__sub_8081D70(void)
{
    s8 count = 1;
    u8 i = 1;

    do {
        if (GetBit(gMultiBootParam.response_bit, i) && GetBit(gMultiBootParam.client_bit, i)) {
            count++;
        }
        i++;
    } while (i <= 3);

    return count;
}

void sub_80285A0(s16 arg0)
{
    IwramData dataOffset = gCurTask->data;
    Sprite *s = &((Task_F4_Data *)TASK_PTR(dataOffset))->s8C;

    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    s = &((Task_F4_Data *)TASK_PTR(dataOffset))->sB4;
    s->anim = ANIM_MP_TXT_CHARS_AND_ACTS;
    s->variant = arg0 + 0xD;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

s32 sa2__sub_8081E38(void *unused, u16 arg1)
{
    if ((1 << (arg1 + 8)) & gMultiSioStatusFlags) {
        if (!((1 << arg1) & gMultiSioStatusFlags)) {
            u8 *ptr = &gUnknown_03001060.filler0[arg1];
            u8 val = (*ptr)++;
            if (val > 0xB4) {
                return 0;
            }
        } else {
            gUnknown_03001060.filler0[arg1] = 0;
        }
    }

    return 1;
}

void sa2__sub_8081E90(Task_F4_Data *arg0)
{
    u32 width = 0x90;
    u8 val = (width * arg0->unkE8) / 0x12000;
    if (val > 0x90) {
        val = 0x90;
    }
    *(u16 *)PLTT = 0;
    gWinRegs[WINREG_WIN0H] = WIN_RANGE(0xB8, 0xD0);
    gWinRegs[WINREG_WIN0V] = WIN_RANGE(0x08, 0x98 - val);
}

void sub_8028688(void)
{
    u8 i;

    CpuFill32(0, gUnknown_03000970, sizeof(gUnknown_03000970));
    CpuFill32(0, &gStageData, 0xC8);
    CURRENT_GAME_MODE = GAME_MODE_MP_SINGLE_PACK;
    gStageData.difficulty = DIFFICULTY_NORMAL;
    gStageData.playerIndex = SIO_MULTI_CNT->id;
    CpuFill32(0, &gUnknown_03001060, 0x58);

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        gUnknown_03001060.unkC[i] = i;
        gUnknown_03001060.unk4C[i] = i;
    }
}

void sub_8028708(void)
{
    gTilemapsRef = gUnknown_080D1C0C;
    gRefSpriteTables = &gSpriteTables;
    gMultiSioEnabled = TRUE;
    gFlags &= ~FLAGS_4000;
    m4aSoundVSyncOn();
    sub_8028688();
    gStageData.language = (LOADED_SAVE->language != 0) ? 1 : 0;
    sub_80287B8();
}

void sub_8028770(void)
{
    gMultiSioEnabled = TRUE;
    gFlags &= ~FLAGS_4000;
    gTilemapsRef = *(Tilemap ***)gUnknown_02035000;
    gRefSpriteTables = (SpriteTables *)0x02022000;
    sub_8025D58();
    sub_80287B8();
}

void sub_80287B8(void)
{
    gUnknown_03001060.unk7 = 0;
    sub_80287CC();
}

void sub_80287CC(void)
{
    IwramData dataOffset = TaskCreate(Task_80288F0, sizeof(Task_80288F0_Data), 0x1000, 0, NULL)->data;
    Task_80288F0_Data *data = (Task_80288F0_Data *)TASK_PTR(dataOffset);

    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk488 = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48A = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48D = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk492 = 0;

    sub_8028DEC(data);
    m4aMPlayAllStop();
    m4aSongNumStart(MUS_VS_BGM_6);
    gDispCnt &= ~DISPCNT_BG0_ON;
}

void sub_8028850(void)
{
    IwramData dataOffset = TaskCreate(Task_80288F0, sizeof(Task_80288F0_Data), 0x1000, 0, NULL)->data;
    Task_80288F0_Data *data = (Task_80288F0_Data *)TASK_PTR(dataOffset);

    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk488 = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48A = 1;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48D = 0;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk492 = sub_80293BC();

    sub_8028DEC(data);
    m4aMPlayAllStop();
    m4aSongNumStart(MUS_VS_BGM_9);
    *(u16 *)PLTT = 0;
    gBgPalette[0] = 0;
    gDispCnt &= ~DISPCNT_BG0_ON;
}

void Task_80288F0(void)
{
    IwramData dataOffset = gCurTask->data;
    Task_80288F0_Data *data = (Task_80288F0_Data *)TASK_PTR(dataOffset);
    s32 res;
#ifndef NON_MATCHING
    // TODO: Fake-match
    register union MultiSioData *send asm("r4");
#else
    union MultiSioData *send;
#endif
    union MultiSioData *recv;
    Struct_03001060 *unk3001060;

    if (sub_802610C() < 0 || (res = sub_8029368()) != 0) {
        sub_802613C();
        return;
    }

    gBldRegs.bldCnt = res;
    gBldRegs.bldY = res;
    gDispCnt = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON | DISPCNT_BG3_ON;
    unk3001060 = &gUnknown_03001060;
    unk3001060->unk7 = ((gMultiSioStatusFlags & 0xF00) >> 8) | (1 << SIO_MULTI_CNT->id);

    send = &gMultiSioSend;
    send->pat0.unk0 = 0x6001;
#ifndef NON_MATCHING
    send->pat0.unk2 = *(vu8 *)&unk3001060->unk7;
#else
    send->pat0.unk2 = unk3001060->unk7;
#endif
    send->pat0.unk3 = gStageData.language;
    send->pat3_0.filler5[0]
        = (((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C * 16)
        | ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B;
    send->pat5.filler3[1] = gStageData.mpOpponentPlayerIndex;

    sub_8029150(0, unk3001060->unk7, ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk488);
    *(u16 *)PLTT = res;

    recv = &gMultiSioRecv[0];
    if (gStageData.playerIndex != 0) {
        gStageData.mpOpponentPlayerIndex = recv->pat5.filler3[1];
        if (gStageData.language != recv->pat0.unk3) {
            Sprite *s;
            gStageData.language = recv->pat0.unk3;
            s = &((Task_80288F0_Data *)TASK_PTR(dataOffset))->s460;
            s->variant = (recv->pat0.unk3 != 0) ? 1 : 0;
            UpdateSpriteAnimation(s);
        }
    }

    if (recv->pat0.unk0 == 0x6001 || gStageData.playerIndex == 0) {
        data->unk488 += 5;
        if (data->unk488 > 390) {
            if (gStageData.playerIndex == 0) {
                vu32 rnd = PseudoRandom32();
                s16 i = rnd & 0xF;
                while (i != 0) {
                    rnd = PseudoRandom32();
                    i--;
                }
                gPseudoRandom = rnd;
            }
            data->unk492 = sub_80293BC();
            sub_80292C8(data);
            data->unk488 = 300;
            gCurTask->main = Task_8028AA4;
        }
    }
}

void Task_8028AA4(void)
{
    IwramData dataOffset = gCurTask->data;
    Task_80288F0_Data *data = (Task_80288F0_Data *)TASK_PTR(dataOffset);
#ifndef NON_MATCHING // TODO: Fake-match
    register u32 status asm("ip");
    register union MultiSioData *send asm("r3");
#else
    u32 status;
    union MultiSioData *send;
#endif

    if (sub_802610C() < 0 || sub_8029368() != 0) {
        sub_802613C();
        return;
    }

    {
        Struct_03001060 *unk = &gUnknown_03001060;
        status = (gMultiSioStatusFlags & 0xF00) >> 8;
        unk->unk7 = (1 << SIO_MULTI_CNT->id) | status;
    }
    send = &gMultiSioSend;
    send->pat0.unk0 = 0x6001;
#ifndef NON_MATCHING // TODO: Fake-match
    send->pat0.unk2 = *(vu8 *)&gUnknown_03001060.unk7;
#else
    send->pat0.unk2 = gUnknown_03001060.unk7;
#endif
    send->pat3_0.filler5[0]
        = (((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C * 16)
        | ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B;
    send->pat5.filler3[1] = gStageData.mpOpponentPlayerIndex;

    if (gStageData.playerIndex == 0) {
        u32 rnd = PseudoRandom32();
        u8 v0, v1, v2;
#ifndef NON_MATCHING // TODO: Fake-match
        register u32 m7 asm("r2") = 7;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B = rnd & m7;
        {
            u32 b = rnd >> 3;
            register u32 one asm("r0") = 1;
            b &= one;
            ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C = b;
        }
        {
            register u32 d asm("r3") = (rnd >> 6) & m7;
            ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48D = d;
        }
#else
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B = rnd & 7;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C = (rnd >> 3) & 1;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48D = (rnd >> 6) & 7;
#endif
        v0 = (rnd >> 9) & 3;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[0] = v0;
        v1 = (v0 + 1) & 3;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[1] = v1;
        v2 = (v1 + 1) & 3;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[2] = v2;
        ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[3] = (v2 + 1) & 3;
    }

    if (((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48A == 0) {
        if (status == 3 || status == 7 || status == 0xF) {
            DisplaySprite(&data->s460);
            if (gStageData.playerIndex == 0) {
                if (gPressedKeys & START_BUTTON) {
                    sub_8029324();
                }
            } else {
#ifndef NON_MATCHING // TODO: Fake-match
                register union MultiSioData *recv asm("r3") = &gMultiSioRecv[0];
#else
                union MultiSioData *recv = &gMultiSioRecv[0];
#endif
                if (recv->pat0.unk0 == 0x6002) {
                    data->unk48C = recv->pat5.filler3[0];
                    data->unk48B = recv->pat3_0.filler5[0];
                    data->unk48D = recv->pat3_0.unk4;
                    data->unk48E[0] = recv->pat5.filler3[2];
                    data->unk48E[1] = recv->pat5.filler3[3];
                    data->unk48E[2] = recv->pat4.unkA;
                    data->unk48E[3] = recv->pat4.unkB;
                    sub_8029324();
                }
            }
        } else {
            gDispCnt &= ~DISPCNT_BG0_ON;
        }
    } else {
        if (--((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk488 == 0) {
            ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48A = 0;
            m4aSongNumStart(MUS_VS_BGM_6);
        }
    }

    sub_8029150(1, gUnknown_03001060.unk7, -1);
}

void sub_8028C94(void)
{
    IwramData dataOffset = gCurTask->data;
    Task_80288F0_Data *data = (Task_80288F0_Data *)TASK_PTR(dataOffset);
    u8 mask = 0;
    u8 i;
#ifndef NON_MATCHING // TODO: Fake-match
    register union MultiSioData *send asm("r3");
    register u32 cmd asm("r1");

    asm("" ::: "r5", "r6");
#else
    union MultiSioData *send;
    u32 cmd;
#endif

    if (sub_802610C() < 0 || sub_8029368() != 0) {
        sub_802613C();
        return;
    }

    sub_8029150(1, gUnknown_03001060.unk7, -1);

    send = &gMultiSioSend;
    cmd = 0x6002;
    send->pat0.unk0 = cmd;
    send->pat0.unk2 = gUnknown_03001060.unk7;
    send->pat3_0.unk4 = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48D;
    send->pat3_0.filler5[0] = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48B;
    send->pat5.filler3[0] = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48C;
    send->pat5.filler3[2] = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[0];
    send->pat5.filler3[3] = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[1];
    send->pat4.unkA = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[2];
    send->pat4.unkB = ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk48E[3];

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        if (GetBit(gUnknown_03001060.unk7, i)) {
#ifndef NON_MATCHING // TODO: Fake-match
            register u32 off asm("r0") = i * sizeof(union MultiSioData);
            register union MultiSioData *recv asm("r3") = (union MultiSioData *)((u8 *)gMultiSioRecv + off);
#else
            union MultiSioData *recv = &gMultiSioRecv[i];
#endif
            if (recv->pat0.unk0 == cmd) {
                mask |= (1 << i);
            }
        }
    }

    if (data->unk488 != 0) {
        data->unk488--;
        return;
    }

    if (gUnknown_03001060.unk7 == mask) {
        gUnknown_03001060.unk54 = data->unk48B;
        gUnknown_03001060.unk55 = data->unk48C;
        gUnknown_03001060.unk56 = data->unk48D;
        gStageData.mpOpponentPlayerIndex = 0xFF;
        gStageData.unk8F = 0;
        gStageData.warpId = data->unk48E[gStageData.playerIndex];
        sub_800214C();
        sub_80022E8(0);
    }
}

void sub_8028DEC(Task_80288F0_Data *data)
{
#ifndef NON_MATCHING // TODO: Fake-match
    Sprite spr;
    u16 anims[4];
    register Background *bg40 asm("r6") = &data->bg40;
    u8 *tiles;
    s16 i;
    Sprite *s;
    s32 y;
    register u32 c0 asm("r8");

    asm("" : "+r"(bg40));

    memcpy(anims, gUnknown_080CEF50, sizeof(anims));
    gDispCnt = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON;
    gBgCntRegs[0] = 0x1E08;
    gBgCntRegs[3] = 0x5C0F;

    DmaFill32(3, 0, ({
        {
            register u32 c1 asm("r1") = 12;
            c0 = c1;
            asm("" : "+r"(c0));
        }
        {
            register u32 s3 asm("r2") = 3;
            register u32 sh asm("r1");
            asm("" : "+r"(s3));
            sh = s3 << 14;
            (void *)(sh + 0x060004C0);
        }
    }), 0x20);
    gBgSprites_Unknown1[3] = 0x26;
    {
        register u8 (*bgsp2)[4] asm("r4") = gBgSprites_Unknown2;
        asm("" : "+r"(bgsp2));
        bgsp2[3][0] = 0;
        bgsp2[3][1] = 0;
        bgsp2[3][2] = 0xFF;
        bgsp2[3][3] = 0x40;

        CpuFill32(0, &data->bg0, sizeof(data->bg0));
        data->bg0.graphics.dest = (void *)BG_CHAR_ADDR(3);
        data->bg0.layoutVram = (u16 *)BG_SCREEN_ADDR(28);
        {
            register u16 t4 asm("r3") = 4;
            asm("" : "+r"(t4));
            data->bg0.tilemapId = t4;
        }
        data->bg0.targetTilesX = 30;
        data->bg0.targetTilesY = 25;
        data->bg0.flags = 3;
        DrawBackground(&data->bg0);

        CpuFill32(0, bg40, sizeof(*bg40));
        bg40->graphics.dest = (void *)BG_CHAR_ADDR(2);
        bg40->layoutVram = (u16 *)BG_SCREEN_ADDR(30);
        bg40->tilemapId = gStageData.language * 2 + 5;
        bg40->targetTilesX = 18;
        {
            register u16 tmp4 asm("r1") = 4;
            asm("" : "+r"(tmp4));
            bg40->targetTilesY = tmp4;
        }
        bg40->flags = 0;
        DrawBackground(bg40);

        gBgScrollRegs[0][0] = -0x30;
        gBgScrollRegs[0][1] = -0x40;

        {
            vu32 tmp = (vu32)(0);
            {
                vu32 *dmaRegs = (vu32 *)(REG_BASE + 0xd4);
                dmaRegs[0] = (vu32)(&tmp);
                {
                    register u16 *bgcnt asm("r2") = gBgCntRegs;
                    asm("" : "+r"(bgcnt));
                    c0 &= *bgcnt;
                    c0 <<= 12;
                }
                c0 += 0x06000480;
                asm("" : "+r"(c0));
                asm("mov r0, %0\n\tstr r0, [%1, #4]" :: "r"(c0), "l"(dmaRegs) : "r0");
                dmaRegs[2] = (vu32)((u32)((DMA_ENABLE | DMA_START_NOW | DMA_32BIT | DMA_SRC_FIXED | DMA_DEST_INC) << 16 | (0x20 / (32 / 8))));
                dmaRegs[2];
            }
        }
        gBgSprites_Unknown1[0] = 0x24;
        bgsp2[0][0] = 0;
        bgsp2[0][1] = 0;
        {
            s32 m1 = -1;
            asm("" : "+r"(m1));
            bgsp2[0][2] = m1;
        }
        bgsp2[0][3] = 0x20;
    }

    tiles = (u8 *)OBJ_VRAM0;
    for (i = 0; i < 4; i++, tiles += 0x800) {
        s = (Sprite *)&data->s80[i];
        s->tiles = tiles;
        s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
        s->anim = anims[i];
        s->variant = 0;
        s->x = 120;
        s->y = i * 40 + 20;
        s->oamFlags = SPRITE_OAM_ORDER(10);
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->palId = i;
        s->hitboxes[0].index = -1;
        ((Sprite2 *)s)->hitboxes[1].index = -1;
        UpdateSpriteAnimation(s);
    }

    CpuFill32(0, &spr, sizeof(spr));
    spr.frameFlags = SPRITE_FLAG(PRIORITY, 1);
    spr.tiles = tiles;
    spr.prevAnim |= -1;
    spr.prevVariant |= -1;
    spr.animSpeed = SPRITE_ANIM_SPEED(1.0);
    spr.hitboxes[0].index = -1;
    s = &data->s140[0][0];
    CpuCopy32(&spr, s, sizeof(spr));

    s = &data->s140[0][1];
    spr.frameFlags |= SPRITE_FLAG(18, 1) | SPRITE_FLAG(19, 1);
    for (i = 1; i <= 20; i++, s++) {
        CpuCopy32(&spr, s, sizeof(spr));
    }

    s = &data->s140[0][0];
    for (i = 0; i < 4; i++, s++) {
        u8 wins = gUnknown_03000970[i].unk1;
        s32 divRes = Div(wins, 10);
        u8 ones = wins - divRes * 10;
        u8 tens = divRes;

        s->anim = ANIM_PALETTE_1432;
        s->variant = i;
        s->x = 40;
        y = i * 40 + 20;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = tens + 11;
        s->x = 170;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = ones + 11;
        s->x = 180;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = 10;
        s->x = 200;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = (gStageData.language * 3) + 4 + ((data->unk492 >> (i * 2)) & 3);
        s->x = 80;
        s->y = y;
    }

    tiles += 0xB40;
    s = &data->s460;
    s->tiles = tiles;
    s->anim = ANIM_PRESS_START;
    s->variant = (gStageData.language != 0) ? 1 : 0;
    s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
    s->x = 120;
    s->y = 80;

    s = &data->s140[0][0];
    for (i = 0; i <= 20; i++, s++) {
        UpdateSpriteAnimation(s);
    }
#else
    Sprite spr;
    u16 anims[4];
    Background *bg40 = &data->bg40;
    u8 *tiles;
    s16 i;
    Sprite *s;
    s32 y;

    memcpy(anims, gUnknown_080CEF50, sizeof(anims));
    gDispCnt = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON;
    gBgCntRegs[0] = 0x1E08;
    gBgCntRegs[3] = 0x5C0F;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(3) + 0x4C0, 0x20);
    gBgSprites_Unknown1[3] = 0x26;
    gBgSprites_Unknown2[3][0] = 0;
    gBgSprites_Unknown2[3][1] = 0;
    gBgSprites_Unknown2[3][2] = 0xFF;
    gBgSprites_Unknown2[3][3] = 0x40;

    CpuFill32(0, &data->bg0, sizeof(data->bg0));
    data->bg0.graphics.dest = (void *)BG_CHAR_ADDR(3);
    data->bg0.layoutVram = (u16 *)BG_SCREEN_ADDR(28);
    data->bg0.tilemapId = 4;
    data->bg0.targetTilesX = 30;
    data->bg0.targetTilesY = 25;
    data->bg0.flags = 3;
    DrawBackground(&data->bg0);

    CpuFill32(0, bg40, sizeof(*bg40));
    bg40->graphics.dest = (void *)BG_CHAR_ADDR(2);
    bg40->layoutVram = (u16 *)BG_SCREEN_ADDR(30);
    bg40->tilemapId = gStageData.language * 2 + 5;
    bg40->targetTilesX = 18;
    bg40->targetTilesY = 4;
    bg40->flags = 0;
    DrawBackground(bg40);

    gBgScrollRegs[0][0] = -0x30;
    gBgScrollRegs[0][1] = -0x40;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(0) + 0x480, 0x20);
    gBgSprites_Unknown1[0] = 0x24;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x20;

    tiles = (u8 *)OBJ_VRAM0;
    for (i = 0; i < 4; i++, tiles += 0x800) {
        s = (Sprite *)&data->s80[i];
        s->tiles = tiles;
        s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
        s->anim = anims[i];
        s->variant = 0;
        s->x = 120;
        s->y = i * 40 + 20;
        s->oamFlags = SPRITE_OAM_ORDER(10);
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->palId = i;
        s->hitboxes[0].index = -1;
        ((Sprite2 *)s)->hitboxes[1].index = -1;
        UpdateSpriteAnimation(s);
    }

    CpuFill32(0, &spr, sizeof(spr));
    spr.frameFlags = SPRITE_FLAG(PRIORITY, 1);
    spr.tiles = tiles;
    spr.prevAnim |= -1;
    spr.prevVariant |= -1;
    spr.animSpeed = SPRITE_ANIM_SPEED(1.0);
    spr.hitboxes[0].index = -1;
    s = &data->s140[0][0];
    CpuCopy32(&spr, s, sizeof(spr));

    s = &data->s140[0][1];
    spr.frameFlags |= SPRITE_FLAG(18, 1) | SPRITE_FLAG(19, 1);
    for (i = 1; i <= 20; i++, s++) {
        CpuCopy32(&spr, s, sizeof(spr));
    }

    s = &data->s140[0][0];
    for (i = 0; i < 4; i++, s++) {
        u8 wins = gUnknown_03000970[i].unk1;
        s32 divRes = Div(wins, 10);
        u8 ones = wins - divRes * 10;
        u8 tens = divRes;

        s->anim = ANIM_PALETTE_1432;
        s->variant = i;
        s->x = 40;
        y = i * 40 + 20;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = tens + 11;
        s->x = 170;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = ones + 11;
        s->x = 180;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = 10;
        s->x = 200;
        s->y = y;
        s++;

        s->anim = ANIM_PALETTE_1432;
        s->variant = (gStageData.language * 3) + 4 + ((data->unk492 >> (i * 2)) & 3);
        s->x = 80;
        s->y = y;
    }

    tiles += 0xB40;
    s = &data->s460;
    s->tiles = tiles;
    s->anim = ANIM_PRESS_START;
    s->variant = (gStageData.language != 0) ? 1 : 0;
    s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
    s->x = 120;
    s->y = 80;

    s = &data->s140[0][0];
    for (i = 0; i <= 20; i++, s++) {
        UpdateSpriteAnimation(s);
    }
#endif
}

void sub_8029150(u8 arg0, u8 arg1, s16 arg2)
{
    Task_80288F0_Data *data = TASK_DATA(gCurTask);
    s16 offsetEven = 0;
    s32 x = ~arg2;
    u32 cond = (u32)(-x | x) >> 31;
    s16 i;

    for (i = 0; i < 4; i++) {
        u16 offsetOdd;

        if (cond) {
            s16 v = arg2 - i * 50;
            if (v < 0) {
                v = 0;
            } else if (v > DISPLAY_WIDTH) {
                v = DISPLAY_WIDTH;
            }
            offsetEven = (i & 1) ? (u16)(DISPLAY_WIDTH - v) : (u16)(v - DISPLAY_WIDTH);
        }

        if (!GetBit(gUnknown_03001060.unk7, i)) {
            offsetOdd = (4 - i) * 40;
        } else {
            offsetOdd = 0;
        }

        sa2__sub_80078D4(3, i * 40, (i + 1) * 40, offsetEven, offsetOdd);
    }

    if (arg0 != 0) {
        s16 j;
        Sprite *s;
        for (i = 0; i < 4; i++) {
            if (GetBit(arg1, i)) {
                s = (Sprite *)&data->s80[i];
                UpdateSpriteAnimation(s);
                DisplaySprite(s);
                for (j = 0; j < data->unk48A + 4; j++) {
                    s = &data->s140[i][j];
                    UpdateSpriteAnimation(s);
                    DisplaySprite(s);
                }
            }
        }
    }
}

void sub_80292C8(Task_80288F0_Data *data)
{
    s16 i;

    for (i = 0; i < 4; i++) {
        Sprite *s = &data->s140[i][4];
        s->anim = ANIM_PALETTE_1432;
        s->variant = (gStageData.language * 3) + 4 + ((data->unk492 >> (i * 2)) & 3);
        s->prevVariant = -1;
        UpdateSpriteAnimation(s);
    }
}

void sub_8029324(void)
{
    IwramData dataOffset = gCurTask->data;
    gDispCnt |= DISPCNT_BG0_ON;
    ((Task_80288F0_Data *)TASK_PTR(dataOffset))->unk488 = 0x78;
    m4aSongNumStart(SE_VS__SELECT);
    gCurTask->main = sub_8028C94;
}

s16 sub_8029368(void)
{
    s16 i;

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        if (GetBit(gUnknown_03001060.unk7, i)) {
            union MultiSioData *recv = &gMultiSioRecv[i];
            if (recv->pat0.unk0 == 0x60FF) {
                return 1;
            }
        }
    }

    return 0;
}

// TODO: Fake-match
u8 sub_80293BC(void)
{
#ifndef NON_MATCHING
    register StageData *stageData asm("r0") = &gStageData;
    register u8 *ptrOpponentIndex asm("r1") = &stageData->mpOpponentPlayerIndex;
#else
    StageData *stageData = &gStageData;
    u8 *ptrOpponentIndex = &stageData->mpOpponentPlayerIndex;
#endif
    u8 opponentIndex = *ptrOpponentIndex;
    u8 result = 0xAA;
    if (opponentIndex != 0xFF) {
        result = 0x55;
        result -= (1 << (*ptrOpponentIndex * 2));
    }

    return result;
}
