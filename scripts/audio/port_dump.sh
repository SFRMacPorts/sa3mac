#!/bin/bash
# Dump the Mac build's audio for song ids <first>-<last> to build/audio_audit/port/song_NNNN.wav.
#   scripts/audio/port_dump.sh [first] [last] [binary]
#   PORT_DUMP_OUT=<dir> writes somewhere else; HEADLESS_AUDIO_TIMING=<gap>,<effect frames> see sdl2.c
# The game runs headless with --portable-save, which uses the repository root as its data folder,
# so the local save, settings and mod order are put aside first and restored afterwards.
set -u
cd "$(dirname "$0")/../.."
FIRST="${1:-0}"; LAST="${2:-828}"; BIN="${3:-./sa3.sdl}"
OUT="${PORT_DUMP_OUT:-build/audio_audit/port}"   # PORT_DUMP_OUT, HEADLESS_AUDIO_TIMING: for trials
KEEP=build/audio_audit/.user_files
USER_FILES=(sa3.sav settings.json mods_order.json mod_data)
mkdir -p "$OUT"; rm -rf "$KEEP"; mkdir -p "$KEEP"
restore() {
    for f in "${USER_FILES[@]}"; do
        rm -rf "./$f"
        [ -e "$KEEP/$f" ] && mv "$KEEP/$f" "./$f"
    done
}
for f in "${USER_FILES[@]}"; do [ -e "./$f" ] && cp -Rp "./$f" "$KEEP/$f"; done
trap restore EXIT
trap 'exit 130' INT TERM
HEADLESS=true HEADLESS_AUDIO_DUMP="$OUT" HEADLESS_AUDIO_SONGS="$FIRST-$LAST" "$BIN" --portable-save 2>&1 | tail -3
