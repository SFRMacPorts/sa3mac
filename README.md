# Sonic Advance 3 (`sa3mac`)

`sa3mac` is a native macOS (SDL2) clean-room engine port and Lua-moddable rewrite of *Sonic Advance 3*, built on top of the [SAT-R/sa3](https://github.com/SAT-R/sa3) decompilation.

- **Clean-room engine + studiable `vanilla/` content:** The compiled binary contains no copyrighted ROM asset data. On first launch (or `--reextract`), a parallel OS-agnostic C99 extractor verifies your legally obtained `baserom_sa3.gba` (matching `sa3.sha1`) and extracts portable `.png`, `.pal`, `.tmj`, `.ogg`, `.wav`, and `.lua` assets into `vanilla/`, alongside the built-in `data/lua/` scripts.
- **"Vanilla is the first mod":** Vanilla characters, 162 player moves, partner AI, stage effects, 85 object types, 26 enemies, all 9 bosses + Eggman Escape, Special Stages, bonus games, worlds, hubs, cutscenes, endings, credits, campaigns, the save system, and 22 screens all load through the same Lua 5.4 content registries (`add`, `overwrite`, `replace`, `disable`, `get`, `list`, `info`) as user mods.
- **48 kHz WSOLA audio engine:** Unified `.ogg` / `.wav` mixer running on SDL's audio callback thread via a lock-free C11 atomic SPSC queue (`15 ms` buffer window, pitch-preserving WSOLA time-stretching for `speed_up = "stretch"`, 359 named ROM cues).
- **Deterministic Q24.8 simulation & LuaLS SDK:** Exact 32-bit integer/fixed-point physics (`sa3.int`), sandboxed Lua-authoritative `.lua` saves (`saves/<campaign>/slot_<N>.lua`), `--validate-mod <path>`, and 1,071 verified LuaLS bindings across 47 classes/namespaces in [`docs/types/`](docs/types/) (documented in [`docs/MODDING_LUA.md`](docs/MODDING_LUA.md)).

## Building & Running (macOS)

Prerequisites:
```sh
xcode-select --install
brew install sdl2 libpng libvorbis libogg pkg-config python ffmpeg
```

Build and launch (`arm64` / `x86_64`):
```sh
make -j$(sysctl -n hw.ncpu)
./sa3.sdl
```

Place `baserom_sa3.gba` beside `./sa3.sdl` (or pass `--rom <path>`, set `SA3_ROM_PATH`, or select it from the first-run boot screen). Use `--portable-save` to store `vanilla/`, `saves/`, `mods/`, and `settings.json` in the working directory instead of `~/Library/Application Support/sa3mac/SonicAdvance3/`.

## Verification Suite

```sh
# 42 headless checks (plain, ASan+UBSan, UBSan) + 60 s TSan audio-thread stress
make check
make check-asan
make check-ubsan
make check-tsan

# Parallel Individual-Level (IL) TAS replay across 21 vanilla stages
bash scripts/run_tas_il.sh ./sa3.sdl

# Phase 7 hardening (fuzzed manifests/assets/stages, sandbox, determinism, 100 resets)
bash scripts/test_hardening.sh ./sa3.sdl

# LuaLS type sync check (47 classes/namespaces, 1,071 exported C bindings)
python3 scripts/check_luals_types.py

# Clean-room binary scan against baserom_sa3.gba
python3 scripts/verify_release_clean.py --binary sa3.sdl --rom baserom_sa3.gba
```

## Credits

- Built on top of the *Sonic Advance 3* GBA decompilation by all contributors to [SAT-R/sa3](https://github.com/SAT-R/sa3).
- Fork policy: changes in this repository are not contributed back upstream to the GBA decompilation (`FORK_POLICY.md`).
