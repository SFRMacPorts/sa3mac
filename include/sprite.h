#ifndef INC_SPRITE_H
#define INC_SPRITE_H

#include "global.h"
#include "rect.h"

// Version: March 25th, 2024

typedef u16 AnimIndex;

struct GfxCopyDesc {
    /* 0x00 */ const void *src;
    /* 0x04 */ void *dstAddr;
    /* 0x08 */ u16 byteCount;
    /* 0x0A */ AnimIndex animId;
};

// TODO: Put this somewhere else! (or is this already somewhere?)
#define TILEREF_INDEX_BITS  (0x3FF)
#define TILEREF_HFLIP_BIT   (1 << 10)
#define TILEREF_VFLIP_BIT   (1 << 11)
#define TILEREF_HVFLIP_BITS (TILEREF_HFLIP_BIT | TILEREF_VFLIP_BIT)
#define TILEREF_PAL_BITS    (TILEREF_HFLIP_BIT | TILEREF_VFLIP_BIT)

#define BGLAYER_FLAGS_SLOT(id)        (id)
#define BGLAYER_FLAGS_SLOT_MASK          0x3
#define BGLAYER_FLAG_AFFINE_HINT         0x4 // maybe signifying an affine background?
#define BGLAYER_SKIP_TILE_UPLOAD         0x8
#define BGLAYER_SKIP_PALETTE_UPLOAD      0x10
#define BACKGROUND_FLAG_REDRAW_ON_SCROLL 0x20
#define BGLAYER_FLAG_STAGE_METATILES     0x40
#define BACKGROUND_FLAG_FLIP_Y           0x80
#define BACKGROUND_FLAG_FLIP_X           0x100
#define BGLAYER_FLAG_ANIMATE_TILES       0x200
#define BACKGROUND_FLAG_UNUSED_400       0x400
#define BACKGROUND_FLAG_UNUSED_800       0x800
typedef struct {
    /* 0x00 */ struct GfxCopyDesc tileGfx;

    // 'tilesVram' points to tile-index array in VRAM, telling the GBA which tiles
    // to draw on this BG
    //
    // (!!! Data likely different depending on type of BgLayerState (Affine vs.
    // Text). !!!)
    //
    // Data-Structure (16 bits): MSB > PPPPYXTTTTTTTTTT < LSB
    // P = Palette Index
    // Y = Y-Flip
    // X = X-Flip
    // T = TileEntry-Index
    //
    // NOTE: It does NOT point to the tileset!
    /* 0x0C */ u16 *vramMap;

    // Stage-Map: Metatiles
    // Common Tilemaps: TilemapAsset-Tiles
    /* 0x10 */ const u16 *mapSrc;

    // TileEntry-count on each axis
    // - Stage maps: should be 12 (# per metatile)
    // - Common Tilemaps: should be .targetTilesX/Y
    /* 0x14 */ u16 srcMapTilesX;
    /* 0x16 */ u16 srcMapTilesY;

    /* 0x18 */ u16 reserved18;
    /* 0x1A */ u16 reserved1A;
    /* 0x1C */ u16 mapAssetId;
    /* 0x1E */ u16 srcTileX;

    /* 0x20 */ u16 srcTileY;
    /* 0x22 */ u16 destTileX;
    /* 0x24 */ u16 destTileY;

    /* TileEntry-Dimensions for the rendering target */
    /* - Stage maps: DISPLAY_WIDTH/_HEIGHT + 1*TILE_WIDTH */
    /* - Common Tilemaps: full image dimensions */
    /* 0x26 */ u16 viewTilesX;
    /* 0x28 */ u16 viewTilesY;

    /* 0x2A */ u8 paletteOffset;
    /* 0x2B */ u8 animFrameIdx;
    /* 0x2C */ u8 animTicksLeft;

    /* 0x2E */ u16 flags;

    // apparently NOT signed?
    /* 0x30 */ u16 scrollX;
    /* 0x32 */ u16 scrollY;
    /* 0x34 */ u16 lastScrollX;
    /* 0x36 */ u16 lastScrollY;

    /* Only used by stage maps (they are encoded as Tilemaps) */
    /* 0x38 */ const MetatileIndexType *metatileGrid;
    /* 0x3C */ u16 gridWidth;
    /* 0x3E */ u16 gridHeight;
} BgLayerState; /* size = 0x40 */

