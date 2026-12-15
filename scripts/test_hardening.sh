#!/usr/bin/env bash
# Phase 7 Hardening Suite Runner (plan/spec/release.md):
#   1. Fuzzed/malformed manifest (mod.json), asset (.png/.pal/.wav/.ogg), and stage (.tmj) inputs
#   2. Hostile-mod sandbox & determinism fixture validation
#   3. 100-reset stability/memory check
#
# Usage: scripts/test_hardening.sh [binary]
set -euo pipefail

BIN="${1:-./sa3_sdl}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/sa3_hardening.XXXXXX")"

cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

if [[ ! -x "$BIN" ]]; then
    echo "[hardening] ERROR: binary not found or not executable: $BIN" >&2
    exit 2
fi

run_no_crash() {
    local label="$1"
    shift
    local rc=0
    "$@" >/dev/null 2>&1 || rc=$?
    if (( rc >= 128 )); then
        echo "[hardening] FAIL: $label crashed with signal $((rc - 128)) (exit $rc)" >&2
        exit 1
    fi
    echo "[hardening] OK ($label -> exit $rc)"
}

echo "[hardening] 1/4: Fuzzed manifest (mod.json) inputs..."
FUZZ_MANIFESTS=(
    '{}'
    '{invalid json'
    '{"id": "", "api_version": 2}'
    '{"id": "../../../escape", "api_version": 2}'
    '{"id": "fuzz.badver", "api_version": 999999}'
    '{"id": "fuzz.negver", "api_version": -1}'
    '{"id": "fuzz.null", "name": null, "dependencies": [123, true, {}], "api_version": 2}'
    '{"id": "fuzz.huge", "name": "'"$(printf 'A%.0s' {1..4096})"'", "api_version": 2}'
)

idx=0
for payload in "${FUZZ_MANIFESTS[@]}"; do
    d="$TMP_DIR/fuzz_manifest_$idx"
    mkdir -p "$d"
    printf '%s' "$payload" > "$d/mod.json"
    printf 'return {}\n' > "$d/main.lua"
    run_no_crash "fuzz_manifest_$idx" "$BIN" --portable-save --validate-mod "$d"
    idx=$((idx + 1))
done

echo "[hardening] 2/4: Fuzzed asset (.png/.pal/.wav/.ogg) and stage (.tmj) inputs..."
ASSET_DIR="$TMP_DIR/fuzz_assets"
mkdir -p "$ASSET_DIR/cues" "$ASSET_DIR/stages/bad_stage" "$ASSET_DIR/sprites/bad"
cat > "$ASSET_DIR/mod.json" <<'EOF'
{
  "id": "fuzz.assets",
  "name": "Fuzz Assets",
  "version": "1.0.0",
  "api_version": 2
}
EOF
cat > "$ASSET_DIR/main.lua" <<'EOF'
sa3.audio.add("fuzz.bad_wav", { file = "cues/bad.wav" })
sa3.audio.add("fuzz.bad_ogg", { file = "cues/bad.ogg", stream = true })
EOF
# Truncated / corrupt headers
printf 'RIFF\x04\x00\x00\x00WAVEfmt \x02\x00\x00\x00' > "$ASSET_DIR/cues/bad.wav"
printf 'OggS\x00\x02corrupt_vorbis_payload' > "$ASSET_DIR/cues/bad.ogg"
printf '\x89PNG\r\n\x1a\ntruncated_png' > "$ASSET_DIR/sprites/bad/0.png"
printf 'JASC-PAL\n0100\n99999\nnot_rgb\n' > "$ASSET_DIR/sprites/bad/bad.pal"
printf '{"width": -5, "height": 999999, "layers": [{"type": "tilelayer", "data": "bad"}]}' > "$ASSET_DIR/stages/bad_stage/stage.tmj"
run_no_crash "fuzz_assets" "$BIN" --portable-save --validate-mod "$ASSET_DIR"

echo "[hardening] 3/4: Sandbox & determinism fixtures..."
run_no_crash "hardening_sandbox" "$BIN" --portable-save --validate-mod "$ROOT_DIR/tests/mods/hardening_sandbox"
run_no_crash "hardening_determinism" "$BIN" --portable-save --validate-mod "$ROOT_DIR/tests/mods/hardening_determinism"

echo "[hardening] 4/4: 100-reset stability check..."
RESETS="${HARDENING_RESETS:-100}"
run_no_crash "100_resets" env HEADLESS=1 HEADLESS_TEST_HARDENING_RESETS="$RESETS" "$BIN" --portable-save

echo "[hardening] ALL HARDENING CHECKS PASSED."
