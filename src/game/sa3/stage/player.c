#include <stdlib.h>
#include "global.h"
#include "platform/shared/color_store.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/mod_loader.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "multi_sio_stuff.h"
#include "code_z_1.h"
#include "game/main_menu.h"
#include "malloc_ewram.h"
#include "lib/m4a/m4a.h"
#include "game/code_1_3.h"
#include "game/game_over.h"
#include "game/sa3/character_select.h"
#include "game/interactables/ice_launcher.h"
#include "game/interactables/ramp.h"
#include "game/parameters/player.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/anim_commands.h" // for ANIM_CMD__PALETTE
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_moves_api.h"

typedef enum ERingSpeedFactor {
    RSF_0,
    RSF_1,
    RSF_2,
    RSF_3,
    RSF_4,

    RSF_COUNT
} ERingSpeedFactor;

void sub_8003D2C(void);
void Task_80045EC(void); // -> PlayerUnkC4
void sub_8004B14();
void sub_8004BD0(Player *p, s32 arg1, s32 arg2);
void Task_8005068(void); // -> PlayerUnkC4
void Task_80050E0(void); // -> PlayerUnkC4
void sub_8005130(Player *p, s32 arg1, s32 arg2);
void sub_80051CC(Player *p, s32 arg1, s32 arg2);
void sub_80059A0(Player *, u16);
s8 sub_8005A24(Player *p, s32 unused);
u8 sub_8005B04(Player *p);
s8 sub_8005B78(Player *p);
void sub_80063B4(Player *p, s32 param1);
void sub_801300C(s16 playerId);
void sub_801310C(s16 playerId);
void sub_8013F4C(Player *p);
bool16 sub_8016D88(Player *p);
void sub_8001D58(VoidFn voidFn, u16 color);
void sub_8002414();
extern void sub_8002388(void);
void TaskDestructor_8004D2C(struct Task *t);

void Task_SuperSonic_TagActionAnimUpdate(void);
void TaskDestructor_8010F34(struct Task *t);
void Task_8018238_30(void);
void Task_80186A0_CC(void);
void sub_8018984(void);
void Task_8018AF8(void);
void Task_801952C_2C(void);
void Task_80184F8(void);
void sub_8018C6C(void);
void sub_8018814(void);
void sub_8018DDC(void);
void Task_80191C8(void);
void Task_8019628(void);
void Task_AfterImages();
void sub_8019A7C();
u16 RetrieveInitialAnimationPalette(u16 animId);
void Player_InitializeAfterImagesTask(Player *p);
void TaskDestructor_AfterImages(Task *t);
void TaskDestructor_80194B4(Task *t);
void sub_80194DC(Task *t);
void sub_801957C(void);

void TaskDestructor_8019318(struct Task *t);
void TaskDestructor_801932C(struct Task *t);
void TaskDestructor_8019340(struct Task *t);
void TaskDestructor_8019354(struct Task *t);
void TaskDestructor_8019368(struct Task *t);
void TaskDestructor_8019390(struct Task *t);
void TaskDestructor_80193EC(struct Task *t);
void TaskDestructor_8019400(Task *t);
void TaskDestructor_8019428(struct Task *t);
void TaskDestructor_801948C(struct Task *t);
void TaskDestructor_80194B4(struct Task *t);
void TaskDestructor_80194C8(struct Task *t);
void TaskDestructor_8019504(struct Task *t);

void sub_801320C(Player *p, PlayerSpriteInfo *spriteInfoBody);
void Player_AnimateAndDisplay(s16 playerID);
void Player_RollingAnimateAndDisplayLimbs(s16 playerID);
bool16 sub_8014A60(Player *p);
bool16 sub_8014D70(Player *p);
s16 sub_8015064(Player *p);
bool32 sub_8015568(Player *p);
bool16 sub_8016EDC(Player *p);
bool32 sub_8017058(Player *p);
extern void Task_8019240(void);
void Task_80182D4(void);
void Task_801839C_E0(void);
void Task_8018550(void);
void sub_801862C(void);
void TaskDestructor_80194A0(struct Task *t);
void Task_8019698(void);
void CreateChaoMap();
void sub_8026254(Player *p);
void sub_80268B8(s16);
void sub_8027878(u8);
void sub_80278DC(void);


extern void sub_8002508(void);
extern void sub_802785C(void);
extern void sub_8056120(s16 param0);
extern void sub_8056168(void);

bool32 sub_8010184(Sprite *s, s32 offsetX, s32 offsetY, s16 hbIndex, Player *p);

typedef struct {
    AnimId anim;
    u16 variant;
} TileInfoShield;

typedef struct Strc_800FF68 {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ u16 unkA;
    /* 0x0C */ u8 fillerC[0x4];
    /* 0x10 */ Player *p;
    /* 0x14 */ Sprite s;
} Strc_800FF68; /* size: 0x3C */

typedef struct Strc_PlayerStrc2C {
    /* 0x00 */ Sprite s;
    /* 0x28 */ s16 unk28;
    /* 0x2A */ s16 unk2A;
} Strc_PlayerStrc2C; /* 0x2C */

typedef struct Strc_PlayerStrc2C_2 {
    /* 0x00 */ Sprite s;
    /* 0x28 */ Player *p;
} Strc_PlayerStrc2C_2; /* 0x2C */

// NOTE/TODO: It's possible every single Strc_PlayerStrc30 task creates its own version
//            of the struct, with different layouts.
typedef struct Strc_PlayerStrc30 {
    /* 0x00 */ Sprite s;
    /* 0x28 */ Player *p;
    /* 0x2C */ s16 someY;
} Strc_PlayerStrc30; /* 0x30 */

typedef struct Strc_PlayerStrc30_2 {
    /* 0x00 */ Sprite s;
    /* 0x2C */ s16 someY;
    /* 0x28 */ Player *p;
} Strc_PlayerStrc30_2; /* 0x30 */

typedef struct Strc_PlayerStrc50 {
    /* 0x00 */ Sprite s;
    /* 0x28 */ Player *p;
    /* 0x2C */ s8 unk2C;
    /* 0x2D */ s8 unk2D;
    /* 0x2E */ s16 unk2E[8][2];
} Strc_PlayerStrc50;

typedef struct PlayerStrcCC_Sprite {
    Sprite s;
    u8 unk28;
    u8 filler29[0x1];
    s16 worldX;
    s16 worldY;
    u8 filler2E[0x2];
} PlayerStrcCC_Sprite;

typedef struct Strc_PlayerStrcCC {
    /* 0x00 */ u8 *vram; /* unused: was sprite video memory */
    /* 0x04 */ s16 unk4;
    /* 0x06 */ s16 unk6;
    /* 0x08 */ Player *p;
    /* 0x0C */ PlayerStrcCC_Sprite sprites[4];
    /* 0xA8 */
} Strc_PlayerStrcCC;

typedef struct Strc_PlayerUnkE0 {
    /* 0x00 */ void *vram; /* unused: was sprite video memory */
    /* 0x04 */ Sprite s;
    /* 0x2C */ Sprite s2;
    /* 0x54 */ Vec2_16 unk54[10];
    /* 0x7C */ s16 unk7C;
    /* 0x7E */ s16 unk7E;
    /* 0x84 */ s16 unk80[12][2];
    /* 0xB4 */ s16 unkB0[12][2];
} Strc_PlayerUnkE0;

typedef struct SomeSubStruct_3001BF0 {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u32 moveState;
    /* 0x10 */ s16 anim2;
    /* 0x12 */ s16 rotation;
    /* 0x14 */ s8 state1;
    /* 0x15 */ s8 animSpeed;
} SomeSubStruct_3001BF0; /* size: 0x18 */
typedef struct Strc_03001BF0 {
    SomeSubStruct_3001BF0 unk0[8];
    Player *unkC0;
    u8 index;
} Strc_03001BF0;

extern Strc_03001BF0 gUnknown_03001BF0;

extern u16 gMedalTimes[][2];
extern u8 gUnknown_080CF468[];
extern s16 gQSpringDirectionNormals[][2];

extern const s16 gUnknown_080CECB2[RSF_COUNT][2];
extern const s16 gUnknown_080CECC6[RSF_COUNT];
extern u16 gCameraMaxCoords[][2];
extern Vec2_16 *gRespawnPositions[];

static PlayerSpriteInfo *sPlayerLimbs[NUM_MULTI_PLAYER_CHARS];
extern PlayerSpriteInfo gUnknown_03001B00[4];

extern TileInfoShield sTileInfoShields[];
extern u16 gUnknown_08E2EAD0[][3];
extern u16 gCheeseTileInfo[][2];
Struc_3001150 gUnknown_03001150;

static inline void SongStopCheck_inline(Player *p, u16 song)
{
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (p->moveState & MOVESTATE_1000) {
            Player_StopSong(p, song);
        }
    }
}

static inline void BoostEngage_inline(Player *p)
{
    if (p->unk148.ptr->a.unkC != 0) {
        p->unk148.ptr->a.unkC -= 1;
    } else {
        Player_BoostModeEngage(p);
    }
}

static inline void sub_8015568__shared_inline(Player *p)
{
    Player *partner = GET_SP_PLAYER_V1(PLAYER_2);
    ModTagEffect_Advance(p);
    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGING) {
        p->timeSinceTagActionCharge = 0;
        p->moveState &= ~MOVESTATE_TAG_ACTION_CHARGING;
    }

    if (MOVESTATE_TAG_ACTION_CHARGED & p->moveState) {
        p->moveState &= ~MOVESTATE_TAG_ACTION_CHARGED;
        partner->qWorldX = p->qWorldX;
        partner->qWorldY = p->qWorldY;
        partner->moveState &= 0xFEFFFFFF;
    }
}

static void Player_ShowSlot(Player *p, int slot);
static void Player_8017D18From(Player *p, const Player *hammer);
static void sub_8017DB4From(Player *p, const Player *hammer);

static void Player_InvokeTagAction(Player *p)
{
    Player *partner = &gPlayers[p->charFlags.partnerIndex];
    bool32 inAir = (p->moveState & MOVESTATE_IN_AIR) != 0;
    int leaderId = ModChar_GetPlayerChar(p);
    int partnerId = ModChar_GetPlayerChar(partner);
    if (ModChar_PairTagActionIsFn(leaderId, partnerId, inAir)) {
        ModChar_InvokePairTagActionFn(p, partner, inAir);
    } else {
        const char *moveId = ModChar_GetPairTagAction(leaderId, partnerId, inAir);
        if (moveId != NULL && moveId[0] != '\0') {
            ModPlayerState_Enter(p, moveId);
        }
    }
}

void InitializePlayer(s16 playerId)
{
    Player *player;
    Player *partner;
    PlayerUnkC4 *unkC4;
    Task *t;
    Task *temp_r0_4;
    Task *temp_r0_6;
    s16 temp_r4_2;
    u16 temp_r0_3;
    u16 temp_r0_5;
    u16 temp_r0_7;

    player = &gPlayers[playerId];
    partner = &gPlayers[player->charFlags.partnerIndex];

    player->unkC4[0] = TaskCreate(Task_80045EC, sizeof(PlayerUnkC4), playerId + 0x3000, 0U, TaskDestructor_8004D2C);
    unkC4 = TASK_DATA(player->unkC4[0]);
    unkC4->playerId = playerId;
    unkC4->unk0 = 0;

    player->unkC4[1] = TaskCreate(Task_8005068, sizeof(PlayerUnkC4), playerId + 0x3010, 0U, NULL);
    unkC4 = TASK_DATA(player->unkC4[1]);
    unkC4->playerId = playerId;
    unkC4->unk0 = 0;

    player->unkC4[2] = TaskCreate(Task_80050E0, sizeof(PlayerUnkC4), playerId + 0x3020, 0U, NULL);
    unkC4 = TASK_DATA(player->unkC4[2]);
    unkC4->playerId = playerId;
    unkC4->unk0 = 0;

    sub_8013F4C(player);
    player->unkC = ModChar_GetPairAbilityFlags(ModChar_GetPlayerChar(player), ModChar_GetPlayerChar(partner));

    if ((gStageData.zone != 8) && (player->callback != Player_800522C)) {
        ModPlayerState_Enter(player, "shared.ground");
    }

    sub_801300C(playerId);
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        sub_801310C(playerId);
        if (playerId == gStageData.playerIndex) {
            if (gStageData.currentLevel != 72) {
                Player_InitializeAfterImagesTask(player);
            } else {
                Player_InitializeAfterImagesTask(&gPlayers[PLAYER_1]);
            }
        }

        CreateCheeseIfPlayerIsCream(player);
        {
            Player *aiPartner = (playerId == PLAYER_1) ? partner : player;
            Player *aiLeader = (playerId == PLAYER_1) ? player : partner;
            ModPartnerAi_DispatchInit(&gUnknown_03001150, aiPartner, aiLeader);
        }

        if (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE)) {
            Player_InitializeShieldSprite(player);
        }
    }
}

/* ---------- Terrain test points of a box larger than the original's (Step 3C2 item 5) ----------
 * The original tests each side of the box at one or two points: the floor and ceiling 2 px beyond the two
 * ends of the bottom and top, a wall at the middle of a side (or at its two ends). Those are laid out for
 * boxes up to 12 x 28 px, and a box that size keeps exactly them (the same calls, in the same order). A
 * longer side gets points between, never more than PLAYER_TEST_GAP apart, so it cannot straddle a gap or
 * pass through a wall, pillar or slope narrower than itself. Engine-wide numbers, not a character's size: */
#define PLAYER_TEST_GAP     8  /* the most two test points along a side of a large box are apart */
#define PLAYER_PLAIN_HALF_W 6  /* the original's points cover a box up to 12 px wide ... */
#define PLAYER_PLAIN_HALF_H 14 /* ... and 28 px tall */
#define PLAYER_STEP_DEPTH   14 /* how far above the feet a floor is stepped onto (sub_80116A4) */

static void Player_UpdateBoxInForce(Player *p);
static bool32 Player_MoveShape(Player *p, int builtinShape, int anchor);
static void Player_ResetBox(Player *p);

/* How far above the feet a floor may be and still be stepped onto: the original's 14 px, and for a box wider
 * than the original's half its width + 8, so a 45-degree slope under its far corner is still floor (that is
 * 14 for the original's 12 px). */
static s32 PlayerBox_StepDepthFor(s32 halfAcross) { return MAX(PLAYER_STEP_DEPTH, halfAcross + 8); }
static s32 PlayerBox_StepDepth(const Player *p) { return PlayerBox_StepDepthFor(p->spriteOffsetX); }

/* The points from a toward b along a side (a excluded; b included when withEnd), no more than PLAYER_TEST_GAP
 * apart: each result nearer than *dist replaces it (and *angle). TRUE when one did. */
static bool32 PlayerBox_TestBetween(s32 at, s32 a, s32 b, s32 layer, s32 dir, s32 *dist, u8 *angle, Func801F07C fn, bool32 withEnd)
{
    s32 span = b - a;
    s32 n = (ABS(span) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP;
    bool32 nearer = FALSE;
    for (s32 i = 1; i < n + (withEnd ? 1 : 0); i++) {
        u8 ang = 0;
        s32 d = SA2_LABEL(sub_801E4E4)(at, a + span * i / n, layer, dir, &ang, fn);
        if (d < *dist) {
            *dist = d;
            if (angle != NULL) {
                *angle = ang;
            }
            nearer = TRUE;
        }
    }
    return nearer;
}

/* The points between the two ends of a side the original tests (ends at a and b, results already in
 * *dist / *angle) when the side is longer than the original's (`longer`). */
static bool32 PlayerBox_TestPair(bool32 longer, s32 at, s32 a, s32 b, s32 layer, s32 dir, s32 *dist, u8 *angle, Func801F07C fn)
{
    return longer && PlayerBox_TestBetween(at, a, b, layer, dir, dist, angle, fn, FALSE);
}

/* The distance to the surface from `at` (scanning toward dir), followed past the ~3 tiles one probe sees:
 * a probe deep in terrain reads only "at least so deep", so a floor deeper than that under a wide box (whose
 * step depth is more) is measured again from where the first reading ends. Stops once past -limit. */
static s32 PlayerBox_SurfaceDist(s32 at, s32 along, s32 layer, s32 dir, Func801F07C fn, s32 limit)
{
    s32 sgn = (dir > 0) ? 1 : -1;
    s32 total = 0;
    for (s32 guard = 0; guard < 64; guard++) {
        s32 d = SA2_LABEL(sub_801E4E4)(at + sgn * total, along, layer, dir, NULL, fn);
        total += d;
        if (d >= 0 || total < -limit) {
            break;
        }
    }
    return total;
}

/* For a box whose step depth is more than one probe can measure: the true depth of the highest floor under
 * the bottom side (points a..b, no more than PLAYER_TEST_GAP apart, ends included). */
static s32 PlayerBox_DeepStep(s32 at, s32 a, s32 b, s32 layer, s32 dir, Func801F07C fn, s32 limit)
{
    s32 span = b - a;
    s32 n = MAX(1, (ABS(span) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP);
    s32 best = 0x7FFF;
    for (s32 i = 0; i <= n; i++) {
        best = MIN(best, PlayerBox_SurfaceDist(at, a + span * i / n, layer, dir, fn, limit));
    }
    return best;
}

/* A test at the middle of a side (the original's one point, at `along`): for a side longer than the
 * original's (half its length `half`; `halfAcross` the box's other half size), also points no more than
 * PLAYER_TEST_GAP apart from the middle toward each end, stopping the step depth short of each end (the floor
 * and ceiling tests cover the ends, and a slope under a corner is floor, not a wall). The nearest result. */
static s32 PlayerBox_TestSide(s32 half, s32 halfAcross, s32 at, s32 along, s32 layer, s32 dir, u8 *angle, Func801F07C fn)
{
    s32 d = SA2_LABEL(sub_801E4E4)(at, along, layer, dir, angle, fn);
    s32 reach = half - PlayerBox_StepDepthFor(halfAcross);
    if (reach > 0) {
        PlayerBox_TestBetween(at, along, along - reach, layer, dir, &d, angle, fn, TRUE);
        PlayerBox_TestBetween(at, along, along + reach, layer, dir, &d, angle, fn, TRUE);
    }
    return d;
}

/* A wall test on the ground (sub_8011BFC) for a box taller than the original's: as PlayerBox_TestSide,
 * and also up to the top end of the side (the end away from the floor, `upSign` -1 or +1 along `along`;
 * 0 when the floor is not across this side), since on the ground no ceiling test covers the top: a tall
 * box walks into a ceiling lower than its top instead of under it. The bottom end still stops the step
 * depth short, so floors and slopes are stepped onto as before. */
static s32 PlayerBox_GroundSide(const Player *p, s32 at, s32 along, s32 dir, s32 upSign, Func801F07C fn)
{
    s32 half = p->spriteOffsetY;
    s32 d = PlayerBox_TestSide(half, p->spriteOffsetX, at, along, p->layer, dir, NULL, fn);
    if (upSign != 0 && half > PLAYER_PLAIN_HALF_H) {
        s32 reach = half - PlayerBox_StepDepthFor(p->spriteOffsetX);
        PlayerBox_TestBetween(at, along + upSign * MAX(reach, 0), along + upSign * half, p->layer, dir, &d, NULL, fn, TRUE);
    }
    return d;
}

/* A wall test at the middle of the player's left or right side, and one at the middle of its top or bottom. */
static s32 PlayerBox_WallTest(const Player *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_TestSide(p->spriteOffsetY, p->spriteOffsetX, at, along, layer, dir, angle, SA2_LABEL(sub_801ED24));
}
s32 PlayerPhys_WallTest(const Player *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_WallTest(p, at, along, layer, dir, angle);
}
static s32 PlayerBox_EndTest(const Player *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle)
{
    return PlayerBox_TestSide(p->spriteOffsetX, p->spriteOffsetY, at, along, layer, dir, angle, SA2_LABEL(sub_801EE64));
}

void sub_80042F4(Player *p, s32 spriteOffsetY)
{
    s32 var_r0;
    u8 var_r2;

    if (p->spriteOffsetY != spriteOffsetY) {
        var_r2 = p->unk26;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2 += 0x40;
            var_r2 = -var_r2;
            var_r2 = var_r2 - 0x40;
        }

        var_r0 = var_r2 + 0x20;
        if (var_r0 > 0) {
            if (var_r2 != 0) {
                var_r0 -= 1;
                var_r2 = (u8)var_r0;
            } else {
                var_r2 = 0x20;
            }
        } else if (var_r2 != 0) {
            var_r2 = var_r0;
        } else {
            var_r2 = 0x1F;
        }

        switch (var_r2 >> 6) {
            case 0:
                p->qWorldY -= Q(spriteOffsetY - p->spriteOffsetY);
                return;
            case 2:
                p->qWorldY += Q(spriteOffsetY - p->spriteOffsetY);
                return;
            case 1:
                p->qWorldX += Q(spriteOffsetY - p->spriteOffsetY);
                break;
            case 3:
                p->qWorldX -= Q(spriteOffsetY - p->spriteOffsetY);
                break;
        }
    }
}

void sub_80043B8(void)
{
    Player *p = &gPlayers[PLAYER_1];
    s16 i;

    for (i = 0; i < 4; i++, p++) {
        if ((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 4)) {
            p->unkA8 = -1;
            p->unkAC = -1;
            p->unkB0 = -1;
            p->unkB4 = -1;
            p->unkB8 = -1;
            p->unkBC = -1;
            p->unkC0 |= 0xFFFF;
            p->unkC2 |= 0xFFFF;
        }
    }
}

void sub_8004428(s32 arg0, s32 arg1)
{
    Player *player;
    s16 i;

    player = gPlayers;
    for (i = 0; i < 4; i++, player++) {
        if ((player->charFlags.someIndex == 1) || (player->charFlags.someIndex == 4)) {
            if (ModChar_CanHomingScan(player)) {
                sub_8004BD0(player, arg0, arg1);
            } else if (ModChar_CanGlideTargetScan(player)) {
                sub_80051CC(player, arg0, arg1);
            }
            sub_8005130(player, arg0, arg1);
        }
    }
}

void sub_80044CC(Player *p)
{
    p->moveState |= MOVESTATE_4000;

    if (gStageData.act == 7) {
        if (p->moveState & MOVESTATE_IN_AIR) {
            p->qSpeedAirX = 0;

            if (gStageData.zone == ZONE_3) {
                p->qSpeedAirY = 0;
            } else {
                p->qSpeedAirY = -Q(3);
            }
            Player_800DB30(p);
        }
    } else if (((p->moveState & MOVESTATE_JUMPING) == MOVESTATE_JUMPING) || (p->charFlags.anim0 == 259) || (p->charFlags.anim0 == 260)) {
        p->qSpeedAirX >>= 1;

        if (p->qSpeedAirY >= 0) {
            p->qSpeedAirY = -Q(3);
        }

        Player_800DB30(p);
        Player_BoostModeDisengage(p);
    }
}

void Task_8004550(void)
{
    s16 i;

    for (i = 0; i < 4; i++) {
        Player *p = &gPlayers[i];
        s32 magic = 0x68FC;

        if (((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 3))) {
            union MultiSioData *sioData = &gMultiSioRecv[i];
            if (sioData->pat0.unk0 != magic) {
                return;
            }
        }
    }

    sub_8003D2C();

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();

    CreateCharacterSelect(CSCI_SONIC_FACTORY);
}

void Task_80045EC(void)
{
    Player *p;
    Player *partner;
    u16 temp_r0_8;
    u16 temp_r2_5;
    u16 temp_r6_4;

    PlayerUnkC4 *strc = TASK_DATA(gCurTask);

    p = &gPlayers[strc->playerId];

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        sub_8014258(p);
        sub_80143E0(p);
    }

    sub_80142CC(p);
    sub_80144B4(p);
    ModLoader_FireOnPlayerUpdate(p);
    switch (p->charFlags.someIndex - 1) {
        case 0:
            sub_8004B14();

            if (gStageData.currentLevel == 11) {
                if (SELECT_BUTTON & p->keyInput2) {
                    sub_8003D2C();
                    TasksDestroyAll();
                    PAUSE_BACKGROUNDS_QUEUE();
                    gBgSpritesCount = 0;
                    PAUSE_GRAPHICS_QUEUE();
                    CreateChaoMap();
                    return;
                }
            }
            break;
        case 1:
        case 4:
            partner = GET_SP_PLAYER_V0(PLAYER_2);

            if (MOVESTATE_1000000 & p->moveState) {
                if (p->unk44 > 30) {
                    s32 qX;
                    if (SPRITE_FLAG_GET(&partner->spriteInfoBody->s, X_FLIP)) {
                        qX = partner->qWorldX + Q(10);
                    } else {
                        qX = partner->qWorldX - Q(10);
                    }
                    p->qWorldX = qX;
                    p->qWorldY = partner->qWorldY;

                    if (partner->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                        p->moveState |= MOVESTATE_GRAVITY_SWITCHED;
                    } else {
                        p->moveState &= ~MOVESTATE_GRAVITY_SWITCHED;
                    }
                }

                p->keyInput = 0;
                p->keyInput2 = 0;
                break;
            } else {
                if (p->charFlags.someIndex == 5) {
                    return;
                }

                if (CURRENT_GAME_MODE != GAME_MODE_DEMO && CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO) {
                    if (p->charFlags.partnerIndex != gStageData.playerIndex) {
                        p->charFlags.someIndex = 5;
                        return;
                    }
                }

                temp_r6_4 = p->keyInput;
                if ((gStageData.unk4 != 9) && (gStageData.unk4 != 4)) {
                    if (MOVESTATE_2000000 & p->moveState) {
                        p->keyInput = partner->keyInput;
                        p->keyInput2 = partner->keyInput2;
                    } else {
                        if (gStageData.zone != 8) {
                            u16 aiKeys = 0;
                            ModPartnerAi_DispatchUpdate(&gUnknown_03001150, p, partner, &aiKeys);
                            p->keyInput = aiKeys;
                        } else {
                            p->keyInput = 0;

                            if (p->qWorldY < partner->qWorldY - Q(32)) {
                                p->keyInput |= DPAD_DOWN;
                            } else if (p->qWorldY > partner->qWorldY + Q(32)) {
                                p->keyInput |= DPAD_UP;
                            }

                            if (p->qWorldX < partner->qWorldX - Q(32)) {
                                p->keyInput |= DPAD_RIGHT;
                            } else if (p->qWorldX > partner->qWorldX + Q(32)) {
                                p->keyInput |= DPAD_LEFT;
                            }
                        }

                        p->keyInput2 = (temp_r6_4 ^ p->keyInput) & p->keyInput;
                    }
                }
            }
            break;
        case 2:
            sub_80268B8((s16)strc->playerId);
            partner = &gPlayers[p->charFlags.partnerIndex];

            if (MOVESTATE_TAG_ACTION_CHARGED & partner->moveState) {
                if (!(partner->moveState & MOVESTATE_DEAD)) {
                    s32 qX = partner->qWorldX;
                    p->qWorldX = qX;

                    if (partner->moveState & 1) {
                        p->qWorldX = qX - Q(10);
                        p->qWorldY = partner->qWorldY;
                    } else {
                        p->qWorldX = qX + Q(10);
                        p->qWorldY = partner->qWorldY;
                    }
                }
            }
            break;
        case 3:
            temp_r2_5 = *p->demoplayInput_Current;
            p->demoplayInput_Current++;

            if (p->moveState & MOVESTATE_IGNORE_INPUT) {
                p->keyInput = 0;
                p->keyInput2 = 0;
            } else {
                temp_r0_8 = p->keyInput;
                p->keyInput = temp_r2_5;
                p->keyInput2 = p->keyInput & ~temp_r0_8;
            }
            break;

        default:
            return;
    }

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        sub_80153BC(p);
        if (gStageData.zone != 8) {
            if ((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 4)) {
                if (!(p->moveState & MOVESTATE_10000000)) {
                    ModEvent_PlayerStateTick(p);
                    p->callback(p);
                }
                if (gStageData.unk4 == 3) {
                    if ((u32)GAME_MODE_IS_MULTI_PLAYER_NO_COOP(CURRENT_GAME_MODE)) {
                        sub_8015A44(p);
                    }
                }
            }
        } else if (!(p->moveState & MOVESTATE_10000000)) {
            ModEvent_PlayerStateTick(p);
            p->callback(p);
        }

        if (gStageData.unk4 == 3) {
            if (!(p->moveState & MOVESTATE_DEAD)) {
                if (MOVESTATE_TAG_ACTION_CHARGING & p->moveState) {
                    ModTagEffect_Spawn(p, -1);
                    if (++p->timeSinceTagActionCharge == TAG_ACTION_PARTNER_MOVE_START) {
                        Player *partner = GET_SP_PLAYER_V0(PLAYER_2);
                        if (!(partner->moveState & MOVESTATE_DEAD) || ((partner->charFlags.someIndex) == 2)) {
                            partner->unk44 = 0;
                            partner->moveState = (partner->moveState & ~(MOVESTATE_COLLIDING_ENT | MOVESTATE_DEAD | MOVESTATE_10000000))
                                | MOVESTATE_1000000;
                            partner->sprColliding = NULL;
                            Player_EnterStateNow(partner, "tag.partner_approach");
                            if (gStageData.unkBD == 0) {
                                gStageData.unkBD = 1;
                            } else if ((partner->charFlags.someIndex) == 1) {
                                u16 map = gStageData.currentLevel;
                                gCamera.minX = 0;
                                gCamera.minY = 0;
                                gCamera.maxX = gCameraMaxCoords[map][0];
                                gCamera.maxY = gCameraMaxCoords[map][1];
                            }
                        }
                    }
                } else if (MOVESTATE_TAG_ACTION_CHARGED & p->moveState) {
                    Player *partner = GET_SP_PLAYER_V0(PLAYER_2);
                    ModTagEffect_Advance(p);
                    p->timeSinceTagActionCharge = 0;

                    if (partner->moveState & MOVESTATE_DEAD) {
                        sub_8016F28(p);
                        sub_8016F28(partner);
                    }
                } else {
                    if (MOVESTATE_1000000 & p->moveState) {
                        Player *partner = GET_SP_PLAYER_V0(PLAYER_2);
                        sub_8016F28(p);
                        sub_801816C(p);
                        p->moveState &= ~MOVESTATE_COLLIDING_ENT;
                        p->sprColliding = NULL;
                        p->timeSinceTagActionCharge = 0;

                        if (partner->moveState & MOVESTATE_DEAD) {
                            sub_8016F28(p);
                            sub_8016F28(partner);
                        }
                    } else {
                        ModTagEffect_Clear(p);
                        p->timeSinceTagActionCharge = 0;
                    }
                }
            }
        }

        if (p->moveState & MOVESTATE_200) {
            if ((p->unk5C != 0) && (--p->unk5C == 0)) {
                if (gStageData.act == 7) {
                    Player_800613C(p);
                    return;
                }
                Player_8005E80(p);
                return;
            }
        }
    } else {
        if (p->charFlags.someIndex == 1) {
            if (!(p->moveState & MOVESTATE_10000000)) {
                ModEvent_PlayerStateTick(p);
                p->callback(p);
            }
            sub_8015A44(p);
        }
    }
}

// TODO: Fake-match!
void sub_8004B14(void)
{
    Player *p;
    u32 var_r0;
    s32 var_r1;
    u16 var_r4;
    u8 var_r2;
    u32 input;

    PlayerUnkC4 *strc = TASK_DATA(gCurTask);

    p = &gPlayers[strc->playerId];

    if (gStageData.unk4 != 9) {
        if (p->moveState & MOVESTATE_IGNORE_INPUT) {
            p->keyInput = 0;
            p->keyInput2 = 0;
            p->unk22 = gInput;
        } else {
            if (p->unk22) {
                var_r4 = p->unk22;
                p->unk22 = 0;
            } else {
                var_r4 = p->keyInput;
            }
            input = gInput;
            p->keyInput = input;
            if ((CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) && (p->unk62 != 0)) {
                u32 dpadAny;
                u32 dpad;
                dpadAny = DPAD_ANY;
                dpad = (input & dpadAny) >> 4;

                var_r0 = ((gStageData.timer));
                var_r1 = var_r0 >> 6;
                var_r1 = var_r1 % 4u;
                if (var_r1 == 0) {
                    var_r1 = 1;
                }

                var_r2 = dpad << var_r1;
                p->keyInput = (var_r2 | (var_r2 >> 4));
                var_r1 = ((u16) ~(DPAD_ANY)&input);
                var_r1 |= (((var_r2 | (var_r2 >> 4)) << 4) & DPAD_ANY);
                p->keyInput = var_r1;
            }

            p->keyInput2 = (var_r4 ^ p->keyInput) & p->keyInput;
        }
    }
}

void sub_8004BD0(Player *p, s32 qWorldX, s32 qWorldY)
{
    s32 qPlayerX, qPlayerY;
    s32 dx, dy;
    s32 squaredDistance;
    s32 maxSquaredDistance;
    s16 angle;
    Player *partner;

    partner = &gPlayers[p->charFlags.partnerIndex];
    if (ModChar_HasAttackCompanion(partner)) {
        qPlayerX = p->qWorldX;
        qPlayerY = p->qWorldY;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            if (qPlayerY >= qWorldY) {
                if (p->moveState & MOVESTATE_FACING_LEFT) {
                    if (qPlayerX > qWorldX) {
                        return;
                    }
                } else if (qPlayerX < qWorldX) {
                    return;
                }
            } else {
                return;
            }
        } else {
            if (qPlayerY <= qWorldY) {
                if (p->moveState & MOVESTATE_FACING_LEFT) {
                    if (qPlayerX < qWorldX) {
                        return;
                    }
                } else if (qPlayerX > qWorldX) {
                    return;
                }
            } else {
                return;
            }
        }
        qPlayerX = p->qWorldX; // duplicate assignment for matching
        dx = I(qWorldX - qPlayerX);
        dy = I(qWorldY - qPlayerY);

        maxSquaredDistance = SQUARE(80);
        squaredDistance = SQUARE(dx) + SQUARE(dy);
        if ((maxSquaredDistance >= squaredDistance) && (p->unkB8 >= squaredDistance)) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                dy = -dy;
            }
            angle = SA2_LABEL(sub_8004418)(dy, dx);
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                angle = CLAMP_SIN_PERIOD((s32)SIN_PERIOD - angle);
            }
            p->unkA8 = qWorldX;
            p->unkAC = qWorldY;
            p->unkB8 = squaredDistance;
            p->unkC0 = angle;
        }
    }
}

void sub_8004CC8(s16 playerId)
{
    Player *p;
    Task **temp_r0;
    Task **temp_r0_2;
    Task **temp_r6;
    Task **temp_r6_2;

    p = &gPlayers[playerId];
    TaskDestroy(p->unkC4[0]);
    p->unkC4[0] = NULL;
    TaskDestroy(p->unkC4[1]);
    p->unkC4[1] = NULL;
    TaskDestroy(p->unkC4[2]);
    p->unkC4[2] = NULL;

    p->taskTagAction = NULL;
    p->unkD4 = 0;
    p->unkD8 = 0;
    p->unkDC = 0;

    if (playerId != PLAYER_1) {
        ModPartnerAi_DispatchTeardown(&gUnknown_03001150, p, &gPlayers[p->charFlags.partnerIndex]);
    }
}

void TaskDestructor_8004D2C(Task *t)
{
    PlayerUnkC4 *unkC4 = TASK_DATA(t);
    if (unkC4 != NULL && unkC4->playerId >= 0 && unkC4->playerId < NUM_MULTI_PLAYER_CHARS) {
        free(sPlayerLimbs[unkC4->playerId]);
        sPlayerLimbs[unkC4->playerId] = NULL;
        gPlayers[unkC4->playerId].spriteInfoLimbs = NULL;
        gPlayers[unkC4->playerId].limbCount = 0;
    }
}

void sub_8004D30(void)
{
    Player *p = &gPlayers[gStageData.playerIndex];
    gMultiSioSend.pat0.unk0 = 0x68FC;
    p->unkC4[0]->main = Task_8004550;
}

void sub_8004D68(s32 x, s32 y)
{
    Player *p;
    s16 i;

    p = &gPlayers[PLAYER_1];
    for (i = 0; i < 4; i++, p++) {
        bool32 cueOk = FALSE;
        if (((p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 5))
            && ModPartnerAi_DispatchEnemyCue(&gUnknown_03001150, p, &gPlayers[p->charFlags.partnerIndex], &cueOk) && cueOk) {
            ModPartnerAi_DispatchTargetCue(&gUnknown_03001150, p, &gPlayers[p->charFlags.partnerIndex], x, y);
        }
    }
    sub_8004428(x, y);
}

void sub_8004DD8(s32 qWorldX, s32 qWorldY)
{
    Player *p;
    s16 i;

    p = &gPlayers[PLAYER_1];
    for (i = 0; i < 4; i++, p++) {
        if ((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 4)) {
            sub_8005130(p, qWorldX, qWorldY);
        }
    }
}

// Result:
// TRUE     : In water
// FALSE    : Not in water
// *outYPos : Water's upper y-position
// TODO: WaterRange contains u16 values.
//       It is unlikely to cause problems, because maps would have to be huge,
//       but we may have to account for that.
//       Even so, the original IsInWater() code taking s16 coords leads to
//       ranges effectively only being half as big as they could be,
//       because of signed vs. unsigned checks of the same integer width.
bool16 IsInWater(CamCoord worldX, CamCoord worldY, s16 *outYPos)
{
    // TODO: waterRange type: (WaterRange *)
    u16 *waterRange;
    s16 i;
    s32 max;
    s16 temp_r1;

    temp_r1 = gStageData.waterRangesCount;
    if (temp_r1 == 0) {
        return FALSE;
    }

    waterRange = (u16 *)gStageData.waterRanges;
    for (i = 0; i < temp_r1; i++, waterRange += 4) {
        if ((waterRange[0] < worldX) && (waterRange[2] > worldX)) {
            if (outYPos != NULL) {
                *outYPos = waterRange[1];
            }

            if ((waterRange[1] < worldY) && (waterRange[3] > worldY)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

bool32 Player_PlaySong(Player *p, u16 song)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStart(song);
        return TRUE;
    }
    return FALSE;
}

s32 Player_PlayOrContinueSong(Player *p, u16 arg1)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStartOrContinue(arg1);
        return TRUE;
    }
    return FALSE;
}

void Player_StopSong(Player *p, u16 song)
{
    if ((&gPlayers[gStageData.playerIndex] == p) && (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO)) {
        m4aSongNumStop(song);
    }
}

bool32 Player_PlayEvent(Player *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    return (cue != 0) ? Player_PlaySong(p, cue) : FALSE;
}

bool32 Player_PlayOrContinueEvent(Player *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    return (cue != 0) ? (bool32)Player_PlayOrContinueSong(p, cue) : FALSE;
}

void Player_StopEvent(Player *p, int event, u16 gameCue)
{
    u16 cue = ModChar_SoundCue(p, event, gameCue);
    if (cue != 0) {
        Player_StopSong(p, cue);
    }
}

/* R8: the player touched the ground from the air (the game plays nothing here). Several of the
   landing paths can run in one frame; the event starts once per frame. */
void Player_LandEvent(Player *p)
{
    static u32 sLandFrame[NUM_MULTI_PLAYER_CHARS];
    int idx = (int)(p - &gPlayers[0]);
    if (idx < 0 || idx >= NUM_MULTI_PLAYER_CHARS || sLandFrame[idx] == gFrameCount + 1) {
        return;
    }
    sLandFrame[idx] = gFrameCount + 1;
    Player_PlayEvent(p, MOD_SND_LAND, 0);
}

#include "platform/shared/misc_store.h"

extern const void *gDemoRecordings[];
void DemoPlayAlloc(Player *p, s16 zoneIndex)
{
    const s32 BUFFER_SIZE = 0x1000;
    const void *demoInput = gDemoRecordings[zoneIndex];
    size_t demoBytes = MiscStore_GetDemoSize(zoneIndex);
    void *inputBuffer = EwramMalloc(BUFFER_SIZE);
    CpuFill16(0, inputBuffer, BUFFER_SIZE);
    if (demoInput != NULL && demoBytes > 0) {
        if (demoBytes > (size_t)BUFFER_SIZE) {
            demoBytes = (size_t)BUFFER_SIZE;
        }
        memcpy(inputBuffer, demoInput, demoBytes);
    }

    p->demoplayInput_Start = p->demoplayInput_Current = inputBuffer;
}

// // DemoPlayAlloc gets called on demo creation, but DemoPlayFree is not called when it is done.
void DemoPlayFree(Player *p)
{
    u16 *inputBuffer = p->demoplayInput_Start;

    if (inputBuffer) {
        EwramFree(inputBuffer);
    }

    p->demoplayInput_Start = NULL;
    p->demoplayInput_Current = NULL;
}

void Player_8004FC4(Player *p)
{
    u16 prevInput;
    u16 newInput;
    u16 *temp_r0;

    temp_r0 = p->demoplayInput_Current;
    newInput = *p->demoplayInput_Current;
    p->demoplayInput_Current = temp_r0 += 1;

    if (p->moveState & MOVESTATE_IGNORE_INPUT) {
        p->keyInput = 0;
        p->keyInput2 = 0;
    } else {
        prevInput = p->keyInput;
        p->keyInput = newInput;
        p->keyInput2 = newInput & ~prevInput;
    }
}

void Player_Flyer_SoundStop(Player *p)
{
    /* the character's own fly entry (nothing when it has none) */
    Player_StopEvent(p, MOD_SND_FLY, 0);
}

void Task_8005068(void)
{
    PlayerUnkC4 *temp_r1 = TASK_DATA(gCurTask);
    Player *p = &gPlayers[temp_r1->playerId];

    if (p->charFlags.someIndex != 5) {
        sub_801320C(p, p->spriteInfoBody);
        Player_AnimateAndDisplay(temp_r1->playerId);
        Player_UpdateBoxInForce(p); /* the shown pose's own collision box, or the move's (Step 3C2) */
        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            Player_RollingAnimateAndDisplayLimbs(temp_r1->playerId);
        }
        sub_8014670(p);
        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            sub_8017618(p);
        }
    }
}

void Task_80050E0(void)
{
    PlayerUnkC4 *temp_r1 = TASK_DATA(gCurTask);
    Player *p;

    p = &gPlayers[temp_r1->playerId];
    p->moveState2 = p->moveState;

    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) {
        if (p->charFlags.someIndex == 1) {
            sub_8026254(p);
        }
    }
}

void sub_8005130(Player *p, s32 qWorldX, s32 qWorldY)
{
    s32 dy;
    s32 dx;
    s32 distance;
    s32 max;
    s16 temp_r2;
    s32 qPlayerWorldX = p->qWorldX;
    s32 qPlayerWorldY = p->qWorldY;

    dx = I(qWorldX - qPlayerWorldX);
    dy = I(qWorldY - qPlayerWorldY);
    max = SQUARE(120);
    distance = SQUARE(dx) + SQUARE(dy);
    if ((max >= distance) && (p->unkBC >= distance)) {
        temp_r2 = SA2_LABEL(sub_8004418)(dy, dx);

        if (p->moveState & MOVESTATE_FACING_LEFT) {
            if ((temp_r2 <= 256) || (temp_r2 >= 768))
                return;
        } else {
            if ((temp_r2 >= 256) && (temp_r2 <= 768))
                return;
        }

        p->unkB0 = qWorldX;
        p->unkB4 = qWorldY;
        p->unkBC = distance;
        p->unkC2 = temp_r2;
    }
}

void sub_80051CC(Player *p, s32 qWorldX, s32 qWorldY)
{
    s32 dy;
    s32 dx;
    s32 distance;
    s32 max;
    s16 temp_r2;
    s32 qPlayerWorldX = p->qWorldX;
    s32 qPlayerWorldY = p->qWorldY;

    dx = I(qWorldX - qPlayerWorldX);
    dy = I(qWorldY - qPlayerWorldY);
    max = SQUARE(120);
    distance = SQUARE(dx) + SQUARE(dy);

    if ((max >= distance) && (p->unkBC >= distance)) {
        temp_r2 = SA2_LABEL(sub_8004418)(dy, dx);

        p->unkA8 = qWorldX;
        p->unkAC = qWorldY;
        p->unkB8 = distance;
        p->unkC0 = temp_r2;
    }
}

void Player_800522C(Player *p)
{
    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= MOVESTATE_IGNORE_INPUT;

    if (gStageData.act == 2) {
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= MOVESTATE_JUMPING;
        sub_8012FC0(p);
        p->charFlags.anim0 = 0x13;
    } else {
        sub_8012FA0(p);
        p->charFlags.anim0 = 0;
    }

    p->callback = Player_80052C8;
    Player_80052C8(p);
}

void Player_80052C8(Player *p)
{
    s16 *var_r1;
    s16 var_r0_2;
    u32 temp_r0;
    void (*var_r0)(Player * p);

    if (!sub_8015064(p)) {
        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            sub_8005800(p);
            sub_8015144(p);
            Player_801479C(p);
            sub_8016D30(p);
            sub_8012EB8(p);
        } else {
            sub_801350C(p);
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
        }
        if ((gStageData.unk4 == 1) || (gStageData.unk4 == 8) || (gStageData.unk4 == 2)) {
            p->callback = Player_80052C8;
        } else {
            if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                p->framesInvulnerable = 120;
            } else {
                p->framesInvulnerable = 0;
            }

            p->moveState &= ~MOVESTATE_IGNORE_INPUT;
            if (p->moveState & MOVESTATE_IN_AIR) {
                p->callback = Player_800DB30;
            } else {
                ModPlayerState_Enter(p, "shared.ground");
            }
        }
    }
}





void sub_80056CC(Player *p)
{
    if (p->moveState & MOVESTATE_IN_AIR) {
        p->unk26 = 0;
    }

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    sub_8012FA0(p);

    p->moveState |= (MOVESTATE_20000000 | MOVESTATE_2000000);
    p->charFlags.anim0 = 8;

    p->unk5A = 0;
    p->idleAndCamCounter = 30;
    p->charFlags.unk2D_0 = 0;
    Player_EnterStateNow(p, "shared.run_update");
}

void sub_8005778(Player *p)
{
    if (!sub_8014BC4(p) && !sub_8014A60(p) && !sub_8015568(p)) {
        sub_8005800(p);

        if (!sub_801480C(p)) {
            sub_8015144(p);
            if (!sub_8015064(p)) {
                Player_801479C(p);
                sub_8016D30(p);
                sub_8012EB8(p);
                sub_8016E00(p);

                if (--p->idleAndCamCounter == 0) {
                    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000);
                    Player_EnterStateNow(p, "shared.run");
                }
            }
        }
    }
}

void sub_8005800(Player *p)
{
    s16 temp_r0;
    s16 anim;
    s16 var_r0_2;
    s8 temp_r1_3;
    s8 var_r5;


    var_r5 = -1;
    if ((p->unk4E == 0) && (DPAD_SIDEWAYS & p->keyInput) != 0) {
        if (p->qSpeedGround > 0) {
            if (DPAD_RIGHT & p->keyInput) {
                sub_80059A0(p, 0);
            } else {
                var_r5 = sub_8005A24(p, 0);
            }
        } else if (p->qSpeedGround < 0) {
            if (DPAD_LEFT & p->keyInput) {
                sub_80059A0(p, 1);
            } else {
                var_r5 = sub_8005A24(p, 1);
            }
        } else {
            var_r5 = sub_8005B78(p);
        }
    } else {
        var_r5 = sub_8005B04(p);
    }
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (MOVESTATE_TAG_ACTION_CHARGED & p->moveState) {
            if (p->charFlags.state0_subCount > 3U) {
                p->qSpeedGround = Q(7);
                if (p->moveState & MOVESTATE_FACING_LEFT) {
                    p->qSpeedGround = -p->qSpeedGround;
                }
                p->charFlags.state0_subCount = 3;
            }

            switch (var_r5) {
                case 16:
                case 17:
                    var_r5 = 0x12;
                    break;
                case 0:
                    var_r5 = 3;
                    break;
                case 8:
                    var_r5 = 9;
                    break;
            }
        }

        if (var_r5 != -1) {
            p->charFlags.anim0 = var_r5;
        }
    }
    sub_8014E70(p);
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (((0x44 & p->moveState) == 0x40) && !((p->unk26 + 0x20) & 0xC0)) {
            if (((DPAD_RIGHT & p->keyInput) && !(DPAD_RIGHT & p->keyInput2))
                || ((DPAD_LEFT & p->keyInput) && !(DPAD_LEFT & p->keyInput2))) {
                if (!(MOVESTATE_TAG_ACTION_CHARGED & p->moveState)) {
                    var_r0_2 = 0x21;
                    p->charFlags.anim0 = var_r0_2;
                }
            } else {
                var_r0_2 = 0;
                p->charFlags.anim0 = var_r0_2;
            }
        } else {
            anim = p->charFlags.anim0;
            if ((anim != 0) && (anim != 0x11) && (anim != 0x10) && (anim != 3) && (anim != 0xE) && (anim != 0xF) && (anim != 0x12)) {
                if (MOVESTATE_TAG_ACTION_CHARGED & p->moveState) {
                    p->charFlags.anim0 = 9;
                } else {
                    p->charFlags.anim0 = 8;
                }
            }
        }
        if (p->moveState2 & 0x40) {
            p->moveState = -0x41 & p->moveState;
        }
    }
}

// TODO: Fake-match!
void sub_80059A0(Player *p, u16 arg1)
{
    s16 temp_r4;
    s32 r0;
    s32 temp_r5;
    s32 temp_r6;

    temp_r6 = p->unk90;
    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        p->charFlags.anim0 = 9;
    } else {
        p->charFlags.anim0 = 8;
    }

    r0 = arg1 << 0x10;
    temp_r5 = r0;
    if (temp_r5 == 0) {
        temp_r4 = +p->qSpeedGround;
    } else {
        temp_r4 = -p->qSpeedGround;
    }

    if (temp_r4 < p->unk8C) {
        temp_r4 += temp_r6;
        if (temp_r4 > p->unk8C) {
            temp_r4 = (u16)p->unk8C;
        }
    } else {
        p->boostEffectCounter += temp_r6;
    }
    if (temp_r5 == 0) {
        p->qSpeedGround = +temp_r4;
        p->moveState &= ~MOVESTATE_FACING_LEFT;
    } else {
        p->qSpeedGround = -temp_r4;
        p->moveState |= MOVESTATE_FACING_LEFT;
    }
}

s8 sub_8005A24(Player *p, s32 unused)
{
    s16 temp_r2;
    s16 var_r2;
    s32 var_r5;
    u16 temp_r1;
    u16 temp_r3;
    s16 var_r6;
    u8 result;
    void (*var_r0)(Player * p);
    s16 qSpeed;

    result = 0xFF;
    qSpeed = ABS(p->qSpeedGround);
    var_r6 = qSpeed - p->unk94;
    temp_r1 = p->charFlags.anim0;
    if (temp_r1 >= 16 && temp_r1 <= 18) {
        result = (u8)temp_r1;
    } else {
        if (var_r6 >= 512) {
            if (p->charFlags.state0_subCount > 3U) {
                result = 0x11;
            } else {
                if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
                    result = 0x12;
                } else {
                    result = 0x10;
                }
            }

            Player_PlayOrContinueEvent(p, MOD_SND_SKID, SE_STOPPING);
        }
    }

    if (var_r6 > 0 && var_r6 < 512) {
        if ((((p->qSpeedGround < 0)) && (1 & p->moveState)) || ((p->qSpeedGround > 0) && !(MOVESTATE_FACING_LEFT & p->moveState))) {
            if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) && (MOVESTATE_TAG_ACTION_CHARGED & p->moveState)) {
                ModPlayerState_Enter(p, "tag.skid_turn_around");
            } else {
                ModPlayerState_Enter(p, "shared.skid_turn_around");
            }
        }
    }
    if (p->qSpeedGround < 0) {
        var_r6 = -var_r6;
    }
    p->qSpeedGround = (s16)var_r6;

    return result;
}

u8 sub_8005B04(Player *p)
{
    s16 qSpeed;

    if ((p->qSpeedGround == 0) && !((p->unk26 + 0x20) & 0xC0)) {
        return 0U;
    }

    qSpeed = ABS(p->qSpeedGround);

    qSpeed -= ModChar_Friction(p); /* physics.friction */
    if (qSpeed < 0) {
        if (((p->unk26 + 0x20) & 0xC0) == 0) {
            p->qSpeedGround = 0;
            p->idleAndCamCounter = 360;
            return 0U;
        }
    }

    if (p->qSpeedGround < 0) {
        qSpeed = -qSpeed;
    }
    p->qSpeedGround = qSpeed;
    return 8U;
}

s8 sub_8005B78(Player *p)
{
    s8 result;
    s32 temp_r5;
    u32 temp_r3;
    void (*var_r0_2)(Player * p);

    temp_r5 = p->unk90;
    if ((MOVESTATE_FACING_LEFT & p->moveState) != ((DPAD_RIGHT & p->keyInput) >> 4)) {
        if (MOVESTATE_FACING_LEFT & p->moveState) {
            p->qSpeedGround = p->qSpeedGround - temp_r5;
        } else {
            p->qSpeedGround = p->qSpeedGround + temp_r5;
        }
        result = 8;

        sub_8012FA0(p);
    } else {
        if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
            ModPlayerState_Enter(p, "tag.skid_turn_around");
        } else {
            ModPlayerState_Enter(p, "shared.skid_turn_around");
        }

        result = 8;
    }

    return result;
}

void Player_8005BD4(Player *p)
{
    u32 temp_r2;
    u8 *temp_r1;
    u32 r6 = ((-((s32)p->moveState & 0x4)) >> 31) & 4;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~MOVESTATE_10000000;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_200);
    p->moveState |= r6;
    p->unk5C = 0x78;
    gStageData.unk4 = 5;
    sub_8012FA0(p);
    p->charFlags.unk2D_0 = 0;
    sub_8016F28(p);
    sub_8016F28(GET_SP_PLAYER_V0(PLAYER_2));
    Player_BoostModeDisengage(p);
    p->moveState &= ~MOVESTATE_GRAVITY_SWITCHED;
    p->callback = Player_8005CB8;
    Player_8005CB8(p);
}

void Player_8005CB8(Player *p)
{
    s32 var_r1;
    s32 var_r2;
    s16 screenX = I(p->qWorldX) - gCamera.x;

    if ((uintptr_t)p < (uintptr_t)GET_SP_PLAYER_V0(PLAYER_2)) {
        var_r2 = 0x96;
        var_r1 = 0x82;
    } else {
        var_r2 = 0x6E;
        var_r1 = 0x5A;
    }

    if ((s32)screenX < var_r1) {
        p->keyInput2 = DPAD_RIGHT;
        p->keyInput = DPAD_RIGHT;
    } else if ((s32)screenX > var_r2) {
        p->keyInput = DPAD_LEFT;
        p->keyInput2 = DPAD_LEFT;
    } else {
        p->keyInput = 0;
        p->keyInput2 = 0;
        if (!(p->moveState & 4)) {
            if (p->qSpeedGround == 0) {
                p->charFlags.anim0 = 0;
            }
        }
    }
    if ((sub_8015064(p) << 0x10) == 0) {
        if (!(p->moveState & 4)) {
            sub_8005800(p);
            sub_8015144(p);
            Player_801479C(p);
            sub_8016D30(p);
            sub_8012EB8(p);
            p->charFlags.anim0 = 8;
        } else {
            sub_8014940(p);
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            p->charFlags.anim0 = 0x18;
            if (!(p->moveState & 4)) {
                p->charFlags.anim0 = 8;
                Player_Flyer_SoundStop(p);
            }
        }
        p->callback = Player_8005CB8;
    }
}

void Player_8005DAC(Player *p)
{
    u32 temp_r2;
    u8 *temp_r1;
    u32 r6 = ((-((s32)p->moveState & 0x4)) >> 31) & 4;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~MOVESTATE_10000000;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_200);
    p->moveState |= r6;
    sub_8016F28(p);
    sub_8016F28(GET_SP_PLAYER_V0(PLAYER_2));
    Player_BoostModeDisengage(p);
    p->moveState &= ~MOVESTATE_GRAVITY_SWITCHED;
    gStageData.unk4 = 5;
    p->unk5C = 0x78;
    sub_8012FA0(p);
    p->callback = Player_800D8DC;
    Player_800D8DC(p);
}

void Player_8005E80(Player *p)
{
    s16 *temp_r0_2;
    s16 temp_r2;
    u8 *temp_r0;
    u8 var_r0;
    s32 r1;
    u32 gameMode;
    u16 time;
    StageData *pStageData;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    sub_8016F28(p);
    sub_8016F28(GET_SP_PLAYER_V0(PLAYER_2));
    Player_BoostModeDisengage(p);
    p->moveState &= ~0x10000;
    p->unk13C = 0;
    p->unk13D = 0;
    p->moveState &= ~0x20;
    p->sprColliding = NULL;
    p->qCamOffsetY = -0x320;
    if (p->charFlags.someIndex == 2) {
        Player *mainPlayer = &gPlayers[p->charFlags.partnerIndex];
        s32 targetX = I(mainPlayer->qWorldX) - 40;
        s32 minX = gCamera.x + 16;
        s32 targetY;
        s32 footY;
        s32 deltaL;
        s32 deltaR;
        s32 floorDelta;

        sub_8012FA0(p);
        p->moveState &= ~MOVESTATE_IN_AIR;
        if (targetX < minX) {
            targetX = minX;
        }
        p->qWorldX = Q(targetX);
        p->layer = mainPlayer->layer;
        targetY = I(mainPlayer->qWorldY) + mainPlayer->spriteOffsetY - p->spriteOffsetY;
        footY = targetY + p->spriteOffsetY;
        deltaL = SA2_LABEL(sub_801E6D4)(footY, targetX - 2 - p->spriteOffsetX, p->layer, 8, NULL, SA2_LABEL(sub_801EE64));
        deltaR = SA2_LABEL(sub_801E6D4)(footY, targetX + 2 + p->spriteOffsetX, p->layer, 8, NULL, SA2_LABEL(sub_801EE64));
        floorDelta = (deltaL < deltaR) ? deltaL : deltaR;
        if (p->spriteOffsetX > PLAYER_PLAIN_HALF_W) {
            /* a bottom wider than the original's: the points between the feet too (Step 3C2 item 5) */
            s32 a = targetX - 2 - p->spriteOffsetX, span = 2 * (2 + p->spriteOffsetX);
            s32 n = (span + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP;
            for (s32 i = 1; i < n; i++) {
                s32 d = SA2_LABEL(sub_801E6D4)(footY, a + span * i / n, p->layer, 8, NULL, SA2_LABEL(sub_801EE64));
                floorDelta = MIN(floorDelta, d);
            }
        }
        if (floorDelta > -40 && floorDelta < 40) {
            targetY += floorDelta;
        }
        p->qWorldY = Q(targetY);
    }

    gameMode = CURRENT_GAME_MODE;
    if (gameMode == 6) {
        r1 = gStageData.unk5;
        r1 >>= (gStageData.playerIndex * 2);
        r1 &= 3;
        if (r1 == 0) {
            p->charFlags.anim0 = 0x9E;
        } else {
            p->charFlags.anim0 = gameMode;
        }
    } else if ((gStageData.levelTimer <= gMedalTimes[gStageData.currentLevel][0]) && (gStageData.unk20 == 0)) {
        p->charFlags.anim0 = 0x9E;
        Player_PlayEvent(p, MOD_SND_VOICE_VICTORY_GOLD, 0);
    } else {
        p->charFlags.anim0 = 0x9D;
        Player_PlayEvent(p, MOD_SND_VOICE_VICTORY, 0);
    }

    if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) && ModChar_HasAttackCompanion(p)) {
        if ((CURRENT_GAME_MODE != GAME_MODE_MP_MULTI_PACK) || (p->charFlags.anim0 == 0x9E)) {
            p->moveState &= ~1;
            if (p->charFlags.anim0 == 0x9D) {
                sub_801EBC0(6U, p);
            } else {
                sub_801EBC0(7U, p);
            }
        }
    }
    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        p->idleAndCamCounter = 30;
        p->callback = Player_800D944;
        Player_800D944(p);
        return;
    }
    sub_80299FC();
    if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK || CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
        u8 zone = gStageData.zone;
        if (gStageData.act == 7) {
            var_r0 = 3;
        } else {
            var_r0 = gStageData.act - 3;
        }

        if (LOADED_SAVE->timeRecords.table[zone][var_r0][0].time > gStageData.levelTimer) {
            sub_8003DF0(MUS_TIME_ATTACK_CLEAR_2);
        } else {
            sub_8003DF0(MUS_TIME_ATTACK_CLEAR_1);
        }
    } else if (gStageData.zone == 7) {
        sub_8003DF0(MUS_FINAL_CLEAR);
    } else {
        u8 map = gStageData.currentLevel;
        if ((gStageData.levelTimer <= gMedalTimes[map][0]) && (gStageData.unk20 == 0)) {
            sub_8003DF0(MUS_STAGE_CLEAR_GOLD);
        } else {
            sub_8003DF0(MUS_STAGE_CLEAR);
        }
    }
    p->idleAndCamCounter = 30;
    p->callback = Player_800D944;
    Player_800D944(p);
}

void Player_800613C(Player *p)
{
    u32 temp_r2;
    u8 *temp_r1;
    u32 r5;
    sub_8016F28(p);
    r5 = ((-((s32)p->moveState & 0x4)) >> 31) & 4;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_200);
    p->moveState |= r5;
    p->moveState &= ~1;
    gStageData.unk4 = 5;
    sub_8012FA0(p);
    p->callback = Player_80061D8;
    Player_80061D8(p);
}

void Player_80061D8(Player *p)
{
    p->keyInput = DPAD_RIGHT;
    p->keyInput2 = DPAD_RIGHT;

    if (!(p->moveState & MOVESTATE_IN_AIR)) {
        sub_8005800(p);
        sub_8015144(p);
        Player_801479C(p);
        sub_8016D30(p);
        sub_8012EB8(p);
    } else {
        sub_8014940(p);
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        p->charFlags.anim0 = 0x18;

        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            p->charFlags.anim0 = 8;
            Player_Flyer_SoundStop(p);
        }
    }

    p->callback = Player_80061D8;
}



void sub_80063B4(Player *p, s32 arg1)
{
    PlayerSpriteInfo *playerSprite;
    u8 temp_r2;

    arg1 = ModLoader_ScaleJumpImpulse(arg1);
    arg1 = ModChar_ScaleJumpImpulse(p, arg1);
    temp_r2 = p->unk26 - 0x40;
    p->qSpeedAirX += I(arg1 * (COS_24_8(temp_r2 * 4)));
    p->qSpeedAirY += I(arg1 * (SIN_24_8(temp_r2 * 4)));
    p->charFlags.unk2C_04 = 0;
    Player_PlayOrContinueEvent(p, MOD_SND_JUMP, SE_JUMP);

    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
}





void Player_8006654(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    u8 v;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= 4;
    Player_8012FE0(p);
    p->charFlags.anim0 = 109;
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->unk26 - 0x40;
    p->qSpeedAirX += ((COS_24_8(v * 4) * 39) >> 3);
    p->qSpeedAirY += ((SIN_24_8(v * 4) * 39) >> 3);

    p->charFlags.unk2C_04 = 1;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_800673C(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    u8 v;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= MOVESTATE_IN_AIR;
    Player_8012FE0(p);
    p->charFlags.anim0 = 179;
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->unk26 - 0x40;
    p->qSpeedAirX += ((COS_24_8(v * 4) * 39) >> 3);
    p->qSpeedAirY += ((SIN_24_8(v * 4) * 39) >> 3);

    p->charFlags.unk2C_04 = 1;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_8006824(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    u32 temp_r1;
    u8 *temp_r1_2;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_IN_AIR;
    Player_8012FE0(p);
    p->charFlags.unk2C_04 = 1;

    p->charFlags.anim0 = 109;
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->qSpeedAirX < Q(0.00)) {
        p->qSpeedAirX = -Q(5);
    } else {
        p->qSpeedAirX = +Q(5);
    }
    p->qSpeedAirY = -Q(7);

    p->qWorldX += p->qSpeedAirX;
    p->qWorldY += p->qSpeedAirY;

    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_80068EC(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    s32 var_r3;
    u32 temp_r1;
    u8 *temp_r1_2;
    u8 v;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_JUMPING;
    Player_8012FF0(p);

    if (ABS(p->qSpeedAirX) < 0x140) {
        p->charFlags.anim0 = 0x13;
    } else {
        p->charFlags.anim0 = 0x14;
    }

    if (p->moveState & MOVESTATE_80) {
        var_r3 = 0x2A0;
    } else {
        var_r3 = 0x4E0;
    }

    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->unk26 - 0x40;
    p->qSpeedAirX += ((COS_24_8(v * 4) * var_r3) >> 8);
    p->qSpeedAirY += ((SIN_24_8(v * 4) * var_r3) >> 8);
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_80069E4(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    s32 var_r3;
    u32 temp_r1;
    u8 *temp_r1_2;
    u8 v;
    s32 qSpeed;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_JUMPING;
    Player_8012FF0(p);

    if (ABS(p->qSpeedAirX) < 0x140) {
        p->charFlags.anim0 = 0x13;
    } else {
        p->charFlags.anim0 = 0x14;
    }

    if (p->moveState & MOVESTATE_80) {
        var_r3 = 0x2A0;
    } else {
        var_r3 = 0x4E0;
    }

    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    v = p->unk26 - 0x40;
    p->qSpeedAirX += ((COS_24_8(v * 4) * var_r3) >> 8);
    p->qSpeedAirY += ((SIN_24_8(v * 4) * var_r3) >> 8);
    p->qSpeedAirY >>= 2;
    p->qSpeedAirY += p->qSpeedAirY >> 2;
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_8006AE4(Player *p)
{
    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_JUMPING;
    sub_8012FC0(p);

    if (ABS(p->qSpeedAirX) < Q(1.25)) {
        p->charFlags.anim0 = 19;
    } else {
        p->charFlags.anim0 = 20;
    }

    {
        PlayerSpriteInfo *playerSprite = p->spriteInfoBody;
        playerSprite->s.frameFlags &= ~0x4000;
    }

    Player_EnterStateNow(p, "shared.airborne_update_no_tag_charge");
}

void Player_8006B8C(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    s32 var_r3;
    u32 temp_r1;
    u8 *temp_r1_2;
    u8 v;
    s32 qSpeed;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~0x20;
    p->moveState |= MOVESTATE_IN_AIR;
    sub_8012FA0(p);

    p->charFlags.anim0 = 0x6C;

    if (p->moveState & MOVESTATE_80) {
        var_r3 = 0x2A0;
    } else {
        var_r3 = 0x4E0;
    }

    v = p->unk26 - 0x40;
    p->qSpeedAirX += ((COS_24_8(v * 4) * var_r3) >> 8);
    p->qSpeedAirY += ((SIN_24_8(v * 4) * var_r3) >> 8);
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    Player_EnterStateNow(p, "shared.launched_air_update");
}


void Player_8006CF0(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    s32 var_r3;
    u32 temp_r1;
    u8 *temp_r1_2;
    u8 v;
    s32 qSpeed;
    s32 theta;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~0x20;
    p->moveState |= MOVESTATE_IN_AIR;
    sub_8012FA0(p);

    p->charFlags.anim0 = 11;

    theta = 768;
    var_r3 = 0x4E0;
    p->qSpeedAirX += ((COS_24_8(theta) * var_r3) >> 8);
    p->qSpeedAirY += ((SIN_24_8(theta) * var_r3) >> 8);
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    p->callback = Player_800EB5C;
    Player_800EB5C(p);
}

void Player_8006DB8(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s16 var_r0;
    s16 var_r1;
    s32 var_r1_2;
    s32 var_r3;
    s32 var_r5;
    u8 v;

    var_r5 = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT);

    p->moveState |= (MOVESTATE_20000000 | MOVESTATE_IN_AIR);
    p->moveState |= var_r5;

    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;
    p->idleAndCamCounter = 0xa;

    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->charFlags.anim0 = 0x6C;
        p->callback = Player_8006E70;
        Player_8006E70(p);
    }
}

void Player_8006E70(Player *p)
{
    if (!sub_8014BC4(p)) {
        if ((p->charFlags.state1 == 0) && ((s32)p->qSpeedAirY >= 0)) {
            p->charFlags.state1 = 1;
        } else if (p->charFlags.state1 == 1) {
            if (0x4000 & p->spriteInfoBody->s.frameFlags) {
                p->spriteInfoBody->s.frameFlags &= ~0x4000;
                p->charFlags.state1 = 2;
            }
        }
        sub_8014940(p);

        if (!sub_8015064(p)) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);

            if (--p->idleAndCamCounter == 0) {
                p->callback = Player_8006F98;
            }
        }
    }
}


void Player_8006F98(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s32 var_r5;
    u8 v;

    var_r5 = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT);

    p->moveState |= (MOVESTATE_IN_AIR);
    p->moveState |= var_r5;

    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->charFlags.anim0 = 0x6C;
        Player_EnterStateNow(p, "shared.launched_air_update");
    }
}

void Player_8007044(Player *p)
{
    PlayerSpriteInfo *playerSprite;
    s32 var_r5;
    u8 v;

    var_r5 = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT);

    p->moveState |= (MOVESTATE_IN_AIR);
    p->moveState |= var_r5;

    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        s32 qSpeed = p->qSpeedAirY;
        p->qSpeedAirY = -qSpeed;
    }

    p->charFlags.unk2C_04 = 1;
    p->charFlags.state1 = 0;
    playerSprite = p->spriteInfoBody;
    playerSprite->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        Player_EnterStateNow(p, "tag.jump_hold");
    } else {
        p->charFlags.anim0 = 109;
        Player_EnterStateNow(p, "shared.launched_airborne_update");
    }
}

void Player_8007110(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= MOVESTATE_IN_AIR;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_40000);
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x6E;
    p->charFlags.state1 = 0;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}

void Player_80071A8(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= MOVESTATE_IN_AIR;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_40000);
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x6C;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_8007240(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState |= MOVESTATE_IN_AIR;
    p->moveState |= (MOVESTATE_IGNORE_INPUT | MOVESTATE_40000);
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x18;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}

void Player_80072D8(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT);
    p->moveState |= MOVESTATE_IN_AIR;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->charFlags.anim0 = 0x7F;
    Player_EnterStateNow(p, "shared.launched_airborne_update");
}



















// TODO: Fake-match!






typedef struct { u8 low : 4; u8 high : 4; } UnkEC_BF;

// (90.44%) https://decomp.me/scratch/FrTJ0
void Player_8008A8C(Player *p)
{
    s32 var_r3;
    u32 temp_r0_2;
    u8 var_r1;
    s32 var_r6;
    s32 var_r0;
    s32 var_r1_2;

    if (++p->idleAndCamCounter > 0x1F) {
        p->qCamOffsetY = 0;
        temp_r0_2 = (p->moveState & ~(0x22000040)) | 4;
        p->moveState = temp_r0_2;
        if (temp_r0_2 & MOVESTATE_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
        return;
    }
    if (gUnknown_03001060.unk7 != gUnknown_03001060.unk8) {
        return;
    }

    for (var_r1 = 0; var_r1 < 4; var_r1++) {
        if (p == &gPlayers[var_r1]) {
            var_r6 = var_r1;
            break;
        }
    }

    var_r3 = (2 & var_r6) | (1 & ~(var_r6 & 1));
    if (!((gUnknown_03001060.unk7 >> var_r3) & 1)) {
        var_r3 &= 1;
    }
    if ((gUnknown_03001060.unk8 >> var_r3) & 1) {
        if (((gUnknown_03001060.unk9 >> (var_r3 + 4)) & 1) && ((gUnknown_03001060.unk9 >> (var_r6 + 4)) & 1)) {
            u8 val;
            p->unkE8.x = I(gPlayers[var_r3].qWorldX);
            p->unkE8.y = I(gPlayers[var_r3].qWorldY);
            val = GetBit(gUnknown_03001060.unk9, var_r3);
            p->unkEC = (p->unkEC & -0x10) | val;
            var_r1_2 = ((gPlayers[var_r3].moveState >> 16) & 0x1) << 4;
            var_r0 = p->unkEC & 0xF;
        } else {
            u8 unk27;
            p->unkE8.x = I(p->qWorldX);
            p->unkE8.y = I(p->qWorldY);
            unk27 = p->layer;
            ((UnkEC_BF *)&p->unkEC)->low = unk27;
            var_r1_2 = ((p->moveState >> 16) & 0x1) << 4;
            var_r0 = p->unkEC & 0xF;
        }
        p->unkEC = (s8)(var_r0 | var_r1_2);
    }
    p->idleAndCamCounter = 0;
    p->callback = Player_800ED80;
}

void Player_8008C1C(Player *p)
{
    p->qWorldX = Q((u16)p->unkE8.x);
    p->qWorldY = Q((u16)p->unkE8.y);
    p->layer = (u8)((u32)(p->unkEC << 0x1C) >> 0x1C);

    if (0xF0 & p->unkEC) {
        p->moveState |= MOVESTATE_GRAVITY_SWITCHED;
    } else {
        p->moveState &= ~MOVESTATE_GRAVITY_SWITCHED;
    }

    p->framesInvulnerable = TIME(0, 2);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    p->qCamOffsetY = 0;
    gUnknown_03001060.unk8 = 0;
    gUnknown_03001060.unk9 = 0;

    if (&gPlayers[gStageData.playerIndex] == p) {
        gCamera.x = I(p->qWorldX) - DISPLAY_CENTER_X;
        gCamera.SA2_LABEL(unk10) = gCamera.x;
        gCamera.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCamera.SA2_LABEL(unk14) = gCamera.y;
    }
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
}



void Player_HitWithoutRings(Player *p)
{
    Player *partner;

    if (!ModEvent_PlayerDeath(p)) {
        return; /* a mod cancelled the death */
    }
    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;

    p->moveState &= ~(MOVESTATE_COLLIDING_ENT | MOVESTATE_FACING_LEFT);
    p->moveState &= 0xEFFFFFFF;
    p->moveState |= MOVESTATE_DEAD;
    Player_8012FE0(p);
    p->charFlags.anim0 = 0x67;
    p->unk13C = 0;
    p->unk13D = 0;
    p->framesInvincible = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qCamOffsetY = 0;
    p->framesInvulnerable = TIME(0, 2);

    sub_8016F28(p);
    p->moveState &= ~MOVESTATE_2000000;
    Player_PlayEvent(p, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS);
    Player_PlayEvent(p, MOD_SND_VOICE_DEATH, 0);
    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) {
        if (p->charFlags.someIndex == 1) {
            partner = &gPlayers[p->charFlags.partnerIndex];
            if (!(partner->moveState & MOVESTATE_DEAD)) {
                Player_8009518(partner);
            }
            sub_80278DC();
            if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                sub_8027878(gStageData.lives);
            }
        }
    }
    Player_EnterStateNow(p, "shared.death_update");
}

#define Player_800913C_PSET(_player)                                                                                                       \
    (_player)->moveState = MOVESTATE_IGNORE_INPUT;                                                                                         \
    (_player)->qWorldX = Q(gStageData.respawnX);                                                                                           \
    (_player)->qWorldY = Q(gStageData.respawnY);                                                                                           \
    (_player)->qSpeedAirX = 0;                                                                                                             \
    (_player)->qSpeedAirY = 0;                                                                                                             \
    (_player)->qSpeedGround = 0;                                                                                                           \
    (_player)->charFlags.boostIsActive = 0;                                                                                                \
    (_player)->boostEffectCounter = 0;                                                                                                     \
    (_player)->layer = PLAYER_LAYER_BACK;                                                                                                  \
    (_player)->timeSinceTagActionDelay = 0;                                                                                                \
    (_player)->timeSinceTagActionCharge = 0;                                                                                               \
    (_player)->unk44 = 0;                                                                                                                  \
    (_player)->Spindash_Velocity = 0;                                                                                                      \
    (_player)->unk48 = 0;                                                                                                                  \
    (_player)->framesInvulnerable = 0;                                                                                                     \
    (_player)->framesInvincible = 0;                                                                                                       \
    (_player)->unk4E = 0;                                                                                                                  \
    (_player)->boostEffectCounter = 0;                                                                                                     \
    (_player)->idleAndCamCounter = 0;                                                                                                      \
    (_player)->unk54 = 0;                                                                                                                  \
    (_player)->unk59 = 0;                                                                                                                  \
    (_player)->unk5A = 0;                                                                                                                  \
    (_player)->unk5B = 0;                                                                                                                  \
    (_player)->timerSpeedup = 0;                                                                                                           \
    (_player)->timerSlowItem = 0;                                                                                                          \
    (_player)->unk62 = 0;                                                                                                                  \
    (_player)->unk64 = 0;                                                                                                                  \
    (_player)->unk66 = 0;                                                                                                                  \
    (_player)->unk68 = 0;

void PlayerPhys_MpDeathSync(void)
{
    sub_80278DC();
    if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
        sub_8027878(gStageData.lives);
    }
}

void PlayerPhys_PlayerDeathDone(Player *p)
{
    Player *partner;
    u32 temp_r0;

    partner = &gPlayers[p->charFlags.partnerIndex];
    if (p->charFlags.someIndex == 2) {
        if (((s32)partner->framesInvulnerable > 0) && (CURRENT_GAME_MODE == GAME_MODE_SINGLE_PLAYER)) {
            return;
        }
        if ((CURRENT_GAME_MODE == GAME_MODE_SINGLE_PLAYER) && (gStageData.lives == 0) && (partner->moveState & MOVESTATE_DEAD)) {
            return;
        }
        p->qSpeedGround = 0;
        p->qSpeedAirY = 0;
        p->qSpeedAirX = 0;
        p->qWorldX = partner->qWorldX;
        p->qWorldY = partner->qWorldY;
        p->layer = partner->layer;
        p->framesInvulnerable = 0x78;
        p->unk56 = 0xE;
        p->unk57 = 0x3C;
        temp_r0 = p->moveState & ~MOVESTATE_DEAD;
        p->moveState = temp_r0;
        p->moveState = (temp_r0 & ~MOVESTATE_GRAVITY_SWITCHED) | (partner->moveState & MOVESTATE_GRAVITY_SWITCHED);
        ModPlayerState_Enter(p, "shared.ground");
        return;
    }

    if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
        sub_8003D2C();
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        CreateMainMenu(0, 2);
        return;
    }

    if (CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
        sub_8003D2C();
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        CreateMainMenu(0, 3);
        return;
    }

    if (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE)) {
        if (gStageData.lives == 0) {
            if (gStageData.act != 9) {
                sub_8002414();
            }
            goto block_22;
        } else if (gStageData.act == 9) {
        block_22:
            p->callback = Player_800DF9C;
            return;
        }
        gStageData.lives--;
            ModEvent_LifeLoss(p);
        if (((u32)gStageData.zone < 7) && ((u32)gStageData.act > 2U) && ((u32)gStageData.act < 7)) {
            gStageData.flagSpKey = 0;
        }
        partner = &gPlayers[p->charFlags.partnerIndex];
        if (partner->charFlags.someIndex == 2) {
            partner->framesInvulnerable = 0;
        }
        sub_8001D58(&sub_8002388, 0);
        return;
    }
    if (gStageData.unk4 == 5) {
        p->framesInvulnerable = TIME(0, 0.5);
        return;
    }

    Player_800913C_PSET(p);
    p->unk56 = 14;
    p->unk57 = 60;

    gStageData.unkBD = 1;
    p->callback = Player_800522C;
    if (p->charFlags.someIndex == 1) {
        gStageData.rings = 1;
    }
    gStageData.unkBB = 7;
    MPlayStop(&gMPlayInfo_SE1);
    MPlayStop(&gMPlayInfo_SE2);
    MPlayStop(&gMPlayInfo_SE3);
    partner = &gPlayers[p->charFlags.partnerIndex];
    if (partner->charFlags.someIndex == 2) {
        Player_800913C_PSET(partner);
        p->unk56 = 14; // TODO: Should these not be set to partner->?
        p->unk57 = 60;
        partner->callback = Player_800522C;
    }
    gCamera.x = gCamera.SA2_LABEL(unk10) = gStageData.respawnX - DISPLAY_CENTER_X;
    gCamera.y = gCamera.SA2_LABEL(unk14) = gStageData.respawnY - DISPLAY_CENTER_Y;
}


void Player_8009518(Player *p)
{
    Player *partner;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    sub_8016F28(p);

    p->moveState &= 0xEDFFFFFF;
    p->moveState &= ~(MOVESTATE_COLLIDING_ENT | MOVESTATE_FACING_LEFT);
    p->moveState |= MOVESTATE_DEAD;
    p->charFlags.anim0 = 0xA2;
    p->unk13C = 0;
    p->unk13D = 0;
    p->framesInvincible = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;

    if ((gStageData.levelTimer == (MAX_COURSE_TIME - 1)) && (gStageData.unk2 == 0)) {
        // TODO: You get longer invulnerability when you reached the max timer?
        p->framesInvulnerable = TIME(0, 10);
    } else {
        p->framesInvulnerable = TIME(0, 2);
    }

    Player_EnterStateNow(p, "shared.partner_death_update");
}

void PlayerPhys_PartnerDeathDone(Player *p)
{
    if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK || CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
        sub_8003D2C();
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        CreateMainMenu(0, 2);
        return;
    }

    if (CURRENT_GAME_MODE != GAME_MODE_MP_MULTI_PACK) {
        if ((gStageData.lives == 0) && (gStageData.act != 9)) {
            sub_8002414();
            p->callback = Player_800DF9C;
            return;
        } else {
            gStageData.lives--;
            ModEvent_LifeLoss(p);
            sub_8001D58(sub_8002388, 0);
            return;
        }
    }

    MPlayStop(&gMPlayInfo_SE1);
    MPlayStop(&gMPlayInfo_SE2);
    MPlayStop(&gMPlayInfo_SE3);

    if (p->charFlags.someIndex == 1) {
        gStageData.rings = 1;
    }

    gStageData.unkBB = 7;

    Player_800913C_PSET(p);

    p->unk56 = 14;
    p->unk57 = 60;
    gStageData.unkBD = 1;

    p->callback = Player_800522C;

    gCamera.x = gStageData.respawnX;
    gCamera.y = gStageData.respawnY;
}



void Player_8009850(Player *p)
{
    u8 *temp_r0;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    sub_8016F28(p);
    p->moveState &= ~MOVESTATE_2000000;
    if (p->charFlags.anim0 != 0x66) {
        p->charFlags.anim0 = 0x66;
    }
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->qSpeedGround = 0;
    p->callback = Player_800EB58;
}

void Player_80098D8(Player *p)
{
    Player *partner;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState = (p->moveState & ~6) | MOVESTATE_GRINDING;
    sub_8012FA0(p);

    partner = GET_SP_PLAYER_V1(PLAYER_2);
    (void)partner;
    {
        s16 grindAnim;
        if (ModChar_PlayerSlot(p, MOD_SLOT_GRINDING_NEUTRAL, &grindAnim, NULL)
            && ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_2, grindAnim)) {
            p->charFlags.anim0 = 177;
        } else {
            p->charFlags.anim0 = (EPlayerAnimStatesSA3)ModChar_PlayerSlotState(p, MOD_SLOT_GRINDING_NEUTRAL);
        }
    }

    if (p->qSpeedAirX > -Q(1) && p->qSpeedAirX < +Q(1)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedGround = -Q(1);
        } else {
            p->qSpeedGround = +Q(1);
        }
    } else {
        p->qSpeedGround = p->qSpeedAirX;
    }

    p->layer = PLAYER_LAYER_FRONT;
    p->charFlags.unk2D_0 = p->unkA4;
    p->charFlags.unk2C_04 = 0;
    p->unk5A = 0;
    Player_PlaySong(p, SE_GRINDING);
    p->callback = sub_80099FC;
    sub_80099FC(p);
}

void sub_80099FC(Player *p)
{
    s8 dir;

    if (p->moveState & MOVESTATE_IN_AIR) {
        Player_StopSong(p, SE_GRINDING);
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    } else {
        sub_80151C4(p);
        if (sub_8015064(p)) {
            return;
        }
        Player_801479C(p);
        sub_8016D30(p);
        sub_8014FA4(p);
        dir = +1;
        if (p->qSpeedGround < 0) {
            dir = -1;
        }
        if (dir < 0) {
            p->moveState |= MOVESTATE_FACING_LEFT;
        } else {
            p->moveState &= ~MOVESTATE_FACING_LEFT;
        }

        if (sub_801480C(p) != 0) {
            p->moveState &= ~MOVESTATE_GRINDING;
            Player_StopSong(p, SE_GRINDING);
            p->layer = PLAYER_LAYER_BACK;
            p->charFlags.unk2C_01 = 0;
            return;
        } else {
            sub_800D81C(p);
            sub_8012EB8(p);
            if ((p->qSpeedGround == 0) && (p->unk26 == 0)) {
                p->layer = PLAYER_LAYER_BACK;
                p->charFlags.unk2C_01 = 0;
                Player_StopSong(p, SE_GRINDING);
                p->moveState &= ~MOVESTATE_GRINDING;
                Player_8012FE0(p);
                p->charFlags.anim0 = 0x18;
                ModPlayerState_Enter(p, "shared.airborne_keep_anim");
                return;
            }
        }
    }

    sub_8014BC4(p);
    if (MOVESTATE_GRINDING & p->moveState) {
        if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
            p->layer = PLAYER_LAYER_BACK;
            Player_StopSong(p, SE_GRINDING);
            p->moveState &= ~MOVESTATE_GRINDING;
            p->moveState |= MOVESTATE_IN_AIR;
            ModPlayerState_Enter(p, "tag.jump_hold");
        }
    }

    p->charFlags.unk2C_01 = 0;
}

void Player_8009B4C(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u32 temp_r1;

    sub_8009D74(p);
    temp_r1 = p->moveState;
    if (temp_r1 & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (temp_r1 & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        temp_r2 = p->spriteInfoBody;
        temp_r2->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.anim0 = 109;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");
    if ((sub_8014BC4(p) << 0x10) == 0) {
        sub_801350C(p);
        sub_8014940(p);
        if ((sub_8015064(p) << 0x10) == 0) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);
        }
    }
}

void Player_8009BF0(Player *p)
{
    sub_8009D74(p);
    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        p->spriteInfoBody->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.anim0 = 0x18;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");
    if ((sub_8014BC4(p) << 0x10) == 0) {
        sub_801350C(p);
        sub_8014940(p);
        if ((sub_8015064(p) << 0x10) == 0) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);
        }
    }
}

void Player_8009C94(Player *p)
{
    sub_8009D74(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->charFlags.anim0 = 109;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");

    if (!sub_8014BC4(p)) {
        sub_801350C(p);
        sub_8014940(p);
        if (!sub_8015064(p)) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);
        }
    }
}

void Player_8009D04(Player *p)
{
    sub_8009D74(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->charFlags.anim0 = 0x18;
    ModPlayerState_Enter(p, "shared.launched_airborne_update");

    if (!sub_8014BC4(p)) {
        sub_801350C(p);
        sub_8014940(p);
        if (!sub_8015064(p)) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);
        }
    }
}

void sub_8009D74(Player *p)
{
    PlayerSpriteInfo *temp_r2_2;
    s16 qSpeedFactorX;
    s32 temp_r6;
    s16 qSpeedFactorY;
    u32 moveState;
    u32 temp_r7;
    u8 temp_r0;

    temp_r0 = p->unkA4;
    temp_r7 = temp_r0 >> 4;
    temp_r6 = 0xF & temp_r0;
    moveState = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT);
    p->moveState |= 4;
    p->moveState |= moveState;
    qSpeedFactorX = gQSpringDirectionNormals[temp_r7][0];
    qSpeedFactorY = gQSpringDirectionNormals[temp_r7][1];

    if (MOVESTATE_GRAVITY_SWITCHED & p->moveState) {
        qSpeedFactorY = -qSpeedFactorY;
    }

    if (qSpeedFactorX != 0) {
        p->qSpeedAirX = (qSpeedFactorX * gUnknown_080CF468[temp_r6]) >> 4;
        if (p->qSpeedAirX < 0) {
            p->moveState |= 1;
        } else if (p->qSpeedAirX > 0) {
            p->moveState &= ~1;
        }
    }

    if (qSpeedFactorY != 0) {
        p->qSpeedAirY = (qSpeedFactorY * gUnknown_080CF468[temp_r6]) >> 4;
    }
    temp_r2_2 = p->spriteInfoBody;
    temp_r2_2->s.frameFlags &= ~0x4000;
    p->charFlags.unk2C_04 = 1;
    p->charFlags.state1 = 0;
    p->charFlags.unk2D_0 = 0;
}

void Player_8009E8C(Player *p)
{
    PlayerSpriteInfo *temp_r2_2;
    s16 qSpeedFactorX;
    s32 temp_r6;
    s16 qSpeedFactorY;
    u32 moveState;
    u32 temp_r7;
    u8 temp_r0;

    moveState = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT | MOVESTATE_COLLIDING_ENT);
    p->sprColliding = NULL;
    p->moveState |= 4;
    p->moveState |= moveState;
    sub_8012FA0(p);

    p->charFlags.unk2D_0 = 0;
    temp_r2_2 = p->spriteInfoBody;
    temp_r2_2->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState &= ~(MOVESTATE_2000000 | MOVESTATE_2);
        p->moveState |= MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 21;
        sub_8012FA0(p);
        p->spriteInfoBody->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
    } else {
        p->charFlags.anim0 = 108;
        p->charFlags.state1 = 0;
        Player_EnterStateNow(p, "shared.launched_air_update");
    }
}

void Player_8009F7C(Player *p, s16 someX, s16 someY)
{
    PlayerSpriteInfo **temp_r5;
    PlayerSpriteInfo *temp_r1_2;
    PlayerSpriteInfo *temp_r1_4;
    u32 moveState;
    u32 temp_r1_3;
    u8 *temp_r0;

    moveState = p->moveState & MOVESTATE_TAG_ACTION_CHARGED;
    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~(MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT | MOVESTATE_COLLIDING_ENT);
    p->sprColliding = NULL;
    p->moveState |= 0xC;
    p->moveState |= moveState;
    temp_r5 = &p->spriteInfoBody;
    temp_r1_2 = *temp_r5;
    temp_r1_2->s.frameFlags &= ~0x4000;
    p->qSpeedAirX += someX;
    p->qSpeedAirY = someY - ModChar_ScaleJumpImpulse(p, Q(4.875)); /* launch pads throw by the jump impulse */
    Player_PlaySong(p, SE_LAUNCH_PAD);
    temp_r1_3 = p->moveState;
    if (temp_r1_3 & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (temp_r1_3 & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        temp_r1_4 = *temp_r5;
        temp_r1_4->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.unk2C_04 = 1;
    p->charFlags.anim0 = 0x6E;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_800A094(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r1;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState = (p->moveState | MOVESTATE_JUMPING) & ~MOVESTATE_10000000;
    sub_8012FC0(p);
    p->charFlags.anim0 = 0x13;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    ModPlayerState_Enter(p, "shared.airborne_update");
    if ((sub_8014BC4(p) << 0x10) == 0) {
        sub_801350C(p);
        sub_8014940(p);
        if ((sub_8015064(p) << 0x10) == 0) {
            sub_8016E50(p);
            sub_8016D30(p);
            sub_8016EB0(p);
            Player_80149E4(p);
            sub_8017004(p);
        }
    }
}

void Player_800A168(Player *p)
{
    PlayerSpriteInfo *temp_r2_2;
    u8 *temp_r1;
    u8 *temp_r2;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState = (p->moveState & ~6) | 0x30000000;
    sub_8012FC0(p);
    p->charFlags.anim0 = 0x7A;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    temp_r2_2 = p->spriteInfoBody;
    temp_r2_2->s.frameFlags &= ~0x4000;
    p->callback = Player_800DF9C;
    Player_800DF9C(p);
}

void Player_800A218(Player *p)
{
    PlayerSpriteInfo *temp_r2_2;
    u8 *temp_r1;
    u8 *temp_r2;
    u32 moveState = p->moveState & MOVESTATE_2;

    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState = (p->moveState & ~0x44) | moveState;

    if (!(p->moveState & MOVESTATE_2)) {
        p->charFlags.anim0 = 0x81;
    }
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->callback = sub_800A2B8;
    sub_800A2B8(p);
}

void sub_800A2B8(Player *p)
{
    u16 theta;
    s32 var_r7;
    s16 var_r5;
    s32 cosValue;
    s32 cosValueB;
    s32 v;

    if (p->qWorldX < p->qUnk70) {
        var_r5 = I(p->qUnk70 - p->qWorldX);
        var_r7 = 1;
    } else {
        var_r5 = I(p->qWorldX - p->qUnk70);
        var_r7 = 0;
    }

    if (ABS(p->qSpeedGround) < Q(4)) {
        if (!(p->moveState & 2)) {
            ModPlayerState_Enter(p, "shared.ground");
        } else {
            p->callback = Player_800DB30;
        }

        return;
    }

    sub_8005800(p);

    if (!sub_801480C(p)) {
        sub_8016D30(p);
        p->qSpeedAirX = p->qSpeedGround;
        theta = ((((var_r5 << 16) >> 6) + 0x1000) / 288);
        cosValue = COS(theta & 0x3FF);
        cosValueB = (0x26 - p->spriteOffsetY);
        v = cosValue;
        v *= cosValueB;
        v >>= 6;
        v -= Q(35);
        p->qWorldY = p->qUnk74 + v;

        if (!(p->moveState & 2)) {
            p->charFlags.anim0 = 0x81;
            Player_ShowSlot(p, MOD_SLOT_CORKSCREW_RUN_2);
            var_r5 = ((unsigned)((theta & 0x3FF) * 11) >> 10);
            if (var_r7 == 0) {
                p->charFlags.state1 = 00 + var_r5;
            } else {
                p->charFlags.state1 = 10 - var_r5;
            }
        } else {
            p->charFlags.anim0 = 0xB;
        }
    }
}

void Player_800A3C0(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FA0(p);
    p->moveState = (p->moveState & ~(MOVESTATE_2000000 | MOVESTATE_8 | MOVESTATE_2)) | MOVESTATE_20000000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x8A;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = Q(5);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->callback = Player_800A438;
    Player_800A438(p);
}

void Player_800A438(Player *p)
{
    if (p->qSpeedAirY <= -Q(10)) {
        p->charFlags.unk2C_04 = 1;
        p->callback = Player_8006F98;
        p->moveState &= ~0x20;
        p->sprColliding = NULL;
        Player_PlaySong(p, SE_591);
    } else {
        if (p->qSpeedAirY > 0) {
            p->qSpeedAirY -= 24;
        } else if (p->qSpeedAirY > -Q(10)) {
            p->qSpeedAirY -= 80;
        }

        if (!sub_8015064(p)) {
            sub_8016D30(p);

            if ((p->qSpeedAirY > 0) && sub_801480C(p)) {
                p->moveState &= ~0x20;
                p->sprColliding = NULL;
            }
        }
    }
}

void Player_800A4C8(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FA0(p);
    p->moveState = (p->moveState & 0xFDFFFFF1) | 0x20000000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x89;
    p->charFlags.state1 = 0;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = Q(0);
    p->qSpeedAirY = Q(0);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->callback = sub_800A540;
    sub_800A540(p);
}

void sub_800A540(Player *p)
{
    if (p->spriteInfoBody->s.frameFlags & 0x4000) {
        p->qSpeedAirX = Q(3.5);
        p->qSpeedAirY = -Q(6);

        if (MOVESTATE_FACING_LEFT & p->moveState) {
            p->qWorldX += Q(20);
        } else {
            p->qSpeedAirX = -p->qSpeedAirX;
            p->qWorldX -= Q(20);
        }
        p->qWorldY -= Q(20);
        p->moveState = MOVESTATE_IN_AIR | (~(0x20000020) & p->moveState);
        p->sprColliding = NULL;
        p->charFlags.state1 = 1;
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
    }
}

void Player_800A5B0(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FA0(p);
    p->moveState = (p->moveState & 0xFDFFFFD1);
    sub_8016F28(p);
    p->charFlags.anim0 = 0x85;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = Q(0);
    p->qSpeedAirY = Q(1);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    Player_PlaySong(p, SE_290);
    p->callback = sub_800A62C;
    sub_800A62C(p);
}

void sub_800A62C(Player *p)
{
    s32 dir;

    sub_8016D30(p);
    if (sub_801480C(p)) {
        Player_StopSong(p, SE_290);

        if (DPAD_LEFT & p->keyInput) {
            dir = 0;
        } else {
            dir = 1;
        }

        p->qSpeedAirX = Q(3);
        if (dir == 0) {
            p->qSpeedAirX = -p->qSpeedAirX;
        }

        p->qWorldX += p->qSpeedAirX * 2;
        p->qSpeedAirY = -Q(1);
        p->moveState |= 4;
        p->callback = Player_800DB30;
    }
}

void Player_800A690(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    Player_8012FE0(p);
    p->moveState = (p->moveState & 0xFDFFFFD1) | MOVESTATE_20000000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x8E;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;

    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = -Q(1);
    } else {
        p->qSpeedAirX = +Q(1);
    }

    p->qSpeedAirY = Q(0);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    Player_PlaySong(p, SE_607);
    p->callback = Player_800A724;
    Player_800A724(p);
}

void Player_800A724(Player *p)
{
    u8 tempUnk26;

    p->unk26 += 8;
    p->charFlags.state1 = p->unk26 / 26U;
    tempUnk26 = p->unk26;
    p->unk26 = 0;
    sub_8016D30(p);
    if (sub_801480C(p)) {
        Player_StopSong(p, SE_607);
        p->qSpeedAirX = 0;
        if (tempUnk26 & 0x80) {
            p->qSpeedAirY = +Q(7);
        } else {
            p->qSpeedAirY = -Q(7);
        }

        if (0x10000 & p->moveState) {
            p->qWorldY -= (p->qSpeedAirY * 2);
        } else {
            p->qWorldY += (p->qSpeedAirY * 2);
        }

        p->moveState = MOVESTATE_IN_AIR | ((~MOVESTATE_20000000) & p->moveState);
        p->callback = Player_800DB30;
        return;
    } else {
        Player_80149E4(p);
        p->unk26 = tempUnk26;
    }
}

void Player_800A7CC(Player *p)
{
    PlayerSpriteInfo *temp_r2;

    Player_8012FE0(p);
    p->moveState &= ~(MOVESTATE_2000000 | MOVESTATE_COLLIDING_ENT | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->moveState |= MOVESTATE_20000000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x8E;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~SPRITE_FLAG_MASK_ANIM_OVER;
    p->unk26 = 0;
    p->qSpeedGround = 0;

    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = -Q(1);
    } else {
        p->qSpeedAirX = +Q(1);
    }

    p->qSpeedAirY = Q(0);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    Player_PlaySong(p, SE_607);
    p->callback = Player_800A860;
    Player_800A860(p);
}

void Player_800A860(Player *p)
{
    u8 tempUnk26;

    p->unk26 += 8;
    p->charFlags.state1 = 9 - (p->unk26 / 26U);
    tempUnk26 = p->unk26;
    p->unk26 = 0;
    sub_8016D30(p);
    if (sub_801480C(p)) {
        Player_StopSong(p, SE_607);
        p->qSpeedAirX = 0;
        if (tempUnk26 & 0x80) {
            p->qSpeedAirY = +0x700;
        } else {
            p->qSpeedAirY = -0x700;
        }

        if (0x10000 & p->moveState) {
            p->qWorldY = p->qWorldY - (p->qSpeedAirY * 2);
        } else {
            p->qWorldY = p->qWorldY + (p->qSpeedAirY * 2);
        }

        p->moveState = MOVESTATE_IN_AIR | (~MOVESTATE_20000000 & p->moveState);
        p->callback = Player_800DB30;
        return;
    } else {
        Player_80149E4(p);
        p->unk26 = tempUnk26;
    }
}

void Player_800A90C(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    u8 tempUnk26 = p->unk26;
    p->unk26 = 0;
    sub_8012FA0(p);
    p->moveState = (p->moveState & 0xFDFFFFD1) | 0x20000000;
    sub_8016F28(p);
    p->charFlags.anim0 = 0x8E;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->qSpeedGround = 0;

    p->qSpeedAirX = Q(0);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->unk26 = tempUnk26;
    Player_PlaySong(p, SE_610);
    p->callback = Player_800A98C;
    Player_800A98C(p);
}

void Player_800A98C(Player *p)
{
    PlayerSpriteInfo *temp_r2_3;
    PlayerSpriteInfo *temp_r2_4;
    PlayerSpriteInfo *temp_r2_5;
    PlayerSpriteInfo *temp_r2_6;
    PlayerSpriteInfo *var_r2;
    PlayerSpriteInfo **temp_r3;
    PlayerSpriteInfo **temp_r3_2;
    PlayerSpriteInfo **temp_r3_3;
    s16 *temp_r1;
    s32 var_r1_2;
    s32 var_r1_3;
    u32 var_r0;
    u8 tempUnk26;
    s32 var_r1;

    p->unk26 += 8;
    p->idleAndCamCounter += 8;

    p->charFlags.state1 = (0x80 & p->unk26) ? (((p->unk26 - 128) / 26) + 5) : (((p->unk26 + 000) / 26) + 0);

    tempUnk26 = p->unk26;
    p->unk26 = 0;
    p->qWorldY = p->qUnk74 + COS_24_8(tempUnk26 * 4) * 24;

    if (p->idleAndCamCounter > 0x180) {
        p->qSpeedAirX = 0;

        if (tempUnk26 & 0x80) {
            p->qSpeedAirY -= Q(8);
        } else {
            p->qSpeedAirY += Q(3);
        }

        p->qWorldY += p->qSpeedAirY * 2;
        p->spriteInfoBody->s.frameFlags &= 0xFFFFCFFF;
        p->spriteInfoBody->s.frameFlags |= 0x1000;
        p->moveState |= 4;
        p->callback = Player_800DB30;
        Player_StopSong(p, SE_610);
        return;
    }
    if (0x80 & tempUnk26) {
        p->spriteInfoBody->s.frameFlags &= 0xFFFFCFFF;
        p->spriteInfoBody->s.frameFlags |= 0x2000;
    } else {
        p->spriteInfoBody->s.frameFlags &= 0xFFFFCFFF;
        p->spriteInfoBody->s.frameFlags |= 0x1000;
    }
    Player_80149E4(p);
    p->unk26 = tempUnk26;
}

void Player_800AAC0(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FC0(p);
    p->moveState = (p->moveState & 0xFDFFFFD7) | 0x20000006;
    p->charFlags.anim0 = 0xB;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleAndCamCounter = 0x3C;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->moveState |= 0x20000000;
    p->callback = Player_800AB48;
    Player_800AB48(p);
}

void Player_800AB48(Player *p)
{
    s32 temp_r1;
    s32 temp_r2;

    temp_r1 = p->qUnk70;
    temp_r2 = p->qUnk74 - Q(24);

    if (p->qWorldX > temp_r1) {
        p->qWorldX -= Q(1);
    }

    if (p->qWorldX < temp_r1) {
        p->qWorldX += Q(1);
    }

    if (p->qWorldY > temp_r2) {
        p->qWorldY -= Q(1);
    }

    if (p->qWorldY < temp_r2) {
        p->qWorldY += Q(1);
    }

    p->charFlags.unk2C_40 = 1;
    if (--p->idleAndCamCounter == 0) {
        p->qSpeedAirX = +Q(0);
        p->qSpeedAirY = -Q(11);
        p->moveState &= ~MOVESTATE_20000000;
        p->charFlags.anim0 = 19;
        p->callback = Player_800E67C;
    }
}

void Player_UseSpecialSpringWithKey(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;
    u8 *temp_r2_2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->moveState |= 0x204;
    p->qSpeedAirX = +Q(0);
    p->qSpeedAirY = -Q(5);
    sub_8016F28(p);
    p->charFlags.anim0 = 0x6C;
    p->charFlags.state1 = 0;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->idleAndCamCounter = 0;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    gCamera.minX = gCamera.x;
    gCamera.maxX = gCamera.x + DISPLAY_WIDTH;
    gCamera.minY = gCamera.y;
    gCamera.maxY = gCamera.y + DISPLAY_HEIGHT;
    p->callback = sub_800ACAC;
    sub_800ACAC(p);
}

void sub_800ACAC(Player *p)
{
    sub_8016D30(p);

    // TODO: Macro!
    if (((gCamera.x - 32) > I(p->qWorldX)) || ((gCamera.x + (DISPLAY_WIDTH + 32)) < I(p->qWorldX)) || (((gCamera.y - 32) > I(p->qWorldY)))
        || (((gCamera.y + (DISPLAY_HEIGHT + 32)) < I(p->qWorldY)))) {
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->qSpeedGround = 0;
        p->idleAndCamCounter++;
    }

    if (p->idleAndCamCounter > 89) {
        sub_80533F4(p->charFlags.character);
        p->callback = Player_800EB4C;
    }
}

// Used by Special Spring, Act Ring and Final Zone Ring.
void Player_800AD24(Player *p)
{
    s16 *temp_r0_2;
    u8 *temp_r0;
    u8 *temp_r2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->moveState |= MOVESTATE_4000000;
    p->moveState |= MOVESTATE_200 | MOVESTATE_IN_AIR;
    sub_8016F28(p);
    Player_BoostModeDisengage(p);
    gStageData.unk4 = 8;
    p->charFlags.anim0 = 10;
    p->idleAndCamCounter = 90;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    if (gStageData.playerIndex != 0) {
        p->idleAndCamCounter += 30;
    }
    sub_80173F0(p);
    gCamera.minX = gCamera.x;
    gCamera.maxX = gCamera.x + DISPLAY_WIDTH;
    gCamera.minY = gCamera.y;
    gCamera.maxY = gCamera.y + DISPLAY_HEIGHT;
    Player_Flyer_SoundStop(p);
    p->callback = Player_800EAAC;
    Player_800EAAC(p);
}

void Player_800AE14(Player *p)
{
    u8 *temp_r0;
    u8 *temp_r2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->moveState |= MOVESTATE_4000000;
    p->moveState |= MOVESTATE_200 | MOVESTATE_IN_AIR;
    gStageData.unk4 = 8;
    sub_8016F28(p);
    Player_BoostModeDisengage(p);
    gCamera.minX = gCamera.x;
    gCamera.maxX = gCamera.x + DISPLAY_WIDTH;
    gCamera.minY = gCamera.y;
    gCamera.maxY = gCamera.y + DISPLAY_HEIGHT;
    p->charFlags.anim0 = 10;
    p->idleAndCamCounter = 90;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    sub_80173F0(p);
    Player_Flyer_SoundStop(p);
    p->callback = sub_800EAEC;
    sub_800EAEC(p);
}

void Player_800AEF4(Player *p)
{
    u8 *temp_r0;
    u8 *temp_r2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    sub_8016F28(p);
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->moveState |= MOVESTATE_200 | MOVESTATE_IN_AIR;
    p->idleAndCamCounter = 90;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->charFlags.anim0 = 11;
    p->callback = sub_800EB14;
    sub_800EB14(p);
}

void Player_800AF98(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FC0(p);
    p->moveState = (p->moveState & 0xFDFFFFDF) | 0x20000006;
    p->charFlags.anim0 = 0xB;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->idleAndCamCounter = 0x3C;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
}

void Player_800B004(Player *p)
{
    u8 *temp_r5;

    if (p->moveState & MOVESTATE_IN_AIR) {
        p->qWorldX += p->qSpeedAirX;
        p->qWorldY += p->qSpeedAirY;
        sub_800F0BC(p);
        Player_80149E4(p);
        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            p->charFlags.anim0 = 11;
            p->callback = Player_800B004;
        }
    } else {
        p->qSpeedGround = Q(12);
        p->qSpeedAirX = Q_MUL(p->qSpeedGround, COS_24_8(p->unk26 * 4));
        p->qSpeedAirY = Q(0);
        p->qSpeedAirY = Q_MUL(p->qSpeedGround, SIN_24_8(p->unk26 * 4));
        sub_800B0B0(p);
        p->qWorldX += p->qSpeedAirX;
        p->qWorldY += p->qSpeedAirY;
        sub_8012EA8(p);
    }
}

void sub_800B0B0(Player *p)
{
    s32 temp_r1;
    s32 temp_r2;
    s32 var_r0;
    s32 var_r1;
    u8 temp_r5;

    var_r1 = 0x40;
    if ((s32)p->qSpeedGround >= 0) {
        var_r1 = 0xC0;
    }
    temp_r5 = p->unk26 + var_r1;
    temp_r2 = Q(sub_8011BFC(temp_r5, p));
    if (temp_r2 <= 0) {
        temp_r1 = (s32)((temp_r5 + 0x20) & 0xC0) >> 6;
        switch (temp_r1) {
            case 0:
                p->qWorldY += temp_r2;
                p->qSpeedAirY = (s16)temp_r1;
                return;
            case 1:
                var_r0 = p->qWorldX - temp_r2;
                p->qWorldX = var_r0;
                p->qSpeedAirX = 0;
                break;
            case 2:
                p->qWorldY -= temp_r2;
                p->qSpeedAirY = 0;
                return;
            case 3:
                var_r0 = p->qWorldX + temp_r2;
                p->qWorldX = var_r0;
                p->qSpeedAirX = 0;
                break;
        }
    }
}

void Player_800B128(Player *p)
{
    s32 qSomeX;
    s32 qSomeY;

    qSomeX = p->qUnk70;
    qSomeY = p->qUnk74;
    if (p->qWorldX > qSomeX) {
        p->qWorldX -= Q(5);
        if (p->qWorldX < qSomeX) {
            p->qWorldX = qSomeX;
            goto block_3;
        }
    } else {
    block_3:
        if (p->qWorldX < qSomeX) {
            p->qWorldX += Q(5);
            if (p->qWorldX > qSomeX) {
                p->qWorldX = qSomeX;
            }
        }
    }

    if (p->qWorldY > qSomeY) {
        p->qWorldY -= Q(5);

        if (p->qWorldY < qSomeY) {
            p->qWorldY = qSomeY;
            goto block_9;
        }
    } else {
    block_9:
        if (p->qWorldY < qSomeY) {
            p->qWorldY += Q(5);
            if (p->qWorldY > qSomeY) {
                p->qWorldY = qSomeY;
            }
        }
    }

    if (--p->idleAndCamCounter == 0) {
        sub_8003DF0(SE_594);
        p->idleAndCamCounter = 0xA;
        p->qWorldX = qSomeX;
        p->qWorldY = qSomeY;
        p->callback = Player_800E564;
        Player_800E564(p);
    }
}

void Player_800B1B8(Player *p)
{
    u32 temp_r0;
    u8 *temp_r2;

    p->moveState &= 0xFDFFFFF9;
    sub_8012FA0(p);
    p->charFlags.anim0 = 0x8D;
    gPlayers[p->charFlags.partnerIndex].moveState &= ~MOVESTATE_2000000;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->callback = Player_800B240;
    Player_800B240(p);
}

void Player_800B240(Player *p)
{
    u16 temp_r1;
    u16 temp_r1_2;
    u8 var_r5;

    var_r5 = p->unk26;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r5 = (u8)((u32)(((0 - var_r5) << 0x18) + 0x80000000) >> 0x18);
    }
    if ((sub_801480C(p) << 0x10) != 0) {
        p->qWorldX = p->qUnk70 + (SIN_24_8(var_r5 * 4) << 6);
        p->qWorldY = p->qUnk74 - (COS_24_8(var_r5 * 4) << 6);
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= 4;
        return;
    }

    if (DPAD_LEFT & p->keyInput) {
        p->charFlags.anim0 = 8;
        p->qSpeedGround = -Q(3);
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            p->moveState &= ~1;
        } else {
            p->moveState |= 1;
        }
    } else if (DPAD_RIGHT & p->keyInput) {
        var_r5 += 4;
        p->charFlags.anim0 = 8;
        p->qSpeedGround = +Q(6);
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            p->moveState |= 1;
        } else {
            p->moveState &= ~1;
        }
    } else {
        var_r5 += 2;
        p->qSpeedGround = Q(0);
        p->charFlags.anim0 = 141;
    }
    p->qWorldX = p->qUnk70 + (0x34 * SIN_24_8(var_r5 * 4));
    p->qWorldY = p->qUnk74 - (0x34 * COS_24_8(var_r5 * 4));
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r5 = (u8)((u32)(((0 - var_r5) << 0x18) + 0x80000000) >> 0x18);
    }
    p->unk26 = var_r5 & 0xFE;
}

void Player_800B374(Player *p)
{
    u32 temp_r0;
    u8 *temp_r2;

    p->moveState &= 0xFDFFFFF9;
    sub_8012FA0(p);
    p->charFlags.anim0 = 0x8D;
    gPlayers[p->charFlags.partnerIndex].moveState &= ~MOVESTATE_2000000;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->callback = Player_800B3FC;
    Player_800B3FC(p);
}

void Player_800B3FC(Player *p)
{
    u16 temp_r1;
    u16 temp_r1_2;
    u8 var_r5;

    var_r5 = p->unk26;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r5 = (u8)((u32)(((0 - var_r5) << 0x18) + 0x80000000) >> 0x18);
    }
    if ((sub_801480C(p) << 0x10) != 0) {
        p->qWorldX = p->qUnk70 + (SIN_24_8(var_r5 * 4) << 6);
        p->qWorldY = p->qUnk74 - (COS_24_8(var_r5 * 4) << 6);
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        p->moveState |= 4;
        return;
    }

    if (DPAD_LEFT & p->keyInput) {
        var_r5 -= 4;
        p->charFlags.anim0 = 8;
        p->qSpeedGround = -Q(6);
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            p->moveState &= ~1;
        } else {
            p->moveState |= 1;
        }
    } else if (DPAD_RIGHT & p->keyInput) {
        p->charFlags.anim0 = 8;
        p->qSpeedGround = +Q(3);
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            p->moveState |= 1;
        } else {
            p->moveState &= ~1;
        }
    } else {
        var_r5 -= 2;
        p->qSpeedGround = Q(0);
        p->charFlags.anim0 = 141;
    }
    p->qWorldX = p->qUnk70 + (0x34 * SIN_24_8(var_r5 * 4));
    p->qWorldY = p->qUnk74 - (0x34 * COS_24_8(var_r5 * 4));
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r5 = (u8)((u32)(((0 - var_r5) << 0x18) + 0x80000000) >> 0x18);
    }
    p->unk26 = var_r5 & 0xFE;
}

void sub_800B530(Player *p)
{
    PlayerSpriteInfo *temp_r2;

    sub_8012FC0(p);
    p->moveState = (p->moveState & 0xFDFFFFDF) | 0x20000006;
    p->charFlags.anim0 = 0xB;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleAndCamCounter = TIME(0, 5);
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
}

void Player_800B5A4(Player *p)
{
    s16 var_r0;

    sub_800F170(p);
    if (0x20 & p->idleAndCamCounter) {
        p->qSpeedAirY = -0x800;
    } else {
        p->qSpeedAirY = +0x800;
    }

    p->charFlags.unk2C_40 = 1;
    if ((p->idleAndCamCounter == 0) || (p->keyInput2 & gStageData.buttonConfig.jump)) {
        Player_PlaySong(p, SE_608);

        p->qWorldX = p->qUnk70;
        p->qWorldY = p->qUnk74;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        p->callback = Player_800DDD0;
        Player_800DDD0(p);
    }
}

void Player_800B628(Player *p)
{
    s16 temp_r0_5;
    s16 *temp_r1;
    s32 temp_r0;
    s32 temp_r0_2;
    s32 temp_r0_3;
    s32 temp_r0_4;
    s32 temp_r5;
    s32 temp_r6;

    temp_r5 = p->qUnk70;
    temp_r6 = p->qUnk74;
    sub_8016F28(p);
    temp_r0 = p->qWorldX;
    if (temp_r0 > temp_r5) {
        p->qWorldX = temp_r0 + 0xFFFFFE00;
    }
    temp_r0_2 = p->qWorldX;
    if (temp_r0_2 < temp_r5) {
        p->qWorldX = temp_r0_2 + Q(2);
    }
    temp_r0_3 = p->qWorldY;
    if (temp_r0_3 > temp_r6) {
        p->qWorldY = temp_r0_3 - Q(2);
    }
    temp_r0_4 = p->qWorldY;
    if (temp_r0_4 < temp_r6) {
        p->qWorldY = temp_r0_4 + Q(2);
    }

    if (--p->idleAndCamCounter == 0) {
        Player_PlaySong(p, SE_608);
        p->qWorldX = p->qUnk70 + p->qSpeedAirX;
        p->qWorldY = p->qUnk74 + p->qSpeedAirY;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        p->callback = Player_800DDD0;
        Player_800DDD0(p);
    }
}

void Player_800B6C4(Player *p)
{
    s16 *temp_r3;
    s32 temp_r0;
    s32 temp_r0_2;
    s32 temp_r0_3;
    s32 temp_r0_4;
    s32 temp_r5;
    s32 temp_r6;

    temp_r5 = p->qUnk70;
    temp_r6 = p->qUnk74;
    sub_8016F28(p);

    if (p->qWorldX > temp_r5) {
        p->qWorldX -= Q(2);
    }

    if (p->qWorldX < temp_r5) {
        p->qWorldX += Q(2);
    }

    if (p->qWorldY > temp_r6) {
        p->qWorldY -= Q(2);
    }

    if (p->qWorldY < temp_r6) {
        p->qWorldY += Q(2);
    }

    p->idleAndCamCounter--;
    p->charFlags.unk2C_40 = 1;

    if (p->idleAndCamCounter == 0) {
        p->idleAndCamCounter = 30;
        p->qWorldX = p->qUnk70;
        p->qWorldY = p->qUnk74;
        p->callback = Player_800B748;
        Player_800B748(p);
    }
}

void Player_800B748(Player *p)
{
    p->charFlags.unk2C_40 = 1;
    if (--p->idleAndCamCounter == 0) {
        Player_PlaySong(p, SE_608);

        if (p->qSpeedAirX > Q(0)) {
            p->qWorldX += Q(28);
        } else if (p->qSpeedAirX < Q(0)) {
            p->qWorldX -= Q(28);
        } else {
            if (p->qSpeedAirY > Q(0)) {
                p->qWorldY += Q(32);
            } else if (p->qSpeedAirY < Q(0)) {
                p->qWorldY -= Q(32);
            }
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            s32 qSpeedAirY = p->qSpeedAirY;
            p->qSpeedAirY = -qSpeedAirY;
        }
        if (p->qSpeedAirX == Q(0)) {
            p->charFlags.anim0 = 0x13;
        } else {
            p->charFlags.anim0 = 0x14;
        }

        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        p->moveState = (p->moveState & ~(MOVESTATE_40 | MOVESTATE_2000000 | MOVESTATE_20000000)) | MOVESTATE_IN_AIR;
        if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
    }
}

void Player_800B81C(Player *p)
{
    u16 temp_r1;
    u32 temp_r1_2;
    u32 temp_r2;

    sub_8005800(p);
    sub_8016E00(p);
    p->callback = Player_800B81C;
    if (sub_801480C(p)) {
        p->moveState &= ~MOVESTATE_COLLIDING_ENT;
        p->qWorldY -= Q(8);
        Player_StopSong(p, SE_UFO_PLATFORM);
        return;
    }

    if (DPAD_SIDEWAYS & p->keyInput) {
        if (DPAD_LEFT & p->keyInput) {
            if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
                p->moveState |= MOVESTATE_FACING_LEFT;
                return;
            }
        }
        if (DPAD_RIGHT & p->keyInput) {
            if (MOVESTATE_FACING_LEFT & p->moveState) {
                p->moveState &= ~MOVESTATE_FACING_LEFT;
            }
        }
    }
}

void Player_IceLauncherLaunch(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FC0(p);
    p->moveState = (p->moveState & 0xFDFFFFDF) | 0x20000006;
    p->charFlags.anim0 = 0xB;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->idleAndCamCounter = 30;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->callback = Player_800B920;
}

// TODO: Fake-match
void Player_800B920(Player *p)
{
    s16 temp_r0_5;
    s16 temp_r2;
    s16 temp_r5;
    s16 var_r0;
    s16 *temp_r1;
    s32 temp_r0;
    s32 temp_r0_2;
    s32 temp_r0_3;
    s32 temp_r0_4;
    s32 temp_r3;
    s32 temp_r6;

    temp_r3 = p->qUnk70 & 0xFFFFFF00;
    temp_r6 = p->qUnk74;

    if (p->qWorldX > temp_r3) {
        p->qWorldX += 0xFFFFFE00;
    }

    if (p->qWorldX < temp_r3) {
        p->qWorldX += 0x200;
    }

    if (p->qWorldY > temp_r6) {
        p->qWorldY = p->qWorldY + 0xFFFFFE00;
    }

    if (p->qWorldY < temp_r6) {
        p->qWorldY = p->qWorldY + 0x200;
    }
    if (--p->idleAndCamCounter == 0) {
        temp_r2 = (p->qUnk70 & 3);
        p->qWorldX = temp_r3;
        p->qWorldY = temp_r6;
        p->qSpeedGround = 0;

        if ((p->qUnk70 & 3) == 0) {
            p->qSpeedAirX = 0;
            p->qSpeedAirY = -Q(12);
        } else {
            p->qSpeedAirX = Q(8);
            if ((p->qUnk70 & 3) == 2) {
                p->qSpeedAirX = -p->qSpeedAirX;
            }
            p->qSpeedAirY = -0xB00;
        }

        p->idleAndCamCounter = 30;
        p->charFlags.anim0 = 0x8F;
        sub_8003DF0(SE_604);
        p->callback = Player_800DEC4;
        Player_800DEC4(p);
    }
}

void Player_CollideGroundAfterIceLauncher(Player *p)
{
    if (!sub_8015064(p)) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);

        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            p->qSpeedAirX >>= 1;
            p->qSpeedAirY = -Q(3);
            p->callback = Player_800DB30;
            CreateIceShiver(I(p->qWorldX) - 8, I(p->qWorldY) + 0, 0x200, 0x2C4U, 0x1E);
            CreateIceShiver(I(p->qWorldX) + 0, I(p->qWorldY) + 0, 0x200, 0x314U, 0x1E);
            CreateIceShiver(I(p->qWorldX) + 8, I(p->qWorldY) + 0, 0x200, 0x33CU, 0x1E);
        }
    }
}

void Player_800BA78(Player *p)
{
    u8 *temp_r0;
    u8 *temp_r2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    sub_8012FA0(p);
    p->moveState |= MOVESTATE_20000000;
    p->moveState &= ~MOVESTATE_COLLIDING_ENT;
    p->sprColliding = NULL;
    p->charFlags.anim0 = 0x8C;
    p->spriteInfoBody->s.frameFlags &= ~0x4000;
    sub_8016F28(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->callback = Player_800E5CC;
    Player_800E5CC(p);
}

void Player_800BB34(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    s16 temp_r0;
    s16 var_r0;

    sub_8016F28(p);
    if (p->qSpeedAirX < 0) {
        p->qSpeedAirX = +0x200;
    } else if (p->qSpeedAirX > 0) {
        p->qSpeedAirX = -0x200;
    }
    p->moveState = (p->moveState & 0xDDFFFFDF) | 6;
    Player_8012FF0(p);
    p->charFlags.anim0 = 0x13;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->callback = Player_800E6CC;
    Player_800E6CC(p);
}

void sub_800BBA0(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;
    u8 *temp_r2_2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    Player_BoostModeDisengage(p);
    sub_8016F28(p);
    sub_8012FA0(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.anim0 = 36;
    p->callback = sub_800EC20;
    sub_800EC20(p);
}

void Player_800BC38(Player *p)
{
    PlayerSpriteInfo *temp_r1;
    PlayerSpriteInfo *temp_r1_3;
    PlayerSpriteInfo **temp_r5;
    u32 temp_r1_2;
    void *temp_r2;

    p->moveState = (p->moveState & 0xE5FFFFF5) | 4;
    temp_r2 = p + 0x2C;
    p->charFlags.unk2C_04 = 1;
    p->charFlags.state1 = 0;
    p->charFlags.unk2D_0 = 0;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        s32 qSpeedAirY = p->qSpeedAirY;
        p->qSpeedAirY = -qSpeedAirY;
    }
    temp_r5 = &p->spriteInfoBody;
    temp_r1 = *temp_r5;
    temp_r1->s.frameFlags &= ~0x4000;

    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        temp_r1_3 = *temp_r5;
        temp_r1_3->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.anim0 = 0x6C;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_800BCE0(Player *p)
{
    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState &= ~6;
    sub_8012FA0(p);
    p->charFlags.anim0 = 0x8B;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    Player_BoostModeDisengage(p);
    sub_8016F28(p);
    sub_8017914(p);
    p->callback = Player_800BD88;
    Player_800BD88(p);
}

void Player_800BD88(Player *p)
{
    s32 temp_r3 = (SIN_24_8(p->unk26 * 4) * 0xF) >> 6;

    if (p->qSpeedGround == 0) {
        p->qSpeedGround = p->qSpeedGround + temp_r3;
    } else if (p->qSpeedGround > 0) {
        if (temp_r3 <= 0) {
            p->qSpeedGround >>= 1;
        }
    } else if (temp_r3 >= 0) {
        p->qSpeedGround >>= 1;
    }
    p->qSpeedGround += temp_r3;

    if (ABS(p->qSpeedGround) < Q(1)) {
        if (p->moveState & 1) {
            p->qSpeedGround = -Q(1);
        } else {
            p->qSpeedGround = +Q(1);
        }
    }
    if (!sub_8015064(p)) {
        Player_801479C(p);
        sub_8016D30(p);
        sub_8014E70(p);
        if (sub_801480C(p)) {
            p->moveState |= 4;
            return;
        }
        sub_8012EB8(p);
        sub_8016E00(p);

        if ((p->charFlags.unk2C_02 == 0) || (p->moveState & 4)) {
            sub_800EC68(p);
        }
        p->charFlags.unk2C_02 = 0;
    }
}

void Player_800BE60(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r0;
    u8 *temp_r2_2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= MOVESTATE_10000000;
    p->charFlags.anim0 = 122;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    temp_r2 = p->spriteInfoBody;
    p->callback = Player_800EB58;
}

void Player_800BEE8(Player *p)
{
    u8 *temp_r1;
    void *temp_r2;

    SongStopCheck_inline(p, SE_281);
    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->charFlags.anim0 = 0x7A;
    p->charFlags.unk2C_04 = 1;
    sub_8016F28(p);
    p->moveState |= MOVESTATE_20000000;
    sub_8012FA0(p);
    p->callback = Player_nullsub_800EAA8;
    Player_nullsub_800EAA8(p);
}






void sub_800C3AC(Player *p)
{
    if (ModChar_CanAirTrick(p) && (p->moveState & MOVESTATE_IN_AIR) && (p->unkC & 0x800000)) {
        const char *mv = ModChar_SelectAirTrick(p);
        /* the same direction test ModChar_SelectAirTrick makes */
        int trickEvent = (p->keyInput & DPAD_UP) ? MOD_SND_TRICK_UP : (p->keyInput & DPAD_DOWN) ? MOD_SND_TRICK_DOWN : MOD_SND_TRICK_NEUTRAL;
        Player_PlayEvent(p, MOD_SND_VOICE_TRICK, 0);
        Player_PlayEvent(p, trickEvent, 0);
        if (mv != NULL) {
            ModPlayerState_Enter(p, mv);
        }
    }
}
















// TODO: Fake-match!








void sub_800D7C8(Player *p)
{
    s32 temp_r1;
    u8 *temp_r2;
    u8 temp_r0;

    if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK)
        && (((p->charFlags.someIndex == 1)) || (p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 4))
        && ((u32)(u16)((u16)p->charFlags.anim0 - 0x10) <= 2U)) {
        s32 r0, r1;
        r0 = p->unk5A = (p->unk5A + 1) % 16u;
        r1 = 3;
        r1 &= r0;
        if (r1 == 3) {
            sub_8017134(p);
        }
    }
}

void sub_800D81C(Player *p)
{
    s32 r0, r1;
    s32 temp_r1;
    u8 temp_r1_2;
    u8 *temp_r2;

    if (((p->charFlags.someIndex == 1) || (p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 4)) && (p->moveState & 0x20000)) {
        temp_r2 = &p->unk5A;
        temp_r1_2 = (*temp_r2 + 1) & 0xF;
        *temp_r2 = temp_r1_2;
        if (p->charFlags.anim0 == 177 || p->charFlags.anim0 == 178) {
            r0 = 7;
            r1 = temp_r1_2;
            r0 &= r1;
            if (r0 == 7) {
                sub_8017258(p);
            }
        } else {
            r0 = 7;
            r1 = temp_r1_2;
            r0 &= r1;
            if (r0 == 7) {
                sub_80171C0(p);
            }
        }
    }
}

void SetPlayerCallback(Player *p, void (*callback)(Player *))
{
    ModPlayerState_OnCallbackChanged(p, callback);
    p->callback = callback;
}

void Player_800D880(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u32 temp_r1_2;
    u32 temp_r1_3;
    u32 var_r1;
    u8 *temp_r1;

    // NOTE: This only matches without call to SongStopCheck_inline().
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (p->moveState & MOVESTATE_1000) {
            Player_StopSong(p, SE_281);
        }
    }

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
}

void Player_800D8DC(Player *p)
{
    if (!(MOVESTATE_10000000 & p->moveState)) {
        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            sub_8005800(p);
            sub_8015144(p);
            Player_801479C(p);
            sub_8016D30(p);
            sub_8012EB8(p);
            return;
        }
        sub_8014940(p);
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);

        if (!(p->moveState & MOVESTATE_IN_AIR)) {
            p->charFlags.anim0 = 8;
        }
    }
}

void Player_800D944(Player *p)
{
    if (p->idleAndCamCounter != -1) {
        p->idleAndCamCounter--;
    }
    if ((p->idleAndCamCounter == 0) && (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE))) {
        sub_8002508();
    }
}

void Player_800D978(Player *p)
{
    p->moveState &= ~MOVESTATE_GRINDING;
    p->layer = PLAYER_LAYER_BACK;
    Player_StopSong(p, SE_GRINDING);

    p->charFlags.unk2D_0 = 0;
    Player_EnterStateNow(p, "shared.ground");
}

void Player_800D9B4(Player *p)
{
    p->moveState &= ~MOVESTATE_GRINDING;
    p->layer = PLAYER_LAYER_BACK;
    Player_StopSong(p, SE_GRINDING);

    if ((u32)(u16)((u16)p->charFlags.anim0 - 0xB1) <= 1U) {
        Player_800673C(p);
        return;
    }
    Player_8006654(p);
}




void Player_800DB30(Player *p)
{
    s16 var_r0;
    s16 var_r1;

    p->moveState = (p->moveState & 0xDDFFFFBF) | 6;

    if (ABS(p->qSpeedAirX) < Q(1.25)) {
        p->charFlags.anim0 = 0x13;
    } else {
        p->charFlags.anim0 = 0x14;
    }

    Player_8012FF0(p);
    Player_EnterStateNow(p, "shared.airborne_update");
}

void Player_800DB7C(Player *p)
{
    p->moveState = (p->moveState & 0xFDFFFFF5) | 0x20000000;
    sub_8016F28(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->charFlags.anim0 = 0x90;
    sub_8016F28(p);
    Player_BoostModeDisengage(p);
    Player_PlaySong(p, SE_PANDA_CART);
    p->callback = Player_800DCB4;
    Player_800DCB4(p);
}

void Player_800DBE8(Player *p)
{
    u8 *temp_r2;

    p->moveState = (p->moveState & 0xFDFFFFF5) | 0x20000000;
    sub_8016F28(p);
    Player_BoostModeDisengage(p);
    p->qSpeedGround = 0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    p->charFlags.anim0 = 0x8D;
    Player_PlaySong(p, SE_MINECART_ROLL);
    p->callback = Player_800DC50;
    Player_800DC50(p);
}

void Player_800DC50(Player *p)
{
    if ((sub_801480C(p) << 0x10) != 0) {
        Player_StopSong(p, SE_MINECART_ROLL);
        return;
    }

    Player_PlayOrContinueSong(p, SE_MINECART_ROLL);
    if (!(p->moveState & 0x20)) {
        p->unk26 = 0;
        p->qSpeedGround = Q(0);
        p->qSpeedAirX = Q(0);
        p->qSpeedAirY = Q(0);
        p->qWorldY -= Q(32);
        p->callback = Player_80068EC;
        Player_StopSong(p, SE_MINECART_ROLL);
    }
}

void Player_800DCB4(Player *p)
{
    u8 temp_r1;

    if ((sub_801480C(p) << 0x10) != 0) {
        Player_StopSong(p, SE_PANDA_CART);
        return;
    }

    if (!(p->moveState & 0x20)) {
        p->unk26 = 0;
        p->qSpeedGround = Q(0);
        p->qSpeedAirX = Q(0);
        p->qSpeedAirY = Q(0);
        p->qWorldY -= Q(32);
        p->callback = Player_80068EC;
        Player_StopSong(p, SE_PANDA_CART);
    }
}

void Player_800DD0C(Player *p)
{
    sub_800B530(p);
    p->callback = Player_800B5A4;
    Player_800B5A4(p);
}

void Player_800DD28(Player *p)
{
    sub_800B530(p);
    p->callback = Player_800DD44;
    Player_800DD44(p);
}

void Player_800DD44(Player *p)
{
    s16 var_r0;

    sub_800F170(p);
    if (0x20 & (u16)p->idleAndCamCounter) {
        p->qSpeedAirX = -0x800;
    } else {
        p->qSpeedAirX = +0x800;
    }

    p->charFlags.unk2C_40 = 1;
    if ((p->idleAndCamCounter == 0) || (p->keyInput2 & gStageData.buttonConfig.jump)) {
        Player_PlaySong(p, SE_608);
        p->qWorldX = p->qUnk70;
        p->qWorldY = p->qUnk74;
        p->callback = Player_800DDD0;
        Player_800DDD0(p);
    }
}

void Player_800DDB4(Player *p)
{
    p->idleAndCamCounter = 10;
    p->callback = Player_800B628;
    Player_800B628(p);
}

void Player_800DDD0(Player *p)
{
    s16 temp_r1;
    s32 var_r0;
    s16 screenX, screenY;

    p->qWorldX += p->qSpeedAirX;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        p->qWorldY = p->qWorldY - p->qSpeedAirY;
    } else {
        p->qWorldY = p->qWorldY + p->qSpeedAirY;
    }

    screenX = I(p->qWorldX) - gCamera.x;
    screenY = I(p->qWorldY) - gCamera.y;

    if ((screenX < -127) || (screenX > (DISPLAY_WIDTH + 127)) || (((s32)screenY <= -128)) || ((s32)screenY >= DISPLAY_HEIGHT + 128)) {
        Player_EnterStateNow(p, "shared.ground");
    }
}

void Player_800DE48(Player *p)
{
    p->idleAndCamCounter = 30;
    p->callback = Player_800B6C4;
    Player_800B6C4(p);
}

void Player_800DE64(Player *p)
{
    u8 *temp_r2;

    sub_8012FA0(p);
    p->moveState = (p->moveState & 0xFDFFFFF9) | 0x20000000;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->unk26 = 0;
    p->charFlags.anim0 = 8;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
    sub_8016F28(p);
    p->callback = Player_800B81C;
    Player_800B81C(p);
}

void Player_800DEC4(Player *p)
{
    if (!sub_8015064(p)) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);

        if (--p->idleAndCamCounter == 0) {
            p->callback = Player_CollideGroundAfterIceLauncher;
        }
    }
}



void Player_800DF9C(Player *p) { }




void sub_800E04C(Player *p)
{
    p->unk90 >>= 1;
    sub_8014940(p);
    sub_8016D30(p);
    sub_8016EB0(p);
    Player_80149E4(p);
    sub_8017004(p);
    sub_8015064(p);
}









void Player_800E348(Player *p)
{
    Player_800AF98(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = -0xC00;
    p->callback = Player_800E3EC;
    Player_800E3EC(p);
}

void Player_800E370(Player *p)
{
    Player_800AF98(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0xC00;
    p->callback = Player_800E3EC;
    Player_800E3EC(p);
}

void Player_800E398(Player *p)
{
    Player_800AF98(p);
    p->qSpeedAirX = -0xC00;
    p->qSpeedAirY = -0x80;
    p->callback = Player_800E3EC;
    Player_800E3EC(p);
}

void Player_800E3C4(Player *p)
{
    Player_800AF98(p);
    p->qSpeedAirX = 0xC00;
    p->qSpeedAirY = 0x80;
    p->callback = Player_800E3EC;
    Player_800E3EC(p);
}

void Player_800E3EC(Player *p)
{
    s16 *temp_r1;
    s16 temp_r0_5;
    s32 temp_r0;
    s32 temp_r0_2;
    s32 temp_r0_3;
    s32 temp_r0_4;
    s32 temp_r5;
    s32 temp_r6;

    temp_r5 = p->qUnk70;
    temp_r6 = p->qUnk74;
    temp_r0 = p->qWorldX;
    if (temp_r0 > temp_r5) {
        p->qWorldX = temp_r0 + 0xFFFFFE00;
    }
    temp_r0_2 = p->qWorldX;
    if (temp_r0_2 < temp_r5) {
        p->qWorldX = temp_r0_2 + 0x200;
    }
    temp_r0_3 = p->qWorldY;
    if (temp_r0_3 > temp_r6) {
        p->qWorldY = temp_r0_3 + 0xFFFFFE00;
    }
    temp_r0_4 = p->qWorldY;
    if (temp_r0_4 < temp_r6) {
        p->qWorldY = temp_r0_4 + 0x200;
    }

    if (--p->idleAndCamCounter == 0) {
        sub_8003E28(SE_SUCTION);
        sub_8003DF0(SE_594);
        p->qWorldX = temp_r5;
        p->qWorldY = temp_r6;
        p->callback = Player_800B004;
        Player_800B004(p);
    }
}

void Player_800E468(Player *p)
{
    sub_800E508(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = -0xA00;
    p->callback = Player_800B128;
    Player_800B128(p);
}

void Player_800E490(Player *p)
{
    sub_800E508(p);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0xA00;
    p->callback = Player_800B128;
    Player_800B128(p);
}

void Player_800E4B8(Player *p)
{
    sub_800E508(p);
    p->qSpeedAirX = -0xA00;
    p->qSpeedAirY = 0;
    p->callback = Player_800B128;
    Player_800B128(p);
}

void Player_800E4E0(Player *p)
{
    sub_800E508(p);
    p->qSpeedAirX = 0xA00;
    p->qSpeedAirY = 0;
    p->callback = Player_800B128;
    Player_800B128(p);
}

void sub_800E508(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u8 *temp_r2_2;

    sub_8012FC0(p);
    p->moveState = (p->moveState & 0xFDFFFFDF) | 6;
    p->charFlags.anim0 = 0xB;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->idleAndCamCounter = 30;
    p->charFlags.unk2D_0 = 0;
    p->charFlags.unk2C_04 = 0;
}

void Player_800E564(Player *p)
{
    u32 temp_r0_2;

    p->qWorldX += p->qSpeedAirX;
    p->qWorldY += p->qSpeedAirY;

    if (--p->idleAndCamCounter == 0) {
        ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        temp_r0_2 = (p->moveState & 0xDDFFFFBF) | 4;
        p->moveState = temp_r0_2;
        if (temp_r0_2 & MOVESTATE_TAG_ACTION_CHARGED) {
            Player_EnterStateNow(p, "tag.jump_hold");
            return;
        }
        Player_EnterStateNow(p, "shared.airborne_update");
    }
}

void Player_800E5CC(Player *p) { }

void Player_800E5D0(Player *p)
{
    p->moveState &= ~1;
    p->qSpeedGround = 0x300;
    sub_800F1C4(p);
}

void Player_800E5EC(Player *p)
{
    p->moveState |= 1;
    p->qSpeedGround = -0x300;
    sub_800F1C4(p);
}

void Player_800E604(Player *p)
{
    s16 var_r0;
    s16 var_r1;

    if (ABS(p->qSpeedGround) < Q(3)) {
        if ((s32)p->qSpeedGround < 0) {
            p->qSpeedGround = -Q(3);
        } else {
            p->qSpeedGround = +Q(3);
        }
    }
    sub_8015144(p);
    if (!sub_8015064(p)) {
        Player_801479C(p);
        sub_8016D30(p);
        sub_8012EB8(p);
        sub_8016E00(p);
        if (p->callback != Player_800E604) {
            Player_StopSong(p, SE_PANDA_CART);
        }
    }
}

void Player_800E67C(Player *p)
{
    PlayerSpriteInfo *temp_r2;

    p->moveState = (p->moveState & 0xDDFFFFDF) | 6;
    Player_8012FF0(p);
    p->charFlags.anim0 = 0x13;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->unk26 = 0;
    p->qSpeedGround = 0;
    p->callback = Player_800E6CC;
    Player_800E6CC(p);
}

void Player_800E6CC(Player *p)
{
    sub_801350C(p);
    if ((sub_8015064(p) << 0x10) == 0) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);
        if ((s32)p->qSpeedAirY >= 0) {
            p->charFlags.anim0 = 0x18;
            Player_8012FE0(p);
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
        }
    }
}

void sub_800E720(void) { }









void Player_800E9A4(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u32 temp_r1;

    sub_8009D74(p);
    temp_r1 = p->moveState;
    if (temp_r1 & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (temp_r1 & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        temp_r2 = p->spriteInfoBody;
        temp_r2->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.anim0 = 0x6C;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_800EA0C(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    u32 temp_r1;

    sub_8009D74(p);
    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
        p->moveState = (p->moveState & 0xFDFFFFFD) | MOVESTATE_TAG_ACTION_CHARGED;
        p->charFlags.anim0 = 0x15;
        sub_8012FA0(p);
        temp_r2 = p->spriteInfoBody;
        temp_r2->s.frameFlags &= ~0x4000;
        Player_EnterStateNow(p, "tag.jump_hold_update");
        return;
    }
    p->charFlags.anim0 = 0x6C;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_800EA74(Player *p)
{
    sub_8009D74(p);
    p->qSpeedAirX += p->qSpeedAirX >> 1;
    p->qSpeedAirY += p->qSpeedAirY >> 1;
    p->charFlags.anim0 = 0x6C;
    Player_EnterStateNow(p, "shared.launched_air_update");
}

void Player_nullsub_800EAA8(Player *p) { }

void Player_800EAAC(Player *p)
{
    if (--p->idleAndCamCounter <= 0) {
        if (p->charFlags.someIndex == 1) {
            sub_8056120(gStageData.nextMapIndex);
        }
        p->callback = Player_800EB4C;
    }
}

void sub_800EAEC(Player *p)
{
    if (--p->idleAndCamCounter <= 0) {
        sub_8056168();
        p->callback = Player_800EB4C;
    }
}

void sub_800EB14(Player *p)
{
    p->charFlags.unk2C_40 = 1;
    if (--p->idleAndCamCounter == 0) {
        sub_8056120((s16)p->unkA4);
        p->callback = Player_800EB4C;
    }
}

void Player_800EB4C(Player *p) { p->charFlags.unk2C_40 = 1; }

void Player_800EB58(Player *p) { }

void Player_800EB5C(Player *p)
{
    sub_8016F28(p);
    sub_8014940(p);
    if (!sub_8015064(p)) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);
    }
}

void sub_800EB9C(Player *p)
{
    p->charFlags.anim0 = 8;
    p->qWorldY = Q(177);
    sub_8016F28(p);
    p->moveState &= ~MOVESTATE_2000000;
    p->moveState &= ~4;
    p->callback = sub_800EBD8;
    sub_800EBD8(p);
}

void sub_800EBD8(Player *p)
{
    p->qSpeedGround = Q(3);
    Player_801479C(p);
    sub_8016D30(p);
    sub_8012EB8(p);
    sub_8016E00(p);

    if (I(p->qWorldX) > Q(6.421875)) {
        p->charFlags.anim0 = 1;
        p->qSpeedGround = 0;
        p->callback = sub_800F228;
    }
}

void sub_800EC20(Player *p)
{
    if (!sub_8015064(p)) {
        Player_801479C(p);
        sub_8016D30(p);
        sub_8012EB8(p);
        sub_8016E00(p);
        if (p->spriteInfoBody->s.frameFlags & 0x4000) {
            ModPlayerState_Enter(p, "shared.ground");
        }
    }
}

void sub_800EC68(Player *p)
{
    SongStopCheck_inline(p, SE_281);

    p->moveState &= ~(MOVESTATE_20000000 | MOVESTATE_2000000 | MOVESTATE_1000000 | MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_200000
                      | MOVESTATE_80000 | MOVESTATE_40000 | MOVESTATE_GRINDING | MOVESTATE_8000 | MOVESTATE_4000 | MOVESTATE_2000
                      | MOVESTATE_1000 | MOVESTATE_400 | MOVESTATE_40 | MOVESTATE_10 | MOVESTATE_8 | MOVESTATE_JUMPING);
    p->charFlags.someFlag0 = 0;
    p->charFlags.SA2_LABEL(unk61) = 0;
    p->unk99 = 0;
    p->unk9A = 0;
    p->qCamOffsetY = 0;
    p->moveState |= 4;
    Player_BoostModeDisengage(p);
    p->callback = sub_800ECE0;
    sub_800ECE0(p);
}

void sub_800ECE0(Player *p)
{
    if (!sub_8015064(p)) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);
    }
}

void Player_800ED14(Player *p)
{
    sub_8016F28(p);
    p->charFlags.anim0 = 163;
    p->callback = Player_800ED4C;
    Player_800ED4C(p);
}

void Player_800ED34(Player *p)
{
    p->charFlags.anim0 = PAS_SHARED_OMOCHAO_PICK_SIT_DOWN;
    p->callback = Player_800ED4C;
    Player_800ED4C(p);
}

void Player_800ED4C(Player *p) { }

void sub_800ED50(Player *p)
{
    p->framesInvulnerable = TIME(0, 1);
    sub_8016F28(p);
    p->idleAndCamCounter = 0;
    p->callback = Player_8008A8C;
    Player_8008A8C(p);
}

void Player_800ED80(Player *p)
{
    if (((p->idleAndCamCounter & 7) == 0) && (p->charFlags.someIndex == 1)) {
        sub_802785C();
    }

    if (++p->idleAndCamCounter > 0x1F) {
        p->qCamOffsetY = 0;
        Player_8008C1C(p);
    }
}





void sub_800EF18(Player *p)
{
    sub_8014940(p);

    if (!sub_8015064(p)) {
        sub_8016E50(p);
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);
    }
}




void sub_800F068(Player *p) { ModPlayerState_Enter(p, "sonic.air_trick_up"); }

void sub_800F074(Player *p) { ModPlayerState_Enter(p, "cream.trick_up"); }

void sub_800F080(Player *p) { ModPlayerState_Enter(p, "sonic.bound_attack"); }

void sub_800F08C(Player *p) { ModPlayerState_Enter(p, "cream.trick_down"); }

void sub_800F098(Player *p) { ModPlayerState_Enter(p, "amy.hammer_dive"); }

void sub_800F0A4(Player *p) { ModPlayerState_Enter(p, "sonic.trick_neutral"); }

void sub_800F0B0(Player *p) { ModPlayerState_Enter(p, "cream.trick_forward"); }

void sub_800F0BC(Player *p)
{
    if (p->qSpeedAirY >= 0) {
        sub_800F0E8(p);
        sub_800F12C(p);
        return;
    }
    sub_800F12C(p);
    sub_800F0E8(p);
}

void sub_800F0E8(Player *p)
{
    u8 sp[4];
    u32 sp4;
    s32 temp_r0;

    temp_r0 = sub_8012E18(1U, p, sp, &sp4);
    if (temp_r0 <= 0) {
        if (p->moveState & MOVESTATE_IN_AIR) {
            Player_LandEvent(p);
        }
        p->moveState &= ~0xC;
        p->qWorldY += temp_r0 << 8;
        p->unk26 = sp[0];
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
}

void sub_800F12C(Player *p)
{
    u8 sp[4];
    u32 sp4;
    s32 temp_r0;

    temp_r0 = sub_8012E18(0U, p, sp, &sp4);
    if (temp_r0 <= 0) {
        if (p->moveState & MOVESTATE_IN_AIR) {
            Player_LandEvent(p);
        }
        p->moveState &= ~0xC;
        p->qWorldY += temp_r0 << 8;
        p->unk26 = sp[0];
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
}

void sub_800F170(Player *p)
{
    s32 temp_r5;
    s32 temp_r6;

    temp_r5 = p->qUnk70;
    temp_r6 = p->qUnk74;

    sub_8016F28(p);
    if (p->qWorldX > temp_r5) {
        p->qWorldX -= Q(2);
    }
    if (p->qWorldX < temp_r5) {
        p->qWorldX += Q(2);
    }
    if (p->qWorldY > temp_r6) {
        p->qWorldY -= Q(2);
    }
    if (p->qWorldY < temp_r6) {
        p->qWorldY += Q(2);
    }
    p->idleAndCamCounter--;
}

void sub_800F1C4(Player *p)
{
    PlayerSpriteInfo *temp_r2;

    sub_8012FC0(p);
    p->moveState &= ~(MOVESTATE_2000000 | MOVESTATE_COLLIDING_ENT);
    p->moveState |= MOVESTATE_2;
    sub_8016F28(p);
    p->charFlags.anim0 = PAS_ICE_SLIDE;
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    p->charFlags.unk2D_0 = 0;
    Player_PlaySong(p, SE_PANDA_CART);
    p->callback = Player_800E604;
    Player_800E604(p);
}

void sub_800F228(Player *p) { }

void Player_800F22C(Player *p)
{
    s16 *temp_r0;
    PlayerUnk148 *unk148;

    unk148 = p->unk148.ptr;
    Player_800D880(p);
    gStageData.rings = 50;
    p->charFlags.anim0 = PAS_SUPER_SONIC_MOVE_0;
    p->charFlags.character = SONIC;
    p->framesInvincible = 0;
    p->framesInvulnerable = 0;
    unk148->a.unkB = 0;
    unk148->a.unk7 = 0;
    unk148->a.unkC = 0;
    p->qWorldX = Q(gCamera.x);
    p->qWorldY = Q(gCamera.y + 104);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->unk14C.arr_u8[0] = 0;
    SetPlayerCallback(p, Player_801080C);
    Player_801080C(p);
}

void sub_800F2B0(Player *p)
{
    PlayerUnk148 *unk148;
    u8 *temp_r0;
    u16 keyInput;

    unk148 = p->unk148.ptr;
    Player_800D880(p);
    p->charFlags.anim0 = PAS_SUPER_SONIC_MOVE_0;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->unk26 = 0;
    p->unk48 = 0;
    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != 0)) {
        SetPlayerCallback(p, sub_8010F38);
        sub_8010E04(p);
        sub_8010E94(p);
        sub_800FABC(p);

        BoostEngage_inline(p);

        if (p->charFlags.state1 == 0) {
            p->charFlags.anim0 = PAS_SUPER_SONIC_MOVE_3;
        } else {
            p->charFlags.anim0 = PAS_RESET;
        }
    } else {
        keyInput = p->keyInput & gStageData.buttonConfig.trick;
        if (keyInput != 0) {
            keyInput = A_BUTTON;
        }
        unk148->a.unkB = keyInput;
        SetPlayerCallback(p, Player_801086C);
        Player_801086C(p);
    }
}

const EPlayerAnimStatesSA3 gUnknown_080CE5FC[8] = {
    PAS_SUPER_SONIC_MOVE_4, PAS_SUPER_SONIC_MOVE_9,  PAS_SUPER_SONIC_MOVE_7, PAS_SUPER_SONIC_MOVE_11,
    PAS_SUPER_SONIC_MOVE_5, PAS_SUPER_SONIC_MOVE_10, PAS_SUPER_SONIC_MOVE_6, PAS_SUPER_SONIC_MOVE_8,
};

const EPlayerAnimStatesSA3 gUnknown_080CE60C[8] = {
    PAS_SUPER_SONIC_MOVE_12, PAS_SUPER_SONIC_MOVE_17, PAS_SUPER_SONIC_MOVE_15, PAS_SUPER_SONIC_MOVE_19,
    PAS_SUPER_SONIC_MOVE_13, PAS_SUPER_SONIC_MOVE_18, PAS_SUPER_SONIC_MOVE_14, PAS_SUPER_SONIC_MOVE_16,
};

// NOTE(Jace):
// It seems like the diagonal values are LOWER than they should be to me.
// From the axis-aligned values we can infer dash accelerations should be 8.00.
// That means, in the diagonal it should be ~5.65685 per axis (or: sin(+/- 45 deg|135 deg) * 8.0)
//
// sin(45 deg) * 8  = ~5.65685
// 0.65685 * 256 = ~168.155 (so the fraction should be 168 (0xA8))
//
// But the fraction they chose is 153 (0x99).
// 153 / 256 = ~0.59765625
// 168 / 256 =  0.65625
//
// A delta of ~9%!
//
// I might be missing something here,
// but it seems like they made diagonal movement lower than it should have been.
// Whether or not it was an error or on purpose, I don't know.

#if !FIX_SUPER_SONIC_DIAGONAL_DASH_SPEED
#define SUPER_DASH_SPEED_AXIS Q(8.0)
#define SUPER_DASH_SPEED_DIAG Q(5.59765625)
#else
#define SUPER_DASH_SPEED_AXIS Q(8.0)
#define SUPER_DASH_SPEED_DIAG Q(5.65685424)
#endif

const s16 sQSuperSonicDashAccels[8][2] = {
    { +SUPER_DASH_SPEED_AXIS, +0 }, //
    { +SUPER_DASH_SPEED_DIAG, +SUPER_DASH_SPEED_DIAG }, //
    { +0, +SUPER_DASH_SPEED_AXIS }, //
    { -SUPER_DASH_SPEED_DIAG, +SUPER_DASH_SPEED_DIAG }, //
    { -SUPER_DASH_SPEED_AXIS, +0 }, //
    { -SUPER_DASH_SPEED_DIAG, -SUPER_DASH_SPEED_DIAG }, //
    { +0, -SUPER_DASH_SPEED_AXIS }, //
    { +SUPER_DASH_SPEED_DIAG, -SUPER_DASH_SPEED_DIAG }, //
};

void sub_800F378(Player *p)
{
    PlayerUnk148 *temp_r2 = p->unk148.ptr;

    p->charFlags.anim0 = gUnknown_080CE5FC[temp_r2->a.unk4];
    p->qSpeedAirX = sQSuperSonicDashAccels[temp_r2->a.unk4][0];
    p->qSpeedAirY = sQSuperSonicDashAccels[temp_r2->a.unk4][1];
    temp_r2->a.unk6 = 0;
    p->unk14C.arr_u8[0] |= 1;
    Player_BoostModeDisengage(p);
    m4aSongNumStart(SE_112);
    SetPlayerCallback(p, sub_800F3E8);
    sub_800F3E8(p);
}

void sub_800F3E8(Player *p)
{
    PlayerUnk148 *unk148;
    s16 temp_r1;
    s16 temp_r1_2;
    s32 temp_r0;
    s32 temp_r0_4;
    u8 *temp_r2;
    u8 temp_r0_7;

    unk148 = p->unk148.ptr;
    sub_8010E4C(p);
    sub_8010ED0(p);
    sub_800FABC(p);
    temp_r0 = p->qSpeedAirX;
    temp_r1 = p->qSpeedAirX;
    if (temp_r1 != 0) {
        if ((s32)temp_r1 < 0) {
            p->qSpeedAirX += 0x64;
            if (p->qSpeedAirX >= 0) {
                p->qSpeedAirX = 0;
            }
        } else {
            p->qSpeedAirX -= 0x64;
            if (p->qSpeedAirX <= 0) {
                p->qSpeedAirX = 0;
            }
        }
    }

    if (p->qSpeedAirY != 0) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY += 0x64;
            if (p->qSpeedAirY >= 0) {
                p->qSpeedAirY = 0;
            }
        } else {
            p->qSpeedAirY -= 0x64;
            if (p->qSpeedAirY <= 0) {
                p->qSpeedAirY = 0;
            }
        }
    }

    unk148->a.unk6 += 1;
    switch (unk148->a.unk6) {
        case 8:
            p->charFlags.anim0 = gUnknown_080CE60C[unk148->a.unk4];
            return;
        case 20:
            unk148->a.unk6 = 0;
            unk148->a.unkC = 8;
            p->unk14C.arr_u8[0] &= 0xFE;
            SetPlayerCallback(p, sub_800F2B0);
            return;
    }
}

void sub_800F4A4(Player *p)
{
    PlayerUnk148 *temp_r1;
    PlayerUnk148 *temp_r4;
    s16 temp_r0;
    s16 temp_r1_2;
    s32 var_r6;
    u16 temp_r0_2;
    u16 temp_r2;

    var_r6 = 0;
    temp_r4 = p->unk148.ptr;
    sub_8010E04(p);
    sub_800FD60(p);
    sub_8010E94(p);
    sub_800FABC(p);

    BoostEngage_inline(p);

    if (p->keyInput & gStageData.buttonConfig.trick) {
        if (++temp_r4->a.unk0 > 480) {
            temp_r4->a.unk0--;
        }
        goto block_13;
    } else {
        if (temp_r4->a.unk0 < 120) {
            temp_r4->a.unk2 = 0;
            SetPlayerCallback(p, sub_800F2B0);
        } else {
            if (temp_r4->a.unk0 <= 0xEF) {
                temp_r4->a.unk2 = 60;
                goto block_14;
            } else if (temp_r4->a.unk0 < 0x168) {
                temp_r4->a.unk2 = 0x78;
                goto block_14;
            } else {
                temp_r4->a.unk2 = 0xF0;
                var_r6 = 1;
            }
        }
    }
block_13:
    if (var_r6 != 0) {
    block_14:
        SetPlayerCallback(p, Player_80109C0);
    }
}

void sub_800F55C(Player *p)
{
    PlayerUnk148 *temp_r1;
    PlayerUnk148 *temp_r5;
    u8 temp_r0;

    temp_r5 = p->unk148.ptr;
    sub_8010E04(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX = (u16)p->qSpeedAirX + 0x20;
    }
    sub_8010E94(p);
    sub_800FABC(p);

    BoostEngage_inline(p);

    if (--temp_r5->a.unk5 == 0) {
        SetPlayerCallback(p, sub_800F2B0);
    }
}

void sub_800F5C8(Player *p)
{
    PlayerUnk148 *temp_r1_2;
    u8 *temp_r1;
    u8 *temp_r2;

    temp_r1 = &p->unk26;
    *temp_r1 -= 0x10;
    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    temp_r1_2 = p->unk148.ptr;
    if ((s16)temp_r1_2->a.unkC != 0) {
        temp_r1_2->a.unkC -= 1;
    } else {
        Player_BoostModeEngage(p);
    }
    if ((s32)p->framesInvulnerable <= 0x3C) {
        temp_r2 = &p->unk14C.arr_u8[0];
        *temp_r2 &= 0xFD;
        SetPlayerCallback(p, sub_800F2B0);
    }
}

void sub_800F634(Player *p)
{
    PlayerUnk148 *temp_r1;
    PlayerUnk148 *temp_r5;
    s32 var_r3;
    u16 temp_r0;
    u8 *temp_r2;

    temp_r5 = p->unk148.ptr;
    sub_8010E4C(p);
    sub_8010ED0(p);
    sub_800FABC(p);

    BoostEngage_inline(p);

    if (temp_r5->a.unk8 == 0) {
        p->unk14C.arr_u8[0] &= 0xF7;
        SetPlayerCallback(p, sub_800F2B0);
        return;
    }
    var_r3 = 1;
    if ((DPAD_ANY | gStageData.buttonConfig.jump | gStageData.buttonConfig.attack) & p->keyInput2) {
        var_r3 = 5;
    }

    temp_r5->a.unk8 -= var_r3;
    if (temp_r5->a.unk8 <= 0) {
        temp_r5->a.unk8 = 0U;
    }
}

void sub_800F6C8(Player *p)
{
    PlayerUnk148 *temp_r2 = p->unk148.ptr;

    if (p->qSpeedAirX != 0) {
        s32 qSpeedAirY = -sQSuperSonicDashAccels[temp_r2->a.unk4][0];
        p->qSpeedAirX = qSpeedAirY;
    }
    if (p->qSpeedAirY != 0) {
        s32 qSpeedAirY = sQSuperSonicDashAccels[temp_r2->a.unk4][1];
        p->qSpeedAirY = -qSpeedAirY;
    }

    p->unk14C.arr_u8[0] &= ~1;
    SetPlayerCallback(p, sub_800F734);
    sub_800F734(p);
}

void sub_800F734(Player *p)
{
    PlayerUnk148 *temp_r5 = p->unk148.ptr;

    sub_8010E04(p);

    if (p->qSpeedAirX != 0) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX += 0x64;
            if (p->qSpeedAirX >= 0) {
                p->qSpeedAirX = 0;
            }
        } else {
            p->qSpeedAirX -= 0x64;
            if (p->qSpeedAirX <= 0) {
                p->qSpeedAirX = 0;
            }
        }
    }

    if (p->qSpeedAirY != 0) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY += 0x64;
            if (p->qSpeedAirY >= 0) {
                p->qSpeedAirY = 0;
            }
        } else {
            p->qSpeedAirY -= 0x64;
            if (p->qSpeedAirY <= 0) {
                p->qSpeedAirY = 0;
            }
        }
    }

    if (p->qSpeedAirX == 0 && p->qSpeedAirY == 0) {
        temp_r5->a.unkC = 8;
        SetPlayerCallback(p, sub_800F2B0);
    }

    sub_8010E94(p);
    sub_800FABC(p);
}

void Player_800F7C0(Player *p)
{
    PlayerUnk148 *temp_r4;
    s16 *temp_r0;

    temp_r4 = p->unk148.ptr;
    Player_800D880(p);
    p->charFlags.anim0 = 300;
    p->charFlags.character = TAILS;
    p->framesInvincible = 0;
    p->framesInvulnerable = 0;
    p->qWorldX = Q(gCamera.x);
    p->qWorldY = Q(gCamera.y + 104);
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    temp_r4->a.unk0 = 0;
    p->unk14C.arr_u8[0] = 0;
    SetPlayerCallback(p, Player_80108B8);
    Player_80108B8(p);
}

void sub_800F838(Player *p)
{
    PlayerUnk148 *temp_r4;
    s32 temp_r1;
    u32 var_r6;
    u8 var_r7;

    var_r7 = 0;
    var_r6 = 0;
    temp_r4 = gPlayers->unk148.ptr;
    sub_8010E04(p);
    sub_800FD60(p);
    sub_8010E94(p);
    sub_800FABC(p);
    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != 0)) {
        temp_r1 = (gStageData.buttonConfig.jump | gStageData.buttonConfig.attack | gStageData.buttonConfig.trick) & p->keyInput;
        var_r6 = (u32)((0 - temp_r1) | temp_r1) >> 0x1F;
    } else if ((gStageData.buttonConfig.jump | gStageData.buttonConfig.attack) & p->keyInput) {
        var_r6 = 1;
    }
    if (var_r6 != 0) {
        if (++temp_r4->a.unk0 > 0x01E0) {
            temp_r4->a.unk0--;
        }
    } else if (temp_r4->a.unk0 < 0x78) {
        temp_r4->a.unk2 = (s16)var_r6;
        SetPlayerCallback(p, Player_80108FC);
    } else if (temp_r4->a.unk0 < 0xF0) {
        temp_r4->a.unk2 = 0x3C;
        var_r7 = 2;
    } else if (temp_r4->a.unk0 < 0x168) {
        temp_r4->a.unk2 = 0x78;
        var_r7 = 3;
    } else {
        temp_r4->a.unk2 = 0xF0;
        var_r7 = 4;
    }
    if (var_r7 != 0) {
        p->unk26 = var_r7;
        SetPlayerCallback(p, Player_8010AA0);
    }
    sub_8010430(p);
}

void sub_800F920(Player *p)
{
    s16 sp[4] = { 60, 120, 240, 0 };
    PlayerUnk148 *temp_r5 = gPlayers->unk148.ptr;
    PlayerUnk148 *temp_r6 = p->unk148.ptr;

    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);

    switch (p->unk26) {
        case 2:
        case 3:
        case 4:
            temp_r5->a.unk2 = sp[p->unk26 - 2];
            temp_r6->b.unk8 = 1;
            m4aSongNumStart(SE_543);
            SetPlayerCallback(p, sub_8010FE0);
            break;
        case 0:
            SetPlayerCallback(p, Player_8010F88);
            break;
        case 1:
            if (++temp_r5->a.unk0 > 0x01E0) {
                temp_r5->a.unk0--;
            }
            break;
    }
    sub_8010430(p);
}

void sub_800F9C0(Player *p)
{
    PlayerUnk148 *temp_r2;
    u8 *temp_r2_2;

    temp_r2 = p->unk148.ptr;
    p->charFlags.anim0 = 0x133;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    if (temp_r2->b.unk0 == 0) {
        temp_r2->b.unk0 = 240;
        temp_r2->b.unk2 = 0;
        m4aSongNumStart(SE_578);
    }

    p->unk14C.arr_u8[0] |= 8;
    SetPlayerCallback(p, Player_800FA1C);
    Player_800FA1C(p);
}

void Player_800FA1C(Player *p)
{
    PlayerUnk148 *temp_r4;
    s16 temp_r1_2;
    u16 temp_r1;
    s16 var_r2;
    u8 *temp_r2;

    temp_r4 = p->unk148.ptr;
    sub_8010E4C(p);
    sub_8010ED0(p);
    sub_800FABC(p);
    if (temp_r4->a.unk0 == 0) {
        temp_r2 = &p->unk14C.arr_u8[0];
        *temp_r2 &= 0xF7;
        SetPlayerCallback(p, Player_80108FC);
    } else {
        var_r2 = 1;
        if (DPAD_LEFT & p->keyInput) {
            if (temp_r4->b.unk2 == 0) {
                temp_r4->b.unk2 += 1;
            }
        } else if ((DPAD_RIGHT & p->keyInput) && (temp_r4->b.unk2 == 1)) {
            temp_r4->b.unk2 += 1;
        }
        if (temp_r4->b.unk2 == 2) {
            var_r2 += 2;
            temp_r4->b.unk2 = 0;
        }

        temp_r4->b.unk0 -= var_r2;
        if (temp_r4->b.unk0 <= 0) {
            temp_r4->b.unk0 = 0;
        }
    }
    sub_8010430(p);
}

void sub_800FABC(Player *p)
{
    s16 temp_r0_2;
    s16 temp_r0_3;
    s16 var_r2;
    s32 temp_r0;
    s32 temp_r4;
    s32 var_r0;
    s16 var_r3;

    if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
        if ((gStageData.playerIndex == 0) && (p->charFlags.character != SONIC)) {
            p->qWorldX += 0x1000;
            return;
        }
        if ((gStageData.playerIndex != 1) || (p->charFlags.character != SONIC)) {
            goto block_6;
        }
    } else {
    block_6:
        temp_r4 = p->qWorldX;
        var_r3 = (temp_r4 >> 8) - gCamera.x;
        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
            if (ABS(var_r3) > 0x1E0) {
                temp_r0 = temp_r4 + 0xFFF5B000;
                p->qWorldX = temp_r0;
                var_r3 = (temp_r0 >> 8) - gCamera.x;
            }
        }
        temp_r0_2 = (s16)var_r3;
        if ((s32)temp_r0_2 <= 7) {
            var_r0 = gCamera.x + 8;
            goto block_15;
        }
        if ((s32)temp_r0_2 > (s32)DISPLAY_WIDTH - 8) {
            var_r0 = gCamera.x + DISPLAY_WIDTH - 8;
        block_15:
            p->qWorldX = var_r0 << 8;
        }
        temp_r0_3 = ((s32)p->qWorldY >> 8) - gCamera.y;
        if ((s32)temp_r0_3 <= 7) {
            p->qWorldY = Q(gCamera.y + 8);
            return;
        }
        if ((s32)temp_r0_3 > (s32)DISPLAY_HEIGHT) {
            p->qWorldY = Q(gCamera.y + DISPLAY_HEIGHT);
        }
    }
}

void sub_800FB94(Player *p, u8 arg1)
{
    s16 temp_r0;
    if ((CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP)
        || (((gStageData.playerIndex != PLAYER_1) || (p->charFlags.character == SONIC))
            && ((gStageData.playerIndex != PLAYER_2) || (p->charFlags.character != SONIC)))) {
        if (arg1 == 0) {
            temp_r0 = (p->qWorldX >> 8) - gCamera.x;
            if (temp_r0 <= 7) {
                p->qWorldX = Q(gCamera.x + 8);
            } else if (temp_r0 > DISPLAY_WIDTH) {
                p->qWorldX = Q(gCamera.x + DISPLAY_WIDTH);
            }
        } else {
            temp_r0 = (p->qWorldY >> 8) - gCamera.y;
            if (temp_r0 <= 7) {
                p->qWorldY = Q(gCamera.y + 8);
            } else if (temp_r0 > DISPLAY_HEIGHT) {
                p->qWorldY = Q(gCamera.y + DISPLAY_HEIGHT);
            }
        }
    }
}

void sub_800FC30(Player *p)
{
    s32 temp_r0_3;
    s32 temp_r1_3;
    s32 temp_r1_5;
    s32 var_r0_3;
    s32 var_r0_4;
    s32 var_r0_7;
    s32 var_r0_8;
    s32 var_r0_9;
    s16 var_r1;
    u16 temp_r0_2;
    u16 temp_r1_2;
    u16 temp_r1_4;
    s16 var_r0;
    s16 var_r0_2;
    s16 var_r0_5;
    s16 var_r0_6;
    bool32 playerNotSonic = (p->charFlags.character == SONIC) ? FALSE : TRUE;

    if (DPAD_UP & p->keyInput) {
        p->qSpeedAirY -= 0x40;
    } else if (DPAD_DOWN & p->keyInput) {
        p->qSpeedAirY += 0x40;
    } else {
        if (p->qSpeedAirY != 0) {
            if (p->qSpeedAirY < 0) {
                p->qSpeedAirY += 0x10;
            } else {
                p->qSpeedAirY -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirY) < 0x40) {
            p->qSpeedAirY = 0;
        }
    }

    if (ABS(p->qSpeedAirY) > Q(2)) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = -Q(2);
        } else {
            p->qSpeedAirY = +Q(2);
        }
    }

    if (DPAD_LEFT & p->keyInput) {
        p->qSpeedAirX -= Q(0.25);
    } else if (DPAD_RIGHT & p->keyInput) {
        p->qSpeedAirX += Q(0.25);
    } else {
        if (p->qSpeedAirX != 0) {
            if (p->qSpeedAirX < 0) {
                p->qSpeedAirX += 0x10;
            } else {
                p->qSpeedAirX -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirX) < 0x40) {
            p->qSpeedAirX = 0;
        }
    }

    if (ABS(p->qSpeedAirX) > Q(2)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(2);
        } else {
            p->qSpeedAirX = +Q(2);
        }
    }
    temp_r0_3 = (s16)p->qSpeedAirY;
    if ((s32)temp_r0_3 < 0) {
        p->charFlags.anim0 = (!playerNotSonic) ? 0x10F : 0x12D;
    } else if ((s32)temp_r0_3 > 0) {
        p->charFlags.anim0 = (!playerNotSonic) ? 0x110 : 0x12E;
    } else {
        p->charFlags.anim0 = (!playerNotSonic) ? 0x10E : 0x12C;
    }
}

void sub_800FD60(Player *p)
{
    if (DPAD_UP & p->keyInput) {
        p->qSpeedAirY -= Q(0.25);
    } else if (DPAD_DOWN & p->keyInput) {
        p->qSpeedAirY += Q(0.25);
    } else {
        if (p->qSpeedAirY != 0) {
            if (p->qSpeedAirY < 0) {
                p->qSpeedAirY += 0x10;
            } else {
                p->qSpeedAirY -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirY) < Q(0.25)) {
            p->qSpeedAirY = 0;
        }
    }

    if (ABS(p->qSpeedAirY) > Q(1.5)) {
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = -Q(1.5);
        } else {
            p->qSpeedAirY = +Q(1.5);
        }
    }

    if (DPAD_LEFT & p->keyInput) {
        p->qSpeedAirX -= Q(0.25);
    } else if (DPAD_RIGHT & p->keyInput) {
        p->qSpeedAirX += Q(0.25);
    } else {
        if (p->qSpeedAirX != 0) {
            if (p->qSpeedAirX < 0) {
                p->qSpeedAirX += 0x10;
            } else {
                p->qSpeedAirX -= 0x10;
            }
        }

        if (ABS(p->qSpeedAirX) <= 0x3F) {
            p->qSpeedAirX = 0;
        }
    }

    if (ABS(p->qSpeedAirX) > Q(1.5)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(1.5);
        } else {
            p->qSpeedAirX = +Q(1.5);
        }
    }
}

void Player_800FE44(Player *p)
{
    PlayerUnk148 *temp_r2;

    if (p->charFlags.character == SONIC) {
        temp_r2 = p->unk148.ptr;
        if (CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP) {
            if ((p->keyInput2 & gStageData.buttonConfig.trick) || (temp_r2->a.unkB != 0)) {
                temp_r2->a.unkB = 0;
                SetPlayerCallback(p, sub_801098C);
            }
        } else {
            temp_r2->a.unkB = 0;
        }
    } else if (CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP) {
        if (gPlayers->charFlags.anim0 == 0x122) {
            SetPlayerCallback(p, sub_80109FC);
        }
    } else if ((gStageData.buttonConfig.jump | gStageData.buttonConfig.attack | gStageData.buttonConfig.trick) & p->keyInput2) {
        SetPlayerCallback(p, sub_8010DC4);
    }
}

void Player_800FED8(Player *p)
{
    u8 var_r3 = 0;
    PlayerUnk148 *unk148 = p->unk148.ptr;

    if (!(p->keyInput & gStageData.buttonConfig.trick)
        && ((gStageData.buttonConfig.jump | gStageData.buttonConfig.attack) & p->keyInput2)) {
        if (DPAD_UP & p->keyInput) {
            var_r3 = 6;
            if (DPAD_LEFT & p->keyInput) {
                var_r3 = 5;
            } else if (DPAD_RIGHT & p->keyInput) {
                var_r3 = 7;
            }
        } else if (DPAD_DOWN & p->keyInput) {
            var_r3 = 2;
            if (DPAD_LEFT & p->keyInput) {
                var_r3 = 3;
            } else if (DPAD_RIGHT & p->keyInput) {
                var_r3 = 1;
            }
        } else if (DPAD_LEFT & p->keyInput) {
            var_r3 = 4;
        }
        unk148->a.unk4 = var_r3;
        SetPlayerCallback(p, sub_800F378);
    }
}

void sub_800FF68(Player *p)
{
    PlayerUnk148 *temp_r6;
    Sprite *s;
    struct Task *t;
    Strc_800FF68 *strc;

    temp_r6 = p->unk148.ptr;
    t = TaskCreate(Task_SuperSonic_TagActionAnimUpdate, sizeof(Strc_800FF68), 0x2100U, 0U, TaskDestructor_8010F34);

    strc = TASK_DATA(t);
    strc->p = p;
    strc->unk8 = 1;
    strc->unkA = 0;
    strc->qWorldX = p->qWorldX;
    strc->qWorldY = p->qWorldY;

    s = &strc->s;
    s->anim = ANIM_SUPER_TAG_ACTION_CHARGING;
    s->variant = 0;
    s->oamFlags = 0x2C0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    s->x = I(strc->qWorldX) - gCamera.x;
    s->y = I(strc->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
}

void Task_SuperSonic_TagActionAnimUpdate(void)
{
    Player *p0 = &gPlayers[PLAYER_1];
    PlayerUnk148 *unk148 = p0->unk148.ptr;
    Strc_800FF68 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;
    Player *p;

    switch (strc->unkA) {
        case 0x0:
            if (unk148->a.unk0 >= 70) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGING;
                s->variant = 1;
                strc->unkA = 10;
            }
            break;
        case 10:
            if (unk148->a.unk0 >= 120) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGED;
                s->variant = 0;
                strc->unkA = 11;
            }
            break;
        case 11:
            if (unk148->a.unk0 >= 180) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGED;
                s->variant = 1;
                strc->unkA = 20;
            }
            break;
        case 20:
            if (unk148->a.unk0 >= 240) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGED;
                s->variant = 2;
                strc->unkA = 21;
            }
            break;
        case 21:
            if (unk148->a.unk0 >= 300) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGED;
                s->variant = 3;
                strc->unkA = 100;
            }
            break;
        case 100:
            if (unk148->a.unk0 >= 360) {
                s->anim = ANIM_SUPER_TAG_ACTION_CHARGED;
                s->variant = 4;
                strc->unkA = 200;
            }
            break;
    }

    p = strc->p;
    strc->qWorldX = p->qWorldX;
    strc->qWorldY = p->qWorldY;

    if (CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP) {
        if (p0->charFlags.anim0 != 290) {
            TaskDestroy(gCurTask);
            return;
        }
    } else if (gStageData.playerIndex == 0) {
        if (p->unk26 != 1) {
            TaskDestroy(gCurTask);
            return;
        }
    } else if (!((gStageData.buttonConfig.jump | gStageData.buttonConfig.attack | gStageData.buttonConfig.trick) & p->keyInput)
               || (0xA & p->unk14C.arr_u8[0])) {
        TaskDestroy(gCurTask);
        return;
    }

    s->x = I(strc->qWorldX) - gCamera.x;
    s->y = I(strc->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

bool32 sub_8010184(Sprite *s, s32 offsetX, s32 offsetY, s16 hbIndex, Player *p)
{
    Sprite2 *sprite = &p->spriteInfoBody->s;

    if (!(p->moveState & MOVESTATE_DEAD)) {
        if ((s->hitboxes[hbIndex].index != -1) && (sprite->hitboxes[0].index != -1)) {
            if (HB_COLLISION(offsetX, offsetY, s->hitboxes[hbIndex].b, I(p->qWorldX) + gCamera.unk6A, I(p->qWorldY),
                             sprite->hitboxes[0].b)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

bool32 sub_8010288(Sprite *s, s32 offsetX, s32 offsetY, s16 hbIndex, Player *p)
{
    Sprite2 *sprite = &p->spriteInfoBody->s;

    if (!(p->moveState & MOVESTATE_DEAD)) {
        if ((s->hitboxes[hbIndex].index != -1) && (sprite->hitboxes[1].index != -1)) {
            if (HB_COLLISION(offsetX, offsetY, s->hitboxes[hbIndex].b, I(p->qWorldX) + gCamera.unk6A, I(p->qWorldY),
                             sprite->hitboxes[1].b)) {
                return TRUE;
            }
        }
    }

    return FALSE;
}

void sub_801038C(Player *p, u8 arg1)
{
    if (p->framesInvulnerable <= 0) {
        p->unk48 = 1;
        if (p->charFlags.character == SONIC) {
            PlayerUnk148 *unk148 = p->unk148.ptr;
            if (arg1 == 1) {
                if (8 & p->unk14C.arr_u8[0]) {
                    unk148->a.unk8 = 0;
                    return;
                }
                p->framesInvulnerable = 120;

                SetPlayerCallback(p, sub_8010BBC);
            } else {
                SetPlayerCallback(p, sub_8010C04);
            }
        } else {
            PlayerUnk148 *unk148 = p->unk148.ptr;
            PlayerUnk148_A *unk148_A = &unk148->a;

            if (arg1 == 1) {
                if (8 & p->unk14C.arr_u8[0]) {
                    unk148_A->unk0 = 0;
                    return;
                }
                p->framesInvulnerable = 120;
                SetPlayerCallback(p, sub_8010D28);
                return;
            } else {
                SetPlayerCallback(p, sub_800F9C0);
            }
        }
    }
}

void sub_8010430(Player *p)
{
    PlayerUnk148 *temp_r5;
    s16 temp_r0_2;
    Sprite *s;
    s32 var_r0_2;
    s32 var_r8;
    s8 var_r0;

    temp_r5 = p->unk148.ptr;
    s = &temp_r5->d.s;
    var_r8 = 0;
    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == PLAYER_1)) {
        switch (p->charFlags.state1) {
            case 0:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 0;
                break;
            case 2:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 9;
                break;
            case 3:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 0xA;
                break;
            case 1:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 1;
                break;
            case 4:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 0xB;
                break;
            case 5:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 0xC;
                break;
        }
    } else if (p->charFlags.anim0 != temp_r5->d.someAnim0) {
        switch ((u32)p->charFlags.anim0) {
            case 300:
                s->anim = ANIM_EGGMAN_SIDE;
                s->variant = 0;
                break;
            case 301:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 9;
                s->variant = var_r0;
                break;
            case 302:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 0xA;
                s->variant = var_r0;
                break;
            case 303:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 1;
                s->variant = var_r0;
                break;
            case 304:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 0xB;
                s->variant = var_r0;
                break;
            case 305:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 2;
                s->variant = var_r0;
                break;
            case 306:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 0xC;
                s->variant = var_r0;
                break;
            case 307:
                s->anim = ANIM_EGGMAN_SIDE;
                var_r0 = 6;
                s->variant = var_r0;
                break;
        }
        temp_r5->d.someAnim0 = p->charFlags.anim0;
    }

    s->x = (I(p->qWorldX) - gCamera.x);
    s->y = (I(p->qWorldY) - gCamera.y);

    if (gStageData.unk4 == 1) {
        if (gStageData.unkBC & 1) {
            s->frameFlags |= SPRITE_FLAG(OBJ_MODE, 1);
        } else {
            s->frameFlags &= ~SPRITE_FLAG(OBJ_MODE, 1);
        }

        if (2 & gStageData.unkBC) {
            var_r8 = 1;
        }
    } else {
        s->frameFlags &= ~0x80;
    }
    UpdateSpriteAnimation(s);
    if (var_r8 == 0) {
        DisplaySprite(s);
    }
}

void sub_80105F0(Player *p)
{
    s16 *temp_r1;
    s16 *var_r1_2;
    s16 temp_r4;
    s16 var_r0;
    s16 var_r1;
    u32 temp_r0;

    if (p->charFlags.character == SONIC) {
        Player_800D880(p);
        p->moveState &= ~(MOVESTATE_COLLIDING_ENT | MOVESTATE_FACING_LEFT);
        p->moveState |= MOVESTATE_DEAD;
        p->charFlags.anim0 = 0x67;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = (p->moveState & MOVESTATE_80) ? -Q(ModChar_DeathImpulse(p, TRUE)) : -Q(ModChar_DeathImpulse(p, FALSE));

        p->framesInvulnerable = TIME(0, 2);
        p->unk48 = 1;
        Player_PlayEvent(p, MOD_SND_DEATH, SE_HIT_WITH_NO_RINGS);
        Player_PlayEvent(p, MOD_SND_VOICE_DEATH, 0);
        Player_BoostModeDisengage(p);
        SetPlayerCallback(p, sub_80106E0);
        sub_80106E0(p);
    } else {
        p->moveState |= MOVESTATE_DEAD;
        if ((gStageData.levelTimer == (MAX_COURSE_TIME - 1)) && (gStageData.unk2 == 0)) {
            p->framesInvulnerable = TIME(0, 10);
        } else {
            p->framesInvulnerable = TIME(0, 2);
        }
        p->unk48 = 1;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        SetPlayerCallback(p, sub_80107B4);
        sub_80107B4(p);
    }
    gStageData.rings = 0;
}

void sub_80106E0(Player *p)
{
    PlayerUnk148 *temp_r5;
    s32 var_r0;
    s32 var_r1;
    s32 var_r2;
    u8 prevLives;

    temp_r5 = p->unk148.ptr;
    if (gCamera.unk6A != 0) {
        var_r0 = p->qWorldX + Q(gCamera.unk6A) + Q(4.5);
        var_r1 = 0;
        p->qWorldX = var_r0 + var_r1;
    } else {
        if (gCamera.x == 0) {
            p->qWorldX -= 896;
        }
        var_r1 = Q(gCamera.unk6A);
        var_r0 = p->qWorldX;
        p->qWorldX = var_r0 + var_r1;
    }

    var_r2 = Q(3.5);
    if (p->charFlags.someIndex != 0x3) {
        if (gStageData.unk4 != 3) {
            var_r2 = 0;
        }
        p->qWorldX += p->qSpeedAirX + var_r2;
        p->qWorldY += p->qSpeedAirY;
    }
    sub_8016E50(p);
    sub_800FB94(p, 0);

    if (p->framesInvulnerable <= 0) {
        if (gStageData.lives == 0) {
            sub_8002414();
            SetPlayerCallback(p, Player_800DF9C);
            temp_r5->a.unk7 = 1;
        } else {
            gStageData.lives--;
            ModEvent_LifeLoss(p);
            sub_8001D58(&sub_8002388, 0);
        }
    }
}

void sub_80107B4(Player *p)
{
    s32 temp_r3;
    s32 qPrevWorldX;
    s32 var_r0;

    qPrevWorldX = p->qWorldX;
    temp_r3 = qPrevWorldX - Q(1);
    p->qWorldX -= Q(1);

    if (gCamera.unk6A != 0) {
        p->qWorldX = temp_r3 + Q(gCamera.unk6A) + Q(4.5);
    } else {
        if (gCamera.x == 0) {
            p->qWorldX = qPrevWorldX - Q(4.5);
        }
        p->qWorldX = p->qWorldX + Q(gCamera.unk6A);
    }

    sub_8010430(p);
}

void Player_801080C(Player *p)
{
    PlayerUnk148 *temp_r1;

    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    temp_r1 = p->unk148.ptr;
    if (temp_r1->a.unkC != 0) {
        temp_r1->a.unkC--;
    } else {
        Player_BoostModeEngage(p);
    }
    if (gStageData.unk4 == 3) {
        gStageData.timer = 8;
        p->moveState &= ~MOVESTATE_IGNORE_INPUT;
        SetPlayerCallback(p, sub_800F2B0);
    }
}

void Player_801086C(Player *p)
{
    PlayerUnk148 *temp_r1;

    sub_8010E04(p);
    sub_800FC30(p);
    sub_8010E94(p);
    sub_800FABC(p);
    temp_r1 = p->unk148.ptr;
    if (temp_r1->a.unkC != 0) {
        temp_r1->a.unkC--;
    } else {
        Player_BoostModeEngage(p);
    }
    Player_800FE44(p);
    Player_800FED8(p);
}

void Player_80108B8(Player *p)
{
    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    sub_8010430(p);
    if (gStageData.unk4 == 3) {
        p->moveState &= ~MOVESTATE_IGNORE_INPUT;
        SetPlayerCallback(p, Player_80108FC);
    }
}

void Player_80108FC(Player *p)
{
    Player_800D880(p);
    p->charFlags.anim0 = 0x12C;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->unk26 = 0;
    p->unk48 = 0;

    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == PLAYER_1)) {
        SetPlayerCallback(p, Player_8010F88);
        Player_8010F88(p);
        return;
    }
    SetPlayerCallback(p, sub_8010960);
    sub_8010960(p);
}

void sub_8010960(Player *p)
{
    sub_8010E04(p);
    sub_800FC30(p);
    sub_8010E94(p);
    sub_800FABC(p);
    Player_800FE44(p);
    sub_8010430(p);
}

void sub_801098C(Player *p)
{
    PlayerUnk148 *unk148;

    unk148 = p->unk148.ptr;
    p->charFlags.anim0 = 0x122;
    unk148->a.unk0 = 0;
    unk148->a.unk2 = 0;
    SetPlayerCallback(p, sub_800F4A4);
    sub_800F4A4(p);
}

void Player_80109C0(Player *p)
{
    PlayerUnk148 *unk148 = p->unk148.ptr;

    p->charFlags.anim0 = 0x123;
    p->qSpeedAirX = -0x200;
    p->qSpeedAirY = 0;
    unk148->a.unk5 = 0x14;
    SetPlayerCallback(p, sub_800F55C);
    sub_800F55C(p);
}

void sub_80109FC(Player *p)
{
    p->unk148.ptr->b.unk8 = 0;
    p->unk14C.arr_u8[0] |= 4;
    sub_800FF68(p);
    SetPlayerCallback(p, sub_8010A3C);
    sub_8010A3C(p);
}

// TODO: Remove gotos!
void sub_8010A3C(Player *p)
{
    p->qWorldX = gPlayers->qWorldX + Q(48);
    p->qWorldY = gPlayers->qWorldY;

    if (gPlayers->charFlags.anim0 == 0x122) {
        goto lbl;
    } else if (gPlayers->charFlags.anim0 > 0x122) {
        if (gPlayers->charFlags.anim0 == 0x123) {
            SetPlayerCallback(p, Player_8010AA0);
            goto lbl;
        }
    }

    p->unk14C.arr_u8[0] &= 0xFB;
    SetPlayerCallback(p, Player_80108FC);

lbl:

    sub_8010430(p);
}

void Player_8010AA0(Player *p)
{
    PlayerUnk148 *unk148 = p->unk148.ptr;

    p->charFlags.anim0 = 304;
    unk148->b.unk8 = 1;
    p->qSpeedAirX = Q(8);
    p->qSpeedAirY = 0;
    m4aSongNumStart(SE_543);
    SetPlayerCallback(p, sub_8010AE4);
    sub_8010AE4(p);
}

void sub_8010AE4(Player *p)
{
    PlayerUnk148 *unk148;
    s16 temp_r1;
    u8 *temp_r2;

    unk148 = p->unk148.ptr;
    sub_8010E04(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX -= Q(0.25);
    } else {
        // NOTE: union variant b might not  be correct!
        unk148->b.unk8 = 0;
        p->unk14C.arr_u8[0] &= 0xFB;
        SetPlayerCallback(p, Player_80108FC);
    }
    sub_8010E94(p);
    sub_800FABC(p);
    sub_8010430(p);
}

void sub_8010B3C(Player *p)
{
    u8 *temp_r2;

    p->unk148.ptr->b.unk8 = 0;
    p->unk14C.arr_u8[0] &= 0xFB;
    p->qSpeedAirX = -0x800;
    p->qSpeedAirY = 0;
    SetPlayerCallback(p, sub_8010B7C);
    sub_8010B7C(p);
}

void sub_8010B7C(Player *p)
{
    sub_8010E04(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX += Q(0.5);
    } else {
        SetPlayerCallback(p, Player_80108FC);
    }
    sub_8010E94(p);
    sub_800FABC(p);
    sub_8010430(p);
}

void sub_8010BBC(Player *p)
{
    u8 *temp_r2;

    p->charFlags.anim0 = 0x111;
    p->qSpeedAirX = -0x400;
    p->qSpeedAirY = 0;
    m4aSongNumStart(SE_578);
    p->unk14C.arr_u8[0] |= 2;
    SetPlayerCallback(p, sub_800F5C8);
    sub_800F5C8(p);
}

void sub_8010C04(Player *p)
{
    PlayerUnk148 *temp_r2;
    u8 *temp_r2_2;

    temp_r2 = p->unk148.ptr;
    p->charFlags.anim0 = 0x124;
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    temp_r2->a.unk8 = 0xF0;
    temp_r2->a.unkA = 0;
    m4aSongNumStart(SE_578);
    p->unk14C.arr_u8[0] |= 8;
    SetPlayerCallback(p, sub_800F634);
    sub_800F634(p);
}

void sub_8010C58(Player *p)
{
    if (p->charFlags.character == SONIC) {
        SetPlayerCallback(p, sub_8010C98);
        return;
    }
    SetPlayerCallback(p, sub_8010B3C);
}

void sub_8010C88(Player *p) { SetPlayerCallback(p, sub_800F6C8); }

void sub_8010C98(Player *p)
{
    u8 *temp_r2;

    p->unk14C.arr_u8[0] &= 0xFE;
    p->qSpeedAirX = -0x800;
    p->qSpeedAirY = 0;
    SetPlayerCallback(p, sub_8010CD0);
    sub_8010CD0(p);
}

void sub_8010CD0(Player *p)
{
    PlayerUnk148 *temp_r1;

    sub_8010E04(p);
    if (p->qSpeedAirX != 0) {
        p->qSpeedAirX += Q(0.5);
    } else {
        SetPlayerCallback(p, sub_800F2B0);
    }
    sub_8010E94(p);
    sub_800FABC(p);
    temp_r1 = p->unk148.ptr;
    if (temp_r1->a.unkC != 0) {
        temp_r1->a.unkC--;
        return;
    }
    Player_BoostModeEngage(p);
}

void sub_8010D28(Player *p)
{
    u8 *temp_r2;

    p->charFlags.anim0 = 0x131;
    p->qSpeedAirX = -0x400;
    p->qSpeedAirY = 0;
    m4aSongNumStart(SE_578);
    p->unk14C.arr_u8[0] |= 2;
    SetPlayerCallback(p, sub_8010D70);
    sub_8010D70(p);
}

void sub_8010D70(Player *p)
{
    u8 *temp_r1;
    u8 *temp_r2;

    p->unk26 -= 0x10;
    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    if ((s32)p->framesInvulnerable <= 0x3C) {
        p->unk14C.arr_u8[0] &= 0xFD;
        SetPlayerCallback(p, Player_80108FC);
    }
    sub_8010430(p);
}

void sub_8010DC4(Player *p)
{
    PlayerUnk148 *temp_r2;

    temp_r2 = gPlayers->unk148.ptr;
    p->unk26 = 1;
    temp_r2->a.unk0 = 0;
    temp_r2->a.unk2 = 0;
    sub_800FF68(p);
    SetPlayerCallback(p, sub_800F838);
    sub_800F838(p);
}

void sub_8010E04(Player *p)
{
    s32 qWorldX;

    if (gCamera.unk6A != 0) {
        qWorldX = p->qWorldX + Q(gCamera.unk6A);
        p->qWorldX = qWorldX + Q(4.5);
    } else {
        if (gCamera.x == 0) {
            p->qWorldX -= Q(3.5);
        }

        p->qWorldX += Q(gCamera.unk6A);
    }
}

void sub_8010E4C(Player *p)
{
    s32 qWorldX;

    if (gCamera.unk6A != 0) {
        qWorldX = p->qWorldX + Q(gCamera.unk6A);
        p->qWorldX = qWorldX + Q(4.0);
    } else {
        if (gCamera.x == 0) {
            p->qWorldX -= Q(4.0);
        }

        p->qWorldX += Q(gCamera.unk6A);
    }
}

void sub_8010E94(Player *p)
{
    s32 var_r3;

    var_r3 = Q(3.5);
    if (p->charFlags.someIndex != 3) {
        if (gStageData.unk4 != 3) {
            var_r3 = 0;
        }
        p->qWorldX += p->qSpeedAirX + var_r3;
        p->qWorldY += p->qSpeedAirY;
    }
}

void sub_8010ED0(Player *p)
{
    s32 var_r3;

    var_r3 = Q(4.0);
    if (p->charFlags.someIndex != 3) {
        if (gStageData.unk4 != 3) {
            var_r3 = 0;
        }
        p->qWorldX += p->qSpeedAirX + var_r3;
        p->qWorldY += p->qSpeedAirY;
    }
}

void sub_8010F0C(Player *p)
{
    PlayerUnk148 *unk148;

    unk148 = p->unk148.ptr;
    if ((s16)unk148->a.unkC != 0) {
        unk148->a.unkC -= 1;
        return;
    }
    Player_BoostModeEngage(p);
}

void TaskDestructor_8010F34(Task *t) { }

void sub_8010F38(Player *p)
{
    PlayerUnk148 *unk148;
    s16 var_r0;

    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    unk148 = p->unk148.ptr;
    if (unk148->a.unkC != 0) {
        unk148->a.unkC--;
    } else {
        Player_BoostModeEngage(p);
    }

    if (p->charFlags.state1 == 0) {
        p->charFlags.anim0 = PAS_SUPER_SONIC_MOVE_3;
    } else {
        p->charFlags.anim0 = PAS_RESET;
    }
}

void Player_8010F88(Player *p)
{
    PlayerUnk148 *temp_r5;
    PlayerUnk148 *temp_r6;

    temp_r5 = gPlayers->unk148.ptr;
    temp_r6 = p->unk148.ptr;
    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    if (p->unk26 != 0) {
        temp_r6->b.unk8 = 0;
        temp_r5->a.unk0 = 0;
        temp_r5->a.unk2 = 0;
        sub_800FF68(p);
        SetPlayerCallback(p, sub_800F920);
    }
    sub_8010430(p);
}

void sub_8010FE0(Player *p)
{
    PlayerUnk148 *unk148;
    u8 temp_r0;

    unk148 = p->unk148.ptr;
    sub_8010E04(p);
    sub_8010E94(p);
    sub_800FABC(p);
    temp_r0 = p->unk26;
    if (temp_r0 == 0) {
        unk148->b.unk8 = temp_r0;
        SetPlayerCallback(p, Player_8010F88);
    }
    sub_8010430(p);
}

static void PlayerPhys_ApplyEvent(Player *p, PlayerPhysEvent ev)
{
    switch (ev) {
        case PLAYER_PHYS_EV_LAND:
            ModPlayerState_Enter(p, "shared.ground");
            break;
        case PLAYER_PHYS_EV_LAND_TAG_CHARGED:
            ModPlayerState_Enter(p, "tag.hold_walk");
            break;
        case PLAYER_PHYS_EV_LAND_ROLLING:
            ModPlayerState_Enter(p, "shared.spin_roll");
            break;
        case PLAYER_PHYS_EV_LEFT_GROUND:
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
            break;
        case PLAYER_PHYS_EV_WATER_FLOAT:
            ModPlayerState_Enter(p, "knuckles.water_float");
            break;
        case PLAYER_PHYS_EV_WATER_FLOAT_ALT:
            ModPlayerState_Enter(p, "cream.water_float_enter");
            break;
        case PLAYER_PHYS_EV_GLIDE_DROP:
            ModPlayerState_Enter(p, "knuckles.glide_drop");
            break;
        case PLAYER_PHYS_EV_NONE:
        default:
            break;
    }
}

static PlayerPhysEvent PlayerPhys_Air0x80000(Player *p);

s32 PlayerPhys_Sensor(s16 arg0, Player *p, u8 *arg2, u32 *arg3, PlayerPhysEvent *outEvent)
{
    u8 dummyArg2;
    u32 dummyArg3;
    s32 temp_r2;
    u16 tempArg0;
    u16 var_r0;
    s32 tempArg2;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if (outEvent != NULL) {
        *outEvent = PLAYER_PHYS_EV_NONE;
    }
    tempArg0 = arg0;
    if (arg2 == NULL) {
        arg2 = &dummyArg2;
    }
    if (arg3 == NULL) {
        arg3 = &dummyArg3;
    }
    if ((tempArg0 != 2) && PlayerPhys_CheckWaterSurface(p, &ev)) {
        *arg2 = 0;
        *arg3 = 0;
        p->qSpeedGround = p->qSpeedAirX;

        if (outEvent != NULL) {
            *outEvent = (p->moveState & MOVESTATE_2) ? PLAYER_PHYS_EV_LAND_ROLLING : PLAYER_PHYS_EV_LAND;
        }
        return 0;
    }
    if (outEvent != NULL && ev != PLAYER_PHYS_EV_NONE) {
        *outEvent = ev;
    }
    switch (tempArg0) {
        case 0:
            var_r0 = 0;
            temp_r2 = sub_80110E8(var_r0, p, arg2, arg3);
            break;
        case 1:
            var_r0 = 1;
            temp_r2 = sub_80110E8(var_r0, p, arg2, arg3);
            break;
        case 2:
            var_r0 = 2;
            temp_r2 = sub_80110E8(var_r0, p, arg2, arg3);
            break;
        case 3:
            var_r0 = 3;
            temp_r2 = sub_80110E8(var_r0, p, arg2, arg3);
            break;
        default:
            return 0;
    }

    tempArg2 = *arg2;
    if (1 & tempArg2) {
        *arg2 = 0;
    } else if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        s32 v = (0 - 128) - tempArg2;
        *arg2 = v;
    }
    return temp_r2;
}

s32 sub_8011024(s16 arg0, Player *p, u8 *arg2, u32 *arg3)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    s32 res = PlayerPhys_Sensor(arg0, p, arg2, arg3, &ev);
    PlayerPhys_ApplyEvent(p, ev);
    return res;
}

s32 sub_80110E8(u16 arg0, Player *p, u8 *arg2, u32 *arg3)
{
    u8 sp08;
    u8 sp09;
    u8 sp0A;
    u32 sp0C;
    s32 sp18;
    s32 var_r1;
    s32 var_r8;
    s32 var_r5;
    s16 worldX;
    s16 worldY;
    u32 var_r2;
    /* Step 3C2 item 5: the side tested, for the points between its two ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    u32 bLayer = 0;
    bool32 bLonger = FALSE;
    Func801F07C bFn = SA2_LABEL(sub_801ED24);

    if (arg2 == NULL) {
        arg2 = &sp08;
    }
    if (arg3 == NULL) {
        arg3 = &sp0C;
    }
    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    switch (arg0) {
        case 0: {
            s32 px, px2, py, py2;
            s32 tempX = worldX - 2;
            px = tempX - p->spriteOffsetX;
            py = worldY - p->spriteOffsetY;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r8 = SA2_LABEL(sub_801E4E4)(px, py, var_r2, -8, &sp09, SA2_LABEL(sub_801ED24));

            px2 = tempX - p->spriteOffsetX;
            py2 = worldY + p->spriteOffsetY;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r5 = SA2_LABEL(sub_801E4E4)(px2, py2, var_r2, -8, &sp0A, SA2_LABEL(sub_801ED24));
            bLonger = p->spriteOffsetY > PLAYER_PLAIN_HALF_H, bAt = px, bA = py, bB = py2, bLayer = var_r2, bDir = -8;
            bFn = SA2_LABEL(sub_801ED24);
            break;
        }
        case 1: {
            s32 py, px, py2, px2;
            s32 tempX = worldX + 2;
            px = tempX + p->spriteOffsetX;
            py = worldY - p->spriteOffsetY;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r8 = SA2_LABEL(sub_801E4E4)(px, py, var_r2, +8, &sp09, SA2_LABEL(sub_801ED24));

            px2 = tempX + p->spriteOffsetX;
            py2 = worldY + p->spriteOffsetY;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r5 = SA2_LABEL(sub_801E4E4)(px2, py2, var_r2, +8, &sp0A, SA2_LABEL(sub_801ED24));
            bLonger = p->spriteOffsetY > PLAYER_PLAIN_HALF_H, bAt = px, bA = py, bB = py2, bLayer = var_r2, bDir = +8;
            bFn = SA2_LABEL(sub_801ED24);
            break;
        }
        case 2: {
            s32 py, px, py2, px2;
            py = worldY - p->spriteOffsetY;
            px = (worldX - 2);
            px -= p->spriteOffsetX;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r8 = SA2_LABEL(sub_801E4E4)(py, px, var_r2, -8, &sp09, SA2_LABEL(sub_801EE64));

            py2 = worldY - p->spriteOffsetY;
            px2 = worldX + 2;
            px2 += p->spriteOffsetX;
            var_r2 = p->layer;
            if (p->qSpeedAirY < Q(3)) {
                var_r2 |= 0x80;
            }
            var_r5 = SA2_LABEL(sub_801E4E4)(py2, px2, var_r2, -8, &sp0A, SA2_LABEL(sub_801EE64));
            bLonger = p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt = py, bA = px, bB = px2, bLayer = var_r2, bDir = -8;
            bFn = SA2_LABEL(sub_801EE64);
            break;
        }
        case 3: {
            s32 py, px, py2, px2;
            py = worldY + p->spriteOffsetY;
            px = (worldX - 2);
            px -= p->spriteOffsetX;
            var_r2 = p->layer;
            if (p->qSpeedAirY < 0) {
                var_r2 |= 0x80;
            }
            var_r8 = SA2_LABEL(sub_801E4E4)(py, px, var_r2, +8, &sp09, SA2_LABEL(sub_801EE64));

            py2 = worldY + p->spriteOffsetY;
            px2 = worldX + 2;
            px2 += p->spriteOffsetX;
            var_r2 = p->layer;
            if (p->qSpeedAirY < 0) {
                var_r2 |= 0x80;
            }

            var_r5 = SA2_LABEL(sub_801E4E4)(py2, px2, var_r2, +8, &sp0A, SA2_LABEL(sub_801EE64));
            bLonger = p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt = py, bA = px, bB = px2, bLayer = var_r2, bDir = +8;
            bFn = SA2_LABEL(sub_801EE64);
            break;
        }
    }
    if (var_r8 < var_r5) {
        var_r1 = var_r8;
        *arg2 = sp09;
        *arg3 = var_r5;
    } else {
        var_r1 = var_r5;
        *arg2 = sp0A;
        *arg3 = var_r8;
    }
    {
        /* a side longer than the original's: the nearest of the points between its ends, the farther end as the other */
        s32 best = var_r1;
        u8 ang = *arg2;
        if (PlayerBox_TestPair(bLonger, bAt, bA, bB, (s32)bLayer, bDir, &best, &ang, bFn)) {
            *arg2 = ang;
            *arg3 = MAX(var_r8, var_r5);
            var_r1 = best;
        }
    }
    return var_r1;
}

// NOTE: Basically identical to sub_8011434()!
s16 sub_801139C(Player *p)
{
    s32 param;
    u8 var_r0_2;
    s8 var_r3 = 0;

    if (0x20 & p->moveState) {
        p->charFlags.unk29 = 0;
        p->charFlags.unk28 = 0;
    } else {
        var_r3 = p->unk26;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r3 = ((s32)(0 - ((var_r3 << 0x18) + 0x40000000)) >> 0x18) - 0x40;
        }

        if (var_r3 + 0x20 > 0) {
            if (var_r3 <= 0) {
                var_r3 += 0x20;
            } else {
                var_r3 += 0x1F;
            }
        } else if (var_r3 > 0) {
            var_r3 += 0x20;
        } else {
            var_r3 += 0x1F;
        }

        switch ((u8)var_r3 >> 6) {
            case 0:
                param = 0;
                break;
            case 1:
                param = 2;
                break;
            case 2:
                param = 1;
                break;
            case 3:
                param = 3;
                break;
            default:
                goto ret0;
        }

        return sub_80116A4(param, p);
    }
    {
    ret0:
        return 0;
    }
}

// NOTE: Basically identical to sub_801139C()!
s16 sub_8011434(Player *p)
{
    s32 param;
    u8 var_r0_2;
    s8 var_r3 = 0;

    if (0x20 & p->moveState) {
        p->charFlags.unk29 = 0;
        p->charFlags.unk28 = 0;
    } else {
        var_r3 = p->unk26;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r3 = ((s32)(0 - ((var_r3 << 0x18) + 0x40000000)) >> 0x18) - 0x40;
        }

        if (var_r3 + 0x20 > 0) {
            if (var_r3 <= 0) {
                var_r3 += 0x20;
            } else {
                var_r3 += 0x1F;
            }
        } else if (var_r3 > 0) {
            var_r3 += 0x20;
        } else {
            var_r3 += 0x1F;
        }

        switch ((u8)var_r3 >> 6) {
            case 0:
                param = 0;
                break;
            case 1:
                param = 2;
                break;
            case 2:
                param = 1;
                break;
            case 3:
                param = 3;
                break;
            default:
                goto ret0;
        }

        return sub_8011978(param, p);
    }
    {
    ret0:
        return 0;
    }
}

u16 PlayerPhys_CheckWaterSurface(Player *p, PlayerPhysEvent *outEvent)
{
    s16 sp00;
    s16 temp_r6;
    u32 mask;

    if (outEvent != NULL) {
        *outEvent = PLAYER_PHYS_EV_NONE;
    }
    if (gCamera.unk69 == 0) {
        return 0U;
    }
    temp_r6 = I(p->qWorldY);
    IsInWater(I(p->qWorldX), (p->spriteOffsetY + I(p->qWorldY)), &sp00);
    mask = ~3;
    temp_r6 = (u16)temp_r6 & mask;
    sp00 = (sp00 - p->spriteOffsetY) & mask;
    if ((temp_r6 == sp00) && (p->qSpeedAirY >= 0)) {
        if ((u8)(p->unk26 + 24) <= 48) {
            if ((!(p->moveState & 4) && (ABS(p->qSpeedGround) >= Q(4)))
                || ((p->moveState & 4) && ((ABS(p->qSpeedAirX) >= Q(4)) && (ABS(p->qSpeedAirY) <= Q(1.5))))) {
                sub_80116A4(0, p);
                if (p->qWorldY >= Q(sp00)) {
                    if (!(p->moveState & 0x1000)) {
                        p->moveState = p->moveState | 0x1000;
                        Player_8017364(p);
                        Player_PlaySong(p, SE_281);
                    }
                    Player_PlayOrContinueSong(p, SE_281);
                    p->qWorldY = Q(sp00);
                    p->unk26 = 0;
                    p->moveState &= ~4;
                    return 1U;
                }
                if (p->moveState & 0x1000) {
                    Player_StopSong(p, SE_281);
                }

                p->moveState &= ~0x1000;
                return 0;
            }
        }
    }

    if ((temp_r6 >= sp00) && (temp_r6 <= (sp00 + 8)) && ((0x180000 & p->unkC) != 0)) {
        if (p->moveState & MOVESTATE_IN_AIR) {
            if (outEvent != NULL) {
                *outEvent = (p->unkC & 0x80000) ? PLAYER_PHYS_EV_WATER_FLOAT_ALT : PLAYER_PHYS_EV_WATER_FLOAT;
            }
        }
        Player_StopSong(p, SE_281);
        p->moveState |= 0x1000;
        p->moveState &= ~4;
        return 0U;
    } else {
        if (0x1000 & p->moveState) {
            p->moveState &= ~0x1000;
            Player_StopSong(p, SE_281);
        }

        return 0U;
    }
}

u16 sub_80114CC(Player *p)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    u16 res = PlayerPhys_CheckWaterSurface(p, &ev);
    PlayerPhys_ApplyEvent(p, ev);
    return res;
}

s16 sub_80116A4(s16 arg0, Player *p)
{
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 sp18;
    s32 var_r0;
    s32 var_r0_3;
    s32 var_r2;
    s32 var_r3;
    u8 var_r0_n;
    u8 var_r6;
    s32 a;
    s32 b;
    s32 ispC;
    s32 isp10;
    spC = p->qWorldX;
    sp10 = p->qWorldY;
    sp14 = (s32)p->layer;
    var_r2 = +2;
    /* Step 3C2 item 5: the bottom tested (feet pair), for the points between its ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    Func801F07C bFn = SA2_LABEL(sub_801EE64);
    switch (arg0) {
        case 0:
            isp10 = I(sp10);
            a = isp10 + p->spriteOffsetY;
            ispC = I(spC);
            b = ispC - 2;
            b -= p->spriteOffsetX;
            sp18 = SA2_LABEL(sub_801E4E4)(a, b, sp14, 8, &p->charFlags.unk28, SA2_LABEL(sub_801EE64));
            var_r3 = SA2_LABEL(sub_801E4E4)(isp10 + p->spriteOffsetY, (ispC += 2) + p->spriteOffsetX, sp14, 8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801EE64));
            bAt = a, bA = b, bB = ispC + p->spriteOffsetX, bDir = 8, bFn = SA2_LABEL(sub_801EE64);
            break;

        case 1:
            sp18 = SA2_LABEL(sub_801E4E4)(I(sp10) - p->spriteOffsetY, ((+(I(spC) & 0xFFFFFFFFFFFFFFFF)) + 2) + p->spriteOffsetX, sp14, -8,
                                          &p->charFlags.unk28, SA2_LABEL(sub_801EE64));
            var_r3 = SA2_LABEL(sub_801E4E4)(I(sp10) - p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(spC), sp14, -8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801EE64));
            bAt = I(sp10) - p->spriteOffsetY, bA = I(spC) + 2 + p->spriteOffsetX, bB = I(spC) - 2 - p->spriteOffsetX, bDir = -8;
            bFn = SA2_LABEL(sub_801EE64);
            break;

        case 2:
            sp18 = SA2_LABEL(sub_801E4E4)(I(spC) - p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(sp10), sp14, -8, &p->charFlags.unk28,
                                          SA2_LABEL(sub_801ED24));
            var_r3 = SA2_LABEL(sub_801E4E4)(I(spC) - p->spriteOffsetY, (var_r2 + I(sp10)) + p->spriteOffsetX, sp14, -8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801ED24));
            bAt = I(spC) - p->spriteOffsetY, bA = I(sp10) - 2 - p->spriteOffsetX, bB = I(sp10) + 2 + p->spriteOffsetX, bDir = -8;
            bFn = SA2_LABEL(sub_801ED24);
            break;

        case 3:
            sp18 = SA2_LABEL(sub_801E4E4)(I(spC) + p->spriteOffsetY, (var_r2 + I(sp10)) + p->spriteOffsetX, sp14, 8, &p->charFlags.unk28,
                                          SA2_LABEL(sub_801ED24));
            var_r3 = SA2_LABEL(sub_801E4E4)(I(spC) + p->spriteOffsetY, ((-2) - p->spriteOffsetX) + I(sp10), sp14, 8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801ED24));
            bAt = I(spC) + p->spriteOffsetY, bA = I(sp10) + 2 + p->spriteOffsetX, bB = I(sp10) - 2 - p->spriteOffsetX, bDir = 8;
            bFn = SA2_LABEL(sub_801ED24);
            break;

        default:
            return 0;
    }

    {
        /* a bottom wider than the original's: a nearer point between the feet takes the first foot's place */
        s32 best = MIN(sp18, var_r3);
        u8 ang = p->charFlags.unk28;
        if (PlayerBox_TestPair(p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt, bA, bB, sp14, bDir, &best, &ang, bFn)) {
            sp18 = best;
            p->charFlags.unk28 = ang;
        }
    }
    var_r2 = var_r3;
    if (var_r2 > sp18) {
        var_r2 = sp18;
    }
    if (var_r2 < -PLAYER_STEP_DEPTH && PlayerBox_StepDepth(p) > PLAYER_STEP_DEPTH) {
        /* deeper than one probe measures (a wall's face reads as "at least ~20 px"): measure it, so a wide
         * box steps only onto a floor within its step depth and never climbs a wall */
        var_r2 = PlayerBox_DeepStep(bAt, bA, bB, sp14, bDir, bFn, PlayerBox_StepDepth(p));
    }
    if (var_r2 != 0) {
        if (var_r2 < 0) {
            if (var_r2 >= -PlayerBox_StepDepth(p)) {
                switch (arg0) {
                    case 0:
                        sp10 += Q(var_r2);
                        break;

                    case 1:
                        sp10 -= Q(var_r2);
                        break;

                    case 2:
                        spC -= Q(var_r2);
                        break;

                    case 3:
                        spC += Q(var_r2);
                        break;
                }

            } else {
                return 0;
            }
        } else {
            if (!(arg0 & 2)) {
                var_r0 = p->qSpeedAirX;
            } else {
                var_r0 = p->qSpeedAirY;
            }
            var_r0_3 = I(ABS(var_r0)) + 3;
            if (var_r0_3 > 11) {
                var_r0_3 = 11;
            }
            if (var_r2 <= var_r0_3) {
                switch (arg0) {
                    case 0:
                        sp10 += Q(var_r2);
                        break;

                    case 1:
                        sp10 -= Q(var_r2);
                        break;

                    case 2:
                        spC -= Q(var_r2);
                        break;

                    case 3:
                        spC += Q(var_r2);
                        break;
                }

            } else {
                return 1;
            }
        }
    }
block_43:
    if (sp18 < var_r3) {
        var_r0_n = p->charFlags.unk28;
    } else {
        var_r0_n = p->charFlags.unk29;
    }

    var_r6 = var_r0_n;
    if (!(((s16)arg0) & 2)) {
        p->qWorldY = sp10;
    } else {
        p->qWorldX = spC;
    }
    if (!(1 & var_r6)) {
        p->unk26 = var_r6;
        if (p->moveState & 0x00010000) {
            var_r6 = p->unk26;
            var_r6 = ((u32)(0 - ((var_r6 + 0x40) << 0x18))) >> 0x18;
            p->unk26 = var_r6 - 0x40;
        }
    }
    return 0;
}

s16 sub_8011978(s16 arg0, Player *p)
{
    s32 sp8;
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 var_r0_2;
    s32 var_r2;
    u8 temp_r1;
    u8 var_r6;
    u8 var_r0_n;

    spC = p->qWorldX;
    sp10 = p->qWorldY;
    temp_r1 = p->layer;
    sp8 = (u16)arg0;
    /* Step 3C2 item 5: the bottom tested (feet pair), for the points between its ends */
    s32 bAt = 0, bA = 0, bB = 0, bDir = 0;
    Func801F07C bFn = SA2_LABEL(sub_801EE64);
    switch (arg0) {
        case 0: {
            s32 isp10 = I(sp10);
            s32 a = isp10 + p->spriteOffsetY;
            s32 ispC = I(spC);
            s32 b = ispC - 2;
            b -= p->spriteOffsetX;
            sp14 = SA2_LABEL(sub_801E4E4)(a, b, temp_r1, +8, &p->charFlags.unk28, SA2_LABEL(sub_801EE64));
            var_r2 = SA2_LABEL(sub_801E4E4)(isp10 + p->spriteOffsetY, (ispC += 2) + p->spriteOffsetX, temp_r1, +8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801EE64));
            bAt = a, bA = b, bB = ispC + p->spriteOffsetX, bDir = +8, bFn = SA2_LABEL(sub_801EE64);
        } break;
        case 1: {
            s32 isp10 = I(sp10);
            s32 a = isp10 - p->spriteOffsetY;
            s32 ispC = I(spC);
            s32 b = ispC + 2;
            b += p->spriteOffsetX;
            sp14 = SA2_LABEL(sub_801E4E4)(a, b, temp_r1, -8, &p->charFlags.unk28, SA2_LABEL(sub_801EE64));
            var_r2 = SA2_LABEL(sub_801E4E4)(isp10 - p->spriteOffsetY, (ispC -= 2) - p->spriteOffsetX, temp_r1, -8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801EE64));
            bAt = a, bA = b, bB = ispC - p->spriteOffsetX, bDir = -8, bFn = SA2_LABEL(sub_801EE64);
        } break;
        case 2: {
            s32 ispC = I(spC);
            s32 a = ispC - p->spriteOffsetY;
            s32 isp10 = I(sp10);
            s32 b = isp10 - 2;
            b -= p->spriteOffsetX;
            sp14 = SA2_LABEL(sub_801E4E4)(a, b, temp_r1, -8, &p->charFlags.unk28, SA2_LABEL(sub_801ED24));
            var_r2 = SA2_LABEL(sub_801E4E4)(ispC - p->spriteOffsetY, (isp10 += 2) + p->spriteOffsetX, temp_r1, -8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801ED24));
            bAt = a, bA = b, bB = isp10 + p->spriteOffsetX, bDir = -8, bFn = SA2_LABEL(sub_801ED24);
        } break;
        case 3: {
            s32 ispC = I(spC);
            s32 a = ispC + p->spriteOffsetY;
            s32 isp10 = I(sp10);
            s32 b = isp10 + 2;
            b += p->spriteOffsetX;
            sp14 = SA2_LABEL(sub_801E4E4)(a, b, temp_r1, +8, &p->charFlags.unk28, SA2_LABEL(sub_801ED24));
            var_r2 = SA2_LABEL(sub_801E4E4)(ispC + p->spriteOffsetY, (isp10 -= 2) - p->spriteOffsetX, temp_r1, +8, &p->charFlags.unk29,
                                            SA2_LABEL(sub_801ED24));
            bAt = a, bA = b, bB = isp10 - p->spriteOffsetX, bDir = +8, bFn = SA2_LABEL(sub_801ED24);
        } break;
    }

    {
        /* a bottom wider than the original's: a nearer point between the feet takes the first foot's place */
        s32 best = MIN(sp14, var_r2);
        u8 ang = p->charFlags.unk28;
        if (PlayerBox_TestPair(p->spriteOffsetX > PLAYER_PLAIN_HALF_W, bAt, bA, bB, temp_r1, bDir, &best, &ang, bFn)) {
            sp14 = best;
            p->charFlags.unk28 = ang;
        }
    }
    var_r0_2 = var_r2;

    if (var_r0_2 > sp14) {
        var_r0_2 = sp14;
    }
    if (var_r0_2 != 0) {
        switch (arg0) {
            case 0:
                sp10 += Q(var_r0_2);
                break;
            case 1:
                sp10 -= Q(var_r0_2);
                break;
            case 2:
                spC -= Q(var_r0_2);
                break;
            case 3:
                spC += Q(var_r0_2);
                break;
        }
    }

    if (sp14 < var_r2) {
        var_r0_n = p->charFlags.unk28;
    } else {
        var_r0_n = p->charFlags.unk29;
    }
    var_r6 = var_r0_n;

    if (!(arg0 & 2)) {
        p->qWorldY = sp10;
    } else {
        p->qWorldX = spC;
    }
    if (!(1 & var_r6)) {
        p->unk26 = var_r6;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r6 = p->unk26;
            var_r6 = ((u32)(0 - ((var_r6 + 0x40) << 0x18)) >> 0x18);
            p->unk26 = var_r6 - 0x40;
        }
    }
    return 0;
}

// TODO: Fake-match
s32 sub_8011BFC(u8 arg0, Player *p)
{
    s32 worldY;
    s32 worldX;
    s32 var_r0;
    s32 var_r3;
    u8 val;

    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    p->charFlags.unk29 = arg0;
    var_r3 = (s8)arg0;
    p->charFlags.unk28 = var_r3;
    var_r0 = ((arg0 + 0x20) << 24);
    if (((var_r0 > 0) && (var_r3 > 0)) || ((var_r0 <= 0) && (var_r3 <= 0))) {
        var_r0 = ((arg0 + 0x1F) << 24);
    }
    val = (u32)var_r0 >> 24;

    {
        /* which way the floor is (the quadrant of the player's angle, mirrored as the caller mirrors arg0
         * for switched gravity): 0 +y, 1 -x, 2 -y, 3 +x; the top of the box is the other way */
        u8 down = p->unk26;
        s32 upX = 0, upY = 0;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            down += 0x40;
            down = (u8)-down;
            down -= 0x40;
        }
        switch ((u8)(down + 0x20) >> 6) {
            case 0:
                upY = -1;
                break;
            case 1:
                upX = +1;
                break;
            case 2:
                upY = +1;
                break;
            default:
                upX = -1;
                break;
        }

        switch ((s32)(val >> 6)) {
            case 0: {
                s32 p0 = +2 + worldY;
                return PlayerBox_GroundSide(p, p0 + p->spriteOffsetX, worldX, +8, upX, SA2_LABEL(sub_801EE64));
            } break;

            case 2: {
                s32 p0 = -2 + worldY;
                return PlayerBox_GroundSide(p, p0 - p->spriteOffsetX, worldX, -8, upX, SA2_LABEL(sub_801EE64));
            } break;

            case 1: {
                s32 p0 = -2 + worldX;
                return PlayerBox_GroundSide(p, p0 - p->spriteOffsetX, worldY, -8, upY, SA2_LABEL(sub_801ED24));
            } break;

            case 3: {
                s32 p0 = worldX + 2;
                return PlayerBox_GroundSide(p, p0 + p->spriteOffsetX, worldY, +8, upY, SA2_LABEL(sub_801ED24));
            } break;
            default:
                return 0;
        }
    }
}

static PlayerPhysEvent PlayerPhys_AirDown(Player *p)
{
    s8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 temp_r1_2;
    s32 var_r1;
    s32 temp_r0;
    s32 var_r0;
    s32 var_r2_3;
    s32 var_r2_4;
    u8 temp_r2;
    s32 temp_r0_2;
    s32 var_r3;
    s32 temp_r5;
    u8 var_r2;
    u8 var_r2_2;
    s32 worldX, worldY;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    temp_r5 = p->layer;
    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);
    var_r2 = temp_r5;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80;
        var_r2 |= temp_r5;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX, worldY, var_r2, -8, NULL);
    var_r2_4 = temp_r0;
    if (var_r2_4 <= 0) {
        p->qWorldX -= Q(var_r2_4);
        p->qSpeedAirX = 0;
    }
    temp_r0_2 = I(p->qWorldX);
    temp_r0_2 += 3;
    var_r1 = p->spriteOffsetX;
    var_r3 = temp_r0_2 + var_r1;
    worldY = I(p->qWorldY);
    var_r2_2 = temp_r5;
    if ((s32)p->qSpeedAirY < Q(3)) {
        var_r2_2 |= 0x80;
    }
    temp_r0_2 = PlayerBox_WallTest(p, var_r3, worldY, (s32)var_r2_2, 8, NULL);
    var_r2_4 = temp_r0_2;
    if (var_r2_4 <= 0) {
        p->qWorldX += Q(var_r2_4);
        p->qSpeedAirX = 0;
    }
    pSpC = &spC;
    var_r2_3 = 1;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r2_3 = 0;
    }
    if (var_r2_3 == 0) {
        var_r0 = PlayerPhys_Sensor(2, p, (u8 *)&sp8, pSpC, &ev);
    } else {
        var_r0 = PlayerPhys_Sensor(3, p, (u8 *)&sp8, pSpC, &ev);
    }
    var_r2_4 = var_r0;
    if (var_r2_4 < 0) {
        p->unk26 = sp8;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_4 = -var_r2_4;
        }
        p->qWorldY += var_r2_4 << 8;
        ev = PlayerPhys_LandFromAir(p);
        temp_r2 = sp8;
        if ((temp_r2 + 0x20) & 0x40) {
            p->qSpeedAirX = 0;
            if ((s32)p->qSpeedAirY > Q(11.8125)) {
                p->qSpeedAirY = Q(11.8125);
            }
            goto block_22;
        }
        temp_r1_2 = (temp_r2 + 0x10) & 0x20;
        if (temp_r1_2 == 0) {
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        } else {
            p->qSpeedAirY >>= 1;
        block_22:
            var_r1 = ABS(p->qSpeedAirY);
            p->qSpeedGround = var_r1;
            if (sp8 < 0) {
                p->qSpeedGround = -var_r1;
            }
        }
    }
    return ev;
}

void sub_8011D08(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirDown(p)); }

static PlayerPhysEvent PlayerPhys_AirUp(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 temp_r5;
    s32 var_r0;
    s32 var_r2_3;
    u8 temp_r2;
    u32 layer;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    u32 var_r2;
    u32 var_r2_2;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    temp_r5 = p->moveState & 0x80000;
    if (temp_r5 != 0) {
        return PlayerPhys_Air0x80000(p);
    }

    {
        s32 tmp = I(p->qWorldX);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(p->qWorldY);
    var_r2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80 | layer;
    }
    var_r2_3 = PlayerBox_WallTest(p, worldX, worldY, var_r2, -8, NULL);
    if (var_r2_3 <= 0) {
        p->qWorldX -= Q(var_r2_3);
        p->qSpeedAirX = Q(0);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    var_r2_2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2_2 |= 0x80;
    }
    var_r2_3 = PlayerBox_WallTest(p, worldX2, worldY2, var_r2_2, 8, NULL);
    if (var_r2_3 <= 0) {
        p->qWorldX += Q(var_r2_3);
        p->qSpeedAirX = Q(0);
    }
    pSpC = &spC;
    if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
        var_r0 = PlayerPhys_Sensor(2, p, &sp8, pSpC, &ev);
    } else {
        var_r0 = PlayerPhys_Sensor(3, p, &sp8, pSpC, &ev);
    }
    var_r2_3 = var_r0;
    if (var_r2_3 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_3 = 0 - var_r2_3;
        }
        p->qWorldY -= var_r2_3 << 8;
        temp_r2 = sp8;
        if (((temp_r2 + 0x20) & 0x40) && ((s32)((s8)sp8 - 0x40) > 0)) {
            p->unk26 = temp_r2;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedGround = ABS(p->qSpeedAirY);
            return ev;
        }
        p->qSpeedAirY = 0;
    }
    return ev;
}

void sub_8011E70(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirUp(p)); }

static PlayerPhysEvent PlayerPhys_AirLeft(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 var_r0_2;
    s32 var_r0_3;
    s32 var_r2_2;
    s32 var_r2_3;
    s32 var_r2_4;
    u32 layer;
    u32 var_r2;
    u32 moveState;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    moveState = p->moveState & MOVESTATE_GRAVITY_SWITCHED;
    if (moveState != 0) {
        s32 x;
        {
            s32 tmp = I(p->qWorldX);
            tmp -= 3;
            x = tmp - p->spriteOffsetX;
        }
        var_r2_2 = PlayerBox_WallTest(p, x, I(p->qWorldY), layer, -8, NULL);
    } else {
        s32 x;
        s32 y;
        {
            s32 tmp = I(p->qWorldX);
            tmp -= 3;
            x = tmp - p->spriteOffsetX;
        }
        y = I(p->qWorldY);
        var_r2 = layer;
        if (p->qSpeedAirY < Q(3)) {
            var_r2 |= 0x80;
        }
        var_r2_2 = PlayerBox_WallTest(p, x, y, var_r2, -8, NULL);
    }
    if (var_r2_2 <= 0) {
        p->qWorldX -= Q(var_r2_2);
        p->qSpeedAirX = 0;
        p->qSpeedGround = p->qSpeedAirY;
    }

    if ((moveState = p->moveState & MOVESTATE_GRAVITY_SWITCHED), pSpC = &spC, moveState == 0) {
        var_r0_2 = PlayerPhys_Sensor(2, p, &sp8, pSpC, &ev);
    } else {
        var_r0_2 = PlayerPhys_Sensor(3, p, &sp8, pSpC, &ev);
    }
    var_r2_2 = var_r0_2;
    if (var_r2_2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_2 = -var_r2_2;
        }
        p->qWorldY -= Q(var_r2_2);
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        PlayerPhysEvent ev2 = PLAYER_PHYS_EV_NONE;
        u32 *pSpC2 = &spC;
        var_r2_3 = 1;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_3 = 0;
        }
        if (var_r2_3 == 0) {
            var_r0_3 = PlayerPhys_Sensor(2, p, &sp8, pSpC2, &ev2);
        } else {
            var_r0_3 = PlayerPhys_Sensor(3, p, &sp8, pSpC2, &ev2);
        }
        if (ev2 != PLAYER_PHYS_EV_NONE) {
            ev = ev2;
        }
        var_r2_4 = var_r0_3;
        if (var_r2_4 <= 0) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r2_4 = 0 - var_r2_4;
            }
            p->qWorldY += var_r2_4 << 8;
            p->unk26 = sp8;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        }
    }
    return ev;
}

void sub_8011FB8(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirLeft(p)); }

static PlayerPhysEvent PlayerPhys_AirRight(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 var_r0_2;
    s32 var_r0_3;
    s32 var_r2_2;
    s32 var_r2_3;
    s32 var_r2_4;
    u32 layer;
    u32 var_r2;
    u32 moveState;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    layer = p->layer;
    moveState = p->moveState & MOVESTATE_GRAVITY_SWITCHED;
    if (moveState != 0) {
        s32 x;
        {
            s32 tmp = I(p->qWorldX);
            tmp += 3;
            x = tmp + p->spriteOffsetX;
        }
        var_r2_2 = PlayerBox_WallTest(p, x, I(p->qWorldY), layer, +8, NULL);
    } else {
        s32 x;
        s32 y;
        {
            s32 tmp = I(p->qWorldX);
            tmp += 3;
            x = tmp + p->spriteOffsetX;
        }
        y = I(p->qWorldY);
        var_r2 = layer;
        if (p->qSpeedAirY < Q(3)) {
            var_r2 |= 0x80;
        }
        var_r2_2 = PlayerBox_WallTest(p, x, y, var_r2, +8, NULL);
    }
    if (var_r2_2 <= 0) {
        p->qWorldX += Q(var_r2_2);
        p->qSpeedAirX = 0;
        p->qSpeedGround = p->qSpeedAirY;
    }

    if ((moveState = p->moveState & MOVESTATE_GRAVITY_SWITCHED), pSpC = &spC, moveState == 0) {
        var_r0_2 = PlayerPhys_Sensor(2, p, &sp8, pSpC, &ev);
    } else {
        var_r0_2 = PlayerPhys_Sensor(3, p, &sp8, pSpC, &ev);
    }
    var_r2_2 = var_r0_2;
    if (var_r2_2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_2 = -var_r2_2;
        }
        p->qWorldY -= Q(var_r2_2);
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        PlayerPhysEvent ev2 = PLAYER_PHYS_EV_NONE;
        u32 *pSpC2 = &spC;
        var_r2_3 = 1;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_3 = 0;
        }
        if (var_r2_3 == 0) {
            var_r0_3 = PlayerPhys_Sensor(2, p, &sp8, pSpC2, &ev2);
        } else {
            var_r0_3 = PlayerPhys_Sensor(3, p, &sp8, pSpC2, &ev2);
        }
        if (ev2 != PLAYER_PHYS_EV_NONE) {
            ev = ev2;
        }
        var_r2_4 = var_r0_3;
        if (var_r2_4 <= 0) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r2_4 = 0 - var_r2_4;
            }
            p->qWorldY += var_r2_4 << 8;
            p->unk26 = sp8;
            ev = PlayerPhys_LandFromAir(p);
            p->qSpeedAirY = 0;
            p->qSpeedGround = p->qSpeedAirX;
        }
    }
    return ev;
}

void sub_8012118(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_AirRight(p)); }

s32 sub_801226C(Player *p)
{
    s32 sp8;
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 res;
    u32 layer = p->layer;
    u32 var_r2;
    u32 var_r2_2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    sp8 = p->qWorldX;
    spC = p->qWorldY;
    sp10 = p->qSpeedAirX;
    sp14 = p->qSpeedAirY;
    {
        s32 tmp = I(sp8);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(spC);
    var_r2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80 | layer;
    }
    res = PlayerBox_WallTest(p, worldX, worldY, var_r2, -8, NULL);
    if (res <= 0) {
        p->qWorldX -= Q(res);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    var_r2_2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2_2 |= 0x80;
    }
    res = PlayerBox_WallTest(p, worldX2, worldY2, var_r2_2, 8, NULL);
    if (res <= 0) {
        p->qWorldX += Q(res);
    }
    if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
        res = sub_8011024(2, p, NULL, NULL);
    } else {
        res = sub_8011024(3, p, NULL, NULL);
    }
    p->qWorldX = sp8;
    p->qWorldY = spC;
    p->qSpeedAirX = sp10;
    p->qSpeedAirY = sp14;
    return res;
}

s32 sub_8012368(Player *p)
{
    s32 sp8;
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 res;
    u32 layer = p->layer;
    u32 var_r2;
    u32 var_r2_2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 r2;

    sp8 = p->qWorldX;
    spC = p->qWorldY;
    sp10 = p->qSpeedAirX;
    sp14 = p->qSpeedAirY;
    {
        s32 tmp = I(sp8);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetX;
    }
    worldY = I(spC);
    var_r2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80 | layer;
    }
    res = PlayerBox_WallTest(p, worldX, worldY, var_r2, -8, NULL);
    if (res <= 0) {
        p->qWorldX -= Q(res);
    }
    {
        s32 tmp = I(p->qWorldX);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetX;
    }
    worldY2 = I(p->qWorldY);
    var_r2_2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2_2 |= 0x80;
    }
    res = PlayerBox_WallTest(p, worldX2, worldY2, var_r2_2, 8, NULL);
    if (res <= 0) {
        p->qWorldX += Q(res);
    }

    r2 = TRUE;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        r2 = FALSE;
    }
    if (!r2) {
        res = sub_8011024(2, p, NULL, NULL);
    } else {
        r2 = FALSE;
        res = sub_8011024(3, p, NULL, NULL);
    }
    p->qWorldX = sp8;
    p->qWorldY = spC;
    p->qSpeedAirX = sp10;
    p->qSpeedAirY = sp14;
    return res;
}

s32 sub_801246C(Player *p)
{
    s32 sp8;
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 res;
    u32 layer = p->layer;
    u32 var_r2;
    u32 var_r2_2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    sp8 = p->qWorldX;
    spC = p->qWorldY;
    sp10 = p->qSpeedAirX;
    sp14 = p->qSpeedAirY;

    {
        s32 tmp = I(spC);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetY;
    }
    worldY = I(sp8);
    var_r2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80 | layer;
    }
    res = PlayerBox_EndTest(p, worldX, worldY, var_r2, -8, NULL);
    if (res <= 0) {
        p->qWorldY -= Q(res);
    }

    {
        s32 tmp = I(p->qWorldY);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetY;
    }
    worldY2 = I(p->qWorldX);
    var_r2_2 = layer;
    if (p->qSpeedAirY < Q(0)) {
        var_r2_2 |= 0x80;
    }
    res = PlayerBox_EndTest(p, worldX2, worldY2, var_r2_2, 8, NULL);
    if (res <= 0) {
        p->qWorldY += Q(res);
    }

    res = sub_8011024(0, p, NULL, NULL);
    p->qWorldX = sp8;
    p->qWorldY = spC;
    p->qSpeedAirX = sp10;
    p->qSpeedAirY = sp14;
    return res;
}

s32 sub_8012550(Player *p)
{
    s32 sp8;
    s32 spC;
    s32 sp10;
    s32 sp14;
    s32 res;
    u32 layer = p->layer;
    u32 var_r2;
    u32 var_r2_2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;

    sp8 = p->qWorldX;
    spC = p->qWorldY;
    sp10 = p->qSpeedAirX;
    sp14 = p->qSpeedAirY;

    {
        s32 tmp = I(spC);
        tmp -= 3;
        worldX = tmp - p->spriteOffsetY;
    }
    worldY = I(sp8);
    var_r2 = layer;
    if (p->qSpeedAirY < Q(3)) {
        var_r2 = 0x80 | layer;
    }
    res = PlayerBox_EndTest(p, worldX, worldY, var_r2, -8, NULL);
    if (res <= 0) {
        p->qWorldY -= Q(res);
    }

    {
        s32 tmp = I(p->qWorldY);
        tmp += 3;
        worldX2 = tmp + p->spriteOffsetY;
    }
    worldY2 = I(p->qWorldX);
    var_r2_2 = layer;
    if (p->qSpeedAirY < Q(0)) {
        var_r2_2 |= 0x80;
    }
    res = PlayerBox_EndTest(p, worldX2, worldY2, var_r2_2, 8, NULL);
    if (res <= 0) {
        p->qWorldY += Q(res);
    }

    res = sub_8011024(1, p, NULL, NULL);
    p->qWorldX = sp8;
    p->qWorldY = spC;
    p->qSpeedAirX = sp10;
    p->qSpeedAirY = sp14;
    return res;
}

// NOTE: Fake-match!
void sub_8012634(Player *p)
{
    s16 qSpeedAirX = p->qSpeedAirX;
    s16 qSpeedAirY = p->qSpeedAirY;
    u16 zero = 0;

    if (p->moveState & 0x20) {
        p->unk148.arr_u8[2] &= ~0x4;
        p->charFlags.unk29 = zero;
        p->charFlags.unk28 = zero;
        return;
    }

    zero = ArcTan2(qSpeedAirX, qSpeedAirY) >> 8;
    zero = zero;
    zero = ((zero - 0x20) & 0xC0);
    zero = zero >> 6;

    switch (zero) {
        case 0:
            sub_80126B8(p);
            return;
        case 1:
            sub_8012930(p);
            return;
        case 2:
            sub_8012804(p);
            return;
        case 3:
            sub_8012A6C(p);
            return;
    }
}

// NOTE: Fake-match!
void sub_80126B8(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 var_r0;
    s32 var_r2_3;
    s32 var_r2_4;
    u8 var_r2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 worldX3, worldY3;
    s32 temp_r0;
    s32 off;
    u32 unk27 = p->layer;

    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);

    var_r2 = unk27;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        var_r2 = 0x80;
        var_r2 |= unk27;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX, worldY, (s32)var_r2, -8, NULL);
    off = temp_r0;
    if (off <= 0) {
        temp_r0 = Q(off);
        p->qWorldX -= temp_r0;
        if ((s32)p->qSpeedAirX < 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    worldX2 = I(p->qWorldX);
    worldX2 += 3;
    worldX3 = worldX2 + p->spriteOffsetX;
    worldY3 = I(p->qWorldY);

    var_r2 = unk27;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        var_r2 |= 0x80;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX3, worldY3, var_r2, 8, NULL);
    off = temp_r0;
    if (off <= 0) {
        temp_r0 = Q(off);
        p->qWorldX += temp_r0;
        if (p->qSpeedAirX > 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }
    pSpC = &spC;
    var_r2_3 = 1;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r2_3 = 0;
    }
    if (var_r2_3 == 0) {
        var_r0 = sub_8011024(2, p, (u8 *)&sp8, pSpC);
    } else {
        var_r0 = sub_8011024(3, p, (u8 *)&sp8, pSpC);
    }
    var_r2_4 = var_r0;
    if (var_r2_4 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_4 = 0 - var_r2_4;
        }
        p->qWorldY += var_r2_4 << 8;
        p->unk26 = sp8;
        p->qSpeedAirY = 0;
        p->unk148.arr_u8[2] &= ~0x4;
    }
}

// NOTE: Fake-match!
void sub_8012804(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC;
    s32 var_r0;
    s32 var_r2_3;
    s32 var_r2_4;
    u8 var_r2;
    s32 worldX, worldY;
    s32 worldX2, worldY2;
    s32 worldX3, worldY3;
    s32 temp_r0;
    s32 off;
    u32 unk27 = p->layer;

    worldX = -3 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);

    var_r2 = unk27;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        var_r2 = 0x80;
        var_r2 |= unk27;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX, worldY, (s32)var_r2, -8, NULL);
    off = temp_r0;
    if (off <= 0) {
        temp_r0 = Q(off);
        p->qWorldX -= temp_r0;
        if ((s32)p->qSpeedAirX < 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    worldX2 = I(p->qWorldX);
    worldX2 += 3;
    worldX3 = worldX2 + p->spriteOffsetX;
    worldY3 = I(p->qWorldY);

    var_r2 = unk27;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        var_r2 |= 0x80;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX3, worldY3, var_r2, 8, NULL);
    off = temp_r0;
    if (off <= 0) {
        temp_r0 = Q(off);
        p->qWorldX += temp_r0;
        if (p->qSpeedAirX > 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }
    pSpC = &spC;

    if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
        var_r0 = sub_8011024(2, p, &sp8, pSpC);
    } else {
        var_r0 = sub_8011024(3, p, &sp8, pSpC);
    }
    var_r2_4 = var_r0;
    if (var_r2_4 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_4 = -var_r2_4;
        }
        p->qWorldY -= Q(var_r2_4);
        p->qSpeedAirY = 0;
    }
}

// NOTE: Fake-match!
void sub_8012930(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC, *pSpC2;
    s32 var_r0;
    s32 var_r0_2;
    s32 var_r2_2;
    s32 var_r2_3;
    s32 var_r2_4;
    u8 unk27;
    u8 *pUnk27;
    s32 worldX, worldY;
    u32 mask;
    s32 temp_r0;
    s32 res;

    pUnk27 = &p->layer;
    worldX = -2 - p->spriteOffsetX + I(p->qWorldX);
    worldY = I(p->qWorldY);
    unk27 = *pUnk27;
    if ((s32)p->qSpeedAirY <= 0x2FF) {
        unk27 |= 0x80;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX, worldY, unk27, -8, NULL);
    res = temp_r0;
    if (res <= 0) {
        temp_r0 = Q(res);
        p->qWorldX -= temp_r0;
        if ((s32)p->qSpeedAirX < 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    mask = p->moveState & 0x10000;
    pSpC = &spC;

    if (!mask) {
        var_r0 = sub_8011024(2, p, &sp8, pSpC);
    } else {
        var_r0 = sub_8011024(3, p, &sp8, pSpC);
    }
    var_r2_2 = var_r0;
    if (var_r2_2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_2 = 0 - var_r2_2;
        }
        p->qWorldY -= var_r2_2 << 8;
        if ((s32)p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if ((s32)p->qSpeedAirY >= 0) {
        pSpC2 = &spC;
        var_r2_3 = 1;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_3 = 0;
        }
        if (var_r2_3 == 0) {
            var_r0_2 = sub_8011024(2, p, &sp8, pSpC2);
        } else {
            var_r0_2 = sub_8011024(3, p, &sp8, pSpC2);
        }
        var_r2_4 = var_r0_2;
        if (var_r2_4 <= 0) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r2_4 = 0 - var_r2_4;
            }
            p->qWorldY += var_r2_4 << 8;
            p->unk26 = sp8;
            p->qSpeedAirY = 0;
            p->unk148.arr_u8[2] &= 0xFB;
        }
    }
}

void sub_8012A6C(Player *p)
{
    u8 sp8;
    u32 spC;
    u32 *pSpC, *pSpC2;
    s32 var_r0;
    s32 var_r0_2;
    s32 var_r2_2;
    s32 var_r2_3;
    s32 var_r2_4;
    u8 unk27;
    u8 *pUnk27;
    s32 worldX, worldY;
    s32 worldX2;
    u32 mask;
    s32 temp_r0;
    s32 res;

    pUnk27 = &p->layer;
    worldX = I(p->qWorldX) + 2;
    worldX2 = worldX + p->spriteOffsetX;
    worldY = I(p->qWorldY);
    unk27 = *pUnk27;
    if (p->qSpeedAirY < Q(3)) {
        unk27 |= 0x80;
    }
    temp_r0 = PlayerBox_WallTest(p, worldX2, worldY, unk27, +8, NULL);
    res = temp_r0;
    if (res <= 0) {
        temp_r0 = Q(res);
        p->qWorldX += temp_r0;
        if (p->qSpeedAirX > 0) {
            p->unk148.arr_u8[2] |= 0x40;
        }
        p->qSpeedAirX = 0;
    }

    mask = p->moveState & 0x10000;
    pSpC = &spC;

    if (!mask) {
        var_r0 = sub_8011024(2, p, &sp8, pSpC);
    } else {
        var_r0 = sub_8011024(3, p, &sp8, pSpC);
    }
    var_r2_2 = var_r0;
    if (var_r2_2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_2 = 0 - var_r2_2;
        }
        p->qWorldY -= var_r2_2 << 8;
        if (p->qSpeedAirY < 0) {
            p->qSpeedAirY = 0;
        }
    } else if (p->qSpeedAirY >= 0) {
        pSpC2 = &spC;
        var_r2_3 = 1;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_3 = 0;
        }
        if (var_r2_3 == 0) {
            var_r0_2 = sub_8011024(2, p, &sp8, pSpC2);
        } else {
            var_r0_2 = sub_8011024(3, p, &sp8, pSpC2);
        }
        var_r2_4 = var_r0_2;
        if (var_r2_4 <= 0) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r2_4 = 0 - var_r2_4;
            }
            p->qWorldY += var_r2_4 << 8;
            p->unk26 = sp8;
            p->qSpeedAirY = 0;
            p->unk148.arr_u8[2] &= 0xFB;
        }
    }
}

void sub_8012BA4(Player *p)
{
    s32 worldY;

    if (p->moveState & MOVESTATE_IN_AIR) {
        Player_LandEvent(p);
    }

    if (!(MOVESTATE_2 & p->moveState)) {
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
    } else {
        /* uncurling: the feet stay where they were, by the character's own standing height */
        s32 oldHalfH = p->spriteOffsetY;
        p->moveState &= ~MOVESTATE_2;
        p->charFlags.anim0 = 0;
        if (Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE)) {
            worldY = oldHalfH - p->spriteOffsetY;
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                worldY = -worldY;
            }
            if ((s8)(p->unk26 + 0x40) <= 0) {
                worldY = -worldY;
            }
            p->qWorldY += Q(worldY);
        }
    }
    p->moveState &= ~(MOVESTATE_40 | MOVESTATE_IN_AIR | MOVESTATE_2);
    p->charFlags.SA2_LABEL(unk61) = 0;

    if (p->charFlags.anim0 > 230) {
        p->charFlags.anim0 = 0;
    }
}

PlayerPhysEvent PlayerPhys_LandFloor(Player *p)
{
    u8 sp0;
    u32 sp4;
    u32 *pSp4;
    s32 var_r0;
    s32 var_r2;
    s32 var_r2_2;
    u32 temp_r1;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    pSp4 = &sp4;
    var_r2 = 1;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r2 = 0;
    }
    if (var_r2 == 0) {
        var_r0 = PlayerPhys_Sensor(2, p, &sp0, pSp4, &ev);
    } else {
        var_r0 = PlayerPhys_Sensor(3, p, &sp0, pSp4, &ev);
    }
    var_r2_2 = var_r0;
    if (var_r2_2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2_2 = 0 - var_r2_2;
        }
        p->qWorldY += var_r2_2 << 8;
        p->unk26 = sp0;
        ev = (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;
        temp_r1 = p->moveState;
        if (4 & temp_r1) {
            Player_LandEvent(p);
        }
        if (2 & temp_r1) {
            p->moveState = temp_r1 & ~2;
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
        } else {
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
        }
        p->moveState &= ~0xC;
        p->qSpeedAirY = 0;
        p->qSpeedGround = (s16)(u16)p->qSpeedAirX;
    }
    return ev;
}

void sub_8012C34(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandFloor(p)); }

PlayerPhysEvent PlayerPhys_LandCeiling(Player *p)
{
    s8 sp0;
    u32 sp4;
    s32 var_r0;
    s32 var_r2;
    u32 temp_r1;
    u32 *pSp4 = &sp4;
    u8 state0_other;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
        var_r0 = PlayerPhys_Sensor(2, p, (u8 *)&sp0, pSp4, &ev);
    } else {
        var_r0 = PlayerPhys_Sensor(3, p, (u8 *)&sp0, pSp4, &ev);
    }
    var_r2 = var_r0;
    if (var_r2 <= 0) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2 = -var_r2;
        }
        p->qWorldY -= var_r2 << 8;
        p->unk26 = sp0;
        ev = (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;
        temp_r1 = p->moveState;
        if (4 & temp_r1) {
            Player_LandEvent(p);
        }
        if (2 & temp_r1) {
            p->moveState = temp_r1 & ~2;
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
        } else {
            Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
        }
        p->moveState &= ~0xC;
        p->qSpeedGround = ABS(p->qSpeedAirY);
        if (sp0 >= 0) {
            p->qSpeedGround = -p->qSpeedGround;
        }

        state0_other = p->charFlags.state0_other;
        switch (state0_other) {
            case 0:
                break;
            case 1:
                p->moveState &= ~1;
                break;
            case 2:
                p->moveState |= 1;
                break;
            case 3:
                p->moveState ^= 1;
                break;
        }
        if (p->charFlags.state0_subHighBit) {
            p->moveState ^= MOVESTATE_FACING_LEFT;
            p->qSpeedGround = 0 - (u16)p->qSpeedGround;
        }
    }
    return ev;
}

void sub_8012CF8(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandCeiling(p)); }

s32 sub_8012E18(s32 arg0, Player *p, u8 *arg2, u32 *arg3)
{
    s32 result;
    u16 var_r2;

    var_r2 = arg0;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r2 = (var_r2 ^ 1) & 1;
    }

    if (var_r2 == 0) {
        result = sub_8011024(2, p, arg2, arg3);
    } else {
        result = sub_8011024(3, p, arg2, arg3);
    }

    return result;
}

s32 sub_8012E54(u8 arg0, Player *p)
{
    s16 var_r0;
    s32 temp_r0_2;
    s32 var_r3;
    u8 temp_r0;

    temp_r0 = arg0;
    var_r3 = 0;
    p->charFlags.unk29 = temp_r0;
    p->charFlags.unk28 = temp_r0;
    temp_r0_2 = (s32)((temp_r0 + 0x20) & 0xC0) >> 6;
    switch (temp_r0_2) { /* irregular */
        case 0:
            var_r0 = 3;
        block_11:
            var_r3 = sub_8011024(var_r0, p, NULL, NULL);
            break;
        case 1:
            var_r0 = 0;
            var_r3 = sub_8011024(var_r0, p, NULL, NULL);
            break;
        case 2:
            var_r0 = 2;
            var_r3 = sub_8011024(var_r0, p, NULL, NULL);
            break;
        case 3:
            var_r0 = 1;
            var_r3 = sub_8011024(var_r0, p, NULL, NULL);
            break;
    }
    return var_r3;
}

s16 sub_8012EA8(Player *p) { return sub_801139C(p); }

PlayerPhysEvent PlayerPhys_CollideGround(Player *p)
{
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    if ((PlayerPhys_CheckWaterSurface(p, &ev) << 0x10) == 0) {
        if ((sub_801139C(p) << 0x10) != 0) {
            p->moveState |= 4;
            return PLAYER_PHYS_EV_LEFT_GROUND;
        }
        p->charFlags.unk2C_04 = 0;
        p->moveState &= ~4;
    }
    return ev;
}

void sub_8012EB8(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_CollideGround(p)); }

void sub_8012F04(Player *p) { sub_8011434(p); }

PlayerPhysEvent PlayerPhys_LandFromAir(Player *p)
{
    PlayerPhysEvent ev;
    if (p->moveState & MOVESTATE_IN_AIR) {
        Player_LandEvent(p);
    }
    ev = (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) ? PLAYER_PHYS_EV_LAND_TAG_CHARGED : PLAYER_PHYS_EV_LAND;

    if (MOVESTATE_2 & p->moveState) {
        p->moveState &= ~MOVESTATE_2;
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET);
    } else {
        Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE);
    }
    p->moveState &= ~0xC;
    return ev;
}

void sub_8012F10(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_LandFromAir(p)); }

/* ---------- The collision box (Step 3C2 item 4) ----------
 * Player.spriteOffsetX/Y are the half sizes of the box in force; Player.box says what it is. A move asks for
 * a shape by name from the player's own character (never a size; nothing in C holds a character's size);
 * a pose whose animation step gives a box (SpriteStore_PoseCollision) overrides the move's shape while it
 * shows. The game's own moves (the shape functions below, until Step 3C4 makes them Lua) change the box at
 * once, as the original does, so the five characters collide exactly as before; a box asked for by Lua
 * (Player_SetShape / Player_SetBoxSize) or by a pose waits while terrain would be inside it. */

/* The floor quadrant sub_80042F4 resizes along: 0 floor below, 1 floor at the left, 2 floor above, 3 at the right. */
static s32 Player_BoxQuadrant(const Player *p)
{
    s32 var_r0;
    u8 var_r2 = p->unk26;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        var_r2 += 0x40;
        var_r2 = -var_r2;
        var_r2 = var_r2 - 0x40;
    }
    var_r0 = var_r2 + 0x20;
    if (var_r0 > 0) {
        if (var_r2 != 0) {
            var_r0 -= 1;
            var_r2 = (u8)var_r0;
        } else {
            var_r2 = 0x20;
        }
    } else if (var_r2 != 0) {
        var_r2 = var_r0;
    } else {
        var_r2 = 0x1F;
    }
    return var_r2 >> 6;
}

/* Puts a w x h box in force now. FEET keeps the feet where they are (sub_80042F4, along the floor normal of
 * any gravity direction and slope quadrant); CENTRE keeps the position; RULE is FEET on the ground and
 * CENTRE in the air. */
static void Player_PutBox(Player *p, u16 w, u16 h, int anchor)
{
    s32 hw = CLAMP((w + 1) / 2, MOD_CHAR_SHAPE_SIZE_MIN / 2, MOD_CHAR_SHAPE_SIZE_MAX / 2);
    s32 hh = CLAMP((h + 1) / 2, MOD_CHAR_SHAPE_SIZE_MIN / 2, MOD_CHAR_SHAPE_SIZE_MAX / 2);
    if (anchor == PLAYER_BOX_ANCHOR_RULE) {
        anchor = (p->moveState & MOVESTATE_IN_AIR) ? PLAYER_BOX_ANCHOR_CENTRE : PLAYER_BOX_ANCHOR_FEET;
    }
    if (anchor == PLAYER_BOX_ANCHOR_FEET) {
        sub_80042F4(p, hh);
    }
    p->spriteOffsetX = hw;
    p->spriteOffsetY = hh;
}

/* The box's edges in world pixels; quadrants 1 and 3 turn it (the floor tests on walls do, sub_80116A4). */
typedef struct {
    s32 l, t, r, b;
} PlayerBoxEdges;
static void Player_BoxEdges(const Player *p, s32 q, PlayerBoxEdges *e)
{
    s32 x = I(p->qWorldX), y = I(p->qWorldY);
    s32 ex = (q & 1) ? p->spriteOffsetY : p->spriteOffsetX;
    s32 ey = (q & 1) ? p->spriteOffsetX : p->spriteOffsetY;
    e->l = x - ex;
    e->r = x + ex;
    e->t = y - ey;
    e->b = y + ey;
}

/* No terrain between a side's old place `from` and its new place `to` (scanY: a top or bottom side, moving
 * in y), tested at points from a to b along it no more than PLAYER_TEST_GAP apart. */
static bool32 Player_SideClear(bool32 scanY, s32 from, s32 to, s32 a, s32 b, u32 layer)
{
    s32 dir = (to > from) ? 1 : -1;
    s32 len = ABS(to - from);
    s32 n = MAX(1, (ABS(b - a) + PLAYER_TEST_GAP - 1) / PLAYER_TEST_GAP);
    Func801F07C fn = scanY ? SA2_LABEL(sub_801EE64) : SA2_LABEL(sub_801ED24);
    for (s32 i = 0; i <= n; i++) {
        s32 along = a + (b - a) * i / n;
        for (s32 done = 0; done < len; done += PLAYER_TEST_GAP) {
            s32 d = SA2_LABEL(sub_801E4E4)(from + dir * done, along, layer, dir * 8, NULL, fn);
            if (d < MIN(PLAYER_TEST_GAP, len - done)) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/* Would the w x h box (put in force with anchor) have terrain inside it where the box in force has none?
 * Each side that moves out is tested between its old and new place; the sides along the floor stop
 * PlayerBox_StepDepth short of the feet (a slope under a corner is floor, not something in the way). */
static bool32 Player_BoxFits(Player *p, u16 w, u16 h, int anchor)
{
    PlayerBoxEdges o, n;
    s32 q = (p->moveState & MOVESTATE_IN_AIR) ? ((p->moveState & MOVESTATE_GRAVITY_SWITCHED) ? 2 : 0) : Player_BoxQuadrant(p);
    s32 saveX = p->qWorldX, saveY = p->qWorldY, saveHW = p->spriteOffsetX, saveHH = p->spriteOffsetY;
    s32 depth;
    u32 layer = p->layer;
    bool32 fits = TRUE;

    Player_BoxEdges(p, q, &o);
    Player_PutBox(p, w, h, anchor);
    Player_BoxEdges(p, q, &n);
    depth = PlayerBox_StepDepth(p);
    p->qWorldX = saveX;
    p->qWorldY = saveY;
    p->spriteOffsetX = saveHW;
    p->spriteOffsetY = saveHH;

    /* the sides across the floor are tested whole; the two that rise from it stop short of the feet */
    {
        s32 a = n.l, b = n.r; /* along the top and bottom */
        if (q == 1) {
            a = MIN(n.r, n.l + depth);
        } else if (q == 3) {
            b = MAX(n.l, n.r - depth);
        }
        if (fits && n.t < o.t) {
            fits = Player_SideClear(TRUE, o.t, n.t, a, b, layer);
        }
        if (fits && n.b > o.b) {
            fits = Player_SideClear(TRUE, o.b, n.b, a, b, layer);
        }
    }
    {
        s32 a = n.t, b = n.b; /* along the left and right */
        if (q == 0) {
            b = MAX(n.t, n.b - depth);
        } else if (q == 2) {
            a = MIN(n.b, n.t + depth);
        }
        if (fits && n.l < o.l) {
            fits = Player_SideClear(FALSE, o.l, n.l, a, b, layer);
        }
        if (fits && n.r > o.r) {
            fits = Player_SideClear(FALSE, o.r, n.r, a, b, layer);
        }
    }
    return fits;
}

/* Puts the box in force, or, when it would have terrain inside, keeps the old one and lets it wait. */
static bool32 Player_TryBox(Player *p, u16 w, u16 h, s32 shape, u8 from, int anchor)
{
    if (!Player_BoxFits(p, w, h, anchor)) {
        p->box.waiting = TRUE;
        p->box.waitShape = shape;
        p->box.waitFrom = from;
        p->box.waitAnchor = (u8)anchor;
        p->box.waitW = w;
        p->box.waitH = h;
        return FALSE;
    }
    Player_PutBox(p, w, h, anchor);
    p->box.shape = shape;
    p->box.from = from;
    p->box.waiting = FALSE;
    return TRUE;
}

/* The box the shown pose gives (its animation step's, or the animation's), resolved against the player's own
 * character when it names a shape; FALSE when the pose gives none (the game's poses never do). */
static bool32 Player_PoseBox(const Player *p, u16 *w, u16 *h, s32 *shape)
{
    const char *name = NULL;
    const Sprite2 *s;
    if (p->spriteInfoBody == NULL) {
        return FALSE;
    }
    s = &p->spriteInfoBody->s;
    if (!SpriteStore_PoseCollision(s->anim, s->variant, s->animCursor, w, h, &name)) {
        return FALSE;
    }
    *shape = -1;
    if (name != NULL) {
        const ModCharDef *def = ModChar_GetForPlayer(p);
        int idx = (def != NULL) ? ModChar_FindShape(def, name) : -1;
        if (idx < 0) {
            /* the character showing it has no such shape: no pose box (the move's stays), said once */
            static s32 sLogged[NUM_MULTI_PLAYER_CHARS] = { -1, -1, -1, -1 };
            s32 pi = (s32)(p - gPlayers);
            if (pi >= 0 && pi < NUM_MULTI_PLAYER_CHARS && sLogged[pi] != (s32)s->anim) {
                sLogged[pi] = (s32)s->anim;
                ModLua_Log((def != NULL) ? def->ownerMod : -1, "collision: %s shows %s, whose pose names the shape \"%s\", which %s has not",
                           (def != NULL) ? def->id : "?", SpriteStore_AnimName(s->anim), name, (def != NULL) ? def->id : "it");
            }
            return FALSE;
        }
        *w = def->shapes[idx].w;
        *h = def->shapes[idx].h;
        *shape = (s32)idx;
    }
    return TRUE;
}

/* The move asks for a box (shape -1: a plain size). From the game's own moves (now = TRUE) it is put in force
 * at once, as in the original; else it waits for room. A pose with its own box keeps that box in force.
 * TRUE when the box in force is now the move's. */
static bool32 Player_MoveBox(Player *p, s32 shape, u16 w, u16 h, int anchor, bool32 now)
{
    u16 pw, ph;
    s32 ps;
    p->box.setIn = now ? NULL : ModPlayerState_ActiveName(p);
    p->box.moveShape = shape;
    p->box.moveW = w;
    p->box.moveH = h;
    if (Player_PoseBox(p, &pw, &ph, &ps)) {
        return FALSE;
    }
    if (now) {
        Player_PutBox(p, w, h, anchor);
        p->box.shape = shape;
        p->box.from = PLAYER_BOX_FROM_MOVE;
        p->box.waiting = FALSE;
        return TRUE;
    }
    return Player_TryBox(p, w, h, shape, PLAYER_BOX_FROM_MOVE, anchor);
}

/* A game move asks for one of the built-in shapes (MOD_SHAPE_*) of the player's own character. FALSE (the box
 * stays) when the character has no such shape or a pose's own box is in force. */
static bool32 Player_MoveShape(Player *p, int builtinShape, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(builtinShape)) : -1;
    if (idx < 0) {
        return FALSE;
    }
    return Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, TRUE);
}

bool32 PlayerPhys_MoveShape(Player *p, const char *shapeName, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL && shapeName != NULL) ? ModChar_FindShape(def, shapeName) : -1;
    if (idx < 0) {
        return FALSE;
    }
    return Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, TRUE);
}

/* Every frame after the pose is shown: the pose's own box, else the move's, is put in force when it fits. */
static void Player_UpdateBoxInForce(Player *p)
{
    u16 w, h;
    s32 shape;
    u8 from = PLAYER_BOX_FROM_POSE;
    int anchor = PLAYER_BOX_ANCHOR_RULE;

    if (p->box.setIn != NULL && p->box.setIn != ModPlayerState_ActiveName(p)) {
        /* the Lua move that set the box has ended: the standing shape again (it waits for room like any box
         * Lua asked for; the game's own moves set theirs as they always did) */
        const ModCharDef *def = ModChar_GetForPlayer(p);
        int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(MOD_SHAPE_STANDING)) : -1;
        p->box.setIn = NULL;
        if (idx >= 0) {
            p->box.moveShape = (s32)idx;
            p->box.moveW = def->shapes[idx].w;
            p->box.moveH = def->shapes[idx].h;
            if (p->box.from == PLAYER_BOX_FROM_MOVE) {
                p->box.waiting = TRUE; /* not in force yet: put in force below when it fits */
                p->box.waitFrom = PLAYER_BOX_FROM_MOVE;
                p->box.waitShape = (s32)idx;
                p->box.waitW = p->box.moveW;
                p->box.waitH = p->box.moveH;
                p->box.waitAnchor = PLAYER_BOX_ANCHOR_RULE;
            }
        }
    }
    if (!Player_PoseBox(p, &w, &h, &shape)) {
        if (p->box.from == PLAYER_BOX_FROM_MOVE && !p->box.waiting) {
            return; /* the move's box is in force (the game's five, always) */
        }
        from = PLAYER_BOX_FROM_MOVE;
        w = p->box.moveW;
        h = p->box.moveH;
        shape = p->box.moveShape;
        if (w == 0 || h == 0) {
            return;
        }
    }
    if (w == 2 * p->spriteOffsetX && h == 2 * p->spriteOffsetY) {
        p->box.shape = shape;
        p->box.from = from;
        p->box.waiting = FALSE;
        return;
    }
    if (p->box.waiting && p->box.waitFrom == from && p->box.waitW == w && p->box.waitH == h) {
        anchor = p->box.waitAnchor;
    }
    Player_TryBox(p, w, h, shape, from, anchor);
}

bool32 Player_SetShape(Player *p, const char *shape, int anchor)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL && shape != NULL) ? ModChar_FindShape(def, shape) : -1;
    if (idx < 0) {
        return FALSE;
    }
    Player_MoveBox(p, (s32)idx, def->shapes[idx].w, def->shapes[idx].h, anchor, FALSE);
    return TRUE;
}

bool32 Player_SetBoxSize(Player *p, u16 w, u16 h, int anchor)
{
    if (w < MOD_CHAR_SHAPE_SIZE_MIN || w > MOD_CHAR_SHAPE_SIZE_MAX || h < MOD_CHAR_SHAPE_SIZE_MIN || h > MOD_CHAR_SHAPE_SIZE_MAX) {
        return FALSE;
    }
    w = (u16)((w + 1) & ~1);
    h = (u16)((h + 1) & ~1);
    Player_MoveBox(p, -1, w, h, anchor, FALSE);
    return TRUE;
}

void Player_GetBox(const Player *p, u16 *w, u16 *h, int *shapeIdx, int *from, bool32 *waiting, u16 *ww, u16 *wh)
{
    if (w != NULL) {
        *w = (u16)(2 * p->spriteOffsetX);
    }
    if (h != NULL) {
        *h = (u16)(2 * p->spriteOffsetY);
    }
    if (shapeIdx != NULL) {
        *shapeIdx = p->box.shape;
    }
    if (from != NULL) {
        *from = p->box.from;
    }
    if (waiting != NULL) {
        *waiting = p->box.waiting;
    }
    if (ww != NULL) {
        *ww = p->box.waiting ? p->box.waitW : 0;
    }
    if (wh != NULL) {
        *wh = p->box.waiting ? p->box.waitH : 0;
    }
}

/* At the start of a stage: the character's standing shape, the move's box, nothing waiting. */
static void Player_ResetBox(Player *p)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = (def != NULL) ? ModChar_FindShape(def, ModChar_ShapeName(MOD_SHAPE_STANDING)) : -1;
    memset(&p->box, 0, sizeof(p->box));
    p->box.moveShape = -1;
    p->box.shape = -1;
    p->box.waitShape = -1;
    p->box.from = PLAYER_BOX_FROM_MOVE;
    if (idx >= 0) {
        p->box.moveShape = (s32)idx;
        p->box.shape = (s32)idx;
        p->box.moveW = def->shapes[idx].w;
        p->box.moveH = def->shapes[idx].h;
        Player_PutBox(p, p->box.moveW, p->box.moveH, PLAYER_BOX_ANCHOR_CENTRE);
    }
}

/* The shape functions the game's moves call (feet kept / centre kept). */
void sub_8012FA0(Player *p) { Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_FEET); }

void sub_8012FC0(Player *p) { Player_MoveShape(p, MOD_SHAPE_CURLED, PLAYER_BOX_ANCHOR_FEET); }

void Player_8012FE0(Player *p) { Player_MoveShape(p, MOD_SHAPE_STANDING, PLAYER_BOX_ANCHOR_CENTRE); }

void Player_8012FF0(Player *p) { Player_MoveShape(p, MOD_SHAPE_CURLED, PLAYER_BOX_ANCHOR_CENTRE); }

void sub_8013000(Player *p) { sub_801139C(p); }

void sub_801300C(s16 playerId)
{
    Player *p;
    PlayerSpriteInfo *playerSprite;
    Sprite2 *s;
    u8 priority;

    p = &gPlayers[playerId];
    playerSprite = p->spriteInfoBody;
    s = &playerSprite->s;

    if (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE)) {
        if (playerId == 0) {
        } else {
        }
    } else if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        switch (playerId) {
            case 0:
                break;
            case 1:
                break;
            case 2:
                break;
            case 3:
                break;
        }
    } else {
    }

    s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
    s->frameFlags |= playerId | SPRITE_FLAG(ROT_SCALE_ENABLE, 1);
    s->anim = p->charFlags.anim2;
    s->x = I(p->qWorldX);
    s->y = I(p->qWorldY);

    if (gStageData.playerIndex == playerId) {
        priority = 16;
    } else {
        priority = 17 + playerId;
    }

    s->oamFlags = SPRITE_OAM_ORDER(priority);
    s->qAnimDelay = 0;
    s->prevAnim = 0xFFFF;
    s->variant = p->charFlags.state1;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
    playerSprite->tf.rotation = 0;
    playerSprite->tf.qScaleX = Q(1);
    playerSprite->tf.qScaleY = Q(1);
    playerSprite->tf.x = 0;
    playerSprite->tf.y = 0;
    /* the character's look and underwater colours (its Lua definition's looks / colors) */
    s->look = ModChar_Look(p->charFlags.character, MOD_CHAR_LOOK_NORMAL);
    s->underwaterColors = COLORS_NONE;
    s->underwaterLook = ModChar_Look(p->charFlags.character, MOD_CHAR_LOOK_UNDERWATER);
}

/* Safe OAM affine matrix slot for a player's limb (Step 3G).
 * Slots 0..3 are player bodies; slot 10 is marun.c. Preserve vanilla slots 4 (Cream) and 5 (Tails)
 * for the first instance so TOUR OAM hashes remain byte-identical. */
static u8 Player_LimbAffineSlot(s16 playerIndex, u16 limbIdx)
{
    static const u8 kSafeSlots[] = {
        4,  5,  6,  7,  8,  9,  11, 12, 13, 14, 15, 16, 17, 18,
        19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    };
    if (limbIdx == 0 && playerIndex >= 0 && playerIndex < NUM_MULTI_PLAYER_CHARS) {
        const Player *p = &gPlayers[playerIndex];
        if (p->charFlags.character == CREAM && (playerIndex == 0 || gPlayers[0].charFlags.character != CREAM)) {
            return 4;
        }
        if (p->charFlags.character == TAILS && (playerIndex == 0 || gPlayers[0].charFlags.character != TAILS)) {
            return 5;
        }
    }
    {
        u32 idx = 2u + (u32)(playerIndex & 3) * 6u + (u32)limbIdx;
        return kSafeSlots[idx % ARRAY_COUNT(kSafeSlots)];
    }
}

void sub_801310C(s16 playerIndex)
{
    Player *p = &gPlayers[playerIndex];
    const ModCharDef *def;
    u8 basePrio;
    u16 i;

    if (p->spriteInfoLimbs == NULL || p->limbCount == 0) {
        return; /* this character has no limb sprites */
    }
    def = ModChar_GetForPlayer(p);
    if (def == NULL || def->limbs == NULL) {
        return;
    }

    if (gStageData.playerIndex == playerIndex) {
        basePrio = 16;
    } else {
        basePrio = (u8)(17 + playerIndex);
    }

    for (i = 0; i < p->limbCount && i < def->limbCount; i++) {
        PlayerSpriteInfo *psi = &p->spriteInfoLimbs[i];
        Sprite2 *s = &psi->s;
        const ModCharLimbDef *limb = &def->limbs[i];
        s32 prio = (s32)basePrio + (s32)limb->oamOrderOffset;
        if (prio < 0) {
            prio = 0;
        } else if (prio > 31) {
            prio = 31;
        }

        s->anim = (limb->anim.anim >= 0) ? (AnimId)limb->anim.anim : 0;
        s->variant = (u8)limb->anim.variant;
        s->frameFlags = SPRITE_FLAG(ROT_SCALE, Player_LimbAffineSlot(playerIndex, i))
                        | MOVESTATE_1000 | MOVESTATE_40000 | MOVESTATE_COLLIDING_ENT;
        s->x = I(p->qWorldX);
        s->y = I(p->qWorldY);
        s->oamFlags = SPRITE_OAM_ORDER(prio);
        s->look = ModChar_Look(p->charFlags.character, MOD_CHAR_LOOK_NORMAL);
        s->underwaterColors = COLORS_NONE;
        s->underwaterLook = ModChar_Look(p->charFlags.character, MOD_CHAR_LOOK_UNDERWATER);
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;
        s->hitboxes[1].index = -1;

        psi->tf.rotation = 0;
        psi->tf.qScaleX = Q(1);
        psi->tf.qScaleY = Q(1);
        psi->tf.x = 0;
        psi->tf.y = 0;
    }
}

/* Shows a slot of the player's own character (anim2 only; the caller sets state1). An unfilled slot
 * keeps what is shown. */
static void Player_ShowSlot(Player *p, int slot)
{
    s16 anim;
    if (ModChar_PlayerSlot(p, slot, &anim, NULL)) {
        p->charFlags.anim2 = anim;
    }
}

void sub_801320C(Player *p, PlayerSpriteInfo *spriteInfoBody)
{
    Player *partner;
    Sprite2 *s;
    s32 var_r7;
    u16 temp_r1_4;
    u32 var_r0;
    s16 slotAnim;
    u16 slotVariant;

    s = &spriteInfoBody->s;
    if (p->charFlags.anim0 != -1) {
        /* the animation state shows a slot of the player's own character (Step 3C3);
         * during the stage intro (Player_800522C / Player_80052C8 / unk4 in {1,2,8}), keep the character's base pose until gameplay starts */
        int animSlot = ModChar_StateSlot(p->charFlags.anim0);
        /* Defer partner idle/run overrides by 1 frame until shared.ground / shared.run execute their
         * on_update into shared.stand_idle / shared.run_update (matching GBA's deferred callback). */
        bool32 deferPairSlot = ((animSlot == MOD_SLOT_IDLE) && ModPlayerState_IsActive(p, "shared.ground"))
                               || ((animSlot == MOD_SLOT_RUN) && ModPlayerState_IsActive(p, "shared.run"));
        bool32 usePairSlot = (p->callback != Player_80052C8) && (p->callback != Player_800522C)
                             && (gStageData.unk4 != 1) && (gStageData.unk4 != 2) && (gStageData.unk4 != 8)
                             && !deferPairSlot;
        bool32 filled = usePairSlot
                            ? ModChar_PlayerSlot(p, animSlot, &slotAnim, &slotVariant)
                            : ModChar_SlotAnim(ModChar_GetPlayerChar(p), animSlot, &slotAnim, &slotVariant);
        if (p->charFlags.anim0 != p->charFlags.anim1) {
            if (filled && !ModChar_StateCodeSetsAnim(p->charFlags.anim0)) {
                p->charFlags.anim2 = slotAnim;
                p->charFlags.state1 = slotVariant;
            }
            s->animSpeed = 0x10;
        }

        switch ((u32)p->charFlags.anim0) {
            case 8:
            case 250:
            case 9:
                if (filled) {
                    p->charFlags.anim2 = slotAnim;
                }
                p->charFlags.state1 = (p->charFlags.anim0 == 8 && !ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->charFlags.anim2))
                                          ? p->charFlags.state0_subCount
                                          : MIN(((p->charFlags.anim0 == 250) || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->charFlags.anim2))
                                                    ? 4
                                                    : 3,
                                                p->charFlags.state0_subCount);
                sub_8014230(p, s);
                break;
            default:
                if ((p->charFlags.anim0 < PAS_SHARED_COUNT) && (p->charFlags.anim0 != PAS_RESET) && filled) {
                    p->charFlags.anim2 = slotAnim;
                }
                break;
        }
    }
    if (p->charFlags.someIndex == 3) {
        if (ModChar_IsSlotAnim(p, MOD_SLOT_RUN, p->charFlags.anim2)
            || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, p->charFlags.anim2)
            || ModChar_IsSlotAnim(p, MOD_SLOT_TAG_ACTION_RUN, p->charFlags.anim2)) {
            sub_8014230(p, s);
        } else {
            s->animSpeed = 0x10;
        }
    }
    {
        /* What the sprite shows: the state machine's choice, unless player:play or a mod overrides it.
         * The player's own animation state (anim2 / state1) is left alone, so gameplay is unaffected. */
        AnimId showAnim = p->charFlags.anim2;
        u16 showVariant = (u8)p->charFlags.state1;
        ModChar_ApplyPlay(p, s, &showAnim, &showVariant);
        {
            /* the override's variant is 8-bit (mod_events.h); it replaces the choice only when active */
            u8 overrideVariant = (u8)showVariant;
            AnimId before = showAnim;
            ModPlayer_AnimOverride(p, &showAnim, &overrideVariant);
            if (showAnim != before || overrideVariant != (u8)showVariant) {
                showVariant = overrideVariant;
            }
        }
    if ((p->charFlags.someFlag1) || (s->anim != showAnim) || (s->variant != showVariant)) {
        p->charFlags.someFlag1 = 0;
        s->anim = showAnim;
        s->variant = showVariant;
        s->prevVariant = -1;
        s->hitboxes[0].index = -1;
        s->hitboxes[1].index = -1;
    }
    }
    sub_801409C(p);
    var_r7 = 0;
    partner = &gPlayers[p->charFlags.partnerIndex];
    if (partner->charFlags.someIndex != 5) {
        /* hanging from a flying partner, riding a gliding one: each side's own slots */
        if ((ModChar_IsSlotAnim(p, MOD_SLOT_HANGING, s->anim) || ModChar_IsSlotAnim(p, MOD_SLOT_HANGING_TURN, s->anim))
            && (ModChar_IsSlotAnim(partner, MOD_SLOT_FLY, partner->charFlags.anim2)
                || ModChar_IsSlotAnim(partner, MOD_SLOT_FLY_TURN, partner->charFlags.anim2)
                || ModChar_IsSlotAnim(partner, MOD_SLOT_FLY_EXHAUSTED, partner->charFlags.anim2))) {
            var_r7 = 1;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_GLIDING_ATOP, s->anim) && ModChar_IsSlotAnim(partner, MOD_SLOT_GLIDE, partner->charFlags.anim2)) {
            var_r7 = 1;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_GLIDING_ATOP_TURN, s->anim)
            && ModChar_IsSlotAnim(partner, MOD_SLOT_GLIDE_TURN, partner->charFlags.anim2)) {
            var_r7 = 2;
        }

        if ((MOVESTATE_1000000 & p->moveState) && (gPlayers[p->charFlags.partnerIndex].moveState & MOVESTATE_TAG_ACTION_CHARGED)) {
            var_r7 = 3;
        }
        if (var_r7 != 0) {
            Player *partner = &gPlayers[p->charFlags.partnerIndex];
            p->qWorldX = partner->qWorldX;
            p->qWorldY = partner->qWorldY;
            p->moveState |= (p->moveState & ~MOVESTATE_FACING_LEFT) | (partner->moveState & MOVESTATE_FACING_LEFT);
            if (var_r7 == 2) {
                p->charFlags.state1 = partner->charFlags.state1;
                s->variant = (u8)partner->charFlags.state1;
            }
            if (var_r7 == 3) {
                if (partner->moveState & MOVESTATE_FACING_LEFT) {
                    p->qWorldX -= Q(10);
                } else {
                    p->qWorldX += Q(10);
                }
            }
        }
    }
    p->charFlags.anim1 = (s16)(u16)p->charFlags.anim0;
}

void sub_801350C(Player *p)
{
    Sprite2 *s;
    s32 temp_r2_2;
    s32 temp_r3;
    s32 var_r0;
    u16 temp_r2;
    u16 temp_r7;
    u16 anim2;

    s = &p->spriteInfoBody->s;
    temp_r2 = p->charFlags.anim0;
    anim2 = p->charFlags.anim2;
    temp_r7 = p->charFlags.state1;
    if (p->charFlags.anim0 == 19 || p->charFlags.anim0 == 20) {
        if ((temp_r7 == 0) && (s->frameFlags & 0x4000) && (ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_A, anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_B, anim2))) {
            p->charFlags.state1 = 1;
            p->moveState |= 2;
            Player_8012FF0(p);
            return;
        }
        if ((s32)p->qSpeedAirY <= 0) {
            return;
        }
        if (temp_r7 != 1) {
            return;
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_A, anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_SPIN_JUMP_B, anim2)) {
            temp_r3 = p->moveState & MOVESTATE_GRAVITY_SWITCHED;
            if (temp_r3 != 0) {
                var_r0
                    = SA2_LABEL(sub_801E6D4)(I(p->qWorldY) - p->spriteOffsetY, I(p->qWorldX), p->layer, -8, NULL, SA2_LABEL(sub_801EE64));
            } else {
                var_r0
                    = SA2_LABEL(sub_801E6D4)(I(p->qWorldY) + p->spriteOffsetY, I(p->qWorldX), p->layer, +8, NULL, SA2_LABEL(sub_801EE64));
            }
            if (var_r0 <= 32) {
                p->charFlags.state1 = 2;
                return;
            }
        }
    } else if ((p->charFlags.anim0 == 0x15) && ((s32)p->qSpeedAirY > 0)) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2_2 = SA2_LABEL(sub_801E6D4)(I(p->qWorldY) - p->spriteOffsetY, I(p->qWorldX), p->layer, -8, NULL, SA2_LABEL(sub_801EE64));
        } else {
            temp_r2_2 = SA2_LABEL(sub_801E6D4)(I(p->qWorldY) + p->spriteOffsetY, I(p->qWorldX), p->layer, +8, NULL, SA2_LABEL(sub_801EE64));
        }
        if (ModChar_IsSlotAnim(p, MOD_SLOT_JUMP_TAG_ACTION, anim2) && (temp_r7 == 0)) {
            p->charFlags.state1 = 1;
            return;
        }
        if ((p->charFlags.state1 == 1) && ModChar_IsSlotAnim(p, MOD_SLOT_JUMP_TAG_ACTION, anim2) && (s->frameFlags & 0x4000)) {
            p->charFlags.state1 = 2;
            return;
        }
        if (temp_r2_2 <= 0x20) {
            if (!(p->moveState & MOVESTATE_TAG_ACTION_CHARGED)) {
                Player_ShowSlot(p, MOD_SLOT_LANDING_TAG_ACTION);
                p->charFlags.state1 = 0;
            }
        }
    }
}

void Player_AnimateAndDisplay(s16 playerId)
{
    Player *p;
    Sprite *s;
    s8 display;
    bool32 transform;
    SpriteTransform *tf;
    s16 camX, camY;
    s32 moveState;
    bool32 playerDead;

    p = &gPlayers[playerId];
    s = (Sprite *)&p->spriteInfoBody->s;
    tf = &p->spriteInfoBody->tf;
    camX = gCamera.x;
    camY = gCamera.y;
    transform = FALSE;
    s->x = I(p->qWorldX) - camX;
    s->y = I(p->qWorldY) - camY;
    tf->x = I(p->qWorldX) - camX;
    tf->y = I(p->qWorldY) - camY;
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        if (gStageData.playerIndex != playerId) {
            SPRITE_FLAG_SET(s, MOSAIC);
        } else {
            SPRITE_FLAG_CLEAR(s, MOSAIC);
        }
    }
    if (p->charFlags.someIndex == 3) {
        /* a linked player: the same slots as the states below (run, grinding, hanging_2, idle_3, run_2,
         * grinding_2, super_sonic_move_3) */
        s16 anim = p->charFlags.anim2;
        s16 superAnim;
        u16 superVariant;
        if (ModChar_IsSlotAnim(p, MOD_SLOT_RUN, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_NEUTRAL, anim)
            || ModChar_IsSlotAnim(p, MOD_SLOT_HANGING_2, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_IDLE_3, anim)
            || ModChar_IsSlotAnim(p, MOD_SLOT_RUN_2, anim) || ModChar_IsSlotAnim(p, MOD_SLOT_GRINDING_2, anim)) {
            transform = TRUE;
        } else if (ModChar_PlayerSlot(p, MOD_SLOT_SUPER_SONIC_MOVE_3, &superAnim, &superVariant) && (anim == superAnim)
                   && (p->charFlags.state1 == superVariant)) {
            transform = TRUE;
        }
    } else if ((p->charFlags.anim0 == 8) || (p->charFlags.anim0 == 0x6F) || (p->charFlags.anim0 == 0x8C) || (p->charFlags.anim0 == 0x8D)
               || (p->charFlags.anim0 == 0xFA) || (p->charFlags.anim0 == 0xB1) || (p->charFlags.anim0 == 0xB2)
               || (p->charFlags.anim0 == 0x111)) {
        transform = TRUE;
    }

    if (transform) {
        s32 qScaleX, qScaleY;
        tf->rotation = p->unk26 * 4;
        s->frameFlags &= ~(SPRITE_FLAG_MASK_X_FLIP | SPRITE_FLAG_MASK_Y_FLIP);
        SPRITE_FLAG_CLEAR(s, ROT_SCALE);
        s->frameFlags |= (playerId | SPRITE_FLAG_MASK_ROT_SCALE_ENABLE);
        if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
            tf->qScaleX = Q(-1);
        } else {
            tf->qScaleX = Q(+1);
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            tf->qScaleX = Q(0) - (u16)tf->qScaleX;
        }
        if (tf->qScaleX < Q(0)) {
            tf->x--;
        }
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            tf->qScaleY = Q(1);
            tf->rotation = (-(tf->rotation + DEG_TO_SIN(90)) - DEG_TO_SIN(90));
            tf->rotation = CLAMP_SIN_PERIOD(tf->rotation);
        } else {
            tf->qScaleY = Q(1);
        }
        qScaleX = Q_MUL(tf->qScaleX, p->unkA0);
        qScaleY = Q_MUL(tf->qScaleY, p->unkA2);
        tf->qScaleX = qScaleX;
        tf->qScaleY = qScaleY;
        SPRITE_FLAG_CLEAR(s, PRIORITY);
        if ((p->charFlags.anim0 != 0x6F) && (p->charFlags.anim0 != 0xB1) && (p->charFlags.anim0 != 0xB2)) {
            SPRITE_FLAG_SET_VALUE(s, PRIORITY, 1);
        }
        UpdateSpriteAnimation(s);
        /* borrowed hurt/attack boxes and poses follow the collision box (Step 3C2 item 7; nothing for the five) */
        SpriteStore_FollowCollision(p);
        TransformSprite(s, tf);
    } else {
        tf->rotation = 0;
        s->frameFlags &= ~(SPRITE_FLAG_MASK_ROT_SCALE | SPRITE_FLAG_MASK_ROT_SCALE_ENABLE);

        if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
            SPRITE_FLAG_SET(s, X_FLIP);
        } else {
            SPRITE_FLAG_CLEAR(s, X_FLIP);
            s->x++;
        }
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            SPRITE_FLAG_SET(s, Y_FLIP);
        } else {
            SPRITE_FLAG_CLEAR(s, Y_FLIP);
        }

        if (p->charFlags.anim0 == 0x67) {
            SPRITE_FLAG_CLEAR(s, PRIORITY);
        } else if (!ModChar_IsSlotAnim(p, MOD_SLOT_BARREL_HANG, p->charFlags.anim2)) {
            SPRITE_FLAG_CLEAR(s, PRIORITY);
            SPRITE_FLAG_SET_VALUE(s, PRIORITY, 1);
        }
        UpdateSpriteAnimation(s);
        SpriteStore_FollowCollision(p);
    }
    display = TRUE;
    playerDead = p->moveState & MOVESTATE_DEAD;
    moveState = p->moveState;
    if (!playerDead) {
        if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) || (gStageData.levelTimer != 0)) {
            if (moveState & MOVESTATE_4000000) {
                display = FALSE;
            } else {
                moveState = p->moveState;
                if (!(moveState & MOVESTATE_200)) {
                    if ((p->framesInvulnerable != 0) && (gStageData.timer & 2)) {
                        display = FALSE;
                    }

                    if (p->unk66 != 0) {
                        if ((p != &gPlayers[gStageData.playerIndex]) || (gStageData.timer & 2)) {
                            display = FALSE;
                        }
                    }
                }
                if (gStageData.unk4 == 5) {
                    display = TRUE;
                }
            }
        }
    }

    if (display) {
        DisplaySprite(s);
    }

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if ((((playerId == gStageData.playerIndex)) && (gStageData.zone != 8)) || ((gStageData.zone == 8) && (playerId == 0))) {
            Player_8019858(p);
        }
    }
}

void Player_RollingAnimateAndDisplayLimbs(s16 playerID)
{
    Player *p = &gPlayers[playerID];
    const ModCharDef *def;
    s16 camX, camY;
    u16 anim2;
    u16 state;
    u16 i;

    if (p->spriteInfoLimbs == NULL || p->limbCount == 0) {
        return; /* this character has no limb sprites */
    }
    def = ModChar_GetForPlayer(p);
    if (def == NULL || def->limbs == NULL) {
        return;
    }
    if (p->moveState & MOVESTATE_1000000) {
        return;
    }
    if (p->charFlags.unk2C_40) {
        p->charFlags.unk2C_40 = 0;
        return;
    }

    camX = gCamera.x;
    camY = gCamera.y;
    anim2 = p->charFlags.anim2;
    state = p->charFlags.state1;

    for (i = 0; i < p->limbCount && i < def->limbCount; i++) {
        const ModCharLimbDef *limb = &def->limbs[i];
        PlayerSpriteInfo *psi = &p->spriteInfoLimbs[i];
        Sprite *s = (Sprite *)&psi->s;
        SpriteTransform *tf = &psi->tf;
        bool32 visible = limb->showAlways;
        s16 offX, offY;

        if (limb->anim.anim < 0) {
            continue;
        }
        if (!visible && limb->showOn != NULL) {
            u32 c;
            for (c = 0; c < limb->showOnCount; c++) {
                if (ModChar_IsSlotAnim(p, limb->showOn[c].slot, anim2)
                    && (limb->showOn[c].state < 0 || (s32)state == (s32)limb->showOn[c].state)) {
                    visible = TRUE;
                    break;
                }
            }
        }
        if (!visible) {
            continue;
        }

        offX = limb->offsetX;
        offY = limb->offsetY;
        if (p->moveState & MOVESTATE_FACING_LEFT) {
            offX = (s16)-offX;
        }
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            offY = (s16)-offY;
        }

        tf->x = (s16)(I(p->qWorldX) - camX + offX);
        tf->y = (s16)(I(p->qWorldY) - camY + offY);
        s->animSpeed = (p->moveState & MOVESTATE_80) ? 8 : 0x10;

        if (limb->follow == MOD_LIMB_FOLLOW_FIXED && p->unkA0 == Q(1) && p->unkA2 == Q(1)) {
            tf->rotation = 0;
            SPRITE_FLAG_CLEAR(s, ROT_SCALE);
            s->frameFlags &= ~SPRITE_FLAG_MASK_ROT_SCALE_ENABLE;
            if (p->moveState & MOVESTATE_FACING_LEFT) {
                s->frameFlags |= SPRITE_FLAG_MASK_X_FLIP;
            } else {
                s->frameFlags &= ~SPRITE_FLAG_MASK_X_FLIP;
            }
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= SPRITE_FLAG_MASK_Y_FLIP;
            } else {
                s->frameFlags &= ~SPRITE_FLAG_MASK_Y_FLIP;
            }
            s->x = tf->x;
            s->y = tf->y;
            UpdateSpriteAnimation(s);
        } else {
            s32 qScaleX, qScaleY;
            u8 affineSlot = Player_LimbAffineSlot(playerID, i);

            if (limb->follow == MOD_LIMB_FOLLOW_GROUND_ANGLE) {
                u8 theta = p->unk26;
                p->unk14C.arr_u8[0] = theta;
                tf->rotation = theta * 4;
            } else if (limb->follow == MOD_LIMB_FOLLOW_VELOCITY) {
                u8 theta;
                s32 qSpeedAirX = p->qSpeedAirX;
                s32 qSpeedAirY = p->qSpeedAirY;
                if ((qSpeedAirX != 0) || (qSpeedAirY != 0)) {
                    theta = (u8)((ArcTan2(qSpeedAirX, qSpeedAirY) >> 8) + (DEG_TO_SIN(90) / 4));
                } else if (p->moveState & MOVESTATE_FACING_LEFT) {
                    theta = (u8)(DEG_TO_SIN(-90) / 4);
                } else {
                    theta = (u8)(DEG_TO_SIN(+90) / 4);
                }
                p->unk148.arr_u8[1] = theta;
                tf->rotation = theta * 4;
            } else {
                tf->rotation = 0;
            }

            SPRITE_FLAG_CLEAR(s, ROT_SCALE);
            s->frameFlags |= SPRITE_FLAG(ROT_SCALE, affineSlot) | SPRITE_FLAG_MASK_ROT_SCALE_ENABLE;

            if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
                tf->qScaleX = Q(-1);
            } else {
                tf->qScaleX = Q(+1);
            }

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                tf->qScaleX = -tf->qScaleX;
            }
            if (tf->qScaleX < Q(0)) {
                tf->x--;
            }
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                tf->qScaleY = Q(1);
                tf->rotation = (-(tf->rotation + DEG_TO_SIN(90)) - DEG_TO_SIN(90));
                tf->rotation = CLAMP_SIN_PERIOD(tf->rotation);
            } else {
                tf->qScaleY = Q(1);
            }
            qScaleX = Q_MUL(tf->qScaleX, p->unkA0);
            qScaleY = Q_MUL(tf->qScaleY, p->unkA2);
            tf->qScaleX = qScaleX;
            tf->qScaleY = qScaleY;
            UpdateSpriteAnimation(s);
            TransformSprite(s, tf);
        }

        if (!(p->moveState & MOVESTATE_DEAD)) {
            if (p->moveState & MOVESTATE_4000000) {
                continue;
            }
            if ((p->framesInvulnerable != 0) && (gStageData.timer & 2)) {
                continue;
            }
        }
        DisplaySprite(s);
    }
}

extern const s16 gUnknown_080CE6A8[4][2]; // TODO: const data order
void SetPlayerSpawnPosition(s32 levelIndex, s32 pid)
{
    Player *p;
    u8 warpId;

    p = &gPlayers[pid];
    warpId = gStageData.warpId;
    if (GAME_MODE_IS_SINGLE_PLAYER(CURRENT_GAME_MODE) || CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
        gStageData.respawnX = gRespawnPositions[levelIndex][warpId].x;
        gStageData.respawnY = gRespawnPositions[levelIndex][warpId].y;
    } else {
        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            gStageData.respawnX = gRespawnPositions[levelIndex][warpId].x;
            gStageData.respawnY = gRespawnPositions[levelIndex][warpId].y;
        } else {
            s16 sp00[4][2]; // TODO: const data order
            memcpy(sp00, gUnknown_080CE6A8, sizeof(sp00));
            if (gStageData.playerIndex == pid) {
                gStageData.respawnX = sp00[warpId][0];
                gStageData.respawnY = sp00[warpId][1];
            }
        }
    }
    gStageData.unk24 = 0;
    gStageData.unk20 = 0;
    p->qSpeedGround = 0;
    if ((CURRENT_GAME_MODE == GAME_MODE_CREDITS_DEMO) && (pid == 0)) {
        switch (levelIndex) {
            case 13:
            case 24:
            case 35:
            case 45:
            case 55:
                p->qSpeedGround = 0;
                break;
        }
    }
    p->qWorldX = -1;
    p->qWorldY = -1;
    p->spriteInfoBody = &gUnknown_03001B00[pid];
    if (pid >= 0 && pid < NUM_MULTI_PLAYER_CHARS) {
        free(sPlayerLimbs[pid]);
        sPlayerLimbs[pid] = NULL;
    }
    p->spriteInfoLimbs = NULL;
    p->limbCount = 0;
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK && pid >= 0 && pid < NUM_MULTI_PLAYER_CHARS) {
        const ModCharDef *def = ModChar_GetForPlayer(p);
        if (def != NULL && def->limbCount > 0 && def->limbs != NULL) {
            u32 count = def->limbCount;
            if (count > 0xFFFFu) {
                count = 0xFFFFu;
            }
            sPlayerLimbs[pid] = (PlayerSpriteInfo *)calloc(count, sizeof(PlayerSpriteInfo));
            if (sPlayerLimbs[pid] != NULL) {
                p->spriteInfoLimbs = sPlayerLimbs[pid];
                p->limbCount = (u16)count;
            }
        }
    }
}

void sub_8013F4C(Player *p)
{
    s32 var_r2;
    s32 *var_r1_2;
    void (*callback)(Player *);

    p->qWorldX = Q(gStageData.respawnX);
    p->qWorldY = Q(gStageData.respawnY);
    if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) && (gStageData.zone == 8)) {
        if (p == &gPlayers[PLAYER_1]) {
            callback = Player_800F22C;
        } else {
            callback = Player_800F7C0;
        }
        p->callback = callback;
    } else {
        p->callback = Player_800522C;
    }
    p->qSpeedAirX = 0;
    p->qSpeedAirY = 0;
    p->moveState = MOVESTATE_IGNORE_INPUT;
    if (((gStageData.currentLevel == LEVEL_INDEX(ZONE_2, ACT_CHAO_PLAYGROUND)) && (gStageData.warpId == 0))
        || ((gStageData.currentLevel == LEVEL_INDEX(ZONE_1, ACT_SONIC_FACTORY)) && (gStageData.warpId == 1))) {
        p->moveState |= MOVESTATE_FACING_LEFT;
    }

    Player_ResetBox(p); /* a player starts in its character's standing shape */
    p->layer = PLAYER_LAYER_BACK;
    p->unk88 = Q(9.5);
    p->unk8C = Q(7.5);
    p->unk90 = 8;
    p->unk94 = 0x40;
    p->charFlags.anim0 = 0;
    p->charFlags.anim1 = -1;
    p->charFlags.anim2 = -1;
    p->charFlags.state1 = -1;
    p->timeSinceTagActionDelay = 0;
    p->timeSinceTagActionCharge = 0;
    p->unk44 = 0;
    p->Spindash_Velocity = 0;
    p->unk48 = 0;
    p->framesInvulnerable = 0;
    p->framesInvincible = 0;
    p->unk4E = 0;
    p->idleAndCamCounter = TIME(0, 6);
    p->unk54 = 0;
    p->unk58 = 0x3C;
    p->unk59 = 0xA;
    p->unk56 = 0xE;
    p->unk57 = 0x3C;
    p->boostEffectCounter = 0;
    p->timerSpeedup = 0;
    p->unk5A = 0;
    p->unk5B = 0;
    p->unk5C = 0;
    p->unkA0 = 0x100;
    p->unkA2 = 0x100;

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        sub_8014258(p);
    }

    memset(p->unk78, 0, sizeof(p->unk78));
    p->unk78[0] = 0x7F;
}

void sub_801409C(Player *p)
{
    Player *temp_r5;
    s16 temp_r0;
    s16 temp_r0_2;
    s16 temp_r0_3;
    s16 temp_r0_4;
    s16 temp_r0_5;
    s16 temp_r0_6;
    u16 temp_r1;
    u16 temp_r1_2;
    u16 temp_r1_3;
    u16 temp_r1_4;

    temp_r5 = GET_SP_PLAYER_V1(PLAYER_2);
    if ((p->charFlags.anim1 == 0xCB) && (p->charFlags.anim0 != 0xCB)) {
        Player_StopSong(p, SE_532);
    }
    if ((p->charFlags.anim1 == 0x5C) && ((p->charFlags.anim0 != 0x5C) || (temp_r5->charFlags.anim0 == 0xD0))) {
        Player_StopSong(p, SE_TAILS__FLYING);
    }
    temp_r1 = (u16)p->charFlags.anim1;
    if (((u32)(u16)(temp_r1 - 0xCE) <= 1U) || (temp_r0 = (s16)temp_r1, (temp_r0 == 0xD1)) || (temp_r0 == 0xD2) || (temp_r0 == 0xD5)
        || (temp_r0 == 0xD4)) {
        temp_r1_2 = (u16)p->charFlags.anim0;
        if ((u32)(u16)(temp_r1_2 - 0xCE) > 1U) {
            temp_r0_2 = (s16)temp_r1_2;
            if (temp_r0_2 != 0xD1) {
                if ((temp_r0_2 != 0xD2) && (temp_r0_2 != 0xD5) && (temp_r0_2 != 0xD4)) {
                    Player_StopEvent(p, MOD_SND_FLY, SE_TAILS__FLYING);
                }
            }
        }
    }
    temp_r0_3 = p->charFlags.anim1;
    if ((temp_r0_3 == 0x6F) || (temp_r0_3 == 0xB1) || (temp_r0_3 == 0xB2)) {
        temp_r0_4 = p->charFlags.anim0;
        if ((temp_r0_4 != 0x6F) && (temp_r0_4 != 0xB1) && (temp_r0_4 != 0xB2)) {
            Player_StopSong(p, SE_GRINDING);
        }
    }
    temp_r1_3 = (u16)p->charFlags.anim1;
    if (((u32)(u16)(p->charFlags.anim1 - 0xD6) <= 1U) || (temp_r0_5 = (s16)p->charFlags.anim1, (temp_r0_5 == 0xD9))
        || (temp_r0_5 == 0xDA)) {
        temp_r1_4 = (u16)p->charFlags.anim0;
        if (temp_r1_4 != 0xD6 && temp_r1_4 != 0xD7) {
            temp_r0_6 = (s16)temp_r1_4;
            if (temp_r0_6 != 0xD9) {
                if (temp_r0_6 != 0xDA) {
                    Player_StopSong(p, SE_538);
                }
            }
        }
    }
    if (((u32)(u16)((u16)p->charFlags.anim1 - 0xBC) <= 1U) && ((u32)(u16)((u16)p->charFlags.anim0 - 0xBC) > 1U)) {
        Player_StopEvent(p, MOD_SND_FLY, SE_CREAM__FLYING);
    }
    if ((p->charFlags.anim1 == 0xF7) && (p->charFlags.anim0 != 0xF7)) {
        Player_StopSong(p, SE_529);
    }
}


// TODO: const data order
const s16 gUnknown_080CE6A8[4][2] = {
    { 0x14A, 0x351 },
    { 0x640, 0x411 },
    { 0x0F0, 0x261 },
    { 0x4B8, 0x141 },
};

void sub_8014230(Player *p, Sprite2 *s)
{
    s32 speed;

    speed = p->qSpeedGround;
    speed = (speed >> 5) + (speed >> 6);
    speed = ABS(speed);
    if (speed >= 8) {
        if (speed > SPRITE_ANIM_SPEED(8)) {
            speed = SPRITE_ANIM_SPEED(8);
        }
    } else {
        speed = 8;
    }
    s->animSpeed = speed;
}

void sub_8014258(Player *p)
{
    u16 rings = gStageData.rings;

    if (p->unkC & 1) {
        if (rings > 149) {
            p->charFlags.ringSpeedFactor = RSF_4;
        } else if (rings > 99) {
            p->charFlags.ringSpeedFactor = RSF_3;
        } else if (rings > 49) {
            p->charFlags.ringSpeedFactor = RSF_2;
        } else if (rings > 10) {
            p->charFlags.ringSpeedFactor = RSF_1;
        } else {
            p->charFlags.ringSpeedFactor = RSF_0;
        }
    } else {
        p->charFlags.ringSpeedFactor = 0;
    }
}

void sub_80142CC(Player *p)
{
    u8 ringSpeedFactor = p->charFlags.ringSpeedFactor;

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if ((p->charFlags.boostIsActive) && (p->unkC & 1) && !(MOVESTATE_TAG_ACTION_CHARGED & p->moveState)) {
            p->unk8C = Q(10);
            p->unk88 = Q(12);
        } else if (p->moveState & MOVESTATE_2) {
            p->unk8C = Q(10);
            p->unk88 = Q(12);
        } else {
            p->unk8C = Q(7.5);
            p->unk88 = Q(9.5);
        }

        p->unk90 = gUnknown_080CECB2[ringSpeedFactor][0];
        p->unk94 = gUnknown_080CECB2[ringSpeedFactor][1];

        if (p->timerSpeedup != 0) {
            p->unk90 *= 2;
            p->unk94 *= 2;
        } else if ((CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) && (p->timerSlowItem != 0)) {
            p->unk8C >>= 2;
            p->unk88 >>= 2;
            p->unk90 >>= 1;
            p->unk94 >>= 1;
        }
    } else {
        p->unk8C = Q(7.5);
        p->unk88 = Q(9.5);
        p->unk90 = 0xC;
        p->unk94 = 0x40;
    }
    ModChar_ApplyPhysics(p);
    ModLoader_ApplySpeedPatch(p);
}

void sub_80143E0(Player *p)
{
    if (p->unkC & 1) {
        if (p->charFlags.boostIsActive) {
            if (!(p->moveState & MOVESTATE_IN_AIR)) {
                p->boostEffectCounter = gUnknown_080CECC6[p->charFlags.ringSpeedFactor];
                if (ABS(p->qSpeedGround) < Q(4.75)) {
                    Player_BoostModeDisengage(p);
                }
            }
        } else if (!(p->moveState & MOVESTATE_IN_AIR)) {
            if (ABS(p->qSpeedGround) >= p->unk8C) {
                s16 boostEffectCounter = p->boostEffectCounter;
                s16 newCounter = gUnknown_080CECC6[p->charFlags.ringSpeedFactor];
                if (boostEffectCounter >= newCounter) {
                    Player_BoostModeEngage(p);

                    if (p->charFlags.someIndex == 1) {
                        gCamera.SA2_LABEL(qUnk8) = Q(4);
                        Player_PlaySong(p, SE_CHAR_BOOST);
                    }
                }
            } else {
                p->boostEffectCounter = 0;
            }
        } else {
        block_14:
            p->boostEffectCounter = 0;
        }
    }
}

void sub_80144B4(Player *p)
{
    s32 qSpeedGround = ABS(p->qSpeedGround);

    if (qSpeedGround <= Q(1.25)) {
        p->charFlags.state0_subCount = 0;
    } else if (qSpeedGround <= Q(2.5)) {
        p->charFlags.state0_subCount = 1;
    } else if (qSpeedGround <= Q(4)) {
        p->charFlags.state0_subCount = 2;
    } else if ((qSpeedGround <= Q(7)) || (p->moveState & MOVESTATE_TAG_ACTION_CHARGED)) {
        p->charFlags.state0_subCount = 3;
    } else if (qSpeedGround <= Q(9)) {
        p->charFlags.state0_subCount = 4;
    } else {
        p->charFlags.state0_subCount = 5;
    }
}

void Player_8014550(Player *p)
{
    u16 rings;

    if (!(gStageData.unk4 == 5 || gStageData.unk4 == 6) && ((p->framesInvulnerable <= 0)) && (p->framesInvincible <= 0)) {
        if (!ModEvent_PlayerHurt(p)) {
            return; /* a mod cancelled the hit */
        }
        if (p->moveState & MOVESTATE_GRINDING) {
            p->layer = PLAYER_LAYER_BACK;
            Player_StopSong(p, SE_GRINDING);
            p->moveState &= ~MOVESTATE_GRINDING;
        }

        p->qCamOffsetY = 0;

        if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
            Player_BoostModeDisengage(p);

            if ((p->charFlags.someIndex != 2) && (gStageData.act != ACT_SPECIAL && gStageData.act != ACT_OVERWORLD)
                && (gStageData.act != ACT_BONUS_CAPSULE) && (gStageData.act != ACT_BONUS_ENEMIES)) {
                if (0x30 & p->unk13C) {
                    p->unk13C &= 0xCF;
                } else if (gStageData.rings == 0) {
                    Player_EnterStateNow(p, "shared.death");
                    return;
                } else if (p->charFlags.someIndex == 1) {
                    rings = gStageData.rings;
                    gStageData.rings = 0;
                    sub_802AE64(p, rings);
                    ModEvent_RingLoss(p, rings);
                    if ((GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) && (p->charFlags.someIndex == 1)) {
                        sub_80274AC(rings, gStageData.rings);
                    }
                }
            }
        }

        p->moveState &= ~MOVESTATE_COLLIDING_ENT;
        p->sprColliding = NULL;
        ModPlayerState_Enter(p, "shared.hurt_knockback");
        p->framesInvulnerable = 120;
    }
}

void sub_8014670(Player *p)
{
    if (gStageData.unk4 == 3) {
        if (p->charFlags.anim0 != 0x66) {
            if (p->framesInvulnerable > 0) {
                p->framesInvulnerable--;
            }
        }

        if (p->framesInvincible > 0) {
            if (--p->framesInvincible == 0) {
                p->unk13C &= 0xBF;
            }
        }

        if (p->timerSpeedup > 0) {
            p->timerSpeedup--;
        }

        if (p->timerSlowItem > 0) {
            p->timerSlowItem--;
        }

        if (p->unk62 > 0) {
            p->unk62--;
        }

        if (p->unk66 > 0) {
            p->unk66--;
        }
    }
}

void sub_8014710(Player *arg0)
{
    u8 temp_r0;

    if (arg0->charFlags.someIndex == 1) {
        bool32 var_r5 = FALSE;
        // asm("mov r5, #0" : "=r"(var_r5));

        if ((gStageData.unk4 == 3) && !(arg0->unkC & 0x40000) && !(arg0->moveState & MOVESTATE_DEAD)) {
            if ((arg0->unk57 == 0) || (--arg0->unk57 == 0)) {
                if (arg0->unk56 == 0) {
                    var_r5 = TRUE;
                    goto yeet;
                } else {
                    arg0->unk56 -= 1;
                    arg0->unk57 = 120;
                    sub_801782C(arg0, arg0->unk56);
                }
            }

            if (var_r5) {
            yeet:
                asm("" ::"r"(var_r5));
                Player_PlaySong(arg0, SE_157);
                Player_HitWithoutRings(arg0);
            }
        }
    }
}

void Player_801479C(Player *p)
{
    u8 *pUnk26;
    u8 unk26;
    s32 unk88;
    u8 temp_r3_2;
    s32 *pUnk88 = &p->unk88;
    s32 qSpeed;

    if (p->qSpeedGround > (s16)p->unk88) {
        p->qSpeedGround = +p->unk88;
    } else if (p->qSpeedGround < -(s16)p->unk88) {
        p->qSpeedGround = -p->unk88;
    }

    qSpeed = p->qSpeedGround;
    pUnk26 = &p->unk26;

    p->qSpeedAirX = Q_MUL(COS_24_8((unk26 = *pUnk26) * 4), qSpeed);

    if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->qSpeedAirY = 0;
    }

    p->qSpeedAirY += Q_MUL(SIN_24_8(unk26 * 4), qSpeed);
}

s16 sub_801480C(Player *p)
{
    u32 temp_r1;
    u8 temp_r6;
    u8 var_r5;
    void (*callback)(Player *);

    var_r5 = p->unk26;
    if (p->keyInput2 & gStageData.buttonConfig.jump) {
        temp_r6 = sub_8031BAC(p);
        if (temp_r6 != 2) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r5 = ((u32)(0 - ((var_r5 + 0x40) << 0x18)) >> 0x18);
                var_r5 = var_r5 - 0x40;
            }
            if (sub_8012E54((u8)(var_r5 + 0x80), p) > 3) {
                if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
                        if (temp_r6 != 0) {
                            p->qWorldY -= Q(2);
                        }
                        ModPlayerState_Enter(p, "tag.hold_jump");
                    } else {
                        temp_r1 = p->unkC;
                        if (0x40 & temp_r1) {
                            if (temp_r6 != 0) {
                                p->qWorldY -= Q(2);
                            }
                            ModPlayerState_Enter(p, "shared.jump");
                        } else if (((temp_r1 & 6) == 4) && (DPAD_DOWN & p->keyInput)) {
                            ModPlayerState_Enter(p, "amy.leap");
                        } else {
                            if (temp_r6 != 0) {
                                p->qWorldY -= Q(2);
                            }
                            ModPlayerState_Enter(p, "shared.jump_no_spin");
                        }
                    }
                } else {
                    if (temp_r6 != 0) {
                        p->qWorldY -= Q(2);
                    }
                    ModPlayerState_Enter(p, "shared.jump");
                }

                if (MOVESTATE_COLLIDING_ENT & p->moveState) {
                    p->moveState &= ~MOVESTATE_COLLIDING_ENT;
                    p->sprColliding = NULL;
                }
                return TRUE;
            }
        }
    }

    return FALSE;
}

void sub_8014940(Player *p)
{
    s32 forMatching;
    s32 temp_r5;
    s32 temp_r6;
    s16 qSpeed;


    ModChar_ApplyAirAccel(p, &forMatching);
    temp_r5 = forMatching;

    temp_r6 = p->unk8C;
    if (p->charFlags.anim0 != 0x66) {
        if (!(MOVESTATE_8 & p->moveState)) {
            qSpeed = p->qSpeedAirX;
            if (DPAD_LEFT & p->keyInput) {
                if (!(MOVESTATE_2000 & p->moveState)) {
                    p->moveState |= MOVESTATE_FACING_LEFT;
                }

                qSpeed -= temp_r5;
                if (qSpeed < -temp_r6) {
                    qSpeed += temp_r5;
                    if (qSpeed > -temp_r6) {
                        qSpeed = -temp_r6;
                    }
                }
            } else if (DPAD_RIGHT & p->keyInput) {
                if (!(MOVESTATE_2000 & p->moveState)) {
                    p->moveState &= ~MOVESTATE_FACING_LEFT;
                }
                qSpeed += temp_r5;
                if (qSpeed > temp_r6) {
                    qSpeed -= temp_r5;
                    if (qSpeed < temp_r6) {
                        qSpeed = temp_r6;
                    }
                }
            }
            p->qSpeedAirX = (s16)qSpeed;
        }
    }
}

PlayerPhysEvent PlayerPhys_CollideAir(Player *p)
{
    s16 temp_r0;
    s16 temp_r2;
    u8 var_r1;

    temp_r2 = (u16)p->qSpeedAirY;
    var_r1 = (p->moveState & MOVESTATE_GRAVITY_SWITCHED) ? 0x80 : 0;
    temp_r0 = p->qSpeedAirX;
    if ((temp_r0 != 0) || (temp_r2 != 0)) {
        var_r1 = ArcTan2(temp_r0, (s16)temp_r2) >> 0x8;
    }
    var_r1 = ((var_r1 - 0x20) & ~0x3F);
    switch (var_r1 >> 6) {
        case 0:
            return PlayerPhys_AirDown(p);
        case 2:
            return PlayerPhys_AirUp(p);
        case 1:
            return PlayerPhys_AirLeft(p);
        case 3:
            return PlayerPhys_AirRight(p);
    }
    return PLAYER_PHYS_EV_NONE;
}

void Player_80149E4(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_CollideAir(p)); }

bool16 sub_8014A60(Player *p)
{
    if ((DPAD_ANY & p->keyInput) == DPAD_DOWN) {
        if ((p->qSpeedGround == 0) && !((p->unk26 + 0x20) & 0xC0) && !(p->moveState & (MOVESTATE_GRINDING | MOVESTATE_JUMPING))) {
            ModPlayerState_Enter(p, "shared.crouch");
            return TRUE;
        }

        if (p->qSpeedGround <= -Q(0.5) || p->qSpeedGround >= +Q(0.5)) {
            if (!((MOVESTATE_GRINDING | MOVESTATE_JUMPING) & p->moveState) && ((p->unkC & 6) == 2)
                && !(p->moveState & MOVESTATE_TAG_ACTION_CHARGED)) {
                ModPlayerState_Enter(p, "shared.spin_roll");
                Player_PlayEvent(p, MOD_SND_SPIN, SE_SPIN_ATTACK);

                return TRUE;
            }
        }
    }

    return FALSE;
}


s16 sub_8014BC4(Player *p)
{
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        return FALSE;
    }
    if (gStageData.currentLevel == 1) {
        return FALSE;
    }
    if (gStageData.currentLevel == 11) {
        return FALSE;
    }

    if (p->keyInput & gStageData.buttonConfig.trick) {
        if (MOVESTATE_TAG_ACTION_CHARGED & p->moveState) {
            return TRUE;
        }

        if (p->timeSinceTagActionDelay < TAG_ACTION_DELAY) {
            p->timeSinceTagActionDelay++;
        } else {
            if (!(p->moveState & MOVESTATE_TAG_ACTION_CHARGING)) {
                Player_PlayEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
            }
            p->moveState |= MOVESTATE_TAG_ACTION_CHARGING;

            if (p->timeSinceTagActionCharge == TAG_ACTION_CHARGING_TIME) {
                Player_BoostModeDisengage(p);
                ModTagEffect_Advance(p);

                if ((p->moveState & (MOVESTATE_COLLIDING_ENT | MOVESTATE_IN_AIR)) == MOVESTATE_IN_AIR) {
                    ModPlayerState_Enter(p, "tag.jump_hold");
                } else {
                    ModPlayerState_Enter(p, "tag.hold_walk");
                }

                Player_StopEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
                Player_PlayEvent(p, MOD_SND_TAG_CHARGED, SE_TAG_ACTION_CHARGED);
                p->moveState &= ~(MOVESTATE_TAG_ACTION_CHARGING | MOVESTATE_8 | MOVESTATE_2);
                p->moveState |= MOVESTATE_TAG_ACTION_CHARGED;
                p->timeSinceTagActionCharge = 0;
                return TRUE;
            }
        }
    } else {
        if ((p->unkC & 0x800000) && (p->charFlags.unk2C_04) && (p->timeSinceTagActionDelay != 0)
            && (p->timeSinceTagActionDelay < TAG_ACTION_DELAY)) {
            p->charFlags.unk2C_04 = 0;
            p->timeSinceTagActionDelay = 0;
            sub_800C3AC(p);
        } else {
            p->timeSinceTagActionDelay = 0;

            if (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) {
                Player *partner = GET_SP_PLAYER_V1(PLAYER_2);
                Player_InvokeTagAction(p);
                partner->moveState &= ~(MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_1000000);
                p->moveState &= ~(MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_1000000);
                ModTagEffect_Clear(p);
                Player_StopEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
            } else {
                if (p->timeSinceTagActionCharge != 0) {
                    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
                }
                ModTagEffect_Advance(p);
                p->moveState &= ~MOVESTATE_TAG_ACTION_CHARGING;
            }
            p->timeSinceTagActionCharge = 0;
        }
    }

    return FALSE;
}

bool16 sub_8014D70(Player *p)
{
    Player *partner;

    if ((p->moveState & MOVESTATE_TAG_ACTION_CHARGED) && ((p->unk26 + 0x20) & 0xC0)) {
        switch ((u32)p->charFlags.anim0) {
            case 8:
            case 9:
                p->charFlags.anim0 = 8;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case 18:
                p->charFlags.anim0 = 16;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case 0:
            case 3:
            case 14:
                p->charFlags.anim0 = 0;
                ModPlayerState_Enter(p, "shared.ground");
                break;
            case 21:
                if (p->unkC & 0x40) {
                    p->charFlags.anim0 = 20;
                } else {
                    p->charFlags.anim0 = 108;
                }

                ModPlayerState_Enter(p, "shared.airborne_keep_anim");
                break;
        }
        partner = GET_SP_PLAYER_V1(PLAYER_2);
        partner->moveState &= ~(MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_1000000);
        p->moveState &= ~(MOVESTATE_TAG_ACTION_CHARGED | MOVESTATE_1000000);
    }

    return 0;
}

void sub_8014E70(Player *p)
{
    s32 temp_r1;
    s32 temp_r2;
    s32 var_r0;
    s32 var_r8;
    s8 var_r2;
    u8 var_r4;
    s16 i;

    var_r8 = 0;
    for (i = 0; i < 2; i++) {
        var_r2 = 0x40;
        if (p->qSpeedGround != 0) {
            if (p->qSpeedGround > 0) {
                var_r2 = 0xC0;
            }
        } else if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
            var_r2 = -0x40;
        }

        if (i != 0) {
            if (ABS(p->qSpeedGround) <= Q(3)) {
                var_r2 += 0x80;
            } else {
                continue;
            }
        }

        var_r4 = p->unk26;
        var_r4 += var_r2;
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r4 += 0x40;
            var_r4 = ((-(var_r4 << 0x18)) >> 0x18);
            var_r4 -= 0x40;
        }
        temp_r2 = Q(sub_8011BFC(var_r4, p));

        if (temp_r2 <= 0) {
            var_r8 = 1;
            temp_r1 = (s32)((var_r4 + 0x20) & 0xC0) >> 6;
            switch (temp_r1) {
                case 0:
                    p->qWorldY += temp_r2;
                    p->unk26 = (u8)temp_r1;
                    if (i == 0) {
                        p->qSpeedAirY = 0;
                        p->qSpeedGround = 0;
                    }
                    break;
                case 1:
                    var_r0 = p->qWorldX - temp_r2;
                    goto block_28;
                case 2:
                    p->qWorldY -= temp_r2;
                    p->unk26 = 0;
                    if (i == 0) {
                        p->qSpeedAirY = 0;
                        p->qSpeedAirX = 0;
                        p->qSpeedGround = 0;
                    }
                    p->moveState |= MOVESTATE_IN_AIR;
                    break;
                case 3:
                    var_r0 = p->qWorldX + temp_r2;
                block_28:
                    p->qWorldX = var_r0;
                    if (i == 0) {
                        if (!(MOVESTATE_TAG_ACTION_CHARGED & p->moveState)) {
                            p->moveState |= MOVESTATE_40;
                        }
                        p->qSpeedAirX = 0;
                        p->qSpeedGround = 0;
                    }
                    break;
            }
        }
    }

    if (var_r8 != 0) {
        p->unk99 = 0;
        p->unk9A = 0;
    }
}

void sub_8014FA4(Player *p)
{
    u8 sp00[2];
    s32 temp_r0;
    s32 temp_r2;
    s32 var_r0;
    s32 var_r2;
    struct _anonymous *temp_r4;
    u8 temp_r7;
    u8 *temp_r0_2;
    u8 *temp_r6;
    s32 qSpeedGround;
    s32 qSpeedX;
    s32 qSpeedY;

    var_r2 = 0x40;
    if (!(p->moveState & 1)) {
        var_r2 = 0xC0;
    }
    temp_r7 = p->unk26 + var_r2;
    sp00[0] = p->charFlags.unk28;
    sp00[1] = p->charFlags.unk29;
    temp_r2 = Q(sub_8011BFC(temp_r7, p));
    p->charFlags.unk28 = sp00[0];
    p->charFlags.unk29 = sp00[1];
    if (temp_r2 <= 0) {
        temp_r0 = (s32)((temp_r7 + 0x20) & 0xC0) >> 6;
        switch (temp_r0) {
            case 0:
                p->qWorldY += temp_r2;
                qSpeedY = p->qSpeedAirY;
                p->qSpeedAirY = -qSpeedY;
                break;
            case 1:
                p->qWorldX -= temp_r2;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
            case 2:
                p->qWorldY -= temp_r2;
                qSpeedY = p->qSpeedAirY;
                p->qSpeedAirY = -qSpeedY;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
            case 3:
                p->qWorldX += temp_r2;
                qSpeedX = p->qSpeedAirX;
                p->qSpeedAirX = -qSpeedX;
                break;
        }
        qSpeedGround = p->qSpeedGround;
        p->qSpeedGround = -qSpeedGround;
        p->unk99 = 0;
        p->unk9A = 0;
    }
}

s16 sub_8015064(Player *p)
{
    s16 result;
    s32 qWorldX;
    s32 qWorldY;
    s32 camUnk10, camUnk14;
    s32 prevX, prevY;
    struct Camera *cam = &gCamera;

    qWorldX = p->qWorldX;
    qWorldY = p->qWorldY;
    result = 0;

    if (p->moveState & MOVESTATE_DEAD) {
        return TRUE;
    }

    if ((sub_8016FA8(p) << 0x10) != 0) {
        p->moveState |= MOVESTATE_DEAD;
        if (p->moveState & MOVESTATE_80) {
            p->qSpeedAirY = -0x2A0;
        } else {
            p->qSpeedAirY = -0x4E0;
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            qWorldY = Q(cam->minY);
        } else {
            qWorldY = Q(cam->maxY) - 1;
        }
        Player_EnterStateNow(p, "shared.death");
        result = 1;
    }

    camUnk10 = cam->minY;
    camUnk14 = cam->maxY;
    prevX = qWorldX;
    prevY = qWorldY;

    qWorldX = CLAMP_32(qWorldX, Q(cam->minX + 12), Q(cam->maxX) - Q(11) - 1);
    qWorldY = CLAMP_32(qWorldY, Q(camUnk10), Q(camUnk14) - 1);

    if (qWorldX != prevX) {
        p->qSpeedAirX = 0;
        p->qSpeedGround = 0;
    }
    if (qWorldY != prevY) {
        p->qSpeedAirY = 0;
        p->qSpeedGround = 0;
    }
    p->qWorldX = qWorldX;
    p->qWorldY = qWorldY;

    return result;
}

void sub_8015144(Player *p)
{
    s32 sinValue;
    s32 var_r0;
    s32 qSpeed;


    var_r0 = (p->unk26 + 0x60) & 0xFF;
    if (var_r0 < (u8)-0x40) {
        if (!(p->moveState & 2)) {
            qSpeed = (SIN_24_8(p->unk26 * 4) * 3) >> 5;
            qSpeed = ModChar_ScaleSlopeFactor(p, qSpeed);
            if (p->qSpeedGround != 0) {
                p->qSpeedGround += qSpeed;
            }
        } else {
            if (p->qSpeedGround != 0) {
                sinValue = SIN_24_8(p->unk26 * 4) * 60;
                qSpeed = I(sinValue);

                if (p->qSpeedGround > 0) {
                    if (qSpeed <= 0) {
                        qSpeed = I(sinValue) >> 2;
                    }
                } else if (qSpeed >= 0) {
                    qSpeed = I(sinValue) >> 2;
                }

                qSpeed = ModChar_ScaleSlopeFactor(p, qSpeed);
                p->qSpeedGround += qSpeed;
            }
        }
    }
}

void sub_80151C4(Player *p)
{
    p->qSpeedGround += ((SIN_24_8(p->unk26 * 4) * 5) >> 5);

    if (DPAD_LEFT & p->keyInput) {
        if (p->qSpeedGround < 0 || p->qSpeedGround > Q(1)) {
            p->qSpeedGround -= Q(8. / 256.);
        }
    } else if (DPAD_RIGHT & p->keyInput) {
        if ((p->qSpeedGround + Q(1)) < Q(0) || (p->qSpeedGround + Q(1)) > Q(1)) {
            p->qSpeedGround += Q(8. / 256.);
        }
    }
}

void sub_8015228(Player *p)
{
    u8 sp8, sp9;
    s16 var_r0;
    s32 worldX;
    s32 worldY;
    s32 var_r0_2;
    s32 var_sl;
    s8 *temp_r4;
    s8 *temp_r4_2;
    s8 *temp_r7;
    u8 worldX_2;
    u8 temp_r4_3;
    u8 *temp_r3;
    u8 *var_r4;
    void (*var_r1)(Player *);

    worldX = I(p->qWorldX);
    worldY = I(p->qWorldY);
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        return;
    }

    if (ABS(p->qSpeedGround) >= Q(0.5)) {
        return;
    }

    if (SA2_LABEL(sub_801E4E4)(worldY + p->spriteOffsetY, worldX, p->layer, 8, NULL, SA2_LABEL(sub_801EE64)) < 9) {
        return;
    }
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        {
            s32 y = worldY - p->spriteOffsetY;
            s32 v = worldX - 2;
            var_sl = SA2_LABEL(sub_801E4E4)(y, v - p->spriteOffsetX, p->layer, -8, &sp8, SA2_LABEL(sub_801EE64));
        }
        {
            s32 y = worldY - p->spriteOffsetY;
            s32 v = worldX + 2;
            var_r0_2 = SA2_LABEL(sub_801E4E4)(y, v + p->spriteOffsetX, p->layer, -8, &sp9, SA2_LABEL(sub_801EE64));
        }
    } else {
        {
            s32 y = worldY + p->spriteOffsetY;
            s32 v = worldX - 2;
            var_sl = SA2_LABEL(sub_801E4E4)(y, v - p->spriteOffsetX, p->layer, 8, &sp8, SA2_LABEL(sub_801EE64));
        }
        {
            s32 y = worldY + p->spriteOffsetY;
            s32 v = worldX + 2;
            var_r0_2 = SA2_LABEL(sub_801E4E4)(y, v + p->spriteOffsetX, p->layer, 8, &sp9, SA2_LABEL(sub_801EE64));
        }
    }
    if ((var_sl > 8) && (var_r0_2 == 0) && ((sp9 == 0xFF) || (sp9 == 1) || (sp9 == 0x7F) || (sp9 == 0x81))) {
        if (p->moveState & 1) {
            ModPlayerState_Enter(p, "shared.edge_balance_forward");
        } else {
            ModPlayerState_Enter(p, "shared.edge_balance_backward");
        }
    } else if ((var_sl == 0) && (var_r0_2 > 8) && ((sp8 == 0xFF) || (sp8 == 1) || (sp8 == 0x7F) || (sp8 == 0x81))) {
        if (p->moveState & 1) {
            ModPlayerState_Enter(p, "shared.edge_balance_backward");
        } else {
            ModPlayerState_Enter(p, "shared.edge_balance_forward");
        }
    }
}

void sub_80153BC(Player *p)
{
    u16 param2;
    s32 var_r5;
    s8 *temp_r1_3;
    u32 temp_r1;
    u32 temp_r1_2;

    var_r5 = 0;
    if ((IsInWater(I(p->qWorldX), I(p->qWorldY), (s16 *)&param2) << 0x10) != 0) {
        if (!(p->moveState & MOVESTATE_80)) {
            var_r5 = 1;
            p->qSpeedAirX >>= 2;
            p->qSpeedAirY >>= 2;
        }
        p->moveState |= MOVESTATE_80;
    } else {
        if (MOVESTATE_80 & p->moveState) {
            var_r5 = 1;
        }
        p->moveState &= ~MOVESTATE_80;
        p->unk56 = 0xE;
        p->unk57 = 0x78;
    }
    if ((var_r5 != 0) && (gStageData.unk4 == 3) && !(p->moveState & MOVESTATE_DEAD)) {
        sub_80172F0(p, param2);
        Player_PlaySong(p, SE_156);
    }
    sub_8014710(p);
}

s32 sub_8015460(Player *p)
{
    s16 sp00;
    s32 temp_r1;
    s32 var_r5;
    u16 temp_r1_2;
    u16 var_r0;
    u16 var_r0_2;
    u32 temp_r1_3;
    u32 temp_r1_4;

    var_r5 = 0;
    IsInWater(I(p->qWorldX), I(p->qWorldY) + p->spriteOffsetY, &sp00);
    if ((p->qWorldY > Q(sp00)) || (p->qSpeedAirY > 0)) {
        p->qSpeedAirY -= Q(16. / 256.);
    } else {
        p->qWorldY = Q(sp00);
        p->qSpeedAirY = 0;
    }

    if (DPAD_RIGHT & p->keyInput) {
        if (p->moveState & MOVESTATE_FACING_LEFT) {
            p->moveState &= ~MOVESTATE_FACING_LEFT;
            var_r0 = 0;
            p->qSpeedAirX = var_r0;
            var_r5 = 3;
        } else if (p->qSpeedAirX < +Q(1)) {
            p->qSpeedAirX += 8;
            var_r5 = 1;
        } else {
            var_r5 = 1;
        }
    } else if (DPAD_LEFT & p->keyInput) {
        if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
            p->moveState |= MOVESTATE_FACING_LEFT;
            p->qSpeedAirX = 0;
            var_r5 = 3;
        } else {
            if (p->qSpeedAirX > -Q(1)) {
                p->qSpeedAirX -= Q(8. / 256.);
            }

            var_r5 = 1;
        }
    } else if (DPAD_UP & p->keyInput) {
        p->qSpeedAirX >>= 1;
        if (p->qSpeedAirY != 0) {
            p->qSpeedAirY -= Q(32. / 256.);
        }
        var_r5 = 2;
    } else if (DPAD_DOWN & p->keyInput) {
        var_r5 = 4;
    } else {
        p->qSpeedAirX >>= 1;
    }

    Player_80149E4(p);
    p->moveState &= ~MOVESTATE_40;
    return var_r5;
}

bool32 sub_8015568(Player *p)
{
    const char *mv;

    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        return 0;
    }
    /* original: (s32)((p->unk26 + 0x40) << 0x18) <= 0, i.e. no ground attack on walls/ceilings */
    if ((s8)(p->unk26 + 0x40) <= 0) {
        return 0;
    }
    if (!(p->keyInput2 & gStageData.buttonConfig.attack)) {
        return 0;
    }

    mv = ModChar_SelectGroundAttack(p);
    if (mv == NULL) {
        return 0;
    }
    sub_8015568__shared_inline(p);
    if (!ModPlayerState_Enter(p, mv)) {
        return 0;
    }
    if (strcmp(mv, "shared.cheese_lent_ground") == 0) {
        sub_801EBC0(0xD, p);
    }
    return 1;
}

void sub_8015A44(Player *p)
{
    s16 dx;
    s16 dy;
    s16 i;
    s32 param2;

    Player *partner = GET_SP_PLAYER_V1(PLAYER_2);
    if ((p->charFlags.someIndex == 2) || (p->charFlags.someIndex == 5)) {
        return;
    }
    if (gStageData.unk4 != 3) {
        return;
    }
    if (p->framesInvulnerable != 0) {
        return;
    }
    if (p->moveState & MOVESTATE_1000000) {
        return;
    }

    for (i = 0; i < 4; i++) {
        Player *playerLoop = &gPlayers[i];
        if (playerLoop == p) {
            continue;
        }

        if (playerLoop->charFlags.someIndex == 5) {
            continue;
        }
        if (playerLoop->charFlags.someIndex == 2) {
            continue;
        }

        if (MOVESTATE_1000000 & playerLoop->moveState) {
            continue;
        }
        if (p->moveState & MOVESTATE_20000000) {
            continue;
        }
        if (playerLoop->moveState & MOVESTATE_20000000) {
            continue;
        }
        dx = I(p->qWorldX - playerLoop->qWorldX);
        dy = I(p->qWorldY - playerLoop->qWorldY);
        if (ABS(dx) > 0x40) {
            continue;
        }
        if (ABS(dy) > 0x40) {
            continue;
        }
        if ((param2 = sub_80210BC(playerLoop, 1, p, 1))) {
            if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                sub_8015C90(p, param2);
                break;
            } else if (p->charFlags.anim0 != 0xA) {
                if (playerLoop->charFlags.anim0 == 0xA) {
                    sub_8015C90(p, param2);
                    playerLoop->framesInvulnerable = 120;

                    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
                        if ((gStageData.mpOpponentPlayerIndex == i) || (gStageData.mpOpponentPlayerIndex == gStageData.playerIndex)) {
                            sub_80276A8(gStageData.playerIndex);
                            sub_80293E8(p);
                        }
                    }
                    break;
                } else {
                    sub_8015C90(p, param2);
                    break;
                }
            } else if (playerLoop->charFlags.anim0 != 0xA) {
                Player_8014550(p);
                if ((gStageData.mpOpponentPlayerIndex == i) || (gStageData.mpOpponentPlayerIndex == gStageData.playerIndex)) {
                    sub_80276A8(i);
                    sub_80293E8(playerLoop);
                }
                break;
            } else {
                sub_8015C90(p, param2);
                break;
            }
        } else if ((param2 = sub_80210BC(playerLoop, 1, p, 0))) {
            if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
                if (playerLoop != partner) {
                    Player_8014550(p);
                } else {
                    sub_8015C90(p, param2);
                }
            } else {
                Player_8014550(p);
                if ((gStageData.mpOpponentPlayerIndex == i) || (gStageData.mpOpponentPlayerIndex == gStageData.playerIndex)) {
                    sub_80276A8(i);
                    sub_80293E8(playerLoop);
                }
            }

            break;
        } else if ((param2 = sub_80210BC(playerLoop, 0, p, 1))) {
            sub_8015C90(p, param2);
            playerLoop->framesInvulnerable = 120;
            if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
                if ((gStageData.mpOpponentPlayerIndex == i) || (gStageData.mpOpponentPlayerIndex == gStageData.playerIndex)) {
                    sub_80276A8(gStageData.playerIndex);
                    sub_80293E8(p);
                }
            }

            break;
        } else if ((param2 = sub_80210BC(playerLoop, 0, p, 0))) {
            sub_8015C90(p, param2);
            break;
        }
    }
}

void sub_8015C90(Player *p, u32 param2)
{
    s16 *temp_r1;

    temp_r1 = &p->framesInvulnerable;
    p->framesInvulnerable = 4;
    if (0xC0000 & param2) {
        s16 kbX = ModChar_KnockbackX(p->charFlags.character);
        if (0x40000 & param2) {
            p->qSpeedAirX = +kbX;
        } else {
            p->qSpeedAirX = -kbX;
        }
    }
    if (!(0x20000 & param2)) {
        p->qSpeedAirY = -ModChar_KnockbackY(p->charFlags.character);
    } else {
        p->qSpeedAirY = 0;
    }
    if (p->moveState & MOVESTATE_GRINDING) {
        p->layer = 1;
        Player_StopSong(p, SE_GRINDING);
        p->moveState &= ~MOVESTATE_GRINDING;
    }

    if (ModChar_LandResets(p, p->charFlags.anim0)) {
        p->charFlags.anim0 = 0x18;
    } else if (p->charFlags.anim0 == 0x85) {
        p->charFlags.anim0 = 0x18;
    }
done:
    ModPlayerState_Enter(p, "shared.airborne_keep_anim");
}

s32 Player_8015D7C(Player *p)
{
    s16 i;

    if ((CURRENT_GAME_MODE != GAME_MODE_MP_MULTI_PACK) || (gStageData.unk4 != 3)
        || (p->moveState & (MOVESTATE_40000000 | MOVESTATE_10000000 | MOVESTATE_IGNORE_INPUT | MOVESTATE_1000000 | MOVESTATE_200))
        || (gCamera.maxX != gCameraMaxCoords[gStageData.currentLevel][0])
        || (gCamera.maxY != gCameraMaxCoords[gStageData.currentLevel][1])) {
        return FALSE;
    } else {
        PlayerCallback callbacks[] = { Player_8005BD4,
                                       Player_8005CB8,
                                       Player_8005DAC,
                                       Player_800D8DC,
                                       Player_8005E80,
                                       Player_800D944,
                                       Player_800613C,
                                       Player_80061D8,
                                       Player_800A168,
                                       Player_800DF9C,
                                       Player_8009518,
                                       Player_800AAC0,
                                       Player_800AB48,
                                       Player_800E348,
                                       Player_800E370,
                                       Player_800E398,
                                       Player_800E3C4,
                                       Player_800AF98,
                                       Player_800E3EC,
                                       Player_800B004,
                                       Player_800E468,
                                       Player_800E490,
                                       Player_800E4B8,
                                       Player_800E4E0,
                                       Player_800B128,
                                       Player_800E564,
                                       Player_800ED14,
                                       Player_800ED34,
                                       Player_800ED4C,
                                       Player_800DD0C,
                                       Player_800DD28,
                                       Player_800B5A4,
                                       Player_800DD44,
                                       Player_800DDB4,
                                       Player_800B628,
                                       Player_800DDD0,
                                       Player_800DE48,
                                       Player_800B6C4,
                                       Player_800B748,
                                       Player_IceLauncherLaunch,
                                       Player_800B920,
                                       Player_800DEC4,
                                       Player_CollideGroundAfterIceLauncher,
                                       Player_800B81C,
                                       Player_nullsub_800EAA8,
                                       Player_800E604,
                                       Player_800DB7C,
                                       Player_800DCB4,
                                       Player_800DBE8,
                                       Player_800DC50,
                                       NULL };

        if (ModPlayerState_IsActive(p, "shared.death") || ModPlayerState_IsActive(p, "shared.death_update")
            || ModPlayerState_IsActive(p, "shared.partner_death_update")) {
            return FALSE;
        }
        for (i = 0; callbacks[i] != NULL; i++) {
            if (p->callback == callbacks[i]) {
                return FALSE;
            }
        }
    }

    return TRUE;
}

bool32 sub_8015E0C(Player *p)
{
    if (p->keyInput2 & gStageData.buttonConfig.attack) {
        const char *mv = ModChar_SelectAirAttack(p);
        if (mv == NULL) {
            return 0;
        }
        sub_8015568__shared_inline(p);
        if (!ModPlayerState_Enter(p, mv)) {
            return 0;
        }
        if (strcmp(mv, "shared.cheese_lent_air") == 0) {
            sub_801EBC0(0xD, p);
        }
        return 1;
    }

    return 0;
}

bool32 sub_80167A4(Player *p)
{
    const char *mv;

    if (!(p->keyInput2 & gStageData.buttonConfig.jump)) {
        return 0;
    }
    mv = ModChar_SelectAirJump(p);
    if (mv == NULL) {
        /* Cream, Knuckles and Amy drop a tag-action charge on any air jump press,
         * even when their current variant has no air action */
        if (ModChar_JumpAirCancelsTagCharge(p)) {
            sub_8015568__shared_inline(p);
        }
        return 0;
    }
    sub_8015568__shared_inline(p);
    if (!ModPlayerState_Enter(p, mv)) {
        return 0;
    }
    return 1;
}

void sub_8016D04(Player *p)
{
    SetPlayerCallback(p, sub_800BBA0);
    Player_PlaySong(p, SE_158);
    p->unk56 = 14;
    p->unk57 = 120;
}

void sub_8016D30(Player *p)
{
    p->qWorldX += p->qSpeedAirX;

    if ((p->moveState ^ p->moveState2) & MOVESTATE_GRAVITY_SWITCHED) {
        p->qSpeedAirY = -p->qSpeedAirY;
    }

    // TODO/BUG(Jace):
    // From what I understand, this check only properly works
    // if p->qSpeedAirY is positive, because the check was not done on an absolute value.
    p->qSpeedAirY = MIN(p->qSpeedAirY, Q(15));

    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        p->qWorldY -= p->qSpeedAirY;
    } else {
        p->qWorldY += p->qSpeedAirY;
    }
}

bool16 sub_8016D88(Player *p)
{
    if ((p->charFlags.anim0 != 2) || !(p->keyInput2 & gStageData.buttonConfig.jump)) {
        return FALSE;
    }

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        switch (p->unkC & 6) {
            case 2:
                ModPlayerState_Enter(p, "shared.spin_dash_charge");
                break;
            case 4:
                ModPlayerState_Enter(p, "amy.leap");
                break;
            case 6:
                ModPlayerState_Enter(p, "amy.spin_dash_charge");
                break;
            default:
                return FALSE;
        }
    } else {
        ModPlayerState_Enter(p, "shared.spin_dash_charge");
    }

    return TRUE;
}

void sub_8016E00(Player *p)
{
    if (p->unk4E != 0) {
        p->unk4E--;
    } else if ((p->unk26 + 0x20) & 0xC0) {
        if (ABS(p->qSpeedGround) < Q(1.875)) {
            ModPlayerState_Enter(p, "shared.airborne_keep_anim");
            p->unk4E = 30;
        }
    }
}

void sub_8016E50(Player *p)
{
    ModChar_ApplyGravity(p);
}

static PlayerPhysEvent PlayerPhys_Air0x80000(Player *arg0)
{
    PlayerPhysEvent ev1, ev2;
    if (arg0->qSpeedAirY >= 0) {
        ev1 = PlayerPhys_LandFloor(arg0);
        ev2 = PlayerPhys_LandCeiling(arg0);
    } else {
        ev1 = PlayerPhys_LandCeiling(arg0);
        ev2 = PlayerPhys_LandFloor(arg0);
    }

    if (!(4 & arg0->moveState)) {
        arg0->moveState = arg0->moveState & 0xFFF7FFFF;
    }
    return (ev2 != PLAYER_PHYS_EV_NONE) ? ev2 : ev1;
}

void sub_8016E70(Player *arg0) { PlayerPhys_ApplyEvent(arg0, PlayerPhys_Air0x80000(arg0)); }

void sub_8016EB0(Player *p)
{
    s32 unk26;

    unk26 = (s8)p->unk26;
    if (unk26 < 0) {
        unk26 += 2;
        if (unk26 > 0) {
            unk26 = 0;
        }
    } else if (unk26 > 0) {
        unk26 -= 2;
        if (unk26 < 0) {
            unk26 = 0;
        }
    }
    p->unk26 = unk26;
}

bool16 sub_8016EDC(Player *arg0)
{
    if ((DPAD_ANY & arg0->keyInput) == DPAD_UP) {
        if ((arg0->qSpeedGround == 0) && !((arg0->unk26 + 0x20) & 0xC0) && !(arg0->moveState & 0x20006)) {
            ModPlayerState_Enter(arg0, "shared.look_up");
            return 1;
        }
    }
    return 0;
}

// TODO: Implementation of sub_8015568__shared_inline() ?
//       Unlikely, because it's called a lot, instead of not getting called ever.
void sub_8016F28(Player *p)
{
    Player *partner;
    u32 temp_r1;

    partner = GET_SP_PLAYER_V1(PLAYER_2);
    ModTagEffect_Advance(p);
    Player_StopEvent(p, MOD_SND_TAG_CHARGING, SE_TAG_ACTION_CHARGING);
    if (p->moveState & MOVESTATE_TAG_ACTION_CHARGING) {
        p->timeSinceTagActionCharge = 0;
        p->moveState &= ~MOVESTATE_TAG_ACTION_CHARGING;
    }
    temp_r1 = p->moveState;
    if (MOVESTATE_TAG_ACTION_CHARGED & temp_r1) {
        p->moveState = temp_r1 & ~MOVESTATE_TAG_ACTION_CHARGED;
        partner->qWorldX = p->qWorldX;
        partner->qWorldY = p->qWorldY;
        partner->moveState &= 0xFEFFFFFF;
    }
}

u32 sub_8016FA8(Player *p)
{
    struct Camera *cam = &gCamera;
    s32 qWorldY = p->qWorldY;

    if ((p == &gPlayers[gStageData.playerIndex]) || (gStageData.unk4 != 1)) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            if (qWorldY <= Q(cam->minY)) {
                return 1U;
            }
            return 0U;
        }
        if (qWorldY < (Q(cam->maxY) - 1)) {
            return 0U;
        }
        return 1U;
    }
    return 0U;
}

void sub_8017004(Player *p)
{
    if (((MOVESTATE_COLLIDING_ENT | MOVESTATE_IN_AIR) & p->moveState) == MOVESTATE_COLLIDING_ENT) {
        Player_LandEvent(p); /* landed on an object, from an air state */
        if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) && (p->moveState & MOVESTATE_TAG_ACTION_CHARGED)) {
            ModPlayerState_Enter(p, "tag.hold_walk");
        } else {
            ModPlayerState_Enter(p, "shared.ground");
        }
        p->qSpeedGround = p->qSpeedAirX;
        p->unk26 = 0;
    }
}

bool32 sub_8017058(Player *p)
{
    s32 moveState;

    if ((CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) || (moveState = p->moveState, (p->moveState & 0x8000))
        || (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) || (!sub_8015E0C(p) && !sub_80167A4(p))) {
        return 0;
    }
    return 1;
}

void sub_80170A0(Player *p)
{
    Strc_PlayerStrc30 *strc;
    Sprite *s;

    strc = TASK_DATA(TaskCreate(Task_8018238_30, sizeof(Strc_PlayerStrc30), 0x3100U, 0U, TaskDestructor_8019318));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    if (!(p->moveState & 1)) {
        s->frameFlags |= 0x400;
        s->frameFlags |= 0x1000;
    }
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        s->frameFlags |= 0x800;
    }
    s->anim = 0x533;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
}

void sub_8017134(Player *p)
{
    s16 var_r0;
    Strc_PlayerStrc2C *strc;
    Sprite *s;

    strc = TASK_DATA(TaskCreate(Task_801952C_2C, sizeof(Strc_PlayerStrc2C), 0x3100U, 0U, TaskDestructor_801932C));
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->anim = 0x534;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->unk28 = I(p->qWorldX);
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        strc->unk2A = I(p->qWorldY) - p->spriteOffsetY;
    } else {
        strc->unk2A = I(p->qWorldY) + p->spriteOffsetY;
    }
}

void sub_80171C0(Player *p)
{
    Strc_PlayerStrc2C *strc;
    Sprite *s;
    Sprite2 *s2;

    strc = TASK_DATA(TaskCreate(Task_801952C_2C, sizeof(Strc_PlayerStrc2C), 0x3100U, 0U, TaskDestructor_8019340));
    s = &strc->s;
    s->frameFlags = p->spriteInfoBody->s.frameFlags & 0x3000;
    if (p->qSpeedGround > 0) {
        s->frameFlags |= 0x400;
    }
    s->anim = ANIM_GRINDING;
    s->x = 0;
    s->y = 0;
    s->oamFlags = p->spriteInfoBody->s.oamFlags + 0x40;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->unk28 = I(p->qWorldX);
    strc->unk2A = I(p->qWorldY) + p->spriteOffsetY;
}

void sub_8017258(Player *p)
{
    Strc_PlayerStrc2C *strc;
    Sprite *s;
    Sprite2 *s2;

    strc = TASK_DATA(TaskCreate(Task_801952C_2C, sizeof(Strc_PlayerStrc2C), 0x3100U, 0U, TaskDestructor_8019340));
    s = &strc->s;
    s->frameFlags = p->spriteInfoBody->s.frameFlags & 0x3000;
    if (p->qSpeedGround > 0) {
        s->frameFlags |= 0x400;
    }
    s->anim = ANIM_1347;
    s->x = 0;
    s->y = 0;
    s->oamFlags = p->spriteInfoBody->s.oamFlags + 0x40;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->unk28 = I(p->qWorldX);
    strc->unk2A = I(p->qWorldY) + p->spriteOffsetY;
}

void sub_80172F0(Player *p, s16 newY)
{
    s16 var_r0;
    Strc_PlayerStrc2C *strc;
    Sprite *s;

    strc = TASK_DATA(TaskCreate(sub_801957C, sizeof(Strc_PlayerStrc2C), 0x3100U, 0U, TaskDestructor_8019354));
    s = &strc->s;
    s->frameFlags = 0x0000;
    s->anim = 0x3CB;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;

    strc->unk28 = I(p->qWorldX);
    strc->unk2A = newY;
}

void Player_8017364(Player *p)
{
    Strc_PlayerStrc30 *strc;
    Sprite *s;

    if (p->unkD8 == 0) {
        p->unkD8 = TaskCreate(Task_80182D4, sizeof(Strc_PlayerStrc30), 0x3100U, 0U, TaskDestructor_8019368);
        strc = TASK_DATA(p->unkD8);
        strc->p = p;
        strc->someY = I(p->qWorldY);
        s = &strc->s;
        s->frameFlags = 0x1000;
        if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
            s->frameFlags |= 0x400;
            s->frameFlags |= 0x1000;
        }
        s->anim = ANIM_WATER_RUNNING_PARTICLES;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->variant = 0;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void sub_80173F0(Player *p)
{
    Sprite *s;
    s16 temp_r3_2;
    s16 var_r2;
    s32 temp_r2;
    s32 temp_r4;
    u16 temp_r3;
    Strc_PlayerUnkE0 *strc;
    u16 theta;
    void **temp_r7;

    strc = TASK_DATA(TaskCreate(Task_801839C_E0, sizeof(Strc_PlayerUnkE0), 0x3100U, 0U, TaskDestructor_8019318));
    strc->unk7C = I(p->qWorldX);
    strc->unk7E = I(p->qWorldY);
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->anim = ANIM_FACTORY_RING;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = 0xFFFF;
    s->variant = 1;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);
    strc->unk80[0][0] = 0;
    strc->unk80[0][1] = 0;
    strc->unkB0[0][0] = 0;
    strc->unkB0[0][1] = 0;
    s = &strc->s2;
    s->frameFlags = 0x1000;
    s->anim = ANIM_FACTORY_RING;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 2;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);
    theta = SA2_LABEL(sub_8004418)(p->qSpeedAirY >> 6, p->qSpeedAirX >> 6);

    for (var_r2 = 1; var_r2 < (s32)ARRAY_COUNT(strc->unk80); var_r2++) {
        var_r2 = var_r2;
        strc->unk80[var_r2][0] = 0;
        strc->unk80[var_r2][1] = 0;
        if (theta > 0x3FF) {
            /* sub_8004418 gives -1 for a zero speed (always, for the two warp-ring states that call this): the GBA then
             * reads ROM past gSineTable, COS 2818 at 0x082D4AB2 and SIN 0 at 0x082D48B2. The port uses those values
             * without the read, so the piece moves as on the GBA. */
#define WARP_SPARKLE_NO_DIRECTION_COS 2818
#define WARP_SPARKLE_NO_DIRECTION_SIN 0
            strc->unkB0[var_r2][0] = WARP_SPARKLE_NO_DIRECTION_COS >> ((var_r2 >> 2) + 8);
            strc->unkB0[var_r2][1] = WARP_SPARKLE_NO_DIRECTION_SIN >> ((var_r2 >> 2) + 8);
        } else {
            strc->unkB0[var_r2][0] = COS(theta) >> ((var_r2 >> 2) + 8);
            strc->unkB0[var_r2][1] = SIN(theta) >> ((var_r2 >> 2) + 8);
        }
        theta = (theta + 0xE0) % 1024u & 0x3FF; // NOTE/TODO: Match without double "% 1024u & 0x3FF" expr.
    }
}

void Player_InitializeShieldSprite(Player *p)
{
    Sprite *s;

    if ((gStageData.act != 7) && (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE))) {
        if (p == gPlayers) {
        } else {
        }

        s = &p->sprShield;
        s->frameFlags = 0x1000;
        s->anim = sTileInfoShields[0].anim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->variant = sTileInfoShields[0].variant;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;

        p->unk13C = 0;
        p->unk13D = 0;
    }
}

// TODO: Match without gotos!
void sub_8017618(Player *p)
{
    PlayerSpriteInfo **temp_r2;
    u8 temp_r7;
    bool32 shouldRender;
    u8 var_r5;
    Sprite *s;

    shouldRender = FALSE;
    if (GAME_MODE_IS_MULTI_PLAYER_NO_COOP(CURRENT_GAME_MODE)) {
        return;
    }
    if (gStageData.unk4 == 5 || gStageData.unk4 == 6) {
        return;
    }
    if (gStageData.unk85) {
        p->unk13D = 0;
        return;
    }
    if (gStageData.act == 7) {
        return;
    }

    var_r5 = 0x40 & p->unk13C;
    if (var_r5 == 0) {
        var_r5 = 0x20 & p->unk13C;
        if (var_r5 == 0) {
            var_r5 = 0x10 & p->unk13C;
            if ((var_r5 == 0) && (p->unkC & 0x40000) && ((p->moveState & 0x180) == 0x80)) {
                var_r5 = 0x80;
            }
        }
    }

    temp_r7 = (0xF & p->unk13C);
    temp_r7++;
    p->unk13C = (0xF0 & p->unk13C) | (temp_r7 & 0xF);

    if (var_r5 == 0) {
        p->unk13C = 0;
        p->unk13D = 0;
        return;
    }

    s = &p->sprShield;
    if (p->unk13D != var_r5) {
        switch (var_r5) {
            case 0x40:
                s->anim = sTileInfoShields[2].anim;
                s->variant = sTileInfoShields[2].variant;
                s->prevAnim = -1;
                s->prevVariant = -1;
                p->unk13D = var_r5;
                break;
            case 0x20:
                s->anim = sTileInfoShields[1].anim;
                s->variant = sTileInfoShields[1].variant;
                Player_PlaySong(p, SE_SHIELD_ACTIVATE);
                s->prevAnim = -1;
                s->prevVariant = -1;
                p->unk13D = var_r5;
                break;
            case 0x10:
                s->anim = sTileInfoShields[0].anim;
                s->variant = sTileInfoShields[0].variant;
                Player_PlaySong(p, SE_SHIELD_ACTIVATE);
                s->prevAnim = -1;
                s->prevVariant = -1;
                p->unk13D = var_r5;
                break;
            case 0x80:
                s->anim = sTileInfoShields[3].anim;
                s->variant = sTileInfoShields[3].variant;
                Player_PlaySong(p, SE_SHIELD_ACTIVATE);
                s->prevAnim = -1;
                s->prevVariant = -1;
                p->unk13D = var_r5;
                break;
            default:
                return;
        }
    }
    {
        s->x = I(p->qWorldX) - gCamera.x;
        s->y = I(p->qWorldY) - gCamera.y;
        s->oamFlags = ((u16)p->spriteInfoBody->s.oamFlags - 0x40);
        s->frameFlags = (s->frameFlags & 0xFFFFCFFF);
        s->frameFlags = (p->spriteInfoBody->s.frameFlags & 0x3000);
        UpdateSpriteAnimation((Sprite *)s);
        if (p == gPlayers) {
            if (temp_r7 & 2) {
                shouldRender = TRUE;
            }
        } else if (!(temp_r7 & 2)) {
            shouldRender = TRUE;
        }
        if (gStageData.unk4 == 1) {
            if (gStageData.unkBC & 1) {
                s->frameFlags |= 0x80;
            } else {
                s->frameFlags &= ~0x80;
            }
            if (!(MOVESTATE_2 & gStageData.unkBC)) {
                goto shouldRenderCheck;
            } else {
                return;
            }
        } else {
            s->frameFlags &= ~0x80;
        }
    shouldRenderCheck:

        if (shouldRender != 0) {
            DisplaySprite(s);
        }
    }
}

void sub_801782C(Player *p, s16 arg1)
{
    Sprite *s;
    Strc_PlayerStrc30_2 *strc;

    if (arg1 < 6) {
        if ((arg1 == 5) && (&gPlayers[gStageData.playerIndex] == p)) {
            gMusicManagerState.unk4 = 0x10;
        }
        strc = TASK_DATA(TaskCreate(Task_80184F8, sizeof(Strc_PlayerStrc30_2), 0x3100U, 0U, TaskDestructor_80193EC));
        strc->p = p;
        strc->someY = 0;
        s = &strc->s;
        s->frameFlags = 0;
        s->anim = gUnknown_08E2EAD0[arg1][0];
        s->variant = gUnknown_08E2EAD0[arg1][1];
        s->x = I(p->qWorldX) - gCamera.x;
        s->y = I(p->qWorldY) - gCamera.y - 16;
        s->oamFlags = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
        UpdateSpriteAnimation(s);
    }
}

void sub_8017914(Player *p)
{
    s16 var_r0;
    Strc_PlayerStrc30 *temp_r0;
    Sprite *s;

    temp_r0 = TASK_DATA(TaskCreate(Task_8019698, sizeof(Strc_PlayerStrc30), 0x3100U, 0U, TaskDestructor_8019400));
    temp_r0->p = p;
    s = &temp_r0->s;
    if (gStageData.zone == 6) {
        s->anim = 0x3E8;
        s->variant = 0;
    } else {
        s->anim = 0x3CA;
        s->variant = 0;
    }
    s->frameFlags = 0x1000;
    if (p->moveState & 1) {
        s->frameFlags = 0x400;
        s->frameFlags |= 0x1000;
    }
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    Player_PlaySong(p, SE_282);
}

void sub_80179BC(Player *p)
{
    Task *temp_r0;
    s32 temp_r1;
    Strc_PlayerStrc30 *temp_r1_2;
    Sprite *s;

    if ((p->charFlags.someIndex != 0) && (p->charFlags.someIndex != 5)) {
        if (p->unkDC == NULL) {
            p->unkDC = TaskCreate(Task_80191C8, sizeof(Strc_PlayerStrc30), 0x3100U, 0U, TaskDestructor_8019390);
            temp_r1_2 = TASK_DATA(p->unkDC);
            temp_r1_2->p = p;
            s = &temp_r1_2->s;
            s->frameFlags = 0x1000;
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
                s->frameFlags |= 0x1000;
            }
            s->anim = 0x5E3;
            s->x = 0;
            s->y = 0;
            s->oamFlags = 0;
            s->qAnimDelay = 0;
            s->prevAnim = -1;
            s->variant = 0;
            s->prevVariant = -1;
            s->animSpeed = 0x10;
            s->hitboxes[0].index = -1;
        }
    }
}

void sub_8017A58(Player *p)
{
    Strc_PlayerStrc30 *strc;
    Sprite *s;

    if ((p->charFlags.someIndex != 0) && (p->charFlags.someIndex != 5)) {
        strc = TASK_DATA(TaskCreate(Task_8019240, sizeof(Strc_PlayerStrc30), 0x3100U, 0U, NULL));
        strc->p = p;
        strc->someY = 30;
        s = &strc->s;
        if (GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE)) {
        } else if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        }
        s->oamFlags = 0x280;
        s->anim = ANIM_RING;
        s->variant = 0;
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->frameFlags = 0xC1200;
        s->hitboxes[0].index = -1;
    }
}

void sub_8017AF4(Player *p)
{
    s16 var_r0;
    Strc_PlayerStrc2C *strc;
    Sprite *s;

    strc = TASK_DATA(TaskCreate(Task_801952C_2C, sizeof(Strc_PlayerStrc2C), 0x3100U, 0U, TaskDestructor_8019428));
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->anim = ANIM_SMALL_DUST_PARTICLE;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(0.5);
    s->hitboxes[0].index = -1;

    /* at the feet of the box in force (Step 3C2) */
    strc->unk28 = I(p->qWorldX);
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        strc->unk2A = I(p->qWorldY) - p->spriteOffsetY;
    } else {
        strc->unk2A = I(p->qWorldY) + p->spriteOffsetY;
    }
}

void Task_80195CC(void);
void TaskDestructor_8019464(struct Task *t);

void sub_8017B80(Player *p)
{
    s16 var_r0;
    Strc_PlayerStrc2C_2 *strc;
    Sprite *s;

    s16 effectAnim;
    u16 effectVariant;

    /* the character's "air_attack" effect (Sonic's) */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_AIR_ATTACK, &effectAnim, &effectVariant)) {
        return;
    }
    strc = TASK_DATA(TaskCreate(Task_80195CC, sizeof(Strc_PlayerStrc2C_2), 0x3100U, 0U, TaskDestructor_8019464));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
        s->frameFlags |= 0x400;
    }
    s->anim = effectAnim;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = effectVariant;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->hitboxes[0].index = -1;
}

void sub_8017BFC(Player *p)
{
    struct Task *t;
    Strc_PlayerStrc50 *strc;
    Sprite *s;
    s16 i;

    s16 effectAnim;
    u16 effectVariant;

    /* the character's "bound_attack" effect (Sonic's trail) */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_BOUND_ATTACK, &effectAnim, &effectVariant)) {
        return;
    }
    t = TaskCreate(Task_8018550, sizeof(Strc_PlayerStrc50), 0x3100U, 0U, TaskDestructor_801948C);
    strc = TASK_DATA(t);
    strc->p = p;
    strc->s.frameFlags = 0x1000;
    strc->s.anim = effectAnim;
    strc->s.x = 0;
    strc->s.y = 0;
    strc->s.oamFlags = 0x600;
    strc->s.qAnimDelay = 0;
    strc->s.prevAnim = 0xFFFF;
    strc->s.variant = effectVariant;
    strc->s.prevVariant = -1;
    strc->s.animSpeed = 0x10;
    strc->s.hitboxes[0].index = -1;
    strc->unk2C = 0;
    strc->unk2D = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(strc->unk2E); i++) {
        strc->unk2E[i][0] = I(p->qWorldX);
        strc->unk2E[i][1] = I(p->qWorldY);
    }
}

void sub_8017CA8(Player *p)
{
    s16 var_r0;
    Strc_PlayerStrc2C_2 *strc;
    Sprite *s;

    strc = TASK_DATA(TaskCreate(sub_801862C, sizeof(Strc_PlayerStrc2C_2), 0x3100U, 0U, TaskDestructor_80194A0));
    strc->p = p;
    s = &strc->s;
    s->frameFlags = 0x1000;
    s->anim = ANIM_1343;
    s->x = 0;
    s->y = 0;
    s->oamFlags = 0x3C0;
    s->qAnimDelay = 0;
    s->prevAnim = -1;
    s->variant = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
}

void Player_8017D18(Player *p) { Player_8017D18From(p, p); }

/* hearts at p, in the "hearts" effect of the player swinging the hammer (p itself, or the partner
 * launching p with the tag action) */
static void Player_8017D18From(Player *p, const Player *hammer)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the hammer swinger's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(hammer), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(Task_80186A0_CC, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, TaskDestructor_80194B4));
    strc->p = p;
    strc->unk4 = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void sub_8017DB4(Player *p) { sub_8017DB4From(p, p); }

/* hearts at p, in the "hearts" effect of the player swinging the hammer (p itself, or the partner
 * launching p with the tag action) */
static void sub_8017DB4From(Player *p, const Player *hammer)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the hammer swinger's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(hammer), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(sub_8018984, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, TaskDestructor_8019504));
    strc->p = p;
    strc->unk4 = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void Player_8017E50(Player *p)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(Task_8018AF8, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, TaskDestructor_80194C8));
    strc->p = p;
    strc->unk4 = 0;
    strc->unk6 = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void sub_8017EF4(Player *p)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(sub_8018C6C, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, sub_80194DC));
    strc->p = p;
    strc->unk4 = 0;
    strc->unk6 = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void sub_8017F98(Player *p)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(sub_8018814, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, TaskDestructor_80194B4));
    strc->p = p;
    strc->unk4 = 0;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}

void sub_8018034(Player *p)
{
    Strc_PlayerStrcCC *strc;
    Sprite *s;
    s16 i;
    s16 heartAnim;
    u16 heartVariant;

    /* the character's "hearts" effect (Amy's); a character without one scatters none */
    if (!ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_HEARTS, &heartAnim, &heartVariant)) {
        return;
    }

    strc = TASK_DATA(TaskCreate(sub_8018DDC, sizeof(Strc_PlayerStrcCC), 0x3100U, 0U, sub_80194DC));
    strc->p = p;
    strc->unk4 = 0;
    strc->unk6 = p->moveState & 1;


    for (i = 0; i < 4; i++) {
        strc->sprites[i].unk28 = 0;

        s = &strc->sprites[i].s;
        s->frameFlags = 0x1000;
        s->anim = heartAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0x500;
        s->qAnimDelay = 0;
        s->prevAnim = 0xFFFF;
        s->variant = heartVariant;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->hitboxes[0].index = -1;
    }
}


static void TaskDestructor_8019628(struct Task *t);

static void TagAura_ApplyFrame(Player *p, Sprite *s)
{
    if (s->anim != (AnimId)-1) {
        UpdateSpriteAnimation(s);
        if (p->spriteInfoBody != NULL) {
            p->spriteInfoBody->s.colors = s->animColors;
        }
        DisplaySprite(s);
    }
}

void sub_801816C(Player *p)
{
    Strc_PlayerStrc30 *strc;
    Sprite *s;
    s16 i;

    if (p->unkD4 == NULL) {
        for (i = 0; i < 4; i++) {
            if (p == &gPlayers[i]) {
                break;
            }
        }

        /* Run between Task_80045EC (0x3000+id) and Task_8005068 (0x3010+id) so s->animColors
         * updates p->spriteInfoBody->s.colors before Player_AnimateAndDisplay calls DisplaySprite. */
        p->unkD4 = TaskCreate(Task_8019628, sizeof(Strc_PlayerStrc30), 0x3008U, 0U, TaskDestructor_8019628);
        strc = TASK_DATA(p->unkD4);
        s = &strc->s;
        strc->p = p;
        /* the character's "tag" effect; without one the task runs and shows nothing */
        s16 tagAnim = -1;
        u16 tagVar = 0;
        ModChar_EffectAnim(ModChar_GetPlayerChar(p), MOD_CHAR_EFFECT_TAG, &tagAnim, &tagVar);
        s->frameFlags = 0x80000;
        s->anim = tagAnim;
        s->x = 0;
        s->y = 0;
        s->oamFlags = 0;
        s->qAnimDelay = 0;
        s->prevAnim = -1;
        s->variant = tagVar;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;

        p->unkD4->main = Task_8019628;
        if (gCurTask != NULL && (gNextTask == NULL || gNextTask->priority > 0x3008U) && !(0x100 & p->moveState)
            && (MOVESTATE_1000000 & p->moveState)) {
            TagAura_ApplyFrame(p, s);
        }
    }
}

void Task_8018238_30(void)
{
    Player *p;
    s16 temp_r0;
    s16 temp_r2;
    s16 var_r0_2;
    u16 var_r0;
    s32 velocity;

    Strc_PlayerStrc30 *strc = TASK_DATA(gCurTask);

    p = strc->p;
    if (((p->charFlags.anim0 != 0xA) && (p->charFlags.anim0 != 0xF7)) || (p->moveState & 0x200)) {
        TaskDestroy(gCurTask);
        return;
    }

    velocity = p->Spindash_Velocity;
    if (velocity < Q(1)) {
        strc->s.anim = 0x532;
        strc->s.variant = 0;
    } else {
        strc->s.anim = 0x533;
        strc->s.variant = 0;
    }

    strc->s.x = I(p->qWorldX) - gCamera.x;
    strc->s.y = I(p->qWorldY) - gCamera.y;

    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        strc->s.y -= 9;
    } else {
        strc->s.y += 9;
    }

    UpdateSpriteAnimation(&strc->s);
    DisplaySprite(&strc->s);
}

void Task_80182D4(void)
{
    Player *p;
    Sprite *s;
    struct Task **t = &gCurTask;
    Strc_PlayerStrc30 *strc = TASK_DATA(*t);

    s = &strc->s;
    ;
    p = strc->p;
    if (((0x01041000 & p->moveState) != 0x1000) || ((s16)I(p->qWorldY) < (strc->someY - 8)) || ((s16)I(p->qWorldY) > (strc->someY + 8))) {
        Player_StopSong(p, SE_281);
        p->unkD8 = NULL;
        TaskDestroy(*t);
        return;
    }

    if (p->moveState & 1) {
        s->x = I(p->qWorldX) - gCamera.x;
        s->frameFlags |= 0x400;
    } else {
        s->x = I(p->qWorldX) - gCamera.x;
        s->frameFlags &= ~0x400;
    }

    s->y = I(p->qWorldY) - gCamera.y + p->spriteOffsetY + 2;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void Task_801839C_E0(void)
{
    Sprite *s;
    s16 i;
    Strc_PlayerUnkE0 *strc = TASK_DATA(gCurTask);

    for (i = 0; i < (s32)ARRAY_COUNT(strc->unk80); i++) {
        strc->unk80[i][0] += strc->unkB0[i][0];
        strc->unk80[i][1] += strc->unkB0[i][1];
    }

    s = &strc->s;
    s->x = (strc->unk7C - gCamera.x) + (strc->unk80[0][0] >> 4);
    s->y = (strc->unk7E - gCamera.y) + (strc->unk80[0][1] >> 4);
    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    s = &strc->s2;
    s->x = (strc->unk7C - gCamera.x) + (strc->unk80[1][0] >> 4);
    s->y = (strc->unk7E - gCamera.y) + (strc->unk80[1][1] >> 4);
    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    for (i = 0; i < (s32)ARRAY_COUNT(strc->unk54); i++) {
        Vec2_16 *pos = &strc->unk54[i];
        s16 i2 = i;
        i2 += 2;
        pos->x = (strc->unk7C - gCamera.x) + (strc->unk80[i2][0] >> 4);
        pos->y = (strc->unk7E - gCamera.y) + (strc->unk80[i2][1] >> 4);
    }

    DisplaySprites(s, strc->unk54, ARRAY_COUNT(strc->unk54));
}

/* For check RINGS (sdl2.c): the speeds and offsets of the one warp-ring sparkle burst running now.
 * FALSE when none, or more than one, is running. */
bool32 Test_GetWarpSparkle(s16 speeds[12][2], s16 offsets[12][2])
{
    Strc_PlayerUnkE0 *found = NULL;
    for (int i = 0; i < MAX_TASK_NUM; i++) {
        struct Task *t = &gTasks[i];
        if (t->main == Task_801839C_E0 && t->prev != NULL && t->next != NULL && t->data != NULL) {
            if (found != NULL) {
                return FALSE;
            }
            found = TASK_DATA(t);
        }
    }
    if (found == NULL) {
        return FALSE;
    }
    memcpy(speeds, found->unkB0, sizeof(found->unkB0));
    memcpy(offsets, found->unk80, sizeof(found->unk80));
    return TRUE;
}

void Task_80184F8(void)
{
    Strc_PlayerStrc30_2 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;
    Player *p = strc->p;

    if (++strc->someY > 0x27) {
        TaskDestroy(gCurTask);
        return;
    }

    s->x = I(p->qWorldX) - gCamera.x;
    s->y = I(p->qWorldY) - gCamera.y - 16 - (strc->someY >> 1);
    DisplaySprite(s);
}

void Task_8018550(void)
{
    u8 sp[] = { 7, 3, 5, 1 };
    s32 index, index0;
    Strc_PlayerStrc50 *strc;
    Sprite *s;
    Player *p;

    strc = TASK_DATA(gCurTask);
    s = &strc->s;
    p = strc->p;
    strc->unk2C = (u8)((strc->unk2C + 1) & 3);

    if ((p->charFlags.anim0 != 170) || ((u32)p->charFlags.state1 > 1U)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk2D = (u8)((strc->unk2D + 1) & 7);
    strc->unk2E[strc->unk2D][0] = I(p->qWorldX);
    strc->unk2E[strc->unk2D][1] = I(p->qWorldY);

    if ((p->charFlags.state1 == 1) && (p->qSpeedAirY >= 0)) {
        index0 = sp[strc->unk2C] - 8;
        index = ((u8)strc->unk2D - index0) & 7;
        s->x = strc->unk2E[index][0] - gCamera.x;
        s->y = strc->unk2E[index][1] - gCamera.y;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
    }
}

void sub_801862C(void)
{
    Strc_PlayerStrc2C_2 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;
    Player *p = strc->p;

    if (p->charFlags.anim0 != (ANIM_CREAM_IDLE + 77) && p->charFlags.anim0 != (ANIM_CREAM_IDLE + 78)
        && p->charFlags.anim0 != (ANIM_CREAM_IDLE + 79) && p->charFlags.anim0 != (ANIM_CREAM_IDLE + 80)) {
        TaskDestroy(gCurTask);
        return;
    }

    s->x = I(p->qWorldX) - gCamera.x;
    s->y = I(p->qWorldY) - gCamera.y;

    if (p->moveState & MOVESTATE_FACING_LEFT) {
        s->frameFlags &= ~0x400;
    } else {
        s->frameFlags |= 0x400;
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

// TODO: const data order
const s8 gUnknown_080CE7A8[][2] = { { +18, -20 }, { +00, -24 }, { -16, -14 }, { -24, +00 } };
const s8 gUnknown_080CE7B0[][2] = { { -19, +21 }, { -23, +12 }, { -23, +05 }, { -23, -05 } };
const s8 gUnknown_080CE7B8[][2] = { { -16, -14 }, { -22, +00 }, { -16, +14 }, { +00, +22 } };
const s8 gUnknown_080CE7C0[][2] = { { -26, -02 }, { -02, +8 }, { +25, -2 }, { +16, -6 } };
const s8 gUnknown_080CE7C8[][2] = { { +5, +0 }, { -5, +0 }, { +0, +5 }, { +0, -5 }, { +4, +4 }, { +4, -4 }, { -4, +4 }, { -4, -4 } };

void Task_80186A0_CC()
{
    Player *p;
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);

    p = strc->p;
    temp_r1 = p->charFlags.anim0;
    if ((temp_r1 != 0xFE) && (temp_r1 != 0x10C)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if ((strc->unk4 >= 9 && strc->unk4 < 16) && (strc->unk4 & 1)) {
        spriteIndex = (strc->unk4 - 9) >> 1;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (p->moveState & MOVESTATE_FACING_LEFT) {
            temp_r2->worldX += gUnknown_080CE7A8[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7A8[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7A8[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7A8[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}

void sub_8018814()
{
    Player *p;
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);

    p = strc->p;
    temp_r1 = p->charFlags.anim0;
    if ((temp_r1 != 0x102)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if ((strc->unk4 >= 3 && strc->unk4 < 10) && (strc->unk4 & 1)) {
        spriteIndex = (strc->unk4 - 3) >> 1;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (p->moveState & 1) {
            temp_r2->worldX += gUnknown_080CE7A8[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7A8[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7A8[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7A8[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}

void sub_8018984()
{
    Player *p;
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);

    p = strc->p;
    if (p->charFlags.anim0 != 0x10D) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if ((strc->unk4 >= 17 && strc->unk4 < 24) && (strc->unk4 & 1)) {
        spriteIndex = (strc->unk4 - 17) >> 1;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (p->moveState & 1) {
            temp_r2->worldX += gUnknown_080CE7B0[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7B0[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7B0[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7B0[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}

void Task_8018AF8()
{
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);
    Player *p = strc->p;

    if ((p->charFlags.anim0 != 0x103)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if ((strc->unk4 >= 9 && strc->unk4 < 16) && (strc->unk4 & 1)) {
        spriteIndex = (strc->unk4 - 9) >> 1;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (strc->unk6) {
            temp_r2->worldX += gUnknown_080CE7B8[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7B8[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7B8[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7B8[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}

void sub_8018C6C()
{
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);
    Player *p = strc->p;

    if ((p->charFlags.anim0 != 0x104)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if ((strc->unk4 >= 13 && strc->unk4 < 20) && (strc->unk4 & 1)) {
        spriteIndex = (strc->unk4 - 13) >> 1;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (strc->unk6) {
            temp_r2->worldX += gUnknown_080CE7B8[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7B8[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7B8[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7B8[spriteIndex][1];
        }
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}

void sub_8018DDC()
{
    PlayerStrcCC_Sprite *temp_r2;
    PlayerStrcCC_Sprite *temp_r4_2;
    s16 spriteIndex;
    s16 temp_r1;
    s16 i;
    u32 oldUnk4;
    Strc_PlayerStrcCC *strc = TASK_DATA(gCurTask);
    Player *p = strc->p;
    PlayerSpriteInfo *psiBody = p->spriteInfoBody;

    if ((psiBody->s.anim == 0x2F7 && psiBody->s.variant == 2)) {
        TaskDestroy(gCurTask);
        return;
    }

    if ((p->charFlags.anim0 != 0x100 && p->charFlags.anim0 != 0x108)) {
        TaskDestroy(gCurTask);
        return;
    }

    strc->unk4++;
    if (strc->unk4 > 9 && (strc->unk4 & 4)) {
        s16 spriteIndex = ((u32)(strc->unk4 - 10) & 0xF) >> 2;
        temp_r2 = &strc->sprites[spriteIndex];
        temp_r2->unk28 = 1;
        temp_r2->worldX = I(p->qWorldX);
        temp_r2->worldY = I(p->qWorldY);

        if (strc->unk6) {
            temp_r2->worldX += gUnknown_080CE7C0[spriteIndex][0];
        } else {
            temp_r2->worldX -= gUnknown_080CE7C0[spriteIndex][0];
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            temp_r2->worldY -= gUnknown_080CE7C0[spriteIndex][1];
        } else {
            temp_r2->worldY += gUnknown_080CE7C0[spriteIndex][1];
        }

        temp_r2->s.prevAnim = -1;
        temp_r2->s.prevVariant = -1;
        temp_r2->s.frameFlags &= ~0x4000;
    }

    for (i = 0; i < (s32)ARRAY_COUNT(strc->sprites); i++) {
        temp_r4_2 = &strc->sprites[i];
        if (temp_r4_2->unk28 != 0) {
            Sprite *s = &temp_r4_2->s;

            s->x = temp_r4_2->worldX - gCamera.x;
            s->y = temp_r4_2->worldY - gCamera.y;

            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                s->frameFlags |= 0x800;
            } else {
                s->frameFlags &= ~0x800;
            }

            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            if (s->frameFlags & 0x4000) {
                temp_r4_2->unk28 = 0;
            }
        }
    }
}




void Task_80191C8(void)
{
    Sprite *s;
    s32 temp_r1;
    u32 var_r0;
    Player *p;
    Strc_PlayerStrc30 *strc = TASK_DATA(gCurTask);

    s = &strc->s;
    p = strc->p;

    if (p->timerSlowItem == 0 && p->unk62 == 0) {
        p->unkDC = NULL;
        TaskDestroy(gCurTask);
        return;
    }

    s->x = I(p->qWorldX) - gCamera.x;
    s->y = I(p->qWorldY) - gCamera.y;
    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        s->frameFlags |= 0x800;
    } else {
        s->frameFlags &= ~0x800;
    }
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void Task_8019240(void)
{
    s8 sp[8][2];
    Player *p;
    Sprite *s;
    s16 i;
    s16 temp_r4;
    Strc_PlayerStrc30 *strc;

    memcpy(sp, gUnknown_080CE7C8, sizeof(sp));
    strc = TASK_DATA(gCurTask);
    s = &strc->s;
    p = strc->p;
    if (--strc->someY == 0) {
        sub_8003DF0(SE_RING_OLD_2);
        TaskDestroy(gCurTask);
        return;
    }
    temp_r4 = strc->someY;
    UpdateSpriteAnimation(s);

    for (i = 0; i < 4; i++) {
        s32 idx = i + ((1 & temp_r4) * 4);
        s32 x = sp[idx][0] * temp_r4;
        s32 y = sp[idx][1] * temp_r4;
        s32 bx = I(p->qWorldX) - gCamera.x;
        s32 by;

        s->x = I((s16)(x * 64)) + bx;
        by = I(p->qWorldY) - gCamera.y;
        s->y = I((s16)(y * 64)) + by + 8;
        DisplaySprite(s);
    }
}

void TaskDestructor_8019318(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_801932C(Task *t)
{
    Strc_PlayerStrc2C *strc = TASK_DATA(t);
}

void TaskDestructor_8019340(Task *t)
{
    Strc_PlayerStrc2C *strc = TASK_DATA(t);
}

void TaskDestructor_8019354(Task *t)
{
    Strc_PlayerStrc2C *strc = TASK_DATA(t);
}

void TaskDestructor_8019368(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_801937C(Task *t)
{
    Strc_PlayerStrc30 *strc = TASK_DATA(t);
}

void TaskDestructor_8019390(Task *t)
{
    Strc_PlayerStrc30 *strc = TASK_DATA(t);
}




void TaskDestructor_80193EC(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_8019400(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_8019414(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_8019428(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_801943C(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_8019450(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_8019464(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_8019478(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_801948C(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_80194A0(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_80194B4(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_80194C8(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_80194DC(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_80194F0(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void TaskDestructor_8019504(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void sub_8019518(Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

void Task_801952C_2C(void)
{
    Strc_PlayerStrc2C *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;

    if (SPRITE_FLAG_GET(s, ANIM_OVER)) {
        TaskDestroy(gCurTask);
        return;
    }
    s->x = strc->unk28 - gCamera.x;
    s->y = strc->unk2A - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void sub_801957C(void)
{
    Strc_PlayerStrc2C *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;

    if (SPRITE_FLAG_GET(s, ANIM_OVER)) {
        TaskDestroy(gCurTask);
        return;
    }
    s->x = strc->unk28 - gCamera.x;
    s->y = strc->unk2A - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void Task_80195CC(void)
{
    Strc_PlayerStrc2C_2 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;
    Player *p = strc->p;

    if (SPRITE_FLAG_GET(s, ANIM_OVER) || (p->charFlags.anim0 != 167)) {
        TaskDestroy(gCurTask);
        return;
    }
    s->x = I(p->qWorldX) - gCamera.x;
    s->y = I(p->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

static void TaskDestructor_8019628(struct Task *t)
{
    Strc_PlayerStrc30 *strc = TASK_DATA(t);
    Player *p = strc->p;

    if (p != NULL) {
        if (p->spriteInfoBody != NULL) {
            p->spriteInfoBody->s.colors = COLORS_NONE;
        }
        if (p->unkD4 == t) {
            p->unkD4 = NULL;
        }
    }
}

void Task_8019628(void)
{
    Strc_PlayerStrc30 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;
    Player *p = strc->p;

    if (0x100 & p->moveState) {
        ModTagEffect_Advance(p);
    } else {
        if (!(MOVESTATE_1000000 & p->moveState)) {
            if (p->spriteInfoBody != NULL) {
                p->spriteInfoBody->s.colors = COLORS_NONE;
            }
            TaskDestroy(p->unkD4);
            p->unkD4 = NULL;
            return;
        }
        TagAura_ApplyFrame(p, s);
    }
}

void Task_8019698(void)
{
    Player *temp_r4;
    Strc_PlayerStrc30 *strc = TASK_DATA(gCurTask);
    Sprite *s = &strc->s;

    temp_r4 = strc->p;
    if (temp_r4->callback != Player_800BD88) {
        Player_StopSong(temp_r4, SE_282);
        TaskDestroy(gCurTask);
        return;
    }
    Player_PlayOrContinueSong(temp_r4, SE_282);
    s->x = ((s32)temp_r4->qWorldX >> 8) - gCamera.x;
    s->y = ((s32)temp_r4->qWorldY >> 8) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void TaskDestructor_8019704(struct Task *t)
{
    Strc_PlayerUnkE0 *strc = TASK_DATA(t);
}

const s16 gUnknown_080CECB2[RSF_COUNT][2] = {
    { 8, Q(0.25) }, { 12, Q(0.25) }, { 14, Q(0.25) }, { 16, Q(0.25) }, { 18, Q(0.25) },
};
const s16 gUnknown_080CECC6[RSF_COUNT] = {
    Q(8.00), Q(7.96875), Q(6.5625), Q(5.625), Q(4.21875),
};

void Player_InitializeAfterImagesTask(Player *p)
{
    AfterImages *strc;
    u32 temp_r0;
    Sprite2 *s;
    SpriteTransform *tf;

    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        gStageData.taskAfterImages = NULL;
    } else if (((gStageData.zone == ZONE_EXTRA) || (&gPlayers[gStageData.playerIndex] == p))) {
        if ((gStageData.zone != ZONE_EXTRA) || (p == &gPlayers[PLAYER_1])) {
            if (gStageData.taskAfterImages == NULL) {
                gStageData.taskAfterImages = TaskCreate(Task_AfterImages, sizeof(AfterImages), 0x4000U, 0U, TaskDestructor_AfterImages);
                strc = TASK_DATA(gStageData.taskAfterImages);
                s = &strc->s;
                if ((GAME_MODE_IS_SINGLE_PLAYER_OR_COOP(CURRENT_GAME_MODE))) {
                } else if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                }
                s->frameFlags = 0x2000;
                s->anim = p->charFlags.anim2; /* each afterimage frame sets its own (Task_AfterImages) */
                s->x = 0;
                s->y = 0;
                s->oamFlags = 0x480;
                s->qAnimDelay = 0;
                s->prevAnim = -1;
                s->variant = 0;
                s->prevVariant = -1;
                s->animSpeed = 0x10;
                s->hitboxes[0].index = -1;
                s->hitboxes[1].index = -1;
                tf = &strc->tf;
                tf->rotation = 0;
                tf->qScaleX = Q(1);
                tf->qScaleY = Q(1);
                tf->x = 0;
                tf->y = 0;
                strc->unk3C = 2;

                if (gStageData.zone != ZONE_EXTRA) {
                    /* the character's own palette (its idle slot's); the afterimage look is set below */
                    s16 paletteAnim = 0;
                    ModChar_PlayerSlot(p, MOD_SLOT_IDLE, &paletteAnim, NULL);
                    s->colors = RetrieveInitialAnimationPalette((u16)paletteAnim);
                } else {
                    s->colors = RetrieveInitialAnimationPalette(ANIM_PALETTE_SUPER_SONIC_AFTER_IMAGE);
                }
                {
                    /* a mod's poses of the character are not in this list: they take its afterimage look */
                    const ModCharDef *c = ModChar_Get(p->charFlags.character);
                    if (c != NULL) {
                        Colors_SetState(s->colors, c->colors.gameNormal, c->colors.looks[MOD_CHAR_LOOK_AFTERIMAGE]);
                    }
                }

                gUnknown_03001BF0.unkC0 = p;
                gUnknown_03001BF0.index = 0;
                sub_8019A7C();
            }
        }
    }
}

void Player_8019858(Player *p)
{
    PlayerSpriteInfo *psiBody;
    SpriteTransform *tf;
    SomeSubStruct_3001BF0 *temp_r3;
    Sprite2 *s;

    temp_r3 = &gUnknown_03001BF0.unk0[gUnknown_03001BF0.index];
    psiBody = p->spriteInfoBody;
    tf = &psiBody->tf;
    s = &psiBody->s;
    gUnknown_03001BF0.index = (u8)((gUnknown_03001BF0.index + 1) & 7);
    temp_r3->qWorldX = p->qWorldX;
    temp_r3->qWorldY = p->qWorldY;
    temp_r3->frameFlags = s->frameFlags;
    temp_r3->moveState = p->moveState;
    temp_r3->anim2 = p->charFlags.anim2;
    temp_r3->rotation = tf->rotation;
    temp_r3->state1 = p->charFlags.state1;
    temp_r3->animSpeed = s->animSpeed;
}

void Task_AfterImages(void)
{
    SomeSubStruct_3001BF0 *subStrc;
    AfterImages *afterImgs = TASK_DATA(gCurTask);
    Sprite2 *s;
    u32 unkVal;

    if (!gUnknown_03001BF0.unkC0->charFlags.boostIsActive) {
        return;
    }
    if (gStageData.unk85) {
        return;
    }
    if ((gStageData.zone == ZONE_EXTRA) && (gPlayers[PLAYER_1].moveState & MOVESTATE_DEAD)) {
        return;
    }

    subStrc = &gUnknown_03001BF0.unk0[((gUnknown_03001BF0.index + 8 - afterImgs->unk3C) % 8u & 6)];
    if (afterImgs->unk3C == 6) {
        afterImgs->unk3C = 2;
    } else {
        afterImgs->unk3C += 2;
    }

    s = &afterImgs->s;
    s->anim = subStrc->anim2;
    s->variant = subStrc->state1;
    s->animSpeed = subStrc->animSpeed;
    s->frameFlags = subStrc->frameFlags | 0x40000;
    s->x = I(subStrc->qWorldX) - gCamera.x;
    s->y = I(subStrc->qWorldY) - gCamera.y;
    afterImgs->tf.rotation = (u16)subStrc->rotation;
    afterImgs->tf.x = s->x;
    afterImgs->tf.y = s->y;
    UpdateSpriteAnimation((Sprite *)s);

    if (0x20 & s->frameFlags) {
        s->frameFlags = s->frameFlags & ~0x1F;
        s->frameFlags |= (u8)(gNextFreeAffineIndex++ | 0x20);
        if (subStrc->moveState & 1) {
            afterImgs->tf.qScaleX = +Q(1);
        } else {
            afterImgs->tf.qScaleX = -Q(1);
        }

        if (subStrc->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            afterImgs->tf.qScaleX = -afterImgs->tf.qScaleX;
        }
        TransformSprite((Sprite *)s, &afterImgs->tf);
    } else {
        s->frameFlags &= ~0x3F;
        if (subStrc->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            SPRITE_FLAG_SET(s, Y_FLIP);
        } else {
            SPRITE_FLAG_CLEAR(s, Y_FLIP);
        }
    }
    if (gStageData.unk4 == 1) {
        if (gStageData.unkBC & 1) {
            s->frameFlags |= 0x80;
        } else {
            s->frameFlags &= ~0x80;
        }
        if (2 & gStageData.unkBC) {
            unkVal = 0;
        }
    } else {
        s->frameFlags &= ~0x80;
        unkVal = 1;
    }
    if (unkVal != 0) {
        DisplaySprite((Sprite *)s);
    }
}

void Player_BoostModeEngage(Player *p) { p->charFlags.boostIsActive = TRUE; }

void Player_BoostModeDisengage(Player *p)
{
    p->charFlags.boostIsActive = FALSE;
    p->boostEffectCounter = 0;
}

void TaskDestructor_AfterImages(struct Task *t) { }

void sub_8019A7C(void)
{
    SomeSubStruct_3001BF0 *var_r1 = &gUnknown_03001BF0.unk0[0];
    s16 i;

    for (i = 0; i < (s32)ARRAY_COUNT(gUnknown_03001BF0.unk0); i++, var_r1++) {
        var_r1->qWorldX = 0;
        var_r1->qWorldY = 0;
        var_r1->frameFlags = 0;
        var_r1->moveState = 0;
        var_r1->anim2 = 0;
        var_r1->rotation = 0;
        var_r1->state1 = 0;
        var_r1->animSpeed = 0x10;
    }
}

/* The colour list an animation starts in (its first "colors" step; COLORS_NONE: its pictures' own). */
u16 RetrieveInitialAnimationPalette(u16 animId)
{
    SpriteStoreAnim a;
    if (!SpriteStore_GetAnim(animId, &a)) {
        return COLORS_NONE;
    }
    return a.colors;
}




































void sub_801AC58(Player *p, u16 arg1)
{
    PlayerSpriteInfo *temp_r2;
    s16 var_r0;

    Player_800D880(p);
    temp_r2 = p->spriteInfoBody;
    temp_r2->s.frameFlags &= ~0x4000;
    sub_8012FA0(p);

    if (arg1 == 1) {
        if (p->qSpeedGround == 0) {
            p->charFlags.anim0 = 0xB6;
        } else {
            p->charFlags.anim0 = 0xB7;
        }
    } else if (p->qSpeedGround == 0) {
        p->charFlags.anim0 = 0xB4;
    } else {
        p->charFlags.anim0 = 0xB5;
    }

    Player_EnterStateNow(p, "shared.standing_attack_update");
}

void sub_801ACBC(Player *p, u16 arg1)
{
    Player_800D880(p);
    p->spriteInfoBody->s.frameFlags &= ~0x4000;
    sub_8012FA0(p);
    p->moveState |= MOVESTATE_IN_AIR;

    if (arg1 == 1) {
        p->charFlags.anim0 = 0xBA;
    } else {
        p->charFlags.anim0 = 0xB9;
    }

    Player_EnterStateNow(p, "shared.airborne_keep_anim");
}



void sub_801ADC0(Player *p)
{
    p->charFlags.anim0 = 0xC3;
    p->qSpeedGround = 0;
    p->qCamOffsetY = 0;
    p->idleAndCamCounter = 0x28;
    Player_EnterStateNow(p, "cream.water_float_look_up");
}



















void sub_801BAFC(Player *p)
{
    if (p->charFlags.anim0 == 0xDA) {
        if (p->spriteInfoBody->s.frameFlags & 0x4000) {
            if (p->moveState & 1) {
                p->moveState = p->moveState & ~1;
            } else {
                p->moveState = p->moveState | 1;
            }
            p->charFlags.anim0 = 0xD9;
        }
    } else {
        if (DPAD_LEFT & p->keyInput) {
            if (!(p->moveState & 1)) {
                p->charFlags.anim0 = 0xDA;
            }
            p->qSpeedAirX -= 0x20;
        } else if (DPAD_RIGHT & p->keyInput) {
            if (p->moveState & 1) {
                p->charFlags.anim0 = 0xDA;
            }
            p->qSpeedAirX += 0x20;
        }
    }
    if (ABS(p->qSpeedAirX) < 8) {
        p->qSpeedAirX = 0;
    } else if (ABS(p->qSpeedAirX) > Q(3)) {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX = -Q(3);
        } else {
            p->qSpeedAirX = +Q(3);
        }
    } else {
        if (p->qSpeedAirX < 0) {
            p->qSpeedAirX += 8;
        } else {
            p->qSpeedAirX -= 8;
        }
    }
    if ((p->unk14C.arr_s16[0] != 0) && (p->keyInput2 & gStageData.buttonConfig.attack)) {
        p->unk148.arr_u8[3] = 0x3C;
        p->charFlags.anim0 = 0xD9;
        Player_ShowSlot(p, MOD_SLOT_SWIM_DASH);
        p->charFlags.state1 = 1;
        Player_PlaySong(p, SE_538);
        if (p->moveState & 1) {
            p->qSpeedAirX = -Q(3);
        } else {
            p->qSpeedAirX = +Q(3);
        }
    }

    p->qSpeedAirY = (p->qSpeedAirY < Q(0.5)) ? (p->qSpeedAirY + 24) : (p->qSpeedAirY - 24);

    if (gCamera.unk40 > 0) {
        gCamera.unk40 -= 2;
    } else if (gCamera.unk40 < 0) {
        gCamera.unk40 += 4;
    }
}






void sub_801BE40(Player *p)
{
    u32 temp_r1;

    temp_r1 = p->moveState;
    if (2 & temp_r1) {
        p->moveState = temp_r1 & ~2;
        Player_8012FE0(p);
    }
    p->unk14C.arr_s16[0] = 0x186;
    p->charFlags.SA2_LABEL(unk61) = 1;
    p->qSpeedAirY = 0;
    p->charFlags.anim0 = 0xCE;
    Player_BoostModeDisengage(p);
    p->moveState = (p->moveState | 0x20040004) & ~8;
    ModPlayerState_Enter(p, "tails.fly_update");
}





void sub_801C00C(Player *p)
{
    s16 temp_r1;
    s16 var_r0;

    p->unk90 = (s32)p->unk90 >> 1;
    sub_8014940(p);
    temp_r1 = p->qSpeedAirX;
    if ((s32)temp_r1 < -0x80) {
        var_r0 = -0x80;
        goto block_4;
    }
    if ((s32)temp_r1 > 0x80) {
        var_r0 = 0x80;
    block_4:
        p->qSpeedAirX = var_r0;
    }
    if ((sub_8015064(p) << 0x10) == 0) {
        sub_8016D30(p);
        sub_8016EB0(p);
        Player_80149E4(p);
        sub_8017004(p);
    }
}



void sub_801C110(Player *p)
{
    s16 sp0;
    s16 qWorldX = I(p->qWorldX);
    s16 qWorldY = I(p->qWorldY);
    IsInWater(qWorldX, qWorldY, &sp0);
    if ((p->qWorldY + p->qSpeedAirY) <= Q(sp0 + 4)) {
        p->qSpeedAirY = 0;
    }
}

void sub_801C14C(Player *p)
{
    if (!(p->moveState & MOVESTATE_80) && (p->unk14C.arr_s16[0] != 0)) {
        switch (p->unkC & 0x180) { /* irregular */
            case 0x0:
                ModPlayerState_Enter(p, "tails.fly_update");
                break;
            case 0x80:
                ModPlayerState_Enter(p, "tails.hover_update");
                break;
            case 0x100:
                ModPlayerState_Enter(p, "tails.high_fly_update");
                break;
            case 0x180:
                ModPlayerState_Enter(p, "tails.attack_fly_update");
                break;
        }
        Player_StopSong(p, SE_538);
        Player_PlayOrContinueEvent(p, MOD_SND_FLY, SE_TAILS__FLYING);
    }
}






// TODO: Fix gotos.
void sub_801C4A0(Player *p)
{
    u8 sp0;
    s32 sp4;
    s32 var_r0;
    s32 var_r0_3;
    s32 var_r4;
    s32 var_r6;
    s32 var_r6_2;

    if ((s8)p->unk148.arr_u8[1] >= 0) {
        if (0x20 & p->moveState) {
            goto block_52;
        }
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        if (p->charFlags.anim0 != 0xEE) {
            p->charFlags.anim0 = 0xEF;
        }

        if ((DPAD_UP & p->keyInput) && (ModChar_IsSlotAnim(p, MOD_SLOT_WALL_CLIMB_2, p->charFlags.anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_WALL_CLIMB_3, p->charFlags.anim2))) {
            p->moveState = p->moveState & ~MOVESTATE_20000000;
            p->unk5B = (p->unk5B + 1) & 0xF;
            var_r6_2 = Q(p->spriteOffsetY);
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r6_2 = -var_r6_2;
            }
            p->qWorldY -= var_r6_2;
            sp4 = (s32)0;
            var_r4 = sub_801C884(p);
            p->qWorldY += var_r6_2;
            if (var_r4 > 2) {
                sub_801DE1C(p);
                return;
            }
            if (var_r4 > 0) {
                p->unk26 = sp0;
                p->qSpeedGround = 0;
                p->qSpeedAirX = 0;
                p->qSpeedAirY = 0;
                p->charFlags.anim0 = 0xE9;
                Player_8012FE0(p);
                p->qWorldY += 0xFFFFFB00;
                var_r0 = p->moveState | 4;
                p->moveState = var_r0 & ~MOVESTATE_20000000;
                Player_EnterStateNow(p, "knuckles.glide_drop_fall");
                return;
            }
            p->charFlags.anim0 = 0xEF;
            p->charFlags.state1 = (u16)0;
            if (p->unk5B == 1) {
                Player_StopSong(p, SE_KNUCKLES__WALL_CLIMBING);
                Player_PlaySong(p, SE_KNUCKLES__WALL_CLIMBING);
            }
            if (var_r4 < 0) {
                return;
            }
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                p->qWorldY += Q(9);
                var_r4 = sub_8011024(3, p, &sp0, NULL);
                p->qWorldY -= Q(9);
            } else {
                p->qWorldY -= Q(9);
                var_r4 = sub_8011024(2, p, &sp0, NULL);
                p->qWorldY += Q(9);
            }
            if (var_r4 < 0) {
                if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                    p->qWorldY += (var_r4 + 1) << 8;
                } else {
                    p->qWorldY -= (var_r4 + 1) << 8;
                }
                var_r4 = 0;
            } else {
                s32 qSpeedAirY;
                if (p->moveState & MOVESTATE_80) {
                    qSpeedAirY = Q(0.50);
                } else {
                    qSpeedAirY = Q(0.75);
                }
                p->qSpeedAirY = -qSpeedAirY;
                var_r4 = 0;
            }
        } else if ((p->keyInput & DPAD_DOWN) && (ModChar_IsSlotAnim(p, MOD_SLOT_WALL_CLIMB_2, p->charFlags.anim2) || ModChar_IsSlotAnim(p, MOD_SLOT_WALL_CLIMB_3, p->charFlags.anim2))) {
            p->moveState = p->moveState & ~MOVESTATE_20000000;
            p->unk5B = (p->unk5B + 1) & 0xF;
            var_r6_2 = Q(p->spriteOffsetY);
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r6_2 = -var_r6_2;
            }
            p->qWorldY += var_r6_2;
            var_r4 = sub_801C884(p);
            p->qWorldY -= var_r6_2;
            if (var_r4 > 0) {
                p->charFlags.anim0 = 0xE9;
                Player_8012FE0(p);
                p->qWorldY -= Q(5);
                p->moveState |= 4;

                p->moveState &= ~MOVESTATE_20000000;
                Player_EnterStateNow(p, "knuckles.glide_drop_fall");
                return;
            } else {
                if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                    var_r4 = sub_8011024(2, p, &sp0, NULL);
                } else {
                    var_r4 = sub_8011024(3, p, &sp0, NULL);
                }

                if (var_r4 < 0) {
                    if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
                        goto block_50;
                    } else {
                        var_r0_3 = p->qWorldY - Q(var_r4);
                        goto block_51;
                    }
                } else {
                    p->charFlags.anim0 = 0xEF;
                    p->charFlags.state1 = 1;
                    {
                        s32 qSpeedAirY;
                        if (p->moveState & MOVESTATE_80) {
                            qSpeedAirY = Q(0.50);
                        } else {
                            qSpeedAirY = Q(0.75);
                        }
                        p->qSpeedAirY = +qSpeedAirY;

                        if (p->unk5B == 1) {
                            Player_StopSong(p, SE_KNUCKLES__WALL_CLIMBING);
                            Player_PlaySong(p, SE_KNUCKLES__WALL_CLIMBING);
                        }
                        goto block_47;
                    }
                }
            }
            var_r4 = 1;
        } else {
            p->unk5B = 0;
            var_r4 = sub_801C884(p);
        }

        if (var_r4 <= 0) {
        block_47:
            if (!(p->keyInput & DPAD_VERTICAL) || ModChar_IsSlotAnim(p, MOD_SLOT_WALL_ATTACH, p->charFlags.anim2)) {
                var_r4 = sub_8011024(3, p, &sp0, NULL);
                if (var_r4 < 0) {
                block_50:
                    var_r0_3 = p->qWorldY + (var_r4 << 8);
                block_51:
                    p->qWorldY = var_r0_3;
                    p->unk26 = sp0;
                    p->qSpeedGround = 0;
                    p->qSpeedAirX = 0;
                    p->qSpeedAirY = 0;
                block_52:
                    p->charFlags.anim0 = 0xE9;
                    Player_8012FE0(p);
                    p->qWorldY += 0xFFFFFB00;
                    var_r0 = p->moveState | 4;

                    p->moveState = var_r0 & ~MOVESTATE_20000000;
                    Player_EnterStateNow(p, "knuckles.glide_drop_fall");
                    return;
                }
                if (!ModChar_IsSlotAnim(p, MOD_SLOT_WALL_ATTACH, p->charFlags.anim2) || (p->spriteInfoBody->s.frameFlags & 0x4000)) {
                    p->charFlags.anim0 = 0xEF;
                    p->charFlags.anim1 = -1;
                }
            }
        } else {
            goto block_52;
        }

        if (p->keyInput2 & gStageData.buttonConfig.jump) {
            if ((p->unkC & 0x1800) == 0x1000) {
                if (p->moveState & 1) {
                    if (DPAD_LEFT & p->keyInput) {
                        ModPlayerState_Enter(p, "knuckles.wall_spin_dash");
                    } else {
                        ModPlayerState_Enter(p, "knuckles.wall_climb_jump_off");
                    }
                } else if (DPAD_RIGHT & p->keyInput) {
                    ModPlayerState_Enter(p, "knuckles.wall_spin_dash");
                } else {
                    ModPlayerState_Enter(p, "knuckles.wall_climb_jump_off");
                }
            } else {
                ModPlayerState_Enter(p, "knuckles.wall_climb_jump_off");
            }
        }
    } else {
        p->charFlags.anim0 = 0xE9;
        Player_8012FE0(p);
        p->qWorldY += 0xFFFFFB00;
        p->moveState = (p->moveState | MOVESTATE_IN_AIR) & ~MOVESTATE_20000000;
        Player_EnterStateNow(p, "knuckles.glide_drop_fall");
    }
}

s32 sub_801C884(Player *p)
{
    u8 rotation;
    s32 res;

    if (p->moveState & 1) {
        s32 qWorldX = I(p->qWorldX) - 2;
        res = PlayerBox_WallTest(p, qWorldX - p->spriteOffsetX, I(p->qWorldY), p->layer, -8, &rotation);
        if (1 & rotation) {
            p->unk26 = +0x40;
        } else {
            p->unk26 = rotation;
        }
    } else {
        s32 qWorldX = I(p->qWorldX) + 2;
        res = PlayerBox_WallTest(p, qWorldX + p->spriteOffsetX, I(p->qWorldY), p->layer, +8, &rotation);
        if (!(1 & rotation)) {
            p->unk26 = rotation;
        } else {
            p->unk26 = -0x40;
        }
    }
    return res;
}


// TODO: Fake-match!

// TODO: Fix gotos!


void sub_801CCB4(Player *p)
{
    s16 temp_r0;
    s16 temp_r0_2;
    u32 temp_r1;
    u8 *temp_r5;

    p->moveState &= ~2;
    Player_MoveShape(p, MOD_SHAPE_GLIDE, PLAYER_BOX_ANCHOR_CENTRE);
    p->qSpeedAirY += Q(1.5);
    if (p->qSpeedAirY < 0) {
        p->qSpeedAirY = 0;
    }
    p->qSpeedGround = 0x300;
    temp_r1 = p->moveState;
    if (temp_r1 & 0x80) {
        p->qSpeedGround >>= 1;
    }
    if (temp_r1 & 1) {
        p->qSpeedAirX = p->qSpeedGround = -p->qSpeedGround;
        p->unk148.arr_u8[0] = 0x80;
    } else {
        p->qSpeedAirX = (s16)(u16)p->qSpeedGround;
        p->unk148.arr_u8[0] = 0;
    }
    p->unk26 = 0;
    p->unk148.arr_u8[2] = 0;
    Player_BoostModeDisengage(p);
    p->unk148.arr_u8[2] |= 4;
    p->moveState |= 0x40004;
}

// TODO: Fake-match!

void sub_801CE94(Player *p)
{
    Player *temp_r5;
    u32 var_r0;
    u32 var_r3;

    temp_r5 = GET_SP_PLAYER_V1(PLAYER_2);
    var_r3 = 0;
    if (p->keyInput2 & gStageData.buttonConfig.jump) {
        var_r3 = (u32)(0 - (p->moveState & 0x02000000)) >> 0x1F;
    }
    if (!(p->keyInput & gStageData.buttonConfig.jump) && !(p->moveState & 0x02000000)) {
        var_r3 = 1;
    }
    if (var_r3 != 0) {
        if (p->qSpeedAirX <= 0) {
            p->moveState = p->moveState | 1;
        } else {
            p->moveState = p->moveState & ~1;
        }

        p->qSpeedAirX >>= 2;
        ModPlayerState_Enter(p, "knuckles.glide_drop");
        return;
    }
    sub_801CF4C(p);
    if (p->moveState & 0x02000000) {
        temp_r5->qWorldX = p->qWorldX + p->qSpeedAirX;
        temp_r5->qWorldY = p->qWorldY + p->qSpeedAirY;
    }
}

void sub_801CF4C(Player *p)
{
    s8 temp_r1;
    u32 temp_r2;
    u8 var_r4;

    var_r4 = p->unk148.arr_u8[0];
    temp_r2 = p->moveState & ~0x41;
    p->moveState = temp_r2;
    temp_r1 = (s8)var_r4;
    if (!(temp_r1 & 0x7F)) {
        p->charFlags.anim0 = 0xE7;
        if ((u8)temp_r1 == 0x80) {
            p->moveState = temp_r2 | 1;
        }
    } else {
        if ((s32)temp_r1 < 0) {
            var_r4 = 0 - temp_r1;
        }
        p->charFlags.anim0 = 0xE8;
        Player_ShowSlot(p, MOD_SLOT_GLIDE_TURN);
        p->charFlags.state1 = (u16)((u32)(var_r4 & 0x7F) >> 5);
    }
}

void sub_801CFA4(Player *p)
{
    s32 temp_r2;
    s8 temp_r1;
    s8 var_r4;

    var_r4 = p->unk148.arr_u8[0];
    p->moveState &= ~0x41;
    if (!(var_r4 & 0x7F)) {
        p->charFlags.anim0 = 0xF3;

        if ((u8)var_r4 == 0x80) {
            p->moveState |= 1;
        }
    } else {
        if (var_r4 < 0) {
            var_r4 = -var_r4;
        }
        p->charFlags.anim0 = 0xE8;
        Player_ShowSlot(p, MOD_SLOT_GLIDE_TURN);
        p->charFlags.state1 = (s16)((u32)(var_r4 & 0x7F) >> 5);
    }
}


void sub_801D0E8(Player *p)
{
    u32 var_r5;

    var_r5 = 0;
    if (p->keyInput2 & gStageData.buttonConfig.jump) {
        var_r5 = (u32)(0 - (p->moveState & 0x02000000)) >> 0x1F;
    }

    if (!(p->keyInput & gStageData.buttonConfig.jump) && !(0x02000000 & p->moveState)) {
        var_r5 = 1;
    }
    if (0x80 & p->moveState) {
        var_r5 = 1;
    }
    if (var_r5 != 0) {
        if (p->qSpeedAirX <= 0) {
            p->moveState = p->moveState | 1;
        } else {
            p->moveState = p->moveState & ~1;
        }
        p->qSpeedAirX >>= 2;
        ModPlayerState_Enter(p, "knuckles.glide_drop");
        return;
    }
    sub_801D16C(p);
}

void sub_801D16C(Player *p)
{
    u32 temp_r2;
    s8 var_r4;

    var_r4 = p->unk148.arr_u8[0];
    p->moveState &= ~0x41;
    if (!(var_r4 & 0x7F)) {
        p->charFlags.anim0 = 0xEC;

        if ((u8)var_r4 == 0x80) {
            p->moveState |= 1;
        }
    } else {
        if (var_r4 < 0) {
            var_r4 = 0 - var_r4;
        }
        p->charFlags.anim0 = 0xE8;
        Player_ShowSlot(p, MOD_SLOT_GLIDE_TURN);
        p->charFlags.state1 = (u16)((u32)(var_r4 & 0x7F) >> 5);
        ModPlayerState_Enter(p, "knuckles.glide_update");
    }
}

// TODO: Fake-match
void Player_801D1D0(Player *p)
{
    u32 var_r0;
    s8 var_r2;
    s32 max;
    s32 qVariant;
    s32 qSpeedGround;

    qSpeedGround = ABS(p->qSpeedGround);

    var_r2 = p->unk148.arr_u8[0];
    if (qSpeedGround < Q(3)) {
        qSpeedGround += 6;
    } else if ((qSpeedGround < Q(15)) && !(0x7F & var_r2)) {
        qSpeedGround += 3;
    }

    if (p->moveState & MOVESTATE_80) {
        max = Q(3);
        if (qSpeedGround > max) {
            qSpeedGround -= 9;
            if (qSpeedGround < max) {
                qSpeedGround = max;
            }
        }
    }
    if (((p->unk148.arr_u8[0] + 0x40) << 0x18) <= 0) {
        p->qSpeedGround = -qSpeedGround;
    } else {
        p->qSpeedGround = +qSpeedGround;
    }

    if (DPAD_LEFT & p->keyInput) {
        if ((u8)var_r2 != 0x80) {
            if (var_r2 < 0) {
                var_r2 = -var_r2;
            }
            var_r2 += 2;
        }
    } else if (DPAD_RIGHT & p->keyInput) {
        if (var_r2 != 0) {
            if (var_r2 > 0) {
                var_r2 = -var_r2;
            }
            var_r2 += 2;
        }
    } else {
        if (0x7F & var_r2) {
            var_r2 += 2;
        }
    }
    p->unk148.arr_u8[0] = var_r2;

    var_r0 = (u8)var_r2;
    qVariant = COS_24_8((var_r0)*4);
    p->qSpeedAirX = Q_MUL(qVariant, qSpeedGround);

    if (p->qSpeedAirY < Q(0.5)) {
        p->qSpeedAirY += 24;
    } else {
        p->qSpeedAirY -= 24;
    }

    if (gCamera.unk40 > 0) {
        gCamera.unk40 -= 2;
    } else if (gCamera.unk40 < 0) {
        gCamera.unk40 += 4;
    }
}

bool16 sub_801D2FC(Player *p)
{
    sub_8012634(p);
    if (!(4 & p->unk148.arr_u8[2])) {
        if (p->qSpeedAirX <= 0) {
            p->moveState |= MOVESTATE_FACING_LEFT;
        } else {
            p->moveState &= ~MOVESTATE_FACING_LEFT;
        }
        if ((((u8)((p->unk26 + 0x20) & (~0x3F)))) != 0) {
            if (((s8)(p->unk148.arr_u8[0] + 0x40)) <= 0) {
                p->moveState |= MOVESTATE_FACING_LEFT;
            } else {
                p->moveState &= ~MOVESTATE_FACING_LEFT;
            }
            p->qSpeedAirY = 0;
            sub_8012BA4(p);
            ModPlayerState_Enter(p, "shared.ground");
        } else {
            ModPlayerState_Enter(p, "knuckles.glide_ground_slide");
            p->charFlags.anim0 = 0xEA;
            p->moveState &= ~MOVESTATE_IN_AIR;
            Player_MoveShape(p, MOD_SHAPE_GLIDE, PLAYER_BOX_ANCHOR_FEET);
            Player_PlaySong(p, SE_GROUND_SLIDE);
        }

        return TRUE;
    } else if (0x40 & p->unk148.arr_u8[2]) {
        if (((s8)p->unk148.arr_u8[1]) >= 0) {
            sub_801D3F0(p);
            p->qSpeedGround = 0;
            p->qSpeedAirX = 0;
            p->qSpeedAirY = 0;
            ModPlayerState_Enter(p, "knuckles.wall_attach");
        }
        return TRUE;
    }
    return FALSE;
}

PlayerPhysEvent PlayerPhys_GlideCheck(Player *p)
{
    u32 sp8;
    s32 temp_r0;
    s32 qWorldX, qWorldY;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;

    if ((s32)((p->unk148.arr_u8[0] + 0x40) << 0x18) <= 0) {
        p->moveState |= 1;
        temp_r0 = PlayerPhys_Sensor(0, p, NULL, &sp8, &ev);
        if (temp_r0 != (s32)sp8) {
            return PLAYER_PHYS_EV_GLIDE_DROP;
        }
        if (temp_r0 == 0) {
            return ev;
        }

        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            qWorldY = I(p->qWorldY);
            qWorldY -= 1;
            qWorldY -= p->spriteOffsetY;
            qWorldX = I(p->qWorldX);
            qWorldX -= 1;
            qWorldX -= p->spriteOffsetX;
            if (SA2_LABEL(sub_801E4E4)(qWorldY, qWorldX, p->layer, -8, NULL, SA2_LABEL(sub_801EE64)) >= 0) {
                goto blk0;
            } else {
                goto blk;
            }
        } else {
            s32 qWorldX2, qWorldY2;
            qWorldY2 = I(p->qWorldY);
            qWorldY2 += 1;
            qWorldY2 += p->spriteOffsetY;
            qWorldX2 = I(p->qWorldX);
            qWorldX2 -= 1;
            qWorldX2 -= p->spriteOffsetX;
            if (SA2_LABEL(sub_801E4E4)(qWorldY2, qWorldX2, p->layer, 8, NULL, SA2_LABEL(sub_801EE64)) >= 0) {
            blk0:
                p->qWorldX -= Q(temp_r0);
            } else {
                goto blk;
            }
        }
    } else {
        p->moveState &= ~1;

        temp_r0 = PlayerPhys_Sensor(1, p, NULL, &sp8, &ev);
        if (temp_r0 == (s32)sp8) {
            if (temp_r0 != 0) {
                if (!(p->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
                    s32 qWorldX2, qWorldY2;
                    qWorldY2 = I(p->qWorldY);
                    qWorldY2 += 1;
                    qWorldY2 += p->spriteOffsetY;
                    qWorldX2 = I(p->qWorldX);
                    qWorldX2 += 1;
                    qWorldX2 += p->spriteOffsetX;
                    if (SA2_LABEL(sub_801E4E4)(qWorldY2, qWorldX2, p->layer, 8, NULL, SA2_LABEL(sub_801EE64)) < 0) {
                    blk:
                        return PLAYER_PHYS_EV_GLIDE_DROP;
                    } else {
                        p->qWorldX += Q(temp_r0);
                    }
                } else {
                    p->qWorldX += Q(temp_r0);
                }
            }
        } else {
            goto blk;
        }
    }
    return ev;
}

void sub_801D3F0(Player *p) { PlayerPhys_ApplyEvent(p, PlayerPhys_GlideCheck(p)); }

void sub_801D550(Player *p)
{
    s16 temp_r1_2;
    u16 temp_r0;
    u16 temp_r0_2;
    u16 temp_r1;

    temp_r1 = p->qSpeedAirX;
    if ((s32)(s16)p->qSpeedAirX <= 0) {
        p->qSpeedAirX += 24;
        if (p->qSpeedAirX < 0) {
            sub_801DD68(p);
            return;
        }
    } else {
        p->qSpeedAirX -= 24;
        if (p->qSpeedAirX > 0) {
            sub_801DD68(p);
            return;
        }
    }

    if (p->moveState & 4) {
        ModPlayerState_Enter(p, "knuckles.glide_drop");
    } else {
        p->qSpeedGround = 0;
        p->qSpeedAirX = 0;
        p->qSpeedAirY = 0;
        sub_8012BA4(p);
        p->unk4E = 0xF;
        Player_EnterStateNow(p, "shared.ground");
        sub_8012EA8(p);
        ModPlayerState_Enter(p, "shared.ground");
    }
}



















void sub_801DC60(Player *p)
{
    u32 var_r0;
    u32 var_r4;

    var_r4 = 0;
    if (p->keyInput2 & gStageData.buttonConfig.jump) {
        var_r4 = (u32)(0 - (p->moveState & 0x02000000)) >> 0x1F;
    }
    if (!(p->keyInput & gStageData.buttonConfig.jump) && !(p->moveState & 0x02000000)) {
        var_r4 = 1;
    }
    if (var_r4 != 0) {
        if (p->qSpeedAirX <= 0) {
            p->moveState = p->moveState | 1;
        } else {
            p->moveState = p->moveState & ~1;
        }

        p->qSpeedAirX >>= 2;
        ModPlayerState_Enter(p, "knuckles.glide_drop");
        return;
    }
    sub_801CFA4(p);
}




void sub_801DD68(Player *p)
{
    u8 sp;
    s32 var_r2;

    sub_8012634(p);
    var_r2 = sub_8012E18(1, p, &sp, NULL);
    if (var_r2 <= 0xB) {
        if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
            var_r2 = 0 - var_r2;
        }
        p->qWorldY += var_r2 << 8;
        p->unk26 = sp;
        return;
    }
    if (!(p->moveState & 0x20)) {
        p->charFlags.anim0 = 0xE9;
        Player_8012FE0(p);
        p->qWorldY += 0xFFFFFB00;
        p->moveState = (p->moveState | MOVESTATE_IN_AIR) & ~MOVESTATE_20000000;
        Player_EnterStateNow(p, "knuckles.glide_drop_fall");
    }
}


void sub_801DE1C(Player *p)
{
    PlayerSpriteInfo *temp_r2;
    s32 var_r0;
    u32 temp_r0;

    p->charFlags.anim0 = 0xF5;
    temp_r0 = p->moveState & ~MOVESTATE_20000000;
    p->moveState = temp_r0;
    if (temp_r0 & 0x10000) {
        p->qWorldY += Q(p->spriteOffsetY);
    } else {
        p->qWorldY -= Q(p->spriteOffsetY);
    }
    p->spriteInfoBody->s.frameFlags &= ~0x4000;
    p->unk148.arr_u8[0] = 0;
    Player_EnterStateNow(p, "knuckles.wall_climb_over_ledge");
}


void sub_801DEE4(Player *p)
{
    p->charFlags.anim0 = 0xF2;
    p->qSpeedGround = 0;
    p->qCamOffsetY = 0;
    p->idleAndCamCounter = 0x28;
    Player_EnterStateNow(p, "knuckles.water_float_look_up");
}






























void sub_801EBC0(s16 arg0, Player *p)
{
    if ((gStageData.taskCheese != NULL) && (p != NULL)) {
        ModCompanion_DispatchCommand(NULL, arg0, p);
    }
}


static void Task_CheeseLuaUpdate(void)
{
    ModCompanion_DispatchUpdate(NULL);
}

void Task_CheeseInit(void)
{
    Cheese *cheese = TASK_DATA(gCurTask);
    const char *compId = ModChar_GetPlayerCompanion(cheese->player);
    ModCompanion_DispatchInit(compId, cheese->player);
    gCurTask->main = Task_CheeseLuaUpdate;
}































// TODO: Fake-match!


void CreateCheeseIfPlayerIsCream(Player *p)
{
    const char *compId = ModChar_GetPlayerCompanion(p);
    if ((gStageData.taskCheese == NULL) && ModCompanion_HasLua(compId)) {
        Cheese *cheese;
        gStageData.taskCheese = TaskCreate(Task_CheeseInit, sizeof(Cheese), 0x3010U, 0U, TaskDestructor_Cheese);
        cheese = TASK_DATA(gStageData.taskCheese);
        memset(cheese, 0, sizeof(*cheese));
        cheese->qWorldX = p->qWorldX;
        cheese->qWorldY = p->qWorldY;
        cheese->player = p;
        cheese->unk54 = NULL;
    }
}

void TaskDestructor_Cheese(Task *t)
{
    (void)t;
    ModCompanion_OnTaskDestroy();
    gStageData.taskCheese = NULL;
}











bool32 sub_8020700(Sprite *s, s32 worldX, s32 worldY, s16 hbIndex, Player *p, s16 p5)
{
    s16 sp00[4];
    PlayerSpriteInfo *temp_r3;
    Sprite2 *sprPlayer;
    s32 playerWorldX, playerWorldY;

    temp_r3 = p->spriteInfoBody;
    sprPlayer = &temp_r3->s;
    if (p->moveState & 0x100) {
        return 0U;
    }

    if (s->hitboxes[hbIndex].index == -1) {
        return 0U;
    }

    if (temp_r3->s.hitboxes[p5].index == -1) {
        return 0U;
    }

    if (p5 == 0) {
        sp00[0] = -p->spriteOffsetX;
        sp00[1] = -p->spriteOffsetY;
        sp00[2] = +p->spriteOffsetX;
        sp00[3] = +p->spriteOffsetY;
    } else {
        sp00[0] = sprPlayer->hitboxes[p5].b.left;
        sp00[1] = sprPlayer->hitboxes[p5].b.top;
        sp00[2] = sprPlayer->hitboxes[p5].b.right;
        sp00[3] = sprPlayer->hitboxes[p5].b.bottom;
    }

    playerWorldX = I(p->qWorldX);
    playerWorldY = I(p->qWorldY);
    {
        int hangSlot = ModChar_StateSlot((int)p->charFlags.anim0);
        if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                playerWorldY -= 32;
            } else {
                playerWorldY += 32;
            }
        }
    }

    if (HB_COLLISION(worldX, worldY, s->hitboxes[hbIndex].b, playerWorldX, playerWorldY,
                     ((Rect16) { sp00[0], sp00[1], sp00[2], sp00[3] }))) {
        return TRUE;
    }

    return FALSE;
}

u32 sub_8020874(Sprite *s, s32 worldX, s32 worldY, s16 p3, Player *p, s16 p5, u8 p6)
{
    s16 spC[4];
    Sprite2 *temp_r6 = &p->spriteInfoBody->s;

    if ((p->moveState & 0x100) || (s->hitboxes[p3].index == -1) || (p->spriteInfoBody->s.hitboxes[p5].index == -1)) {
        return 0U;
    }

    if (p5 == 0) {
        spC[0] = -p->spriteOffsetX;
        spC[1] = -p->spriteOffsetY;
        spC[2] = +p->spriteOffsetX;
        spC[3] = +p->spriteOffsetY;
    } else {
        spC[0] = temp_r6->hitboxes[p5].b.left;
        spC[1] = temp_r6->hitboxes[p5].b.top;
        spC[2] = temp_r6->hitboxes[p5].b.right;
        spC[3] = temp_r6->hitboxes[p5].b.bottom;
    }

    return sub_8020A58(s, p3, worldX, worldY, (Rect16 *)&spC, p, p6);
}

u32 sub_8020950(Sprite *s, s32 worldX, s32 worldY, Player *p, u8 param4)
{
    s16 spC[4] = { -p->spriteOffsetX, -p->spriteOffsetY, +p->spriteOffsetX, +p->spriteOffsetY };
    s8 sp10;
    s32 var_r4;
    u32 temp_r0;
    u32 temp_r1;

    var_r4 = 0;
    if ((s->hitboxes[0].index == -1) || (MOVESTATE_DEAD & p->moveState)) {
        return 0U;
    }
    if ((MOVESTATE_COLLIDING_ENT & p->moveState) && (p->sprColliding == s)) {
        var_r4 = 1;
        p->moveState &= ~MOVESTATE_COLLIDING_ENT;
        p->moveState |= MOVESTATE_IN_AIR;
    }

    if (p->charFlags.anim0 == 206 || p->charFlags.anim0 == 207 || p->charFlags.anim0 == 208 || (p->charFlags.anim0 == 188)
        || (p->charFlags.anim0 == 189) || (p->charFlags.anim0 == 190)) {
        param4 = 1;
    }

    temp_r0 = sub_8020A58(s, 0, worldX, worldY, (Rect16 *)&spC, p, param4);
    if (temp_r0 != 0) {
        if (0x10000 & temp_r0) {
            p->moveState |= MOVESTATE_COLLIDING_ENT;
            p->moveState &= ~MOVESTATE_IN_AIR;
            p->sprColliding = s;
            if ((var_r4 == 0) && (s == NULL)) {
                p->qSpeedGround = p->qSpeedAirX;
            }
        }
    } else if (var_r4 != 0) {
        if (!(MOVESTATE_COLLIDING_ENT & p->moveState)) {
            p->moveState &= ~MOVESTATE_40;
            p->moveState |= MOVESTATE_IN_AIR;
            p->sprColliding = 0;
        }
    }
    return temp_r0;
}

u32 sub_8020A58(Sprite *s, s16 hbIndex, s32 worldX, s32 worldY, Rect16 *playerBox, Player *p, u8 param6)
{
    s32 var_r1;
    s32 var_r5;
    s32 midX;
    s32 midY;
    s32 playerX = I(p->qWorldX);
    s32 playerY = I(p->qWorldY);
    u32 var_r6 = 0;
    {
        int hangSlot = ModChar_StateSlot((int)p->charFlags.anim0);
        if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                playerY -= 32;
            } else {
                playerY += 32;
            }
        }
    }
    if (HB_COLLISION(worldX, worldY, s->hitboxes[hbIndex].b, playerX, playerY, (*playerBox))) {
        s32 var_r2 = ((s->hitboxes[hbIndex].b.left + s->hitboxes[hbIndex].b.right) >> 1) + worldX;
        midY = worldY + ((s->hitboxes[hbIndex].b.top + s->hitboxes[hbIndex].b.bottom) >> 1);
        if (var_r2 <= playerX) {
            var_r5 = (worldX + s->hitboxes[hbIndex].b.right) - (playerBox->left + playerX);
            var_r6 |= 0x40000;
        } else {
            var_r5 = (worldX + s->hitboxes[hbIndex].b.left) - (playerBox->right + playerX);
            var_r6 |= 0x80000;
        }
        if (midY > playerY) {
            midY = (worldY + s->hitboxes[hbIndex].b.top) - (playerY + playerBox->bottom);
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r1 = MIN(midY - 2, 0);
                var_r6 |= 0x20000;
            } else {
                var_r1 = MIN(midY + 5, 0);
                var_r6 |= 0x10000;
            }
        } else {
            midY = (worldY + s->hitboxes[hbIndex].b.bottom) - (playerY + playerBox->top);
            if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                var_r1 = MAX(midY - 5, 0);
                var_r6 |= 0x10000;
            } else {
                var_r1 = MAX(midY + 2, 0);
                var_r6 |= 0x20000;
            }
        }
        if (ABS(var_r5) < ABS(var_r1)) {
            var_r6 &= 0xC0000;
        } else {
            var_r6 &= 0x30000;
            if (var_r6 & 0x10000) {
                if ((p->qSpeedAirY < 0) && (param6 == 0)) {
                    return 0;
                }
                if ((!(p->moveState & MOVESTATE_IN_AIR)) && ((p->unk26 + 0x20) & 0x40)) {
                    p->qSpeedGround = 0;
                }
            }
        }
        var_r6 |= ((var_r5 << 8) & 0xFF00) | (midY & 0xFF);
        if (var_r6 & 0xC0000) {
            if (!(var_r6 & 0xFF00)) {
                var_r6 &= 0xFFF300FF;
            }
        } else {
            var_r6 &= 0xFFFF00FF;
        }
        if (!(var_r6 & 0x30000)) {
            var_r6 &= 0xFFFFFF00;
        }
    }

    return var_r6;
}

bool32 sub_8020CE0(Sprite *s, s32 worldX, s32 worldY, s16 hbIndex, Player *p)
{
    PlayerSpriteInfo *psiBody = p->spriteInfoBody; // r7
    Sprite2 *sprBody = &psiBody->s;
    s16 sp00[4] = { -p->spriteOffsetX, -p->spriteOffsetY, +p->spriteOffsetX, +p->spriteOffsetY };
    s16 playerWorldX;
    s16 playerWorldY;

    if (sub_802C080(p) == 0) {
        if ((s->hitboxes[hbIndex].index != -1) && (sprBody->hitboxes[0].index != -1)) {
            playerWorldX = I(p->qWorldX);
            playerWorldY = I(p->qWorldY);
            {
                int hangSlot = ModChar_StateSlot((int)p->charFlags.anim0);
                if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
                    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                        playerWorldY -= 32;
                    } else {
                        playerWorldY += 32;
                    }
                }
            }

            if (HB_COLLISION(worldX, worldY, s->hitboxes[hbIndex].b, playerWorldX, playerWorldY,
                             ((Rect16) { sp00[0], sp00[1], sp00[2], sp00[3] }))) {
                Player_8014550(p);
                return 1U;
            }
        }
    }

    return FALSE;
}

bool32 sub_8020E3C(Sprite *s, s32 worldX, s32 worldY, s16 hbIndex, Player *p)
{
    PlayerSpriteInfo *psiBody = p->spriteInfoBody; // r7
    Sprite2 *sprBody = &psiBody->s;
    s32 playerWorldX;
    s32 playerWorldY;

    if (!(p->moveState & 0x100)) {
        if ((s->hitboxes[hbIndex].index != -1) && (sprBody->hitboxes[1].index != -1)) {
            if (HB_COLLISION(worldX, worldY, s->hitboxes[hbIndex].b, I(p->qWorldX), I(p->qWorldY), sprBody->hitboxes[1].b)) {
                return 1U;
            }
        }
    }

    return FALSE;
}

bool32 sub_8020F30(Player *playerA, s16 hbIndexA, Player *playerB, s16 hbIndexB)
{
    s16 sp0[4];
    s16 sp4[4];
    PlayerSpriteInfo *temp_r3;
    PlayerSpriteInfo *temp_r4;
    Sprite2 *temp_r0;
    Sprite2 *sprBodyB;

    temp_r4 = playerB->spriteInfoBody;
    sprBodyB = &temp_r4->s;
    temp_r3 = playerA->spriteInfoBody;
    temp_r0 = &temp_r3->s;
    if (playerB->moveState & 0x100) {
        return FALSE;
    }
    if (temp_r0->hitboxes[hbIndexA].index == -1) {
        return FALSE;
    }

    if (temp_r4->s.hitboxes[hbIndexB].index == -1) {
        return FALSE;
    }

    if (hbIndexB == 0) {
        sp0[0] = -playerB->spriteOffsetX;
        sp0[1] = -playerB->spriteOffsetY;
        sp0[2] = +playerB->spriteOffsetX;
        sp0[3] = +playerB->spriteOffsetY;
    } else {
        sp0[0] = sprBodyB->hitboxes[hbIndexB].b.left;
        sp0[1] = sprBodyB->hitboxes[hbIndexB].b.top;
        sp0[2] = sprBodyB->hitboxes[hbIndexB].b.right;
        sp0[3] = sprBodyB->hitboxes[hbIndexB].b.bottom;
    }

    if (hbIndexA == 0) {
        sp4[0] = -playerA->spriteOffsetX;
        sp4[1] = -playerA->spriteOffsetY;
        sp4[2] = +playerA->spriteOffsetX;
        sp4[3] = +playerA->spriteOffsetY;
    } else {
        sp4[0] = temp_r0->hitboxes[hbIndexA].b.left;
        sp4[1] = temp_r0->hitboxes[hbIndexA].b.top;
        sp4[2] = temp_r0->hitboxes[hbIndexA].b.right;
        sp4[3] = temp_r0->hitboxes[hbIndexA].b.bottom;
    }

    if (HB_COLLISION(I(playerA->qWorldX), I(playerA->qWorldY), ((Rect16) { sp4[0], sp4[1], sp4[2], sp4[3] }), I(playerB->qWorldX),
                     I(playerB->qWorldY), ((Rect16) { sp0[0], sp0[1], sp0[2], sp0[3] }))) {
        return TRUE;
    }

    return FALSE;
}

s32 sub_80210BC(Player *playerA, s16 hbIndexA, Player *playerB, s16 hbIndexB)
{
    s16 rectB[4];
    s16 rectA[4];
    Sprite2 *sprBodyA;
    Sprite2 *sprBodyB;
    s32 playerAWorldX;
    s32 playerBWorldX;
    s32 playerAWorldY;
    s32 playerBWorldY;
    s32 var_r0;
    s32 dy;
    s32 dx;
    s32 result;
    s32 byteMaskFF00;

    sprBodyB = &playerB->spriteInfoBody->s;
    sprBodyA = &playerA->spriteInfoBody->s;
    result = 0;

    if (playerB->moveState & 0x100) {
        return result;
    }
    if (sprBodyA->hitboxes[hbIndexA].index == -1) {
        return result;
    }

    if (sprBodyB->hitboxes[hbIndexB].index == -1) {
        return result;
    }

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (hbIndexB == 0) {
            rectB[0] = -playerB->spriteOffsetX;
            rectB[1] = -playerB->spriteOffsetY;
            rectB[2] = +playerB->spriteOffsetX;
            rectB[3] = +playerB->spriteOffsetY;
        } else {
            rectB[0] = sprBodyB->hitboxes[hbIndexB].b.left;
            rectB[1] = sprBodyB->hitboxes[hbIndexB].b.top;
            rectB[2] = sprBodyB->hitboxes[hbIndexB].b.right;
            rectB[3] = sprBodyB->hitboxes[hbIndexB].b.bottom;
        }

        if (hbIndexA != 0) {
            rectA[0] = sprBodyA->hitboxes[hbIndexA].b.left;
            rectA[1] = sprBodyA->hitboxes[hbIndexA].b.top;
            rectA[2] = sprBodyA->hitboxes[hbIndexA].b.right;
            rectA[3] = sprBodyA->hitboxes[hbIndexA].b.bottom;
        } else {
            rectA[0] = -playerA->spriteOffsetX;
            rectA[1] = -playerA->spriteOffsetY;
            rectA[2] = +playerA->spriteOffsetX;
            rectA[3] = +playerA->spriteOffsetY;
        }
    } else {
        rectB[0] = -playerB->spriteOffsetX;
        rectB[1] = -playerB->spriteOffsetY;
        rectB[2] = +playerB->spriteOffsetX;
        rectB[3] = +playerB->spriteOffsetY;

        rectA[0] = -playerA->spriteOffsetX;
        rectA[1] = -playerA->spriteOffsetY;
        rectA[2] = +playerA->spriteOffsetX;
        rectA[3] = +playerA->spriteOffsetY;
    }

    playerBWorldX = I(playerB->qWorldX);
    playerBWorldY = I(playerB->qWorldY);
    playerAWorldX = I(playerA->qWorldX);
    playerAWorldY = I(playerA->qWorldY);

    if (HB_COLLISION(playerAWorldX, playerAWorldY, ((Rect16) { rectA[0], rectA[1], rectA[2], rectA[3] }), playerBWorldX, playerBWorldY,
                     ((Rect16) { rectB[0], rectB[1], rectB[2], rectB[3] }))) {
        s32 middleX = playerAWorldX + ((rectA[0] + rectA[2]) >> 1);
        s32 middleY = playerAWorldY + ((rectA[1] + rectA[3]) >> 1);
        if ((middleX) <= playerBWorldX) {
            dx = (playerAWorldX + rectA[2]) - (playerBWorldX + rectB[0]);
            var_r0 = 0x40000;
        } else {
            dx = (playerAWorldX + rectA[0]) - (playerBWorldX + rectB[2]);
            var_r0 = 0x80000;
        }
        result |= var_r0;

        if (middleY > playerBWorldY) {
            dy = (rectA[1] + playerAWorldY) - (rectB[3] + playerBWorldY);
            if ((playerB->moveState & MOVESTATE_GRAVITY_SWITCHED)) {
                result = result | 0x20000;
            } else {
                result = result | 0x10000;
            }
        } else {
            dy = (rectA[3] + playerAWorldY) - (rectB[1] + playerBWorldY);
            if (playerB->moveState & MOVESTATE_GRAVITY_SWITCHED) {
                result = result | 0x10000;
            } else {
                result = result | 0x20000;
            }
        }

        if (ABS(dx) < ABS(dy)) {
            result = (result & 0xC0000) | (((dx << 8) & (byteMaskFF00 = 0xFF00)) | (dy & 0xFF));
        } else {
            result = (result & 0x30000) | (((dx << 8) & (byteMaskFF00 = 0xFF00)) | (dy & 0xFF));
        }

        if (0xC0000 & result) {
            var_r0 = result;
            var_r0 &= byteMaskFF00;
            if (!(var_r0)) {
                result &= 0xFFF300FF;
            }
        } else {
            result &= 0xFFFF00FF;
        }
        if (0x30000 & result) {
            if (!(0xFF & result)) {
                result &= 0xFFFCFF00;
            }
        } else {
            result &= 0xFFFFFF00;
        }
    }
    return result;
}

void ResolvePlayerSpriteCollision(Sprite *s, Player *p)
{
    if (s->hitboxes[0].index != HITBOX_STATE_INACTIVE) {
        if (!(MOVESTATE_DEAD & p->moveState)) {
            if ((MOVESTATE_COLLIDING_ENT & p->moveState) && (p->sprColliding == s)) {
                p->moveState &= ~MOVESTATE_COLLIDING_ENT;
                p->moveState |= MOVESTATE_IN_AIR;
                p->sprColliding = NULL;
            }
        }
    }
}

void Call__Player_8014550(Player *p) { Player_8014550(p); }
