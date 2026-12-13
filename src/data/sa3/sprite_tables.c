#include "data/sprite_data.h"

extern const u8 gObjTiles_4bpp[];
extern u8 gObjTiles_8bpp[];
extern const u32 gUnknown_08358528[];

const SpriteTables gSpriteTables = {
     gAnimations,
     gSpriteDimensions,
     (const u16**const)gSpriteOamData,
     (const u16*)gSpritePalettes,
     gObjTiles_4bpp,
     gObjTiles_8bpp,
     gUnknown_08358528
};
