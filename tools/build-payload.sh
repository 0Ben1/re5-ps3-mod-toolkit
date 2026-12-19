#!/usr/bin/env bash
# Build the freestanding Cell PPU (PPC64 big-endian) payload and mod menu core.
set -euo pipefail
source "$(dirname "$0")/common.sh"

RE5_TARGET_MACRO="RE5_TARGET_UNSET"
case "${TITLE_ID:-}" in
  BLUS30491) RE5_TARGET_MACRO="RE5_TARGET_BLUS30491" ;;
  BLES00816) RE5_TARGET_MACRO="RE5_TARGET_BLES00816" ;;
  BLUS30270) RE5_TARGET_MACRO="RE5_TARGET_BLUS30270" ;;
  BLES00485) RE5_TARGET_MACRO="RE5_TARGET_BLES00485" ;;
esac

make -C "$ROOT/src/payload" \
  BASE_ADDR="$PAYLOAD_BASE_ADDR" \
  RE5_TARGET="$RE5_TARGET_MACRO" \
  "$@"

ELF="$ROOT/build/payload/re5_coop4.elf"
BIN="$ROOT/build/payload/re5_coop4.bin"
if [ -f "$ELF" ] && [ -f "$BIN" ]; then
  echo
  readelf -h "$ELF" | grep -E 'Class:|Data:|Machine:|Entry point'
  readelf -SW "$ELF" | grep -E 'Name|\.payload_header|\.text|\.rodata|\.opd|\.got|\.toc|\.data|\.bss'
  ls -lh "$ELF" "$BIN"
fi
