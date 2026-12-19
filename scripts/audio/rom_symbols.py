"""Addresses in the original ROM (baserom_sa3.gba) used by the audio audit.

The tree has no symbol file for the original build, so the sound engine entry points are located
here and each one is checked against the first instructions the ROM has at that address. The song
entry points were confirmed from the Sound Test's own calls (SoundTest_TaskMain calls 0x080BA57C to start
and 0x080BA648 to stop the selected song, 0x080BA6B0 to stop everything).
"""
import hashlib
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROM_PATH = os.path.join(ROOT, "baserom_sa3.gba")
SHA1_PATH = os.path.join(ROOT, "sa3.sha1")
ROM_BASE = 0x08000000

# sound data layout (same numbers as scripts/extractors/sound.py)
VG_START = 0x000E3610
VG_END = 0x000EB5D8
KS_START = 0x000EB5D8
KS_END = 0x000EB6EC
CGB_WAVE_START = 0x000EB6EC
CGB_WAVE_END = 0x000EB77C
MPLAY_TABLE_START = 0x000EB77C
SONG_TABLE_START = 0x000EB7AC
SONG_TABLE_END = 0x000ED194
DUMMY_SONG_START = 0x000ED194
SAMPLES_START = 0x000ED198
SAMPLES_END = 0x0026402C
TRACKS_START = 0x0026402C
SOUND_END = 0x002B483C
NUM_SONGS = (SONG_TABLE_END - SONG_TABLE_START) // 8
NUM_VOICES = (VG_END - VG_START) // 12

SOUND_TEST_COUNT = 123  # entries the Sound Test can select (index 0..0x7A)
_SOUND_TEST_HEAD = struct.pack("<9H", 0, 1, 2, 3, 4, 5, 7, 8, 10)  # start of sSoundTestSongIds

# name: (address, first 16-bit words expected there)
_FUNCS = {
    "m4aSongNumStart": (0x080BA57C, (0xB500,)),
    "m4aSongNumStartOrChange": (0x080BA5A8, (0xB500,)),
    "m4aSongNumStartOrContinue": (0x080BA5F4, (0xB500,)),
    "m4aSongNumStop": (0x080BA648, (0xB500,)),
    "m4aSongNumContinue": (0x080BA67C, (0xB500,)),
    "m4aMPlayAllStop": (0x080BA6B0, (0xB530,)),
    "m4aMPlayContinue": (0x080BA6DC, (0xB500,)),
    "m4aMPlayAllContinue": (0x080BA6E8, (0xB530,)),
    "m4aMPlayFadeOut": (0x080BA714, (0xB500, 0x0409, 0x0C09)),
    "m4aMPlayFadeOutTemporarily": (0x080BA724, (0x1C02, 0x0409, 0x0C09, 0x6B53)),
    "m4aMPlayFadeIn": (0x080BA744, (0x1C02, 0x0409, 0x0C09, 0x6B53)),
    "m4aMPlayTempoControl": (0x080BB4FC, (0xB510, 0x1C02, 0x0409, 0x0C09)),
}

# song-number entry points must each load the player table and the song table from their literal pool
_SONG_FUNCS = ("m4aSongNumStart", "m4aSongNumStartOrChange", "m4aSongNumStartOrContinue", "m4aSongNumStop", "m4aSongNumContinue")


def read_rom(verify=True):
    data = open(ROM_PATH, "rb").read()
    if verify:
        want = open(SHA1_PATH).read().split()[0].lower()
        got = hashlib.sha1(data).hexdigest()
        if got != want:
            raise SystemExit("baserom_sa3.gba does not match sa3.sha1 (%s != %s)" % (got, want))
    return data


def fn_addresses(rom=None):
    rom = rom or read_rom()
    out = {}
    for name, (addr, words) in _FUNCS.items():
        off = addr - ROM_BASE
        got = struct.unpack_from("<%dH" % len(words), rom, off)
        if got != words:
            raise SystemExit("%s: unexpected code at 0x%08X" % (name, addr))
        out[name] = addr
    pool = struct.pack("<II", ROM_BASE + MPLAY_TABLE_START, ROM_BASE + SONG_TABLE_START)
    starts = sorted(_FUNCS[n][0] - ROM_BASE for n in _SONG_FUNCS) + [_FUNCS["m4aMPlayAllStop"][0] - ROM_BASE]
    for a, b in zip(starts, starts[1:]):
        if rom.find(pool, a, b) < 0:
            raise SystemExit("song entry point at 0x%06X does not reference the song table" % a)
    return out


def player_ram(rom=None):
    """[(info address, track array address, track count)] for BGM, SE1, SE2, SE3."""
    rom = rom or read_rom()
    return [struct.unpack_from("<IIH", rom, MPLAY_TABLE_START + i * 12) for i in range(4)]


def song_table(rom=None):
    """[(header ROM offset, player index)] for every song id."""
    rom = rom or read_rom()
    out = []
    for i in range(NUM_SONGS):
        ptr, ms, _ = struct.unpack_from("<IHH", rom, SONG_TABLE_START + i * 8)
        out.append((ptr - ROM_BASE, ms))
    return out


def sound_test_ids(rom=None):
    """Song ids the Sound Test can play, in menu order (the ROM's sSoundTestSongIds)."""
    rom = rom or read_rom()
    off = rom.find(_SOUND_TEST_HEAD)
    if off < 0 or rom.find(_SOUND_TEST_HEAD, off + 1) >= 0:
        raise SystemExit("cannot locate the Sound Test song list in the ROM")
    return list(struct.unpack_from("<%dH" % SOUND_TEST_COUNT, rom, off))


if __name__ == "__main__":
    print("sound test ids:", sound_test_ids())
    for k, v in fn_addresses().items():
        print("%-28s 0x%08X" % (k, v))
    for row in player_ram():
        print("player info=0x%08X tracks=0x%08X n=%d" % row)