typedef struct {
    // In SA3 flip-bits are integrated into the oamIndex.
    // X-Flip: Bit 14
    // Y-Flip: Bit 15
    /* 0x00 */ u16 oamIndex;

    // some sprite frames consist of multiple images (of the same size
    // as GBA's Object Attribute Memory, e.g. 8x8, 8x32, 32x64, ...)
    /* 0x02 */ u16 numSubframes;

    // In pixels
    /* 0x04 */ u16 width;
    // In pixels
    /* 0x06 */ u16 height;

    /* 0x08 */ s16 offsetX;
    /* 0x0A */ s16 offsetY;
} SpriteFrameInfo;

typedef struct SpriteFrameInfoRef {
    SpriteFrameInfo base;
    u32 tileListRef;
} SpriteFrameInfoRef;

/* A frame of an animation: a picture and the point of it that sits on the sprite's position
 * (LUA_MOD_PLAN.md Section 3.2). width and height are the picture's. */
typedef struct SpriteFrame {
    u32 picture;
    s16 originX, originY;
    u16 width, height;
    /* TRUE when the animation gave no origin for a mod's own picture (originX/Y are then the
     * picture's centre): on a player it stands on the bottom of the player's collision box in force
     * (Step 3C2 item 7; SpriteStore_FollowCollision). */
    bool8 defaultOrigin;
} SpriteFrame;

// TODO: Verify "(in)active" name
#define HITBOX_SLOT_EMPTY -1
#define HITBOX_SLOT_IN_USE(hb)  ((hb).index != HITBOX_SLOT_EMPTY)

/* A box of a sprite (the hurtbox is box 0, the attack box box 1; LUA_MOD_PLAN.md Section 3.2):
 * edges in pixels around the sprite's position, 16-bit (Step 3C2). */
typedef struct {
    // index: -1 on init; lower 4 bits = index (in anim-cmds)
    /* 0x00 */ s32 index;
    /* 0x04 */ Rect16 bounds;
} HitboxSlot; /* size: 0x0C */

#define SPRITE_PLAYBACK_RATE(speed) ((int)((float)(speed)*0x10))
#define SPRITE_OAM_ORDER_BITS(index)  ((index) << 6)
#define SPRITE_READ_OAM_ORDER(s)  ((((s)->oamOrderBits) & 0x7C0) >> 6)

