#!/usr/bin/env python3
"""Inject the freestanding PPC64 BLES00816 mod menu payload into EBOOT.ELF
using spare PT_LOAD[2] at VA 0x01B00000, patch the verified PRX and live-toggle
hook sites, audit every generated branch, and re-sign to mods/EBOOT.BIN.

Never modifies work/eboot/EBOOT.ELF, work/eboot/EBOOT.BIN, or the clean backup.
"""
from __future__ import annotations

import os
import pathlib
import shutil
import struct
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ORIG_ELF = ROOT / "work/eboot/EBOOT.ELF"
ORIG_BIN = ROOT / "work/eboot/EBOOT.BIN"
PAYLOAD_ELF = ROOT / "build/payload/re5_coop4.elf"
PAYLOAD_BIN = ROOT / "build/payload/re5_coop4.bin"
OUT_ELF = ROOT / "build/EBOOT_modded.ELF"
OUT_BIN = ROOT / "mods/EBOOT.BIN"
SELF_REBUILDER = pathlib.Path(shutil.which("self_rebuilder") or str(pathlib.Path.home() / ".local/bin/self_rebuilder"))
MAKE_SELF_BIN = pathlib.Path(
    shutil.which("make_self")
    or os.environ.get("MAKE_SELF_BIN", "make_self")
)
MAKE_SELF_NPDRM_BIN = pathlib.Path(
    shutil.which("make_self_npdrm")
    or os.environ.get("MAKE_SELF_NPDRM_BIN", "make_self_npdrm")
)
NPDRM_CONTENT_ID = "EP0102-BLES00816_00-0000000000000000"
OUT_HDD_UEXEC = ROOT / "mods/hdd_uexec/EBOOT.BIN"
OUT_HDD_EXEC = ROOT / "mods/hdd_exec/EBOOT.BIN"
FSELF_BIN = ROOT / "build/fself"

PAYLOAD_VA = 0x01B00000
SEG_ALIGN = 0x10000
LOAD0_VA, LOAD0_FSZ = 0x00010000, 0x0159C3E0
LOAD1_OFF, LOAD1_VA, LOAD1_FSZ = 0x015A0000, 0x015B0000, 0x00243C10
LD_R2_40_R1 = 0xE8410028
PPC_NOP = 0x60000000

