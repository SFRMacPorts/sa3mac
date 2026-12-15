#!/bin/bash
# The frame tour (LUA_MOD_PLAN.md Phase 3T): a fixed walk through the game, written as frames and
# hashes. What it visits and what a line holds: HEADLESS_TOUR in src/platform/pret_sdl/sdl2.c.
#
#   scripts/frame_tour.sh check  [binary]        two tours: the same as each other and as the reference
#   scripts/frame_tour.sh record [binary]        two tours; when they agree, the first becomes the reference
#   scripts/frame_tour.sh run    [binary] [dir]  one tour into dir (default build/frame_tour/<binary>/run)
#   scripts/frame_tour.sh compare <a> <b>         the frames two tour.txt files disagree on (no run)
#   scripts/frame_tour.sh parity [binary]         one tour with the fixture mod tests/mods/charlooks_parity on,
#                                                 its characters/<id>.lua copies of data/lua/characters/*.lua
#                                                 made at install: identical to the reference (check
#                                                 CHARLOOKS, CHARACTER_LUA_PLAN.md Step 3C3 item 11 g)
#
# The reference is tests/frame_tour/reference.txt: hashes only. The frames stay under build/ and are
# for looking at (they are pictures of the game and are never committed).
#
# Each tour runs in an empty folder of its own, which --portable-save makes the game's data folder:
# no save, settings, mod order or mod of the user's is used. The ROM, the game's files and the
# built-in Lua scripts are found beside the program. Phase 3T moves game data out of compiled C
# without changing anything the game shows, so from T0 on every step must leave the tour identical.
set -u
cd "$(dirname "$0")/.."
ROOT="$PWD"
CMD="${1:-check}"
[ $# -gt 0 ] && shift
if [ "$CMD" = "compare" ]; then
    [ $# -eq 2 ] && [ -f "$1" ] && [ -f "$2" ] || { echo "usage: scripts/frame_tour.sh compare <tour.txt> <tour.txt>"; exit 2; }
    A="$1" B="$2"
fi
BIN="${1:-./sa3.sdl}"
[ $# -gt 0 ] && shift
[ "$CMD" = "compare" ] || [ -x "$BIN" ] || { echo "TOUR: FAIL: $BIN not built"; exit 2; }
BIN_ABS="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"
REF="tests/frame_tour/reference.txt"
OUT="build/frame_tour/$(basename "$BIN")"
TIMEOUT="${TOUR_TIMEOUT:-1200}"

# A sanitizer build loads SDL3 through Homebrew's SDL2 shim, which fails under AddressSanitizer
# unless SDL3 is beside the executable (as in scripts/run_checks.sh).
SDL3_LINK=""
TOUR_PIDS=()
cleanup() {
    if [ ${#TOUR_PIDS[@]} -gt 0 ]; then
        kill "${TOUR_PIDS[@]}" 2>/dev/null || true
    fi
    [ -n "$SDL3_LINK" ] && rm -f "$SDL3_LINK"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
if [[ "$BIN_ABS" == *_asan* ]]; then
    SDL_LIB_DIR="$(sdl2-config --libs | sed -n 's/^-L\([^ ]*\).*/\1/p')"
    SDL3_LINK="$(dirname "$BIN_ABS")/libSDL3.dylib"
    if [ -e "$SDL3_LINK" ] || [ ! -e "$SDL_LIB_DIR/libSDL3.dylib" ]; then
        SDL3_LINK=""
    else
        ln -s "$SDL_LIB_DIR/libSDL3.dylib" "$SDL3_LINK"
    fi
    export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0:abort_on_error=0:exitcode=99}"
fi
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:suppressions=$ROOT/tests/ubsan.supp}"

# install_parity_mod <home>: the fixture mod of the parity tour in <home>/mods, on, with copies of
# the game's five character files (copied now, so they are always the files of this tree)
install_parity_mod() {
    local home="$1" fixture="tests/mods/charlooks_parity" id
    id="$(sed -n 's/.*"id": *"\([^"]*\)".*/\1/p' "$fixture/mod.json" | head -1)"
    mkdir -p "$home/mods/zz_charlooks_parity/characters"
    cp -R "$fixture/." "$home/mods/zz_charlooks_parity/"
    cp data/lua/characters/*.lua "$home/mods/zz_charlooks_parity/characters/"
    printf '[{"id":"%s","enabled":true}]\n' "$id" >"$home/mods_order.json"
}

# ensure_vanilla: ensure $ROOT/vanilla is extracted once before running any tour so isolated
# tour homes can symlink it instead of re-extracting all 309 cues on every tour run.
ensure_vanilla() {
    if [ -f "$ROOT/vanilla/.audio_manifest" ] && [ -f "$ROOT/vanilla/cues/mus/route_99/act_1.lua" ]; then
        return 0
    fi
    mkdir -p "$ROOT/vanilla" "$OUT"
    local init_dir="$OUT/.vanilla_init"
    rm -rf "$init_dir"
    mkdir -p "$init_dir"
    ln -s "$ROOT/vanilla" "$init_dir/vanilla"
    [ -d "$ROOT/data" ] && ln -s "$ROOT/data" "$init_dir/data"
    [ -d "$ROOT/extracted" ] && ln -s "$ROOT/extracted" "$init_dir/extracted"
    [ -e "$ROOT/baserom_sa3.gba" ] && ln -s "$ROOT/baserom_sa3.gba" "$init_dir/baserom_sa3.gba"
    if ! (cd "$init_dir" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_FRAMES=2 \
        "$BIN_ABS" --portable-save) >"$OUT/vanilla_init.log" 2>&1; then
        echo "TOUR: FAIL: could not initialize vanilla/ before tour; see $OUT/vanilla_init.log"
        tail -10 "$OUT/vanilla_init.log"
        rm -rf "$init_dir"
        return 1
    fi
    rm -rf "$init_dir"
    return 0
}

# run_tour <dir> [parity]: one tour; frames and tour.txt in <dir>/frames, the game's output in
# <dir>/game.log. With "parity" the fixture mod of the parity tour is on.
run_tour() {
    local dir="$1"
    rm -rf "$dir"
    mkdir -p "$dir/home"
    ln -s "$ROOT/vanilla" "$dir/home/vanilla"
    [ -d "$ROOT/data" ] && ln -s "$ROOT/data" "$dir/home/data"
    [ -d "$ROOT/extracted" ] && ln -s "$ROOT/extracted" "$dir/home/extracted"
    [ -e "$ROOT/baserom_sa3.gba" ] && ln -s "$ROOT/baserom_sa3.gba" "$dir/home/baserom_sa3.gba"
    [ "${2:-}" = "parity" ] && install_parity_mod "$dir/home"
    (cd "$dir/home" && perl -e 'alarm shift; exec @ARGV' "$TIMEOUT" env HEADLESS=true HEADLESS_TOUR="$ROOT/$dir/frames" \
        "$BIN_ABS" --portable-save) >"$dir/game.log" 2>&1
    local code=$?
    # sanitizer reports are repeated here, so that scripts/run_checks.sh sees and counts them
    grep -E "runtime error:|ERROR: AddressSanitizer" "$dir/game.log" | head -20
    if [ $code -ne 0 ] || ! grep -q "^\[TOUR\] done:" "$dir/game.log"; then
        echo "TOUR: FAIL: the tour did not finish (exit $code); see $dir/game.log"
        tail -5 "$dir/game.log"
        return 1
    fi
    return 0
}

# compare <a> <b> <what>: the lines of two tours (lines starting with # are comments)
compare() {
    local a="$1" b="$2" what="$3"
    if diff -q <(grep -v '^#' "$a") <(grep -v '^#' "$b") >/dev/null; then
        return 0
    fi
    echo "TOUR: FAIL: $what"
    # the frames that differ, and in what: frame pixels, video memory, palettes, OAM, registers
    LC_ALL=C join -a1 -a2 -e MISSING -o 0,1.2,1.3,1.4,1.5,1.6,1.7,2.2,2.3,2.4,2.5,2.6,2.7 \
        <(grep -v '^#' "$a" | LC_ALL=C sort) <(grep -v '^#' "$b" | LC_ALL=C sort) |
        awk 'BEGIN { split("size frame bgvram pltt oam io", label, " ") }
             { d = ""; for (i = 2; i <= 7; i++) if ($i != $(i + 6)) d = d " " label[i - 1]
               if ($2 == "MISSING") d = " only in the second"; else if ($8 == "MISSING") d = " only in the first"
               if (d != "") { n++; if (n <= 25) print "  " $1 ":" d } }
             END { if (n > 25) print "  ... " n - 25 " more"; print "  " n " frame(s) differ" }'
    return 1
}

case "$CMD" in
    run)
        ensure_vanilla || exit 1
        dir="${1:-$OUT/run}"
        run_tour "$dir" || exit 1
        echo "TOUR: $(grep -vc '^#' "$dir/frames/tour.txt") frames in $dir/frames"
        ;;
    check | record)
        ensure_vanilla || exit 1
        mkdir -p "$OUT"
        run_tour "$OUT/run1" >"$OUT/run1.out" 2>&1 &
        pid1=$!
        run_tour "$OUT/run2" >"$OUT/run2.out" 2>&1 &
        pid2=$!
        TOUR_PIDS=("$pid1" "$pid2")
        wait "$pid1"
        rc1=$?
        wait "$pid2"
        rc2=$?
        TOUR_PIDS=()
        cat "$OUT/run1.out" "$OUT/run2.out"
        rm -f "$OUT/run1.out" "$OUT/run2.out"
        if [ $rc1 -ne 0 ] || [ $rc2 -ne 0 ]; then
            exit 1
        fi
        lines=$(grep -vc '^#' "$OUT/run1/frames/tour.txt")
        compare "$OUT/run1/frames/tour.txt" "$OUT/run2/frames/tour.txt" "two runs of the same build differ" || exit 1
        if [ "$CMD" = "record" ]; then
            mkdir -p "$(dirname "$REF")"
            {
                echo "# Frame tour reference: scripts/frame_tour.sh record $BIN, $(date '+%Y-%m-%d %H:%M')"
                echo "# name  size  frame / bgvram / pltt (background colours) / oam / io hashes (FNV-1a 64)"
                cat "$OUT/run1/frames/tour.txt"
            } >"$REF"
            echo "TOUR: PASS: recorded $lines frames into $REF (two runs identical; frames in $OUT/run1/frames)"
            exit 0
        fi
        if [ ! -f "$REF" ]; then
            echo "TOUR: FAIL: no reference; make one with: scripts/frame_tour.sh record"
            exit 1
        fi
        compare "$REF" "$OUT/run1/frames/tour.txt" "not the same as $REF (left: reference, right: this build; frames in $OUT/run1/frames)" || exit 1
        echo "TOUR: PASS: $lines frames, two runs identical and identical to $REF (frames in $OUT/run1/frames)"
        ;;
    parity)
        ensure_vanilla || exit 1
        run_tour "$OUT/parity" parity || exit 1
        # the game reports each mod it loads ("[MOD] Loaded '<name>' (<id>)"); an error in the folder
        # would show in the frames (the console's badge) and fail the comparison below
        if ! grep -q "^\[MOD\] Loaded .*(charlooks.parity)" "$OUT/parity/game.log"; then
            echo "TOUR: FAIL: the parity fixture mod did not load; see $OUT/parity/game.log"
            exit 1
        fi
        compare "$REF" "$OUT/parity/frames/tour.txt" "the five characters loaded from a mod's folder change the tour (left: reference, right: with tests/mods/charlooks_parity; frames in $OUT/parity/frames)" || exit 1
        echo "TOUR: PASS: parity: $(grep -vc '^#' "$OUT/parity/frames/tour.txt") frames with the five characters from a mod's folder, identical to $REF"
        ;;
    compare)
        compare "$A" "$B" "$A and $B differ" || exit 1
        echo "TOUR: PASS: $A and $B hold the same $(grep -vc '^#' "$A") frames"
        ;;
    *)
        echo "usage: scripts/frame_tour.sh check|record|run|parity [binary] [dir] | compare <a> <b>"
        exit 2
        ;;
esac
