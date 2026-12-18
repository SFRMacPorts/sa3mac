#ifndef INC_CONSTANTS_SONGS_H
#define INC_CONSTANTS_SONGS_H

#define BGM_INTRO                   0x0
#define BGM_TITLE_SCREEN            0x1
#define BGM_MAIN_MENU               0x2
#define BGM_CHARACTER_SELECT        0x3
#define BGM_SONIC_FACTORY           0x4
#define BGM_OPTIONS                 0x5
#define BGM_OPTIONS_COPY            0x6
#define BGM_CHAO_PLAYGROUND         0x7
#define BGM_NEWGAME_INTRO           0x8
#define BGM_UNUSED_9                0x9
#define BGM_OVERWORLD_ROUTE_99      0xA
#define BGM_OVERWORLD_SUNSET_HILL   0xB
#define BGM_OVERWORLD_OCEAN_BASE    0xC
#define BGM_OVERWORLD_TOY_KINGDOM   0xD
#define BGM_OVERWORLD_TWINKLE_SNOW  0xE
#define BGM_OVERWORLD_CYBER_TRACK   0xF
#define BGM_OVERWORLD_CHAOS_ANGEL   0x10
#define BGM_OVERWORLD_ALTAR_EMERALD 0x11 // @TODO: Find better name? (Not really an overworld in Altar Emerald's case)

#define BGM_INTACT_MUSIC_1 0x12
#define BGM_UNUSED_19      0x13

/* ACT_LOOP_VAR Themes */
#define BGM_ROUTE_99_ACT_1 0x14
#define BGM_ROUTE_99_ACT_2 0x15
#define BGM_ROUTE_99_ACT_3 0x16
// MUS_ROUTE_99__ACT_4           0x17 // Placeholder. One of many signs showing that 4
// Acts per ZONE_LOOP_VAR were most likely planned
#define BGM_SUNSET_HILL_ACT_1 0x18
#define BGM_SUNSET_HILL_ACT_2 0x19
#define BGM_SUNSET_HILL_ACT_3 0x1A
// MUS_SUNSET_HILL__ACT_4        0x1B // Placeholder/Dummy
#define BGM_OCEAN_BASE_ACT_1 0x1C
#define BGM_OCEAN_BASE_ACT_2 0x1D
#define BGM_OCEAN_BASE_ACT_3 0x1E
// MUS_OCEAN_BASE__ACT_4        0x1F // Placeholder/Dummy
#define BGM_TOY_KINGDOM_ACT_1 0x20
#define BGM_TOY_KINGDOM_ACT_2 0x21
#define BGM_TOY_KINGDOM_ACT_3 0x22
// MUS_TOY_KINGDOM__ACT_4        0x23 // Placeholder/Dummy
#define BGM_TWINKLE_SNOW_ACT_1 0x24
#define BGM_TWINKLE_SNOW_ACT_2 0x25
#define BGM_TWINKLE_SNOW_ACT_3 0x26
// MUS_TWINKLE_SNOW__ACT_4       0x27 // Placeholder/Dummy
#define BGM_CYBER_TRACK_ACT_1 0x28
#define BGM_CYBER_TRACK_ACT_2 0x29
#define BGM_CYBER_TRACK_ACT_3 0x2A
// MUS_CYBER_TRACK__ACT_4        0x2B // Placeholder/Dummy
#define BGM_CHAOS_ANGEL_ACT_1 0x2C
#define BGM_CHAOS_ANGEL_ACT_2 0x2D
#define BGM_CHAOS_ANGEL_ACT_3 0x2E
// MUS_CHAOS_ANGEL__ACT_4        0x2F // Placeholder/Dummy

#define BGM_UNUSED_48           0x30
#define BGM_UNUSED_49           0x31
#define BGM_VS_BOSS             0x32
#define BGM_VS_BOSS_PINCH       0x33
#define BGM_VS_7_BOSS           0x34
#define BGM_VS_7_BOSS_PINCH     0x35
#define BGM_VS_FINAL_BOSS       0x36
#define BGM_VS_FINAL_BOSS_PINCH 0x37
#define BGM_VS_EX_BOSS          0x38
#define BGM_VS_EX_BOSS_PINCH    0x39

#define BGM_INTACT_MUSIC_2 0x3A
#define BGM_DEMO           0x3B // @TODO Better name? (this one is from soundtest)
#define BGM_EX_DEMO_1      0x3C
#define BGM_EX_DEMO_2      0x3D

#define BGM_ENDING_A      0x3E
#define BGM_ENDING_B      0x3F
#define BGM_STAFF_CREDITS 0x40