// NOTE(Jace): The layout of this struct is different
//             to SA1 and SA2, with missing GfxCopyDesc
//             and some layout changes,
//             but overall they are mostly similar.
typedef struct {
    /* 0x00 */ u16 colors;     // the colour list game code or Lua gave the sprite (COLORS_NONE: the animation's)
    /* 0x02 */ u16 animColors; // the list the animation's "colors" step chose (COLORS_NONE: the pictures' own colours)
    /* 0x04 */ u16 look;       // LOOK_NONE or a look (color_store.h)
    /* below the water line (each 16-bit, 0 for none): the colour list the sprite is drawn with instead,
     * else the look put on top; with neither, its list's underwater list, else the zone's water look */
    /* 0x06 */ u16 underwaterColors;
    /* 0x08 */ u16 underwaterLook;
    /* 0x04 */ u32 frameIdx;

    // Bitfield description from KATAM decomp
    /* 0x08 */ u32 frameFlags; // bit 0-4: affine-index / rotscale param selection
                               // bit 5: rotscale enable
                               // bit 6: rotscale double-size
                               // bit 7-8: obj mode -- different (1 bit) in SA3?
                               // bit 9
                               // bit 10 X-Flip
                               // bit 11 Y-Flip
                               // bit 12-13: priority
                               // bit 14: Animation finished
                               // bit 15-16: BgLayerState ID
                               // bit 17
                               // bit 18
                               // bit 19-25(?)
                               // bit 26
                               // bit 27-29(?)
                               // bit 30
                               // bit 31
    /* 0x0C */ u16 animId;
    /* 0x0E */ u16 scriptPos;
    /* 0x10 */ s16 x;
    /* 0x12 */ s16 y;
    /* 0x14 */ s16 oamOrderBits; // bit 6-10: OAM order index
    /* 0x16 */ s16 qFrameTimer; // Q_8_8, in frames
    /* 0x18 */ u16 lastAnimId;
    /* 0x1A */ u8 variant;
    /* 0x1B */ u8 lastVariantId;

    // 0x08 = 0.5x, 0x10 = 1.0x, 0x20 = 2.0x ...
    /* 0x1C */ u8 playbackRate;

    /* 0x1D */ oam_index_t oamFirstSlot;
    /* 0x1E */ u8 subFrameCount;
    /* 0x1F */ u8 unused1F;
    /* 0x20 */ HitboxSlot hitboxSlots[1];
} SpriteInstance; /* size: 0x2C (more with multiple Hitboxes) */

/* The frame a sprite shows now (its animation's frame frameNum); NULL when it shows none. */
/* The colour list a sprite draws with: the one code gave it, else its animation's (0: own colours). */
static inline u16 SpriteColorsOf(const SpriteInstance *s) { return (s->colors != 0) ? s->colors : s->animColors; }
const SpriteFrame *SpriteGetFrame(const SpriteInstance *s);
/* A list made under `name`: the colours the sprite draws with now, `n` colours from `a` and from `b`
 * changed places (the pause menus mark their choice so). */
u16 Sprite_SwappedColors(const SpriteInstance *s, const char *name, int a, int b, int n);

/* A sprite drawn on a background (BgAnim_StepSprite, BgLayer_QueueSprite): where in background
 * video memory its picture's tiles go and its row of the background's colours (background.c). */
void Sprite_SetBgTarget(const SpriteInstance *s, void *bgVram, u8 paletteRow);
/* Every background sprite puts its tiles and colours again (after something wrote over them). */
void Sprite_BgTargetsChanged(void);

// TODO: Merge with SpriteInstance
typedef struct {
    /* 0x00 */ u16 colors;
    /* 0x02 */ u16 animColors;
    /* 0x04 */ u16 look;
    /* 0x06 */ u16 underwaterColors;
    /* 0x08 */ u16 underwaterLook;
    /* 0x04 */ u32 frameIdx;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u16 animId;
    /* 0x0E */ u16 scriptPos;
    /* 0x10 */ s16 x;
    /* 0x12 */ s16 y;
    /* 0x14 */ s16 oamOrderBits;
    /* 0x16 */ s16 qFrameTimer;
    /* 0x18 */ u16 lastAnimId;
    /* 0x1A */ u8 variant;
    /* 0x1B */ u8 lastVariantId;
    /* 0x1C */ u8 playbackRate;
    /* 0x1D */ oam_index_t oamFirstSlot;
    /* 0x1E */ u8 subFrameCount;
    /* 0x1F */ u8 unused1F;
    /* 0x20 */ HitboxSlot hitboxSlots[2];
} SpriteInstanceHb2; /* size: 0x38 */

