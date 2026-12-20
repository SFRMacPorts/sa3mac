/*
 * GPU renderer (Metal). A direct port of the OpenGL ES 2 renderer: there is no CPU rasteriser in normal play.
 * DrawFrame only steps the game's per-scanline register changes (HBlank/HDMA/VCount) and records them; VDraw
 * hands the records to this file.
 *
 * The CPU turns a frame into textured quads and the GPU only looks textures up and blends:
 *   - tile and picture backgrounds: one quad per visible tile / picture run, bands where the scroll changes
 *   - sprites: one quad each, between the layers in priority order
 *   - GBA alpha blends: constant-colour blending; windows and "blend only over a second target": the stencil buffer
 *   - the parallax background: drawn first into the same target under its own transform
 *   - rotated / scaled backgrounds and mosaic keep a per-pixel shader for that layer
 * Everything is one pass into the world target, which is then drawn into SDL's Metal frame.
 *
 * The drawing code keeps the shape of the OpenGL one: the Mgl* functions below are the handful of GL calls it
 * used, each carried out with its Metal equivalent (one render pipeline per program, blend and vertex layout).
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CourseTimeEntry MacTimeRecord
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#undef CourseTimeEntry
#undef SYSTEM_CLOCK
#undef MIN
#undef MAX
#undef ABS

#include <SDL.h>

#include "global.h"
#include "platform/platform.h"
#include "core.h"
#include "flags.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/shared/stage/water_effects.h"
#include "gba/defines.h"
#include "gba/io_reg.h"
#include "gba/types.h"
#include "platform/shared/dma.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/palette_store.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/box_view.h"
#include "platform/shared/video_config.h"
#include "metal_render.h"

#ifndef TILE_WIDTH
#define TILE_WIDTH 8
#endif

extern uint8_t REG_BASE[IO_SIZE];
extern uint16_t PLTT[PLTT_SIZE / sizeof(uint16_t)];
extern uint8_t VRAM[VRAM_SIZE];
extern uint8_t OAM[OAM_SIZE];
extern SDL_Window *sdlWindow;
extern SDL_Renderer *sdlRenderer;

#define isbgEnabled(x) ((REG_DISPCNT >> 8) & 0xF) & (1 << x)

static inline uint16_t getBgPA(int bg) { return (bg == 2) ? REG_BG2PA : ((bg == 3) ? REG_BG3PA : 0); }
static inline uint16_t getBgPC(int bg) { return (bg == 2) ? REG_BG2PC : ((bg == 3) ? REG_BG3PC : 0); }

static inline uint32_t Bgr555ToAbgr8888(uint16_t c, uint8_t a)
{
    uint32_t r5 = c & 0x1Fu;
    uint32_t g5 = (c >> 5) & 0x1Fu;
    uint32_t b5 = (c >> 10) & 0x1Fu;
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g5 << 3) | (g5 >> 2);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);
    return ((uint32_t)a << 24) | (b8 << 16) | (g8 << 8) | r8;
}

static inline bool BgLayerCropsY(const BgPictureRuntimeOpts *rt, s64 y)
{
    return rt != NULL && rt->hasCrop && (y < (s64)rt->cropY || y >= (s64)rt->cropY + (s64)rt->cropHeight);
}

static inline unsigned int EffectiveBlendMode(void)
{
    unsigned int mode = (REG_BLDCNT >> 6) & 3u;
    if (mode == 1u) {
        unsigned int eva = REG_BLDALPHA & 0x1Fu;
        unsigned int evb = (REG_BLDALPHA >> 8) & 0x1Fu;
        if (eva >= 16u && evb == 0u) {
            return 0u;
        }
    } else if (mode == 2u || mode == 3u) {
        if ((REG_BLDY & 0x1Fu) == 0u) {
            return 0u;
        }
    }
    return mode;
}

/* ------------------------------------------------------------------------------------------ */
/* the GL calls the renderer uses, on Metal */

typedef unsigned int MGLuint;
typedef int MGLint;
typedef float MGLfloat;
typedef unsigned int MGLenum;
typedef unsigned char MGLboolean;

enum {
    MGL_FALSE = 0,
    MGL_TRUE = 1,
    MGL_TEXTURE_2D = 0x0DE1,
    MGL_TEXTURE0 = 0x84C0,
    MGL_LUMINANCE = 0x1909,
    MGL_LUMINANCE_ALPHA = 0x190A,
    MGL_RGBA = 0x1908,
    MGL_UNSIGNED_BYTE = 0x1401,
    MGL_SHORT = 0x1402,
    MGL_UNSIGNED_SHORT = 0x1403,
    MGL_FLOAT = 0x1406,
    MGL_TRIANGLES = 0x0004,
    MGL_BLEND = 0x0BE2,
    MGL_SCISSOR_TEST = 0x0C11,
    MGL_STENCIL_TEST = 0x0B90,
    MGL_DEPTH_TEST = 0x0B71,
    MGL_UNPACK_ALIGNMENT = 0x0CF5,
    MGL_ONE = 1,
    MGL_SRC_ALPHA = 0x0302,
    MGL_ONE_MINUS_SRC_ALPHA = 0x0303,
    MGL_CONSTANT_COLOR = 0x8001,
    MGL_CONSTANT_ALPHA = 0x8003,
    MGL_EQUAL = 0x0202,
    MGL_ALWAYS = 0x0207,
    MGL_GREATER = 0x0204,
    MGL_KEEP = 0x1E00,
    MGL_REPLACE = 0x1E01,
    MGL_INVERT = 0x150A,
};

enum { MGL_PROG_BG = 1, MGL_PROG_SPR, MGL_PROG_MESH, MGL_PROG_SOLID, MGL_PROG_COPY, MGL_PROG_END };
enum { MGL_BLEND_NONE = 0, MGL_BLEND_CONST, MGL_BLEND_ALPHA, MGL_BLEND_N };

#define MGL_MAX_TEX 8192
#define MGL_UNITS 8
#define MGL_UNIFORMS 16
#define MGL_VB_BYTES (32u * 1024u * 1024u)

typedef struct {
    const char *vs, *fs;
    const char *names[MGL_UNIFORMS];
    float block[MGL_UNIFORMS * 4];
} MglProgram;

static id<MTLDevice> sMtlDev;
static id<MTLCommandQueue> sMtlQueue;
static id<MTLLibrary> sMtlLib;
static id<MTLCommandBuffer> sMtlCmd;
static id<MTLRenderCommandEncoder> sMtlEnc;
static id<MTLSamplerState> sMtlSampler;
static id<MTLBuffer> sMtlVb;
static id<MTLTexture> sMtlDummy;
static id<MTLTexture> sMglTex[MGL_MAX_TEX];
static bool sMglTexUsed[MGL_MAX_TEX];
static id<MTLTexture> sMglStencil[2];
static id<MTLRenderPipelineState> sMglPipe[MGL_PROG_END][2][MGL_BLEND_N][2];
static id<MTLRenderPipelineState> sMglPresentPipe[2];
static id<MTLDepthStencilState> sMglDs[64];
static uint32_t sMglDsKey[64];
static int sMglDsN;
static MTLPixelFormat sMglPresentFormat;

static MglProgram sMglProg[MGL_PROG_END] = {
    [MGL_PROG_BG] = { "vsFull", "fsBg",
                      { "uKind", "uBg", "uYOff", "uSize", "uPalRows", "uMapSize", "uCharBase", "uBpp8", "uUseValid", "uPicInfo", "uFlags",
                        "uCrop", "uAff", "uFade" } },
    [MGL_PROG_SPR] = { "vsQuad", "fsSpr",
                       { "uView", "uWaterY", "uSemi", "uHud", "uFade", "uEvy", "uCullOn", "uYOff", "uFadeC", "uTex", "uCenter", "uMat",
                         "uFlip", "uMos", "uCullRect" } },
    [MGL_PROG_MESH] = { "vsMesh", "fsMesh", { "uView", "uXf", "uTexSize", "uFade" } },
    [MGL_PROG_SOLID] = { "vsQuad", "fsSolid", { "uView", "uColor", "uFade" } },
    [MGL_PROG_COPY] = { "vsCopy", "fsCopy", { "uUvRect" } },
};

static struct {
    MGLuint prog;
    int unit;
    MGLuint bound[MGL_UNITS];
    bool blend, scissor, stencil, colorOn;
    int blendKind;
    float blendColor[4];
    int sx, sy, sw, sh;
    MGLenum stFunc, stOp;
    uint32_t stRef, stReadMask, stWriteMask;
    const uint8_t *attrPtr;
    MGLenum attrType;
    int passW, passH;
    size_t vbUsed;
    bool meshUploaded;
    size_t meshOffset;
} sMgl;

static bool GpuVtxRange(const void *p, const void **base, size_t *bytes);

static MGLuint MglGenTexture(void)
{
    static MGLuint next = 1;
    for (int n = 0; n < MGL_MAX_TEX - 1; n++) {
        MGLuint t = next;
        next = (next + 1 < MGL_MAX_TEX) ? next + 1 : 1;
        if (!sMglTexUsed[t]) {
            sMglTexUsed[t] = true;
            return t;
        }
    }
    return 0;
}

static void MglDeleteTextures(int n, const MGLuint *t)
{
    for (int k = 0; k < n; k++) {
        if (t[k] > 0 && t[k] < MGL_MAX_TEX) {
            sMglTex[t[k]] = nil;
            sMglTexUsed[t[k]] = false;
        }
    }
}

static void MglActiveTexture(MGLenum unit) { sMgl.unit = (int)(unit - MGL_TEXTURE0) & (MGL_UNITS - 1); }
static void MglBindTexture(MGLenum target, MGLuint tex)
{
    (void)target;
    sMgl.bound[sMgl.unit] = tex;
}
static void MglPixelStorei(MGLenum name, MGLint v)
{
    (void)name;
    (void)v;
}

static int MglFormat(MGLenum fmt, MTLPixelFormat *out)
{
    switch (fmt) {
        case MGL_LUMINANCE:
            *out = MTLPixelFormatR8Unorm;
            return 1;
        case MGL_LUMINANCE_ALPHA:
            *out = MTLPixelFormatRG8Unorm;
            return 2;
        default:
            *out = MTLPixelFormatRGBA8Unorm;
            return 4;
    }
}

/* A new image for the bound texture. It is always a new Metal texture, so draws already encoded keep the old one. */
static void MglTexImage2D(MGLenum target, MGLint level, MGLint ifmt, int w, int h, int border, MGLenum fmt, MGLenum type, const void *data)
{
    MGLuint t = sMgl.bound[sMgl.unit];
    MTLPixelFormat pf;
    int bpp = MglFormat(fmt, &pf);
    (void)target;
    (void)level;
    (void)ifmt;
    (void)border;
    (void)type;
    if (t == 0 || w <= 0 || h <= 0) {
        return;
    }
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pf width:(NSUInteger)w height:(NSUInteger)h mipmapped:NO];
    d.usage = MTLTextureUsageShaderRead;
    sMglTex[t] = [sMtlDev newTextureWithDescriptor:d];
    if (data != NULL) {
        [sMglTex[t] replaceRegion:MTLRegionMake2D(0, 0, (NSUInteger)w, (NSUInteger)h)
                      mipmapLevel:0
                        withBytes:data
                      bytesPerRow:(NSUInteger)(w * bpp)];
    }
}

static void MglTexSubImage2D(MGLenum target, MGLint level, int x, int y, int w, int h, MGLenum fmt, MGLenum type, const void *data)
{
    MGLuint t = sMgl.bound[sMgl.unit];
    MTLPixelFormat pf;
    int bpp = MglFormat(fmt, &pf);
    (void)target;
    (void)level;
    (void)type;
    if (t == 0 || sMglTex[t] == nil || w <= 0 || h <= 0 || data == NULL) {
        return;
    }
    [sMglTex[t] replaceRegion:MTLRegionMake2D((NSUInteger)x, (NSUInteger)y, (NSUInteger)w, (NSUInteger)h)
                  mipmapLevel:0
                    withBytes:data
                  bytesPerRow:(NSUInteger)(w * bpp)];
}

/* A texture the GPU draws into (the world target, the HUD sprite layer). */
static MGLuint MglNewTarget(int w, int h)
{
    MGLuint t = MglGenTexture();
    if (t == 0) {
        return 0;
    }
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                 width:(NSUInteger)w
                                                                                height:(NSUInteger)h
                                                                             mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModeShared; /* read back by headless runs */
    sMglTex[t] = [sMtlDev newTextureWithDescriptor:d];
    return t;
}

static void MglUseProgram(MGLuint p) { sMgl.prog = p; }

static MGLint MglGetUniformLocation(MGLuint p, const char *name)
{
    if (p == 0 || p >= MGL_PROG_END) {
        return -1;
    }
    for (int k = 0; k < MGL_UNIFORMS; k++) {
        if (sMglProg[p].names[k] != NULL && strcmp(sMglProg[p].names[k], name) == 0) {
            return k;
        }
    }
    return -1; /* the samplers: their texture units are fixed in the shaders */
}

static void MglUniform4f(MGLint loc, float a, float b, float c, float d)
{
    if (loc >= 0 && loc < MGL_UNIFORMS && sMgl.prog != 0) {
        float *u = &sMglProg[sMgl.prog].block[loc * 4];
        u[0] = a;
        u[1] = b;
        u[2] = c;
        u[3] = d;
    }
}
static void MglUniform2f(MGLint loc, float a, float b) { MglUniform4f(loc, a, b, 0.f, 0.f); }
static void MglUniform1f(MGLint loc, float a) { MglUniform4f(loc, a, 0.f, 0.f, 0.f); }
static void MglUniform1i(MGLint loc, int v)
{
    (void)loc;
    (void)v;
}

static void MglEnableVertexAttribArray(MGLuint i) { (void)i; }
static void MglDisableVertexAttribArray(MGLuint i) { (void)i; }
static void MglVertexAttribPointer(MGLuint idx, int size, MGLenum type, MGLboolean norm, int stride, const void *ptr)
{
    (void)size;
    (void)norm;
    (void)stride;
    if (idx == 0) {
        sMgl.attrPtr = (const uint8_t *)ptr;
        sMgl.attrType = type;
    }
}

static void MglSetCap(MGLenum cap, bool on)
{
    if (cap == MGL_BLEND) {
        sMgl.blend = on;
    } else if (cap == MGL_SCISSOR_TEST) {
        sMgl.scissor = on;
    } else if (cap == MGL_STENCIL_TEST) {
        sMgl.stencil = on;
    }
}
static void MglEnable(MGLenum cap) { MglSetCap(cap, true); }
static void MglDisable(MGLenum cap) { MglSetCap(cap, false); }
static void MglBlendColor(float r, float g, float b, float a)
{
    sMgl.blendColor[0] = r;
    sMgl.blendColor[1] = g;
    sMgl.blendColor[2] = b;
    sMgl.blendColor[3] = a;
}
static void MglBlendFunc(MGLenum s, MGLenum d)
{
    (void)d;
    sMgl.blendKind = (s == MGL_CONSTANT_COLOR) ? MGL_BLEND_CONST : MGL_BLEND_ALPHA;
}
static void MglBlendFuncSeparate(MGLenum s, MGLenum d, MGLenum sa, MGLenum da)
{
    (void)sa;
    (void)da;
    MglBlendFunc(s, d);
}
static void MglStencilFunc(MGLenum func, MGLint ref, MGLuint mask)
{
    sMgl.stFunc = func;
    sMgl.stRef = (uint32_t)ref;
    sMgl.stReadMask = mask;
}
static void MglStencilOp(MGLenum sfail, MGLenum zfail, MGLenum zpass)
{
    (void)sfail;
    (void)zfail;
    sMgl.stOp = zpass;
}
static void MglStencilMask(MGLuint mask) { sMgl.stWriteMask = mask; }
static void MglColorMask(MGLboolean r, MGLboolean g, MGLboolean b, MGLboolean a)
{
    (void)g;
    (void)b;
    (void)a;
    sMgl.colorOn = (r != 0);
}
static void MglScissor(int x, int y, int w, int h)
{
    sMgl.sx = x;
    sMgl.sy = y;
    sMgl.sw = w;
    sMgl.sh = h;
}
static void MglInvalidateVtx(void) { sMgl.meshUploaded = false; }

static MTLVertexDescriptor *MglVertexLayout(int layout)
{
    MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
    if (layout == 0) {
        /* two floats: sprite and backdrop quads, full-screen triangles */
        vd.attributes[0].format = MTLVertexFormatFloat2;
        vd.attributes[0].offset = 0;
        vd.attributes[0].bufferIndex = 0;
        vd.layouts[0].stride = 8;
    } else {
        /* GpuVtx: position, texture pixel, (first palette index, palette row) */
        vd.attributes[0].format = MTLVertexFormatShort2;
        vd.attributes[0].offset = 0;
        vd.attributes[0].bufferIndex = 0;
        vd.attributes[1].format = MTLVertexFormatUShort2;
        vd.attributes[1].offset = 4;
        vd.attributes[1].bufferIndex = 0;
        vd.attributes[2].format = MTLVertexFormatUChar2;
        vd.attributes[2].offset = 8;
        vd.attributes[2].bufferIndex = 0;
        vd.layouts[0].stride = 12;
    }
    vd.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
    return vd;
}

static id<MTLRenderPipelineState> MglPipeline(MGLuint prog, int layout, int blend, bool colorOn)
{
    id<MTLRenderPipelineState> ps = sMglPipe[prog][layout][blend][colorOn ? 1 : 0];
    if (ps != nil) {
        return ps;
    }
    MTLRenderPipelineDescriptor *d = [[MTLRenderPipelineDescriptor alloc] init];
    NSError *err = nil;
    d.vertexFunction = [sMtlLib newFunctionWithName:[NSString stringWithUTF8String:sMglProg[prog].vs]];
    d.fragmentFunction = [sMtlLib newFunctionWithName:[NSString stringWithUTF8String:sMglProg[prog].fs]];
    d.vertexDescriptor = MglVertexLayout(layout);
    d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
    d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
    d.colorAttachments[0].writeMask = colorOn ? MTLColorWriteMaskAll : MTLColorWriteMaskNone;
    (void)blend; /* blending is done in the fragment shaders (gbaBlend) */
    ps = [sMtlDev newRenderPipelineStateWithDescriptor:d error:&err];
    if (ps == nil) {
        SDL_Log("[GPU] pipeline %s/%s failed: %s", sMglProg[prog].vs, sMglProg[prog].fs, err ? err.localizedDescription.UTF8String : "?");
    }
    sMglPipe[prog][layout][blend][colorOn ? 1 : 0] = ps;
    return ps;
}

/* The sprite draws that blend with the "under" picture instead of the target (blend kind 3 in fsSpr). */
static bool sMglUnder = false;
static MGLuint sMglUnderTex = 0;
static int sMglUnderEva = 16, sMglUnderEvb = 0;


