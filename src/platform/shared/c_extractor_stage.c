#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/stage_entity_names.h"

#define STAGE_MANIFEST_VERSION 1
#define STAGE_MANIFEST_FILE    ".stage_manifest"
#define STAGE_NUM_LEVELS       73U

typedef struct {
    const char *name;
    u32 enemiesOff;
    u32 interactablesOff;
    u32 itemboxesOff;
    u32 ringsOff;
    bool8 singlepak;
} StageContentDesc;

typedef struct {
    const char *stageName;
    bool8 hasRings;
    u32 respawnOff;
    u32 respawnCount;
    u32 goalOff;
} LevelContentDesc;

static const StageContentDesc kStageContents[] = {
    { "zone_1_act_hub_fg", 0x2BB6B4U, 0x2BB6C8U, 0x2BB8D0U, 0x2BB8E4U, FALSE },
    { "zone_1_act_special_fg", 0x2BED20U, 0x2BED30U, 0x2BEDCCU, 0x2BEDDCU, FALSE },
    { "zone_1_act_1_fg", 0x2B9CE4U, 0x2B9E78U, 0x2BB074U, 0x2BB138U, FALSE },
    { "zone_1_act_2_fg", 0x2BB8F8U, 0x2BBB00U, 0x2BD0A0U, 0x2BD154U, FALSE },
    { "zone_1_act_3_fg", 0x2BD7FCU, 0x2BD9DCU, 0x2BE730U, 0x2BE7DCU, FALSE },
    { "zone_1_act_boss_fg", 0x2D9CE8U, 0x2D9CF8U, 0x2D9D38U, 0x2D9D48U, FALSE },
    { "zone_1_act_bonus_capsule_fg", 0x2BEDECU, 0x2BEDFCU, 0x2BEE1CU, 0x2BEE2CU, FALSE },
    { "zone_1_act_bonus_enemy_fg", 0x2BEE3CU, 0x2BEEC4U, 0x2BEF50U, 0x2BEF60U, FALSE },
    { "zone_2_act_special_fg", 0x2C356CU, 0x2C357CU, 0x2C3608U, 0x2C3618U, FALSE },
    { "zone_2_act_hub_fg", 0x2BEF70U, 0x2BEF84U, 0x2BF0B8U, 0x2BF0CCU, FALSE },
    { "zone_2_act_1_fg", 0x2BF0E0U, 0x2BF224U, 0x2C0910U, 0x2C0998U, FALSE },
    { "zone_2_act_2_fg", 0x2C0CECU, 0x2C0E00U, 0x2C1F9CU, 0x2C2010U, FALSE },
    { "zone_2_act_3_fg", 0x2C22B0U, 0x2C23D8U, 0x2C3270U, 0x2C32D4U, FALSE },
    { "zone_2_act_boss_fg", 0x2D9D98U, 0x2D9DA8U, 0x2D9DE0U, 0x2D9DF0U, FALSE },
    { "zone_2_act_bonus_enemy_fg", 0x2C3628U, 0x2C36A0U, 0x2C377CU, 0x2C378CU, FALSE },
    { "zone_3_act_hub_fg", 0x2C379CU, 0x2C37B0U, 0x2C39A0U, 0x2C39B4U, FALSE },
    { "zone_3_act_1_fg", 0x2C39C8U, 0x2C3BC0U, 0x2C4AA4U, 0x2C4B50U, FALSE },
    { "zone_3_act_2_fg", 0x2C5078U, 0x2C52F0U, 0x2C62E4U, 0x2C6398U, FALSE },
    { "zone_3_act_3_fg", 0x2C6A54U, 0x2C6C30U, 0x2C753CU, 0x2C75CCU, FALSE },
    { "zone_3_act_boss_fg", 0x2D9E30U, 0x2D9E40U, 0x2D9E70U, 0x2D9E80U, FALSE },
    { "zone_3_act_bonus_enemy_fg", 0x2C78F8U, 0x2C796CU, 0x2C7A3CU, 0x2C7A4CU, FALSE },
    { "zone_4_act_hub_fg", 0x2C7A5CU, 0x2C7A70U, 0x2C7C8CU, 0x2C7CA0U, FALSE },
    { "zone_4_act_1_fg", 0x2C7CB4U, 0x2C7DC4U, 0x2C87B8U, 0x2C885CU, FALSE },
    { "zone_4_act_2_fg", 0x2C8B20U, 0x2C8C30U, 0x2C9570U, 0x2C960CU, FALSE },
    { "zone_4_act_3_fg", 0x2C99F0U, 0x2C9AF8U, 0x2CA290U, 0x2CA2FCU, FALSE },
    { "zone_4_act_boss_fg", 0x2D9EC4U, 0x2D9ED4U, 0x2D9F04U, 0x2D9F14U, FALSE },
    { "zone_4_act_bonus_enemy_fg", 0x2CA5A0U, 0x2CA628U, 0x2CA748U, 0x2CA758U, FALSE },
    { "zone_5_act_hub_fg", 0x2CA768U, 0x2CA77CU, 0x2CA99CU, 0x2CA9B0U, FALSE },
    { "zone_5_act_1_fg", 0x2CA9C4U, 0x2CAB6CU, 0x2CB9F4U, 0x2CBA9CU, FALSE },
    { "zone_5_act_2_fg", 0x2CBF44U, 0x2CC1C8U, 0x2CCFFCU, 0x2CD0C0U, FALSE },
    { "zone_5_act_3_fg", 0x2CD508U, 0x2CD734U, 0x2CE54CU, 0x2CE618U, FALSE },
    { "zone_5_act_boss_fg", 0x2D9F58U, 0x2D9F6CU, 0x2D9FA0U, 0x2D9FB4U, FALSE },
    { "zone_5_act_bonus_enemy_fg", 0x2CEB6CU, 0x2CEBF0U, 0x2CEC9CU, 0x2CECACU, FALSE },
    { "zone_6_act_hub_fg", 0x2CECBCU, 0x2CECD0U, 0x2CEFBCU, 0x2CEFD0U, FALSE },
    { "zone_6_act_1_fg", 0x2CEFE4U, 0x2CF1B0U, 0x2D1A9CU, 0x2D1B34U, FALSE },
    { "zone_6_act_2_fg", 0x2D20DCU, 0x2D21F0U, 0x2D3598U, 0x2D3634U, FALSE },
    { "zone_6_act_3_fg", 0x2D3A78U, 0x2D3B58U, 0x2D4844U, 0x2D48B4U, FALSE },
    { "zone_6_act_boss_fg", 0x2D9FF0U, 0x2DA000U, 0x2DA030U, 0x2DA040U, FALSE },
    { "zone_6_act_bonus_enemy_fg", 0x2D4BA8U, 0x2D4C34U, 0x2D4DFCU, 0x2D4E0CU, FALSE },
    { "zone_7_act_hub_fg", 0x2D4E1CU, 0x2D4E30U, 0x2D4FD4U, 0x2D4FE8U, FALSE },
    { "zone_7_act_1_fg", 0x2D4FFCU, 0x2D5174U, 0x2D67B0U, 0x2D6864U, FALSE },
    { "zone_7_act_2_fg", 0x2D6D44U, 0x2D723CU, 0x2D89FCU, 0x2D8AFCU, FALSE },
    { "zone_7_act_3_fg", 0x2D93ACU, 0x2D947CU, 0x2D97A8U, 0x2D97D0U, FALSE },
    { "zone_7_act_boss_fg", 0x2DA088U, 0x2DA09CU, 0x2DA0CCU, 0x2DA0E0U, FALSE },
    { "zone_7_act_bonus_enemy_fg", 0x2D99ACU, 0x2D9A2CU, 0x2D9B80U, 0x2D9B90U, FALSE },
    { "zone_final_act_altar_emerald_fg", 0x2D9BA0U, 0x2D9BB0U, 0x2D9BE0U, 0x2D9BF0U, FALSE },
    { "zone_final_act_nonaggression_fg", 0x2D9C3CU, 0x2D9C4CU, 0x2D9C5CU, 0x2D9C6CU, FALSE },
    { "zone_85D8C64_fg", 0U, 0x2DA130U, 0U, 0U, TRUE },
};

