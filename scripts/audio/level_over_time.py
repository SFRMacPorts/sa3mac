#!/usr/bin/env python3
"""Loudness over time of one song id, original game against Mac build, as text.

    level_over_time.py <id> [window ms] [port dir]

One line per window: time, level of the original (dB), level of the Mac build (dB), difference.
Both sides start at their first sample above -60 dB. A constant offset is removed per window.
"""
import array
import math
import os
import sys

from rom_symbols import ROOT

AUDIT = os.path.join(ROOT, "build", "audio_audit")
RATE = 48000


def load(path):
    a = array.array("f")
    body = open(path, "rb").read()[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    mono = [(a[i] + a[i + 1]) * 0.5 for i in range(0, len(a), 2)]
    start = next((i for i, v in enumerate(mono) if abs(v) > 1e-3), 0)
    return mono[start:]


def levels(x, win):
    out = []
    for i in range(0, len(x) - win + 1, win):
        w = x[i:i + win]
        m = sum(w) / win
        r = math.sqrt(sum((v - m) ** 2 for v in w) / win)
        out.append(20 * math.log10(r) if r > 1e-6 else -120.0)
    return out


def main(argv):
    sid = int(argv[1])
    ms = float(argv[2]) if len(argv) > 2 else 10.0
    port = argv[3] if len(argv) > 3 else os.path.join(AUDIT, "port")
    win = int(RATE * ms / 1000)
    g = levels(load(os.path.join(AUDIT, "gba", "song_%04d.wav" % sid)), win)
    p = levels(load(os.path.join(port, "song_%04d.wav" % sid)), win)
    for i in range(max(len(g), len(p))):
        a = g[i] if i < len(g) else -120.0
        b = p[i] if i < len(p) else -120.0
        if a < -90 and b < -90:
            continue
        print("%7.3f  %7.1f  %7.1f  %+6.1f" % (i * ms / 1000, a, b, b - a))


if __name__ == "__main__":
    main(sys.argv)
