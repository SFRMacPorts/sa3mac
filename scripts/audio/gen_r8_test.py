#!/usr/bin/env python3
"""Makes what the check R8 (AUDIO_PLAN.md R8', scripts/run_checks.sh) plays:

    gen_r8_test.py <out dir>

  <out dir>/mod/              the fixture mod tests/mods/audio_r8 with its tones (installed as a folder)
  <out dir>/zz_audior8.zip    the same, as an archive (installed for the second pass)
The tones: t00.wav .. t34.wav, tone k a sine of 400 + 50 k Hz, amplitude 0.5, 0.6 s at 48000 Hz,
16-bit mono. Nothing here is kept: it all lives under build/."""
import math, os, shutil, struct, sys, zipfile

FIXTURE = "tests/mods/audio_r8"
TONES = 35
RATE = 48000


def wav16(path, samples, rate):
    data = b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * 32767.0))))) for s in samples)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16))
        f.write(b"data" + struct.pack("<I", len(data)) + data)


def main():
    out = sys.argv[1]
    shutil.rmtree(out, ignore_errors=True)
    mod = os.path.join(out, "mod")
    os.makedirs(mod)
    for k in range(TONES):
        hz = 400.0 + 50.0 * k
        wav16(os.path.join(mod, "t%02d.wav" % k), [0.5 * math.sin(2.0 * math.pi * hz * n / RATE) for n in range(int(RATE * 0.6))], RATE)
    for name in ("mod.json", "main.lua"):
        shutil.copy(os.path.join(FIXTURE, name), os.path.join(mod, name))
    with zipfile.ZipFile(os.path.join(out, "zz_audior8.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for name in sorted(os.listdir(mod)):
            z.write(os.path.join(mod, name), name)


if __name__ == "__main__":
    main()