static const LevelContentDesc kLevelContents[STAGE_NUM_LEVELS] = {
    { "zone_1_act_hub_fg", FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_1_act_special_fg", TRUE, 0x0D1590U, 3U, 0x000000U },
    { "zone_1_act_hub_fg", TRUE, 0x0D159CU, 8U, 0x000000U },
    { "zone_1_act_1_fg", TRUE, 0x0D15BCU, 1U, 0x0D1874U },
    { "zone_1_act_2_fg", TRUE, 0x0D15C0U, 1U, 0x0D187CU },
    { "zone_1_act_3_fg", TRUE, 0x0D15C4U, 1U, 0x0D1884U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_1_act_boss_fg", TRUE, 0x0D15C8U, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D15CCU, 1U, 0x000000U },
    { "zone_1_act_bonus_enemy_fg", TRUE, 0x0D15D0U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_2_act_special_fg", TRUE, 0x0D15D4U, 2U, 0x000000U },
    { "zone_2_act_hub_fg", TRUE, 0x0D15DCU, 8U, 0x000000U },
    { "zone_2_act_1_fg", TRUE, 0x0D15FCU, 1U, 0x0D188CU },
    { "zone_2_act_2_fg", TRUE, 0x0D1600U, 1U, 0x0D1894U },
    { "zone_2_act_3_fg", TRUE, 0x0D1604U, 2U, 0x0D189CU },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_2_act_boss_fg", TRUE, 0x0D160CU, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D1610U, 1U, 0x000000U },
    { "zone_2_act_bonus_enemy_fg", TRUE, 0x0D1614U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_3_act_hub_fg", TRUE, 0x0D1618U, 8U, 0x000000U },
    { "zone_3_act_1_fg", TRUE, 0x0D1638U, 1U, 0x0D18A4U },
    { "zone_3_act_2_fg", TRUE, 0x0D163CU, 2U, 0x0D18ACU },
    { "zone_3_act_3_fg", TRUE, 0x0D1644U, 1U, 0x0D18B4U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_3_act_boss_fg", TRUE, 0x0D1648U, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D164CU, 1U, 0x000000U },
    { "zone_3_act_bonus_enemy_fg", TRUE, 0x0D1650U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_4_act_hub_fg", TRUE, 0x0D1654U, 8U, 0x000000U },
    { "zone_4_act_1_fg", TRUE, 0x0D1674U, 1U, 0x0D18BCU },
    { "zone_4_act_2_fg", TRUE, 0x0D1678U, 2U, 0x0D18C4U },
    { "zone_4_act_3_fg", TRUE, 0x0D1680U, 1U, 0x0D18CCU },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_4_act_boss_fg", TRUE, 0x0D1684U, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D1688U, 1U, 0x000000U },
    { "zone_4_act_bonus_enemy_fg", TRUE, 0x0D168CU, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_5_act_hub_fg", TRUE, 0x0D1690U, 8U, 0x000000U },
    { "zone_5_act_1_fg", TRUE, 0x0D16B0U, 1U, 0x0D18D4U },
    { "zone_5_act_2_fg", TRUE, 0x0D16B4U, 1U, 0x0D18DCU },
    { "zone_5_act_3_fg", TRUE, 0x0D16B8U, 2U, 0x0D18E4U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_5_act_boss_fg", TRUE, 0x0D16C0U, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D16C4U, 1U, 0x000000U },
    { "zone_5_act_bonus_enemy_fg", TRUE, 0x0D16C8U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_6_act_hub_fg", TRUE, 0x0D16CCU, 8U, 0x000000U },
    { "zone_6_act_1_fg", TRUE, 0x0D16ECU, 1U, 0x0D18ECU },
    { "zone_6_act_2_fg", TRUE, 0x0D16F0U, 1U, 0x0D18F4U },
    { "zone_6_act_3_fg", TRUE, 0x0D16F4U, 2U, 0x0D18FCU },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_6_act_boss_fg", TRUE, 0x0D16FCU, 2U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D1704U, 1U, 0x000000U },
    { "zone_6_act_bonus_enemy_fg", TRUE, 0x0D1708U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_7_act_hub_fg", TRUE, 0x0D170CU, 9U, 0x000000U },
    { "zone_7_act_1_fg", TRUE, 0x0D1730U, 1U, 0x0D1904U },
    { "zone_7_act_2_fg", TRUE, 0x0D1734U, 1U, 0x0D190CU },
    { "zone_7_act_3_fg", TRUE, 0x0D1738U, 1U, 0x0D1914U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_7_act_boss_fg", TRUE, 0x0D173CU, 1U, 0x000000U },
    { "zone_1_act_bonus_capsule_fg", TRUE, 0x0D1740U, 1U, 0x000000U },
    { "zone_7_act_bonus_enemy_fg", TRUE, 0x0D1744U, 1U, 0x000000U },
    { NULL, FALSE, 0x000000U, 0U, 0x000000U },
    { "zone_final_act_altar_emerald_fg", TRUE, 0x0D1748U, 1U, 0x000000U },
    { "zone_final_act_nonaggression_fg", TRUE, 0x0D174CU, 1U, 0x000000U },
};

#define STAGE_EXTRACT_COUNT ((u32)ARRAY_COUNT(kStageContents))

/* ---------- Endian-explicit ROM readers & RL77 decompressor ---------- */

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static bool32 DecompressRl77(const u8 *rom, size_t romSize, u32 off, u8 **outBuf, size_t *outSize)
{
    u32 hdr, dstLen;
    u8 *dst;
    size_t srcPos, dstPos = 0;

    if ((size_t)off + 4U > romSize) {
        return FALSE;
    }
    hdr = ReadLe32(rom + off);
    if ((hdr & 0xFFU) != 0x30U) {
        return FALSE;
    }
    dstLen = hdr >> 8;
    if (dstLen == 0U || dstLen > (4U * 1024U * 1024U)) {
        return FALSE;
    }

    dst = (u8 *)malloc(dstLen);
    if (dst == NULL) {
        return FALSE;
    }

    srcPos = (size_t)off + 4U;
    while (dstPos < dstLen) {
        u8 flag;
        if (srcPos >= romSize) {
            free(dst);
            return FALSE;
        }
        flag = rom[srcPos++];
        if (flag & 0x80U) {
            u32 count = (u32)(flag & 0x7FU) + 3U;
            u8 val;
            if (srcPos >= romSize) {
                free(dst);
                return FALSE;
            }
            val = rom[srcPos++];
            if (dstPos + count > dstLen) {
                count = (u32)(dstLen - dstPos);
            }
            memset(dst + dstPos, val, count);
            dstPos += count;
        } else {
            u32 count = (u32)(flag & 0x7FU) + 1U;
            if (srcPos + count > romSize) {
                free(dst);
                return FALSE;
            }
            if (dstPos + count > dstLen) {
                count = (u32)(dstLen - dstPos);
            }
            memcpy(dst + dstPos, rom + srcPos, count);
            srcPos += count;
            dstPos += count;
        }
    }

    *outBuf = dst;
    *outSize = dstLen;
    return TRUE;
}

/* ---------- Objectgroup JSON writer ---------- */

typedef enum {
    LAYER_INTERACTABLES = 0,
    LAYER_ENEMIES,
    LAYER_ITEMBOXES,
    LAYER_RINGS,
} EntityLayerKind;

static bool32 WriteObjectLayer(FILE *fp, const char *layerName, EntityLayerKind kind, bool8 singlepak, const u8 *dec,
                               size_t decSize, u32 *nextObjId)
{
    u32 rx, ry;
    bool32 firstObj = TRUE;
    u32 entrySize = (kind == LAYER_RINGS) ? 2U : (kind == LAYER_ITEMBOXES) ? 3U : 8U;

    fprintf(fp, "{\"name\":\"%s\",\"type\":\"objectgroup\",\"objects\":[", layerName);

    if (dec == NULL || decSize < 12U) {
        fputs("]}", fp);
        return TRUE;
    }

    rx = ReadLe32(dec + 4U);
    ry = ReadLe32(dec + 8U);
    if ((size_t)rx * (size_t)ry > (decSize - 12U) / 4U) {
        return FALSE;
    }

    for (u32 rY = 0; rY < ry; rY++) {
        for (u32 rX = 0; rX < rx; rX++) {
            u32 regionOff = ReadLe32(dec + 12U + ((size_t)rY * rx + rX) * 4U);
            size_t pos;
            if (regionOff == 0U) {
                continue;
            }
            pos = 4U + (size_t)regionOff;
            while (pos < decSize && dec[pos] != 0xFFU) {
                u8 lx, ly;
                u32 worldX, worldY;
                const char *typeName = NULL;

                if (pos + entrySize > decSize) {
                    return FALSE;
                }
                lx = dec[pos + 0U];
                ly = dec[pos + 1U];
                worldX = rX * 256U + (u32)lx * 8U;
                worldY = rY * 256U + (u32)ly * 8U;

                if (kind == LAYER_INTERACTABLES) {
                    u8 idx = dec[pos + 2U];
                    typeName = singlepak ? StageEntity_MpInteractableName(idx) : StageEntity_InteractableName(idx);
                } else if (kind == LAYER_ENEMIES) {
                    typeName = StageEntity_EnemyName(dec[pos + 2U]);
                } else if (kind == LAYER_ITEMBOXES) {
                    typeName = StageEntity_ItemboxName(dec[pos + 2U]);
                } else {
                    typeName = "ring";
                }
                if (typeName == NULL) {
                    return FALSE;
                }

                if (!firstObj) {
                    fputc(',', fp);
                }
                firstObj = FALSE;

                fprintf(fp, "{\"id\":%u,\"type\":\"%s\",\"x\":%u,\"y\":%u", (unsigned)(*nextObjId)++, typeName,
                        (unsigned)worldX, (unsigned)worldY);

                if (kind == LAYER_INTERACTABLES || kind == LAYER_ENEMIES) {
                    bool32 hasProp = FALSE;
                    for (u32 d = 0; d < 5U; d++) {
                        if (dec[pos + 3U + d] != 0U) {
                            hasProp = TRUE;
                            break;
                        }
                    }
                    if (lx >= 32U || ly >= 32U) {
                        hasProp = TRUE;
                    }
                    if (hasProp) {
                        bool32 firstProp = TRUE;
                        fputs(",\"properties\":[", fp);
                        for (u32 d = 0; d < 5U; d++) {
                            u8 val = dec[pos + 3U + d];
                            if (val != 0U) {
                                if (!firstProp) {
                                    fputc(',', fp);
                                }
                                firstProp = FALSE;
                                fprintf(fp, "{\"name\":\"data%u\",\"type\":\"int\",\"value\":%u}", (unsigned)d,
                                        (unsigned)val);
                            }
                        }
                        if (lx >= 32U || ly >= 32U) {
                            if (!firstProp) {
                                fputc(',', fp);
                            }
                            fprintf(fp,
                                    "{\"name\":\"regionX\",\"type\":\"int\",\"value\":%u},"
                                    "{\"name\":\"regionY\",\"type\":\"int\",\"value\":%u}",
                                    (unsigned)rX, (unsigned)rY);
                        }
                        fputc(']', fp);
                    }
                } else if (lx >= 32U || ly >= 32U) {
                    fprintf(fp,
                            ",\"properties\":[{\"name\":\"regionX\",\"type\":\"int\",\"value\":%u},"
                            "{\"name\":\"regionY\",\"type\":\"int\",\"value\":%u}]",
                            (unsigned)rX, (unsigned)rY);
                }

                fputc('}', fp);
                pos += entrySize;
            }
        }
    }

    fputs("]}", fp);
    return TRUE;
}

/* ---------- Per-stage extraction ---------- */

static bool32 ExtractStageEntities(const u8 *rom, size_t romSize, const char *vanillaDir, const StageContentDesc *sc)
{
    u8 *iaDec = NULL, *enDec = NULL, *ibDec = NULL, *rgDec = NULL;
    size_t iaSz = 0, enSz = 0, ibSz = 0, rgSz = 0;
    u32 rx = 0, ry = 0;
    u32 nextObjId = 1U;
    char dir[1536];
    char path[1600];
    FILE *fp = NULL;
    bool32 ok = TRUE;

    if (!DecompressRl77(rom, romSize, sc->interactablesOff, &iaDec, &iaSz)) {
        ok = FALSE;
    }
    if (ok && sc->enemiesOff != 0U && !DecompressRl77(rom, romSize, sc->enemiesOff, &enDec, &enSz)) {
        ok = FALSE;
    }
    if (ok && sc->itemboxesOff != 0U && !DecompressRl77(rom, romSize, sc->itemboxesOff, &ibDec, &ibSz)) {
        ok = FALSE;
    }
    if (ok && sc->ringsOff != 0U && !DecompressRl77(rom, romSize, sc->ringsOff, &rgDec, &rgSz)) {
        ok = FALSE;
    }

    if (ok) {
        if (iaSz < 12U) {
            ok = FALSE;
        } else {
            rx = ReadLe32(iaDec + 4U);
            ry = ReadLe32(iaDec + 8U);
        }
    }

    if (ok) {
        snprintf(dir, sizeof(dir), "%s/stages/%s", vanillaDir, sc->name);
        if (!Platform_EnsureDir(dir)) {
            ok = FALSE;
        }
    }

    if (ok) {
        snprintf(path, sizeof(path), "%s/entities.tmj", dir);
        fp = fopen(path, "wb");
        if (fp == NULL) {
            ok = FALSE;
        }
    }

    if (ok) {
        fprintf(fp,
                "{\"type\":\"map\",\"version\":\"1.10\",\"tiledversion\":\"1.10.2\","
                "\"orientation\":\"orthogonal\",\"renderorder\":\"right-down\","
                "\"tilewidth\":8,\"tileheight\":8,\"width\":%u,\"height\":%u,\"infinite\":false,"
                "\"tilesets\":[],"
                "\"sa3\":{\"regionsX\":%u,\"regionsY\":%u,\"singlepak\":%s},"
                "\"layers\":[",
                (unsigned)(rx * 32U), (unsigned)(ry * 32U), (unsigned)rx, (unsigned)ry,
                sc->singlepak ? "true" : "false");

        if (!WriteObjectLayer(fp, "interactables", LAYER_INTERACTABLES, sc->singlepak, iaDec, iaSz, &nextObjId)) {
            ok = FALSE;
        }
        if (ok) {
            fputc(',', fp);
            if (!WriteObjectLayer(fp, "enemies", LAYER_ENEMIES, FALSE, enDec, enSz, &nextObjId)) {
                ok = FALSE;
            }
        }
        if (ok) {
            fputc(',', fp);
            if (!WriteObjectLayer(fp, "itemboxes", LAYER_ITEMBOXES, FALSE, ibDec, ibSz, &nextObjId)) {
                ok = FALSE;
            }
        }
        if (ok) {
            fputc(',', fp);
            if (!WriteObjectLayer(fp, "rings", LAYER_RINGS, FALSE, rgDec, rgSz, &nextObjId)) {
                ok = FALSE;
            }
        }
        if (ok) {
            fputs("]}\n", fp);
        }
        if (fclose(fp) != 0) {
            ok = FALSE;
        }
    }

    free(iaDec);
    free(enDec);
    free(ibDec);
    free(rgDec);
    return ok;
}

/* ---------- contents.lua & Manifest ---------- */

static bool32 WriteContentsLua(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/stages/contents.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }

    fputs("return {\n    singlepak = \"zone_85D8C64_fg\",\n    levels = {\n", fp);
    for (u32 i = 0; i < STAGE_NUM_LEVELS; i++) {
        const LevelContentDesc *lv = &kLevelContents[i];
        if (lv->stageName == NULL) {
            fputs("        {},\n", fp);
            continue;
        }
        fprintf(fp, "        { stage = \"%s\", has_rings = %s", lv->stageName, lv->hasRings ? "true" : "false");

        if (lv->respawnOff != 0U && lv->respawnCount > 0U) {
            if ((size_t)lv->respawnOff + (size_t)lv->respawnCount * 4U > romSize) {
                fclose(fp);
                return FALSE;
            }
            fputs(", respawn = { ", fp);
            for (u32 r = 0; r < lv->respawnCount; r++) {
                u16 x = ReadLe16(rom + lv->respawnOff + (size_t)r * 4U);
                u16 y = ReadLe16(rom + lv->respawnOff + (size_t)r * 4U + 2U);
                if (r != 0U) {
                    fputs(", ", fp);
                }
                fprintf(fp, "{ %u, %u }", (unsigned)x, (unsigned)y);
            }
            fputs(" }", fp);
        }

        if (lv->goalOff != 0U) {
            u16 gx, gy;
            u8 axis;
            if ((size_t)lv->goalOff + 8U > romSize) {
                fclose(fp);
                return FALSE;
            }
            gx = ReadLe16(rom + lv->goalOff + 0U);
            gy = ReadLe16(rom + lv->goalOff + 2U);
            axis = rom[lv->goalOff + 4U];
            fprintf(fp, ", goal_progress = { x = %u, y = %u, axis = %u }", (unsigned)gx, (unsigned)gy, (unsigned)axis);
        }

        fputs(" },\n", fp);
    }
    fputs("    },\n}\n", fp);

    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 WriteStageManifest(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, STAGE_MANIFEST_FILE);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp,
            "version=%d\n"
            "rom_title=SONIC ADVANC\n"
            "rom_code=B3SP\n"
            "stages=%u\n",
            STAGE_MANIFEST_VERSION, (unsigned)STAGE_EXTRACT_COUNT);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

bool32 CExtractor_NeedsStageExtract(void)
{
    char vanillaDir[1024];
    char path[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    int stages = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(path, sizeof(path), "%s/%s", vanillaDir, STAGE_MANIFEST_FILE);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/stages/contents.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/stages/zone_1_act_1_fg/entities.tmj", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, STAGE_MANIFEST_FILE);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (sscanf(line, "stages=%d", &val) == 1) {
            stages = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == STAGE_MANIFEST_VERSION && stages == (int)STAGE_EXTRACT_COUNT && hasRomCode) ? FALSE : TRUE;
}

/* ---------- Parallel Extraction Entry Point ---------- */

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 failedFlags[STAGE_EXTRACT_COUNT];
} StageExtractCtx;

static void ExtractStageJobWorker(u32 jobIdx, void *user)
{
    StageExtractCtx *ctx = (StageExtractCtx *)user;
    if (!ExtractStageEntities(ctx->rom, ctx->romSize, ctx->vanillaDir, &kStageContents[jobIdx])) {
        fprintf(stderr, "[EXTRACTOR] Failed to extract stage contents '%s'\n", kStageContents[jobIdx].name);
        ctx->failedFlags[jobIdx] = 1U;
    }
}

bool32 CExtractorStage_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char subDir[1536];
    StageExtractCtx *ctx;
    bool32 ok = TRUE;

    fprintf(stderr, "[EXTRACTOR] Extracting vanilla stage contents into '%s/stages/'...\n", vanillaDir);

    snprintf(subDir, sizeof(subDir), "%s/stages", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }

    ctx = (StageExtractCtx *)calloc(1, sizeof(StageExtractCtx));
    if (ctx == NULL) {
        return FALSE;
    }
    ctx->rom = rom;
    ctx->romSize = romSize;
    ctx->vanillaDir = vanillaDir;

    Platform_RunParallel(STAGE_EXTRACT_COUNT, ExtractStageJobWorker, ctx);

    for (u32 i = 0; i < STAGE_EXTRACT_COUNT; i++) {
        if (ctx->failedFlags[i]) {
            ok = FALSE;
        }
    }
    free(ctx);

    if (ok) {
        ok = WriteContentsLua(rom, romSize, vanillaDir);
    }
    if (ok) {
        ok = WriteStageManifest(vanillaDir);
        fprintf(stderr, "[EXTRACTOR] Extracted %u stage content files + contents.lua into '%s/stages/'\n",
                (unsigned)STAGE_EXTRACT_COUNT, vanillaDir);
    }
    return ok;
}
