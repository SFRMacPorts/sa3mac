#!/usr/bin/env python3
"""Generate tiny deterministic test-tone WAVs for tests/mods/stage_audio_4c/ (W11: no authored audio)."""
import math
import os
import struct
import sys
import wave


def write_tone(path: str, freq_hz: float, duration_s: float, rate: int = 48000, amp: float = 0.25) -> None:
    n_frames = int(rate * duration_s)
    samples = bytearray()
    for i in range(n_frames):
        v = int(max(-1.0, min(1.0, amp * math.sin(2.0 * math.pi * freq_hz * i / rate))) * 32767.0)
        samples += struct.pack("<h", v)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(rate)
        wf.writeframes(bytes(samples))


def main() -> int:
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    os.makedirs(out_dir, exist_ok=True)
    specs = [
        ("stage_4c.wav", 440.0, 0.5),
        ("boss_4c.wav", 330.0, 0.5),
        ("boss_pinch_4c.wav", 523.25, 0.5),
        ("one_up_4c.wav", 659.25, 0.3),
        ("act_clear_4c.wav", 587.33, 0.3),
        ("ambient_4c.wav", 220.0, 0.25),
        ("emitter_4c.wav", 880.0, 0.2),
        ("redirect_4c.wav", 1046.5, 0.15),
    ]
    for name, freq, dur in specs:
        write_tone(os.path.join(out_dir, name), freq, dur)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
