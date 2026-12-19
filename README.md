# re5-ps3-mod-toolkit

Freestanding PPC64 payload, RSX framebuffer overlay, and MT Framework 1.4 modding tools for **Resident Evil 5: Gold Edition** on PlayStation 3 (`BLES00816`).

## Features

- **PPC64 payload & RSX overlay (`src/payload/`, `src/common/`)** — Freestanding Cell PPU big-endian C/assembly payload with a direct GCM/RESC framebuffer menu and single-player cheat hooks (HP, ammo, one-hit kill, speed multipliers, Mercenaries counters, unlocks, error logging).
- **MT Framework 1.4 PS3 tools (`tools/`)** — `re5_ps3_compiler.py`, `mt_arc_tool.py` (`\0CRA` v8 `.arc`), `sfh_wrap.py` (`SFH` codec), `prune_dead_vram_textures.py`, `inject_payload.py` (`PT_LOAD` segment injector at `0x01B00000`), `gdb_bridge.py` (RPCS3 GDB stub bridge), `unlock_re5_save.py`, and `sfo_tool.py`.
- **Verified offsets (`docs/OFFSETS.md`)** — `BLES00816` symbol addresses, TOC (`r2`), MtDTI metadata, and hooked functions.

*Note: 4-player story co-op lobby/session hooks in `src/payload/coop4.c` are incomplete (`EA32_NULL` placeholders).*

## Build Prerequisites

- `clang` + `ld.lld` + `llvm-objcopy` (LLVM with PowerPC64 target support)
- Python 3
- Your own clean retail Resident Evil 5: Gold Edition PS3 dump (`BLES00816`)

```bash
make -C src/payload clean all
```

## Status

Shared **as-is / not maintained**. No game assets, ISOs, PKGs, EBOOTs, or copyrighted files are included.
