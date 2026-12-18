#include "global.h"
#include "tilemap.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"

#include "constants/zones.h"
#include "platform/shared/mod_levels.h"

const TerrainCollisionData *gTerrainActiveCollision = NULL;

void TerrainCollision_SetLevel(int levelId)
{
    gTerrainActiveCollision = ModLevel_ResolveCollision(levelId);
    Terrain_ResetTileCaches();
}

static ALIGNED(8) u32 sCachedTileXDivMod[3];
static ALIGNED(8) u32 sCachedTileYDivMod[3];

s32 Terrain_GetTileAt(s32 worldX, s32 worldY, s32 layer);

#define EDGE_DIST_FWD_MODULO(i)                                                                                                                    \
    if (p3 > 0) {                                                                                                                          \
        return ~(p0 % 8u) + ((i)*TILE_WIDTH);                                                                                              \
    } else {                                                                                                                               \
        return (p0 % 8u) + ((i - 1) * TILE_WIDTH);                                                                                         \
    }

#define EDGE_DIST_BWD_MODULO(i) EDGE_DIST_FWD_MODULO(-i)

#define EDGE_DIST_BWD_MODULO_INV(i)                                                                                                                \
    if (p3 > 0) {                                                                                                                          \
        return ~(p0 % 8u) - ((i)*TILE_WIDTH);                                                                                              \
    } else {                                                                                                                               \
        return (p0 % 8u) - ((i + 1) * TILE_WIDTH);                                                                                         \
    }

#define EDGE_DIST_FWD_RESIDUAL(i)                                                                                                                     \
    if (res > 0) {                                                                                                                         \
        res--;                                                                                                                             \
        res -= (p0 % 8u);                                                                                                                  \
        return res + ((i)*TILE_WIDTH);                                                                                                     \
    } else {                                                                                                                               \
        return res + (p0 % 8u) + ((i)*TILE_WIDTH);                                                                                         \
    }

#define EDGE_DIST_BWD_RESIDUAL(i) EDGE_DIST_FWD_RESIDUAL(-i)

#define EDGE_DIST_FWD_BY_DIR(i)                                                                                                                      \
    if (p3 > 0) {                                                                                                                          \
        s32 v = (p0 % 8u);                                                                                                                 \
        res = (((i) + 1) * TILE_WIDTH);                                                                                                    \
        return res - v;                                                                                                                    \
    } else {                                                                                                                               \
        return (p0 % 8u) + ((i)*TILE_WIDTH + 1);                                                                                           \
    }

#define EDGE_DIST_BWD_BY_DIR(i)                                                                                                                      \
    if (p3 > 0) {                                                                                                                          \
        s32 v = (p0 % 8u);                                                                                                                 \
        res = -(((i)-1) * TILE_WIDTH + 1);                                                                                                 \
        return res - v;                                                                                                                    \
    } else {                                                                                                                               \
        return (p0 % 8u) - ((i)*TILE_WIDTH);                                                                                               \
    }

s32 Terrain_ScanSurfaceDistance(s32 p0, s32 p1, s32 p2, s32 p3, u8 *data, TerrainTileAngleProbeFn func)
{
    u8 dummy[4];
    u8 *dummy_p;
    u8 *data1;
    s32 res;
    s32 it;

    if (data == NULL)
        data = dummy;

    dummy_p = &dummy[0];
    dummy_p++;
    data1 = dummy_p;

    res = func(p0 + p3 * 0, p1, p2, data1);

    if (res == 0) {
        res = func(p0 + p3 * 1, p1, p2, data1);

        if (res == 0) {
            it = p3 * 2;
            res = func(p0 + it, p1, p2, data1);

            if (res == 0) {
                EDGE_DIST_FWD_BY_DIR(2);
            } else if (res == 8) {
                *data = *data1;

                EDGE_DIST_FWD_MODULO(2);
            } else {
                *data = *data1;

                EDGE_DIST_FWD_RESIDUAL(2);
            }

        } else if (res == 8) {
            *data = *data1;

            EDGE_DIST_FWD_MODULO(1);
        } else {
            *data = *data1;

            EDGE_DIST_FWD_RESIDUAL(1);
        }
    } else if (res == 8) {
        *data = *data1;

        it = -p3;

        res = func(p0 + it, p1, p2, data1);

        if (res == 8) {
            *data = *data1;

            it -= p3;

            res = func(p0 + it, p1, p2, data1);

            if (res == 8) {
                *data = *data1;

                EDGE_DIST_BWD_MODULO_INV(2);
            } else if (res == 0) {
                EDGE_DIST_BWD_BY_DIR(2);
            } else {
                *data = *data1;

                EDGE_DIST_BWD_RESIDUAL(2);
            }
        } else if (res == 0) {
            EDGE_DIST_BWD_MODULO(0);
        } else {
            *data = *data1;

            EDGE_DIST_BWD_RESIDUAL(1);
        }
    } else {
        *data = *data1;

        if (res <= 0) {
            return res + (p0 % 8u) - 0 * TILE_WIDTH;
        } else {
            return ((--res) - (p0 % 8u)) - 0 * TILE_WIDTH;
        }
    }
}

