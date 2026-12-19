#!/usr/bin/env bash
# Instant zero-extra-space Btrfs CoW reset of ./game/ from the untouched clean RE5 backup.
set -euo pipefail
source "$(dirname "$0")/common.sh"

TARGET="$ROOT/game"
if [ -z "$CLEAN_GAME_DIR" ] || [ ! -d "$CLEAN_GAME_DIR/PS3_GAME" ]; then
  echo "ERROR: Clean backup not found. Set CLEAN_GAME_DIR in project.conf or run ./tools/import-game.sh <iso-or-dir>." >&2
  exit 1
fi

rm -rf "$TARGET"
cp -a --reflink=auto "$CLEAN_GAME_DIR" "$TARGET"
echo "Reset $TARGET cleanly from $CLEAN_GAME_DIR (Btrfs reflink where supported)."