# (va, expected_be32_words, symbol_name, is_link_bl, require_ld_r2_after)
HOOK_PATCHES: list[tuple[int, list[int], str, bool, bool]] = [
    # --- Verified PRX overlay & input wrappers (`bl`, followed by `ld r2, 40(1)`) ---
    (0x00C2FA8C, [0x48784FC5], "hook_pad_get_data",      True, True),
    (0x00C426F0, [0x487722A1], "hook_gcm_get_config",    True, True),
    (0x00C43818, [0x48771059], "hook_gcm_set_disp_buf",  True, True),
    (0x00C43890, [0x48770FE1], "hook_gcm_set_disp_buf",  True, True),
    (0x00C438FC, [0x48770F75], "hook_gcm_set_disp_buf",  True, True),
    (0x00C43974, [0x48770EFD], "hook_gcm_set_disp_buf",  True, True),
    (0x00C43F38, [0x48770939], "hook_gcm_set_disp_buf",  True, True),
    (0x00F908E0, [0x48423EB1], "hook_gcm_set_flip_cmd",  True, True),
    (0x00C3D868, [0x487778E9], "hook_resc_set_src",      True, True),
    (0x00C3F1A0, [0x48775FB1], "hook_resc_set_src",      True, True),
    (0x00C3D894, [0x4877783D], "hook_resc_convert_flip", True, True),
    (0x00C43ADC, [0x487715F5], "hook_resc_convert_flip", True, True),

    # --- Verified live-toggle gameplay hooks (`b`) ---
    (0x0085EEB4, [0xB12A0004], "hook_inf_hp_1",          False, False),
    (0x0085EF38, [0xB16A0004], "hook_inf_hp_2",          False, False),
    (0x009C6FB0, [0x801700C4, 0x2F800001, 0x419E006C], "hook_invincible", False, False),
    (0x001A7AB4, [0x92F80008], "hook_inf_ammo_1",        False, False),
    (0x001A812C, [0x929B0008], "hook_inf_ammo_2",        False, False),
    (0x009D2B18, [0x90040008], "hook_inf_ammo_3",        False, False),
    (0x0053F9E8, [0x409D0008], "hook_one_hit_kill",      False, False),
    (0x008609FC, [0xFC60D890], "hook_speed_2x",          False, False),
    (0x008607C8, [0xFF601890], "hook_speed_4x",          False, False),
    (0x00725218, [0x39000DAC], "hook_vehicle_hp",        False, False),

    # --- Verified cSaveData auto-capture, unlock-all & max gold/points hooks (`b`) ---
    (0x00AEA728, [0x3D200098, 0x800300D8, 0x6129967F, 0x7C840214], "hook_add_money", False, False),
    (0x00AEA74C, [0x3D200098, 0x800300DC, 0x6129967F, 0x7C840214], "hook_add_point", False, False),
    (0x00AEA770, [0x5484103A], "hook_extra_ep_chk",      False, False),
    (0x00AEA5DC, [0x38000001], "hook_chap_chk_1",        False, False),
    (0x00AEA638, [0x2F840000], "hook_chap_chk_2",        False, False),

    # --- Verified Mercenaries QA hooks (`b`) ---
    (0x0001E924, [0xEC00F828], "hook_merc_combo",        False, False),
    (0x0001E944, [0xD00B0404], "hook_merc_chain",        False, False),
    (0x0001E984, [0xD00B040C], "hook_merc_bonus",        False, False),
    (0x00022EF4, [0x396B0001], "hook_merc_kills",        False, False),

    # --- Diagnostic SFH error logger (`b` at prologue `stdu 1, -144(1)`) ---
    (0x00B6C7FC, [0xF821FF71], "hook_sfh_error",         False, False),

    # --- Zero-overhead cold-path OOM/abort/GCM-error safety loggers ---
    (0x00B2AA88, [0x3BA00000], "hook_oom_pool",          False, False),
    (0x00B2A650, [0x3BE00000], "hook_oom_738a",          False, False),
    (0x00B2A6E4, [0x3BE00000], "hook_oom_738b",          False, False),
    (0x00B2B138, [0x3BE00000], "hook_oom_660a",          False, False),
    (0x00B2B1E0, [0x3BE00000], "hook_oom_660b",          False, False),
    (0x00B2BB88, [0x3AA00000], "hook_oom_rsxa",          False, False),
    (0x00B2BC08, [0x3AA00000], "hook_oom_rsxb",          False, False),
    (0x00FF57F4, [0xF821FF41], "hook_abort",             False, False),
    (0x00C4FB24, [0x39600000], "hook_gcm_cb_err",        False, False),
]


def load_elf_symbols(elf_path: pathlib.Path) -> tuple[dict[str, tuple[int, str]], tuple[int, int]]:
    sec_out = subprocess.check_output(["readelf", "-SW", str(elf_path)], text=True)
    text_range = (0, 0)
    sec_by_idx: dict[str, str] = {}
    for line in sec_out.splitlines():
        s = line.strip()
        if not s.startswith("["):
            continue
        rb = s.find("]")
        idx = s[1:rb].strip()
        if not idx.isdigit():
            continue
        parts = s[rb + 1 :].split()
        if len(parts) < 5:
            continue
        name, _typ, addr_s, _off_s, size_s = parts[:5]
        sec_by_idx[idx] = name
        if name == ".text":
            a = int(addr_s, 16)
            text_range = (a, a + int(size_s, 16))

    sym_out = subprocess.check_output(["readelf", "-sW", str(elf_path)], text=True)
    syms: dict[str, tuple[int, str]] = {}
    for line in sym_out.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[0].endswith(":") and parts[0][:-1].isdigit():
            val = int(parts[1], 16)
            ndx = parts[6]
            name = parts[7]
            if name.startswith("__long_branch_"):
                raise RuntimeError(f"Unsafe linker long-branch thunk emitted: {name} @ 0x{val:08X}")
            syms[name] = (val, sec_by_idx.get(ndx, ndx))
    return syms, text_range


