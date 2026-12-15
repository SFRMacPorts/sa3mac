#ifndef GUARD_PLATFORM_SHARED_MOD_HASH_H
#define GUARD_PLATFORM_SHARED_MOD_HASH_H

#include <stddef.h>

#include "gba/types.h"

/*
 * Deterministic mod content hashing (Phase 7, plan/spec/release.md & spec/content.md).
 *
 * Provides OS-agnostic C99 SHA-256 and FNV-1a 64-bit hashing for `sa3.mods.get(id).hash`,
 * multiplayer mod-set verification, and hardening checks. Directory trees are hashed in
 * canonical lexicographical relative-path order (ignoring OS metadata like .DS_Store) so
 * identical mod contents produce the same 64-hex-character SHA-256 digest on every machine.
 */

#define MOD_HASH_SHA256_BYTES    32
#define MOD_HASH_SHA256_HEX_SIZE 65 /* 64 lowercase hex chars + NUL */

typedef struct ModSha256Ctx {
    u32 state[8];
    u64 bitLen;
    u8 buf[64];
    u32 bufLen;
} ModSha256Ctx;

void ModHash_Sha256Init(ModSha256Ctx *ctx);
void ModHash_Sha256Update(ModSha256Ctx *ctx, const void *data, size_t len);
void ModHash_Sha256Final(ModSha256Ctx *ctx, u8 outDigest[MOD_HASH_SHA256_BYTES]);
void ModHash_Sha256Hex(const u8 digest[MOD_HASH_SHA256_BYTES], char outHex[MOD_HASH_SHA256_HEX_SIZE]);
void ModHash_Sha256Bytes(const void *data, size_t len, char outHex[MOD_HASH_SHA256_HEX_SIZE]);

u64 ModHash_Fnv64Init(void);
u64 ModHash_Fnv64Update(u64 h, const void *data, size_t len);
u64 ModHash_Fnv64Bytes(const void *data, size_t len);

/* Hashes a single file's raw bytes. */
bool32 ModHash_HashFile(const char *filePath, char outHex[MOD_HASH_SHA256_HEX_SIZE]);

/* Recursively hashes all regular files under `dirPath` in canonical lexicographical order. */
bool32 ModHash_HashDir(const char *dirPath, char outHex[MOD_HASH_SHA256_HEX_SIZE]);

/* Computes (and caches until ModHash_Reset) the deterministic SHA-256 hex digest for `modId`
 * (including "vanilla"). Returns FALSE if `modId` is not found or cannot be read. */
bool32 ModHash_ComputeMod(const char *modId, char outHex[MOD_HASH_SHA256_HEX_SIZE]);

/* Returns the cached or newly computed digest pointer for `modId` (valid until ModHash_Reset),
 * or NULL if unavailable. Suitable for `sa3.mods.get(id).hash`. */
const char *ModHash_GetModHash(const char *modId);

/* Clears the in-memory mod hash cache (call on ModLoader_Reload / Reset Game). */
void ModHash_Reset(void);

/* Built-in NIST SHA-256 and FNV-1a self-test. */
bool32 ModHash_SelfTest(void);

#endif // GUARD_PLATFORM_SHARED_MOD_HASH_H
