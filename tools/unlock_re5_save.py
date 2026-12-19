#!/usr/bin/env python3
"""Offline 100%-unlock save patcher for decrypted Resident Evil 5: Gold Edition
PS3 saves (BLES00816 / BLUS30491 — DATA0.DAT / savedata.bin exported via Apollo Save Tool).

Always writes a .bak copy on first patch before modifying any bytes, applies the
verified unlock masks from docs/OFFSETS.md, and updates the big-endian 32-bit
word-sum checksum at 0x08 across 0x10..0x4BBF when present.
"""
from __future__ import annotations

import argparse
import pathlib
import shutil
import struct
import sys

MAX_CURRENCY = 9_999_999  # 0x0098967F (verified EBOOT cap at 0x00AEA728 / 0x00AEA74C)
CHECKSUM_END = 0x4BC0


def dwadd_be(buf: bytearray, start: int, end_excl: int) -> int:
    total = 0
    for off in range(start, end_excl, 4):
        total = (total + struct.unpack_from(">I", buf, off)[0]) & 0xFFFFFFFF
    return total


def patch_save_bytes(raw: bytes, *, sranks: bool = True, max_inventory: bool = False) -> tuple[bytearray, int | None]:
    if len(raw) < 0x3F48:
        raise ValueError(f"Save file too small ({len(raw)} bytes; expected >= 0x3F48 bytes)")
    buf = bytearray(raw)

    # Files, main figurines, cutscenes (file offset = cSaveData RAM offset + 0x08)
    struct.pack_into(">H", buf, 0x0082, 0xFFFF)
    struct.pack_into(">I", buf, 0x0084, 0xFFFFFFFF)
    struct.pack_into(">H", buf, 0x008A, 0xFFFF)
    struct.pack_into(">I", buf, 0x008C, 0xFFFFFFFF)
    struct.pack_into(">I", buf, 0x0090, 0xFFFFFFFF)

    # Shop items & upgrades
    struct.pack_into(">I", buf, 0x0094, 0xFFFFFFFF)
    struct.pack_into(">I", buf, 0x0098, 0xFFFFFFFF)

    # Bonus features (costumes, filters, figures, Mercenaries, infinite ammo unlocks)
    for off in (0x00A4, 0x00A8, 0x00AC):
        struct.pack_into(">I", buf, off, 0xFFFFFFFF)

    # Max Gold & Exchange Points
    struct.pack_into(">I", buf, 0x00E0, MAX_CURRENCY)
    struct.pack_into(">I", buf, 0x00E4, MAX_CURRENCY)

    # All 16 main campaign chapters cleared across Amateur, Normal, Veteran, Professional
    for off in (0x0108, 0x010C, 0x0110, 0x0114):
        cur = struct.unpack_from(">I", buf, off)[0]
        struct.pack_into(">I", buf, off, cur | 0x0000FFFF)

    # All 30 BSAA emblems
    cur_emb = struct.unpack_from(">I", buf, 0x0118)[0]
    struct.pack_into(">I", buf, 0x0118, cur_emb | 0x3FFFFFFF)

    # Gold Edition Extra Episodes (Lost in Nightmares, Desperate Escape), all 4 difficulties
    for off in (0x3F40, 0x3F44):
        cur_ep = struct.unpack_from(">I", buf, off)[0]
        struct.pack_into(">I", buf, off, cur_ep | 0x0000000F)

    if sranks:
        for i in range(64):
            buf[0x08D8 + i * 0x0C] = 1

    if max_inventory:
        # Storage box (54 slots, stride 0x0C): only bump non-zero stacks
        for i in range(0x36):
            off = 0x315A + i * 0x0C
            if struct.unpack_from(">H", buf, off)[0] > 0:
                struct.pack_into(">H", buf, off, 9999)
                buf[0x315E + i * 0x0C] = 0x34
        # Chris & Sheva 9-slot active inventories (stride 0x2C)
        for qty_base, inf_base in ((0x3696, 0x36AF), (0x3AB6, 0x3ACF)):
            for i in range(9):
                qoff = qty_base + i * 0x2C
                if struct.unpack_from(">H", buf, qoff)[0] > 0:
                    struct.pack_into(">H", buf, qoff, 9999)
                    buf[inf_base + i * 0x2C] = 0x34

    csum = None
    if len(buf) >= CHECKSUM_END:
        old_csum = struct.unpack_from(">I", buf, 0x08)[0]
        if old_csum == dwadd_be(bytearray(raw), 0x10, CHECKSUM_END):
            csum = dwadd_be(buf, 0x10, CHECKSUM_END)
            struct.pack_into(">I", buf, 0x08, csum)
    return buf, csum


def main() -> int:
    ap = argparse.ArgumentParser(description="Unlock all RE5 Gold (BLES00816) content in a decrypted PS3 save file.")
    ap.add_argument("save_path", help="Path to decrypted DATA0.DAT or savedata.bin")
    ap.add_argument("--no-sranks", action="store_true", help="Leave chapter rank medals untouched")
    ap.add_argument("--max-inventory", action="store_true", help="Also set occupied inventory/storage stacks to 9999 + infinite flag")
    args = ap.parse_args()

    targets = [pathlib.Path(args.save_path)]

    for path in targets:
        bak = path.with_suffix(path.suffix + ".bak")
        if not bak.exists():
            shutil.copy2(path, bak)
            print(f"[BACKUP] {bak}")
        patched, csum = patch_save_bytes(
            path.read_bytes(),
            sranks=not args.no_sranks,
            max_inventory=args.max_inventory,
        )
        path.write_bytes(patched)
        cs_msg = f"checksum updated -> 0x{csum:08X}" if csum is not None else "no matching dwadd(0x10..0x4BBF) checksum header detected (left 0x08 unchanged)"
        print(f"[UNLOCK] Patched {path} ({len(patched):,} bytes; {cs_msg}).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
