#!/bin/bash
# Runs every headless check against a game binary (default ./sa3.sdl) and reports pass / fail.
# With a sanitizer build (sa3_asan.sdl) any AddressSanitizer or UndefinedBehaviorSanitizer
# report that is not in tests/ubsan.supp fails the check.
#
#   scripts/run_checks.sh [binary] [CHECK ...]     e.g. scripts/run_checks.sh ./sa3_asan.sdl LUA CHARS
#
# The game runs with --portable-save, which uses the repository root as its data folder, so
# the local save, settings and mod order are put aside first and restored afterwards.
set -u
cd "$(dirname "$0")/.."
BIN="${1:-./sa3.sdl}"
[ $# -gt 0 ] && shift
[ -x "$BIN" ] || { echo "run_checks: $BIN not built"; exit 2; }

# name:extra environment
ALL_CHECKS=(
    "ASSETS:" "MODS:" "LUA:" "API:" "SPRITES:" "CHARS:" "CHARSEL:" "CHARS3C:" "INPUT:" "BOSSES:" "SPECIAL:"
    "VIDEO:HEADLESS_FRAMES=240" "ZOOM:HEADLESS_FRAMES=240" "FIXES:HEADLESS_FRAMES=240"
    "RENDER:HEADLESS_FRAMES=240" "AUDIOAPI:HEADLESS_AUDIO_TONES=build/audio_test_tones"
    "AUDIOSFX:HEADLESS_AUDIO_TONES=build/audio_test_tones"
    "SOUNDFILES:SA3_SOUND_DIR=build/sound_test"
    "AUDIOSTREAM:HEADLESS_AUDIO_TONES=build/audio_stream SA3_SOUND_DIR=build/sound_stream"
    "AUDIOSEQ:HEADLESS_AUDIO_TONES=build/audio_seq"
    "R8:HEADLESS_AUDIO_TONES=build/audio_r8"
    "AUDIO:SA3_AUDIO_FEATURES=tests/audio/features.txt" "AUDIOOUT:"
)
TIMEOUT="${CHECK_TIMEOUT:-1200}"
LOG_DIR="build/checks/$(basename "$BIN")"
KEEP="$LOG_DIR/.user_files"
USER_FILES=(sa3.sav settings.json mods_order.json mod_data)
rm -rf "$LOG_DIR"
mkdir -p "$KEEP"

restore() {
    [ -n "${SDL3_LINK:-}" ] && rm -f "$SDL3_LINK"
    for f in "${USER_FILES[@]}"; do
        rm -rf "./$f"
        [ -e "$KEEP/$f" ] && mv "$KEEP/$f" "./$f"
    done
}
for f in "${USER_FILES[@]}"; do
    [ -e "./$f" ] && cp -Rp "./$f" "$KEEP/$f"
done
trap restore EXIT
trap 'exit 130' INT TERM

export ASAN_OPTIONS="detect_leaks=0:abort_on_error=0:exitcode=99"
# Homebrew's SDL2 is a shim that loads SDL3 relative to itself. AddressSanitizer intercepts that
# load, the relative lookup fails and the shim shows an error dialog. It also looks next to the
# executable, so for a sanitizer binary put a link to SDL3 there for the duration of the run.
SDL3_LINK=""
if [[ "$BIN" == *_asan* ]]; then
    SDL_LIB_DIR="$(sdl2-config --libs | sed -n 's/^-L\([^ ]*\).*/\1/p')"
    SDL3_LINK="$(dirname "$BIN")/libSDL3.dylib"
    if [ -e "$SDL3_LINK" ] || [ ! -e "$SDL_LIB_DIR/libSDL3.dylib" ]; then
        SDL3_LINK=""
    else
        ln -s "$SDL_LIB_DIR/libSDL3.dylib" "$SDL3_LINK"
    fi
fi

# Do not start the suite with a binary that cannot even start (it would hang once per check).
if ! perl -e 'alarm shift; exec @ARGV' 60 env HEADLESS=true HEADLESS_FRAMES=2 "$BIN" --portable-save >"$LOG_DIR/startup.log" 2>&1; then
    echo "run_checks: $BIN does not start; see $LOG_DIR/startup.log"
    head -20 "$LOG_DIR/startup.log"
    exit 2
fi
export UBSAN_OPTIONS="print_stacktrace=1:suppressions=$PWD/tests/ubsan.supp"

# AUDIOAPI and AUDIOSFX play test tones in every supported format. They are made here, at test
# time (sine tones and deliberately broken files; the .ogg through ffmpeg), and are never committed.
if [ $# -eq 0 ] || [[ " $* " == *" AUDIOAPI "* ]] || [[ " $* " == *" AUDIOSFX "* ]] || [[ " $* " == *" SOUNDFILES "* ]]; then
    rm -rf build/audio_test_tones
    if ! python3 scripts/audio/gen_test_tones.py build/audio_test_tones >"$LOG_DIR/tones.log" 2>&1; then
        echo "run_checks: could not make the test tones for AUDIOAPI / AUDIOSFX; see $LOG_DIR/tones.log"
        head -20 "$LOG_DIR/tones.log"
    fi
fi
# SOUNDFILES runs the game on a copy of its sound files in which a song is a .wav and a sample
# an .ogg (both test tones), to show that the files are what is played.
if [ $# -eq 0 ] || [[ " $* " == *" SOUNDFILES "* ]]; then
    if ! python3 scripts/audio/make_sound_test_dir.py build/audio_test_tones build/sound_test >"$LOG_DIR/sound_test.log" 2>&1; then
        echo "run_checks: could not make the sound files for SOUNDFILES; see $LOG_DIR/sound_test.log"
        head -20 "$LOG_DIR/sound_test.log"
    fi
fi
# AUDIOSTREAM plays streamed music: its fixture mod as a .zip with generated tones and noise, and a
# copy of the game's sound files in which the 1-up jingle is a .wav.
if [ $# -eq 0 ] || [[ " $* " == *" AUDIOSTREAM "* ]]; then
    if ! python3 scripts/audio/gen_stream_test.py build/audio_stream build/sound_stream >"$LOG_DIR/stream_test.log" 2>&1; then
        echo "run_checks: could not make the sounds for AUDIOSTREAM; see $LOG_DIR/stream_test.log"
        head -20 "$LOG_DIR/stream_test.log"
    fi
fi
# AUDIOSEQ plays sequence cues: its fixture mod as a .zip with songs in the format of the game's
# own (one a copy of the 1-up jingle's content), a broken one and a generated sine for an instrument.
if [ $# -eq 0 ] || [[ " $* " == *" AUDIOSEQ "* ]]; then
    if ! python3 scripts/audio/gen_seq_test.py build/audio_seq >"$LOG_DIR/seq_test.log" 2>&1; then
        echo "run_checks: could not make the songs for AUDIOSEQ; see $LOG_DIR/seq_test.log"
        head -20 "$LOG_DIR/seq_test.log"
    fi
fi

# R8 plays per-character and per-pair sounds: its fixture mod with a generated tone for every sound
# entry, installed as a folder and again as a .zip.
if [ $# -eq 0 ] || [[ " $* " == *" R8 "* ]]; then
    if ! python3 scripts/audio/gen_r8_test.py build/audio_r8 >"$LOG_DIR/r8_test.log" 2>&1; then
        echo "run_checks: could not make the tones for R8; see $LOG_DIR/r8_test.log"
        head -20 "$LOG_DIR/r8_test.log"
    fi
fi

failed=0
for entry in "${ALL_CHECKS[@]}"; do
    name="${entry%%:*}"
    extra="${entry#*:}"
    if [ $# -gt 0 ] && [[ " $* " != *" $name "* ]]; then
        continue
    fi
    log="$LOG_DIR/$name.log"
    # every check starts from the same files the user had
    for f in "${USER_FILES[@]}"; do
        rm -rf "./$f"
        [ -e "$KEEP/$f" ] && cp -Rp "$KEEP/$f" "./$f"
    done
    if [ "$name" = "RENDER" ]; then
        testvar="HEADLESS_RENDER=true"
    else
        testvar="HEADLESS_TEST_$name=1"
    fi
    perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true $testvar $extra "$BIN" --portable-save >"$log" 2>&1
    code=$?
    reports=$(grep -c -E "runtime error:|ERROR: AddressSanitizer" "$log")
    verdict=$(grep -E "PASS|FAIL" "$log" | tail -1 | cut -c1-110)
    if [ $code -ne 0 ] || [ "$reports" -ne 0 ] || grep -q "FAIL" "$log"; then
        failed=$((failed + 1))
        printf 'FAIL  %-8s exit=%d sanitizer_reports=%d  %s\n' "$name" "$code" "$reports" "$verdict"
    else
        printf 'ok    %-8s %s\n' "$name" "$verdict"
    fi
done

if [ $failed -ne 0 ]; then
    echo "$failed check(s) failed; logs in $LOG_DIR/"
    exit 1
fi
echo "all checks passed ($BIN)"