static id<MTLDepthStencilState> MglDepthStencil(void)
{
    uint32_t key = 0;
    if (sMgl.stencil) {
        key = 1u | ((sMgl.stFunc == MGL_EQUAL) ? 2u : ((sMgl.stFunc == MGL_GREATER) ? 32u : 0u)) | ((sMgl.stOp == MGL_REPLACE) ? 4u : ((sMgl.stOp == MGL_INVERT) ? 8u : 0u))
              | ((sMgl.stReadMask & 0xFFu) << 8) | ((sMgl.stWriteMask & 0xFFu) << 16);
    }
    for (int k = 0; k < sMglDsN; k++) {
        if (sMglDsKey[k] == key) {
            return sMglDs[k];
        }
    }
    MTLDepthStencilDescriptor *d = [[MTLDepthStencilDescriptor alloc] init];
    d.depthCompareFunction = MTLCompareFunctionAlways;
    d.depthWriteEnabled = NO;
    if (sMgl.stencil) {
        MTLStencilDescriptor *s = [[MTLStencilDescriptor alloc] init];
        s.stencilCompareFunction = (sMgl.stFunc == MGL_EQUAL) ? MTLCompareFunctionEqual : ((sMgl.stFunc == MGL_GREATER) ? MTLCompareFunctionGreater : MTLCompareFunctionAlways);
        s.stencilFailureOperation = MTLStencilOperationKeep;
        s.depthFailureOperation = MTLStencilOperationKeep;
        s.depthStencilPassOperation = (sMgl.stOp == MGL_REPLACE) ? MTLStencilOperationReplace
                                                                 : ((sMgl.stOp == MGL_INVERT) ? MTLStencilOperationInvert : MTLStencilOperationKeep);
        s.readMask = sMgl.stReadMask & 0xFFu;
        s.writeMask = sMgl.stWriteMask & 0xFFu;
        d.frontFaceStencil = s;
        d.backFaceStencil = s;
    }
    id<MTLDepthStencilState> ds = [sMtlDev newDepthStencilStateWithDescriptor:d];
    if (sMglDsN < 64) {
        sMglDsKey[sMglDsN] = key;
        sMglDs[sMglDsN++] = ds;
    }
    return ds;
}

/* The vertices of a draw, copied into the frame's vertex buffer. The layer geometry (sVtx) goes up once. */
static bool MglVertices(const uint8_t *src, size_t bytes, size_t *outOffset)
{
    const void *base = NULL;
    size_t all = 0;
    if (GpuVtxRange(src, &base, &all)) {
        if (!sMgl.meshUploaded) {
            if (sMgl.vbUsed + all > MGL_VB_BYTES) {
                return false;
            }
            memcpy((uint8_t *)sMtlVb.contents + sMgl.vbUsed, base, all);
            sMgl.meshOffset = sMgl.vbUsed;
            sMgl.vbUsed = (sMgl.vbUsed + all + 3u) & ~(size_t)3u;
            sMgl.meshUploaded = true;
        }
        *outOffset = sMgl.meshOffset + (size_t)(src - (const uint8_t *)base);
        return true;
    }
    if (sMgl.vbUsed + bytes > MGL_VB_BYTES) {
        return false;
    }
    memcpy((uint8_t *)sMtlVb.contents + sMgl.vbUsed, src, bytes);
    *outOffset = sMgl.vbUsed;
    sMgl.vbUsed = (sMgl.vbUsed + bytes + 3u) & ~(size_t)3u;
    return true;
}

static void MglDrawArrays(MGLenum mode, MGLint first, MGLint count)
{
    int layout = (sMgl.attrType == MGL_FLOAT) ? 0 : 1;
    size_t stride = layout ? 12 : 8;
    size_t offset = 0;
    int x0 = 0, y0 = 0, x1 = sMgl.passW, y1 = sMgl.passH;
    MGLuint p = sMgl.prog;
    id<MTLRenderPipelineState> ps;
    (void)mode;
    if (sMtlEnc == nil || count <= 0 || p == 0 || sMgl.attrPtr == NULL) {
        return;
    }
    if (sMgl.scissor) {
        x0 = MAX(sMgl.sx, 0);
        y0 = MAX(sMgl.sy, 0);
        x1 = MIN(sMgl.sx + sMgl.sw, sMgl.passW);
        y1 = MIN(sMgl.sy + sMgl.sh, sMgl.passH);
    }
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    ps = MglPipeline(p, layout, MGL_BLEND_NONE, sMgl.colorOn);
    if (ps == nil || !MglVertices(sMgl.attrPtr + (size_t)first * stride, (size_t)count * stride, &offset)) {
        return;
    }
    [sMtlEnc setRenderPipelineState:ps];
    [sMtlEnc setDepthStencilState:MglDepthStencil()];
    [sMtlEnc setStencilReferenceValue:sMgl.stRef];
    [sMtlEnc setBlendColorRed:sMgl.blendColor[0] green:sMgl.blendColor[1] blue:sMgl.blendColor[2] alpha:sMgl.blendColor[3]];
    [sMtlEnc setScissorRect:(MTLScissorRect) { (NSUInteger)x0, (NSUInteger)y0, (NSUInteger)(x1 - x0), (NSUInteger)(y1 - y0) }];
    for (int u = 0; u < 6; u++) {
        id<MTLTexture> t = sMglTex[sMgl.bound[u]];
        [sMtlEnc setFragmentTexture:(t != nil) ? t : sMtlDummy atIndex:(NSUInteger)u];
    }
    [sMtlEnc setFragmentTexture:(sMglUnder && sMglTex[sMglUnderTex] != nil) ? sMglTex[sMglUnderTex] : sMtlDummy atIndex:6];
    [sMtlEnc setFragmentSamplerState:sMtlSampler atIndex:0];
    [sMtlEnc setVertexBuffer:sMtlVb offset:offset atIndex:0];
    /* the blend of this draw, for gbaBlend: kind, EVA and EVB in sixteenths */
    sMglProg[p].block[60] = (float)(sMgl.blend ? sMgl.blendKind : MGL_BLEND_NONE);
    sMglProg[p].block[61] = (float)(int)(sMgl.blendColor[0] * 16.f + 0.5f);
    sMglProg[p].block[62] = (float)(int)(sMgl.blendColor[3] * 16.f + 0.5f);
    if (sMglUnder) {
        sMglProg[p].block[60] = 3.f;
        sMglProg[p].block[61] = (float)sMglUnderEva;
        sMglProg[p].block[62] = (float)sMglUnderEvb;
    }
    [sMtlEnc setVertexBytes:sMglProg[p].block length:sizeof(sMglProg[p].block) atIndex:1];
    [sMtlEnc setFragmentBytes:sMglProg[p].block length:sizeof(sMglProg[p].block) atIndex:1];
    [sMtlEnc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:(NSUInteger)count];
}

/* Starts drawing into a target, cleared to a colour (and its stencil buffer to 0): glBindFramebuffer + glClear. */
static void MglBeginPass(MGLuint target, int w, int h, float r, float g, float b, float a)
{
    int slot = -1;
    if (sMtlEnc != nil) {
        [sMtlEnc endEncoding];
        sMtlEnc = nil;
    }
    if (sMtlCmd == nil || target == 0 || sMglTex[target] == nil) {
        return;
    }
    for (int k = 0; k < 2; k++) {
        if (sMglStencil[k] != nil && (int)sMglStencil[k].width == w && (int)sMglStencil[k].height == h) {
            slot = k;
        }
    }
    if (slot < 0) {
        static int next = 0;
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatStencil8
                                                                                     width:(NSUInteger)w
                                                                                    height:(NSUInteger)h
                                                                                 mipmapped:NO];
        d.usage = MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        slot = next;
        next ^= 1;
        sMglStencil[slot] = [sMtlDev newTextureWithDescriptor:d];
    }
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = sMglTex[target];
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(r, g, b, a);
    rp.stencilAttachment.texture = sMglStencil[slot];
    rp.stencilAttachment.loadAction = MTLLoadActionClear;
    rp.stencilAttachment.storeAction = MTLStoreActionDontCare;
    rp.stencilAttachment.clearStencil = 0;
    sMtlEnc = [sMtlCmd renderCommandEncoderWithDescriptor:rp];
    sMgl.passW = w;
    sMgl.passH = h;
}

static void MglBeginFrame(void)
{
    sMtlCmd = [sMtlQueue commandBuffer];
    sMgl.vbUsed = 0;
    sMgl.meshUploaded = false;
    sMgl.colorOn = true;
    sMgl.blend = sMgl.scissor = sMgl.stencil = false;
    sMgl.stWriteMask = 0xFF;
}

/* The frame is finished before SDL's own queue draws from the targets. */
static void MglEndFrame(void)
{
    if (sMtlEnc != nil) {
        [sMtlEnc endEncoding];
        sMtlEnc = nil;
    }
    if (sMtlCmd != nil) {
        [sMtlCmd commit];
        [sMtlCmd waitUntilCompleted];
        sMtlCmd = nil;
    }
}

/* ------------------------------------------------------------------------------------------ */
/* shaders (the GLSL ones, line for line) */

static NSString *const kMglShaders = @""
"#include <metal_stdlib>\n"
"using namespace metal;\n"
"struct U { float4 v[16]; };\n"
"struct VIn { float2 aPos [[attribute(0)]]; };\n"
"struct VInMesh { float2 aPos [[attribute(0)]]; float2 aUv [[attribute(1)]]; float2 aPal [[attribute(2)]]; };\n"
"struct VOut { float4 pos [[position]]; };\n"
"struct VOutMesh { float4 pos [[position]]; float2 vUv; float2 vPal; };\n"
"struct VOutCopy { float4 pos [[position]]; float2 vUv; };\n"
"static float gmod(float x, float y) { return x - y * floor(x / y); }\n"
/* The GBA's colour maths, on 5 bits a channel as the game's own blending is: the target is read in the fragment
 * shader (v[15] = kind, EVA, EVB), so a blend or a fade gives the very colour the hardware formula does. */
"static float3 to5(float3 c) { return floor(floor(c * 255.0 + 0.5) / 8.0); }\n"
"static float3 from5(float3 c) { return (c * 8.0 + floor(c / 4.0)) / 255.0; }\n"
"static float3 gbaFade(float3 c, float4 f) {\n"
"  if (f.a <= 0.0) return c;\n"
"  float evy = floor(f.a * 16.0 + 0.5); float3 c5 = to5(c);\n"
"  c5 = (f.r > 0.5) ? c5 + floor((31.0 - c5) * evy / 16.0) : c5 - floor(c5 * evy / 16.0);\n"
"  return from5(c5); }\n"
"static float4 gbaBlend(float4 src, float4 dst, float4 b) {\n"
"  if (b.x < 0.5) return src;\n"
"  if (b.x < 1.5) {\n"
"    float3 o = min(float3(31.0), floor((to5(src.rgb) * b.y + to5(dst.rgb) * b.z) / 16.0));\n"
"    return float4(from5(o), 1.0);\n"
"  }\n"
"  float a = floor(src.a * 255.0 + 0.5);\n"
"  float3 s8 = floor(src.rgb * 255.0 + 0.5); float3 d8 = floor(dst.rgb * 255.0 + 0.5);\n"
"  return float4(floor((s8 * a + d8 * (255.0 - a) + 127.5) / 255.0) / 255.0, 1.0); }\n"
/* y runs down the target as it does down the screen, so line y of the game is row y of the texture */
"vertex VOut vsQuad(VIn in [[stage_in]], constant U &u [[buffer(1)]]) {\n"
"  float2 uView = u.v[0].xy; VOut o;\n"
"  o.pos = float4(in.aPos.x / uView.x * 2.0 - 1.0, 1.0 - in.aPos.y / uView.y * 2.0, 0.0, 1.0); return o; }\n"
"vertex VOut vsFull(VIn in [[stage_in]]) { VOut o; o.pos = float4(in.aPos, 0.0, 1.0); return o; }\n"
"vertex VOutMesh vsMesh(VInMesh in [[stage_in]], constant U &u [[buffer(1)]]) {\n"
"  float2 uView = u.v[0].xy; float4 uXf = u.v[1]; float2 uTexSize = u.v[2].xy; VOutMesh o;\n"
"  float2 p = in.aPos * uXf.xy + uXf.zw;\n"
"  o.pos = float4(p.x / uView.x * 2.0 - 1.0, 1.0 - p.y / uView.y * 2.0, 0.0, 1.0);\n"
"  o.vUv = in.aUv / uTexSize;\n"
"  o.vPal = float2((in.aPal.x + 0.5) / 256.0, (in.aPal.y + 0.5) / 24.0);\n"
"  return o; }\n"
"fragment float4 fsMesh(VOutMesh in [[stage_in]], constant U &u [[buffer(1)]], texture2d<float> uTiles [[texture(0)]],\n"
"                       texture2d<float> uPal [[texture(4)]], sampler s [[sampler(0)]], float4 dst [[color(0)]]) {\n"
"  float4 uFade = u.v[3];\n"
"  float t = uTiles.sample(s, in.vUv).r;\n"
"  if (t < 0.5 / 255.0) discard_fragment();\n"
"  float3 c = uPal.sample(s, float2(in.vPal.x + t * (255.0 / 256.0), in.vPal.y)).rgb;\n"
"  return gbaBlend(float4(gbaFade(c, uFade), 1.0), dst, u.v[15]); }\n"
"fragment float4 fsSolid(VOut in [[stage_in]], constant U &u [[buffer(1)]], float4 dst [[color(0)]]) {\n"
"  return gbaBlend(float4(gbaFade(u.v[1].rgb, u.v[2]), u.v[1].a), dst, u.v[15]); }\n"
"vertex VOutCopy vsCopy(VIn in [[stage_in]], constant U &u [[buffer(1)]]) {\n"
"  float4 uUvRect = u.v[0]; VOutCopy o; o.pos = float4(in.aPos, 0.0, 1.0);\n"
"  o.vUv = uUvRect.xy + float2(in.aPos.x * 0.5 + 0.5, 0.5 - in.aPos.y * 0.5) * uUvRect.zw; return o; }\n"
"fragment float4 fsCopy(VOutCopy in [[stage_in]], constant U &u [[buffer(1)]], texture2d<float> uTex [[texture(0)]],\n"
"                       sampler s [[sampler(0)]], float4 dst [[color(0)]]) {\n"
"  return gbaBlend(uTex.sample(s, in.vUv), dst, u.v[15]); }\n"
"fragment float4 fsPresent(VOutCopy in [[stage_in]], texture2d<float> uTex [[texture(0)]], sampler s [[sampler(0)]]) {\n"
"  return uTex.sample(s, in.vUv); }\n"
"static float B(float v) { return floor(v * 255.0 + 0.5); }\n"
"static float s24(float3 v) { float r = B(v.r) + 256.0 * B(v.g) + 65536.0 * B(v.b); if (r >= 8388608.0) r -= 16777216.0; return r; }\n"
"static float u24(float3 v) { return B(v.r) + 256.0 * B(v.g) + 65536.0 * B(v.b); }\n"
"static float s16(float lo, float hi) { float r = B(lo) + 256.0 * B(hi); if (r >= 32768.0) r -= 65536.0; return r; }\n"
"static float byteAt(texture2d<float> uVram, sampler s, float a) {\n"
"  return B(uVram.sample(s, float2((gmod(a, 256.0) + 0.5) / 256.0, (floor(a / 256.0) + 0.5) / 384.0)).r);\n"
"}\n"
"static float4 palAt(texture2d<float> uPal, sampler s, float uPalRows, float idx, float row) {\n"
"  return uPal.sample(s, float2((idx + 0.5) / 256.0, (row + 0.5) / uPalRows)); }\n"
"static float4 bgPix(float4 fragCoord, constant U &u, texture2d<float> uVram, texture2d<float> uMap, texture2d<float> uValid,\n"
"                    texture2d<float> uPic, texture2d<float> uPal, texture2d<float> uLine, sampler s) {\n"
"  float uKind = u.v[0].x; float uBg = u.v[1].x; float uYOff = u.v[2].x; float2 uSize = u.v[3].xy; float uPalRows = u.v[4].x;\n"
"  float2 uMapSize = u.v[5].xy; float uCharBase = u.v[6].x; float uBpp8 = u.v[7].x; float uUseValid = u.v[8].x;\n"
"  float4 uPicInfo = u.v[9]; float4 uFlags = u.v[10]; float4 uCrop = u.v[11]; float4 uAff = u.v[12];\n"
"  float x = floor(fragCoord.x);\n"
"  float y = floor(fragCoord.y) - uYOff;\n"
"  float ly = (y + 0.5) / uSize.y;\n"
"  float tb = uBg * 4.0 + 6.0;\n"
"  float4 t0 = uLine.sample(s, float2((tb + 0.5) / 24.0, ly));\n"
"  float4 t1 = uLine.sample(s, float2((tb + 1.5) / 24.0, ly));\n"
"  float4 t2 = uLine.sample(s, float2((tb + 2.5) / 24.0, ly));\n"
"  float4 t3 = uLine.sample(s, float2((tb + 3.5) / 24.0, ly));\n"
"  if (t0.a < 0.5) return float4(0.0);\n"
"  float palRow = B(t1.a);\n"
"  float mosX = B(t3.r);\n"
"  if (uKind > 2.5) {\n"
"    float xs = x;\n"
"    if (mosX > 0.5) xs = x - gmod(x, mosX + 1.0);\n"
"    float pa = s16(t2.r, t2.g);\n"
"    float pc = s16(t2.b, t2.a);\n"
"    float px = floor((B(t3.g) + xs * pa) / 256.0) + s24(t0.rgb);\n"
"    float py = floor((B(t3.b) + xs * pc) / 256.0) + s24(t1.rgb);\n"
"    float sz = uAff.x;\n"
"    if (uAff.y > 0.5) { px = gmod(px, sz); py = gmod(py, sz); }\n"
"    else if (px < 0.0 || py < 0.0 || px >= sz || py >= sz) return float4(0.0);\n"
"    float tile = byteAt(uVram, s, uAff.z + floor(px / 8.0) + floor(py / 8.0) * (sz / 8.0));\n"
"    float pix = byteAt(uVram, s, uAff.w + tile * 64.0 + gmod(py, 8.0) * 8.0 + gmod(px, 8.0));\n"
"    if (pix < 0.5) return float4(0.0);\n"
"    float4 c = palAt(uPal, s, uPalRows, pix, palRow);\n"
"    return float4(c.rgb, 1.0);\n"
"  }\n"
"  float sx = s24(t0.rgb);\n"
"  float rowY = u24(t1.rgb);\n"
"  float baseX = x;\n"
"  if (uFlags.z > 0.5) { baseX = x - uCrop.z; if (baseX < 0.0 || baseX >= uCrop.w) return float4(0.0); }\n"
"  if (mosX > 0.5) baseX = baseX - gmod(baseX, mosX + 1.0);\n"
"  float srcX = baseX + sx;\n"
"  if (uFlags.w > 0.5 && (srcX < uCrop.x || srcX >= uCrop.x + uCrop.y)) return float4(0.0);\n"
"  if (uKind < 1.5) {\n"
"    float mapPW = uMapSize.x * 8.0;\n"
"    if (uFlags.x > 0.5 && (srcX < 0.0 || srcX >= mapPW)) return float4(0.0);\n"
"    float xx = gmod(srcX, mapPW);\n"
"    float yy = rowY;\n"
"    float2 muv = float2((floor(xx / 8.0) + 0.5) / uMapSize.x, (floor(yy / 8.0) + 0.5) / uMapSize.y);\n"
"    if (uUseValid > 0.5 && uValid.sample(s, muv).r < 0.5 / 255.0) return float4(0.0);\n"
"    float4 e = uMap.sample(s, muv);\n"
"    float entry = B(e.r) + 256.0 * B(e.g);\n"
"    float tile = gmod(entry, 1024.0);\n"
"    float hf = gmod(floor(entry / 1024.0), 2.0);\n"
"    float vf = gmod(floor(entry / 2048.0), 2.0);\n"
"    float bank = floor(entry / 4096.0);\n"
"    float tx = gmod(xx, 8.0);\n"
"    float ty = gmod(yy, 8.0);\n"
"    if (hf > 0.5) tx = 7.0 - tx;\n"
"    if (vf > 0.5) ty = 7.0 - ty;\n"
"    float idx;\n"
"    if (uBpp8 > 0.5) {\n"
"      idx = byteAt(uVram, s, uCharBase + tile * 64.0 + ty * 8.0 + tx);\n"
"    } else {\n"
"      float b = byteAt(uVram, s, uCharBase + tile * 32.0 + ty * 4.0 + floor(tx / 2.0));\n"
"      idx = (gmod(tx, 2.0) < 0.5) ? gmod(b, 16.0) : floor(b / 16.0);\n"
"    }\n"
"    if (idx < 0.5) return float4(0.0);\n"
"    float pidx = (uBpp8 > 0.5) ? idx : (bank * 16.0 + idx);\n"
"    return float4(palAt(uPal, s, uPalRows, pidx, palRow).rgb, 1.0);\n"
"  }\n"
"  float xx;\n"
"  if (uFlags.y > 0.5 && srcX < 0.0) {\n"
"    xx = gmod(srcX, 8.0);\n"
"    if (xx >= uPicInfo.x) return float4(0.0);\n"
"  } else if (uFlags.x < 0.5) {\n"
"    if (srcX < 0.0 || srcX >= uPicInfo.x) return float4(0.0);\n"
"    xx = srcX;\n"
"  } else {\n"
"    xx = gmod(srcX, uPicInfo.z);\n"
"    if (xx >= uPicInfo.x) return float4(0.0);\n"
"  }\n"
"  float pi = B(uPic.sample(s, float2((xx + 0.5) / uPicInfo.x, (rowY + 0.5) / uPicInfo.y)).r);\n"
"  if (pi < 0.5) return float4(0.0);\n"
"  return float4(palAt(uPal, s, uPalRows, pi, palRow).rgb, 1.0);\n"
"}\n"
"fragment float4 fsBg(VOut in [[stage_in]], constant U &u [[buffer(1)]], texture2d<float> uVram [[texture(0)]], texture2d<float> uMap [[texture(1)]],\n"
"                     texture2d<float> uValid [[texture(2)]], texture2d<float> uPic [[texture(3)]], texture2d<float> uPal [[texture(4)]],\n"
"                     texture2d<float> uLine [[texture(5)]], sampler s [[sampler(0)]], float4 dst [[color(0)]]) {\n"
"  float4 uFade = u.v[13];\n"
"  float4 c = bgPix(in.pos, u, uVram, uMap, uValid, uPic, uPal, uLine, s);\n"
"  if (c.a < 0.5) discard_fragment();\n"
"  return gbaBlend(float4(gbaFade(c.rgb, uFade), 1.0), dst, u.v[15]);\n"
"}\n"
"fragment float4 fsSpr(VOut in [[stage_in]], constant U &u [[buffer(1)]], texture2d<float> uSpr [[texture(0)]], texture2d<float> uSprWet [[texture(1)]],\n"
"                      texture2d<float> uCull [[texture(2)]], texture2d<float> uUnder [[texture(6)]], sampler s [[sampler(0)]],\n"
"                      float4 dstIn [[color(0)]]) {\n"
/* blend kind 3: with the picture of the backgrounds under the sprites, whatever the windows show (see GpuDrawUnder) */
"  float4 bl = u.v[15]; float4 dst = dstIn;\n"
"  if (bl.x > 2.5) { dst = uUnder.read(uint2(in.pos.xy)); bl.x = (dst.a > 0.5) ? 1.0 : 0.0; }\n"
"  float uWaterY = u.v[1].x; float uHud = u.v[3].x; float uFade = u.v[4].x; float uEvy = u.v[5].x; float uCullOn = u.v[6].x;\n"
"  float uYOff = u.v[7].x; float4 uFadeC = u.v[8]; float2 uTex = u.v[9].xy; float2 uCenter = u.v[10].xy; float4 uMat = u.v[11];\n"
"  float2 uFlip = u.v[12].xy; float4 uMos = u.v[13]; float4 uCullRect = u.v[14];\n"
"  float gx = floor(in.pos.x);\n"
"  float gy = floor(in.pos.y) - uYOff;\n"
"  float mx = gx; float my = gy;\n"
"  if (uMos.x > 0.5) { mx = gx - gmod(gx, uMos.y); my = gy - gmod(gy, uMos.z); }\n"
"  float lx = mx - uCenter.x;\n"
"  float ly = my - uCenter.y;\n"
"  float tx = floor((uMat.x * lx + uMat.y * ly) / 256.0) + floor(uTex.x / 2.0);\n"
"  float ty = floor((uMat.z * lx + uMat.w * ly) / 256.0) + floor(uTex.y / 2.0);\n"
"  if (tx < 0.0 || ty < 0.0 || tx >= uTex.x || ty >= uTex.y) discard_fragment();\n"
"  if (uFlip.x > 0.5) tx = uTex.x - tx - 1.0;\n"
"  if (uFlip.y > 0.5) ty = uTex.y - ty - 1.0;\n"
"  float2 uv = float2((tx + 0.5) / uTex.x, (ty + 0.5) / uTex.y);\n"
"  float4 sp = (gy >= uWaterY) ? uSprWet.sample(s, uv) : uSpr.sample(s, uv);\n"
"  if (sp.a < 0.5 / 255.0) discard_fragment();\n"
"  if (uCullOn > 0.5) {\n"
"    float2 cu = float2((gx - uCullRect.x + 0.5) / uCullRect.z, (gy - uCullRect.y + 0.5) / uCullRect.w);\n"
"    if (uCull.sample(s, cu).r > 0.5) discard_fragment();\n"
"  }\n"
"  float a8 = floor(sp.a * 255.0 + 0.5);\n"
"  if (uHud > 0.5) {\n"
"    if (a8 < 128.0) discard_fragment();\n"
"    float3 c5 = floor(floor(sp.rgb * 255.0 + 0.5) / 8.0);\n"
"    if (uFade > 1.5) {\n"
"      if (uFade < 2.5) c5 = c5 + floor((31.0 - c5) * uEvy / 16.0); else c5 = c5 - floor(c5 * uEvy / 16.0);\n"
"    }\n"
"    return gbaBlend(float4((c5 * 8.0 + floor(c5 / 4.0)) / 255.0, 1.0), dst, bl);\n"
"  }\n"
"  return gbaBlend(float4(gbaFade(sp.rgb, uFadeC), sp.a), dst, bl);\n"
"}\n";