#define BGM_SPECIAL_STAGE                    0x41
#define BGM_SPECIAL_STAGE_RESULT_GOT_EMERALD 0x42
#define BGM_SPECIAL_STAGE_RESULT_NO_EMERALD  0x43

#define BGM_VS_MUSIC_1    0x44 // Checking connection
#define BGM_VS_MUSIC_2    0x45
#define BGM_VS_MUSIC_3    0x46
#define BGM_TIME_ATTACK_1 0x47 // Choose stage
#define BGM_TIME_ATTACK_2 0x48 // Try again

#define BGM_INVINCIBILITY 0x49
#define BGM_UNUSED_74     0x4A
#define BGM_DROWNING      0x4B

#define BGM_MINIGAME      0x4C
#define BGM_UNUSED_77     0x4D
#define BGM_PRE_CREDITS   0x4E
#define BGM_ENDING_A_COPY 0x4F // @TODO: Find out whether there are differences between this and BGM_ENDING_A
#define BGM_UNUSED_80     0x50
#define BGM_EMERALD_GET   0x51
#define BGM_GAME_OVER     0x52
#define BGM_1_UP          0x53
#define BGM_EXTRALIFE     0x53

#define BGM_STAGE_CLEAR_GOLD        0x54
#define BGM_STAGE_CLEAR             0x55
#define BGM_BOSS_CLEAR_GOLD         0x56
#define BGM_BOSS_CLEAR              0x57
#define BGM_FINAL_CLEAR             0x58
#define BGM_EXTRA_CLEAR             0x59
#define BGM_UNUSED_90               0x5A
#define BGM_MESSAGE                 0x5B
#define BGM_SPECIAL_STAGE_CLEAR     0x5C
#define BGM_UNUSED_93               0x5D
#define BGM_UNUSED_94               0x5E
#define BGM_TIME_ATTACK_CLEAR_1     0x5F
#define BGM_TIME_ATTACK_CLEAR_2     0x60
#define BGM_VS_BGM_4                0x61
#define BGM_VS_BGM_5                0x62
#define BGM_VS_SUCCESS              0x63
#define BGM_VS_MISS                 0x64
#define BGM_UNUSED_101              0x65
#define SFX_RING_OLD                0x66
#define SFX_CHARSELECT_SLIDE        0x67
#define SFX_UNUSED_104              0x68
#define SFX_MAIN_MENU_LOCKED_BUTTON 0x69
#define SFX_SELECT                  0x6A
#define SFX_ABORT                   0x6B
#define SFX_DPAD_SELECT             0x6C

// @TODO: Look up official names for moves!
#define SFX_SPIN_ATTACK               0x6D
#define SFX_SPIN_RELEASE              0x6E
#define SFX_GROUND_SLIDE              0x6F
#define SFX_AIR_DASH                  0x70
#define SFX_AIR_ATTACK                0x71
#define SFX_GRINDING                  0x72
#define SFX_STOPPING                  0x73
#define SFX_JUMP                      0x74
#define SFX_RING_OLD_2                0x75
#define SFX_LOST_RINGS                0x76
#define SFX_HIT_WITH_NO_RINGS         0x77
#define SFX_TAILS_FLYING              0x78
#define SFX_TAILS_TAIL_HIT            0x79
#define SFX_UNUSED_122                0x7A
#define SFX_UNUSED_123                0x7B
#define SFX_UNUSED_124                0x7C
#define SFX_KNUCKLES_WALL_CLIMBING    0x7D
#define SFX_KNUCKLES_PUNCH            0x7E
#define SFX_UNUSED_127                0x7F
#define SFX_AMY_PIKO_PIKO_NEUTRAL     0x80
#define SFX_AMY_PIKO_PIKO_NEUTRAL_AIR 0x81
#define SFX_UNUSED_130                0x82
#define SFX_AMY_DOWN_B                0x83
#define SFX_UNUSED_132                0x84
#define SFX_UNUSED_133                0x85
#define SFX_UNUSED_134                0x86
#define SFX_GOAL_POST_OLD             0x87
#define SFX_UNUSED_136                0x88
#define SFX_UNUSED_137                0x89
#define SFX_POOF                      0x8A
#define SFX_STAGE_TIMER_WARNING       0x8B
#define SFX_UNUSED_140                0x8C
#define SFX_UNUSED_141                0x8D
#define SFX_PAUSE                     0x8E
#define SFX_BOSS2_DAMAGE              0x8F
#define SFX_CAPSULE_DESTROY           0x90
#define SFX_UNUSED_145                0x91
#define SFX_UNUSED_146                0x92
#define SFX_UNUSED_147                0x93
#define SFX_SPRING                    0x94
#define SFX_TIME_OVER                 0x95
#define SFX_ITEMBOX                   0x96
#define SFX_SHIELD_ACTIVATE           0x97
#define SFX_CHECKPOINT                0x98
#define SFX_UNUSED_153                0x99
#define SFX_SPIKES                    0x9A
#define SFX_SPEED_BOOSTER             0x9B
#define SFX_WATER_SPLASH              0x9C
#define SFX_DROWNING_WARNING          0x9D
#define SFX_AIR_BUBBLE_BREATH         0x9E

