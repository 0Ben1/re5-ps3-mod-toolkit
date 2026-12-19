#!/usr/bin/env bash
# Render patches/re5_coop4.patch.yml (when PPU_HASH is set) and sync active patch files
# into ~/.config/rpcs3/patches/.
set -euo pipefail
source "$(dirname "$0")/common.sh"

DEST_DIR="$RPCS3_CONFIG_ROOT/patches"
mkdir -p "$DEST_DIR"

if [ ! -f "$ROOT/patches/re5_coop4.patch.yml" ]; then
  if [ -z "$PPU_HASH" ] || [ -z "$TITLE_ID" ]; then
    echo "ERROR: Set TITLE_ID and PPU_HASH in project.conf first (or create patches/re5_coop4.patch.yml manually)." >&2
    exit 1
  fi
  sed -e "s/__PPU_HASH__/$PPU_HASH/g" -e "s/__TITLE_ID__/$TITLE_ID/g" \
    "$ROOT/patches/re5_coop4.patch.yml.template" > "$ROOT/patches/re5_coop4.patch.yml"
  echo "Generated $ROOT/patches/re5_coop4.patch.yml from template."
fi

shopt -s nullglob
files=("$ROOT"/patches/*.patch.yml)
if [ ${#files[@]} -eq 0 ]; then
  echo "No *.patch.yml files found under $ROOT/patches/."
  exit 0
fi

for f in "${files[@]}"; do
  base="$(basename "$f")"
  cp -f "$f" "$DEST_DIR/$base"
  echo "Synced $base -> $DEST_DIR/$base"
done
echo "Note: RPCS3 merges custom entries placed in imported_patch.yml if not loaded individually via Patch Manager."