// NOTE: Not in SA1!
// TODO:
// - Wrap this in macros where possible
// - Remove gotos
// (100.00%) https://decomp.me/scratch/s8C30
s32 Terrain_ScanSurfaceDistanceFar(s32 p0, s32 p1, s32 p2, s32 p3, u8 *data, TerrainTileAngleProbeFn func)
{
    u8 dummy[4];
    u8 *dummy_p;
    u8 *data1;
    s32 res;
    s32 probeOffset;

    if (data == NULL)
        data = dummy;

    dummy_p = &dummy[0];
    dummy_p++;
    data1 = dummy_p;

    res = func(p0 + p3 * 0, p1, p2, data1);

    if (res == 0) {
        // 0 - _0801E70C
        res = func(p0 + p3 * 1, p1, p2, data1);

        if (res == 0) {
            // 1 - _0801E722
            probeOffset = p3 * 2;
            res = func(p0 + probeOffset, p1, p2, data1);

            if (res == 0) {
                // 2 - _0801E73A
                probeOffset += p3;
                res = func(p0 + probeOffset, p1, p2, data1);

                if (res == 0) {
                    // 3 -
                    probeOffset += p3;
                    res = func(p0 + probeOffset, p1, p2, data1);

                    if (res == 0) {
                        // 4 -
                        probeOffset += p3;
                        res = func(p0 + probeOffset, p1, p2, data1);

                        if (res == 0) {
                            // 5 -
                            EDGE_DIST_FWD_BY_DIR(5);
                        } else if (res == 8) {
                            // 5 - _0801E78E + 0x4
                            *data = *data1;

                            EDGE_DIST_FWD_MODULO(5);
                        } else {
                            // 5 - _0801E7B0
                            *data = *data1;

                            EDGE_DIST_FWD_RESIDUAL(5);
                        }
                    } else if (res == 8) {
                        // 4 - _0801E7D2
                        *data = *data1;

                        EDGE_DIST_FWD_MODULO(4);
                    } else {
                        // _0801E7F4
                        *data = *data1;

                        EDGE_DIST_FWD_RESIDUAL(4);
                    }
                } else if (res == 8) {
                    // 3 - _0801E816
                    *data = *data1;

                    EDGE_DIST_FWD_MODULO(3);
                } else {
                    // 3 - _0801E838
                    *data = *data1;

                    EDGE_DIST_FWD_RESIDUAL(3);
                }
            } else if (res == 8) {
                // 2 - _0801E85A
                *data = *data1;

                EDGE_DIST_FWD_MODULO(2);
            } else {
                // 2 - _0801E87C
                *data = *data1;

                EDGE_DIST_FWD_RESIDUAL(2);
            }
        } else if (res == 8) {
            // 1 - _0801E89E
            *data = *data1;

            EDGE_DIST_FWD_MODULO(1);
        } else {
            // 1 - _0801E8BE
            *data = *data1;

            EDGE_DIST_FWD_RESIDUAL(1);
        }
    } else if (res == 8) {
        // _0801E8E6
        *data = *data1;

        probeOffset = -p3;

        res = func(p0 + probeOffset, p1, p2, data1);
        if (res == 8) {
            // _0801E906
            *data = *data1;
            probeOffset -= p3;

            res = func(p0 + probeOffset, p1, p2, data1);
            if (res == 8) {
                // _0801E924
                *data = *data1;
                probeOffset -= p3;

                res = func(p0 + probeOffset, p1, p2, data1);
                if (res == 8) {
                    // _0801E944
                    *data = *data1;
                    probeOffset -= p3;

                    res = func(p0 + probeOffset, p1, p2, data1);
                    if (res == 8) {
                        *data = *data1;
                        probeOffset -= p3;

                        res = func(p0 + probeOffset, p1, p2, data1);
                        if (res == 8) {
                            *data = *data1;
                            probeOffset -= p3;

                            res = func(p0 + probeOffset, p1, p2, data1);
                            if (res == 8) {
                                *data = *data1;

                                EDGE_DIST_FWD_MODULO(-5);
                            } else if (res == 0) {
                                // _0801E9B8

                                EDGE_DIST_BWD_BY_DIR(5);
                            } else {
                                // _0801E9D6
                                *data = *data1;

                                EDGE_DIST_BWD_RESIDUAL(5);
                            }
                        } else if (res == 0) {
                            // _0801E9F8
                            EDGE_DIST_BWD_BY_DIR(4);
                        } else {
                            // _0801EA16
                            *data = *data1;

                            EDGE_DIST_BWD_RESIDUAL(4);
                        }
                    } else if (res == 0) {
                        // _0801EA38
                        EDGE_DIST_BWD_BY_DIR(3);
                    } else {
                        // _0801EA56
                        *data = *data1;

                        EDGE_DIST_BWD_RESIDUAL(3);
                    }
                } else {
                    // _0801EA78
                    if (res == 0) {
                    returnEmptyTwoTilesBack:
                        EDGE_DIST_BWD_BY_DIR(2);
                    } else {
                        // _0801EA96
                        *data = *data1;

                    returnSolidTwoTilesBack:
                        EDGE_DIST_BWD_RESIDUAL(2);
                    }
                }
            } else if (res == 0) {
                // _0801EAB8

                if (p3 > 0) {
#if 1
                    goto returnEmptyTwoTilesBack;
#else
                    return -9 - (p0 % 8u);
#endif
                } else {
                    return (p0 % 8u) - 2 * TILE_WIDTH;
                }
            } else {
                *data = *data1;

                if (res > 0) {
#if 1
                    goto returnSolidTwoTilesBack;
#else
                    res = (--res) - (p0 % 8u);
                    return res - 2 * TILE_WIDTH;
#endif
                } else {
                    return (res + (p0 % 8u)) - 2 * TILE_WIDTH;
                }
            }
        } else if (res == 0) {
            // _0801EADE

            if (p3 > 0) {
                return ~(p0 % 8u);
            } else {
                return (-8 | p0);
            }
        } else {
            // _0801EAF8
            *data = *data1;

            EDGE_DIST_BWD_RESIDUAL(1);
        }
    } else {
        // _0801EB1A
        *data = *data1;

        if (res <= 0) {
            return res + (p0 % (unsigned)TILE_WIDTH);
        } else {
            // _0801EB2E
            return (--res) - (p0 % 8u);
        }
    }
}