/* Dummy Entries from 0x9F to 0xA8 */

#define SFX_BOUNCY_BAR 0xA9
#define SFX_TRAMPOLINE 0xAA

/* Dummy Entries from 0xAB to 0xDB */

#define SFX_UNUSED_220           0xDC
#define SFX_CHAR_BOOST           0xDD
#define SFX_UNUSED_222           0xDE
#define SFX_GROUND_POUND_REBOUND 0xDF
#define SFX_UNUSED_224           0xE0
#define SFX_UNUSED_225           0xE1
#define SFX_KNUCKLES_DRILL_CLAW  0xE2
#define SFX_CREAM_FLYING         0xE3
#define SFX_UNUSED_228           0xE4
#define SFX_UNUSED_229           0xE5
#define SFX_AIR_TRICK_SA2        0xE6
#define SFX_GEMERL_JUMP_CHARGE   0xE7 // @TODO: Maybe water effect from SA2's intro?
#define SFX_UNUSED_232           0xE8
#define SFX_UNUSED_233           0xE9
#define SFX_UNUSED_234           0xEA
#define SFX_BOSS_HIT             0xEB // Extra Boss Laser?
#define SFX_UNUSED_236           0xEC
#define SFX_UNUSED_237           0xED

/* Dummy Entries from 0xEE to 0x113 */

#define SFX_LAUNCH_PAD       0x114
#define SFX_DASH_RING        0x115
#define SFX_UNUSED_278       0x116
#define SFX_UNUSED_279       0x117
#define SFX_ROTATING_HANDLE  0x118
#define SFX_PLAYER_LOOP_STOP 0x119
#define SFX_SLIDE_SPRAY      0x11A

/* Dummy Entries from 0x11B to 0x121 */

#define SFX_POLE_SLIDE 0x122

/* Dummy Entries from 0x123 to 0x1F3 */

// XYZ_LOW:  Low enthusiasm
// XYZ_HIGH: High enthusiasm
#define SFX_VOICE_ANNOUNCER_SONIC_ADVANCE_3 0x1F4
#define SFX_VOICE_ANNOUNCER_SONIC_LOW       0x1F5
#define SFX_VOICE_ANNOUNCER_SONIC_HIGH      0x1F6
#define SFX_VOICE_ANNOUNCER_TAILS_LOW       0x1F7
#define SFX_VOICE_ANNOUNCER_TAILS_HIGH      0x1F8
#define SFX_VOICE_ANNOUNCER_KNUCKLES_LOW    0x1F9
#define SFX_VOICE_ANNOUNCER_KNUCKLES_HIGH   0x1FA
#define SFX_VOICE_ANNOUNCER_AMY_LOW         0x1FB
#define SFX_VOICE_ANNOUNCER_AMY_HIGH        0x1FC
#define SFX_VOICE_ANNOUNCER_CREAM_LOW       0x1FD
#define SFX_VOICE_ANNOUNCER_CREAM_HIGH      0x1FE
#define SFX_VOICE_ANNOUNCER_AND             0x1FF
#define SFX_VOICE_ANNOUNCER_CONGRATULATIONS 0x200

