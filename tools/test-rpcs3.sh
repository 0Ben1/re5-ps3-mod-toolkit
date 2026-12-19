#!/usr/bin/env bash
# Boot the modded working copy of Resident Evil 5 directly in RPCS3.
# Pass --gdb to also print the live GDB bridge command (enable GDB server in RPCS3 Debug settings).
set -euo pipefail
source "$(dirname "$0")/common.sh"

SHOW_GDB=0
if [ "${1:-}" = "--gdb" ]; then
  SHOW_GDB=1
  shift
fi

EBOOT="$ROOT/game/PS3_GAME/USRDIR/EBOOT.BIN"
if [ ! -f "$EBOOT" ]; then
  echo "ERROR: $EBOOT not found. Run ./tools/import-game.sh or ./tools/reset-game.sh first." >&2
  exit 1
fi

if [ "$SHOW_GDB" = "1" ]; then
  echo "GDB endpoint configured as $RPCS3_GDB_HOST:$RPCS3_GDB_PORT"
  echo "Ensure RPCS3 Debug Console / GDB Server is enabled, then attach with:"
  echo "  python3 $ROOT/tools/gdb_bridge.py --host $RPCS3_GDB_HOST --port $RPCS3_GDB_PORT"
fi

export MESA_SHADER_CACHE_MAX_SIZE
exec rpcs3 --no-gui "$EBOOT" "$@"
