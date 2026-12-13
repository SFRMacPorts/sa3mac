#!/usr/bin/env python3
"""Spectrograms of the original game (mGBA) against the Mac build, one image per song id.

    spectrograms.py [first] [last]   ->  build/audio_audit/report/index.html, report/song_NNNN.png

Top half of every image: original game. Bottom half: Mac build. Both are brought to the same
loudness first so the pictures compare timbre, pitch and timing; the level difference is listed
separately. Uses ffmpeg only.
"""
import array
import html
import json
import math
import os
import re
import subprocess
import sys

from rom_symbols import ROOT

AUDIT = os.path.join(ROOT, "build", "audio_audit")
GBA = os.path.join(AUDIT, "gba")
PORT = os.path.join(AUDIT, "port")
REPORT = os.path.join(AUDIT, "report")
EPS = 1e-3  # -60 dB: below this a side counts as silent
QUIET = 1e-3
RATE = 48000
SMALL_W, SMALL_H = 160, 64


def song_names():
    names = {}
    for line in open(os.path.join(ROOT, "include", "constants", "songs.h")):
        m = re.match(r"\s*#define\s+((?:MUS|SE|VOICE)\w+)\s+(0x[0-9A-Fa-f]+|\d+)", line)
        if m:
            names.setdefault(int(m.group(2), 0), m.group(1))
    return names


