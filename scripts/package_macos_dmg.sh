#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$ROOT_DIR/dist"
APP_NAME="Sonic Advance 3.app"
APP_DIR="$DIST_DIR/$APP_NAME"
CONTENTS_DIR="$APP_DIR/Contents"
MACOS_DIR="$CONTENTS_DIR/MacOS"
FRAMEWORKS_DIR="$CONTENTS_DIR/Frameworks"
RESOURCES_DIR="$CONTENTS_DIR/Resources"
DMG_STAGE="$DIST_DIR/dmg_stage"
DMG_PATH="$DIST_DIR/sa3mac-macos-arm64.dmg"

if [[ ! -f "$ROOT_DIR/sa3.sdl" ]]; then
    echo "Building sa3.sdl..."
    make -C "$ROOT_DIR" PLATFORM=sdl -j"$(sysctl -n hw.ncpu)"
fi

echo "Packaging default .zip mods..."
python3 "$ROOT_DIR/scripts/build_default_mods.py"

rm -rf "$APP_DIR" "$DMG_STAGE" "$DMG_PATH"
mkdir -p "$MACOS_DIR" "$FRAMEWORKS_DIR" "$RESOURCES_DIR" "$DMG_STAGE"

# 1. Main executable
cp "$ROOT_DIR/sa3.sdl" "$MACOS_DIR/sa3mac"
chmod 755 "$MACOS_DIR/sa3mac"

# 2. Bundle Info.plist
cat > "$CONTENTS_DIR/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleDisplayName</key>
    <string>Sonic Advance 3</string>
    <key>CFBundleExecutable</key>
    <string>sa3mac</string>
    <key>CFBundleIconFile</key>
    <string>AppIcon</string>
    <key>CFBundleIdentifier</key>
    <string>com.sfrmacports.sa3mac</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>Sonic Advance 3</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0.0</string>
    <key>CFBundleVersion</key>
    <string>1.0.0</string>
    <key>LSMinimumSystemVersion</key>
    <string>12.0</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
EOF

# 3. Copy & relocate Homebrew dylibs into Contents/Frameworks/
copy_dylib() {
    local src="$1"
    local dest_name="$2"
    local resolved
    resolved="$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$src")"
    if [[ ! -f "$resolved" ]]; then
        echo "Error: Missing dylib '$src' (resolved '$resolved')" >&2
        exit 1
    fi
    cp "$resolved" "$FRAMEWORKS_DIR/$dest_name"
    chmod 755 "$FRAMEWORKS_DIR/$dest_name"
    install_name_tool -id "@executable_path/../Frameworks/$dest_name" "$FRAMEWORKS_DIR/$dest_name"
}

SDL2_SRC="/opt/homebrew/opt/sdl2-compat/lib/libSDL2-2.0.0.dylib"
SDL3_SRC="/opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib"
PNG_SRC="/opt/homebrew/opt/libpng/lib/libpng16.16.dylib"

copy_dylib "$SDL2_SRC" "libSDL2-2.0.0.dylib"
copy_dylib "$SDL3_SRC" "libSDL3.0.dylib"
ln -sf "libSDL3.0.dylib" "$FRAMEWORKS_DIR/libSDL3.dylib"
copy_dylib "$PNG_SRC" "libpng16.16.dylib"

