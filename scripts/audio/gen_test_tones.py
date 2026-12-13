#!/usr/bin/env python3
"""Writes the test sounds of the AUDIOAPI check (AUDIO_PLAN.md R4') into a folder: one sine tone
per supported format, a large silent file for the memory cap, and files that must be refused.
Nothing here is authored sound; the files are made at test time and are never committed.

    scripts/audio/gen_test_tones.py <out dir>

The numbers (frequency, length, level) are the ones the check asserts; keep them in step with
RunHeadlessAudioApi in src/platform/pret_sdl/sdl2.c."""
import math
import os
import struct
import subprocess
import sys

AMP = 0.5


def sine(freq, rate, seconds):
    return [AMP * math.sin(2 * math.pi * freq * n / rate) for n in range(int(rate * seconds))]


def pack(samples, bits, big_endian=False, unsigned8=True):
    out = bytearray()
    for v in samples:
        if bits == 8:
            out.append(int(round(v * 127)) + 128 if unsigned8 else int(round(v * 127)) & 0xFF)
        else:
            n = int(round(v * ((1 << (bits - 1)) - 1)))
            out += n.to_bytes(bits // 8, "big" if big_endian else "little", signed=True)
    return bytes(out)


def wav(path, samples, rate, bits, channels, tag=1):
    data = pack([v for v in samples for _ in range(channels)], bits)
    block = channels * bits // 8
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE")
        f.write(b"fmt " + struct.pack("<IHHIIHH", 16, tag, channels, rate, rate * block, block, bits))
        f.write(b"data" + struct.pack("<I", len(data)) + data)


def extended80(value):
    exponent = 16383 + 63
    mantissa = int(value)
    while mantissa < (1 << 63):
        mantissa <<= 1
        exponent -= 1
    return struct.pack(">HQ", exponent, mantissa)


def aiff(path, samples, rate, bits):
    data = pack(samples, bits, big_endian=True, unsigned8=False)
    comm = struct.pack(">hIh", 1, len(samples), bits) + extended80(rate)
    ssnd = struct.pack(">II", 0, 0) + data
    body = b"AIFF" + b"COMM" + struct.pack(">I", len(comm)) + comm + b"SSND" + struct.pack(">I", len(ssnd)) + ssnd
    with open(path, "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(body)) + body)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    p = lambda name: os.path.join(out, name)
    wav(p("tone_u8.wav"), sine(440, 22050, 0.5), 22050, 8, 1)
    wav(p("tone_s16.wav"), sine(880, 44100, 0.5), 44100, 16, 2)
    wav(p("tone_s24.wav"), sine(1320, 48000, 0.4), 48000, 24, 1)
    wav(p("tone_32k.wav"), sine(660, 32000, 0.25), 32000, 16, 1)
    aiff(p("tone.aif"), sine(550, 44100, 0.5), 44100, 16)
    # Ogg Vorbis: encoded from the same kind of tone by ffmpeg's own encoder (stereo only)
    wav(p("ogg_source.wav"), sine(1000, 44100, 0.5), 44100, 16, 2)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", p("ogg_source.wav"), "-c:a", "vorbis", "-strict", "-2", "-b:a", "160k",
                    p("tone.ogg")], check=True)
    os.remove(p("ogg_source.wav"))
    # 4 MiB once decoded (1048576 frames, mono, 4 bytes each): the memory cap is reached by registering it again and again
    wav(p("big.wav"), [0.0] * 1048576, 8000, 8, 1)
    # files that must be refused, each for its own reason
    with open(p("bad_header.wav"), "wb") as f:
        f.write(b"this is not a sound file at all, just text\n" * 4)
    wav(p("bad_adpcm.wav"), sine(440, 22050, 0.05), 22050, 16, 1, tag=2)
    with open(p("bad_nodata.wav"), "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 28) + b"WAVE" + b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, 22050, 22050, 1, 8))
    with open(p("bad.aif"), "wb") as f:
        f.write(b"FORM" + struct.pack(">I", 4) + b"AIFF")
    with open(p("bad.ogg"), "wb") as f:
        f.write(b"OggS" + bytes(range(256)) * 4)
    with open(p("tone.mp3"), "wb") as f:
        f.write(b"\xff\xfb\x90\x00" * 64)


if __name__ == "__main__":
    main()
