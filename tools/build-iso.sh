#!/usr/bin/env bash
# Pack ./game/ into a PS3 ISO under build/ for real CFW / HEN hardware testing.
set -euo pipefail
source "$(dirname "$0")/common.sh"

[ -d "$ROOT/game/PS3_GAME" ] || { echo "ERROR: $ROOT/game/PS3_GAME not found." >&2; exit 1; }
command -v makeps3iso >/dev/null 2>&1 || { echo "ERROR: makeps3iso not found in PATH." >&2; exit 1; }

LABEL="${TITLE_ID:-PS3}"
OUT="${1:-$ROOT/build/RE5_${LABEL}_coop4_mod.iso}"
mkdir -p "$(dirname "$OUT")"
makeps3iso "$ROOT/game" "$OUT"
ls -lh "$OUT"