#define GPU_LW 24
#define GPU_PAL_ROWS 24
#define GPU_MAX_SEGS 24
#define GPU_TEX_CACHE_SIZE 4096
#define GPU_TEX_CACHE_SOFT_MAX 3000

typedef struct {
    u8 kind, bpp8, mosaic, isUi, noWrapX, wrapX, clampLeftX, hasCrop, affWrap, useValid, rsv0, rsv1;
    u16 control;
    u16 mapW, mapH, picW, picH, wrapW, affSize, rsv2;
    s32 cropX, cropW, uiOffX, uiW;
    u32 charBase;
    const void *map;
    const u8 *valid;
    const u8 *pic;
} GpuBgLayer;

typedef struct {
    int y0;
    GpuBgLayer L;
} GpuSeg;

typedef struct {
    int w, h;
    u8 line[MAX_DISPLAY_HEIGHT][GPU_LW * 4];
    GpuSeg seg[4][GPU_MAX_SEGS];
    int segN[4];
    bool bgOn[4];
    /* per line and layer: shown, its source x of screen x 0, its source row, palette row, mosaic, index into seg */
    u8 on[4][MAX_DISPLAY_HEIGHT], pal[4][MAX_DISPLAY_HEIGHT], mos[4][MAX_DISPLAY_HEIGHT], lseg[4][MAX_DISPLAY_HEIGHT];
    s32 sx[4][MAX_DISPLAY_HEIGHT], row[4][MAX_DISPLAY_HEIGHT];
} GpuPass;

typedef struct {
    uint64_t key;
    MGLuint tex;
    u32 lastFrame;
} GpuSpriteTex;

static GpuPass sPass[2]; /* 0: the world, 1: the parallax background image */
static u16 sPalRaw[GPU_PAL_ROWS][256];
static u32 sPalRgba[GPU_PAL_ROWS][256];
static int sPalN = 0;

static bool sGpuFrame = false;
static bool sGpuBlank = false;
static bool sGpuAllowed = true;
static int sGpuWaterLine = -1;
static u32 sGpuFrameNo = 0;
static bool sGpuParBg = false;
static u8 sGpuParMask = 0;
static int sGpuBgW = 0, sGpuBgH = 0;
static int sGpuBgPassPalBefore = 0, sGpuBgPassPalAfter = 0;
static u16 sGpuBgBldcnt, sGpuBgBldalpha, sGpuBgBldy, sGpuBgDispcnt;
static u8 sGpuBgPrio[4];
static bool sGpuBgDefer = false;
static bool sGpuHudHasSprites = false;
static bool sGpuObjOn = false;
static bool sGlReady = false;
static bool sGlFailed = false;
static MGLuint sProgBg = MGL_PROG_BG, sProgSpr = MGL_PROG_SPR, sProgMesh = MGL_PROG_MESH, sProgSolid = MGL_PROG_SOLID, sProgCopy = MGL_PROG_COPY;
static MGLuint sTexVram, sTexPal, sTexLine[2];
static MGLuint sTexTiles4, sTexTiles8; /* VRAM as one byte a pixel: 4-bit tiles, 8-bit tiles */
static MGLuint sTexMap[4], sTexValid[4], sTexPic[4], sTexCull;
static MGLuint sTexHookOverlay;
static int sLineTexH[2], sPalTexRows;
static int sMapTexDim[4][2], sValidTexDim[4][2], sPicTexDim[4][2];
static const u8 *sPicTexPtr[4];
static uint8_t sVramShadow[0x18000];
static uint16_t sMapShadow[4][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H];
static int sMapShadowN[4];
static uint8_t sValidShadow[4][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H];
static int sValidShadowN[4];
static GpuSpriteTex sGpuTexCache[GPU_TEX_CACHE_SIZE];
static int sGpuTexCount = 0;
static MGLint sMaxTex = 2048;


/* two world targets, drawn in turn, so a frame never draws into the texture the one before is still shown from */
static MGLuint sTargetId[2];
static int sTargetIdx;
static MGLuint sGpuTarget; /* the target holding the newest frame */
static MGLuint sHudTarget; /* the HUD sprites, at the base resolution */
static int sGpuTexW = 0, sGpuTexH = 0, sHudTexW = 0, sHudTexH = 0;
static uint16_t sUiOverlay555[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static uint16_t sBgHookImage[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];
static uint32_t sBgHookRgba[MAX_DISPLAY_WIDTH * MAX_DISPLAY_HEIGHT];

static struct {
    MGLint view, spr, wet, cull, waterY, semi, hud, fade, evy, cullOn, tex, center, mat, flip, mos, cullRect, yoff, fadeC;
} sSprLoc;

/* ------------------------------------------------------------------------------------------ */
/* GL plumbing */

/* A uniform's location, looked up once per call site and program (MglGetUniformLocation hashes the name every call). */
#define GPU_U(prog, name)                                    \
    __extension__({                                          \
        static MGLuint uProg_ = 0;                            \
        static MGLint uLoc_ = -1;                             \
        MGLuint p_ = (prog);                                  \
        if (uProg_ != p_) {                                  \
            uProg_ = p_;                                     \
            uLoc_ = MglGetUniformLocation(p_, name);          \
        }                                                    \
        uLoc_;                                               \
    })

static MGLuint GpuNewTex(void)
{
    MGLuint t = MglGenTexture();
    MglBindTexture(MGL_TEXTURE_2D, t);
    return t;
}

static void GpuSprLocInit(void)
{
        sSprLoc.view = MglGetUniformLocation(sProgSpr, "uView");
        sSprLoc.spr = MglGetUniformLocation(sProgSpr, "uSpr");
        sSprLoc.wet = MglGetUniformLocation(sProgSpr, "uSprWet");
        sSprLoc.cull = MglGetUniformLocation(sProgSpr, "uCull");
        sSprLoc.waterY = MglGetUniformLocation(sProgSpr, "uWaterY");
        sSprLoc.semi = MglGetUniformLocation(sProgSpr, "uSemi");
        sSprLoc.hud = MglGetUniformLocation(sProgSpr, "uHud");
        sSprLoc.fade = MglGetUniformLocation(sProgSpr, "uFade");
        sSprLoc.evy = MglGetUniformLocation(sProgSpr, "uEvy");
        sSprLoc.cullOn = MglGetUniformLocation(sProgSpr, "uCullOn");
        sSprLoc.tex = MglGetUniformLocation(sProgSpr, "uTex");
        sSprLoc.center = MglGetUniformLocation(sProgSpr, "uCenter");
        sSprLoc.mat = MglGetUniformLocation(sProgSpr, "uMat");
        sSprLoc.flip = MglGetUniformLocation(sProgSpr, "uFlip");
        sSprLoc.mos = MglGetUniformLocation(sProgSpr, "uMos");
        sSprLoc.cullRect = MglGetUniformLocation(sProgSpr, "uCullRect");
        sSprLoc.yoff = MglGetUniformLocation(sProgSpr, "uYOff");
        sSprLoc.fadeC = MglGetUniformLocation(sProgSpr, "uFadeC");
}

static void GpuTexInit(void)
{
        sTexVram = GpuNewTex();
        MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, 256, 384, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, NULL);
        sTexTiles4 = GpuNewTex();
        sTexTiles8 = GpuNewTex();
        sTexPal = GpuNewTex();
        sTexLine[0] = GpuNewTex();
        sTexLine[1] = GpuNewTex();
        for (int i = 0; i < 4; i++) {
            sTexMap[i] = GpuNewTex();
            sTexValid[i] = GpuNewTex();
            sTexPic[i] = GpuNewTex();
        }
        sTexCull = GpuNewTex();
        sTexHookOverlay = GpuNewTex();
}

/* The device is the one SDL's Metal renderer presents with; everything here lives on it. */
static bool GpuGlInit(void)
{
    if (sGlReady) {
        return true;
    }
    if (sGlFailed) {
        return false;
    }
    @autoreleasepool {
        /* no window (a headless run that reads the frames back): the system's device */
        CAMetalLayer *layer = (sdlRenderer != NULL) ? (__bridge CAMetalLayer *)SDL_RenderGetMetalLayer(sdlRenderer) : nil;
        NSError *err = nil;
        if (sdlRenderer == NULL) {
            sMtlDev = MTLCreateSystemDefaultDevice();
            sMglPresentFormat = MTLPixelFormatBGRA8Unorm;
        }
        if (sdlRenderer == NULL ? (sMtlDev == nil) : (layer == nil || layer.device == nil)) {
            sGlFailed = true;
            SDL_Log("[GPU] SDL's renderer is not Metal; the game needs a Metal device");
            return false;
        }
        if (sdlRenderer != NULL) {
            sMtlDev = layer.device;
            sMglPresentFormat = layer.pixelFormat;
        }
        sMtlQueue = [sMtlDev newCommandQueue];
        sMtlLib = [sMtlDev newLibraryWithSource:kMglShaders options:nil error:&err];
        if (sMtlLib == nil) {
            sGlFailed = true;
            SDL_Log("[GPU] shader setup failed: %s", err ? err.localizedDescription.UTF8String : "?");
            return false;
        }
        MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
        sd.minFilter = MTLSamplerMinMagFilterNearest;
        sd.magFilter = MTLSamplerMinMagFilterNearest;
        sd.sAddressMode = MTLSamplerAddressModeClampToEdge;
        sd.tAddressMode = MTLSamplerAddressModeClampToEdge;
        sMtlSampler = [sMtlDev newSamplerStateWithDescriptor:sd];
        sMtlVb = [sMtlDev newBufferWithLength:MGL_VB_BYTES options:MTLResourceStorageModeShared];
        MTLTextureDescriptor *dd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
        static const uint32_t zero = 0;
        sMtlDummy = [sMtlDev newTextureWithDescriptor:dd];
        [sMtlDummy replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&zero bytesPerRow:4];
        GpuSprLocInit();
        MglActiveTexture(MGL_TEXTURE0);
        GpuTexInit();
        sMaxTex = 8192;
    }
    sGlReady = true;
    SDL_Log("[GPU] Metal renderer ready (%s)", sMtlDev.name.UTF8String);
    return true;
}

/* The two world targets and the HUD sprite layer. */
static bool GpuEnsureTargets(void)
{
    int w = (int)DISPLAY_WIDTH, h = (int)DISPLAY_HEIGHT;
    int hw = (int)gBaseDisplayWidth, hh = (int)gBaseDisplayHeight;
    if (sTargetId[0] == 0 || sTargetId[1] == 0 || sGpuTexW != w || sGpuTexH != h) {
        MglDeleteTextures(2, sTargetId);
        sTargetId[0] = MglNewTarget(w, h);
        sTargetId[1] = MglNewTarget(w, h);
        sGpuTarget = 0;
        sGpuTexW = w;
        sGpuTexH = h;
    }
    if (sHudTarget == 0 || sHudTexW != hw || sHudTexH != hh) {
        MglDeleteTextures(1, &sHudTarget);
        sHudTarget = MglNewTarget(hw, hh);
        sHudTexW = hw;
        sHudTexH = hh;
    }
    return sTargetId[0] != 0 && sTargetId[1] != 0 && sHudTarget != 0;
}

/* ------------------------------------------------------------------------------------------ */
/* per-frame recording (called from DrawFrame's scanline loop) */

static int GpuPalRow(const uint16_t *pltt)
{
    if (sPalN > 0 && memcmp(sPalRaw[sPalN - 1], pltt, 512) == 0) {
        return sPalN - 1;
    }
    if (sPalN >= GPU_PAL_ROWS) {
        return sPalN - 1;
    }
    memcpy(sPalRaw[sPalN], pltt, 512);
    for (int k = 0; k < 256; k++) {
        sPalRgba[sPalN][k] = Bgr555ToAbgr8888(pltt[k], 255);
    }
    return sPalN++;
}

static inline void GpuPut24(u8 *d, s32 v)
{
    d[0] = (u8)(v & 0xFF);
    d[1] = (u8)((v >> 8) & 0xFF);
    d[2] = (u8)((v >> 16) & 0xFF);
}

static void GpuSegNote(GpuPass *ps, int bg, int line, const GpuBgLayer *L)
{
    int n = ps->segN[bg];
    if (n > 0 && memcmp(&ps->seg[bg][n - 1].L, L, sizeof(*L)) == 0) {
        return;
    }
    if (n >= GPU_MAX_SEGS) {
        return;
    }
    ps->seg[bg][n].y0 = line;
    ps->seg[bg][n].L = *L;
    ps->segN[bg] = n + 1;
}

