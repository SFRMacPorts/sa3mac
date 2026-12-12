# Sonic Advance 3 (`sa3mac`)

> **WARNING: THIS IS A WORK IN PROGRESS DEVELOPER BUILD, DO NOT EXPECT THIS TO FUNCTION OR FOR FUTURE FEATURES TO REMAIN COMPATIBLE.**

`sa3mac` is an experimental native port of the *Sonic Advance 3* decompilation ([SAT-R/sa3](https://github.com/SAT-R/sa3)), currently focused on a macOS SDL2 developer build (`arm64` / `x86_64`) with experimental widescreen/FOV, controller/menu config, and modding work in progress.

- **Not a GBA ROM build:** This fork does not target `PLATFORM=gba` or byte-matching `sa3.gba`.
- **Developer build only:** Building from source requires providing your own ROM (`baserom_sa3.gba`, matching `sa3.sha1`) for local asset extraction. No copyrighted ROMs or compiled binaries are stored in this repository.

## Developer Build (macOS)

Prerequisites:
```sh
xcode-select --install
brew install sdl2 libpng pkg-config python
```

Place `baserom_sa3.gba` in the repository root, then run:
```sh
make PLATFORM=sdl -j$(sysctl -n hw.ncpu)
./sa3.sdl
```

## Credits

- Built on top of the *Sonic Advance 3* GBA decompilation by all contributors to [SAT-R/sa3](https://github.com/SAT-R/sa3).
- Fork policy: changes in this repository are not contributed back upstream to the GBA decompilation.
