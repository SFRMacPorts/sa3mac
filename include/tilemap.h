#ifndef INC_TILEMAP_H
#define INC_TILEMAP_H

#define TILEENTRY_INDEX_MASK   0x03FF
#define TILEENTRY_HFLIP_MASK   0x0400
#define TILEENTRY_VFLIP_MASK   0x0800
#define TILEENTRY_PALBANK_MASK 0xF000

// TODO: This should be the type of TerrainCollisionData::metatiles, if that matches anywhere...
typedef struct {
    u16 index : 10;
    u16 xFlip : 1;
    u16 yFlip : 1;
    u16 paletteBank : 4;
} TileEntry;

typedef struct {
    /* 0x00 */ u16 widthTiles;
    /* 0x02 */ u16 heightTiles;
    /* 0x04 */ u16 animFrameBytes;
    /* 0x06 */ u8 animFrames;
    /* 0x07 */ u8 animDelay;
    /* 0x08 */ const u8 *tiles;
    /* 0x0C */ u32 tileBytes;
    /* 0x10 */ const u16 *paletteSrc;
    /* 0x14 */ u16 paletteStart;
    /* 0x16 */ u16 paletteCount;

    // Can be u8* in some instances
    // map = metatiles, when using with non-background map layers
    /* 0x18 */ const u16 *mapEntries;
} TilemapAsset; /* size = 0x1C */

struct StageMapHeader {
    /* 0x00 */ TilemapAsset baseTilemap;
    /* 0x1C */ const u16 *metatileGrid;
    /* 0x20 */ u16 widthMetatiles; // in Metatiles
    /* 0x22 */ u16 heightMetatiles; // in Metatiles
};

#endif // INC_TILEMAP_H