s32 Terrain_ProbeTileAlongX(s32 worldX, s32 worldY, s32 layer)
{
    u32 flippedExtent;
    s32 yPixel;
    s32 mtTileIndex;
    u32 tile;
    s32 hv;
    const TerrainCollisionData *coll;
    s32 hIndex;

    worldX = CLAMP_TO_S32(worldX, 0, gTerrainActiveCollision->widthPx - 1);
    worldY = CLAMP_TO_S32(worldY, 0, gTerrainActiveCollision->heightPx - 1);

    tile = Terrain_GetTileAt(worldX, worldY, layer & PLAYER_PLANE_MASK);
    mtTileIndex = tile & TILEENTRY_INDEX_MASK;

    yPixel = worldY % (unsigned)TILE_WIDTH;

    if (tile & TILEENTRY_VFLIP_MASK) {
        yPixel = (TILE_WIDTH - 1) - yPixel;
    }

    coll = gTerrainActiveCollision;
    hIndex = (mtTileIndex * TILE_WIDTH);
    hv = coll->heightProfiles[hIndex + yPixel];
    hv &= 0xF;

    if ((hv & 0x8) == +8) {
        hv |= ~0xF;
    }

    if (hv == -8) {
        hv = 8;
    }

    if (layer & 0x80) {
        s32 flags = gTerrainActiveCollision->flags[mtTileIndex / (unsigned)TILE_WIDTH];

        // 2: one tile's flags' bit-width
        flags >>= ((mtTileIndex % (unsigned)TILE_WIDTH) * 2);

        if (flags & 0x1) {
            hv = 0;
        }
    }

    if (tile & TILEENTRY_HFLIP_MASK) {
        if ((hv != TILE_WIDTH) && (hv != 0)) {
            flippedExtent = hv + TILE_WIDTH;
            flippedExtent = (hv > 0) ? hv - TILE_WIDTH : flippedExtent;

        } else {
            flippedExtent = hv;
        }
        hv = flippedExtent;
    }

    return hv;
}

