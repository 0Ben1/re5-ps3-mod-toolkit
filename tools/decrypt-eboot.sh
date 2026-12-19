#!/usr/bin/env bash
# Decrypt EBOOT.BIN into work/eboot/ for Ghidra / radare2 analysis.
# Pass --update to also decrypt an installed title-update EBOOT from RPCS3 dev_hdd0.
set -euo pipefail
source "$(dirname "$0")/common.sh"

WANT_UPDATE="$USE_UPDATE_EBOOT"
if [ "${1:-}" = "--update" ]; then
  WANT_UPDATE="1"
fi

decrypt_one() {
  local src="$1" out_dir="$2"
  mkdir -p "$out_dir"
  cp -f "$src" "$out_dir/EBOOT.BIN"
  rm -f "$out_dir/EBOOT.ELF" "$out_dir/eboot.elf"

  if [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    rpcs3 --headless --decrypt "$out_dir/EBOOT.BIN"
  elif command -v unself >/dev/null 2>&1; then
    unself "$out_dir/EBOOT.BIN" "$out_dir/EBOOT.ELF"
  else
    echo "ERROR: RPCS3 AppImage requires DISPLAY or WAYLAND_DISPLAY for --decrypt (no offscreen Qt plugin bundled), and unself is unavailable." >&2
    exit 1
  fi

  for candidate in "$out_dir/EBOOT.elf" "$out_dir/eboot.elf"; do
    if [ -f "$candidate" ] && [ ! -f "$out_dir/EBOOT.ELF" ]; then
      mv "$candidate" "$out_dir/EBOOT.ELF"
    fi
  done
  ls -lh "$out_dir"
  if [ -f "$out_dir/EBOOT.ELF" ]; then
    sha256sum "$out_dir/EBOOT.ELF"
  fi
}

DISC_EBOOT="$ROOT/game/PS3_GAME/USRDIR/EBOOT.BIN"
if [ ! -f "$DISC_EBOOT" ]; then
  echo "ERROR: $DISC_EBOOT not found. Run ./tools/import-game.sh or ./tools/reset-game.sh first." >&2
  exit 1
fi

echo "=== Decrypting disc EBOOT.BIN ==="
decrypt_one "$DISC_EBOOT" "$ROOT/work/eboot"

if [ "$WANT_UPDATE" = "1" ]; then
  [ -n "$TITLE_ID" ] || { echo "ERROR: TITLE_ID is unset; cannot locate dev_hdd0 update EBOOT." >&2; exit 1; }
  UPD_EBOOT="$RPCS3_DEV_HDD0/game/$TITLE_ID/USRDIR/EBOOT.BIN"
  if [ ! -f "$UPD_EBOOT" ]; then
    echo "ERROR: Update EBOOT not found at $UPD_EBOOT" >&2
    exit 1
  fi
  echo "=== Decrypting update EBOOT.BIN ($TITLE_ID) ==="
  decrypt_one "$UPD_EBOOT" "$ROOT/work/eboot_update"
fi
