#!/usr/bin/env python3
"""Fast parallel 5-bit BGR555 pixel-by-pixel comparator (sa3.sdl PNG vs run_gba PPM)."""
import multiprocessing as mp
import os, struct, sys, zlib

def read_ppm_5bit(path):
    with open(path, "rb") as f:
        data = f.read()
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while data[idx:idx+1] in b" \t\r\n":
            idx += 1
        if data[idx:idx+1] == b"#":
            idx = data.index(b"\n", idx) + 1
            continue
        end = idx
        while data[end:end+1] not in b" \t\r\n":
            end += 1
        tokens.append(data[idx:end].decode())
        idx = end
    w, h = int(tokens[1]), int(tokens[2])
    raw = data[idx+1:idx+1+w*h*3]
    return w, h, bytes(b & 0xF8 for b in raw)

def read_png_5bit(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 8
    idat = bytearray()
    w = h = ct = 0
    while pos < len(data):
        length = struct.unpack_from(">I", data, pos)[0]
        ctype = data[pos+4:pos+8]
        chunk = data[pos+8:pos+8+length]
        pos += 12 + length
        if ctype == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", chunk[:10])
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    raw = zlib.decompress(bytes(idat))
    bpp = 3 if ct == 2 else 4
    stride = w * bpp
    out = bytearray(w * h * 3)
    prev = bytearray(stride)
    ip = 0
    for y in range(h):
        f = raw[ip]; ip += 1
        row = bytearray(raw[ip:ip+stride]); ip += stride
        if f == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i-bpp]) & 0xFF
        elif f == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif f == 3:
            for i in range(stride):
                a = row[i-bpp] if i >= bpp else 0
                row[i] = (row[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif f == 4:
            for i in range(stride):
                a = row[i-bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i-bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        if bpp == 3:
            out[y*w*3:(y+1)*w*3] = row
        else:
            for x in range(w):
                out[(y*w+x)*3:(y*w+x)*3+3] = row[x*4:x*4+3]
        prev = row
    return w, h, bytes(b & 0xF8 for b in out)

def write_png(path, rgb, w, h):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y*w*3:(y+1)*w*3])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))

def save_sbs(sdl_path, gba_path, out_path):
    sw, sh, sb = read_png_5bit(sdl_path)
    gw, gh, gb = read_ppm_5bit(gba_path)
    assert (sw, sh) == (240, 160) and (gw, gh) == (240, 160)
    w, h = 240, 160
    out = bytearray(w * 3 * h * 3)
    for y in range(h):
        for x in range(w):
            si = (y * w + x) * 3
            s_px = sb[si:si+3]
            g_px = gb[si:si+3]
            if s_px == g_px:
                d_px = b"\x00\x00\x00"
            else:
                dr = abs(s_px[0] - g_px[0])
                dg = abs(s_px[1] - g_px[1])
                db = abs(s_px[2] - g_px[2])
                mag = min(255, max(dr, dg, db) + 80)
                d_px = bytes((255, mag, 0))
            row_off = y * (w * 3) * 3
            out[row_off + x*3 : row_off + x*3 + 3] = s_px
            out[row_off + (w+x)*3 : row_off + (w+x)*3 + 3] = g_px
            out[row_off + (2*w+x)*3 : row_off + (2*w+x)*3 + 3] = d_px
    write_png(out_path, bytes(out), w * 3, h)

def _cmp_one(args):
    k, gk, gba_dir, sdl_dir = args
    gp = os.path.join(gba_dir, f"frame_{gk:04d}.ppm")
    sp = os.path.join(sdl_dir, f"frame_{k:04d}.png")
    if not (os.path.exists(gp) and os.path.exists(sp)):
        return None
    gw, gh, gb = read_ppm_5bit(gp)
    sw, sh, sb = read_png_5bit(sp)
    if (gw, gh) != (240, 160) or (sw, sh) != (240, 160):
        return (k, -1, -1, (gw, gh, sw, sh))
    if gb == sb:
        return (k, 0, 0, None)
    d = 0
    max_c = 0
    for i in range(0, len(gb), 3):
        if gb[i] != sb[i] or gb[i+1] != sb[i+1] or gb[i+2] != sb[i+2]:
            d += 1
            m = max(abs(gb[i]-sb[i]), abs(gb[i+1]-sb[i+1]), abs(gb[i+2]-sb[i+2]))
            if m > max_c:
                max_c = m
    return (k, d, max_c, None)

def main():
    if len(sys.argv) >= 2 and sys.argv[1] == "--sbs":
        save_sbs(sys.argv[2], sys.argv[3], sys.argv[4])
        return
    gba_dir = sys.argv[1]
    sdl_dir = sys.argv[2]
    offset = int(sys.argv[3])
    start_k = int(sys.argv[4])
    end_k = int(sys.argv[5])
    tasks = [(k, k + offset, gba_dir, sdl_dir) for k in range(start_k, end_k + 1)]
    with mp.Pool(8) as pool:
        results = [r for r in pool.map(_cmp_one, tasks, chunksize=64) if r is not None]
    total = len(results)
    exact = sum(1 for _, d, _, _ in results if d == 0)
    spans = []
    cur = None
    for k, d, mc, shape in results:
        if d != 0:
            if cur is None:
                cur = [k, k, d, d, k, mc]
            else:
                cur[1] = k
                if d < cur[2]: cur[2] = d
                if d > cur[3]: cur[3] = d; cur[4] = k
                if mc > cur[5]: cur[5] = mc
        else:
            if cur is not None:
                spans.append(cur)
                cur = None
    if cur is not None:
        spans.append(cur)
    print(f"Compared {total} frames (5-bit BGR555, 240x160): exact={exact} ({100.0*exact/max(1,total):.2f}%), differing={total-exact}")
    print(f"Diff spans ({len(spans)}):")
    for s, e, mind, maxd, maxk, mc in spans:
        print(f"  sdl {s:4d}..{e:4d} ({e-s+1:3d}f): diff_px={mind:5d}..{maxd:5d} max_cdiff={mc:3d} (peak sdl {maxk} / gba {maxk+offset})")

if __name__ == "__main__":
    main()