// TODO: Merge with SpriteInstance
typedef struct {
    /* 0x00 */ u16 colors;
    /* 0x02 */ u16 animColors;
    /* 0x04 */ u16 look;
    /* 0x06 */ u16 underwaterColors;
    /* 0x08 */ u16 underwaterLook;
    /* 0x04 */ u32 frameIdx;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u16 animId;
    /* 0x0E */ u16 scriptPos;
    /* 0x10 */ s16 x;
    /* 0x12 */ s16 y;
    /* 0x14 */ s16 oamOrderBits;
    /* 0x16 */ s16 qFrameTimer;
    /* 0x18 */ u16 lastAnimId;
    /* 0x1A */ u8 variant;
    /* 0x1B */ u8 lastVariantId;
    /* 0x1C */ u8 playbackRate;
    /* 0x1D */ oam_index_t oamFirstSlot;
    /* 0x1E */ u8 subFrameCount;
    /* 0x1F */ u8 unused1F;
    /* 0x20 */ HitboxSlot hitboxSlots[3];
} SpriteInstanceHb3; /* size: 0x44 */

// TODO: Merge with SpriteInstance
typedef struct {
    /* 0x00 */ u16 colors;
    /* 0x02 */ u16 animColors;
    /* 0x04 */ u16 look;
    /* 0x06 */ u16 underwaterColors;
    /* 0x08 */ u16 underwaterLook;
    /* 0x04 */ u32 frameIdx;
    /* 0x08 */ u32 frameFlags;
    /* 0x0C */ u16 animId;
    /* 0x0E */ u16 scriptPos;
    /* 0x10 */ s16 x;
    /* 0x12 */ s16 y;
    /* 0x14 */ s16 oamOrderBits;
    /* 0x16 */ s16 qFrameTimer;
    /* 0x18 */ u16 lastAnimId;
    /* 0x1A */ u8 variant;
    /* 0x1B */ u8 lastVariantId;
    /* 0x1C */ u8 playbackRate;
    /* 0x1D */ oam_index_t oamFirstSlot;
    /* 0x1E */ u8 subFrameCount;
    /* 0x1F */ u8 unused1F;
    /* 0x20 */ HitboxSlot hitboxSlots[5];
} SpriteInstanceHb5; /* size: 0x5C */

typedef struct {
    /* 0x00 */ u16 rotation;

    // TODO:
    //     Does "scaleX" and "scaleY" fit as names?
    //     It's 0x100 or Q_8_8(1.0) for 1x, Q_8_8(2.0) for 2x, etc.
    /* 0x02 */ s16 qScaleX;
    /* 0x04 */ s16 qScaleY;
    /* 0x06 */ s16 x;
    /* 0x08 */ s16 y;
} SpriteAffineParams; /* size 0xA */

// Used in places where the RODATA is u16[n][3] instead of TileLoadEntry.
#define TILELOAD_RAW_COUNT(arr) (arr)[0]
#define TILELOAD_RAW_ANIM(arr)      (arr)[1]
#define TILELOAD_RAW_VARIANT(arr)   (arr)[2]

// Used in places where the RODATA is u16[n][3] instead of TileLoadEntryAnimFirst.
#define TILELOAD2_RAW_ANIM(arr)      (arr)[0]
#define TILELOAD2_RAW_VARIANT(arr)   (arr)[1]
#define TILELOAD2_RAW_COUNT(arr) (arr)[2]

typedef struct {
    /* 0x00 */ u16 tileCount;
    /* 0x02 */ AnimIndex animId;
    /* 0x04 */ u16 variant;
} TileLoadEntryU16;

typedef struct {
    AnimIndex animId;
    u16 variant;
    u16 tileCount;
} TileLoadEntryU16AnimFirst;

typedef struct {
    /* 0x00 */ u32 tileCount;
    /* 0x04 */ AnimIndex animId;
    /* 0x06 */ u8 variant;
} TileLoadEntry;

// TileLoadEntry, but ordered differently
typedef struct {
    /* 0x00 */ AnimIndex animId;
    /* 0x02 */ u8 variant;
    /* 0x04 */ u32 tileCount;
} TileLoadEntryAnimFirst;

// TileLoadEntry, but ordered differently
typedef struct {
    /* 0x00 */ AnimIndex animId;
    /* 0x02 */ u8 variant;
    /* 0x04 */ u16 tileCount;
    /* 0x06 */ u16 unk6;
} TileLoadEntryAnimFirst16;

