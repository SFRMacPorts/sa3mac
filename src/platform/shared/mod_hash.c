#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_hash.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"

/* ---------- Pure C99 SHA-256 (FIPS 180-4) ---------- */

static const u32 kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static u32 RotR32(u32 x, unsigned n)
{
    return (x >> n) | (x << (32u - n));
}

static void Sha256Transform(ModSha256Ctx *ctx, const u8 block[64])
{
    u32 w[64];
    u32 a, b, c, d, e, f, g, h;

    for (unsigned i = 0; i < 16; i++) {
        w[i] = ((u32)block[i * 4 + 0] << 24)
             | ((u32)block[i * 4 + 1] << 16)
             | ((u32)block[i * 4 + 2] << 8)
             | ((u32)block[i * 4 + 3]);
    }
    for (unsigned i = 16; i < 64; i++) {
        u32 s0 = RotR32(w[i - 15], 7) ^ RotR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = RotR32(w[i - 2], 17) ^ RotR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];
    e = ctx->state[4];
    f = ctx->state[5];
    g = ctx->state[6];
    h = ctx->state[7];

    for (unsigned i = 0; i < 64; i++) {
        u32 S1 = RotR32(e, 6) ^ RotR32(e, 11) ^ RotR32(e, 25);
        u32 ch = (e & f) ^ ((~e) & g);
        u32 temp1 = h + S1 + ch + kSha256K[i] + w[i];
        u32 S0 = RotR32(a, 2) ^ RotR32(a, 13) ^ RotR32(a, 22);
        u32 maj = (a & b) ^ (a & c) ^ (b & c);
        u32 temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

void ModHash_Sha256Init(ModSha256Ctx *ctx)
{
    ctx->state[0] = 0x6a09e667u;
    ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u;
    ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu;
    ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu;
    ctx->state[7] = 0x5be0cd19u;
    ctx->bitLen = 0;
    ctx->bufLen = 0;
}

void ModHash_Sha256Update(ModSha256Ctx *ctx, const void *data, size_t len)
{
    const u8 *p = (const u8 *)data;
    if (p == NULL || len == 0) {
        return;
    }
    ctx->bitLen += (u64)len * 8u;
    if (ctx->bufLen > 0) {
        size_t need = 64u - ctx->bufLen;
        if (len < need) {
            memcpy(ctx->buf + ctx->bufLen, p, len);
            ctx->bufLen += (u32)len;
            return;
        }
        memcpy(ctx->buf + ctx->bufLen, p, need);
        Sha256Transform(ctx, ctx->buf);
        p += need;
        len -= need;
        ctx->bufLen = 0;
    }
    while (len >= 64u) {
        Sha256Transform(ctx, p);
        p += 64u;
        len -= 64u;
    }
    if (len > 0) {
        memcpy(ctx->buf, p, len);
        ctx->bufLen = (u32)len;
    }
}

void ModHash_Sha256Final(ModSha256Ctx *ctx, u8 outDigest[MOD_HASH_SHA256_BYTES])
{
    u32 i = ctx->bufLen;
    ctx->buf[i++] = 0x80u;
    if (i > 56u) {
        memset(ctx->buf + i, 0, 64u - i);
        Sha256Transform(ctx, ctx->buf);
        i = 0;
    }
    memset(ctx->buf + i, 0, 56u - i);
    for (unsigned b = 0; b < 8; b++) {
        ctx->buf[56u + b] = (u8)(ctx->bitLen >> (56u - b * 8u));
    }
    Sha256Transform(ctx, ctx->buf);
    for (unsigned s = 0; s < 8; s++) {
        outDigest[s * 4 + 0] = (u8)(ctx->state[s] >> 24);
        outDigest[s * 4 + 1] = (u8)(ctx->state[s] >> 16);
        outDigest[s * 4 + 2] = (u8)(ctx->state[s] >> 8);
        outDigest[s * 4 + 3] = (u8)(ctx->state[s]);
    }
}

void ModHash_Sha256Hex(const u8 digest[MOD_HASH_SHA256_BYTES], char outHex[MOD_HASH_SHA256_HEX_SIZE])
{
    static const char kHex[] = "0123456789abcdef";
    for (unsigned i = 0; i < MOD_HASH_SHA256_BYTES; i++) {
        outHex[i * 2 + 0] = kHex[digest[i] >> 4];
        outHex[i * 2 + 1] = kHex[digest[i] & 0x0Fu];
    }
    outHex[MOD_HASH_SHA256_BYTES * 2] = '\0';
}

void ModHash_Sha256Bytes(const void *data, size_t len, char outHex[MOD_HASH_SHA256_HEX_SIZE])
{
    ModSha256Ctx ctx;
    u8 digest[MOD_HASH_SHA256_BYTES];
    ModHash_Sha256Init(&ctx);
    ModHash_Sha256Update(&ctx, data, len);
    ModHash_Sha256Final(&ctx, digest);
    ModHash_Sha256Hex(digest, outHex);
}

/* ---------- Pure C99 FNV-1a 64-bit ---------- */

u64 ModHash_Fnv64Init(void)
{
    return 14695981039346656037ULL;
}

u64 ModHash_Fnv64Update(u64 h, const void *data, size_t len)
{
    const u8 *p = (const u8 *)data;
    if (p == NULL) {
        return h;
    }
    for (size_t i = 0; i < len; i++) {
        h ^= (u64)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

u64 ModHash_Fnv64Bytes(const void *data, size_t len)
{
    return ModHash_Fnv64Update(ModHash_Fnv64Init(), data, len);
}

/* ---------- Canonical directory & file hashing ---------- */

bool32 ModHash_HashFile(const char *filePath, char outHex[MOD_HASH_SHA256_HEX_SIZE])
{
    size_t size = 0;
    u8 *data;
    if (filePath == NULL || filePath[0] == '\0' || outHex == NULL) {
        return FALSE;
    }
    data = ModUtil_ReadFile(filePath, &size);
    if (data == NULL) {
        return FALSE;
    }
    ModHash_Sha256Bytes(data, size, outHex);
    free(data);
    return TRUE;
}

typedef struct {
    char **items;
    size_t count;
    size_t cap;
    bool8 oom;
} PathList;

static void PathList_Free(PathList *list)
{
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool32 PathList_Push(PathList *list, const char *s)
{
    char *copy;
    if (list->count == list->cap) {
        size_t cap = list->cap ? list->cap * 2u : 32u;
        char **grown = (char **)realloc(list->items, cap * sizeof(char *));
        if (grown == NULL) {
            list->oom = TRUE;
            return FALSE;
        }
        list->items = grown;
        list->cap = cap;
    }
    copy = (char *)malloc(strlen(s) + 1u);
    if (copy == NULL) {
        list->oom = TRUE;
        return FALSE;
    }
    strcpy(copy, s);
    list->items[list->count++] = copy;
    return TRUE;
}

static bool32 ShouldSkipEntry(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return TRUE;
    }
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return TRUE;
    }
    if (strcmp(name, ".DS_Store") == 0 || strcmp(name, "__MACOSX") == 0 || strcmp(name, "__pycache__") == 0) {
        return TRUE;
    }
    return FALSE;
}

typedef struct {
    const char *rootDir;
    const char *relPrefix;
    PathList *files;
} WalkState;

static void WalkDir(const char *rootDir, const char *relPrefix, PathList *files);

static void WalkCallback(const char *name, bool32 isDir, void *user)
{
    WalkState *st = (WalkState *)user;
    char rel[1024];
    if (st->files->oom || ShouldSkipEntry(name)) {
        return;
    }
    if (st->relPrefix[0] != '\0') {
        if (snprintf(rel, sizeof(rel), "%s/%s", st->relPrefix, name) >= (int)sizeof(rel)) {
            return;
        }
    } else {
        if (snprintf(rel, sizeof(rel), "%s", name) >= (int)sizeof(rel)) {
            return;
        }
    }
    if (isDir) {
        WalkDir(st->rootDir, rel, st->files);
    } else {
        PathList_Push(st->files, rel);
    }
}

static void WalkDir(const char *rootDir, const char *relPrefix, PathList *files)
{
    char fullDir[2048];
    WalkState st;
    if (relPrefix[0] != '\0') {
        if (snprintf(fullDir, sizeof(fullDir), "%s/%s", rootDir, relPrefix) >= (int)sizeof(fullDir)) {
            return;
        }
    } else {
        if (snprintf(fullDir, sizeof(fullDir), "%s", rootDir) >= (int)sizeof(fullDir)) {
            return;
        }
    }
    st.rootDir = rootDir;
    st.relPrefix = relPrefix;
    st.files = files;
    Platform_ListDir(fullDir, WalkCallback, &st);
}

static int CmpStrPtr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

bool32 ModHash_HashDir(const char *dirPath, char outHex[MOD_HASH_SHA256_HEX_SIZE])
{
    PathList files;
    ModSha256Ctx ctx;
    u8 digest[MOD_HASH_SHA256_BYTES];

    if (dirPath == NULL || dirPath[0] == '\0' || outHex == NULL || !Platform_IsRealDir(dirPath)) {
        return FALSE;
    }
    memset(&files, 0, sizeof(files));
    WalkDir(dirPath, "", &files);
    if (files.oom) {
        PathList_Free(&files);
        return FALSE;
    }
    if (files.count > 1u) {
        qsort(files.items, files.count, sizeof(char *), CmpStrPtr);
    }

    ModHash_Sha256Init(&ctx);
    for (size_t i = 0; i < files.count; i++) {
        char fullPath[2048];
        size_t size = 0;
        u8 *data;
        u8 lenBuf[8];
        const char *rel = files.items[i];
        static const u8 kFileTag[2] = { 'F', 0 };

        if (snprintf(fullPath, sizeof(fullPath), "%s/%s", dirPath, rel) >= (int)sizeof(fullPath)) {
            continue;
        }
        data = ModUtil_ReadFile(fullPath, &size);
        if (data == NULL) {
            PathList_Free(&files);
            return FALSE;
        }
        ModHash_Sha256Update(&ctx, kFileTag, sizeof(kFileTag));
        ModHash_Sha256Update(&ctx, rel, strlen(rel) + 1u);
        for (unsigned b = 0; b < 8; b++) {
            lenBuf[b] = (u8)(((u64)size) >> (b * 8u));
        }
        ModHash_Sha256Update(&ctx, lenBuf, sizeof(lenBuf));
        if (size > 0) {
            ModHash_Sha256Update(&ctx, data, size);
        }
        free(data);
    }
    PathList_Free(&files);
    ModHash_Sha256Final(&ctx, digest);
    ModHash_Sha256Hex(digest, outHex);
    return TRUE;
}

/* ---------- Per-mod cache ---------- */

typedef struct {
    char id[128];
    char hex[MOD_HASH_SHA256_HEX_SIZE];
} ModHashCacheEntry;

static GrowList sHashCache;
static bool8 sHashCacheReady;

static void EnsureHashCache(void)
{
    if (!sHashCacheReady) {
        GrowList_Init(&sHashCache, sizeof(ModHashCacheEntry), GROW_LIST_CEILING, "mod content hashes");
        sHashCacheReady = TRUE;
    }
}

void ModHash_Reset(void)
{
    if (sHashCacheReady) {
        GrowList_Clear(&sHashCache);
    }
}

static const ModHashCacheEntry *FindCached(const char *modId)
{
    if (!sHashCacheReady || modId == NULL) {
        return NULL;
    }
    for (u32 i = 0; i < sHashCache.count; i++) {
        const ModHashCacheEntry *e = GROW_LIST_AT(&sHashCache, ModHashCacheEntry, i);
        if (strcmp(e->id, modId) == 0) {
            return e;
        }
    }
    return NULL;
}

const char *ModHash_GetModHash(const char *modId)
{
    const ModHashCacheEntry *cached;
    char hex[MOD_HASH_SHA256_HEX_SIZE];
    ModHashCacheEntry *slot;

    if (modId == NULL || modId[0] == '\0') {
        return NULL;
    }
    EnsureHashCache();
    cached = FindCached(modId);
    if (cached != NULL) {
        return cached->hex;
    }
    if (!ModHash_ComputeMod(modId, hex)) {
        return NULL;
    }
    slot = (ModHashCacheEntry *)GrowList_Add(&sHashCache, NULL, 0);
    if (slot == NULL) {
        return NULL;
    }
    snprintf(slot->id, sizeof(slot->id), "%s", modId);
    memcpy(slot->hex, hex, sizeof(slot->hex));
    return slot->hex;
}

bool32 ModHash_ComputeMod(const char *modId, char outHex[MOD_HASH_SHA256_HEX_SIZE])
{
    int count;
    if (modId == NULL || modId[0] == '\0' || outHex == NULL) {
        return FALSE;
    }
    if (strcmp(modId, "vanilla") == 0) {
        char vanillaDir[1024];
        Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
        return ModHash_HashDir(vanillaDir, outHex);
    }
    count = ModLoader_GetModCount();
    for (int i = 0; i < count; i++) {
        const ModInfo *info = ModLoader_GetMod(i);
        if (info != NULL && strcmp(info->id, modId) == 0) {
            /* Hash .zip archives directly so enabled/disabled state and mod_cache cannot diverge. */
            if (info->isZip && info->archivePath[0] != '\0' && Platform_FileExists(info->archivePath)) {
                return ModHash_HashFile(info->archivePath, outHex);
            }
            if (info->dirPath[0] != '\0' && Platform_IsRealDir(info->dirPath)) {
                return ModHash_HashDir(info->dirPath, outHex);
            }
            return FALSE;
        }
    }
    return FALSE;
}

bool32 ModHash_SelfTest(void)
{
    char hex[MOD_HASH_SHA256_HEX_SIZE];
    ModHash_Sha256Bytes("", 0, hex);
    if (strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") != 0) {
        return FALSE;
    }
    ModHash_Sha256Bytes("abc", 3, hex);
    if (strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0) {
        return FALSE;
    }
    {
        const char *msg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        ModHash_Sha256Bytes(msg, strlen(msg), hex);
        if (strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") != 0) {
            return FALSE;
        }
    }
    if (ModHash_Fnv64Bytes("", 0) != 14695981039346656037ULL) {
        return FALSE;
    }
    if (ModHash_Fnv64Bytes("foobar", 6) != 0x85944171f73967e8ULL) {
        return FALSE;
    }
    return TRUE;
}
