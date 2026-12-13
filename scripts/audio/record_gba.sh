#!/bin/bash
# Record the original game (baserom_sa3.gba in /Applications/mGBA.app) for every batch table.
# Needs: a separate mGBA instance running the ROM with scripts/audio/mgba_capture.lua loaded, and
# build/audio_audit/appaudio (swiftc -O -o build/audio_audit/appaudio scripts/audio/appaudio.swift).
#   scripts/audio/record_gba.sh [batch ...]      default: every table in build/audio_audit/emu/batches
set -u
cd "$(dirname "$0")/../.."
EMU=build/audio_audit/emu
[ "$(shasum baserom_sa3.gba | cut -d' ' -f1)" = "$(cut -d' ' -f1 sa3.sha1)" ] || { echo "baserom_sa3.gba does not match sa3.sha1"; exit 1; }
PID=$(pgrep -f "mGBA.app/Contents/MacOS/mGBA .*audio_audit/emu/baserom_sa3.gba" | head -1)
[ -n "$PID" ] || { echo "no mGBA instance running build/audio_audit/emu/baserom_sa3.gba"; exit 1; }
if [ $# -gt 0 ]; then LIST=("$@"); else LIST=($(ls $EMU/batches/*.lua | xargs -n1 basename | sed 's/\.lua$//')); fi
for b in "${LIST[@]}"; do
    rm -f "$EMU/$b.wav"
    build/audio_audit/appaudio "$PID" "$EMU/$b.wav" > "$EMU/$b.rec.log" 2>&1 &
    REC=$!
    sleep 2
    EMU_TIMEOUT=1500 python3 scripts/audio/emu_ctl.py batch "$EMU/batches/$b.lua" | tr '\n' ' '
    echo
    sleep 1
    kill -INT $REC; wait $REC 2>/dev/null
    echo "$b: $(ls -la "$EMU/$b.wav" | awk '{print $5}') bytes"
done
