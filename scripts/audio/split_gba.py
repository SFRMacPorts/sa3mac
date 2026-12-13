#!/usr/bin/env python3
"""Cut the external recordings of mGBA (build/audio_audit/emu/bNN.wav) into one WAV per song id.

    split_gba.py [batch ...]     ->  build/audio_audit/gba/song_NNNN.wav  (32-bit float stereo 48 kHz)

Each batch starts with a sync cue; markers.json (written by mgba_capture.lua) gives every case's
start frame counted from that cue. The cut point is predicted from the frame count and then moved
to the sound's real onset when one is found near it, so drift over a batch does not add up.
"""
import array
import json
import os
import struct
import sys

from rom_symbols import ROOT

RATE = 48000
# Samples of recording per emulated frame. mGBA paces the game to the display, 60 frames a second,
# not to the console's 59.7275 (measured 2026-12-12: every batch fits a rate 0.45 % fast and no
# other). The recording is therefore 0.46 % faster and higher than hardware, the same as the Mac
# build, which also produces one frame of sound per 1/60 s.
SPF = RATE / 60.0
EPS = 1e-4
EMU = os.path.join(ROOT, "build", "audio_audit", "emu")
OUT = os.path.join(ROOT, "build", "audio_audit", "gba")


def read_wav(path):
    data = open(path, "rb").read()
    a = array.array("f")
    body = data[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    return a


def write_wav(path, samples):
    body = samples.tobytes()
    hdr = b"RIFF" + struct.pack("<I", 36 + len(body)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 3, 2, RATE, RATE * 8, 8, 32)
    open(path, "wb").write(hdr + b"data" + struct.pack("<I", len(body)) + body)


def first_sound(a, lo, hi):
    """Index (in frames) of the first non-silent sample frame in [lo, hi), or -1."""
    lo = max(lo, 0)
    hi = min(hi, len(a) // 2)
    for i in range(lo, hi):
        if abs(a[2 * i]) > EPS or abs(a[2 * i + 1]) > EPS:
            return i
    return -1


BLOCK = 480  # 10 ms


def onsets_after_silence(a, min_silence=0.3):
    """Sample-frame indices where sound starts after at least min_silence seconds of digital silence."""
    out = []
    quiet = int(min_silence * RATE / BLOCK)  # the recording starts in silence
    need = quiet
    for blk in range(0, len(a) // 2 // BLOCK):
        seg = a[2 * blk * BLOCK : 2 * (blk + 1) * BLOCK]
        loud = max(seg) > EPS or min(seg) < -EPS
        if loud:
            if quiet >= need:
                out.append(first_sound(a, blk * BLOCK, (blk + 1) * BLOCK))
            quiet = 0
        else:
            quiet += 1
    return out


def split(batch):
    a = read_wav(os.path.join(EMU, batch + ".wav"))
    markers = json.load(open(os.path.join(EMU, batch, "markers.json")))
    onsets = onsets_after_silence(a)
    if not onsets:
        raise SystemExit("%s: recording is silent" % batch)
    # The sync cue is the onset followed by the first case about two seconds later; anything before
    # it is the tail of whatever the emulator was still playing when the recorder started.
    first = markers["cases"][0]["start"] * SPF
    cue = next((o for o in onsets if any(abs(q - o - first) < 0.3 * RATE for q in onsets)), onsets[0])
    onsets = [o for o in onsets if o >= cue]
    drift = 0.0
    found = 0
    worst = 0.0
    for c in markers["cases"]:
        if c["error"]:
            print("%s %s: %s" % (batch, c["id"], c["error"]))
        frames = c["end"] - c["start"]
        pred = int(cue + c["start"] * SPF + drift)
        near = [o for o in onsets[1:] if abs(o - pred) < 0.25 * RATE]
        if near:
            start = min(near, key=lambda o: abs(o - pred))
            worst = max(worst, abs(start - pred) / RATE)
            drift += start - pred
            found += 1
        else:
            start = pred
        start = max(start - 32, 0)
        n = int(frames * SPF)
        write_wav(os.path.join(OUT, c["id"] + ".wav"), a[2 * start : 2 * (start + n)])
    print("%s: %d cases, %d aligned by onset, total drift %.2f s, largest single correction %.3f s"
          % (batch, len(markers["cases"]), found, drift / RATE, worst))


def main(argv):
    os.makedirs(OUT, exist_ok=True)
    batches = argv[1:] or sorted(f[:-4] for f in os.listdir(os.path.join(EMU, "batches")) if f.endswith(".lua"))
    for b in batches:
        split(b)


if __name__ == "__main__":
    main(sys.argv)