s32 Terrain_ProbeTileAlongY(s32 worldY, s32 worldX, s32 layer)
{
    u32 flippedExtent;
    s32 xPixel;
    s32 mtTileIndex;
    u32 tile;
    s32 hv;
    const TerrainCollisionData *coll;
    s32 hIndex;

    worldX = CLAMP_TO_S32(worldX, 0, gTerrainActiveCollision->widthPx - 1);
    worldY = CLAMP_TO_S32(worldY, 0, gTerrainActiveCollision->heightPx - 1);

    tile = Terrain_GetTileAt(worldX, worldY, layer & PLAYER_PLANE_MASK);
    mtTileIndex = tile & TILEENTRY_INDEX_MASK;

    xPixel = worldX % (unsigned)TILE_WIDTH;

    if (tile & TILEENTRY_HFLIP_MASK) {
        xPixel = (TILE_WIDTH - 1) - xPixel;
    }

    coll = gTerrainActiveCollision;
    hIndex = (mtTileIndex * TILE_WIDTH);
    hv = coll->heightProfiles[hIndex + xPixel];
    hv >>= 4;

    if (hv == -TILE_WIDTH) {
        hv = TILE_WIDTH;
    }

    if (layer & PLAYER_LAYER_SKIP_PASSABLE_TILES) {
        s32 flags = gTerrainActiveCollision->flags[mtTileIndex / (unsigned)TILE_WIDTH];

        // 2: one tile's flags' bit-width
        flags >>= ((mtTileIndex % (unsigned)TILE_WIDTH) * 2);

        if (flags & 0x1) {
            hv = 0;
        }
    }

    if (tile & TILEENTRY_VFLIP_MASK) {
        if ((hv != TILE_WIDTH) && (hv != 0)) {
            flippedExtent = hv + TILE_WIDTH;
            flippedExtent = (hv > 0) ? hv - TILE_WIDTH : flippedExtent;

        } else {
            flippedExtent = hv;
        }
        hv = flippedExtent;
    }

    return hv;
}

s32 Terrain_ProbeTileAngleAlongX(s32 worldX, s32 worldY, s32 layer, u8 *outRotation)
{
    u32 flippedExtent;
    s32 extent;
    s32 mtTileIndex;
    u32 tile;
    const TerrainCollisionData *coll;
    s32 hIndex;
    u8 rotation;

    worldX = CLAMP_TO_S32(worldX, 0, gTerrainActiveCollision->widthPx - 1);
    worldY = CLAMP_TO_S32(worldY, 0, gTerrainActiveCollision->heightPx - 1);

    tile = Terrain_GetTileAt(worldX, worldY, layer & 0x1);
    mtTileIndex = tile & 0x3FF;

    extent = worldY % 8u;

    if (tile & 0x800) {
        extent = (8 - 1) - extent;
    }

    coll = gTerrainActiveCollision;
    hIndex = mtTileIndex * 8;
    extent = coll->heightProfiles[hIndex + extent] % 16u;

    if ((extent & 0x8) == +8) {
        extent |= ~0xF;
    }

    if (extent == -8) {
        extent = 8;
    }

    if (layer & 0x80) {
        s32 flags = gTerrainActiveCollision->flags[mtTileIndex / 8u];

        // 2: one tile's flags' bit-width
        flags >>= ((mtTileIndex % 8u) * 2);

        if (flags & 0x1) {
            extent = 0;
        }
    }

    if (tile & 0x400) {
        if ((extent != 8) && (extent != 0)) {
            flippedExtent = extent + 8;
            flippedExtent = (extent > 0) ? extent - 8 : flippedExtent;

        } else {
            flippedExtent = extent;
        }
        extent = flippedExtent;
    }

    rotation = gTerrainActiveCollision->tileAngles[mtTileIndex];

    if (tile & 0x800) {
        u32 v2 = -0x80 - rotation;
        rotation = v2;
    }

    if (tile & 0x400) {
        u8 v;
        if (extent != 0) {
            u32 v2 = -rotation;
            v = v2;
        } else {
            v = rotation;
        }
        rotation = v;
    }

    *outRotation = rotation;

    return extent;
}