def stats(path):
    """(rms dB, peak, seconds from the first to the last sounding sample) of a float stereo WAV."""
    a = array.array("f")
    body = open(path, "rb").read()[44:]
    a.frombytes(body[: len(body) // 8 * 8])
    if not a:
        return -200.0, 0.0, 0.0
    # remove a constant offset before measuring
    n = len(a)
    mean = sum(a[::16]) / max(1, len(a[::16]))
    acc = 0.0
    peak = 0.0
    last = -1
    first = -1
    for i in range(0, n, 2):
        v = a[i] - mean
        w = a[i + 1] - mean
        acc += v * v + w * w
        m = max(abs(v), abs(w))
        if m > peak:
            peak = m
        if abs(a[i]) > QUIET or abs(a[i + 1]) > QUIET:
            last = i
            if first < 0:
                first = i
    rms = math.sqrt(acc / n)
    return (20 * math.log10(rms) if rms > 0 else -200.0), peak, ((last - first) / 2 + 1) / RATE if last >= 0 else 0.0


def small_spec(path, gain_db):
    cmd = ["ffmpeg", "-loglevel", "error", "-i", path, "-filter_complex",
           "silenceremove=start_periods=1:start_threshold=-60dB,highpass=f=20,volume=%.2fdB,showspectrumpic=s=%dx%d:legend=0:color=channel:scale=log:stop=16000:drange=70,format=gray"
           % (gain_db, SMALL_W, SMALL_H), "-f", "rawvideo", "-frames:v", "1", "-"]
    return subprocess.run(cmd, capture_output=True).stdout


def main(argv):
    first = int(argv[1]) if len(argv) > 1 else 0
    last = int(argv[2]) if len(argv) > 2 else 828
    os.makedirs(REPORT, exist_ok=True)
    names = song_names()
    rows = []
    for sid in range(first, last + 1):
        g = os.path.join(GBA, "song_%04d.wav" % sid)
        p = os.path.join(PORT, "song_%04d.wav" % sid)
        if not (os.path.exists(g) and os.path.exists(p)):
            continue
        g_rms, g_peak, g_len = stats(g)
        p_rms, p_peak, p_len = stats(p)
        row = {"id": sid, "name": names.get(sid, ""), "gba_rms": g_rms, "port_rms": p_rms, "gba_len": g_len, "port_len": p_len,
               "gba_peak": g_peak, "port_peak": p_peak}
        g_on, p_on = g_peak > EPS, p_peak > EPS
        if not g_on and not p_on:
            row["kind"] = "silent on both"
        elif g_on != p_on:
            row["kind"] = "SILENT ON ONE SIDE (%s)" % ("Mac build" if g_on else "original")
            row["score"] = 999.0
        else:
            row["kind"] = "compared"
            gg, pg = -20.0 - g_rms, -20.0 - p_rms
            a, b = small_spec(g, gg), small_spec(p, pg)
            if len(a) == len(b) and a:
                row["score"] = sum(abs(x - y) for x, y in zip(a, b)) / len(a)
            png = "song_%04d.png" % sid
            spec = "silenceremove=start_periods=1:start_threshold=-60dB,highpass=f=20,volume=%.2fdB,showspectrumpic=s=900x220:legend=0:scale=log:stop=20000:drange=80"
            subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", g, "-i", p, "-filter_complex",
                            "[0:a]" + spec % gg + "[a];[1:a]" + spec % pg + "[b];[a][b]vstack", os.path.join(REPORT, png)])
            row["png"] = png
        rows.append(row)
        if sid % 50 == 0:
            print("song %d" % sid, flush=True)
    json.dump(rows, open(os.path.join(REPORT, "results.json"), "w"), indent=1)
    compared = [r for r in rows if r["kind"] == "compared"]
    levels = sorted(r["port_rms"] - r["gba_rms"] for r in compared)
    median = levels[len(levels) // 2] if levels else 0.0
    for r in compared:
        r["level"] = r["port_rms"] - r["gba_rms"] - median
    rows.sort(key=lambda r: -r.get("score", -1))
    out = ["<!doctype html><meta charset=utf-8><title>SA3 audio: original vs Mac build</title>",
           "<style>body{font:14px system-ui;margin:20px;background:#111;color:#ddd}table{border-collapse:collapse}"
           "td,th{border-bottom:1px solid #333;padding:6px 10px;vertical-align:top;text-align:left}img{display:block;max-width:900px}"
           "small{color:#999}.bad{color:#f66}audio{height:28px;width:260px}</style>",
           "<h1>Sonic Advance 3 audio: original game (mGBA) vs Mac build</h1>",
           "<p>%d song ids captured; %d produce sound and are compared, %d are silent on both sides, %d sound on one side only. "
           "In every picture the <b>top</b> is the original game and the <b>bottom</b> is the Mac build (0–20 kHz, 80 dB range, "
           "both brought to the same loudness, leading silence removed so the two start together). Rows are sorted by how different the two pictures are. "
           "<i>Level</i> is the Mac build's loudness relative to the original, after removing the overall difference "
           "(median %.1f dB), so it shows sounds that are too loud or too quiet compared with the rest.</p>"
           % (len(rows), len(compared), sum(r["kind"] == "silent on both" for r in rows),
              sum(r["kind"].startswith("SILENT") for r in rows), median),
           "<table><tr><th>Song<th>Difference<th>Level<th>Length (s)<br>orig / Mac<th>Spectrogram (top original, bottom Mac build)</tr>"]
    for r in rows:
        if r["kind"] == "silent on both":
            continue
        sid = r["id"]
        level = r.get("level")
        cls = ' class=bad' if (level is not None and abs(level) > 3) or r["kind"].startswith("SILENT") else ""
        out.append("<tr><td><b>%d</b> (0x%X)<br><small>%s</small><br><audio controls preload=none src='../gba/song_%04d.wav'></audio><br>"
                   "<audio controls preload=none src='../port/song_%04d.wav'></audio>"
                   "<td>%s<td%s>%s<td>%.2f / %.2f<td>%s</tr>"
                   % (sid, sid, html.escape(r["name"]), sid, sid,
                      ("%.1f" % r["score"]) if "score" in r else "", cls,
                      ("%+.1f dB" % level) if level is not None else html.escape(r["kind"]),
                      r["gba_len"], r["port_len"],
                      ("<img loading=lazy src='%s'>" % r["png"]) if "png" in r else html.escape(r["kind"])))
    out.append("</table>")
    open(os.path.join(REPORT, "index.html"), "w").write("\n".join(out))
    print("wrote %s (%d rows)" % (os.path.join(REPORT, "index.html"), len(rows)))


if __name__ == "__main__":
    main(sys.argv)
