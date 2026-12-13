#!/usr/bin/env python3
"""List the songs that play a fixed-rate instrument at a pitch other than its native one.

On the GBA a fixed-rate voice (tone type bit 3) always plays one stored sample per mixed sample,
whatever key, bend or tune is requested. A mixer that transposes such a voice is right only at
key 60 with no bend. This reads the ROM's songs and reports where that is not the case.

    fixed_voice_use.py            summary and per-song list
"""
import collections
import re
import struct
import sys

from rom_symbols import ROM_BASE, ROOT, read_rom, song_table


def voice(rom, group, idx):
    return struct.unpack_from("<BBBBII", rom, group + idx * 12)


def resolve(rom, group, prog, key):
    """(type, played key) of the voice that sounds for this program and key."""
    t, vkey, _, _, w1, w2 = voice(rom, group, prog)
    if t == 0x40:  # key split
        sub = rom[w2 - ROM_BASE + key]
        t, vkey, _, _, w1, w2 = voice(rom, w1 - ROM_BASE, sub)
        return t, key
    if t == 0x80:  # rhythm set: the entry's own key is played
        t, vkey, _, _, w1, w2 = voice(rom, w1 - ROM_BASE, key)
        return t, vkey
    return t, key


def scan_track(rom, pos, group, out, types=None):
    prog = 0
    shift = 0
    last = 0
    key = 60
    bend = tune = False
    for _ in range(200000):
        b = rom[pos]
        if b >= 0x80:
            pos += 1
            cmd = b
            if cmd >= 0xBD:
                last = cmd
        else:
            cmd = last
        if cmd == 0xB1 or cmd == 0:
            break
        if cmd < 0xB1:
            continue  # wait
        if cmd in (0xB2, 0xB3):
            pos += 4
        elif cmd == 0xB5:
            pos += 5
        elif cmd in (0xB4, 0xB6):
            pass
        elif cmd == 0xB9:
            pos += 3
        elif cmd == 0xBC:
            shift = struct.unpack_from("<b", rom, pos)[0]
            pos += 1
        elif cmd == 0xBD:
            prog = rom[pos]
            pos += 1
        elif cmd == 0xC0:
            bend = bend or rom[pos] != 0x40
            pos += 1
        elif cmd == 0xC8:
            tune = tune or rom[pos] != 0x40
            pos += 1
        elif cmd == 0xCD:
            pos += 2
        elif 0xBA <= cmd <= 0xCC:
            pos += 1
        elif cmd == 0xCE:
            if rom[pos] < 0x80:
                pos += 1
        elif cmd >= 0xCF:
            if rom[pos] < 0x80:
                key = rom[pos]
                pos += 1
                if rom[pos] < 0x80:
                    pos += 1
                    if rom[pos] < 0x80:
                        pos += 1
            try:
                t, played = resolve(rom, group, prog, key)
            except (struct.error, IndexError):
                continue
            if types is not None:
                types.add(t & 7)  # 0 sampled, 1 / 2 square, 3 wave, 4 noise
            if t & 8 and not t & 7:
                out[(played + (0 if False else shift), bend, tune)] += 1
    return out


def names():
    out = {}
    for line in open(ROOT + "/include/constants/songs.h"):
        m = re.match(r"\s*#define\s+((?:MUS|SE|VOICE)\w+)\s+(0x[0-9A-Fa-f]+|\d+)", line)
        if m:
            out.setdefault(int(m.group(2), 0), m.group(1))
    return out


def main():
    rom = read_rom()
    nm = names()
    total = collections.Counter()
    rows = []
    for sid, (hdr, ms) in enumerate(song_table(rom)):
        n = rom[hdr]
        if n == 0:
            continue
        group = struct.unpack_from("<I", rom, hdr + 4)[0] - ROM_BASE
        use = collections.Counter()
        for t in range(n):
            scan_track(rom, struct.unpack_from("<I", rom, hdr + 8 + 4 * t)[0] - ROM_BASE, group, use)
        if not use:
            continue
        total.update(use)
        off = sum(c for (k, b, tu), c in use.items() if k != 60 or b or tu)
        rows.append((sid, ms, sum(use.values()), off, sorted({k for (k, b, tu) in use if k != 60}),
                     any(b for (k, b, tu) in use), any(tu for (k, b, tu) in use)))
    notes = sum(total.values())
    wrong = sum(c for (k, b, tu), c in total.items() if k != 60 or b or tu)
    print("songs that use a fixed-rate voice: %d" % len(rows))
    print("notes on fixed-rate voices: %d; at key 60 with no bend or tune: %d; otherwise: %d" % (notes, notes - wrong, wrong))
    print("keys used (key: notes):", dict(sorted(collections.Counter({k: 0 for k, _, _ in total}).items())) and
          dict(sorted((k, sum(c for (kk, b, tu), c in total.items() if kk == k)) for k in {k for k, _, _ in total})))
    print("\nsongs with at least one such note (id, player, notes on fixed voices, of which off-pitch, keys, bend, tune):")
    for sid, ms, n, off, keys, b, tu in rows:
        if off:
            print("  %4d %-34s player %d  %5d notes  %5d off  keys %s%s%s"
                  % (sid, nm.get(sid, ""), ms, n, off, keys, "  bend" if b else "", "  tune" if tu else ""))


if __name__ == "__main__":
    main()