/* Marks a layer as shown on a line, with what the geometry builder needs of it. Call after GpuSegNote. */
static inline void GpuMarkLine(GpuPass *ps, int bg, int line, s32 sx, s32 row, int palRow, int mosX)
{
    ps->on[bg][line] = 1;
    ps->sx[bg][line] = sx;
    ps->row[bg][line] = row;
    ps->pal[bg][line] = (u8)palRow;
    ps->mos[bg][line] = (u8)mosX;
    ps->lseg[bg][line] = (u8)MAX(ps->segN[bg] - 1, 0);
}

/* One text or picture layer's state for a line (the setup RenderBGScanline / RenderPictureBGScanline did). */
static bool GpuTextLine(int bg, u16 control, u16 hoffs, u16 voffs, int lineNum, GpuBgLayer *L, s32 *outSx, s32 *outRow)
{
    memset(L, 0, sizeof(*L));
    L->control = control;
    unsigned mosY = (REG_MOSAIC >> 4) & 0xF;
    bool mosaic = (control & BGCNT_MOSAIC) != 0;
    L->mosaic = mosaic;
    if (mosaic) {
        lineNum = lineNum - (lineNum % (int)(mosY + 1));
    }
    unsigned mapW = bgMapSizes[control >> 14][0];
    unsigned mapH = bgMapSizes[control >> 14][1];
    unsigned mapPW = mapW * TILE_WIDTH;
    unsigned mapPH = mapH * TILE_WIDTH;
    const BgPicture *pic = gBgPictureLayers[bg].pic;
    const BgPictureRuntimeOpts *rt = &gBgLayerRuntimeOpts[bg];

    if (pic != NULL) {
        u8 fi = gBgPictureLayers[bg].frameIdx;
        const u8 *frame = (fi < pic->frameCount) ? pic->frames[fi] : pic->frames[0];
        if (frame == NULL || pic->width == 0 || pic->height == 0 || pic->width > sMaxTex || pic->height > sMaxTex) {
            return false;
        }
        bool isUi = (gInGameplayStage && (gUiOverlayBgMask & (1 << bg)) != 0);
        int uiX = 0, uiY = 0;
        if (isUi) {
            VideoConfig_GetUiOverlayOffset(&uiX, &uiY);
            int ly = lineNum - uiY;
            if (ly < 0 || ly >= BG_NATIVE_HEIGHT) {
                return false;
            }
            lineNum = ly;
        }
        bool wrapX = rt->hasWrapX ? (rt->wrapX != 0) : (pic->noWrapX == 0);
        bool wrapY = rt->hasWrapY ? (rt->wrapY != 0) : (pic->noWrapY == 0);
        u16 cfgWrapW = rt->hasWrapWidth ? rt->wrapWidth : pic->wrapWidth;
        u16 cfgWrapH = rt->hasWrapHeight ? rt->wrapHeight : pic->wrapHeight;
        f32 scX = rt->hasScrollScaleX ? rt->scrollScaleX : (pic->hasScrollScale ? pic->scrollScaleX : 1.0f);
        f32 scY = rt->hasScrollScaleY ? rt->scrollScaleY : (pic->hasScrollScale ? pic->scrollScaleY : 1.0f);
        unsigned wrapW = (cfgWrapW > 0) ? cfgWrapW : ((pic->width <= mapPW) ? mapPW : pic->width);
        unsigned wrapH = (cfgWrapH > 0) ? cfgWrapH : ((pic->height <= mapPH) ? mapPH : pic->height);
        s64 sx, sy;
        if (rt->hasScrollX) {
            sx = rt->scrollX;
        } else {
            u32 raw = (wrapW > 512u) ? (u32)hoffs : (u32)(hoffs & 0x1FFu);
            if (scX == 1.0f) {
                sx = raw;
            } else {
                double v = (double)raw * (double)scX;
                sx = (s64)(v >= 0.0 ? (v + 0.5) : (v - 0.5));
            }
        }
        if (rt->hasScrollY) {
            sy = rt->scrollY;
        } else {
            u32 raw = (wrapH > 512u) ? (u32)voffs : (u32)(voffs & 0x1FFu);
            if (scY == 1.0f) {
                sy = raw;
            } else {
                double v = (double)raw * (double)scY;
                sy = (s64)(v >= 0.0 ? (v + 0.5) : (v - 0.5));
            }
        }
        s64 srcY = (s64)lineNum + sy;
        if (BgLayerCropsY(rt, srcY)) {
            return false;
        }
        unsigned yy;
        if (!wrapY) {
            if (srcY < 0 || srcY >= (s64)pic->height) {
                return false;
            }
            yy = (unsigned)srcY;
        } else {
            s64 m = srcY % (s64)wrapH;
            if (m < 0) {
                m += (s64)wrapH;
            }
            yy = (unsigned)m;
            if (yy >= pic->height) {
                return false;
            }
        }
        L->kind = 2;
        L->pic = frame;
        L->picW = pic->width;
        L->picH = pic->height;
        L->wrapW = (u16)wrapW;
        L->wrapX = wrapX;
        L->clampLeftX = rt->clampLeftX;
        L->hasCrop = rt->hasCrop;
        L->cropX = rt->cropX;
        L->cropW = rt->cropWidth;
        L->isUi = isUi;
        L->uiOffX = uiX;
        L->uiW = BG_NATIVE_WIDTH;
        *outSx = (s32)sx;
        *outRow = (s32)yy;
        return true;
    }

    unsigned charBase = (control >> 2) & 3;
    unsigned screenBase = (control & BGCNT_SCREENBASE_MASK) >> 8;
    u16 *ext = Platform_GetExtendedStageMapByScreenBase(screenBase);
    const u8 *extValid = (ext != NULL) ? Platform_GetExtendedStageMapValidByScreenBase(screenBase) : NULL;
    bool isUi = (gInGameplayStage && ext == NULL && (gUiOverlayBgMask & (1 << bg)) != 0);
    int uiX = 0, uiY = 0;
    if (isUi) {
        VideoConfig_GetUiOverlayOffset(&uiX, &uiY);
        int ly = lineNum - uiY;
        if (ly < 0 || ly >= BG_NATIVE_HEIGHT) {
            return false;
        }
        lineNum = ly;
    }
    const BgPictureRuntimeOpts *tileRt = (ext == NULL && !isUi) ? rt : NULL;
    bool useRt = (tileRt != NULL
                  && ((tileRt->hasWrapX && !tileRt->wrapX) || (tileRt->hasWrapY && !tileRt->wrapY) || tileRt->hasScrollX
                      || tileRt->hasScrollY || tileRt->hasCrop));
    s32 sx, yy;
    if (ext != NULL) {
        mapW = EXTENDED_BG_MAP_TILES_W;
        mapH = EXTENDED_BG_MAP_TILES_H;
        mapPW = mapW * TILE_WIDTH;
        mapPH = mapH * TILE_WIDTH;
        hoffs &= (mapPW - 1);
        voffs &= (mapPH - 1);
        sx = hoffs;
        yy = (s32)(((unsigned)lineNum + voffs) & (mapPH - 1));
    } else if (useRt) {
        s32 tsx = tileRt->hasScrollX ? tileRt->scrollX : (s32)(hoffs & 0x1FF);
        s32 tsy = tileRt->hasScrollY ? tileRt->scrollY : (s32)(voffs & 0x1FF);
        s32 rawY = (s32)lineNum + tsy;
        if (tileRt->hasWrapY && !tileRt->wrapY && (rawY < 0 || rawY >= (s32)mapPH)) {
            return false;
        }
        if (BgLayerCropsY(tileRt, rawY)) {
            return false;
        }
        sx = tsx;
        yy = (s32)((unsigned)rawY & (mapPH - 1));
        L->noWrapX = (tileRt->hasWrapX && !tileRt->wrapX);
        L->hasCrop = tileRt->hasCrop;
        L->cropX = tileRt->cropX;
        L->cropW = tileRt->cropWidth;
    } else {
        sx = hoffs & 0x1FF;
        yy = (s32)(((unsigned)lineNum + (voffs & 0x1FF)) & (mapPH - 1));
    }
    L->kind = 1;
    L->bpp8 = ((control >> 7) & 1) ? 1 : 0;
    L->mapW = (u16)mapW;
    L->mapH = (u16)mapH;
    L->charBase = charBase * 0x4000u;
    L->map = (ext != NULL) ? (const void *)ext : (const void *)BG_SCREEN_ADDR(screenBase);
    L->valid = extValid;
    L->useValid = (extValid != NULL);
    L->isUi = isUi;
    L->uiOffX = uiX;
    L->uiW = BG_NATIVE_WIDTH;
    *outSx = sx;
    *outRow = yy;
    return true;
}

static void GpuPutBgTexels(GpuPass *ps, int line, int bg, s32 a, s32 b, int palRow, int mosX)
{
    u8 *d = &ps->line[line][(6 + bg * 4) * 4];
    GpuPut24(&d[0], a);
    d[3] = 255;
    GpuPut24(&d[4], b);
    d[7] = (u8)palRow;
    d[12] = (u8)mosX;
    ps->bgOn[bg] = true;
}

static void GpuPutHeader(GpuPass *ps, int line, int palRow)
{
    u8 *d = ps->line[line];
    u16 dispcnt = REG_DISPCNT;
    u16 bldcnt = REG_BLDCNT;
    u16 bldalpha = REG_BLDALPHA;
    u16 w0l = (u16)WIN_GET_LOWER(REG_WIN0H), w0r = (u16)WIN_GET_HIGHER(REG_WIN0H);
    u16 w0t = (u16)WIN_GET_LOWER(REG_WIN0V), w0b = (u16)WIN_GET_HIGHER(REG_WIN0V);
    u16 w1l = (u16)WIN_GET_LOWER(REG_WIN1H), w1r = (u16)WIN_GET_HIGHER(REG_WIN1H);
    u16 w1t = (u16)WIN_GET_LOWER(REG_WIN1V), w1b = (u16)WIN_GET_HIGHER(REG_WIN1V);
    int vc = line;
    bool a0 = false, a1 = false;
    if (dispcnt & DISPCNT_WIN0_ON) {
        a0 = (w0t > w0b) ? (vc >= w0t || vc < w0b) : (vc >= w0t && vc < w0b);
    }
    if (dispcnt & DISPCNT_WIN1_ON) {
        a1 = (w1t > w1b) ? (vc >= w1t || vc < w1b) : (vc >= w1t && vc < w1b);
    }
    d[0] = (u8)(dispcnt & 0xFF);
    d[1] = (u8)(dispcnt >> 8);
    d[2] = (u8)(bldcnt & 0xFF);
    d[3] = (u8)(bldcnt >> 8);
    d[4] = (u8)(bldalpha & 0xFF);
    d[5] = (u8)(bldalpha >> 8);
    d[6] = (u8)(REG_BLDY & 0xFF);
    d[7] = (u8)palRow;
    d[8] = (u8)(w0l & 0xFF);
    d[9] = (u8)(w0r & 0xFF);
    d[10] = (u8)(w1l & 0xFF);
    d[11] = (u8)(w1r & 0xFF);
    d[12] = a0 ? 1 : 0;
    d[13] = a1 ? 1 : 0;
    d[14] = (u8)(REG_WININ & 0x3F);
    d[15] = (u8)((REG_WININ >> 8) & 0x3F);
    d[16] = (u8)(REG_WINOUT & 0x3F);
    d[17] = (u8)((REG_WINOUT >> 8) & 0x3F);
    {
        u8 pk = 0;
        for (int b = 0; b < 4; b++) {
            pk |= (u8)((*(uint16_t *)(REG_ADDR_BG0CNT + b * 2) & 3) << (b * 2));
        }
        d[18] = pk;
    }
    d[19] = 0;
    d[20] = (u8)(w0l >> 8);
    d[21] = (u8)(w0r >> 8);
    d[22] = (u8)(w1l >> 8);
    d[23] = (u8)(w1r >> 8);
}

void GpuBeginFrame(bool separateBg, u8 parMask)
{
    sGpuFrame = true;
    sGpuBlank = false;
    sGpuParBg = separateBg;
    sGpuParMask = parMask;
    sGpuWaterLine = -1;
    sPalN = 0;
    sGpuObjOn = false;
    for (int p = 0; p < 2; p++) {
        sPass[p].w = (int)DISPLAY_WIDTH;
        sPass[p].h = (int)DISPLAY_HEIGHT;
        memset(sPass[p].segN, 0, sizeof(sPass[p].segN));
        memset(sPass[p].bgOn, 0, sizeof(sPass[p].bgOn));
        memset(sPass[p].on, 0, sizeof(sPass[p].on));
    }
    memset(sPass[0].line, 0, (size_t)DISPLAY_HEIGHT * GPU_LW * 4);
}

/* One scanline of the world, as DrawScanline used to read it. */
void GpuRecordWorldLine(int line, s32 r2x, s32 r2y, s32 r3x, s32 r3y)
{
    GpuPass *ps = &sPass[0];
    unsigned mode = REG_DISPCNT & 3;
    int palRow = GpuPalRow((const uint16_t *)PLTT);
    GpuPutHeader(ps, line, palRow);
    if (REG_DISPCNT & DISPCNT_OBJ_ON) {
        sGpuObjOn = true;
    }
    if (sGpuWaterLine < 0 && gSpriteUnderwaterNow) {
        sGpuWaterLine = line;
    }
    for (int bg = 0; bg < 4; bg++) {
        if (!(isbgEnabled(bg))) {
            continue;
        }
        if (sGpuParBg && (sGpuParMask & (1 << bg))) {
            continue;
        }
        uint16_t control = *(uint16_t *)(REG_ADDR_BG0CNT + bg * 2);
        bool affine = (mode == 2 && bg >= 2) || (mode == 1 && bg == 2);
        bool text = (mode == 0) || (mode == 1 && bg < 2);
        GpuBgLayer L;
        int mosX = (control & BGCNT_MOSAIC) ? (int)(REG_MOSAIC & 0xF) : 0;
        if (affine) {
            memset(&L, 0, sizeof(L));
            L.kind = 3;
            L.control = control;
            unsigned size = control >> 14;
            L.affSize = (u16)(128u << size);
            L.affWrap = (control & 0x2000) ? 1 : 0;
            L.charBase = ((control >> 2) & 3) * 0x4000u;
            L.map = (const void *)((uintptr_t)(((control >> 8) & 0x1Fu) * 0x800u)); /* 5 bits: bit 13 is the wraparound flag */
            s32 rx = (bg == 2) ? r2x : r3x;
            s32 ry = (bg == 2) ? r2y : r3y;
            s16 pa = (s16)getBgPA(bg), pc = (s16)getBgPC(bg);
            u8 *d = &ps->line[line][(6 + bg * 4) * 4];
            GpuPut24(&d[0], rx >> 8);
            d[3] = 255;
            GpuPut24(&d[4], ry >> 8);
            d[7] = (u8)palRow;
            d[8] = (u8)((u16)pa & 0xFF);
            d[9] = (u8)((u16)pa >> 8);
            d[10] = (u8)((u16)pc & 0xFF);
            d[11] = (u8)((u16)pc >> 8);
            d[12] = (u8)mosX;
            d[13] = (u8)(rx & 0xFF);
            d[14] = (u8)(ry & 0xFF);
            ps->bgOn[bg] = true;
            GpuSegNote(ps, bg, line, &L);
            GpuMarkLine(ps, bg, line, 0, 0, palRow, mosX);
        } else if (text) {
            s32 sx = 0, row = 0;
            uint16_t hoffs = *(uint16_t *)(REG_ADDR_BG0HOFS + bg * 4);
            uint16_t voffs = *(uint16_t *)(REG_ADDR_BG0VOFS + bg * 4);
            if (GpuTextLine(bg, control, hoffs, voffs, line, &L, &sx, &row)) {
                GpuPutBgTexels(ps, line, bg, sx, row, palRow, mosX);
                GpuSegNote(ps, bg, line, &L);
                GpuMarkLine(ps, bg, line, sx, row, palRow, mosX);
            }
        }
    }
}

/* The parallax background image: its layers per line (what DrawBackgroundFrame did). */
void GpuRecordBgPass(u8 parMask, const uint16_t *plttBefore, const uint16_t *plttAfter, int waterLine, const uint16_t initH[4],
                            const uint16_t initV[4], const BgHdmaSnapshot *hdma)
{
    GpuPass *ps = &sPass[1];
    uint16_t curH[4], curV[4];
    uint16_t bgcnts[4];
    const uint8_t *src = hdma->src;
    memcpy(curH, initH, sizeof(curH));
    memcpy(curV, initV, sizeof(curV));
    sBgNativeMode = false;
    for (int b = 0; b < 4; b++) {
        bgcnts[b] = *(uint16_t *)(REG_ADDR_BG0CNT + b * 2);
        sGpuBgPrio[b] = (u8)(bgcnts[b] & 3);
        if ((parMask & (1 << b)) && isbgEnabled(b)) {
            u8 sm = BG_SCALE_GBA_STRETCH;
            if (gBgLayerRuntimeOpts[b].hasScaleMode) {
                sm = gBgLayerRuntimeOpts[b].scaleMode;
            } else if (gBgPictureLayers[b].pic != NULL) {
                sm = gBgPictureLayers[b].pic->scaleMode;
            }
            if (sm == BG_SCALE_NATIVE) {
                sBgNativeMode = true;
            }
        }
    }
    int bgW = sBgNativeMode ? (int)DISPLAY_WIDTH : BG_NATIVE_WIDTH;
    int bgH = sBgNativeMode ? (int)DISPLAY_HEIGHT : BG_NATIVE_HEIGHT;
    bgW = CLAMP(bgW, 1, MAX_DISPLAY_WIDTH);
    bgH = CLAMP(bgH, 1, MAX_DISPLAY_HEIGHT);
    sBgWidth = bgW;
    sBgHeight = bgH;
    sGpuBgW = bgW;
    sGpuBgH = bgH;
    ps->w = bgW;
    ps->h = bgH;
    memset(ps->line, 0, (size_t)bgH * GPU_LW * 4);
    unsigned blendMode = EffectiveBlendMode();
    sGpuBgDefer = (REG_DISPCNT & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON)) != 0;
    sGpuBgDispcnt = REG_DISPCNT;
    sGpuBgBldcnt = REG_BLDCNT;
    sGpuBgBldalpha = REG_BLDALPHA;
    sGpuBgBldy = REG_BLDY;
    (void)blendMode;
    int rowBefore = GpuPalRow(plttBefore);
    int rowAfter = GpuPalRow(plttAfter);
    int bgWaterY = (waterLine >= 0) ? (sBgNativeMode ? waterLine : VideoConfig_WorldYToBgY(waterLine)) : -1;
    for (int y = 0; y < bgH; y++) {
        int palRow = (bgWaterY >= 0 && y >= bgWaterY) ? rowAfter : rowBefore;
        ps->line[y][7] = (u8)palRow;
        for (int b = 0; b < 4; b++) {
            if ((parMask & (1 << b)) && isbgEnabled(b)) {
                GpuBgLayer L;
                s32 sx = 0, row = 0;
                if (GpuTextLine(b, bgcnts[b], curH[b], curV[b], y, &L, &sx, &row)) {
                    int mosX = (bgcnts[b] & BGCNT_MOSAIC) ? (int)(REG_MOSAIC & 0xF) : 0;
                    GpuPutBgTexels(ps, y, b, sx, row, palRow, mosX);
                    GpuSegNote(ps, b, y, &L);
                    GpuMarkLine(ps, b, y, sx, row, palRow, mosX);
                }
            }
        }
        if (hdma->active && y + 1 < bgH) {
            StepBgHdmaLine(hdma, &src, curH, curV);
        }
    }
}

