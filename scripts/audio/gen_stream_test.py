#!/usr/bin/env python3
"""Makes what the check AUDIOSTREAM (AUDIO_PLAN.md R6', scripts/run_checks.sh) plays:

    gen_stream_test.py <out dir> <sound dir>

  <out dir>/zz_audiostream.zip   the fixture mod tests/mods/audio_stream with its test sounds, as
                                 an archive (the check loads every stream from the archive)
  <out dir>/loop.wav             the same loop.wav as in the archive, for the sample-exact compare
  <sound dir>                    a copy of the game's sound files in which the song of MUS_1_UP is
                                 a .wav (880 Hz, 1 s); the game is pointed at it with SA3_SOUND_DIR
Sine tones and noise only; the .ogg files through ffmpeg's own encoder. Nothing here is kept: it
all lives under build/."""
import json, math, os, re, shutil, struct, subprocess, sys, zipfile

SOUND_SRC = "extracted/assets/sound"
FIXTURE = "tests/mods/audio_stream"


def sine(freq, rate, seconds, amp=0.5):
    return [amp * math.sin(2.0 * math.pi * freq * n / rate) for n in range(int(round(rate * seconds)))]


def wav16(path, samples, rate, channels):
    data = b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * 32767.0))))) * channels for s in samples)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * channels * 2,
                                                                                         channels * 2, 16))
        f.write(b"data" + struct.pack("<I", len(data)) + data)


def ogg(path, samples, rate):
    source = path + ".src.wav"
    wav16(source, samples, rate, 2)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", source, "-c:a", "vorbis", "-strict", "-2", "-b:a", "160k", path], check=True)
    os.remove(source)


def number_of(constant):
    text = open("include/constants/songs.h", encoding="utf-8").read()
    return int(re.search(r"#define\s+%s\s+(0[xX][0-9A-Fa-f]+|\d+)" % re.escape(constant), text).group(1), 0)


def main():
    out, sound = sys.argv[1], sys.argv[2]
    shutil.rmtree(out, ignore_errors=True)
    mod = os.path.join(out, "mod")
    os.makedirs(mod)
    p = lambda name: os.path.join(mod, name)

    # the stage's song: 1 s at 440 Hz, then 660 Hz; the check loops 1 s .. 3 s, so after the
    # first second only 660 Hz is ever heard. 0.2 s more than the loop needs: an encoder may
    # shorten the end.
    ogg(p("stage.ogg"), sine(440, 44100, 1.0) + sine(660, 44100, 2.2), 44100)
    wav16(p("none.wav"), sine(550, 48000, 2.0), 48000, 1)  # speed_up = "none"
    wav16(p("slow.wav"), sine(330, 48000, 2.0), 48000, 1)  # speed_up = { cue = fast }
    wav16(p("fast.wav"), sine(990, 48000, 1.0), 48000, 1)
    wav16(p("jingle.wav"), sine(880, 48000, 0.6), 48000, 1)  # played once (push)
    ogg(p("late.ogg"), sine(770, 44100, 1.2), 44100)  # registered after the unpacked copies are deleted
    # exact loop, .wav: noise, every sample different from its neighbours and none zero
    seed, noise = 12345, []
    for _ in range(24000):
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        value = ((seed >> 8) % 16001 - 8000) / 32767.0
        noise.append(value if value != 0.0 else 1.0 / 32767.0)
    wav16(p("loop.wav"), noise, 48000, 1)
    shutil.copy(p("loop.wav"), os.path.join(out, "loop.wav"))
    # exact loop, .ogg: a rising tone, so that no two places of the file sound alike
    chirp = [0.5 * math.sin(2.0 * math.pi * (300.0 * t + 900.0 * t * t)) for t in (n / 48000.0 for n in range(28800))]
    ogg(p("loop.ogg"), chirp, 48000)
    # formats a stream does not take (the name decides; the contents are never read as sound)
    for name in ("tone.aif", "tone.mp3"):
        with open(p(name), "wb") as f:
            f.write(b"not a stream")
    for name in ("mod.json", "main.lua"):
        shutil.copy(os.path.join(FIXTURE, name), p(name))
    with zipfile.ZipFile(os.path.join(out, "zz_audiostream.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for name in sorted(os.listdir(mod)):
            z.write(p(name), name)

    # the game's sound files, with the 1-up jingle as a .wav
    shutil.rmtree(sound, ignore_errors=True)
    shutil.copytree(SOUND_SRC, sound)
    songs = json.load(open(os.path.join(sound, "songs.json")))
    wav16(os.path.join(sound, "songs", "test_jingle.wav"), sine(880, 48000, 1.0), 48000, 1)
    songs["songs"][number_of("MUS_1_UP")]["file"] = "songs/test_jingle.wav"
    json.dump(songs, open(os.path.join(sound, "songs.json"), "w"))
    print("made", out, "and", sound)


if __name__ == "__main__":
    main()