# Rewrite all Homebrew references on sa3mac and bundled frameworks
for target in "$MACOS_DIR/sa3mac" "$FRAMEWORKS_DIR/libSDL2-2.0.0.dylib" "$FRAMEWORKS_DIR/libSDL3.0.dylib" "$FRAMEWORKS_DIR/libpng16.16.dylib"; do
    while IFS= read -r dep; do
        [[ -z "$dep" ]] && continue
        case "$dep" in
            /opt/homebrew/*|/usr/local/*)
                base="$(basename "$dep")"
                if [[ -e "$FRAMEWORKS_DIR/$base" ]]; then
                    install_name_tool -change "$dep" "@executable_path/../Frameworks/$base" "$target"
                fi
                ;;
        esac
    done < <(otool -L "$target" | tail -n +2 | awk '{print $1}')
done

# 4. Generate AppIcon.icns programmatically (Sonic-blue rounded badge + gold ring + SA3 glyph)
ICONSET_DIR="$DIST_DIR/AppIcon.iconset"
rm -rf "$ICONSET_DIR"
mkdir -p "$ICONSET_DIR"

python3 - "$ICONSET_DIR" <<'PYEOF'
import math, os, struct, sys, zlib

out_dir = sys.argv[1]

FONT = {
    'S': ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    'A': ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    '3': ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
}

def make_png(size):
    rows = bytearray()
    cx = (size - 1) * 0.5
    cy = (size - 1) * 0.5
    rad = size * 0.44
    ring_outer = size * 0.34
    ring_inner = size * 0.25
    corner = size * 0.21
    margin = size * 0.06
    box_min = margin
    box_max = size - 1 - margin

    for y in range(size):
        rows.append(0)
        for x in range(size):
            # Rounded square SDF
            qx = max(abs(x - cx) - ((box_max - box_min) * 0.5 - corner), 0.0)
            qy = max(abs(y - cy) - ((box_max - box_min) * 0.5 - corner), 0.0)
            dist = math.hypot(qx, qy) - corner
            if dist > 1.0:
                rows.extend((0, 0, 0, 0))
                continue

            alpha = int(max(0.0, min(1.0, 0.8 - dist)) * 255)
            t = y / max(1, size - 1)
            r = int(16 + 18 * (1.0 - t))
            g = int(72 + 52 * (1.0 - t))
            b = int(190 + 55 * (1.0 - t))

            # Subtle border highlight
            if -size * 0.03 <= dist <= 0.0:
                r = min(255, r + 40)
                g = min(255, g + 55)
                b = min(255, b + 60)

            # Gold ring
            d_ring = math.hypot(x - cx, y - cy)
            if ring_inner <= d_ring <= ring_outer:
                shade = 1.0 - 0.25 * ((y - cy) / max(1.0, ring_outer))
                r = int(min(255, 250 * shade))
                g = int(min(255, 200 * shade))
                b = int(min(255, 42 * shade))

            # Draw bold "SA3" in center
            gx = (x - cx) / size + 0.5
            gy = (y - cy) / size + 0.5
            text_w = 17.0
            text_h = 7.0
            scale_x = 0.34 / text_w
            scale_y = 0.22 / text_h
            tx = (gx - 0.5) / scale_x + text_w * 0.5
            ty = (gy - 0.5) / scale_y + text_h * 0.5
            if 0.0 <= tx < text_w and 0.0 <= ty < text_h:
                ci = int(tx)
                ri = int(ty)
                glyph = None
                lx = -1
                if 0 <= ci < 5:
                    glyph, lx = FONT['S'], ci
                elif 6 <= ci < 11:
                    glyph, lx = FONT['A'], ci - 6
                elif 12 <= ci < 17:
                    glyph, lx = FONT['3'], ci - 12
                if glyph is not None and glyph[ri][lx] == '1':
                    r, g, b = 255, 255, 255

            rows.extend((r, g, b, alpha))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b"")

specs = [
    ("icon_16x16.png", 16),
    ("icon_16x16@2x.png", 32),
    ("icon_32x32.png", 32),
    ("icon_32x32@2x.png", 64),
    ("icon_128x128.png", 128),
    ("icon_128x128@2x.png", 256),
    ("icon_256x256.png", 256),
    ("icon_256x256@2x.png", 512),
    ("icon_512x512.png", 512),
    ("icon_512x512@2x.png", 1024),
]
for fname, sz in specs:
    with open(os.path.join(out_dir, fname), "wb") as f:
        f.write(make_png(sz))
PYEOF

iconutil -c icns "$ICONSET_DIR" -o "$RESOURCES_DIR/AppIcon.icns"
rm -rf "$ICONSET_DIR"

# 5. Bundle default zipped sample mods into Contents/Resources/mods/
mkdir -p "$RESOURCES_DIR/mods"
cp "$ROOT_DIR/mods/100_percent_save.zip" "$RESOURCES_DIR/mods/"
cp "$ROOT_DIR/mods/all_chao.zip" "$RESOURCES_DIR/mods/"

# 6. Ad-hoc codesign nested binaries and the .app bundle
codesign --force --sign - "$FRAMEWORKS_DIR/libSDL3.0.dylib"
codesign --force --sign - "$FRAMEWORKS_DIR/libSDL2-2.0.0.dylib"
codesign --force --sign - "$FRAMEWORKS_DIR/libpng16.16.dylib"
codesign --force --deep --sign - "$APP_DIR"

# 7. Populate DMG staging folder (no copyrighted ROM inside DMG)
cp -R "$APP_DIR" "$DMG_STAGE/$APP_NAME"
ln -s /Applications "$DMG_STAGE/Applications"

cat > "$DMG_STAGE/README.txt" <<'EOF'
Sonic Advance 3 (sa3mac) — Native macOS Port
============================================

Note: This is a native macOS port forked from the independently maintained
GBA decompilation. It targets macOS only (not GBA compilation).

Setup (ROM Assets Required):
  Place your legally dumped Sonic Advance 3 (Europe) GBA ROM
  (matching sa3.sha1, 16 MiB) at:
    ~/Library/Application Support/sa3mac/SonicAdvance3/baserom_sa3.gba
  (You can also place baserom_sa3.gba right beside Sonic Advance 3.app.)

Controls (Default Keyboard / Gamepad — all remappable in Options or Start -> Select):
  D-Pad:            WASD               |  D-Pad / Left Stick
  Jump / Confirm:   J                  |  South Button (A)
  Attack / Back:    K                  |  East Button (B)
  L / Prev:         Q                  |  Left Shoulder
  Partner (R):      E                  |  Right Shoulder
  Select:           Right Shift        |  Back
  Start / Pause:    Enter              |  Start
  Fast Forward:     Space (hold)       |  Remappable

In-Game Config & Options:
  During gameplay: Press Start (Enter) to pause, then Select (Right Shift / Pad Back)
  to open the In-Game Config menu ("SELECT FOR GAME" exits back to pause).
  From Title -> Options: Configure Display/FOV, Keyboard, Controller, In-Game Actions,
  and Mods (Mod Loader is Options-only).

Hotkeys:
  F2:                                Cycle Aspect Ratio (3:2 .. 21:9, Auto)
  [ / -  and  ] / =  (or Wheel):     Zoom Out / In (0.50x .. 2.00x)
  0:                                 Reset Camera Zoom (1.00x)
  Alt + Enter:                       Toggle Fullscreen
  Ctrl + R:                          Soft Reset

Mods (.zip Patch Archives):
  Open Options -> Mods and choose "OPEN MOD FOLDER" to inspect your mods directory:
    ~/Library/Application Support/sa3mac/SonicAdvance3/mods/
  Included sample .zip mods:
    - 100% Save (100_percent_save.zip): Generates a 100% completed save file
    - All Chao  (all_chao.zip):         Unlocks all Chao on your next new game
  Toggle mods On/Off, drop new .zip mods into the folder, and choose "RESET GAME"
  to restart with your selected mods active.
EOF

# 8. Build compressed UDZO .dmg
hdiutil create -volname "Sonic Advance 3" -srcfolder "$DMG_STAGE" -ov -format UDZO "$DMG_PATH"
rm -rf "$DMG_STAGE"

echo "Packaged:"
echo "  App: $APP_DIR"
echo "  DMG: $DMG_PATH"