/* ------------------------------------------------------------------------------------------ */
/* sprites */

static uint64_t GpuHashBytes(uint64_t h, const void *data, size_t n)
{
    const uint8_t *p = (const uint8_t *)data;
    for (size_t k = 0; k < n; k++) {
        h ^= p[k];
        h *= 1099511628211ULL;
    }
    return h;
}

static void GpuEvictTextures(void)
{
    static GpuSpriteTex keep[GPU_TEX_CACHE_SIZE];
    int n = 0;
    for (int k = 0; k < GPU_TEX_CACHE_SIZE; k++) {
        GpuSpriteTex *e = &sGpuTexCache[k];
        if (e->tex == 0) {
            continue;
        }
        if (sGpuFrameNo - e->lastFrame > 120u) {
            MglDeleteTextures(1, &e->tex);
        } else {
            keep[n++] = *e;
        }
    }
    memset(sGpuTexCache, 0, sizeof(sGpuTexCache));
    sGpuTexCount = 0;
    for (int k = 0; k < n; k++) {
        u32 slot = (u32)keep[k].key & (GPU_TEX_CACHE_SIZE - 1);
        while (sGpuTexCache[slot].tex != 0) {
            slot = (slot + 1) & (GPU_TEX_CACHE_SIZE - 1);
        }
        sGpuTexCache[slot] = keep[k];
        sGpuTexCount++;
    }
}

/* The picture as the sprite draws it (its colour list, looks, water, filter), baked once into RGBA. */
static MGLuint GpuSpriteTexture(int i, const Picture *pic, bool water, bool allowWater)
{
    const OamPicture *op = &gOamHwExtPic[i];
    bool prevWater = gSpriteUnderwaterNow;
    bool masked = (gCoreFlags & FLAGS_PALETTE_FILTER_OBJ) != 0;
    u16 fullLooks[3] = { LOOK_NONE, LOOK_NONE, LOOK_NONE };
    const SpriteColors *sc;
    uint64_t key = 1469598103934665603ULL;
    int w = pic->width;
    int h = pic->height;

    gSpriteUnderwaterNow = water ? TRUE : FALSE;
    sc = SpriteColorsFor(i, pic, allowWater);
    fullLooks[0] = op->look;
    fullLooks[1] = sc->stateLook;
    if (pic->fullColor && allowWater && gSpriteUnderwaterNow) {
        u16 unusedList;
        SpriteWaterChoice(op->underwaterColors, op->underwaterLook, COLORS_NONE, &unusedList, &fullLooks[2]);
    }
    gSpriteUnderwaterNow = prevWater;

    key = GpuHashBytes(key, &pic, sizeof(pic));
    key = GpuHashBytes(key, &op->picture, sizeof(op->picture));
    key = GpuHashBytes(key, &w, sizeof(w));
    key = GpuHashBytes(key, &h, sizeof(h));
    if (pic->fullColor) {
        key = GpuHashBytes(key, fullLooks, sizeof(fullLooks));
        key = GpuHashBytes(key, &masked, sizeof(masked));
    } else {
        key = GpuHashBytes(key, sc->c555, sizeof(sc->c555));
        key = GpuHashBytes(key, sc->rgba, sizeof(sc->rgba));
        key = GpuHashBytes(key, sc->isTrue, sizeof(sc->isTrue));
    }
    if (pic->canvas) {
        key = GpuHashBytes(key, pic->pixels, (size_t)w * (size_t)h);
    }
    key |= 1ULL;

    u32 slot = (u32)key & (GPU_TEX_CACHE_SIZE - 1);
    for (int probe = 0; probe < GPU_TEX_CACHE_SIZE; probe++) {
        GpuSpriteTex *e = &sGpuTexCache[slot];
        if (e->tex == 0) {
            break;
        }
        if (e->key == key) {
            e->lastFrame = sGpuFrameNo;
            return e->tex;
        }
        slot = (slot + 1) & (GPU_TEX_CACHE_SIZE - 1);
    }
    if (sGpuTexCount >= GPU_TEX_CACHE_SIZE - 16) {
        return 0;
    }
    uint32_t *buf = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (buf == NULL) {
        return 0;
    }
    if (pic->fullColor) {
        for (int k = 0; k < w * h; k++) {
            uint32_t src = pic->rgba[k];
            if ((src >> 24) == 0) {
                buf[k] = 0;
                continue;
            }
            u16 c555 = Rgba_To555(src);
            bool exact = (Rgba_From555(c555) & 0x00FFFFFFu) == (src & 0x00FFFFFFu);
            uint32_t outRgba = 0;
            u16 color = 0;
            if (SpriteColorThrough(src, c555, exact, fullLooks, masked, &color, &outRgba)) {
                buf[k] = ((outRgba >> 24) == 0) ? 0 : outRgba;
            } else {
                buf[k] = Bgr555ToAbgr8888(color, 255);
            }
        }
    } else {
        uint32_t lut[256];
        for (int c = 0; c < 256; c++) {
            if (c == 0) {
                lut[c] = 0;
            } else if (sc->isTrue[c]) {
                lut[c] = ((sc->rgba[c] >> 24) == 0) ? 0 : sc->rgba[c];
            } else {
                lut[c] = Bgr555ToAbgr8888(sc->c555[c], 255);
            }
        }
        for (int k = 0; k < w * h; k++) {
            buf[k] = lut[pic->pixels[k]];
        }
    }
    MGLuint tex = GpuNewTex();
    MglActiveTexture(MGL_TEXTURE0);
    MglBindTexture(MGL_TEXTURE_2D, tex);
    MglPixelStorei(MGL_UNPACK_ALIGNMENT, 1);
    MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_RGBA, w, h, 0, MGL_RGBA, MGL_UNSIGNED_BYTE, buf);
    free(buf);
    slot = (u32)key & (GPU_TEX_CACHE_SIZE - 1);
    while (sGpuTexCache[slot].tex != 0) {
        slot = (slot + 1) & (GPU_TEX_CACHE_SIZE - 1);
    }
    sGpuTexCache[slot].key = key;
    sGpuTexCache[slot].tex = tex;
    sGpuTexCache[slot].lastFrame = sGpuFrameNo;
    sGpuTexCount++;
    return tex;
}

enum { GPU_SPR_WORLD = 0, GPU_SPR_OBJWIN = 1, GPU_SPR_HUD = 2 };

static void GpuBindUnit(int unit, MGLuint tex)
{
    MglActiveTexture(MGL_TEXTURE0 + unit);
    MglBindTexture(MGL_TEXTURE_2D, tex);
}

/* One OAM entry: a quad over its rectangle; the fragment shader does the affine / flip / mosaic mapping. */
static void GpuDrawSprite(int i, int mode, int yoff, int viewW, int viewH)
{
    OamData *oam = &((OamData *)OAM)[i];
    const Picture *pic = Picture_Get(gOamHwExtPic[i].picture);
    bool isHud = (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD) != 0;
    bool allowWater = (mode != GPU_SPR_HUD && !isHud);
    bool isAffine = oam->split.affineMode & 1;
    bool doubleSize = (oam->split.affineMode >> 1) & 1;
    int width = pic->width, height = pic->height;
    int rectW = width, rectH = height;
    int32_t x, y;
    int16_t m[4] = { 0x100, 0, 0, 0x100 };

    if (pic->width > sMaxTex || pic->height > sMaxTex) {
        return;
    }
    if (gOamHwExtFlags[i] & OAM_EXT_FLAG_HAS_XY) {
        x = gOamHwExtX[i];
        y = gOamHwExtY[i];
    } else {
        x = oam->split.x;
        y = oam->split.y;
        if (x >= 256)
            x -= 512;
        if (y >= 160)
            y -= 256;
    }
    if (isAffine) {
        u8 mn = oam->split.matrixNum * 4;
        m[0] = ((OamData *)OAM)[mn].all.affineParam;
        m[1] = ((OamData *)OAM)[mn + 1].all.affineParam;
        m[2] = ((OamData *)OAM)[mn + 2].all.affineParam;
        m[3] = ((OamData *)OAM)[mn + 3].all.affineParam;
        if (doubleSize) {
            rectW *= 2;
            rectH *= 2;
        }
    }
    if (x >= viewW || y >= viewH || x + rectW <= 0 || y + rectH <= 0) {
        return;
    }
    int halfW = rectW / 2, halfH = rectH / 2;
    bool flipX = !isAffine && ((oam->split.matrixNum >> 3) & 1);
    bool flipY = !isAffine && ((oam->split.matrixNum >> 4) & 1);

    MGLuint dry, wet;
    int waterLine = allowWater ? sGpuWaterLine : -1;
    if (waterLine < 0) {
        dry = wet = GpuSpriteTexture(i, pic, false, allowWater);
    } else if (waterLine == 0) {
        dry = wet = GpuSpriteTexture(i, pic, true, allowWater);
    } else {
        dry = GpuSpriteTexture(i, pic, false, allowWater);
        wet = GpuSpriteTexture(i, pic, true, allowWater);
    }
    if (dry == 0 || wet == 0) {
        return;
    }

    bool cull = false;
    if (mode == GPU_SPR_WORLD && (gOamHwExtFlags[i] & OAM_EXT_FLAG_WATER_SURFACE) && gInGameplayStage && gTerrainActiveCollision != NULL
        && (long)rectW * rectH <= 1000000L) {
        u8 *mk = (u8 *)malloc((size_t)rectW * (size_t)rectH);
        if (mk != NULL) {
            for (int yy = 0; yy < rectH; yy++) {
                for (int xx = 0; xx < rectW; xx++) {
                    s32 wx = gCameraState.x + (s32)(x + xx);
                    s32 wy = (s32)gCameraState.y + (s32)(y + yy);
                    mk[yy * rectW + xx] = (CharBoxes_SolidIn(wx, wy, 0) || CharBoxes_SolidIn(wx, wy, 1)) ? 255 : 0;
                }
            }
            GpuBindUnit(2, sTexCull);
            MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, rectW, rectH, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, mk);
            free(mk);
            cull = true;
        }
    }
    GpuBindUnit(0, dry);
    GpuBindUnit(1, wet);
    MglUniform1f(sSprLoc.waterY, (waterLine >= 0) ? (MGLfloat)waterLine : 1.0e9f);
    MglUniform1f(sSprLoc.semi, (mode == GPU_SPR_WORLD && oam->split.objMode == 1) ? 1.0f : 0.0f);
    MglUniform1f(sSprLoc.cullOn, cull ? 1.0f : 0.0f);
    MglUniform4f(sSprLoc.cullRect, (MGLfloat)x, (MGLfloat)y, (MGLfloat)rectW, (MGLfloat)rectH);
    MglUniform2f(sSprLoc.tex, (MGLfloat)width, (MGLfloat)height);
    MglUniform2f(sSprLoc.center, (MGLfloat)(x + halfW), (MGLfloat)(y + halfH));
    MglUniform4f(sSprLoc.mat, (MGLfloat)m[0], (MGLfloat)m[1], (MGLfloat)m[2], (MGLfloat)m[3]);
    MglUniform2f(sSprLoc.flip, flipX ? 1.0f : 0.0f, flipY ? 1.0f : 0.0f);
    MglUniform4f(sSprLoc.mos, (oam->split.mosaic == 1) ? 1.0f : 0.0f, (MGLfloat)(((REG_MOSAIC >> 8) & 0xF) + 1),
                (MGLfloat)(((REG_MOSAIC >> 12) & 0xF) + 1), 0.0f);
    MglUniform1f(sSprLoc.yoff, (MGLfloat)yoff);
    MGLfloat y0 = (MGLfloat)(y + yoff), y1 = (MGLfloat)(y + yoff + rectH);
    MGLfloat quad[12] = { (MGLfloat)x, y0, (MGLfloat)(x + rectW), y0, (MGLfloat)x, y1, (MGLfloat)x, y1, (MGLfloat)(x + rectW), y0,
                         (MGLfloat)(x + rectW), y1 };
    MglVertexAttribPointer(0, 2, MGL_FLOAT, MGL_FALSE, 0, quad);
    MglDrawArrays(MGL_TRIANGLES, 0, 6);
}

static void GpuSpriteSetup(int viewW, int viewH, int totalH)
{
    MglUseProgram(sProgSpr);
    MglUniform2f(sSprLoc.view, (MGLfloat)viewW, (MGLfloat)totalH);
    (void)viewH;
    MglUniform1i(sSprLoc.spr, 0);
    MglUniform1i(sSprLoc.wet, 1);
    MglUniform1i(sSprLoc.cull, 2);
    MglUniform1f(sSprLoc.hud, 0.0f);
    MglUniform1f(sSprLoc.fade, 0.0f);
    MglUniform1f(sSprLoc.evy, 0.0f);
    MglEnableVertexAttribArray(0);
}

static bool GpuSpriteUsable(int i, const Picture **outPic)
{
    OamData *oam = &((OamData *)OAM)[i];
    if (!(gOamHwExtFlags[i] & OAM_EXT_FLAG_PICTURE)) {
        return false;
    }
    const Picture *pic = Picture_Get(gOamHwExtPic[i].picture);
    if (pic == NULL || pic->width == 0 || pic->height == 0) {
        return false;
    }
    bool isAffine = oam->split.affineMode & 1;
    bool dbl = (oam->split.affineMode >> 1) & 1;
    if (!isAffine && dbl) {
        return false;
    }
    *outPic = pic;
    return true;
}

/* ------------------------------------------------------------------------------------------ */
/* drawing: geometry, stencil windows, hardware blending (one pass into the world target) */

/* The stencil buffer of the world target: bit 0 is "the pixel on top so far is a second blend target",
 * bits 1-2 the window region of the pixel (0 outside, 1 WIN0, 2 WIN1, 3 OBJ window). */
#define GPU_ST_FLAG 0x1
#define GPU_ST_REGION 0x6
/* bit 3: a sprite of the priority being drawn already has a pixel here. The sprites of one priority are drawn
 * front to back and each pixel goes to the first one only, so that it is the top sprite alone that blends with
 * the layers below it (as on the hardware, where the sprites make one layer), never with a sprite under it. */
#define GPU_ST_TAKEN 0x8

typedef struct {
    s16 x, y;
    u16 u, v;
    u8 palBase, palRow, pad0, pad1;
} GpuVtx;

enum { GPU_ITEM_TILES4 = 1, GPU_ITEM_TILES8 = 2, GPU_ITEM_PIC = 3, GPU_ITEM_SHADER = 4 };

typedef struct {
    u8 pass, bg, kind, lseg;
    s16 y0, y1;
    int first, count;
} GpuItem;

/* The registers that decide how layers combine, constant over a run of lines. */
typedef struct {
    int y0, y1;
    u16 dispcnt, bldcnt;
    u8 bm, eva, evb, evy;
    bool semiOk, winOn;
    bool regOn[4];
    u8 regMask[4];
    u8 prio[4];
} GpuSegState;

enum { GPU_DRAW_BACKDROP = 0, GPU_DRAW_BG = 1, GPU_DRAW_SPRITES = 2 };

typedef struct {
    int kind;
    int pass, bg;
    int gy0, gy1;
    const s16 *spr;
    int sprN;
    float color[3];
    MGLuint under; /* sprites: the picture they blend with (GpuDrawUnder), or 0 */
} GpuDrawCtx;

#define GPU_MAX_VTX 420000
#define GPU_MAX_ITEMS 2048
#define GPU_MAX_GSEGS 48

static GpuVtx sVtx[GPU_MAX_VTX];
static int sVtxN;
static GpuItem sItems[GPU_MAX_ITEMS];
static int sItemN;
static GpuSegState sGseg[GPU_MAX_GSEGS];
static int sGsegN;
extern bool headless;
static float sParXf[4] = { 1.f, 1.f, 0.f, 0.f };
static bool sLineUploaded[2], sVramUploaded;

/* ---- tile pixels: VRAM expanded to one byte a pixel, as 4-bit and as 8-bit tiles ---- */

#define GPU_T4_COUNT 3072
#define GPU_T8_COUNT 1536
#define GPU_TA_W 512
static uint8_t sTiles4[GPU_T4_COUNT * 64];
static uint8_t sTiles8[GPU_T8_COUNT * 64];
static uint8_t sBlank4[GPU_T4_COUNT], sBlank8[GPU_T8_COUNT];
static bool sTilesInit = false;

static void GpuUploadTiles(void)
{
    int lo = GPU_T4_COUNT, hi = -1;
    if (!sTilesInit) {
        memset(sVramShadow, 0xA5, sizeof(sVramShadow));
        for (int k = 0; k < (int)sizeof(sVramShadow); k += 32) {
            sVramShadow[k] = (uint8_t)~VRAM[k]; /* every tile differs: all of them are expanded below */
        }
    }
    for (int n = 0; n < GPU_T4_COUNT; n++) {
        const uint8_t *src = &VRAM[n * 32];
        if (memcmp(&sVramShadow[n * 32], src, 32) == 0) {
            continue;
        }
        memcpy(&sVramShadow[n * 32], src, 32);
        if (n < lo) {
            lo = n;
        }
        hi = n;
        {
            int ax = (n & 63) * 8, ay = (n >> 6) * 8;
            uint8_t any = 0;
            for (int y = 0; y < 8; y++) {
                uint8_t *d = &sTiles4[(ay + y) * GPU_TA_W + ax];
                for (int x = 0; x < 4; x++) {
                    uint8_t b = src[y * 4 + x];
                    d[x * 2] = b & 15;
                    d[x * 2 + 1] = b >> 4;
                    any |= b;
                }
            }
            sBlank4[n] = (any == 0);
        }
        {
            int n8 = n >> 1;
            const uint8_t *s8 = &VRAM[n8 * 64];
            int ax = (n8 & 63) * 8, ay = (n8 >> 6) * 8;
            uint8_t any = 0;
            for (int y = 0; y < 8; y++) {
                memcpy(&sTiles8[(ay + y) * GPU_TA_W + ax], &s8[y * 8], 8);
            }
            for (int k = 0; k < 64; k++) {
                any |= s8[k];
            }
            sBlank8[n8] = (any == 0);
        }
    }
    if (!sTilesInit) {
        GpuBindUnit(0, sTexTiles4);
        MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, GPU_TA_W, GPU_T4_COUNT / 64 * 8, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, sTiles4);
        GpuBindUnit(0, sTexTiles8);
        MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, GPU_TA_W, GPU_T8_COUNT / 64 * 8, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, sTiles8);
        sTilesInit = true;
        return;
    }
    if (hi >= 0) {
        int r0 = (lo >> 6) * 8, r1 = ((hi >> 6) + 1) * 8;
        GpuBindUnit(0, sTexTiles4);
        MglTexSubImage2D(MGL_TEXTURE_2D, 0, 0, r0, GPU_TA_W, r1 - r0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, &sTiles4[r0 * GPU_TA_W]);
        r0 = ((lo >> 1) >> 6) * 8;
        r1 = (((hi >> 1) >> 6) + 1) * 8;
        GpuBindUnit(0, sTexTiles8);
        MglTexSubImage2D(MGL_TEXTURE_2D, 0, 0, r0, GPU_TA_W, r1 - r0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, &sTiles8[r0 * GPU_TA_W]);
    }
}