def audit_payload_text(payload_bin: bytes, text_range: tuple[int, int]) -> None:
    t0, t1 = text_range
    allowed_ext = {
        0x013B2950, 0x013B29F0, 0x013B4990, 0x013B4870, 0x013B4790,
        0x013B50D0, 0x013B5150, 0x013B4A50,
        0x0085EEB8, 0x0085EF3C, 0x009C6FBC, 0x009C7024,
        0x001A7AB8, 0x001A8130, 0x009D2B1C, 0x0053F9EC, 0x0053F9F0,
        0x00860A00, 0x008607CC, 0x0072521C,
        0x00AEA738, 0x00AEA75C, 0x00AEA774, 0x00AEA5E0, 0x00AEA63C,
        0x0001E928, 0x0001E948, 0x0001E988, 0x00022EF8, 0x00B6C800,
        0x00B2AA8C, 0x00B2A654, 0x00B2A6E8, 0x00B2B13C, 0x00B2B1E4,
        0x00B2BB8C, 0x00B2BC0C, 0x00FF57F8, 0x00C4FB28,
    }
    for pc in range(t0, t1, 4):
        w = struct.unpack(">I", payload_bin[pc - PAYLOAD_VA : pc - PAYLOAD_VA + 4])[0]
        if (w >> 26) == 18:  # I-form b / bl
            aa = (w >> 1) & 1
            li = w & 0x03FFFFFC
            if li & 0x02000000:
                li -= 0x04000000
            tgt = li if aa else (pc + li)
            if not (t0 <= tgt < t1 or tgt in allowed_ext):
                raise RuntimeError(
                    f"Unexpected branch target in payload .text at 0x{pc:08X} -> 0x{tgt:08X}"
                )


def encode_branch(src_va: int, dst_va: int, link: bool) -> int:
    delta = dst_va - src_va
    if (delta & 3) != 0:
        raise ValueError(f"Unaligned branch 0x{src_va:08X} -> 0x{dst_va:08X}")
    if not (-0x02000000 <= delta < 0x02000000):
        raise ValueError(f"Branch out of +-32 MiB range: 0x{src_va:08X} -> 0x{dst_va:08X} (delta={delta:#x})")
    return 0x48000000 | (delta & 0x03FFFFFC) | (1 if link else 0)


def va_to_off(va: int) -> int:
    if LOAD0_VA <= va < LOAD0_VA + LOAD0_FSZ:
        return va - LOAD0_VA
    if LOAD1_VA <= va < LOAD1_VA + LOAD1_FSZ:
        return LOAD1_OFF + (va - LOAD1_VA)
    raise ValueError(f"VA 0x{va:08X} not in EBOOT LOAD[0..1]")


def align_up(n: int, align: int) -> int:
    return (n + align - 1) & ~(align - 1)


