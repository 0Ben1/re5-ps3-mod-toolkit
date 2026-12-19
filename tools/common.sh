#!/usr/bin/env bash
# Shared configuration loader for re5-coop-mod scripts.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PS3_GAMES_DIR="${PS3_GAMES_DIR:-$HOME/Games/ps3/games}"
RPCS3_CONFIG_ROOT="${RPCS3_CONFIG_ROOT:-$HOME/.config/rpcs3}"
RPCS3_DEV_HDD0="${RPCS3_DEV_HDD0:-$RPCS3_CONFIG_ROOT/dev_hdd0}"

CLEAN_GAME_DIR=""
TITLE_ID=""
PPU_HASH=""
USE_UPDATE_EBOOT="0"
PAYLOAD_BASE_ADDR="0x01B00000"
RPCS3_GDB_HOST="127.0.0.1"
RPCS3_GDB_PORT="2345"
MESA_SHADER_CACHE_MAX_SIZE="${MESA_SHADER_CACHE_MAX_SIZE:-512M}"

if [ -f "$ROOT/project.conf" ]; then
  # shellcheck disable=SC1091
  source "$ROOT/project.conf"
fi

# Auto-detect an imported clean dump when CLEAN_GAME_DIR is unset.
if [ -z "$CLEAN_GAME_DIR" ] && [ -d "$PS3_GAMES_DIR" ]; then
  for candidate in "$PS3_GAMES_DIR"/RE5_*_clean "$PS3_GAMES_DIR"/*BLUS30491* "$PS3_GAMES_DIR"/*BLES00816* "$PS3_GAMES_DIR"/*BLUS30270* "$PS3_GAMES_DIR"/*BLES00485*; do
    if [ -d "$candidate/PS3_GAME" ]; then
      CLEAN_GAME_DIR="$candidate"
      break
    fi
  done
fi

# Infer TITLE_ID from PARAM.SFO if available.
if [ -z "$TITLE_ID" ]; then
  for sfo in "$ROOT/game/PS3_GAME/PARAM.SFO" "$CLEAN_GAME_DIR/PS3_GAME/PARAM.SFO"; do
    if [ -f "$sfo" ]; then
      TITLE_ID="$(python3 "$ROOT/tools/sfo_tool.py" "$sfo" --key TITLE_ID 2>/dev/null || true)"
      [ -n "$TITLE_ID" ] && break
    fi
  done
fi