// When Omochao gets picked up by the player...
#define SFX_PICKUP_OMOCHAO_1          0x201 // This plays second
#define SFX_PICKUP_OMOCHAO_2          0x202 // This plays first
#define SFX_UNUSED_515                0x203
#define SFX_VOICE_CHAO_COLLECTED      0x204
#define SFX_SPECIAL_KEY               0x205
#define SFX_SPECIAL_SPRING            0x206
#define SFX_GOAL_RING                 0x207
#define SFX_GOAL_RING_RESULT          0x208
#define SFX_BIG_WARP_RING             0x209
#define SFX_BONUS_UFO                 0x20A
#define SFX_BONUS_CAPSULE_SWITCH      0x20B
#define SFX_BONUS_DEFEATED_ENEMY      0x20C
#define SFX_BONUS_1UP_COUNTER         0x20D
#define SFX_SPECIAL_STAGE_ALERT       0x20E
#define SFX_ATTACK_SPAWN              0x20F
#define SFX_CREAM_CHEESE_ATTACK       0x210
#define SFX_AMY_SPINDASH_CHARGE       0x211
#define SFX_AMY_CROUCH_LEAP           0x212
#define SFX_SONIC_SOMERSAULT          0x213
#define SFX_TAIL_SPIN_LOOP            0x214
#define SFX_KNUCKLES_UPPERCUT_WINDUP  0x215
#define SFX_AMY_GROUND_SLAM           0x216
#define SFX_UNUSED_535                0x217
#define SFX_UNUSED_536                0x218
#define SFX_GEMERL_CROUCH             0x219
#define SFX_TAILS_SWIM_LOOP           0x21A
#define SFX_TAILS_SWIM                0x21B
#define SFX_TAG_ACTION_CHARGED        0x21B
#define SFX_TAG_ACTION_CHARGING       0x21C
#define SFX_UNUSED_541                0x21D
#define SFX_KNUCKLES_THROW            0x21E
#define SFX_EGGMAN_RAM                0x21F
#define SFX_UNUSED_544                0x220
#define SFX_BOSS_EXPLOSION            0x221
#define SFX_GEMERL_HIT                0x222
#define SFX_GEMERL_DASH               0x223
#define SFX_GEMERL_STAGGER            0x224
#define SFX_BOSS1_SLAM                0x225
#define SFX_UNUSED_550                0x226
#define SFX_BOSS3_IMPACT              0x227
#define SFX_BOSS3_SHOCKWAVE           0x228
#define SFX_BOSS4_ATTACK_A            0x229
#define SFX_BOSS4_MISSILE_LAUNCH      0x22A
#define SFX_BOSS4_MISSILE_FLY         0x22B
#define SFX_BOSS4_MACE_SWING          0x22C
#define SFX_BOSS4_MACE_IMPACT         0x22D
#define SFX_BOSS4_ATTACK_B            0x22E
#define SFX_BOSS5_CLIMB               0x22F
#define SFX_BOSS5_MACE_ATTACK         0x230
#define SFX_BOSS6_FIGHT               0x231
#define SFX_BOSS6_BALL_FLY            0x232
#define SFX_BOSS6_BALL_HIT            0x233
#define SFX_BOSS7_DAMAGED             0x234
#define SFX_BOSS7_SLAM                0x235
#define SFX_BOSS7_CHAIN               0x236
#define SFX_FINAL_BOSS_APPEAR         0x237 // TODO: only Final Boss related?
#define SFX_FINAL_BOSS_ORB            0x238 // TODO: only Final Boss related?
#define SFX_ELECTRIC_ARC              0x239
#define SFX_FINAL_BOSS_SMASH_PLATFORM 0x23A
#define SFX_FINAL_BOSS_CLAP_A         0x23B
#define SFX_FINAL_BOSS_CLAP_B         0x23C
#define SFX_UNUSED_573                0x23D
#define SFX_ELECTRIC_ARC_B            0x23E
#define SFX_FINAL_BOSS_DEFEATED       0x23F
#define SFX_EXTRA_BOSS_FIRE           0x240
#define SFX_EXTRA_BOSS_BEAM_CHARGE    0x241
#define SFX_PLAYER_PARALYZED          0x242
#define SFX_UNUSED_579                0x243
#define SFX_EXTRA_BOSS_OPEN           0x244
#define SFX_CREDITS_PHOTO_SNAP        0x245
#define SFX_BOULDER                   0x246
#define SFX_LIFT                      0x247
#define SFX_BUTTON_HIT                0x248
#define SFX_BUTTON_TIMER              0x249
#define SFX_ICE_SPIKE                 0x24A
#define SFX_BREAKABLE_WALL_HIT        0x24B
#define SFX_UNUSED_588                0x24C
#define SFX_SMASH_ROCK                0x24D
#define SFX_ACCORDION_SPRING          0x24E
#define SFX_BUNGEE_CORD               0x24F
#define SFX_WAGGLE_COIL               0x250
#define SFX_SUCTION                   0x251
#define SFX_SUCTION_EXIT              0x252
#define SFX_PROPELLER_BUTTON          0x253
#define SFX_DEATH_CRUSHER             0x254
#define SFX_WATER_CANNON              0x255
#define SFX_ROCKET_ACCELERATING       0x256
#define SFX_PANDA_CART                0x257
#define SFX_MINECART_DESTROYED        0x258 // Also used for Toy Balloon in Toy Kingdom and some boss(es)
#define SFX_SPRING_IN_A_BOX           0x259
#define SFX_UNUSED_602                0x25A
#define SFX_PENDULUM_HIT              0x25B
#define SFX_ICE_LAUNCHER_LOAD         0x25C
#define SFX_WINDUP_BLOCK_PUSH         0x25D
#define SFX_MINECART_ROLL             0x25E
#define SFX_BAR_SLIDE                 0x25F
#define SFX_MAZE_TRANSIT              0x260
#define SFX_GONDOLA                   0x261

