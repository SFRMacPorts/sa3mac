#!/bin/bash
# Run the windowed Mac build with a timed key script and record its real sound output from outside.
#   scripts/audio/run_windowed.sh <key script> <out.wav> [binary]
# The key script format is described at SA3_KEY_SCRIPT in src/platform/pret_sdl/sdl2.c; it must end
# with a "quit" line. The recording (build/audio_audit/appaudio, by process id) is what reaches the
# sound device, so it includes the queueing, pausing and resampling the mixer dump cannot see.
# The game runs with --portable-save (data folder = repository root); the local save, settings and
# mod order are put aside first and restored afterwards.
set -u
cd "$(dirname "$0")/../.."
SCRIPT="$1"; OUT="$2"; BIN="${3:-./sa3.sdl}"
KEEP=build/audio_audit/.user_files_windowed
USER_FILES=(sa3.sav settings.json mods_order.json mod_data)
rm -rf "$KEEP"; mkdir -p "$KEEP" "$(dirname "$OUT")"
restore() {
    for f in "${USER_FILES[@]}"; do
        rm -rf "./$f"
        [ -e "$KEEP/$f" ] && mv "$KEEP/$f" "./$f"
    done
}
for f in "${USER_FILES[@]}"; do [ -e "./$f" ] && cp -Rp "./$f" "$KEEP/$f"; done
trap restore EXIT
trap 'exit 130' INT TERM
SA3_KEY_SCRIPT="$SCRIPT" "$BIN" --portable-save > "${OUT%.wav}.game.log" 2>&1 &
GAME=$!
sleep 0.7
rm -f "$OUT"
build/audio_audit/appaudio "$GAME" "$OUT" > "${OUT%.wav}.rec.log" 2>&1 &
REC=$!
wait $GAME
sleep 0.5
kill -INT $REC; wait $REC 2>/dev/null
echo "$OUT: $(stat -f %z "$OUT" 2>/dev/null || echo 0) bytes"
