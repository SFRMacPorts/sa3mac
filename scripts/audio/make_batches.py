#!/usr/bin/env python3
"""Write the emulator batch tables: every song id played on its own from the Sound Test state.

    make_batches.py [first] [last]   ->  build/audio_audit/emu/batches/bNN.lua  (+ batches.json)

Music-player songs are recorded for 15 s, everything else for 3 s (the Mac build's dump uses the
same lengths). A batch is at most about ten minutes of emulated time, one recording each.
"""
import json
import os
import sys

from rom_symbols import ROOT, fn_addresses, read_rom, song_table

MUSIC_FRAMES = 900
EFFECT_FRAMES = 180
EMPTY_FRAMES = 60  # song ids whose header has no tracks
GAP_FRAMES = 30
SYNC_SONG = 106
BATCH_FRAMES = 10 * 60 * 60


def main(argv):
    rom = read_rom()
    first = int(argv[1]) if len(argv) > 1 else 0
    last = int(argv[2]) if len(argv) > 2 else 828
    songs = song_table(rom)
    fn = fn_addresses(rom)
    out_dir = os.path.join(ROOT, "build", "audio_audit", "emu", "batches")
    os.makedirs(out_dir, exist_ok=True)
    batches, cur, cur_frames = [], [], 0
    for sid in range(first, last + 1):
        frames = MUSIC_FRAMES if songs[sid][1] == 0 else EFFECT_FRAMES
        if rom[songs[sid][0]] == 0:
            frames = EMPTY_FRAMES
        if cur and cur_frames + frames + GAP_FRAMES > BATCH_FRAMES:
            batches.append(cur)
            cur, cur_frames = [], 0
        cur.append((sid, frames))
        cur_frames += frames + GAP_FRAMES
    if cur:
        batches.append(cur)
    index = []
    for n, cases in enumerate(batches):
        name = "b%02d" % n
        emu = os.path.join(ROOT, "build", "audio_audit", "emu")
        lines = ["return {", '  batch = "%s",' % name, '  out_dir = "%s/%s",' % (emu, name),
                 '  state = "%s/states/soundtest.ss",' % emu,
                 "  fn_addr = { m4aSongNumStart = 0x%08X }," % fn["m4aSongNumStart"],
                 "  sync_song = %d, lead_frames = 120, sync_frames = 90, gap_frames = %d," % (SYNC_SONG, GAP_FRAMES),
                 "  cases = {"]
        for sid, frames in cases:
            lines.append('    { id = "song_%04d", steps = { {"call", "m4aSongNumStart", %d, 0}, {"wait", %d} } },' % (sid, sid, frames))
        lines += ["  },", "}"]
        path = os.path.join(out_dir, name + ".lua")
        open(path, "w").write("\n".join(lines) + "\n")
        secs = sum(f + GAP_FRAMES for _, f in cases) / 59.7275 + 4
        index.append({"batch": name, "table": path, "first": cases[0][0], "last": cases[-1][0], "seconds": round(secs)})
    json.dump(index, open(os.path.join(out_dir, "batches.json"), "w"), indent=1)
    for b in index:
        print("%s songs %d-%d  %d s" % (b["batch"], b["first"], b["last"], b["seconds"]))


if __name__ == "__main__":
    main(sys.argv)
