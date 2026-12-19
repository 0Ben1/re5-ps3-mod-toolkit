#!/usr/bin/env bash
# Check installed PS3 modding toolchain, reverse-engineering tools, and game dump status.
set -euo pipefail
source "$(dirname "$0")/common.sh"

ok()   { printf "  [OK]   %-20s %s\n" "$1" "$2"; }
warn() { printf "  [WARN] %-20s %s\n" "$1" "$2"; }
miss() { printf "  [MISS] %-20s %s\n" "$1" "$2"; }

check_cmd() {
  local name="$1" label="${2:-$1}" optional="${3:-0}"
  if path="$(command -v "$name" 2>/dev/null)"; then
    ok "$label" "$path"
  elif [ "$optional" = "1" ]; then
    warn "$label" "not found (optional)"
  else
    miss "$label" "not found"
  fi
}

echo "=== RE5 PS3 4P Co-op Mod — Environment Check ==="
echo "Workspace: $ROOT ($(df -T "$ROOT" | awk 'NR==2 {print $2}'))"
echo

echo "Core Toolchain & Emulator:"
check_cmd rpcs3 "rpcs3"
check_cmd clang "clang"
if clang --print-targets 2>/dev/null | grep -qw ppc64 || llc --version 2>/dev/null | grep -qw ppc64; then
  ok "clang ppc64" "Cell/PPC64 backend enabled"
else
  miss "clang ppc64" "PPC64 backend unavailable"
fi
check_cmd ld.lld "ld.lld"
check_cmd llvm-objcopy "llvm-objcopy"
check_cmd llvm-objdump "llvm-objdump"
check_cmd readelf "readelf"
check_cmd make "make"
check_cmd python3 "python3"
echo

echo "Reverse Engineering & Debugging:"
check_cmd ghidra "ghidra"
check_cmd r2 "radare2"
if command -v gdb >/dev/null 2>&1; then
  if gdb -batch -ex "set architecture powerpc:common64" >/dev/null 2>&1; then
    ok "gdb (ppc64)" "$(command -v gdb)"
  else
    warn "gdb" "installed, but powerpc:common64 unsupported (install gdb-multiarch)"
  fi
else
  miss "gdb" "not found"
fi
check_cmd wine "wine (ARCtool)" 1
for mod in yaml elftools capstone keystone; do
  if python3 -c "import $mod" >/dev/null 2>&1; then
    ok "py:$mod" "installed"
  else
    warn "py:$mod" "not installed (optional)"
  fi
done
echo

echo "PS3 Packaging & SELF Tools:"
for tool in extractps3iso makeps3iso unself makeself readself self_rebuilder pkg unpkg; do
  check_cmd "$tool" "$tool" 1
done
echo

echo "Optional SPRX Toolchain:"
if [ -n "${CELL_SDK:-}" ] && [ -d "${CELL_SDK}" ]; then
  ok "CELL_SDK" "$CELL_SDK"
else
  warn "CELL_SDK" "not set (not needed for src/payload clang builds)"
fi
if [ -n "${PSL1GHT:-}" ] && [ -d "${PSL1GHT}" ]; then
  ok "PSL1GHT" "$PSL1GHT"
else
  warn "PSL1GHT" "not set (optional)"
fi
echo

echo "Game Dump & Workspace State:"
if [ -n "$CLEAN_GAME_DIR" ] && [ -d "$CLEAN_GAME_DIR/PS3_GAME" ]; then
  ok "Clean backup" "$CLEAN_GAME_DIR"
else
  warn "Clean backup" "none yet — run ./tools/import-game.sh <iso-or-jb-dir>"
fi
if [ -f "$ROOT/game/PS3_GAME/USRDIR/EBOOT.BIN" ]; then
  ok "Working copy" "$ROOT/game (TITLE_ID=${TITLE_ID:-unknown})"
  case "${TITLE_ID:-}" in
    BLUS30491|BLES00816) ok "Edition check" "Gold Edition (Versus 4P mode is on disc)" ;;
    BLUS30270|BLES00485) warn "Edition check" "Standard Edition — ensure v2.00+ update & Versus DLC are installed" ;;
    *) [ -n "$TITLE_ID" ] && warn "Edition check" "Unlisted Title ID ($TITLE_ID) — verify Versus DLC availability" ;;
  esac
else
  warn "Working copy" "$ROOT/game/PS3_GAME/USRDIR/EBOOT.BIN missing"
fi
if [ -f "$ROOT/work/eboot/EBOOT.ELF" ]; then
  ok "Decrypted ELF" "$ROOT/work/eboot/EBOOT.ELF"
else
  warn "Decrypted ELF" "not decrypted yet — run ./tools/decrypt-eboot.sh"
fi
if [ -n "$PPU_HASH" ]; then
  ok "PPU hash" "$PPU_HASH"
else
  warn "PPU hash" "unset in project.conf (grab from RPCS3.log after first boot)"
fi
if [ -f "$ROOT/build/payload/re5_coop4.bin" ]; then
  ok "PPC payload" "$ROOT/build/payload/re5_coop4.bin ($(wc -c < "$ROOT/build/payload/re5_coop4.bin") bytes)"
else
  warn "PPC payload" "not built yet — run ./tools/build-payload.sh"
fi
if [ -d "$ROOT/tools/vendor/CellScope" ] || [ -d "$ROOT/tools/vendor/Ps3GhidraScripts" ]; then
  ok "Ghidra PS3 RE" "$ROOT/tools/vendor"
else
  warn "Ghidra PS3 RE" "not fetched — optional ./tools/fetch-re-helpers.sh"
fi
