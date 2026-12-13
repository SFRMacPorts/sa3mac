"""Extractor for the game's sound: samples, voices and songs, as files the game loads at run time.

Nothing here becomes C. Written under <assets>/sound/:
  samples/sample_NNN.wav  every sampled instrument and effect, 8-bit mono PCM
  samples.json            per sample: the exact pitch value, loop point and the bytes after the end
  voices.json             the instrument table (which sample / wave / square or noise setting,
                          envelope, key splits and drum kits)
  songs/NNN_name.json     one file per song: the commands of the game's sequencer, as text
  songs.json              the song table: for each of the game's sound numbers, its file and the
                          sequencer player it runs on; and the four players
The game (src/platform/shared/audio/sound_store.c) builds its tables in RAM from these files.
A song's "file" may be changed to a .wav or .ogg: that sound is then played instead."""

import json
import re

import struct
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

from extractors.common import write_bytes_if_changed, write_if_changed

ROM_BASE = 0x08000000

VG_START = 0x000E3610
VG_END = 0x000EB5D8
KS_START = 0x000EB5D8
KS_END = 0x000EB6EC
CGB_WAVE_START = 0x000EB6EC
CGB_WAVE_END = 0x000EB77C
MPLAY_TABLE_START = 0x000EB77C
MPLAY_TABLE_END = 0x000EB7AC
SONG_TABLE_START = 0x000EB7AC
SONG_TABLE_END = 0x000ED194
DUMMY_SONG_START = 0x000ED194
DUMMY_SONG_END = 0x000ED198
SAMPLES_START = 0x000ED198
SAMPLES_END = 0x0026402C
TRACKS_START = 0x0026402C
SOUND_END = 0x002B483C
SONG117_OFF = 0x002AF3D4

NUM_VOICEGROUPS = (VG_END - VG_START) // 12
NUM_SONGS = (SONG_TABLE_END - SONG_TABLE_START) // 8

CLOCK_TABLE = [
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x1C, 0x1E, 0x20, 0x24, 0x28, 0x2A, 0x2C, 0x30, 0x34,
    0x36, 0x38, 0x3C, 0x40, 0x42, 0x44, 0x48, 0x4C, 0x4E, 0x50, 0x54, 0x58, 0x5A, 0x5C, 0x60,
]

# One-argument commands. The names are those of the sequencer's own song sources.
ONE_ARG = {
    0xBA: "PRIO", 0xBB: "TEMPO", 0xBC: "KEYSH", 0xBD: "VOICE", 0xBE: "VOL", 0xBF: "PAN", 0xC0: "BEND",
    0xC1: "BENDR", 0xC2: "LFOS", 0xC3: "LFODL", 0xC4: "MOD", 0xC5: "MODT", 0xC8: "TUNE",
}
# Commands the sequencer treats as "end of track" besides FINE itself.
ALSO_FINE = (0xB6, 0xB7, 0xB8, 0xC6, 0xC7, 0xC9, 0xCA, 0xCB)


def _collect_sample_offsets(rom: bytes) -> List[int]:
    sample_offs: Set[int] = set()
    for i in range(NUM_VOICEGROUPS):
        off = VG_START + i * 12
        t, _, _, _, w1, _ = struct.unpack_from("<BBBBII", rom, off)
        if t not in (0x40, 0x80) and (t & 0x7) in (0, 3):
            if (ROM_BASE + SAMPLES_START) <= w1 < (ROM_BASE + SAMPLES_END):
                sample_offs.add(w1 - ROM_BASE)
    sorted_samples = sorted(sample_offs)
    assert sorted_samples and sorted_samples[0] == SAMPLES_START
    assert all(o % 4 == 0 for o in sorted_samples)
    return sorted_samples


def _is_track_ptr(val: int) -> bool:
    return (ROM_BASE + TRACKS_START) <= val < (ROM_BASE + SOUND_END)


