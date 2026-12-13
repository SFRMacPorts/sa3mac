#!/usr/bin/env python3
"""Makes a copy of the game's sound files with two of them exchanged for test tones, for the
check SOUNDFILES (scripts/run_checks.sh):

    make_sound_test_dir.py <tones dir> <out dir>

  - the song of SE_SELECT becomes a .wav (tone_32k.wav: 660 Hz, 0.25 s)
  - the sample the voice clip VOICE__SONIC__WHOA plays becomes an .ogg (tone.ogg: 1000 Hz)
The game is pointed at the copy with SA3_SOUND_DIR. Nothing here is kept: it lives under build/."""
import json, os, re, shutil, sys

SRC = "extracted/assets/sound"


def number_of(constant):
    text = open("include/constants/songs.h", encoding="utf-8").read()
    m = re.search(r"#define\s+%s\s+(0[xX][0-9A-Fa-f]+|\d+)" % re.escape(constant), text)
    return int(m.group(1), 0)


def main():
    tones, out = sys.argv[1], sys.argv[2]
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(SRC, out)
    songs = json.load(open(os.path.join(out, "songs.json")))
    voices = json.load(open(os.path.join(out, "voices.json")))
    samples = json.load(open(os.path.join(out, "samples.json")))

    # the sample the voice clip's first note plays
    clip = songs["songs"][number_of("VOICE__SONIC__WHOA")]
    song = json.load(open(os.path.join(out, clip["file"])))
    voice = next(int(line.split()[1]) for line in song["data"] if line.startswith("VOICE "))
    key = next(int(line.split()[1]) for line in song["data"] if re.match(r"N\d+ \d+", line))
    entry = voices["voices"][song["voices"] + voice]
    if entry["type"] == 0x80:
        entry = voices["voices"][entry["voices"] + key]
    elif entry["type"] == 0x40:
        entry = voices["voices"][entry["voices"] + voices["keysplit"][entry["keysplit"] + key]]
    name = entry["sample"]
    shutil.copy(os.path.join(tones, "tone.ogg"), os.path.join(out, "samples", "test_tone.ogg"))
    for row in samples:
        if row["name"] == name:
            row["file"] = "samples/test_tone.ogg"
    json.dump(samples, open(os.path.join(out, "samples.json"), "w"))

    shutil.copy(os.path.join(tones, "tone_32k.wav"), os.path.join(out, "songs", "test_tone.wav"))
    songs["songs"][number_of("SE_SELECT")]["file"] = "songs/test_tone.wav"
    json.dump(songs, open(os.path.join(out, "songs.json"), "w"))
    print("sample exchanged:", name)


if __name__ == "__main__":
    main()