// TODO: Fix this register mess!
// (100.00%) https://decomp.me/scratch/sJY4g
s32 Terrain_ProbeTileAngleAlongY(s32 p0in, s32 p1in, s32 p2in, u8 *p3in)
{
    // NOTE: I'm surprised it is using UNsigned ints in SA2.
    // TODO: Should we consider the SA2 type a bugfix in SA1?
    typedef u32 r0r1_t;

    r0r1_t scratch;
    r0r1_t maxCoord;
    s32 extent;
    s32 p0 = p0in;
    s32 p1 = p1in;
    s32 pixelMask;
    s32 p2 = p2in;
    u32 tileIndex;
    s32 lowBitMask;
    u8 *p3 = p3in;
    s32 res;
    u8 rotation;

    if (p1 >= 0) {
        scratch = gTerrainActiveCollision->widthPx;
        maxCoord = scratch - 1;
        scratch = p1;
        if (scratch > maxCoord) {
            scratch = maxCoord;
        }
    } else {
        scratch = 0;
    }
    p1 = scratch;
    // _0801EE92 + 2

    if (p0 >= 0) {
        scratch = gTerrainActiveCollision->heightPx;
        maxCoord = scratch - 1;
        scratch = p0;
        if (scratch > maxCoord) {
            scratch = maxCoord;
        }
    } else {
        scratch = 0;
    }
    p0 = scratch;
    // _0801EEB2 + 2

    lowBitMask = 1;

    p0 = Terrain_GetTileAt(p1, p0, p2 & lowBitMask);
    tileIndex = 0x3FF;
    tileIndex &= p0;

    pixelMask = 0x7;
    extent = pixelMask;
    extent &= p1;

    scratch = 0x400;
    scratch &= p0;
    if (scratch) {
        extent = pixelMask - extent;
    }
    // _0801EEDC

    // r3 = tileHeight
    extent = gTerrainActiveCollision->heightProfiles[(tileIndex << 3) + extent];

    if ((extent >>= 4) == -8) {
        extent = 8;
    }
    // _0801EEF8

    if (p2 & 0x80) {
        s32 flags = gTerrainActiveCollision->flags[tileIndex / 8u];

        // 2: one tile's flags' bit-width
        flags >>= ((tileIndex & pixelMask) * 2);

        if (flags & lowBitMask) {
            extent = 0;
        }
    }
    // _0801EF1E

    if (p0 & 0x800) {
        if ((extent != 8) && (extent != 0)) {
            scratch = extent + 8;
            scratch = (extent > 0) ? extent - 8 : scratch;

        } else {
            scratch = extent;
        }
        extent = scratch;
    }
    // _0801EF48

    rotation = gTerrainActiveCollision->tileAngles[tileIndex];

    if (p0 & 0x400) {
        rotation = -rotation;
    }

    if (p0 & 0x800) {
        u8 v;
        if (extent != 0) {
            u32 v2 = (-0x80) - rotation;
            v = v2;
        } else {
            v = rotation;
        }
        rotation = v;
    }
    // _0801EF7E

    {
        *p3 = rotation;
    }

    return extent;
}

