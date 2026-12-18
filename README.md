# Sonic Advance 3 X (`SA3X` / `S A 3 X`)

> **WARNING: THIS IS A WORK-IN-PROGRESS DEVELOPER BUILD. DO NOT EXPECT EVERYTHING TO FUNCTION WITHOUT BUGS OR FOR FUTURE FEATURES, SAVES, OR MODDING APIS TO REMAIN COMPATIBLE.**

**Sonic Advance 3 X** (abbreviated **SA3X** / **S A 3 X**; repository and runtime identifier `sa3mac`) is a native macOS (SDL2) clean-room engine port and Lua-moddable rewrite of *Sonic Advance 3*, built on top of [sonicfanred's *Sonic Advance 3* decompilation (`sonicfanred/sa3`)](https://github.com/sonicfanred/sa3).

- **Not a GBA ROM build:** This fork does not target `PLATFORM=gba` or byte-matching `sa3.gba`.
- **Clean-room engine + studiable `vanilla/` content:** The compiled binary contains no copyrighted ROM asset data. On first launch (or `--reextract`), a parallel OS-agnostic C99 extractor verifies your legally obtained `baserom_sa3.gba` (matching `sa3.sha1`) and extracts portable `.png`, `.pal`, `.tmj`, `.ogg`, `.wav`, and `.lua` assets into `vanilla/`, alongside the built-in `data/lua/` scripts.
- **"Vanilla is the first mod":** Vanilla characters, player moves, partner AI, stage effects, 85 object scripts, 25 enemy scripts (covering 26 enemies), all 9 bosses + Gemerl + Eggman Escape, Special Stages, bonus games, worlds, hubs, cutscenes, endings, credits, campaigns, the save system, and 25 Lua screen scripts all load through the same Lua 5.4 content registries (`add`, `overwrite`, `replace`, `disable`, `get`, `list`, `info`) as user mods.
- **48 kHz WSOLA audio engine:** Unified `.ogg` / `.wav` mixer running on SDL's audio callback thread via a lock-free C11 atomic SPSC queue (`15 ms` buffer window, pitch-preserving WSOLA time-stretching for `speed_up = "stretch"`, 358 named ROM cues).
- **Deterministic Q24.8 simulation & LuaLS SDK:** Exact 32-bit integer/fixed-point physics (`sa3.int`), sandboxed Lua-authoritative `.lua` saves (`saves/<campaign>/slot_<N>.lua`), `--validate-mod <path>`, and 1,084 verified LuaLS bindings across 47 classes/namespaces in [`docs/types/`](docs/types/) (documented in [`docs/MODDING_LUA.md`](docs/MODDING_LUA.md)).

## Work-in-Progress Status & Known Issues

This codebase is under active development. Expect bugs, breaking changes, and incomplete edges:

- **API & save compatibility:** The Lua modding API (`sa3.api_version`), registry schemas, and `.lua` save formats are still evolving and are not guaranteed to remain compatible across commits.
- **macOS-only target:** Only macOS (`arm64` / `x86_64`) via SDL2 is supported right now (`Makefile` has no GBA, Windows, or Linux build). Other platform ports and online/rollback multiplayer networking are future work and not implemented.
- **Active gameplay & GBA parity issues:**
  - **Falling-ring foreground collision:** Edge cases where dropped/scattered rings enter foreground ceilings/overhangs or collide with foreground floors remain under active investigation.
  - **Zone, boss, cutscene, and multiplayer coverage:** Automated checks cover the 42 headless checks and 21–30 Individual-Level TAS replays; full playthroughs across all zones, bosses, cutscenes, options screens, and multiplayer paths have lighter automated and sanitizer coverage and may still expose bugs.
- **Audio & polish items still open:**
  - Fast-forward audio playback (`5x` speed vs muted) and subtle high-frequency / mixing-rate differences from GBA hardware remain open tuning items.
  - Warm-launch performance optimization, modding tutorial documentation, and standalone release polish are not yet finalized.
- **Current modding platform limits** (see [`docs/MODDING_LUA.md`](docs/MODDING_LUA.md)):
  - Single-pak multiplayer camera ignores `set_target` / `follow`.
  - Raw keyboard text input is not exposed to Lua mods (button inputs only).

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

Place `baserom_sa3.gba` (SHA-1 `685af3a2dc0f1b3f8922e73ec42c1dc92e210e39`) beside `./sa3.sdl` (or pass `--rom <path>`, set `SA3_ROM_PATH`, or select it from the first-run boot screen). Use `--portable-save` to store `vanilla/`, `saves/`, `mods/`, and `settings.json` in the working directory instead of `~/Library/Application Support/sa3mac/SonicAdvance3/`.

## Verification Suite

```sh
# 42 headless checks (plain, ASan+UBSan, UBSan) + 60 s TSan audio-thread stress
make check
make check-asan
make check-ubsan
make check-tsan

# Parallel Individual-Level (IL) TAS replay across 21 vanilla stages (or 30 with TAS_INCLUDE_BOSSES=1)
bash scripts/run_tas_il.sh ./sa3.sdl

# Hardening checks (fuzzed manifests/assets/stages, sandbox, determinism, 100 resets)
bash scripts/test_hardening.sh ./sa3.sdl

# LuaLS type sync check (47 classes/namespaces, 1,084 exported C bindings)
python3 scripts/check_luals_types.py

# Clean-room binary scan against baserom_sa3.gba
python3 scripts/verify_release_clean.py --binary sa3.sdl --rom baserom_sa3.gba
```

## Credits

- Built on top of [sonicfanred's *Sonic Advance 3* GBA decompilation (`sonicfanred/sa3`)](https://github.com/sonicfanred/sa3).
- Fork policy: changes in this repository are not contributed back upstream to the GBA decompilation.