extern const u8 kSpriteOamShapeDims[12][2];

typedef enum {
    ANIM_STEP_SWITCHED = -1,
    ANIM_STEP_FINISHED = 0,
    ANIM_STEP_CONTINUE = +1,

    // Necessary to make -fshort-enums match
    ANIM_STEP_WIDTH_PAD = 0x7FFFFFFF
} AnimStepResult;

AnimStepResult SpriteAnim_Step(SpriteInstance *s);
AnimStepResult BgAnim_StepSprite(SpriteInstance *s); // NOTE: Move into background.h, like SA2!

void Sprite_DisplayCulledSubframes(SpriteInstance *s);
void SpriteDraw_Emit(SpriteInstance *s);
void SpriteDraw_EmitAtOffsets(SpriteInstance *s, PointS16 *positions, u8 count);
void BgLayer_RenderTilemap(BgLayerState *);
bool32 BgLayer_ProcessCopyQueue(void);
u32 BgLayer_DrawQueuedSprites(void);
u32 BgLayer_FillQueuedRects(void);
s32 Sprite_CalcVectorAngle(s16 x, s16 y);
void SpriteOam_FlushOrdered(void);
OamData *SpriteOam_Claim(u8 order);

// SA2
//
// SpriteXform_Apply
void SpriteXform_Apply(SpriteInstance *sprite, SpriteAffineParams *transform);
void SpriteXform_ApplyWithGlobals(SpriteInstance *, SpriteAffineParams *);
// void Sprite_TransformWithAnchorScale(SpriteInstance *, SpriteAffineParams *);
//
//
void BgLayer_ComputeAffineReg(u16 rotation, s16 qScaleX, s16 qScaleY, s16 pivotX, s16 pivotY, s16 screenX, s16 screenY, BgAffineParams *affine);
// void sub_8006228(u8 p0, u8 p1, u8 p2, u8 p3, u8 p4, u8 p5);
// void sub_80064A8(u8 p0, u8 p1, u8 p2, u8 p3, u8 p4, u8 p5);
//
// s32 sub_80036E0(SpriteInstance *);
// void sub_8003914(SpriteInstance *);
// void sub_80047A0(u16, s16, s16, u16);
//
s32 Sprite_CalcVectorAngle(s16 x, s16 y);

extern u8 gAffineSlotNext; // related to SpriteInstance.frameFlags

#define SPRITE_READ_ANIM_ID(s) ((s)->animId)

#define SPRITE_ANIM_CHANGED(sprite) (((sprite)->lastVariantId != (sprite)->variant) || ((sprite)->lastAnimId != (sprite)->animId))

#define SPRITE_RESTART_IF_ANIM_CHANGED(_sprite)                                                                                               \
    if (SPRITE_ANIM_CHANGED(_sprite)) {                                                                                                     \
        (_sprite)->lastVariantId = (_sprite)->variant;                                                                                       \
        (_sprite)->lastAnimId = (_sprite)->animId;                                                                                             \
        (_sprite)->scriptPos = 0;                                                                                                         \
        (_sprite)->qFrameTimer = 0;                                                                                                         \
        (_sprite)->animColors = 0;                                                                                                         \
        FRAME_BIT_LOWER(_sprite, ANIM_OVER);                                                                                             \
    }

#define SPRITE_TOGGLE_FLIP_X(sprite) (sprite)->frameFlags ^= FRAME_BIT_MASK_X_FLIP;
#define SPRITE_TOGGLE_FLIP_Y(sprite) (sprite)->frameFlags ^= FRAME_BIT_MASK_Y_FLIP;

