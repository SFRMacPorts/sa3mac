#!/usr/bin/env python3
"""Level of the Mac build against the original, per song and per kind of sound channel.

    levels.py [port dir]      default build/audio_audit/port

Both sides go through the same 20 Hz high-pass before measuring (the spectrogram page does the
same), so a constant offset, which cannot be heard, is not counted as loudness. Prints the median
difference per group (sampled only, square only, wave only, noise only, mixed) and every sound
more than 2 dB away from its group. Writes build/audio_audit/report/levels.json.
"""
import array
import collections
import json
import math
import os
import struct
import sys

from fixed_voice_use import names, scan_track
from rom_symbols import ROM_BASE, ROOT, read_rom, song_table

AUDIT = os.path.join(ROOT, "build", "audio_audit")
RATE = 48000
HP = math.exp(-2 * math.pi * 20.0 / RATE)


def channel_kinds(rom):
    out = {}
    for sid, (hdr, ms) in enumerate(song_table(rom)):
        n = rom[hdr]
        if n == 0:
            continue
        group = struct.unpack_from("<I", rom, hdr + 4)[0] - ROM_BASE
        types = set()
        for t in range(n):
            scan_track(rom, struct.unpack_from("<I", rom, hdr + 8 + 4 * t)[0] - ROM_BASE, group, collections.Counter(), types)
        kinds = {("sampled", "square", "square", "wave", "noise")[t] for t in types if t < 5}
        out[sid] = "+".join(sorted(kinds)) if kinds else "none"
    return out


def measure(path):
    """(level dB after the high-pass, sounding seconds) of a float stereo WAV."""
    a = array.array("f")
    body = open(path, "rb").read()[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    acc = 0.0
    last = -1
    for c in (0, 1):
        x1 = y = 0.0
        for i in range(c, len(a), 2):
            x = a[i]
            y = HP * (y + x - x1)
            x1 = x
            acc += y * y
            if (y > 1e-3 or y < -1e-3) and i > last:
                last = i
    if not a:
        return -200.0, 0.0
    rms = math.sqrt(acc / len(a))
    return (20 * math.log10(rms) if rms > 0 else -200.0), (last // 2 + 1) / RATE


def median(v):
    v = sorted(v)
    return v[len(v) // 2] if v else 0.0


def main(argv):
    port = argv[1] if len(argv) > 1 else os.path.join(AUDIT, "port")
    rom = read_rom()
    kinds = channel_kinds(rom)
    nm = names()
    rows = []
    for sid in sorted(kinds):
        g = os.path.join(AUDIT, "gba", "song_%04d.wav" % sid)
        p = os.path.join(port, "song_%04d.wav" % sid)
        if not (os.path.exists(g) and os.path.exists(p)):
            continue
        gl, gs = measure(g)
        pl, ps = measure(p)
        if gl < -100 or pl < -100:
            continue
        rows.append({"id": sid, "name": nm.get(sid, ""), "kind": kinds[sid], "gba": gl, "port": pl, "diff": pl - gl,
                     "gba_len": gs, "port_len": ps})
    groups = collections.defaultdict(list)
    for r in rows:
        groups[r["kind"]].append(r["diff"])
    print("level of the Mac build against the original (dB), by kind of channel used")
    for k in sorted(groups, key=lambda k: -len(groups[k])):
        v = sorted(groups[k])
        print("  %-28s n=%3d  median %+5.2f   range %+5.2f .. %+5.2f" % (k, len(v), median(v), v[0], v[-1]))
    print("more than 2 dB from the median of its kind:")
    for r in rows:
        r["off"] = r["diff"] - median(groups[r["kind"]])
        if abs(r["off"]) > 2:
            print("  %3d %-28s %-22s %+5.1f" % (r["id"], r["name"], r["kind"], r["off"]))
    print("sounding length differs by more than 0.1 s:")
    for r in rows:
        if abs(r["gba_len"] - r["port_len"]) > 0.1:
            print("  %3d %-28s %.2f / %.2f" % (r["id"], r["name"], r["gba_len"], r["port_len"]))
    json.dump(rows, open(os.path.join(AUDIT, "report", "levels.json"), "w"), indent=1)


if __name__ == "__main__":
    main(sys.argv)