static void GpuUploadPalette(void)
{
    GpuBindUnit(4, sTexPal);
    if (sPalTexRows == 0) {
        MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_RGBA, 256, GPU_PAL_ROWS, 0, MGL_RGBA, MGL_UNSIGNED_BYTE, NULL);
        sPalTexRows = GPU_PAL_ROWS;
    }
    if (sPalN > 0) {
        MglTexSubImage2D(MGL_TEXTURE_2D, 0, 0, 0, 256, sPalN, MGL_RGBA, MGL_UNSIGNED_BYTE, sPalRgba);
    }
}

/* ---- geometry ---- */

static inline void GpuQuad(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1, u8 palBase, u8 palRow)
{
    GpuVtx *q;
    if (sVtxN + 6 > GPU_MAX_VTX) {
        return;
    }
    q = &sVtx[sVtxN];
    sVtxN += 6;
    q[0] = (GpuVtx) { (s16)x0, (s16)y0, (u16)u0, (u16)v0, palBase, palRow, 0, 0 };
    q[1] = (GpuVtx) { (s16)x1, (s16)y0, (u16)u1, (u16)v0, palBase, palRow, 0, 0 };
    q[2] = (GpuVtx) { (s16)x0, (s16)y1, (u16)u0, (u16)v1, palBase, palRow, 0, 0 };
    q[3] = q[2];
    q[4] = q[1];
    q[5] = (GpuVtx) { (s16)x1, (s16)y1, (u16)u1, (u16)v1, palBase, palRow, 0, 0 };
}

static inline s32 GpuFloorDiv(s32 a, s32 b)
{
    s32 q = a / b;
    return ((a % b) != 0 && (a < 0)) ? q - 1 : q;
}

static inline s32 GpuPosMod(s32 a, s32 b)
{
    s32 m = a % b;
    return (m < 0) ? m + b : m;
}

/* The source-x interval [sA, sB) a layer shows on lines of scroll sx, and the screen x of source x 0. */
static bool GpuLayerSpan(const GpuBgLayer *L, int viewW, s32 sx, s32 *sA, s32 *sB, s32 *origin)
{
    int x0 = 0, x1 = viewW, base = 0;
    if (L->isUi) {
        base = L->uiOffX;
        x0 = MAX(base, 0);
        x1 = MIN(base + L->uiW, viewW);
    }
    *sA = (x0 - base) + sx;
    *sB = (x1 - base) + sx;
    if (L->hasCrop) {
        *sA = MAX(*sA, L->cropX);
        *sB = MIN(*sB, L->cropX + L->cropW);
    }
    *origin = base - sx;
    return *sA < *sB;
}

/* Lines [ya, yb) of a tile layer that scroll together: one quad per visible tile (blank tiles are left out). */
static void GpuTileBand(const GpuBgLayer *L, int viewW, int ya, int yb, s32 sx, s32 row0, u8 palRow)
{
    const u16 *map = (const u16 *)L->map;
    s32 sA, sB, origin;
    int mapW = L->mapW, mapH = L->mapH;
    int tileBase = L->bpp8 ? (int)(L->charBase / 64u) : (int)(L->charBase / 32u);
    int tileMax = L->bpp8 ? GPU_T8_COUNT : GPU_T4_COUNT;
    const uint8_t *blank = L->bpp8 ? sBlank8 : sBlank4;
    if (!GpuLayerSpan(L, viewW, sx, &sA, &sB, &origin)) {
        return;
    }
    if (L->noWrapX) {
        sA = MAX(sA, 0);
        sB = MIN(sB, mapW * 8);
        if (sA >= sB) {
            return;
        }
    }
    for (int y = ya; y < yb;) {
        s32 ty = row0 + (y - ya);
        int inRow = ty & 7;
        int hgt = MIN(8 - inRow, yb - y);
        int my = GpuPosMod(ty >> 3, mapH);
        const u16 *mrow = &map[my * mapW];
        const u8 *vrow = L->useValid ? &L->valid[my * mapW] : NULL;
        for (s32 s = sA; s < sB;) {
            s32 tcol = GpuFloorDiv(s, 8);
            int inCol = (int)(s - tcol * 8);
            int wdt = MIN(8 - inCol, (int)(sB - s));
            int mx = GpuPosMod(tcol, mapW);
            if (vrow == NULL || vrow[mx] != 0) {
                u16 e = mrow[mx];
                int n = tileBase + (e & 0x3FF);
                if (n < tileMax && !blank[n]) {
                    int ax = (n & 63) * 8, ay = (n >> 6) * 8;
                    int u0, u1, v0, v1;
                    if (e & 0x400) {
                        u0 = ax + 8 - inCol;
                        u1 = u0 - wdt;
                    } else {
                        u0 = ax + inCol;
                        u1 = u0 + wdt;
                    }
                    if (e & 0x800) {
                        v0 = ay + 8 - inRow;
                        v1 = v0 - hgt;
                    } else {
                        v0 = ay + inRow;
                        v1 = v0 + hgt;
                    }
                    GpuQuad((int)(s + origin), y, (int)(s + origin) + wdt, y + hgt, u0, v0, u1, v1, L->bpp8 ? 0 : (u8)((e >> 12) << 4), palRow);
                }
            }
            s += wdt;
        }
        y += hgt;
    }
}

/* The same for a picture layer: a few quads, split where the picture wraps. */
static void GpuPicBand(const GpuBgLayer *L, int viewW, int ya, int yb, s32 sx, s32 row0, u8 palRow)
{
    s32 sA, sB, origin;
    int picW = L->picW;
    int wrapW = MAX((int)L->wrapW, 1);
    int v0 = (int)row0, v1 = (int)row0 + (yb - ya);
    if (!GpuLayerSpan(L, viewW, sx, &sA, &sB, &origin)) {
        return;
    }
    for (s32 s = sA; s < sB;) {
        int run, u = -1;
        if (L->clampLeftX && s < 0) {
            int xx = (int)GpuPosMod(s, 8);
            run = MIN(MIN(8 - xx, (int)(sB - s)), (int)(-s));
            if (xx < picW) {
                u = xx;
                run = MIN(run, picW - xx);
            }
        } else if (!L->wrapX) {
            if (s < 0) {
                s = MIN((s32)0, sB);
                continue;
            }
            if (s >= picW) {
                break;
            }
            run = MIN(picW - (int)s, (int)(sB - s));
            u = (int)s;
        } else {
            int xx = (int)GpuPosMod(s, wrapW);
            if (xx < picW) {
                /* a picture wider than its wrap width repeats its first wrapW pixels: the run stops at the wrap */
                run = MIN(MIN(picW, wrapW) - xx, (int)(sB - s));
                u = xx;
            } else {
                run = MIN(wrapW - xx, (int)(sB - s));
            }
        }
        if (run <= 0) {
            break;
        }
        if (u >= 0) {
            GpuQuad((int)(s + origin), ya, (int)(s + origin) + run, yb, u, v0, u + run, v1, 0, palRow);
        }
        s += run;
    }
}

/* The runs of lines over which the blend / window / priority registers do not change. */
static void GpuBuildSegStates(void)
{
    const GpuPass *ps = &sPass[0];
    sGsegN = 0;
    for (int y = 0; y < ps->h; y++) {
        const u8 *d = ps->line[y];
        if (y > 0 && (memcmp(d, ps->line[y - 1], 7) == 0 && memcmp(d + 14, ps->line[y - 1] + 14, 5) == 0)) {
            continue;
        }
        if (sGsegN >= GPU_MAX_GSEGS) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                SDL_Log("[GPU] more than %d register changes down the screen; the rest share the last state", GPU_MAX_GSEGS);
            }
            break;
        }
        if (sGsegN > 0) {
            sGseg[sGsegN - 1].y1 = y;
        }
        {
            GpuSegState *S = &sGseg[sGsegN++];
            u16 bldalpha = (u16)(d[4] | (d[5] << 8));
            unsigned rawEva = bldalpha & 31, rawEvb = (bldalpha >> 8) & 31;
            S->y0 = y;
            S->y1 = ps->h;
            S->dispcnt = (u16)(d[0] | (d[1] << 8));
            S->bldcnt = (u16)(d[2] | (d[3] << 8));
            S->bm = (u8)((S->bldcnt >> 6) & 3);
            S->eva = (u8)MIN(rawEva, 16u);
            S->evb = (u8)MIN(rawEvb, 16u);
            S->evy = (u8)MIN((unsigned)(d[6] & 31), 16u);
            if (S->bm == 1 && rawEva >= 16 && rawEvb == 0) {
                S->bm = 0;
            }
            if (S->bm >= 2 && S->evy == 0) {
                S->bm = 0;
            }
            /* a semi-transparent sprite blends over a second target in every mode but "no effect at full EVA":
             * under a fade it is then left out of the fade, as on the hardware */
            S->semiOk = !(S->bm == 0 && rawEva >= 16 && rawEvb == 0);
            S->winOn = (S->dispcnt & (DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON)) != 0;
            S->regOn[0] = true;
            S->regOn[1] = (S->dispcnt & DISPCNT_WIN0_ON) != 0;
            S->regOn[2] = (S->dispcnt & DISPCNT_WIN1_ON) != 0;
            S->regOn[3] = (S->dispcnt & DISPCNT_OBJWIN_ON) != 0;
            S->regMask[0] = d[16];
            S->regMask[1] = d[14];
            S->regMask[2] = d[15];
            S->regMask[3] = d[17];
            for (int b = 0; b < 4; b++) {
                S->prio[b] = (u8)((d[18] >> (b * 2)) & 3);
            }
        }
    }
}

/* One layer's geometry for a frame: runs of lines that scroll together become bands of quads. */
static void GpuBuildLayer(int p, int bg)
{
    const GpuPass *ps = &sPass[p];
    int h = ps->h;
    int gi = 0;
    for (int ya = 0; ya < h;) {
        int yb, lseg, itemKind, limit = h;
        const GpuBgLayer *L;
        GpuItem *it;
        if (!ps->on[bg][ya]) {
            ya++;
            continue;
        }
        lseg = ps->lseg[bg][ya];
        L = &ps->seg[bg][lseg].L;
        if (p == 0) {
            /* a world layer's items stop where the registers change, so each run of lines draws only its own */
            while (gi + 1 < sGsegN && sGseg[gi + 1].y0 <= ya) {
                gi++;
            }
            limit = MIN(h, sGseg[gi].y1);
        }
        if (L->kind == 3 || L->mosaic || ps->mos[bg][ya] != 0) {
            itemKind = GPU_ITEM_SHADER;
        } else if (L->kind == 2) {
            itemKind = GPU_ITEM_PIC;
        } else {
            itemKind = L->bpp8 ? GPU_ITEM_TILES8 : GPU_ITEM_TILES4;
        }
        if (sItemN >= GPU_MAX_ITEMS) {
            return;
        }
        it = &sItems[sItemN++];
        it->pass = (u8)p;
        it->bg = (u8)bg;
        it->kind = (u8)itemKind;
        it->lseg = (u8)lseg;
        it->y0 = (s16)ya;
        it->first = sVtxN;
        yb = ya;
        while (yb < limit && ps->on[bg][yb] && ps->lseg[bg][yb] == lseg) {
            int ye = yb + 1;
            if (itemKind == GPU_ITEM_SHADER) {
                if (!(L->kind == 3 || L->mosaic || ps->mos[bg][yb] != 0)) {
                    break;
                }
                yb = ye;
                continue;
            }
            if (ps->mos[bg][yb] != 0) {
                break;
            }
            while (ye < limit && ps->on[bg][ye] && ps->lseg[bg][ye] == lseg && ps->mos[bg][ye] == 0 && ps->sx[bg][ye] == ps->sx[bg][yb]
                   && ps->row[bg][ye] == ps->row[bg][ye - 1] + 1 && ps->pal[bg][ye] == ps->pal[bg][yb]) {
                ye++;
            }
            if (itemKind == GPU_ITEM_PIC) {
                GpuPicBand(L, ps->w, yb, ye, ps->sx[bg][yb], ps->row[bg][yb], ps->pal[bg][yb]);
            } else {
                GpuTileBand(L, ps->w, yb, ye, ps->sx[bg][yb], ps->row[bg][yb], ps->pal[bg][yb]);
            }
            yb = ye;
        }
        it->y1 = (s16)yb;
        it->count = sVtxN - it->first;
        if (yb == ya) {
            sItemN--;
            ya++;
        } else {
            ya = yb;
        }
    }
}

/* ---- drawing one layer ---- */

/* A layer the per-pixel shader still draws (rotated / scaled backgrounds, mosaic): one full-screen triangle. */
static void GpuDrawShaderItem(const GpuItem *it, const GpuDrawCtx *c, const float fade[4])
{
    static const MGLfloat tri[6] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
    int p = it->pass, bg = it->bg;
    const GpuPass *ps = &sPass[p];
    const GpuBgLayer *L = &ps->seg[bg][it->lseg].L;
    int w = sPass[0].w;
    int y0 = (p == 0) ? MAX((int)it->y0, c->gy0) : c->gy0;
    int y1 = (p == 0) ? MIN((int)it->y1, c->gy1) : c->gy1;
    if (y1 <= y0) {
        return;
    }
    if (!sVramUploaded) {
        GpuBindUnit(0, sTexVram);
        MglTexSubImage2D(MGL_TEXTURE_2D, 0, 0, 0, 256, 384, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, VRAM);
        sVramUploaded = true;
    }
    if (!sLineUploaded[p]) {
        GpuBindUnit(5, sTexLine[p]);
        if (sLineTexH[p] != ps->h) {
            MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_RGBA, GPU_LW, ps->h, 0, MGL_RGBA, MGL_UNSIGNED_BYTE, ps->line);
            sLineTexH[p] = ps->h;
        } else {
            MglTexSubImage2D(MGL_TEXTURE_2D, 0, 0, 0, GPU_LW, ps->h, MGL_RGBA, MGL_UNSIGNED_BYTE, ps->line);
        }
        sLineUploaded[p] = true;
    }
    if (L->kind == 1) {
        int n = L->mapW * L->mapH;
        GpuBindUnit(1, sTexMap[bg]);
        if (sMapShadowN[bg] != n || sMapTexDim[bg][0] != L->mapW || sMapTexDim[bg][1] != L->mapH
            || memcmp(sMapShadow[bg], L->map, (size_t)n * 2) != 0) {
            memcpy(sMapShadow[bg], L->map, (size_t)n * 2);
            sMapShadowN[bg] = n;
            MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE_ALPHA, L->mapW, L->mapH, 0, MGL_LUMINANCE_ALPHA, MGL_UNSIGNED_BYTE, L->map);
            sMapTexDim[bg][0] = L->mapW;
            sMapTexDim[bg][1] = L->mapH;
        }
        if (L->useValid) {
            GpuBindUnit(2, sTexValid[bg]);
            if (sValidShadowN[bg] != n || memcmp(sValidShadow[bg], L->valid, (size_t)n) != 0) {
                memcpy(sValidShadow[bg], L->valid, (size_t)n);
                sValidShadowN[bg] = n;
                MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, L->mapW, L->mapH, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, L->valid);
            }
        }
    } else if (L->kind == 2) {
        GpuBindUnit(3, sTexPic[bg]);
        if (sPicTexPtr[bg] != L->pic || sPicTexDim[bg][0] != L->picW || sPicTexDim[bg][1] != L->picH) {
            MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, L->picW, L->picH, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, L->pic);
            sPicTexPtr[bg] = L->pic;
            sPicTexDim[bg][0] = L->picW;
            sPicTexDim[bg][1] = L->picH;
        }
    }
    MglUseProgram(sProgBg);
    GpuBindUnit(0, sTexVram);
    GpuBindUnit(1, sTexMap[bg]);
    GpuBindUnit(2, sTexValid[bg]);
    GpuBindUnit(3, sTexPic[bg]);
    GpuBindUnit(4, sTexPal);
    GpuBindUnit(5, sTexLine[p]);
    MglUniform1i(GPU_U(sProgBg, "uVram"), 0);
    MglUniform1i(GPU_U(sProgBg, "uMap"), 1);
    MglUniform1i(GPU_U(sProgBg, "uValid"), 2);
    MglUniform1i(GPU_U(sProgBg, "uPic"), 3);
    MglUniform1i(GPU_U(sProgBg, "uPal"), 4);
    MglUniform1i(GPU_U(sProgBg, "uLine"), 5);
    MglUniform2f(GPU_U(sProgBg, "uSize"), (MGLfloat)ps->w, (MGLfloat)ps->h);
    MglUniform1f(GPU_U(sProgBg, "uPalRows"), (MGLfloat)GPU_PAL_ROWS);
    MglUniform1f(GPU_U(sProgBg, "uKind"), (MGLfloat)L->kind);
    MglUniform1f(GPU_U(sProgBg, "uBg"), (MGLfloat)bg);
    MglUniform1f(GPU_U(sProgBg, "uYOff"), 0.0f);
    MglUniform2f(GPU_U(sProgBg, "uMapSize"), (MGLfloat)L->mapW, (MGLfloat)L->mapH);
    MglUniform1f(GPU_U(sProgBg, "uCharBase"), (MGLfloat)L->charBase);
    MglUniform1f(GPU_U(sProgBg, "uBpp8"), L->bpp8 ? 1.0f : 0.0f);
    MglUniform1f(GPU_U(sProgBg, "uUseValid"), L->useValid ? 1.0f : 0.0f);
    MglUniform4f(GPU_U(sProgBg, "uPicInfo"), (MGLfloat)L->picW, (MGLfloat)L->picH, (MGLfloat)L->wrapW, 0.0f);
    MglUniform4f(GPU_U(sProgBg, "uFlags"), (L->kind == 2) ? (L->wrapX ? 1.0f : 0.0f) : (L->noWrapX ? 1.0f : 0.0f), L->clampLeftX ? 1.0f : 0.0f,
                L->isUi ? 1.0f : 0.0f, L->hasCrop ? 1.0f : 0.0f);
    MglUniform4f(GPU_U(sProgBg, "uCrop"), (MGLfloat)L->cropX, (MGLfloat)L->cropW, (MGLfloat)L->uiOffX, (MGLfloat)L->uiW);
    MglUniform4f(GPU_U(sProgBg, "uAff"), (MGLfloat)L->affSize, (MGLfloat)L->affWrap, (MGLfloat)(uintptr_t)L->map, (MGLfloat)L->charBase);
    MglUniform4f(GPU_U(sProgBg, "uFade"), fade[0], fade[1], fade[2], fade[3]);
    MglVertexAttribPointer(0, 2, MGL_FLOAT, MGL_FALSE, 0, tri);
    MglScissor(0, y0, w, y1 - y0);
    MglDrawArrays(MGL_TRIANGLES, 0, 3);
    MglScissor(0, c->gy0, w, c->gy1 - c->gy0);
}