// TODO: Maybe rename this and move if out?
#define SPRITE_SWITCH_ANIM_IF_DIRTY(_sprite)                                                                                                  \
    if (SPRITE_ANIM_CHANGED(_sprite)) {                                                                                                     \
        (_sprite)->prevVariant = (_sprite)->variant;                                                                                       \
        (_sprite)->prevAnim = (_sprite)->graphics.anim;                                                                                    \
        (_sprite)->animCursor = 0;                                                                                                         \
        (_sprite)->qAnimDelay = 0;                                                                                                         \
        (_sprite)->animColors = 0;                                                                                                         \
        FRAME_BIT_LOWER(_sprite, ANIM_OVER);                                                                                             \
    }

#define SPRITE_SET_ANIM_VARIANT_ORDER(_sprite, _anim, _variant, _order)                                                                                 \
    _sprite->animId = _anim;                                                                                                                 \
    _sprite->variant = _variant;                                                                                                           \
    _sprite->oamOrderBits = SPRITE_OAM_ORDER_BITS(_order);

#define SPRITE_RESET_PLAYBACK(_sprite, _speed)                                                                                                \
    _sprite->scriptPos = 0;                                                                                                               \
    _sprite->qFrameTimer = 0;                                                                                                               \
    _sprite->lastVariantId = -1;                                                                                                             \
    _sprite->playbackRate = SPRITE_PLAYBACK_RATE(_speed);                                                                                        \
    _sprite->colors = 0;                                                                                                                   \
    _sprite->animColors = 0;                                                                                                               \
    _sprite->look = 0;                                                                                                                     \
    _sprite->underwaterColors = 0;                                                                                                         \
    _sprite->underwaterLook = 0;                                                                                                           \
    _sprite->hitboxSlots[0].index = -1;

#define SPRITE_SET_ANIM_AND_RESET(_sprite, _anim, _variant, _order)                                                                      \
    SPRITE_SET_ANIM_VARIANT_ORDER(_sprite, _anim, _variant, _order);                                                                                    \
    SPRITE_RESET_PLAYBACK(_sprite, 1.0);

#define SPRITE_SETUP_ALLOC_AT_ORIGIN(_sprite, _anim, _variant, _order, _priority)                                                                  \
    SPRITE_SET_ANIM_VARIANT_ORDER(_sprite, _anim, _variant, _order);                                                                                    \
    _sprite->x = 0;                                                                                                                        \
    _sprite->y = 0;                                                                                                                        \
    SPRITE_RESET_PLAYBACK(_sprite, 1.0)                                                                                                       \
    _sprite->frameFlags = FRAME_BIT_FIELD(PRIORITY, _priority);

#define SPRITE_SETUP_NO_ALLOC(_sprite, _anim, _variant, _order, _priority, _flags)                                                      \
    SPRITE_SET_ANIM_AND_RESET(_sprite, _anim, _variant, _order);                                                                         \
    _sprite->frameFlags = (FRAME_BIT_FIELD(PRIORITY, _priority) | (_flags));

#define SPRITE_SETUP_ORDER_FLAGS_ONLY(_sprite, _order, _priority, _flags)                                                               \
    _sprite->unk1A = SPRITE_OAM_ORDER_BITS(_order);                                                                                             \
    SPRITE_RESET_PLAYBACK(_sprite, 1.0);                                                                                                      \
    _sprite->frameFlags = (FRAME_BIT_FIELD(PRIORITY, _priority) | (_flags));

#define SPRITE_SETUP_FULL(_sprite, _anim, _variant, _order, _priority)                                                                           \
    SPRITE_SETUP_NO_ALLOC(_sprite, _anim, _variant, _order, _priority, 0);

#define FRAME_BIT_POS(name) (FRAME_BIT_POS_##name)

#define FRAME_BIT_FIELD(flagName, value) ((value) << FRAME_BIT_POS(flagName))

#define FRAME_BIT_GET(sprite, flagName) (((sprite)->frameFlags & (FRAME_BIT_MASK_##flagName)) >> (FRAME_BIT_POS(flagName)))

#define FRAME_BIT_LOWER(sprite, flagName) (sprite)->frameFlags &= ~(FRAME_BIT_MASK_##flagName)

