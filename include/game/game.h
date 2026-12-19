#ifndef INC_GAME_GAME_H
#define INC_GAME_GAME_H

#include "global.h"
#include "sprite.h"
#include "multi_sio.h"
#include "task.h"

// #include "sakit/globals.h"
// #include "sakit/player.h"
#include "constants/characters.h"

#define PLAY_MODE_SOLO            0
#define PLAY_MODE_ATTRACT_DEMO    1
#define GAME_MODE_CREDITS_DEMO    2
#define PLAY_MODE_TIME_TRIAL      3
#define PLAY_MODE_BOSS_TIME_TRIAL 4
#define GAME_MODE_MP_STORY_COOP   5
#define GAME_MODE_MP_MULTI_PACK   6
#define PLAY_MODE_MP_ONE_CART     7

#define ACTIVE_PLAY_MODE     (gStageData.playMode)
#define ACTIVE_LEVEL_ID      (gStageData.mapId)
#define ENTITIES_MANAGER_REF (gStageData.entitiesTask)
#define PLAYER_RING_TOTAL    (gStageData.ringCount)
#define PLAYER_LIFE_TOTAL    (gStageData.lives)
#define STAGE_ELAPSED_FRAMES (gStageData.stageClock)

// NOTE: Proc type should be the same as SetStageSpawnPosInternal!
// extern void SetStageSpawnPos(u32 character, u32 level, u32 p2, PlayerActor *player);

#define PLAY_MODE_IS_SOLO(mode)                                                                                                   \
    ((mode == PLAY_MODE_SOLO) || (mode == PLAY_MODE_ATTRACT_DEMO) || (mode == GAME_MODE_CREDITS_DEMO) || (mode == PLAY_MODE_TIME_TRIAL)  \
     || (mode == PLAY_MODE_BOSS_TIME_TRIAL))

#define PLAY_MODE_IS_SOLO_OR_COOP(mode) (PLAY_MODE_IS_SOLO(mode) || (mode == GAME_MODE_MP_STORY_COOP))

#define PLAY_MODE_IS_LINKED(mode) !PLAY_MODE_IS_SOLO(mode)

#define PLAY_MODE_IS_LINKED_NO_COOP(mode) !PLAY_MODE_IS_SOLO_OR_COOP(mode)

#define PLAY_MODE_IS_ONE_CART(mode) (!PLAY_MODE_IS_SOLO_OR_COOP(mode) && ((mode) != GAME_MODE_MP_MULTI_PACK))

#define LIVES_CLAMP_PLAIN(lives)                                                                                                         \
    ({                                                                                                                                     \
        if ((lives) > 255)                                                                                                                 \
            (lives) = 255;                                                                                                                 \
        PLAYER_LIFE_TOTAL = (lives);                                                                                                              \
    })

#define LIVES_CLAMP_SATURATE(lives)                                                                                                         \
    ({                                                                                                                                     \
        if (lives > 255) {                                                                                                                 \
            PLAYER_LIFE_TOTAL = 255;                                                                                                              \
        } else {                                                                                                                           \
            PLAYER_LIFE_TOTAL = lives;                                                                                                            \
        }                                                                                                                                  \
    })

#define LIVES_AWARD_ONE(_type, _varname, _inc)                                                                                              \
    _type _varname = divResA - divResB;                                                                                                    \
    _varname += _inc;

#define LIVES_CLAMP_TARGET lives

#define SCORE_ADD_IMPL(_inc, _restartMusic, BoundCheck)                                                                              \
    {                                                                                                                                      \
        s32 divResA, divResB;                                                                                                              \
        s32 oldScore = gLevelScore;                                                                                                        \
        gLevelScore += _inc;                                                                                                               \
                                                                                                                                           \
        divResA = Div(gLevelScore, 50000);                                                                                                 \
        divResB = Div(oldScore, 50000);                                                                                                    \
                                                                                                                                           \
        if ((divResA != divResB) && (ACTIVE_PLAY_MODE == PLAY_MODE_SOLO)) {                                                      \
            LIVES_AWARD_ONE(u16, LIVES_CLAMP_TARGET, PLAYER_LIFE_TOTAL);                                                                            \
            BoundCheck(LIVES_CLAMP_TARGET);                                                                                                 \
                                                                                                                                           \
            if (_restartMusic)                                                                                                             \
                gMusManagerRequests.oneUpJingleRequest = 0x10 | 0x0;                                                                                      \
        }                                                                                                                                  \
    }

#define SCORE_ADD_NO_JINGLE(_inc) SCORE_ADD_IMPL(_inc, FALSE, LIVES_CLAMP_PLAIN)
#define SCORE_ADD(_inc)   SCORE_ADD_IMPL(_inc, TRUE, LIVES_CLAMP_PLAIN)
#define SCORE_ADD_SATURATING(_inc) SCORE_ADD_IMPL(_inc, TRUE, LIVES_CLAMP_SATURATE)

#define REQUEST_ONE_UP_JINGLE

#define RINGS_ADD(_inc)                                                                                                              \
    {                                                                                                                                      \
        s32 prevLives, newLives;                                                                                                           \
        u16 oldRings = PLAYER_RING_TOTAL;                                                                                                         \
        PLAYER_RING_TOTAL = oldRings + (_inc);                                                                                                    \
                                                                                                                                           \
        if (!(LEVEL_IS_EXTRA(ACTIVE_LEVEL_ID))) {                                                                                            \
            newLives = Div(PLAYER_RING_TOTAL, 100);                                                                                               \
            prevLives = Div(oldRings, 100);                                                                                                \
            if ((newLives != prevLives) && (ACTIVE_PLAY_MODE == PLAY_MODE_SOLO)) {                                               \
                u16 lives = PLAYER_LIFE_TOTAL + 1;                                                                                                \
                PLAYER_LIFE_TOTAL = LIVES_CLAMP_PLAIN(lives);                                                                                   \
                REQUEST_ONE_UP_JINGLE;                                                                                                     \
            }                                                                                                                              \
        }                                                                                                                                  \
    }

void GameStart(void);
bool16 Game_DecodeStageId(s16 stageId, u8 *zone, u8 *actType);

extern void Game_ResetDisplayState(void);

#endif // INC_GAME_GAME_H