/* Draws what the context names, with the stencil and blend state the caller set. fade: rgb to fade towards, amount. */
static void GpuEmit(const GpuDrawCtx *c, const float fade[4])
{
    int w = sPass[0].w, h = sPass[0].h;
    if (c->kind == GPU_DRAW_BACKDROP) {
        MGLfloat quad[12] = { 0.f, (MGLfloat)c->gy0, (MGLfloat)w, (MGLfloat)c->gy0, 0.f, (MGLfloat)c->gy1,
                             0.f, (MGLfloat)c->gy1, (MGLfloat)w, (MGLfloat)c->gy0, (MGLfloat)w, (MGLfloat)c->gy1 };
        MglUseProgram(sProgSolid);
        MglUniform2f(GPU_U(sProgSolid, "uView"), (MGLfloat)w, (MGLfloat)h);
        MglUniform4f(GPU_U(sProgSolid, "uColor"), c->color[0], c->color[1], c->color[2], 1.0f);
        MglUniform4f(GPU_U(sProgSolid, "uFade"), fade[0], fade[1], fade[2], fade[3]);
        MglVertexAttribPointer(0, 2, MGL_FLOAT, MGL_FALSE, 0, quad);
        MglDrawArrays(MGL_TRIANGLES, 0, 6);
        return;
    }
    if (c->kind == GPU_DRAW_SPRITES) {
        GpuSpriteSetup(w, h, h);
        MglUniform4f(sSprLoc.fadeC, fade[0], fade[1], fade[2], fade[3]);
        for (int k = 0; k < c->sprN; k++) {
            GpuDrawSprite(c->spr[k], GPU_SPR_WORLD, 0, w, h);
        }
        return;
    }
    for (int k = 0; k < sItemN; k++) {
        const GpuItem *it = &sItems[k];
        MGLuint tex;
        float tw, th;
        if (it->pass != c->pass || it->bg != c->bg) {
            continue;
        }
        if (it->pass == 0 && (it->y1 <= c->gy0 || it->y0 >= c->gy1)) {
            continue;
        }
        if (it->kind == GPU_ITEM_SHADER) {
            GpuDrawShaderItem(it, c, fade);
            continue;
        }
        if (it->count <= 0) {
            continue;
        }
        if (it->kind == GPU_ITEM_PIC) {
            const GpuBgLayer *L = &sPass[it->pass].seg[it->bg][it->lseg].L;
            GpuBindUnit(0, sTexPic[it->bg]);
            if (sPicTexPtr[it->bg] != L->pic || sPicTexDim[it->bg][0] != L->picW || sPicTexDim[it->bg][1] != L->picH) {
                MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_LUMINANCE, L->picW, L->picH, 0, MGL_LUMINANCE, MGL_UNSIGNED_BYTE, L->pic);
                sPicTexPtr[it->bg] = L->pic;
                sPicTexDim[it->bg][0] = L->picW;
                sPicTexDim[it->bg][1] = L->picH;
            }
            tex = sTexPic[it->bg];
            tw = (float)L->picW;
            th = (float)L->picH;
        } else if (it->kind == GPU_ITEM_TILES8) {
            tex = sTexTiles8;
            tw = (float)GPU_TA_W;
            th = (float)(GPU_T8_COUNT / 64 * 8);
        } else {
            tex = sTexTiles4;
            tw = (float)GPU_TA_W;
            th = (float)(GPU_T4_COUNT / 64 * 8);
        }
        MglUseProgram(sProgMesh);
        GpuBindUnit(0, tex);
        GpuBindUnit(4, sTexPal);
        MglUniform1i(GPU_U(sProgMesh, "uTiles"), 0);
        MglUniform1i(GPU_U(sProgMesh, "uPal"), 4);
        MglUniform2f(GPU_U(sProgMesh, "uView"), (MGLfloat)w, (MGLfloat)h);
        MglUniform2f(GPU_U(sProgMesh, "uTexSize"), tw, th);
        if (it->pass == 1) {
            MglUniform4f(GPU_U(sProgMesh, "uXf"), sParXf[0], sParXf[1], sParXf[2], sParXf[3]);
        } else {
            MglUniform4f(GPU_U(sProgMesh, "uXf"), 1.f, 1.f, 0.f, 0.f);
        }
        MglUniform4f(GPU_U(sProgMesh, "uFade"), fade[0], fade[1], fade[2], fade[3]);
        MglEnableVertexAttribArray(1);
        MglEnableVertexAttribArray(2);
        MglVertexAttribPointer(0, 2, MGL_SHORT, MGL_FALSE, sizeof(GpuVtx), &sVtx[it->first].x);
        MglVertexAttribPointer(1, 2, MGL_UNSIGNED_SHORT, MGL_FALSE, sizeof(GpuVtx), &sVtx[it->first].u);
        MglVertexAttribPointer(2, 2, MGL_UNSIGNED_BYTE, MGL_FALSE, sizeof(GpuVtx), &sVtx[it->first].palBase);
        MglDrawArrays(MGL_TRIANGLES, 0, it->count);
        MglDisableVertexAttribArray(1);
        MglDisableVertexAttribArray(2);
    }
}

/*
 * One layer over what is drawn so far, as the GBA combines them. layerBit: its bit in the window masks
 * (0-3 backgrounds, 4 sprites, -1 always shown). first / second: whether it is a first / second blend target.
 * semi: semi-transparent sprites (always blend over a second target). ownAlpha: its pixels carry their own alpha.
 */
static void GpuLayer(const GpuSegState *S, int layerBit, bool first, bool second, bool semi, bool ownAlpha, const GpuDrawCtx *c)
{
    static const float noFade[4] = { 0.f, 0.f, 0.f, 0.f };
    float fadeOn[4] = { (S->bm == 2) ? 1.f : 0.f, (S->bm == 2) ? 1.f : 0.f, (S->bm == 2) ? 1.f : 0.f, (float)S->evy / 16.f };
    bool canFade = first && S->bm >= 2;
    bool wantAlpha = (semi && S->semiOk) || (first && S->bm == 1 && layerBit >= 0);
    bool wantAlphaPass;
    int own = second ? 1 : 0;
    bool en[4] = { true, false, false, false }, fx[4] = { true, true, true, true };
    bool perRegion = false;
    bool taken = (c->kind == GPU_DRAW_SPRITES);
    /* sprites that blend, with the "under" picture at hand: one plain pass, the shader blends where effects are on */
    bool under = taken && wantAlpha && c->under != 0;
    MGLuint takenBit = taken ? GPU_ST_TAKEN : 0u;
    int nReg = 1;

    if (S->winOn) {
        bool same = true, firstSeen = false, fx0 = true;
        nReg = 4;
        for (int r = 0; r < 4; r++) {
            en[r] = S->regOn[r] && (layerBit < 0 || (S->regMask[r] & (1 << layerBit)) != 0);
            fx[r] = (S->regMask[r] & 0x20) != 0;
            if (S->regOn[r]) {
                if (!en[r]) {
                    same = false;
                } else if (!firstSeen) {
                    firstSeen = true;
                    fx0 = fx[r];
                } else if (fx[r] != fx0) {
                    same = false;
                }
            }
        }
        if (same) {
            /* shown the same way in every region: no region test needed */
            nReg = 1;
            en[0] = firstSeen;
            fx[0] = fx0;
        } else {
            perRegion = true;
        }
    }

    wantAlphaPass = wantAlpha && !under;
    sMglUnderTex = c->under;
    sMglUnderEva = S->eva;
    sMglUnderEvb = S->evb;
    for (int r = 0; r < nReg; r++) {
        MGLuint regRef = perRegion ? (MGLuint)(r << 1) : 0u;
        MGLuint regMask = perRegion ? GPU_ST_REGION : 0u;
        const float *plainFade = (fx[r] && canFade) ? fadeOn : noFade;
        if (!en[r]) {
            continue;
        }
        MglStencilMask(GPU_ST_FLAG);
        if (fx[r] && wantAlphaPass) {
            /* over a second target: blend; over anything else: plain. The order keeps a pass from seeing the other's flag. */
            for (int n = 0; n < 2; n++) {
                int f = (n == 0) ? own : (1 - own);
                MglStencilFunc(MGL_EQUAL, (MGLint)(regRef | (MGLuint)f), regMask | GPU_ST_FLAG | takenBit);
                if (taken) {
                    MglStencilMask((own == f) ? GPU_ST_TAKEN : (GPU_ST_FLAG | GPU_ST_TAKEN));
                    MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_INVERT);
                } else {
                    MglStencilOp(MGL_KEEP, MGL_KEEP, (own == f) ? MGL_KEEP : MGL_INVERT);
                }
                if (f == 1) {
                    MglEnable(MGL_BLEND);
                    MglBlendColor((float)S->eva / 16.f, (float)S->eva / 16.f, (float)S->eva / 16.f, (float)S->evb / 16.f);
                    MglBlendFunc(MGL_CONSTANT_COLOR, MGL_CONSTANT_ALPHA);
                    GpuEmit(c, noFade);
                } else {
                    if (ownAlpha) {
                        MglEnable(MGL_BLEND);
                        MglBlendFuncSeparate(MGL_SRC_ALPHA, MGL_ONE_MINUS_SRC_ALPHA, MGL_ONE, MGL_ONE);
                    } else {
                        MglDisable(MGL_BLEND);
                    }
                    GpuEmit(c, plainFade);
                }
            }
        } else if (taken && perRegion) {
            /* the flag under the pixel is not known: once for each value, so that INVERT can set it */
            if (ownAlpha) {
                MglEnable(MGL_BLEND);
                MglBlendFuncSeparate(MGL_SRC_ALPHA, MGL_ONE_MINUS_SRC_ALPHA, MGL_ONE, MGL_ONE);
            } else {
                MglDisable(MGL_BLEND);
            }
            for (int n = 0; n < 2; n++) {
                int f = (n == 0) ? own : (1 - own);
                MglStencilFunc(MGL_EQUAL, (MGLint)(regRef | (MGLuint)f), GPU_ST_REGION | GPU_ST_FLAG | GPU_ST_TAKEN);
                MglStencilMask((own == f) ? GPU_ST_TAKEN : (GPU_ST_FLAG | GPU_ST_TAKEN));
                MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_INVERT);
                sMglUnder = under && fx[r];
                GpuEmit(c, sMglUnder ? noFade : plainFade);
                sMglUnder = false;
            }
        } else {
            if (taken) {
                /* passes where the taken bit is clear, and sets it with the flag */
                MglStencilFunc(MGL_GREATER, (MGLint)(GPU_ST_TAKEN | (MGLuint)own), GPU_ST_TAKEN);
                MglStencilMask(GPU_ST_FLAG | GPU_ST_TAKEN);
            } else if (perRegion) {
                MglStencilFunc(MGL_EQUAL, (MGLint)(regRef | (MGLuint)own), GPU_ST_REGION);
            } else {
                MglStencilFunc(MGL_ALWAYS, own, 0);
            }
            MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_REPLACE);
            if (ownAlpha) {
                MglEnable(MGL_BLEND);
                MglBlendFuncSeparate(MGL_SRC_ALPHA, MGL_ONE_MINUS_SRC_ALPHA, MGL_ONE, MGL_ONE);
            } else {
                MglDisable(MGL_BLEND);
            }
            sMglUnder = under && fx[r];
            GpuEmit(c, sMglUnder ? noFade : plainFade);
            sMglUnder = false;
        }
    }
}

/* The window regions of the frame into the stencil buffer: WIN1 and WIN0 rectangles per line, then OBJ-window sprites. */
static void GpuDrawWindows(int w, int h)
{
    const GpuPass *ps = &sPass[0];
    bool anyObjWin = false;
    int first[2], count[2];
    sVtxN = 0;
    MglInvalidateVtx();
    for (int win = 1; win >= 0; win--) {
        first[win] = sVtxN;
        for (int y = 0; y < h;) {
            const u8 *d = ps->line[y];
            int l, r, ye = y + 1;
            if (!d[12 + win]) {
                y++;
                continue;
            }
            l = d[8 + win * 2] | (d[20 + win * 2] << 8);
            r = d[9 + win * 2] | (d[21 + win * 2] << 8);
            while (ye < h && ps->line[ye][12 + win] && (ps->line[ye][8 + win * 2] | (ps->line[ye][20 + win * 2] << 8)) == l
                   && (ps->line[ye][9 + win * 2] | (ps->line[ye][21 + win * 2] << 8)) == r) {
                ye++;
            }
            l = MIN(l, w);
            if (l > r) {
                GpuQuad(l, y, w, ye, 0, 0, 0, 0, 0, 0);
                GpuQuad(0, y, MIN(r, w), ye, 0, 0, 0, 0, 0, 0);
            } else {
                GpuQuad(l, y, MIN(r, w), ye, 0, 0, 0, 0, 0, 0);
            }
            y = ye;
        }
        count[win] = sVtxN - first[win];
    }
    for (int k = 0; k < sGsegN; k++) {
        if (sGseg[k].regOn[3]) {
            anyObjWin = true;
        }
    }
    MglColorMask(MGL_FALSE, MGL_FALSE, MGL_FALSE, MGL_FALSE);
    MglDisable(MGL_BLEND);
    MglDisable(MGL_SCISSOR_TEST);
    MglStencilMask(GPU_ST_REGION);
    MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_REPLACE);
    MglUseProgram(sProgSolid);
    MglUniform2f(GPU_U(sProgSolid, "uView"), (MGLfloat)w, (MGLfloat)h);
    MglUniform4f(GPU_U(sProgSolid, "uColor"), 0.f, 0.f, 0.f, 0.f);
    MglUniform4f(GPU_U(sProgSolid, "uFade"), 0.f, 0.f, 0.f, 0.f);
    for (int win = 1; win >= 0; win--) {
        if (count[win] > 0) {
            MglStencilFunc(MGL_ALWAYS, (win == 0) ? (1 << 1) : (2 << 1), 0);
            MglVertexAttribPointer(0, 2, MGL_SHORT, MGL_FALSE, sizeof(GpuVtx), &sVtx[first[win]].x);
            MglDrawArrays(MGL_TRIANGLES, 0, count[win]);
        }
    }
    if (anyObjWin) {
        static const float noFade[4] = { 0.f, 0.f, 0.f, 0.f };
        /* outside both windows (region 0) becomes the OBJ window (region 3) where an OBJ-window sprite has a pixel */
        MglStencilFunc(MGL_EQUAL, 0, GPU_ST_REGION);
        MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_INVERT);
        GpuSpriteSetup(w, h, h);
        MglUniform4f(sSprLoc.fadeC, noFade[0], noFade[1], noFade[2], noFade[3]);
        for (int i = OAM_ENTRY_COUNT - 1; i >= 0; i--) {
            const Picture *pic;
            if (((OamData *)OAM)[i].split.objMode == 2 && GpuSpriteUsable(i, &pic)) {
                GpuDrawSprite(i, GPU_SPR_OBJWIN, 0, w, h);
            }
        }
    }
    MglColorMask(MGL_TRUE, MGL_TRUE, MGL_TRUE, MGL_TRUE);
}

static bool GpuDrawHudSprites(MGLuint hudTex, int hw, int hh)
{
    static const float noFade[4] = { 0.f, 0.f, 0.f, 0.f };
    bool any = false;
    if (!VideoConfig_IsHudOverlayActive() || (REG_DISPCNT & (DISPCNT_FORCED_BLANK)) || !(REG_DISPCNT & DISPCNT_OBJ_ON)) {
        return false;
    }
    for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
        if (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD) {
            any = true;
            break;
        }
    }
    if (!any) {
        return false;
    }
    unsigned bm = EffectiveBlendMode();
    bool fade = ((bm == 2 || bm == 3) && (REG_BLDCNT & BLDCNT_TGT1_OBJ));
    MglBeginPass(hudTex, hw, hh, 0.f, 0.f, 0.f, 0.f);
    MglDisable(MGL_SCISSOR_TEST);
    MglDisable(MGL_STENCIL_TEST);
    MglDisable(MGL_BLEND);
    GpuSpriteSetup(hw, hh, hh);
    MglUniform4f(sSprLoc.fadeC, noFade[0], noFade[1], noFade[2], noFade[3]);
    MglUniform1f(sSprLoc.hud, 1.0f);
    MglUniform1f(sSprLoc.fade, fade ? (MGLfloat)bm : 0.0f);
    MglUniform1f(sSprLoc.evy, (MGLfloat)MIN((int)(REG_BLDY & 0x1F), 16));
    for (int pr = 3; pr >= 0; pr--) {
        for (int i = OAM_ENTRY_COUNT - 1; i >= 0; i--) {
            const Picture *pic;
            OamData *oam = &((OamData *)OAM)[i];
            if (!(gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD) || oam->split.priority != pr || oam->split.objMode == 2) {
                continue;
            }
            if (!GpuSpriteUsable(i, &pic)) {
                continue;
            }
            GpuDrawSprite(i, GPU_SPR_HUD, 0, hw, hh);
        }
    }
    return true;
}

/* The stage's own drawing (on_draw_bg) over the parallax background, under the world. */
static void GpuDrawBgHook(void)
{
    static const MGLfloat tri[6] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
    size_t n = (size_t)sGpuBgW * (size_t)sGpuBgH;
    bool any = false;
    float ox = 0.f, oy = 0.f, sx = 1.f, sy = 1.f;
    memset(sBgHookImage, 0, n * sizeof(uint16_t));
    ModStageFx_OnDrawBg(sBgHookImage, sGpuBgW, sGpuBgH);
    for (size_t k = 0; k < n; k++) {
        if (sBgHookImage[k] & 0x8000u) {
            sBgHookRgba[k] = Bgr555ToAbgr8888(sBgHookImage[k] & 0x7FFF, 255);
            any = true;
        } else {
            sBgHookRgba[k] = 0;
        }
    }
    if (!any) {
        return;
    }
    if (!sBgNativeMode) {
        int bx = 0, by = 0, bw = sGpuBgW, bh = sGpuBgH;
        VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
        ox = (float)bx / (float)sGpuBgW;
        oy = (float)by / (float)sGpuBgH;
        sx = (float)bw / (float)sGpuBgW;
        sy = (float)bh / (float)sGpuBgH;
    }
    GpuBindUnit(0, sTexHookOverlay);
    MglTexImage2D(MGL_TEXTURE_2D, 0, MGL_RGBA, sGpuBgW, sGpuBgH, 0, MGL_RGBA, MGL_UNSIGNED_BYTE, sBgHookRgba);
    MglUseProgram(sProgCopy);
    MglUniform1i(GPU_U(sProgCopy, "uTex"), 0);
    MglUniform4f(GPU_U(sProgCopy, "uUvRect"), ox, oy, sx, sy);
    MglDisable(MGL_STENCIL_TEST);
    MglDisable(MGL_SCISSOR_TEST);
    MglEnable(MGL_BLEND);
    MglBlendFuncSeparate(MGL_SRC_ALPHA, MGL_ONE_MINUS_SRC_ALPHA, MGL_ONE, MGL_ONE);
    MglVertexAttribPointer(0, 2, MGL_FLOAT, MGL_FALSE, 0, tri);
    MglDrawArrays(MGL_TRIANGLES, 0, 3);
    MglEnable(MGL_STENCIL_TEST);
}

/*
 * The picture a blending sprite of priority p mixes with: the backdrop and the backgrounds of that priority and
 * below, drawn without the windows and without sprites. A sprite that blends takes its second target from the
 * background under it even where a window hides that background, and never from another sprite; with this picture
 * the sprite shader does the same. Only without a parallax background (menus and cutscenes), and only when all of
 * those layers are second targets; otherwise the sprites blend with what is on screen under them.
 */
static MGLuint sUnderTex[4];
static int sUnderW, sUnderH;

