#!/usr/bin/env python3
"""Generate native BGR555 Sonic Advance 3 UI font & palette assets from extracted data."""

import argparse
import glob
import os
import re
import struct
import sys


ANIM_VARIANT_OVERRIDES = {
    64: 110,   # '@'
    91: 137,   # '['
    93: 139,   # ']'
    94: 140,   # '^'
    95: 141,   # '_'
    96: 143,   # '`'
}


def anim_variant_for_ascii(code):
    if 33 <= code <= 47:
        return 78 + (code - 33)
    if 48 <= code <= 57:
        return 99 + (code - 48)
    if 58 <= code <= 63:
        return 93 + (code - 58)
    if 65 <= code <= 90:
        return 111 + (code - 65)
    if 97 <= code <= 122:
        return 144 + (code - 97)
    if 123 <= code <= 126:
        return 170 + (code - 123)
    return ANIM_VARIANT_OVERRIDES.get(code)


def parse_anim_tiles(anim_text):
    tiles = {}
    pat = re.compile(
        r"const s32 anim_1028__v(\d+)_l0\[\]\s*=\s*\{([^}]+)\};"
    )
    for m in pat.finditer(anim_text):
        var = int(m.group(1))
        mt = re.search(r"TILES\(0x([0-9A-Fa-f]+),\s*(\d+)\)", m.group(2))
        if mt:
            tiles[var] = (int(mt.group(1), 16), int(mt.group(2)))
    return tiles


