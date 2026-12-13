#!/usr/bin/env python3
"""List the separate sounds in a recording: start time, length, level, constant offset.

    bursts.py <file.wav> [gap ms] [from s] [to s]

A sound ends where the signal stays below -66 dB for the gap (default 40 ms). Used on recordings of
the windowed Mac build to see whether menu cues arrive whole, cut, or bunched together.
"""
import array
import math
import sys

RATE = 48000


def main(argv):
    a = array.array("f")
    body = open(argv[1], "rb").read()[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    gap = int(RATE * (float(argv[2]) if len(argv) > 2 else 40.0) / 1000)
    lo = int(float(argv[3]) * RATE) if len(argv) > 3 else 0
    hi = int(float(argv[4]) * RATE) if len(argv) > 4 else len(a) // 2
    m = [(a[2 * i] + a[2 * i + 1]) * 0.5 for i in range(lo, min(hi, len(a) // 2))]
    start = None
    quiet = 0
    out = []
    for i, v in enumerate(m):
        if abs(v) > 5e-4:
            if start is None:
                start = i
            last = i
            quiet = 0
        elif start is not None:
            quiet += 1
            if quiet >= gap:
                out.append((start, last))
                start = None
    if start is not None:
        out.append((start, last))
    print("recording %.2f s, %d sounds" % (len(a) / 2 / RATE, len(out)))
    for s, e in out:
        w = m[s:e + 1]
        mean = sum(w) / len(w)
        rms = math.sqrt(sum((v - mean) ** 2 for v in w) / len(w))
        print("  %8.3f s  %6.3f s  %6.1f dB  offset %+.4f" % ((lo + s) / RATE, len(w) / RATE, 20 * math.log10(max(rms, 1e-9)), mean))


if __name__ == "__main__":
    main(sys.argv)
