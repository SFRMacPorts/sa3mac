#!/usr/bin/env bash
# Parallel Individual-Level (IL) TAS replay runner for Sonic Advance 3 (sa3.sdl).
#
# ALWAYS runs headless and muted by default (HEADLESS=true, SDL_AUDIODRIVER=dummy, --mute)
# in isolated per-stage temp workdirs so parallel runs never pop up windows, blast audio,
# or touch repo-root settings.json / saves.
#
# Usage:
#   scripts/run_tas_il.sh [binary] [vbm_file]
#
# Environment overrides:
#   TAS_FRAMES=1200       Frames to replay per stage (default: 1200 = 20s)
#   TAS_JOBS=8            Max concurrent stage processes (default: 8)
#   TAS_CHARS=0,2         Leader,Partner character IDs (0=Sonic,1=Cream,2=Tails,3=Knuckles,4=Amy)
#   TAS_SEED=0x5A3C3      Deterministic gPseudoRandom seed
#   TAS_OUT_DIR=...       Log output directory (default: build/tas_il)
#   TAS_INCLUDE_BOSSES=1  Also run Zone 1-7 bosses + Altar Emerald + Nonaggression (30 stages total)
#   TAS_LEVELS="3 4 5"    Explicit space-separated list of level IDs to run

set -euo pipefail

BIN="${1:-./sa3.sdl}"
VBM="${2:-tests/tas/dashjumpv2-sonicadvance3.vbm}"
FRAMES="${TAS_FRAMES:-1200}"
JOBS="${TAS_JOBS:-8}"
CHARS="${TAS_CHARS:-0,2}"
SEED="${TAS_SEED:-0x5A3C3}"
OUT_DIR="${TAS_OUT_DIR:-build/tas_il}"
INCLUDE_BOSSES="${TAS_INCLUDE_BOSSES:-0}"

if [[ ! -x "$BIN" ]]; then
    echo "ERROR: binary not found or not executable: $BIN" >&2
    exit 1
fi
if [[ ! -f "$VBM" ]]; then
    echo "ERROR: TAS movie file not found: $VBM" >&2
    exit 1
fi

mkdir -p "$OUT_DIR"

ROOT="$(pwd)"
abspath() {
    local p="$1"
    if [[ "$p" = /* ]]; then
        printf '%s\n' "$p"
    else
        printf '%s/%s\n' "$ROOT" "${p#./}"
    fi
}
BIN_ABS="$(abspath "$BIN")"
VBM_ABS="$(abspath "$VBM")"
OUT_DIR_ABS="$(abspath "$OUT_DIR")"
WORK_ROOT="${OUT_DIR_ABS}/work"
rm -rf "$WORK_ROOT"
mkdir -p "$WORK_ROOT"

declare -a PIDS=()
cleanup() {
    if [[ ${#PIDS[@]} -gt 0 ]]; then
        kill "${PIDS[@]}" 2>/dev/null || true
    fi
    rm -rf "$WORK_ROOT"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# Build level list: (level_id, label, vbm_start_frame)
# Offset starts at frame 3200 (past opening cutscene idle gap 811..2957 in 3100M Any%).
declare -a LEVEL_IDS=()
declare -a LEVEL_NAMES=()

if [[ -n "${TAS_LEVELS:-}" ]]; then
    for lvl in $TAS_LEVELS; do
        LEVEL_IDS+=("$lvl")
        LEVEL_NAMES+=("lvl_${lvl}")
    done
else
    for z in 0 1 2 3 4 5 6; do
        znum=$((z + 1))
        for a in 3 4 5; do
            anum=$((a - 2))
            LEVEL_IDS+=($((z * 10 + a)))
            LEVEL_NAMES+=("z${znum}_act${anum}")
        done
    done
    if [[ "$INCLUDE_BOSSES" == "1" ]]; then
        for z in 0 1 2 3 4 5 6; do
            znum=$((z + 1))
            LEVEL_IDS+=($((z * 10 + 7)))
            LEVEL_NAMES+=("z${znum}_boss")
        done
        LEVEL_IDS+=(71 72)
        LEVEL_NAMES+=("altar_emerald" "nonaggression")
    fi
fi

total=${#LEVEL_IDS[@]}
echo "[TAS_IL] binary=$BIN vbm=$VBM stages=$total frames=$FRAMES jobs=$JOBS chars=$CHARS seed=$SEED (headless+muted)"

run_one() {
    local idx="$1"
    local lvl="$2"
    local name="$3"
    local start_frame=$((3200 + idx * 2000))
    local log_file="${OUT_DIR_ABS}/${name}.tas.log"
    local out_file="${OUT_DIR_ABS}/${name}.stdout.log"
    local wdir="${WORK_ROOT}/${name}"

    rm -rf "$wdir" "$log_file" "$out_file"
    mkdir -p "$wdir"
    ln -s "$ROOT/data" "$wdir/data"
    [[ -d "$ROOT/vanilla" ]] && ln -s "$ROOT/vanilla" "$wdir/vanilla"
    [[ -d "$ROOT/tests" ]] && ln -s "$ROOT/tests" "$wdir/tests"
    [[ -d "$ROOT/extracted" ]] && ln -s "$ROOT/extracted" "$wdir/extracted"
    [[ -e "$ROOT/baserom_sa3.gba" ]] && ln -s "$ROOT/baserom_sa3.gba" "$wdir/baserom_sa3.gba"

    local rc=0
    if (cd "$wdir" && HEADLESS=true SDL_AUDIODRIVER=dummy \
        "$BIN_ABS" \
        --mute \
        --tas-replay "$VBM_ABS" \
        --tas-start "$start_frame" \
        --tas-frames "$FRAMES" \
        --tas-level "$lvl" \
        --tas-chars "$CHARS" \
        --tas-seed "$SEED" \
        --tas-log "$log_file") \
        >"$out_file" 2>&1; then
        local done_line
        done_line="$(grep '\[TAS\] done' "$log_file" | tail -n 1 || true)"
        rm -rf "$wdir"
        if [[ -n "$done_line" ]]; then
            echo "  PASS  ${name} (lvl=${lvl}, start=${start_frame}): ${done_line}"
            return 0
        else
            echo "  FAIL  ${name} (lvl=${lvl}): exited 0 without [TAS] done checkpoint (see $out_file)" >&2
            return 1
        fi
    else
        rc=$?
        rm -rf "$wdir"
        echo "  FAIL  ${name} (lvl=${lvl}): exit=${rc} (see $out_file)" >&2
        return 1
    fi
}

PIDS=()
declare -a PID_NAMES=()
failed=0
running=0

for idx in "${!LEVEL_IDS[@]}"; do
    lvl="${LEVEL_IDS[$idx]}"
    name="${LEVEL_NAMES[$idx]}"

    run_one "$idx" "$lvl" "$name" &
    PIDS+=("$!")
    PID_NAMES+=("$name")
    running=$((running + 1))

    if (( running >= JOBS )); then
        if ! wait "${PIDS[0]}"; then
            failed=$((failed + 1))
        fi
        PIDS=("${PIDS[@]:1}")
        PID_NAMES=("${PID_NAMES[@]:1}")
        running=$((running - 1))
    fi
done

for pid in "${PIDS[@]}"; do
    if ! wait "$pid"; then
        failed=$((failed + 1))
    fi
done

passed=$((total - failed))
echo "[TAS_IL] summary: ${passed}/${total} PASS, ${failed} FAIL (logs in ${OUT_DIR})"
exit $(( failed > 0 ? 1 : 0 ))