static u8 GpuUnderNeeded(void)
{
    u8 need = 0;
    bool separateHud = VideoConfig_IsHudOverlayActive();
    if (sGpuParBg) {
        return 0;
    }
    for (int i = 0; i < OAM_ENTRY_COUNT; i++) {
        const Picture *pic;
        OamData *oam = &((OamData *)OAM)[i];
        if ((separateHud && (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD)) || oam->split.objMode == 2 || !GpuSpriteUsable(i, &pic)) {
            continue;
        }
        for (int k = 0; k < sGsegN; k++) {
            const GpuSegState *S = &sGseg[k];
            if ((S->dispcnt & DISPCNT_OBJ_ON) && ((oam->split.objMode == 1 && S->semiOk) || ((S->bldcnt & 0x10) && S->bm == 1))) {
                need |= (u8)(1 << oam->split.priority);
            }
        }
    }
    for (int p = 0; p < 4; p++) {
        for (int k = 0; k < sGsegN && (need & (1 << p)); k++) {
            const GpuSegState *S = &sGseg[k];
            if (!(S->bldcnt & 0x2000)) {
                need &= (u8)~(1 << p);
            }
            for (int b = 0; b < 4; b++) {
                if ((S->dispcnt & (0x100 << b)) && S->prio[b] > p && !(S->bldcnt & (0x100 << b))) {
                    need &= (u8)~(1 << p);
                }
            }
        }
    }
    return need;
}

static bool GpuDrawUnder(int p, int w, int h)
{
    static const float noFade[4] = { 0.f, 0.f, 0.f, 0.f };
    if (sUnderW != w || sUnderH != h) {
        MglDeleteTextures(4, sUnderTex);
        memset(sUnderTex, 0, sizeof(sUnderTex));
        sUnderW = w;
        sUnderH = h;
    }
    if (sUnderTex[p] == 0) {
        sUnderTex[p] = MglNewTarget(w, h);
        if (sUnderTex[p] == 0) {
            return false;
        }
    }
    MglBeginPass(sUnderTex[p], w, h, 0.f, 0.f, 0.f, 0.f);
    MglDisable(MGL_STENCIL_TEST);
    MglDisable(MGL_BLEND);
    MglEnable(MGL_SCISSOR_TEST);
    MglColorMask(MGL_TRUE, MGL_TRUE, MGL_TRUE, MGL_TRUE);
    for (int k = 0; k < sGsegN; k++) {
        const GpuSegState *S = &sGseg[k];
        GpuDrawCtx c;
        memset(&c, 0, sizeof(c));
        for (int ya = S->y0; ya < S->y1;) {
            int yb = ya + 1;
            u8 row = sPass[0].line[ya][7];
            u32 rgba;
            while (yb < S->y1 && sPass[0].line[yb][7] == row) {
                yb++;
            }
            rgba = sPalRgba[MIN((int)row, GPU_PAL_ROWS - 1)][0];
            c.kind = GPU_DRAW_BACKDROP;
            c.gy0 = ya;
            c.gy1 = yb;
            c.color[0] = (float)(rgba & 0xFF) / 255.f;
            c.color[1] = (float)((rgba >> 8) & 0xFF) / 255.f;
            c.color[2] = (float)((rgba >> 16) & 0xFF) / 255.f;
            MglScissor(0, ya, w, yb - ya);
            GpuEmit(&c, noFade);
            ya = yb;
        }
        c.kind = GPU_DRAW_BG;
        c.pass = 0;
        c.gy0 = S->y0;
        c.gy1 = S->y1;
        MglScissor(0, S->y0, w, S->y1 - S->y0);
        for (int pr = 3; pr >= p; pr--) {
            for (int b = 3; b >= 0; b--) {
                if (S->prio[b] != pr || !(S->dispcnt & (0x100 << b)) || !(S->bldcnt & (0x100 << b))) {
                    continue;
                }
                c.bg = b;
                GpuEmit(&c, noFade);
            }
        }
    }
    MglDisable(MGL_SCISSOR_TEST);
    return true;
}

/* The whole frame: one pass into the world target, then the HUD sprites into theirs. */
void GpuRenderFrame(void)
{
    static s16 sprList[4][OAM_ENTRY_COUNT];
    int sprN[4] = { 0, 0, 0, 0 };
    int w = (int)DISPLAY_WIDTH, h = (int)DISPLAY_HEIGHT;
    MGLuint worldId;
    u8 underMask = 0;
    sGpuHudHasSprites = false;
    if (!sGpuFrame || !GpuGlInit() || !GpuEnsureTargets()) {
        return;
    }
    @autoreleasepool {
        sTargetIdx ^= 1;
        worldId = sTargetId[sTargetIdx];
        MglBeginFrame();
        if (sGpuBlank) {
            MglBeginPass(worldId, w, h, 1.f, 1.f, 1.f, 1.f);
        } else {
            MglBeginPass(worldId, w, h, 0.f, 0.f, 0.f, 1.f);
            GpuUploadTiles();
            GpuUploadPalette();
            sLineUploaded[0] = sLineUploaded[1] = false;
            sVramUploaded = false;

            GpuBuildSegStates();
            underMask = GpuUnderNeeded();
            if (underMask != 0) {
                /* the layers' geometry is needed for these pictures already (it is built again below) */
                sVtxN = 0;
                MglInvalidateVtx();
                sItemN = 0;
                for (int b = 0; b < 4; b++) {
                    GpuBuildLayer(0, b);
                }
                for (int p = 0; p < 4; p++) {
                    if ((underMask & (1 << p)) && !GpuDrawUnder(p, w, h)) {
                        underMask &= (u8)~(1 << p);
                    }
                }
                MglBeginPass(worldId, w, h, 0.f, 0.f, 0.f, 1.f);
            }
            MglEnable(MGL_STENCIL_TEST);
            GpuDrawWindows(w, h);

    /* geometry of every layer (the window quads above are no longer needed) */
    sVtxN = 0;
    MglInvalidateVtx();
    sItemN = 0;
    if (sGpuParBg && sGpuBgW > 0 && sGpuBgH > 0) {
        if (sBgNativeMode) {
            sParXf[0] = sParXf[1] = 1.f;
            sParXf[2] = sParXf[3] = 0.f;
        } else {
            int bx = 0, by = 0, bw = sGpuBgW, bh = sGpuBgH;
            VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
            bw = MAX(bw, 1);
            bh = MAX(bh, 1);
            sParXf[0] = (float)w / (float)bw;
            sParXf[1] = (float)h / (float)bh;
            sParXf[2] = -(float)bx * sParXf[0];
            sParXf[3] = -(float)by * sParXf[1];
            if (headless) {
                /* a headless run's frames are compared with the software renderer's, whose stretched background
                 * takes texel floor(x * bw / w): the same here, instead of the texel under the pixel's centre */
                sParXf[2] += 0.5f - 1.f / 64.f;
                sParXf[3] += 0.5f - 1.f / 64.f;
            }
        }
        for (int b = 0; b < 4; b++) {
            if (sGpuParMask & (1 << b)) {
                GpuBuildLayer(1, b);
            }
        }
    }
    for (int b = 0; b < 4; b++) {
        if (!(sGpuParBg && (sGpuParMask & (1 << b)))) {
            GpuBuildLayer(0, b);
        }
    }
    {
        bool separateHud = VideoConfig_IsHudOverlayActive();
        for (int i = 0; i < OAM_ENTRY_COUNT; i++) { /* front to back: see GPU_ST_TAKEN */
            const Picture *pic;
            OamData *oam = &((OamData *)OAM)[i];
            if ((separateHud && (gOamHwExtFlags[i] & OAM_EXT_FLAG_IS_HUD)) || oam->split.objMode == 2 || !GpuSpriteUsable(i, &pic)) {
                continue;
            }
            sprList[oam->split.priority][sprN[oam->split.priority]++] = (s16)i;
        }
    }

    MglEnable(MGL_SCISSOR_TEST);
    /* the backdrop and the parallax background, under everything */
    for (int k = 0; k < sGsegN; k++) {
        const GpuSegState *S = &sGseg[k];
        GpuDrawCtx c;
        memset(&c, 0, sizeof(c));
        for (int ya = S->y0; ya < S->y1;) {
            int yb = ya + 1;
            u8 row = sPass[0].line[ya][7];
            u32 rgba;
            while (yb < S->y1 && sPass[0].line[yb][7] == row) {
                yb++;
            }
            rgba = sPalRgba[MIN((int)row, GPU_PAL_ROWS - 1)][0];
            c.kind = GPU_DRAW_BACKDROP;
            c.gy0 = ya;
            c.gy1 = yb;
            c.color[0] = (float)(rgba & 0xFF) / 255.f;
            c.color[1] = (float)((rgba >> 8) & 0xFF) / 255.f;
            c.color[2] = (float)((rgba >> 16) & 0xFF) / 255.f;
            MglScissor(0, ya, w, yb - ya);
            GpuLayer(S, -1, (S->bldcnt & 0x20) != 0, (S->bldcnt & 0x2000) != 0, false, false, &c);
            ya = yb;
        }
        if (!sGpuParBg) {
            continue;
        }
        MglScissor(0, S->y0, w, S->y1 - S->y0);
        c.kind = GPU_DRAW_BG;
        c.pass = 1;
        c.gy0 = S->y0;
        c.gy1 = S->y1;
        for (int pr = 3; pr >= 0; pr--) {
            for (int b = 3; b >= 0; b--) {
                if (!(sGpuParMask & (1 << b)) || S->prio[b] != pr || !(S->dispcnt & (0x100 << b))) {
                    continue;
                }
                c.bg = b;
                GpuLayer(S, b, (S->bldcnt & (1 << b)) != 0, (S->bldcnt & (0x100 << b)) != 0, false, false, &c);
            }
        }
    }
    if (sGpuParBg && sGpuBgW > 0 && sGpuBgH > 0 && ModStageFx_HasDrawBg()) {
        GpuDrawBgHook();
        MglEnable(MGL_SCISSOR_TEST);
    }
    /* the world: backgrounds and sprites by priority */
    for (int k = 0; k < sGsegN; k++) {
        const GpuSegState *S = &sGseg[k];
        GpuDrawCtx c;
        memset(&c, 0, sizeof(c));
        c.gy0 = S->y0;
        c.gy1 = S->y1;
        MglScissor(0, S->y0, w, S->y1 - S->y0);
        for (int pr = 3; pr >= 0; pr--) {
            for (int b = 3; b >= 0; b--) {
                if ((sGpuParBg && (sGpuParMask & (1 << b))) || S->prio[b] != pr || !(S->dispcnt & (0x100 << b))) {
                    continue;
                }
                c.kind = GPU_DRAW_BG;
                c.pass = 0;
                c.bg = b;
                GpuLayer(S, b, (S->bldcnt & (1 << b)) != 0, (S->bldcnt & (0x100 << b)) != 0, false, false, &c);
            }
            if (!(S->dispcnt & DISPCNT_OBJ_ON)) {
                continue;
            }
            /* sprites of this priority, in runs of plain / semi-transparent ones so their order is kept */
            for (int a = 0; a < sprN[pr];) {
                int e = a + 1;
                bool semi = ((OamData *)OAM)[sprList[pr][a]].split.objMode == 1;
                while (e < sprN[pr] && (((OamData *)OAM)[sprList[pr][e]].split.objMode == 1) == semi) {
                    e++;
                }
                c.kind = GPU_DRAW_SPRITES;
                c.spr = &sprList[pr][a];
                c.sprN = e - a;
                c.under = (underMask & (1 << pr)) ? sUnderTex[pr] : 0;
                GpuLayer(S, 4, (S->bldcnt & 0x10) != 0, (S->bldcnt & 0x1000) != 0, semi, true, &c);
                a = e;
            }
            if (sprN[pr] > 0) {
                /* the taken bits of this priority's sprites are cleared for the next one */
                MGLfloat quad[12] = { 0.f, (MGLfloat)S->y0, (MGLfloat)w, (MGLfloat)S->y0, 0.f, (MGLfloat)S->y1,
                                     0.f, (MGLfloat)S->y1, (MGLfloat)w, (MGLfloat)S->y0, (MGLfloat)w, (MGLfloat)S->y1 };
                MglColorMask(MGL_FALSE, MGL_FALSE, MGL_FALSE, MGL_FALSE);
                MglDisable(MGL_BLEND);
                MglStencilMask(GPU_ST_TAKEN);
                MglStencilFunc(MGL_ALWAYS, 0, 0);
                MglStencilOp(MGL_KEEP, MGL_KEEP, MGL_REPLACE);
                MglUseProgram(sProgSolid);
                MglUniform2f(GPU_U(sProgSolid, "uView"), (MGLfloat)w, (MGLfloat)h);
                MglUniform4f(GPU_U(sProgSolid, "uColor"), 0.f, 0.f, 0.f, 0.f);
                MglUniform4f(GPU_U(sProgSolid, "uFade"), 0.f, 0.f, 0.f, 0.f);
                MglVertexAttribPointer(0, 2, MGL_FLOAT, MGL_FALSE, 0, quad);
                MglDrawArrays(MGL_TRIANGLES, 0, 6);
                MglColorMask(MGL_TRUE, MGL_TRUE, MGL_TRUE, MGL_TRUE);
            }
        }
    }
    MglDisable(MGL_SCISSOR_TEST);
    MglDisable(MGL_STENCIL_TEST);
    MglDisable(MGL_BLEND);
        }
        sGpuTarget = worldId;
        sGpuHudHasSprites = GpuDrawHudSprites(sHudTarget, gBaseDisplayWidth, gBaseDisplayHeight);
        if (sGpuTexCount > GPU_TEX_CACHE_SOFT_MAX) {
            GpuEvictTextures();
        }
        MglEndFrame();
    }
    sGpuFrameNo++;
}

/* ------------------------------------------------------------------------------------------ */
/* what sdl2.c reaches */

static bool GpuVtxRange(const void *p, const void **base, size_t *bytes)
{
    const uint8_t *q = (const uint8_t *)p;
    if (q < (const uint8_t *)sVtx || q >= (const uint8_t *)(sVtx + GPU_MAX_VTX)) {
        return false;
    }
    *base = sVtx;
    *bytes = (size_t)sVtxN * sizeof(GpuVtx);
    return true;
}

void GpuSetBlank(void) { sGpuBlank = true; }

/* The HUD sprites of the newest frame (ABGR8888, alpha 0 where there is none); false when it has none. */
bool GpuReadbackHud(uint32_t *out, int w, int h)
{
    id<MTLTexture> t = sMglTex[sHudTarget];
    if (!sGpuHudHasSprites || sHudTarget == 0 || t == nil || (int)t.width != w || (int)t.height != h) {
        return false;
    }
    [t getBytes:out bytesPerRow:(NSUInteger)w * 4 fromRegion:MTLRegionMake2D(0, 0, (NSUInteger)w, (NSUInteger)h) mipmapLevel:0];
    return true;
}

/* The newest world frame, as ABGR8888 rows (headless runs that dump or inspect frames). */
bool GpuReadbackWorld(uint32_t *out, int w, int h)
{
    id<MTLTexture> t = sMglTex[sGpuTarget];
    if (sGpuTarget == 0 || t == nil || (int)t.width != w || (int)t.height != h) {
        return false;
    }
    [t getBytes:out bytesPerRow:(NSUInteger)w * 4 fromRegion:MTLRegionMake2D(0, 0, (NSUInteger)w, (NSUInteger)h) mipmapLevel:0];
    return true;
}
bool GpuHudHasSprites(void) { return sGpuHudHasSprites; }
uint16_t *GpuUiOverlay(void) { return sUiOverlay555; }

/* One of our textures into SDL's frame, over a rectangle of its logical screen (NULL: all of it). */
static void GpuPresentTex(MGLuint tex, const SDL_Rect *dst, bool blend)
{
    static const float tri[6] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
    static const float uv[MGL_UNIFORMS * 4] = { 0.f, 0.f, 1.f, 1.f };
    if (!sGlReady || tex == 0 || sMglTex[tex] == nil) {
        return;
    }
    @autoreleasepool {
        id<MTLRenderCommandEncoder> enc = (__bridge id<MTLRenderCommandEncoder>)SDL_RenderGetMetalCommandEncoder(sdlRenderer);
        int lw = 0, lh = 0, ww = 0, wh = 0, ow = 0, oh = 0, ax = 0, ay = 0, bx = 0, by = 0;
        SDL_Rect r;
        if (enc == nil) {
            return;
        }
        if (sMglPresentPipe[blend ? 1 : 0] == nil) {
            MTLRenderPipelineDescriptor *d = [[MTLRenderPipelineDescriptor alloc] init];
            NSError *err = nil;
            d.vertexFunction = [sMtlLib newFunctionWithName:@"vsCopy"];
            d.fragmentFunction = [sMtlLib newFunctionWithName:@"fsPresent"];
            d.vertexDescriptor = MglVertexLayout(0);
            d.colorAttachments[0].pixelFormat = sMglPresentFormat;
            if (blend) {
                d.colorAttachments[0].blendingEnabled = YES;
                d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
                d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
                d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
                d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            }
            sMglPresentPipe[blend ? 1 : 0] = [sMtlDev newRenderPipelineStateWithDescriptor:d error:&err];
            if (sMglPresentPipe[blend ? 1 : 0] == nil) {
                SDL_Log("[GPU] present pipeline failed: %s", err ? err.localizedDescription.UTF8String : "?");
                return;
            }
        }
        SDL_RenderGetLogicalSize(sdlRenderer, &lw, &lh);
        SDL_GetWindowSize(sdlWindow, &ww, &wh);
        SDL_GetRendererOutputSize(sdlRenderer, &ow, &oh);
        if (ww <= 0 || wh <= 0 || ow <= 0 || oh <= 0) {
            return;
        }
        if (lw <= 0 || lh <= 0) {
            lw = ww;
            lh = wh;
        }
        r = (dst != NULL) ? *dst : (SDL_Rect) { 0, 0, lw, lh };
        SDL_RenderLogicalToWindow(sdlRenderer, (float)r.x, (float)r.y, &ax, &ay);
        SDL_RenderLogicalToWindow(sdlRenderer, (float)(r.x + r.w), (float)(r.y + r.h), &bx, &by);
        double x0 = (double)ax * ow / ww, y0 = (double)ay * oh / wh, x1 = (double)bx * ow / ww, y1 = (double)by * oh / wh;
        int cx0 = MAX((int)x0, 0), cy0 = MAX((int)y0, 0), cx1 = MIN((int)x1, ow), cy1 = MIN((int)y1, oh);
        if (cx1 <= cx0 || cy1 <= cy0) {
            return;
        }
        [enc setRenderPipelineState:sMglPresentPipe[blend ? 1 : 0]];
        [enc setViewport:(MTLViewport) { x0, y0, x1 - x0, y1 - y0, 0.0, 1.0 }];
        [enc setScissorRect:(MTLScissorRect) { (NSUInteger)cx0, (NSUInteger)cy0, (NSUInteger)(cx1 - cx0), (NSUInteger)(cy1 - cy0) }];
        [enc setFragmentTexture:sMglTex[tex] atIndex:0];
        [enc setFragmentSamplerState:sMtlSampler atIndex:0];
        [enc setVertexBytes:tri length:sizeof(tri) atIndex:0];
        [enc setVertexBytes:uv length:sizeof(uv) atIndex:1];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
}

void GpuPresentWorld(const SDL_Rect *dst) { GpuPresentTex(sGpuTarget, dst, false); }

void GpuPresentHud(void)
{
    if (sGpuHudHasSprites) {
        GpuPresentTex(sHudTarget, NULL, true);
    }
}
