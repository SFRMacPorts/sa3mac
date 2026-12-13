#!/usr/bin/env python3
"""Find dropouts and jumps in a recording.

    gaps.py <file.wav> [from s] [to s]

Lists every stretch of digital silence of 1 ms or more (a queue that ran dry shows up as one inside
a sound) and the largest jumps between neighbouring samples (a cut or a cleared queue shows up as
a jump far above what the sound itself contains).
"""
import array
import sys

RATE = 48000


def main(argv):
    a = array.array("f")
    body = open(argv[1], "rb").read()[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    lo = int(float(argv[2]) * RATE) if len(argv) > 2 else 0
    hi = int(float(argv[3]) * RATE) if len(argv) > 3 else len(a) // 2
    hi = min(hi, len(a) // 2)
    run = 0
    gaps = []
    jumps = []
    prev = a[2 * lo]
    for i in range(lo, hi):
        v = a[2 * i]
        if abs(v) < 1e-7 and abs(a[2 * i + 1]) < 1e-7:
            run += 1
        else:
            if run >= RATE // 1000:
                gaps.append((i - run, run))
            run = 0
        d = abs(v - prev)
        if d > 0.02:
            jumps.append((d, i))
        prev = v
    if run >= RATE // 1000:
        gaps.append((hi - run, run))
    print("%.2f-%.2f s: %d silent stretches of 1 ms or more" % (lo / RATE, hi / RATE, len(gaps)))
    for s, n in gaps:
        print("  silence at %8.3f s for %7.1f ms" % (s / RATE, n * 1000.0 / RATE))
    jumps.sort(reverse=True)
    print("largest jumps between neighbouring samples (full scale = 1):")
    for d, i in jumps[:8]:
        print("  %.4f at %8.3f s" % (d, i / RATE))
    if not jumps:
        print("  none above 0.02")


if __name__ == "__main__":
    main(sys.argv)
