#ifndef GUARD_PLATFORM_SHARED_MOD_VALIDATE_H
#define GUARD_PLATFORM_SHARED_MOD_VALIDATE_H

/*
 * Headless mod validator (--validate-mod <path>).
 *
 * Loads vanilla + the single target mod (directory or .zip) without SDL/audio/Boot_RunEntry
 * and without touching user sa3.sav or live mods/. Runs the full resolve pass plus
 * character/sprite/box diagnostics and prints untruncated diagnostics.
 *
 * Returns 0 if 0 errors, 1 if any error.
 */
int ModValidate_Run(const char *path);

#endif /* GUARD_PLATFORM_SHARED_MOD_VALIDATE_H */