def main() -> int:
    for p in (ORIG_ELF, ORIG_BIN, PAYLOAD_ELF, PAYLOAD_BIN, SELF_REBUILDER):
        if not p.is_file():
            raise FileNotFoundError(f"Missing required file: {p}")

    syms, text_range = load_elf_symbols(PAYLOAD_ELF)
    pbin = PAYLOAD_BIN.read_bytes()
    if struct.unpack(">II", pbin[:8]) != (0x52453534, 0x00020000):
        raise RuntimeError("Invalid payload header magic/version at 0x01B00000")
    audit_payload_text(pbin, text_range)

    rx_end = syms["__rx_end"][0]
    rw_start = syms["__rw_start"][0]
    bss_end = syms["__bss_end"][0]
    if (rw_start - PAYLOAD_VA) % SEG_ALIGN != 0:
        raise RuntimeError(f"__rw_start 0x{rw_start:08X} is not 64 KiB aligned")

    rx_size = align_up(rx_end - PAYLOAD_VA, 0x1000)
    rw_off_in_bin = rw_start - PAYLOAD_VA
    rw_raw = pbin[rw_off_in_bin:] if rw_off_in_bin < len(pbin) else b""
    rw_size = align_up(max(len(rw_raw), bss_end - rw_start), 0x1000)

    rx_bytes = pbin[: rx_end - PAYLOAD_VA] + b"\x00" * (rx_size - (rx_end - PAYLOAD_VA))
    rw_bytes = rw_raw + b"\x00" * (rw_size - len(rw_raw))

    elf = bytearray(ORIG_ELF.read_bytes())
    e_phoff = struct.unpack(">Q", elf[32:40])[0]
    e_phentsize, e_phnum = struct.unpack(">HH", elf[54:58])
    if e_phentsize != 56 or e_phnum < 5:
        raise RuntimeError(f"Unexpected ELF64 PHDR layout: entsz={e_phentsize}, num={e_phnum}")

    # Verify spare PT_LOAD[2] (RX) and PT_LOAD[3] (RW) are empty before claiming them.
    for slot in (2, 3):
        ph_off = e_phoff + slot * 56
        p_type, _fl, _po, _pv, _pp, p_filesz, p_memsz, _al = struct.unpack(">IIQQQQQQ", elf[ph_off : ph_off + 56])
        if p_type != 1 or p_filesz != 0 or p_memsz != 0:
            raise RuntimeError(f"PT_LOAD[{slot}] is not an empty spare slot: type={p_type} fsz={p_filesz} msz={p_memsz}")

    # Relocate section header table to EOF so PT_LOAD[2..3] never sit past e_shoff.
    e_shoff = struct.unpack(">Q", elf[40:48])[0]
    e_shentsize, e_shnum = struct.unpack(">HH", elf[58:62])
    sh_bytes = b""
    if e_shoff and e_shnum and e_shentsize == 64:
        sh_end = e_shoff + e_shnum * e_shentsize
        sh_bytes = bytes(elf[e_shoff:sh_end])
        del elf[e_shoff:]

    rx_file_off = align_up(len(elf), SEG_ALIGN)
    elf.extend(b"\x00" * (rx_file_off - len(elf)))
    elf.extend(rx_bytes)

    rw_file_off = align_up(len(elf), SEG_ALIGN)
    elf.extend(b"\x00" * (rw_file_off - len(elf)))
    elf.extend(rw_bytes)

    tail_off = len(elf)
    if sh_bytes:
        new_shoff = align_up(len(elf), 8)
        elf.extend(b"\x00" * (new_shoff - len(elf)))
        elf.extend(sh_bytes)
        struct.pack_into(">Q", elf, 40, new_shoff)

    # Strict PS3 Cell Lv2 W^X segments matching Capcom's PHDR[0]/PHDR[1] PPU+SPU flags,
    # with strictly monotonic p_offset ordering across PHDR[0..4].
    struct.pack_into(
        ">IIQQQQQQ", elf, e_phoff + 2 * 56,
        1, 0x00400005, rx_file_off, PAYLOAD_VA, PAYLOAD_VA, rx_size, rx_size, SEG_ALIGN,
    )
    struct.pack_into(
        ">IIQQQQQQ", elf, e_phoff + 3 * 56,
        1, 0x00600006, rw_file_off, rw_start, rw_start, rw_size, rw_size, SEG_ALIGN,
    )
    struct.pack_into(">Q", elf, e_phoff + 4 * 56 + 8, tail_off)

    for va, expected_words, sym_name, is_bl, need_ld_r2 in HOOK_PATCHES:
        if sym_name not in syms:
            raise KeyError(f"Missing trampoline symbol: {sym_name}")
        dst_va, sec_name = syms[sym_name]
        if sec_name != ".text":
            raise RuntimeError(f"Symbol {sym_name} resolved to {sec_name}, expected .text code address")
        off = va_to_off(va)
        for i, exp in enumerate(expected_words):
            got = struct.unpack(">I", elf[off + i * 4 : off + (i + 1) * 4])[0]
            if got != exp:
                raise RuntimeError(
                    f"Mismatch at 0x{va + i * 4:08X} ({sym_name}): expected 0x{exp:08X}, got 0x{got:08X}"
                )
        if need_ld_r2:
            nxt = struct.unpack(">I", elf[off + 4 : off + 8])[0]
            if nxt != LD_R2_40_R1:
                raise RuntimeError(
                    f"Expected ld r2, 40(1) after bl at 0x{va:08X} ({sym_name}), got 0x{nxt:08X}"
                )
        insn = encode_branch(va, dst_va, link=is_bl)
        struct.pack_into(">I", elf, off, insn)
        for i in range(1, len(expected_words)):
            struct.pack_into(">I", elf, off + i * 4, PPC_NOP)

    OUT_ELF.parent.mkdir(parents=True, exist_ok=True)
    OUT_BIN.parent.mkdir(parents=True, exist_ok=True)
    OUT_ELF.write_bytes(elf)
    print(
        f"[INJECT] Wrote {OUT_ELF} ({len(elf):,} bytes): "
        f"PT_LOAD[2] off=0x{rx_file_off:X} va=0x{PAYLOAD_VA:08X} size=0x{rx_size:X} (R-X), "
        f"PT_LOAD[3] off=0x{rw_file_off:X} va=0x{rw_start:08X} size=0x{rw_size:X} (RW-), "
        f"{len(HOOK_PATCHES)} hook sites patched."
    )

    key_file = pathlib.Path.home() / ".ps3" / "app-key-315"
    if MAKE_SELF_BIN.is_file():
        subprocess.run([str(MAKE_SELF_BIN), str(OUT_ELF), str(OUT_BIN)], check=True, stdout=subprocess.DEVNULL)
        print(f"[SIGN]   Signed Disc SELF (app_type=4) -> {OUT_BIN} ({OUT_BIN.stat().st_size:,} bytes).")
    elif SELF_REBUILDER.is_file() and key_file.is_file():
        subprocess.run(
            [str(SELF_REBUILDER), str(OUT_ELF), str(OUT_BIN), str(ORIG_BIN)],
            check=True,
        )
        print(f"[SIGN]   Re-signed SELF via self_rebuilder -> {OUT_BIN} ({OUT_BIN.stat().st_size:,} bytes).")
    elif FSELF_BIN.is_file():
        subprocess.run([str(FSELF_BIN), str(OUT_ELF), str(OUT_BIN)], check=True)
        print(f"[FSELF]  Wrapped CFW Fake SELF via PSL1GHT fself -> {OUT_BIN} ({OUT_BIN.stat().st_size:,} bytes).")
    else:
        if OUT_BIN.exists():
            OUT_BIN.unlink()
        print(
            f"[ELF]    Modded ELF64 ready at {OUT_ELF} ({OUT_ELF.stat().st_size:,} bytes).\n"
            f"         Build {FSELF_BIN.relative_to(ROOT)} (PSL1GHT tools/fself) or add keys to ~/.ps3/ and re-run."
        )

    if MAKE_SELF_NPDRM_BIN.is_file():
        # Sign HDD Game Update NPDRM EBOOT.BIN (basename MUST stay literally "EBOOT.BIN" for NPD OMAC1!)
        OUT_HDD_EXEC.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(
            [str(MAKE_SELF_NPDRM_BIN), str(OUT_ELF), str(OUT_HDD_EXEC), NPDRM_CONTENT_ID],
            check=True, stdout=subprocess.DEVNULL,
        )
        print(f"[SIGN]   Signed HDD Free NPDRM EXEC (0x01) -> {OUT_HDD_EXEC} ({OUT_HDD_EXEC.stat().st_size:,} bytes).")

        # Build a 1-byte patched copy of make_self_npdrm with npd_app_type = 0x21 (UEXEC = Update Executable)
        uexec_tool = ROOT / "build/make_self_npdrm_uexec"
        raw_tool = bytearray(MAKE_SELF_NPDRM_BIN.read_bytes())
        npd_tpl = b"NPD\x00\x00\x00\x00\x01\x00\x00\x00\x03\x00\x00\x00\x01"
        idx = raw_tool.find(npd_tpl)
        if idx < 0:
            raise RuntimeError("Could not locate NPD template in make_self_npdrm")
        raw_tool[idx + 15] = 0x21  # UEXEC
        uexec_tool.write_bytes(raw_tool)
        uexec_tool.chmod(0o755)
        OUT_HDD_UEXEC.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(
            [str(uexec_tool), str(OUT_ELF), str(OUT_HDD_UEXEC), NPDRM_CONTENT_ID],
            check=True, stdout=subprocess.DEVNULL,
        )
        print(f"[SIGN]   Signed HDD Free NPDRM UEXEC (0x21) -> {OUT_HDD_UEXEC} ({OUT_HDD_UEXEC.stat().st_size:,} bytes).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