def _decode_song(rom: bytes, hdr: int) -> dict:
    """The commands a song can reach, in the order they lie in the ROM, as text.

    A byte below 0x80 where a command is expected repeats the last command that takes
    arguments ("running status", kept by the sequencer for commands from 0xBD up). The text
    names the command every time, which plays the same."""
    track_count, block_count, priority, reverb = rom[hdr : hdr + 4]
    vg = struct.unpack_from("<I", rom, hdr + 4)[0] - ROM_BASE
    assert VG_START <= vg < VG_END and (vg - VG_START) % 12 == 0
    starts = [struct.unpack_from("<I", rom, hdr + 8 + t * 4)[0] for t in range(track_count)]
    assert all(_is_track_ptr(v) for v in starts)
    starts = [v - ROM_BASE for v in starts]

    events: Dict[int, Tuple[str, Optional[int]]] = {}  # where -> (text, where it jumps to)
    seen: Set[Tuple[int, int]] = set()
    targets: Set[int] = set(starts)
    queue: List[Tuple[int, int]] = [(pc, 0) for pc in starts]

    def put(pc: int, text: str, target: Optional[int] = None) -> None:
        if pc in events:
            assert events[pc] == (text, target), f"0x{pc:06X} reads as two different commands"
        events[pc] = (text, target)

    def pointer(at: int) -> int:
        val = struct.unpack_from("<I", rom, at)[0]
        assert _is_track_ptr(val), f"bad track address 0x{val:08X} at 0x{at:06X}"
        targets.add(val - ROM_BASE)
        return val - ROM_BASE

    while queue:
        pc, running = queue.pop()
        while (pc, running) not in seen:
            assert TRACKS_START <= pc < SOUND_END
            seen.add((pc, running))
            at = pc
            op = rom[pc]
            if op >= 0x80:
                pc += 1
                if op >= 0xBD:
                    running = op
            else:
                op = running
                assert op >= 0xBD, f"argument byte without a command at 0x{pc:06X}"

            def args(most: int) -> List[int]:
                nonlocal pc
                out: List[int] = []
                while len(out) < most and rom[pc] < 0x80:
                    out.append(rom[pc])
                    pc += 1
                return out

            if op >= 0xCF:
                name = "TIE" if op == 0xCF else f"N{CLOCK_TABLE[op - 0xCF]}"
                put(at, " ".join([name] + [str(v) for v in args(3)]))
            elif op < 0xB1:
                put(at, f"W{CLOCK_TABLE[op - 0x80]}")
            elif op == 0xB1 or op in ALSO_FINE:
                put(at, "FINE")
                break
            elif op == 0xB2:
                target = pointer(pc)
                put(at, "GOTO", target)
                queue.append((target, running))
                break
            elif op == 0xB3:
                target = pointer(pc)
                put(at, "PATT", target)
                queue.append((target, running))
                pc += 4
            elif op == 0xB4:
                put(at, "PEND")
            elif op == 0xB5:
                count = rom[pc]
                target = pointer(pc + 1)
                put(at, f"REPT {count}", target)
                queue.append((target, running))
                if count == 0:
                    break
                pc += 5
            elif op == 0xB9:
                kind, addr, data = rom[pc : pc + 3]
                pc += 3
                if 6 <= kind <= 17:  # the conditional forms jump when the condition holds
                    target = pointer(pc)
                    put(at, f"MEMACC {kind} {addr} {data}", target)
                    queue.append((target, running))
                    pc += 4
                else:
                    put(at, f"MEMACC {kind} {addr} {data}")
            elif op in ONE_ARG:
                put(at, f"{ONE_ARG[op]} {rom[pc]}")
                pc += 1
            elif op == 0xCC:
                put(at, f"PORT {rom[pc]} {rom[pc + 1]}")
                pc += 2
            elif op == 0xCD:
                sub = rom[pc]
                assert sub in (4, 5, 6, 7, 8, 9, 10, 11), f"XCMD {sub} at 0x{at:06X} is not one this game is known to use"
                put(at, f"XCMD {sub} {rom[pc + 1]}")
                pc += 2
            elif op == 0xCE:
                put(at, " ".join(["EOT"] + [str(v) for v in args(1)]))
            else:
                raise RuntimeError(f"unknown command 0x{op:02X} at 0x{at:06X}")

    assert all(t in events for t in targets), "a jump lands inside a command"
    order = sorted(targets)
    label = {}
    for pc in order:
        label[pc] = f"t{starts.index(pc)}" if pc in starts else f"L{sum(1 for o in order if o < pc and o not in starts)}"
    data: List[str] = []
    for pc in sorted(events):
        if pc in label:
            data.append(":" + label[pc])
        text, target = events[pc]
        data.append(text if target is None else f"{text} {label[target]}")
    return {
        "priority": priority,
        "reverb": reverb,
        "block_count": block_count,
        "voices": (vg - VG_START) // 12,
        "tracks": [label[pc] for pc in starts],
        "data": data,
    }


def _wav_bytes(rate: int, signed: bytes, loop: Optional[Tuple[int, int]]) -> bytes:
    """8-bit mono PCM. A .wav holds 8-bit sound unsigned; the loop is in a `smpl` chunk for editors."""
    pcm = bytes(b ^ 0x80 for b in signed)
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate, 1, 8)
    chunks += b"data" + struct.pack("<I", len(pcm)) + pcm + (b"\x00" if len(pcm) & 1 else b"")
    if loop is not None:
        period = 1000000000 // max(rate, 1)
        chunks += b"smpl" + struct.pack("<I9I6I", 60, 0, 0, period, 60, 0, 0, 0, 1, 0, 0, 0, loop[0], loop[1], 0, 0)
    return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks


def _song_names() -> Dict[int, str]:
    names: Dict[int, str] = {}
    try:
        text = Path("include/constants/songs.h").read_text(encoding="utf-8")
    except OSError:
        return names
    for m in re.finditer(r"#define\s+((?:MUS|SE|VOICE)_[A-Z0-9_]*)\s+(0[xX][0-9A-Fa-f]+|\d+)U?\b", text):
        names.setdefault(int(m.group(2), 0), re.sub(r"_+", "_", m.group(1).lower()))
    return names