// Parameter 'layer' should ONLY be 0 or 1.
// TODO: This should return a u16, representing a tile inside a metatile
// TODO: Fix this register mess!
// (100.00%) https://decomp.me/scratch/nh7WN
s32 Terrain_GetTileAt(s32 worldX, s32 worldY, s32 layer)
{
    s32 cachedMetaX;
    s32 tileInMeta;
    s32 metaYOrOffset;
    s32 tileCoord;
    s32 tileInMetaY;
    s32 tileInMetaX;
    s32 metaX;
    const TerrainCollisionData *coll;
    u32 mtIndex;
    s32 i;
    void *pMeta;
    u16 result;

    tileCoord = worldX >> 3;

    if (sCachedTileXDivMod[0] == tileCoord) {
        tileInMetaX = sCachedTileXDivMod[2];
        cachedMetaX = sCachedTileXDivMod[1];
    } else {
        s32 divRes = Div(tileCoord, METATILE_EDGE_TILES);
        tileInMeta = tileCoord - (divRes * METATILE_EDGE_TILES);

        sCachedTileXDivMod[0] = tileCoord;
        sCachedTileXDivMod[1] = divRes;
        sCachedTileXDivMod[2] = tileInMeta;

        tileInMetaX = sCachedTileXDivMod[2];
        cachedMetaX = sCachedTileXDivMod[1];
    }
    metaX = cachedMetaX;
    // _0801EFCC

    tileCoord = worldY >> 3;
    if (sCachedTileYDivMod[0] == tileCoord) {
        tileInMetaY = sCachedTileYDivMod[2];
        metaYOrOffset = sCachedTileYDivMod[1];
    } else {
        s32 divRes = Div(tileCoord, METATILE_EDGE_TILES);
        tileInMeta = tileCoord - (divRes * METATILE_EDGE_TILES);

        metaYOrOffset = divRes;
        sCachedTileYDivMod[0] = tileCoord;
        sCachedTileYDivMod[1] = metaYOrOffset;
        sCachedTileYDivMod[2] = tileInMeta;

        tileInMetaY = tileInMeta;
    }

    coll = gTerrainActiveCollision;
    mtIndex = (coll->layerMaps[layer])[(metaYOrOffset * coll->mapColumns) + metaX];

    // ((r5 << 3) + (r5 << 2)) == r5 * METATILE_EDGE_TILES
    tileInMeta = ((tileInMetaY << 3) + (tileInMetaY << 2) + tileInMetaX);

    metaYOrOffset = mtIndex * 256;
    mtIndex *= 32;
    i = tileInMeta * 2;
    pMeta = (void *)coll->blockDefs;
    pMeta += metaYOrOffset;
    pMeta += mtIndex;
    pMeta += i;
    result = *(u16 *)pMeta;

    return result;
}

void Terrain_ResetTileCaches(void)
{
    DmaFill32(3, 0, &sCachedTileXDivMod, sizeof(sCachedTileXDivMod));
    DmaFill32(3, 0, &sCachedTileYDivMod, sizeof(sCachedTileYDivMod));
}

s32 Terrain_MeasureTileDistanceAngle(s32 p0, s32 p1, s32 p2, s32 p3, u8 *data, TerrainTileAngleProbeFn func)
{
    u8 dummy[4];
    u8 *dummy_p;

    s32 result;
    s32 funcRes;
    u8 *data1;

    if (data == NULL)
        data = dummy;

    dummy_p = &dummy[0];
    dummy_p++;
    data1 = dummy_p;

    funcRes = func(p0, p1, p2, data1);

    if (funcRes == 0) {
        if (p3 > 0) {
            result = 8 - (p0 % 8u);
        } else {
            result = (p0 % 8u) + 1;
        }
    } else if (funcRes == 8) {
        *data = *data1;

        if (p3 > 0) {
            result = ~(p0 % 8u);
        } else {
            result = (-8) | p0;
        }
    } else {
        *data = *data1;

        if (funcRes > 0) {
            funcRes--;
            result = funcRes - (p0 % 8u);
        } else {
            result = funcRes + (p0 % 8u);
        }
    }

    return result;
}

s32 Terrain_MeasureTileDistance(s32 p0, s32 p1, s32 p2, s32 p3, TerrainTileProbeFn func)
{
    s32 result;
    s32 funcRes = func(p0, p1, p2);

    if (funcRes == 0) {
        if (p3 > 0) {
            result = 8 - (p0 % 8u);
        } else {
            result = (p0 % 8u) + 1;
        }
    } else if (funcRes == 8) {
        if (p3 > 0) {
            result = ~(p0 % 8u);
        } else {
            result = (-8) | p0;
        }
    } else if (funcRes > 0) {
        funcRes--;
        result = funcRes - (p0 % 8u);
    } else {
        result = funcRes + (p0 % 8u);
    }

    return result;
}