def extract_glyph_bitmap(blob, tile_idx, count, y_shift=0, mirror_x=False):
    grid = [[0] * 16 for _ in range(16)]
    for t in range(min(count, 4)):
        tx = (t % 2) * 8
        ty = (t // 2) * 8
        off = (tile_idx + t) * 32
        for y in range(8):
            for x in range(0, 8, 2):
                b = blob[off + y * 4 + x // 2]
                dy = ty + y + y_shift
                if 0 <= dy < 16:
                    grid[dy][tx + x] = b & 0xF
                    grid[dy][tx + x + 1] = (b >> 4) & 0xF

    # Rows 2..13 form the clean 12px tall SA3 line cell (caps at rows 1..9, outline 0..10)
    cropped_rows = grid[2:14]
    xs = [x for r in cropped_rows for x in range(16) if r[x] != 0]
    bxs = [x for r in cropped_rows for x in range(16) if r[x] == 5]
    if not xs:
        return [0] * 12, [0] * 12, 3, 3

    min_x = min(xs)
    max_x = max(xs)
    w = max_x - min_x + 1
    if w > 16:
        w = 16
    body_w = (max(bxs) - min(bxs) + 1) if bxs else w
    # Advance overlaps adjacent 1px outlines so words pack identically to OAM sprites
    adv = max(body_w + 1, w - 1)
    if adv < 2:
        adv = 2

    body_rows = [0] * 12
    outline_rows = [0] * 12
    for r_idx, r in enumerate(cropped_rows):
        b_mask = 0
        o_mask = 0
        for col in range(w):
            sx = (max_x - col) if mirror_x else (min_x + col)
            px = r[sx]
            if px == 5:
                b_mask |= 1 << col
            elif px == 1:
                o_mask |= 1 << col
        body_rows[r_idx] = b_mask
        outline_rows[r_idx] = o_mask

    return body_rows, outline_rows, w, adv


def read_gbapal_color(data, bank, idx):
    return struct.unpack_from("<H", data, (bank * 16 + idx) * 2)[0] & 0x7FFF


def decode_options_row_200x16(blob, base_tile):
    img = [[0] * 200 for _ in range(16)]
    t = 0
    for bx in range(6):
        for ty in range(2):
            for tx in range(4):
                off = (base_tile + t) * 32
                for y in range(8):
                    for x in range(0, 8, 2):
                        b = blob[off + y * 4 + x // 2]
                        img[ty * 8 + y][bx * 32 + tx * 8 + x] = b & 0xF
                        img[ty * 8 + y][bx * 32 + tx * 8 + x + 1] = (b >> 4) & 0xF
                t += 1
    for ty in range(2):
        off = (base_tile + t) * 32
        for y in range(8):
            for x in range(0, 8, 2):
                b = blob[off + y * 4 + x // 2]
                img[ty * 8 + y][192 + x] = b & 0xF
                img[ty * 8 + y][192 + x + 1] = (b >> 4) & 0xF
        t += 1
    return img


def encode_options_row_200x16(img):
    out = bytearray(50 * 32)
    t = 0
    for bx in range(6):
        for ty in range(2):
            for tx in range(4):
                off = t * 32
                for y in range(8):
                    for x in range(0, 8, 2):
                        lo = img[ty * 8 + y][bx * 32 + tx * 8 + x] & 0xF
                        hi = img[ty * 8 + y][bx * 32 + tx * 8 + x + 1] & 0xF
                        out[off + y * 4 + x // 2] = lo | (hi << 4)
                t += 1
    for ty in range(2):
        off = t * 32
        for y in range(8):
            for x in range(0, 8, 2):
                lo = img[ty * 8 + y][192 + x] & 0xF
                hi = img[ty * 8 + y][192 + x + 1] & 0xF
                out[off + y * 4 + x // 2] = lo | (hi << 4)
        t += 1
    return bytes(out)


def compose_options_row_200x16(template, glyph_specs):
    out = [row[:] for row in template]
    for y in range(4, 12):
        for x in range(8, 195):
            out[y][x] = 0xF
    cx = 10
    for src, x0, x1, gap in glyph_specs:
        for y in range(4, 12):
            for dx in range(x1 - x0):
                out[y][cx + dx] = src[y][x0 + dx]
        cx += (x1 - x0) + gap
    return encode_options_row_200x16(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--out-dir", default="extracted/data")
    args = ap.parse_args()

    tile_files = sorted(
        glob.glob(os.path.join(args.root, "extracted/assets/gfx_data_1/obj_tiles_4bpp_*.4bpp"))
    )
    if not tile_files:
        print("Error: extracted obj_tiles_4bpp_*.4bpp files not found", file=sys.stderr)
        sys.exit(1)

    with open(os.path.join(args.root, "src/data/sa3/animations/animations.c"), "r", encoding="utf-8") as f:
        anim_tiles = parse_anim_tiles(f.read())

    blob = b"".join(open(p, "rb").read() for p in tile_files)

    v0 = decode_options_row_200x16(blob, 0x2AB67)  # PLAYER DATA
    v1 = decode_options_row_200x16(blob, 0x2AB99)  # DIFFICULTY
    v2 = decode_options_row_200x16(blob, 0x2ABCB)  # TIME LIMIT
    v6 = decode_options_row_200x16(blob, 0x2AC93)  # SOUND TEST
    v7 = decode_options_row_200x16(blob, 0x2ACC5)  # EXIT

    # Exact glyph slices from extracted anim_1085 rows (cols inside rows 4..11):
    # DISPLAY: DI (v1 10..20) + S (v6 10..17) + PLAY (v0 10..43)
    display_row_tiles = compose_options_row_200x16(
        v7, [(v1, 10, 20, 1), (v6, 10, 17, 1), (v0, 10, 43, 0)]
    )
    # MODS: M (v2 22..31) + O (v6 18..27) + D (v1 10..17) + S (v6 10..17)
    mods_row_tiles = compose_options_row_200x16(
        v7, [(v2, 22, 31, 1), (v6, 18, 27, 1), (v1, 10, 17, 1), (v6, 10, 17, 0)]
    )

    with open(os.path.join(args.root, "extracted/assets/data_1_3/gOptionsBgPalette.gbapal"), "rb") as f:
        opt_pal = f.read()
    with open(os.path.join(args.root, "extracted/assets/tilemap_data_2/palettes/unknown_349_pal_6A47CC.gbapal"), "rb") as f:
        bg_pal = f.read()

    glyphs = []
    for code in range(32, 127):
        if code == 32:
            glyphs.append(([0] * 12, [0] * 12, 3, 3))
            continue
        mirror = False
        if code == 92:  # '\\' -> horizontally mirrored '/'
            variant = 92
            mirror = True
        else:
            variant = anim_variant_for_ascii(code)
        if variant is None or variant not in anim_tiles:
            raise RuntimeError(f"Missing anim_1028 variant for ASCII {code} ({chr(code)!r})")
        tile_idx, count = anim_tiles[variant]
        y_shift = 7 if code in (44, 46, 95) else 0  # ',', '.', '_' sit on baseline
        glyphs.append(extract_glyph_bitmap(blob, tile_idx, count, y_shift=y_shift, mirror_x=mirror))

    # Palette values verbatim from extracted SA3 Options palettes
    pal_entries = [
        ("yellowStripeLight", read_gbapal_color(bg_pal, 14, 7)),    # #fff608
        ("yellowStripeDark", read_gbapal_color(bg_pal, 14, 6)),     # #ffbd00
        ("cardBorder", read_gbapal_color(opt_pal, 5, 11)),          # #ffcd00
        ("cardBorderDark", read_gbapal_color(opt_pal, 5, 8)),       # #ffac00
        ("goldBar", read_gbapal_color(opt_pal, 2, 15)),             # #ffbd00
        ("goldBarText", read_gbapal_color(opt_pal, 2, 6)),          # #73735a
        ("activePillFill", read_gbapal_color(opt_pal, 0, 15)),      # #ffffff
        ("activePillTextTop", read_gbapal_color(opt_pal, 0, 7)),    # #ff5a00
        ("activePillTextBot", read_gbapal_color(opt_pal, 0, 10)),   # #ff9c00
        ("flashPillFill", read_gbapal_color(opt_pal, 5, 14)),       # #ffde00
        ("greenPillFill", read_gbapal_color(opt_pal, 1, 15)),       # #52d539
        ("greenPillText", read_gbapal_color(opt_pal, 1, 6)),        # #319431
        ("darkGreenBadge", read_gbapal_color(opt_pal, 4, 14)),      # #208b20
        ("darkGreenText", read_gbapal_color(opt_pal, 4, 6)),        # #086a08
        ("cyanOuter", read_gbapal_color(opt_pal, 7, 13)),           # #00f6ff
        ("cyanInner", read_gbapal_color(opt_pal, 7, 2)),            # #00a4ac
        ("redDot", read_gbapal_color(opt_pal, 7, 4)),               # #ff0000
        ("white", read_gbapal_color(opt_pal, 0, 15)),               # #ffffff
        ("black", read_gbapal_color(opt_pal, 0, 1)),                # #000000
    ]

    os.makedirs(args.out_dir, exist_ok=True)
    h_path = os.path.join(args.out_dir, "sa3_ui_assets.h")
    c_path = os.path.join(args.out_dir, "sa3_ui_assets.c")

    with open(h_path, "w", encoding="utf-8") as hf:
        hf.write("#ifndef GUARD_SA3_UI_ASSETS_H\n")
        hf.write("#define GUARD_SA3_UI_ASSETS_H\n\n")
        hf.write("#include \"gba/types.h\"\n\n")
        hf.write("#define SA3_UI_FONT_FIRST 32\n")
        hf.write("#define SA3_UI_FONT_LAST  126\n")
        hf.write("#define SA3_UI_FONT_HEIGHT 12\n")
        hf.write("#define SA3_OPTIONS_ROW_TILE_COUNT 50\n")
        hf.write("#define SA3_OPTIONS_ROW_TILE_BYTES (SA3_OPTIONS_ROW_TILE_COUNT * 32)\n\n")
        hf.write("typedef struct {\n")
        hf.write("    u16 bodyRows[SA3_UI_FONT_HEIGHT];\n")
        hf.write("    u16 outlineRows[SA3_UI_FONT_HEIGHT];\n")
        hf.write("    u8 width;\n")
        hf.write("    u8 advance;\n")
        hf.write("} Sa3UiGlyph;\n\n")
        hf.write("typedef struct {\n")
        for name, _ in pal_entries:
            hf.write(f"    u16 {name};\n")
        hf.write("} Sa3UiPalette;\n\n")
        hf.write("extern const Sa3UiGlyph kSa3UiFont[SA3_UI_FONT_LAST - SA3_UI_FONT_FIRST + 1];\n")
        hf.write("extern const Sa3UiPalette kSa3UiPal;\n")
        hf.write("extern const u8 kSa3OptionsDisplayTiles[SA3_OPTIONS_ROW_TILE_BYTES];\n")
        hf.write("extern const u8 kSa3OptionsModsTiles[SA3_OPTIONS_ROW_TILE_BYTES];\n\n")
        hf.write("#endif // GUARD_SA3_UI_ASSETS_H\n")

    with open(c_path, "w", encoding="utf-8") as cf:
        cf.write("// Auto-generated by scripts/build_ui_assets.py from extracted SA3 assets\n")
        cf.write("#include \"sa3_ui_assets.h\"\n\n")
        cf.write("const Sa3UiPalette kSa3UiPal = {\n")
        for name, val in pal_entries:
            cf.write(f"    .{name} = 0x{val:04X},\n")
        cf.write("};\n\n")
        cf.write("const Sa3UiGlyph kSa3UiFont[SA3_UI_FONT_LAST - SA3_UI_FONT_FIRST + 1] = {\n")
        for idx, (b_rows, o_rows, w, adv) in enumerate(glyphs):
            ch = chr(32 + idx)
            safe_ch = ch.replace("\\", "backslash").replace("*/", "* /")
            b_str = ", ".join(f"0x{v:04X}" for v in b_rows)
            o_str = ", ".join(f"0x{v:04X}" for v in o_rows)
            cf.write(f"    /* {32 + idx:3d} '{safe_ch}' */ {{ {{ {b_str} }}, {{ {o_str} }}, {w}, {adv} }},\n")
        cf.write("};\n\n")

        def write_byte_array(sym_name, data_bytes):
            cf.write(f"const u8 {sym_name}[SA3_OPTIONS_ROW_TILE_BYTES] = {{\n")
            for i in range(0, len(data_bytes), 16):
                chunk = ", ".join(f"0x{b:02X}" for b in data_bytes[i : i + 16])
                cf.write(f"    {chunk},\n")
            cf.write("};\n\n")

        write_byte_array("kSa3OptionsDisplayTiles", display_row_tiles)
        write_byte_array("kSa3OptionsModsTiles", mods_row_tiles)

    # Sanity width report for key tabs
    def measure(s):
        return sum(glyphs[ord(c) - 32][3] for c in s if 32 <= ord(c) <= 126)

    for label in ("KEYBOARD", "CONTROLLER", "IN-GAME ACTIONS", "DISPLAY / FOV", "MODS", "ASPECT RATIO", "FIELD OF VIEW"):
        print(f"width({label!r}) = {measure(label)} px")


if __name__ == "__main__":
    main()