#define FRAME_BIT_RAISE(sprite, flagName) (sprite)->frameFlags |= (FRAME_BIT_MASK_##flagName)

#define FRAME_BIT_TOGGLE(sprite, flagName) (sprite)->frameFlags ^= (FRAME_BIT_MASK_##flagName)

#define FRAME_BIT_ASSIGN(sprite, flagName, value) (sprite)->frameFlags |= FRAME_BIT_FIELD(flagName, value)

#define FRAME_BIT_POS_ROT_SCALE             0
#define FRAME_BIT_POS_ROT_SCALE_ENABLE      5
#define FRAME_BIT_POS_ROT_SCALE_DOUBLE_SIZE 6
#define FRAME_BIT_POS_OBJ_MODE              7
#define FRAME_BIT_POS_MOSAIC                9
#define FRAME_BIT_POS_X_FLIP                10
#define FRAME_BIT_POS_Y_FLIP                11
#define FRAME_BIT_POS_PRIORITY              12
#define FRAME_BIT_POS_ANIM_OVER             14
#define FRAME_BIT_POS_BG_ID                 15
#define FRAME_BIT_POS_GLOBAL_OFFSET         17
#define FRAME_BIT_POS_SKIP_PALETTE_LOAD     18
#define FRAME_BIT_POS_SKIP_TILE_LOAD        19
#define FRAME_BIT_POS_25                    25
#define FRAME_BIT_POS_FRAME_TILES_PENDING   26
#define FRAME_BIT_POS_UNUSED_30             30
#define FRAME_BIT_POS_UNUSED_31             31

#define FRAME_BIT_MASK_ROT_SCALE             FRAME_BIT_FIELD(ROT_SCALE, 0x1F)
#define FRAME_BIT_MASK_ROT_SCALE_ENABLE      FRAME_BIT_FIELD(ROT_SCALE_ENABLE, 1)
#define FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE FRAME_BIT_FIELD(ROT_SCALE_DOUBLE_SIZE, 1)
#define FRAME_BIT_MASK_OBJ_MODE              FRAME_BIT_FIELD(OBJ_MODE, 3)
#define FRAME_BIT_MASK_MOSAIC                FRAME_BIT_FIELD(MOSAIC, 1)
#define FRAME_BIT_MASK_X_FLIP                FRAME_BIT_FIELD(X_FLIP, 1) // 0x400
#define FRAME_BIT_MASK_Y_FLIP                FRAME_BIT_FIELD(Y_FLIP, 1) // 0x800
#define FRAME_BIT_MASK_PRIORITY              FRAME_BIT_FIELD(PRIORITY, 3) // 0x3000
#define FRAME_BIT_MASK_ANIM_OVER             FRAME_BIT_FIELD(ANIM_OVER, 1)
#define FRAME_BIT_MASK_BG_ID                 FRAME_BIT_FIELD(BG_ID, 3)
#define FRAME_BIT_MASK_GLOBAL_OFFSET         FRAME_BIT_FIELD(GLOBAL_OFFSET, 1)
#define FRAME_BIT_MASK_SKIP_PALETTE_LOAD     FRAME_BIT_FIELD(SKIP_PALETTE_LOAD, 1)
#define FRAME_BIT_MASK_SKIP_TILE_LOAD        FRAME_BIT_FIELD(SKIP_TILE_LOAD, 1)
#define FRAME_BIT_MASK_WATER_SURFACE         FRAME_BIT_FIELD(25, 1)
#define FRAME_BIT_MASK_FRAME_TILES_PENDING   FRAME_BIT_FIELD(FRAME_TILES_PENDING, 1)
#define FRAME_BIT_MASK_UNUSED_30             FRAME_BIT_FIELD(UNUSED_30, 1)
#define FRAME_BIT_MASK_UNUSED_31             FRAME_BIT_FIELD(UNUSED_31, 1)

#endif