def _dump(value) -> str:
    return json.dumps(value, separators=(", ", ": "))


def extract_sound(rom: bytes, assets_dir: Path = Path("extracted/assets")) -> None:
    assert (VG_END - VG_START) % 12 == 0
    assert (SONG_TABLE_END - SONG_TABLE_START) % 8 == 0
    out = assets_dir / "sound"

    # ---- samples ----
    sample_offs = _collect_sample_offsets(rom)
    sample_name = {off: f"sample_{i:03d}" for i, off in enumerate(sample_offs)}
    rows = []
    for i, off in enumerate(sample_offs):
        end = sample_offs[i + 1] if i + 1 < len(sample_offs) else SAMPLES_END
        kind, status, freq, loop_start, size = struct.unpack_from("<HHIII", rom, off)
        assert kind == 0 and status in (0, 0x4000), f"sample at 0x{off:06X}: type {kind}, status 0x{status:X}"
        assert off + 16 + size <= end and loop_start <= size
        looped = status == 0x4000
        name = sample_name[off]
        rate = (freq + 512) // 1024
        write_bytes_if_changed(
            out / "samples" / f"{name}.wav",
            _wav_bytes(rate, rom[off + 16 : off + 16 + size], (loop_start, size - 1) if looped and size > 0 else None),
        )
        rows.append(
            _dump({
                "name": name,
                "file": f"samples/{name}.wav",
                "rate": rate,
                "size": size,
                "pitch": freq,  # the exact value: sample rate * 1024
                "loop": looped,
                "loop_start": loop_start,
                "tail": list(rom[off + 16 + size : end]),  # what lies after the last sample
            })
        )
    write_if_changed(out / "samples.json", "[\n" + ",\n".join(rows) + "\n]\n")

    # ---- voices ----
    rows = []
    for i in range(NUM_VOICEGROUPS):
        off = VG_START + i * 12
        t, key, length, pan, w1, w2 = struct.unpack_from("<BBBBII", rom, off)
        v = {"type": t, "key": key, "length": length, "pan": pan}
        if t in (0x40, 0x80):
            sub = w1 - ROM_BASE
            assert VG_START <= sub < VG_END and (sub - VG_START) % 12 == 0
            v["voices"] = (sub - VG_START) // 12
            if t == 0x40:
                ks = w2 - ROM_BASE
                assert KS_START <= ks < KS_END
                v["keysplit"] = ks - KS_START
            else:
                assert w2 == 0
        else:
            if (t & 7) in (0, 3):
                if w1 == 0:
                    pass
                elif (ROM_BASE + CGB_WAVE_START) <= w1 < (ROM_BASE + CGB_WAVE_END):
                    assert (w1 - ROM_BASE - CGB_WAVE_START) % 16 == 0
                    v["wave"] = (w1 - ROM_BASE - CGB_WAVE_START) // 16
                else:
                    v["sample"] = sample_name[w1 - ROM_BASE]
            else:
                v["param"] = w1
            v["adsr"] = list(rom[off + 8 : off + 12])
        rows.append("    " + _dump(v))
    waves = [list(rom[o : o + 16]) for o in range(CGB_WAVE_START, CGB_WAVE_END, 16)]
    write_if_changed(
        out / "voices.json",
        "{\n"
        '  "waves": [\n' + ",\n".join("    " + _dump(w) for w in waves) + "\n  ],\n"
        '  "keysplit": ' + _dump(list(rom[KS_START:KS_END])) + ",\n"
        '  "voices": [\n' + ",\n".join(rows) + "\n  ]\n}\n",
    )

    # ---- songs ----
    names = _song_names()
    file_of: Dict[int, Optional[str]] = {}
    rows = []
    for i in range(NUM_SONGS):
        hdr, ms, me = struct.unpack_from("<IHH", rom, SONG_TABLE_START + i * 8)
        hdr -= ROM_BASE
        if hdr not in file_of:
            if rom[hdr] == 0:  # no tracks: a number the game has no sound for
                file_of[hdr] = None
            else:
                file_of[hdr] = f"songs/{i:03d}_{names.get(i, 'song')}.json"
                song = _decode_song(rom, hdr)
                data = song.pop("data")
                text = "{\n" + "".join(f'  "{k}": {_dump(v)},\n' for k, v in song.items())
                text += '  "data": [\n' + ",\n".join("    " + json.dumps(line) for line in data) + "\n  ]\n}\n"
                write_if_changed(out / file_of[hdr], text)
        rows.append("    " + _dump({"id": i, "file": file_of[hdr], "player": ms, "me": me}))
    players = []
    for i in range(4):
        _, _, num_tracks, unk_a = struct.unpack_from("<IIHH", rom, MPLAY_TABLE_START + i * 12)
        players.append({"tracks": num_tracks & 0xFF, "unk_a": unk_a})
    write_if_changed(
        out / "songs.json",
        '{\n  "players": ' + _dump(players) + ',\n  "songs": [\n' + ",\n".join(rows) + "\n  ]\n}\n",
    )
    return None


SOUND_TARGETS = {"sound": extract_sound}