// SFX_BAR_SPIN sounds like Knuckles climbing a wall, but is used in an IA
#define SFX_BAR_SPIN     0x262
#define SFX_UFO_PLATFORM 0x263

#define SFX_VOICE_SONIC_OKAY    0x265
#define SFX_VOICE_SONIC_YEAH    0x266
#define SFX_VOICE_SONIC_WHOA    0x267
#define SFX_VOICE_SONIC_ALRIGHT 0x268

#define SFX_VOICE_TAILS_OKAY    0x269
#define SFX_VOICE_TAILS_YEAH    0x26A
#define SFX_VOICE_TAILS_UARGH   0x26B
#define SFX_VOICE_TAILS_HEHEHE  0x26C
#define SFX_VOICE_TAILS_ALRIGHT 0x26D

#define SFX_VOICE_KNUCKLES_COOL    0x26E
#define SFX_UNUSED_623             0x26F
#define SFX_VOICE_KNUCKLES_HUH     0x270
#define SFX_VOICE_KNUCKLES_HUARGH  0x271
#define SFX_VOICE_KNUCKLES_LETS_GO 0x272
#define SFX_VOICE_KNUCKLES_ALRIGHT 0x273

#define SFX_VOICE_AMY_WOOHOO 0x274
#define SFX_VOICE_AMY_HEY    0x275
#define SFX_VOICE_AMY_NO     0x276
#define SFX_VOICE_AMY_YEAH   0x277

#define SFX_VOICE_CREAM_HERE_WE_GO 0x278
#define SFX_VOICE_CREAM_YEAH       0x279
#define SFX_VOICE_CREAM_OH         0x27A
#define SFX_VOICE_CREAM_ALRIGHT    0x27B

#define SFX_VOICE_EGGMAN_OW                          0x27C
#define SFX_VOICE_EGGMAN_YOU_LITTLE                  0x27D
#define SFX_VOICE_EGGMAN_YOURE_GOING_TO_PAY_FOR_THIS 0x27E

/* Dummy entries from 0x27F to 0x298 */

#define SFX_ROCKET_EXPLODING   0x299
#define SFX_CREDITS_SCENE_A    0x29A
#define SFX_CREDITS_SCENE_B    0x29B
#define SFX_CREDITS_SCENE_C    0x29C
#define SFX_PHOTO_CAMERA       0x29D
#define SFX_CREDITS_SCENE_D    0x29E
#define SFX_CREDITS_SCENE_E    0x29F
#define SFX_CHAO_ALL_COLLECTED 0x2A0
#define SFX_CREDITS_SCENE_F    0x2A1

/* Dummy entries from 0x2A2 to 0x320 */

#define BGM_VS_BGM_6                0x321
#define BGM_VS_BGM_7                0x322
#define BGM_VS_BGM_9                0x323
#define SFX_UNUSED_804              0x324
#define BGM_VS_BGM_8                0x325
#define SFX_UNUSED_806              0x326
#define SFX_UNUSED_807              0x327
#define SFX_UNUSED_808              0x328
#define SFX_UNUSED_809              0x329
#define SFX_VS_SELECT               0x32A
#define SFX_UNUSED_811              0x32B
#define SFX_UNUSED_812              0x32C
#define SFX_UNUSED_813              0x32D
#define SFX_VS_JUMP                 0x32E
#define SFX_UNUSED_815              0x32F
#define SFX_UNUSED_816              0x330
#define SFX_UNUSED_817              0x331
#define SFX_UNUSED_818              0x332
#define SFX_VS_ITEMBOX              0x333
#define SFX_VS_SPRING               0x334
#define SFX_VS_SPIKE                0x335
#define SFX_VS_DING_DONG            0x336
#define SFX_VS_PLAYER_NOTIFY        0x337
#define SFX_UNUSED_824              0x338
#define SFX_UNUSED_825              0x339
#define SFX_VS_GRINDING             0x33A
#define SFX_VS_SPEED_BOOSTER        0x33B
#define SFX_VOICE_VS_CHAO_COLLECTED 0x33C

#endif
