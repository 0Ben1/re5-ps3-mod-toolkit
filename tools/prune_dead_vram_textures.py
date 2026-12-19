#!/usr/bin/env python3
"""Replace strictly unreferenced (dead) retail textures inside modded RE5 PS3 .arc archives
with valid 240-byte 4x4 DXT1 PS3 \\x00XET stubs to eliminate RSX VRAM OOM freezes.

Safety rule (zero visual quality loss, zero false positives):
  A .tex entry is stubbed ONLY IF ALL FOUR conditions hold:
    1. It was referenced by an active submesh material (ints[6..14]) in the CLEAN retail archive.
    2. It is referenced by ZERO active submesh materials (ints[6..14]) across ALL .mod files
       in the MODDED archive.
    3. Its basename does NOT appear anywhere in any non-TEX/non-MOD file in the archive
       (e.g. .efl, .sdl, .xfs, .lmt).
    4. Its current uncompressed size is > 240 bytes.

Also re-wraps any corresponding SFH copy in mods/hdd_sfh/ or mods/hdd_sfh_event/
preserving the exact SFH flags (0 or 1) used by retail BLES00816.
"""
from __future__ import annotations

import os
import pathlib
import struct
import sys
import zlib

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

import mt_arc_tool as arc
import re5_ps3_compiler as rc
import sfh_wrap

CLEAN_ARC_ROOT = pathlib.Path(os.environ.get("RE5_CLEAN_ARC_ROOT", str(pathlib.Path.home() / "Games/ps3/games/RE5_BLES00816_clean/PS3_GAME/USRDIR/nativePS3/Image/Archive")))
MOD_ARC_ROOT = REPO_ROOT / "mods/nativePS3/Image/Archive"
HDD_SFH_DIR = REPO_ROOT / "mods/hdd_sfh"
HDD_SFH_EVT_DIR = REPO_ROOT / "mods/hdd_sfh_event"

TEX_HASH = 0x241F5DEB
MOD_HASH = 0x58A15856


def dec_entry(buf: bytes, e: arc.ArcEntry) -> bytes:
    raw = buf[e.offset : e.offset + e.comp_size]
    return zlib.decompress(raw) if e.comp_size != e.raw_size else raw


def active_mod_textures(buf: bytes, entries: list[arc.ArcEntry]) -> tuple[set[str], set[str]]:
    """Return (declared_textures, active_used_textures) across all MODs in an ARC."""
    declared: set[str] = set()
    used: set[str] = set()
    for e in entries:
        if e.type_hash != MOD_HASH:
            continue
        d = dec_entry(buf, e)
        if len(d) < 72 or d[:4] != b"\x00DOM":
            continue
        _ver, _bc, mc, matc = struct.unpack(">HHHH", d[4:12])
        tcnt = struct.unpack(">I", d[32:36])[0]
        moff, meshoff = struct.unpack(">II", d[52:60])
        tnames: list[str] = []
        for i in range(tcnt):
            tn = d[moff + i * 64 : moff + (i + 1) * 64].split(b"\x00", 1)[0]
            s = tn.decode("ascii", "replace").replace("\\", "/").lower()
            tnames.append(s)
            declared.add(s)
        used_mats = {
            struct.unpack(">HH", d[meshoff + i * 52 : meshoff + i * 52 + 4])[1]
            for i in range(mc)
        }
        mat_base = moff + tcnt * 64
        for m in used_mats:
            if m >= matc:
                continue
            mbuf = d[mat_base + m * 160 : mat_base + (m + 1) * 160]
            for k in range(6, 15):
                sv = struct.unpack(">I", mbuf[k * 4 : (k + 1) * 4])[0]
                if 1 <= sv <= tcnt:
                    used.add(tnames[sv - 1])
    return declared, used


def prune_one_arc(mod_path: pathlib.Path, clean_path: pathlib.Path, stub_tex: bytes) -> tuple[int, int, int, int]:
    """Prune dead textures in mod_path. Returns (n_stubbed, vram_saved, old_comp_sz, new_comp_sz)."""
    mb = mod_path.read_bytes()
    cb = clean_path.read_bytes()
    _me, _mv, mes = arc.parse_arc(mb)
    _ce, _cv, ces = arc.parse_arc(cb)

    _cdecl, cused = active_mod_textures(cb, ces)
    mdecl, mused = active_mod_textures(mb, mes)

    other_blobs = b"".join(
        dec_entry(mb, e).lower()
        for e in mes
        if e.type_hash not in (TEX_HASH, MOD_HASH)
    )

    stub_targets: set[str] = set()
    vram_saved = 0
    for e in mes:
        if e.type_hash != TEX_HASH or e.raw_size <= len(stub_tex):
            continue
        pl = e.path.replace("\\", "/").lower()
        bn = pl.rsplit("/", 1)[-1].encode("ascii", "ignore")
        # Strict 4-point safety check: used in clean, dead in mod, unreferenced elsewhere
        if pl in cused and pl in mdecl and pl not in mused and bn not in other_blobs:
            stub_targets.add(pl)
            vram_saved += e.raw_size - len(stub_tex)

    if not stub_targets:
        return 0, 0, len(mb), len(mb)

    replacements = {
        (e.path.replace("\\", "/"), TEX_HASH): stub_tex
        for e in mes
        if e.type_hash == TEX_HASH and e.path.replace("\\", "/").lower() in stub_targets
    }
    tmp_out = mod_path.with_suffix(".arc.tmp")
    rc.repack_arc_v8(mod_path, replacements=replacements, additions=[], out_arc_path=tmp_out)
    new_arc = tmp_out.read_bytes()

    # Verify repacked archive parses and every entry decompresses cleanly
    _ne, _nv, nes = arc.parse_arc(new_arc)
    assert len(nes) == len(mes), f"Entry count mismatch in {mod_path.name}"
    for e in nes:
        dec = dec_entry(new_arc, e)
        assert len(dec) == e.raw_size, f"Decompress length mismatch for {e.path} in {mod_path.name}"
        if e.type_hash == TEX_HASH and e.path.replace("\\", "/").lower() in stub_targets:
            assert dec == stub_tex

    os.replace(tmp_out, mod_path)

    # Re-wrap matching SFH copy if present, preserving exact SFH flags!
    rel = mod_path.relative_to(MOD_ARC_ROOT)
    sfh_path = (HDD_SFH_EVT_DIR / rel.name) if rel.parts[0] == "event" else (HDD_SFH_DIR / rel.name)
    if sfh_path.is_file():
        old_sfh_hdr = sfh_path.read_bytes()[:16]
        magic, ver, flags, _orig_len = struct.unpack(">4sHHI", old_sfh_hdr[:12])
        assert magic == b"\x00SFH" and ver == 1, f"Bad SFH header on {sfh_path}"
        new_sfh = sfh_wrap.encode_sfh(new_arc, flags=flags)
        sfh_path.write_bytes(new_sfh)

    return len(stub_targets), vram_saved, len(mb), len(new_arc)


def main() -> int:
    stub_tex = rc.make_solid_re5_tex((128, 128, 128, 255), size=16, fmt="DXT1", flags=rc.TEX_FLAG_BM)
    assert len(stub_tex) == 240 and stub_tex[:4] == b"\x00XET", f"Unexpected stub tex len={len(stub_tex)}"

    total_arcs = 0
    total_stubbed = 0
    total_vram_saved = 0
    total_disk_saved = 0
    changed_list: list[str] = []

    for root, _dirs, files in os.walk(MOD_ARC_ROOT):
        for fn in sorted(files):
            if not fn.endswith(".arc"):
                continue
            mp = pathlib.Path(root) / fn
            rel = mp.relative_to(MOD_ARC_ROOT)
            cp = CLEAN_ARC_ROOT / rel
            if not cp.is_file():
                continue
            n_st, vram_sv, old_sz, new_sz = prune_one_arc(mp, cp, stub_tex)
            if n_st > 0:
                total_arcs += 1
                total_stubbed += n_st
                total_vram_saved += vram_sv
                total_disk_saved += old_sz - new_sz
                changed_list.append(str(rel))
                print(
                    f"[PRUNED] {str(rel):32s} stubbed={n_st:2d}  "
                    f"VRAM_saved={vram_sv/1048576:5.2f} MiB  "
                    f"ARC={old_sz/1048576:5.2f}->{new_sz/1048576:5.2f} MiB"
                )

    print(
        f"\nDONE: pruned {total_stubbed} dead textures across {total_arcs} archives | "
        f"Total RSX VRAM saved: {total_vram_saved/1048576:.2f} MiB | "
        f"Total compressed ARC saved: {total_disk_saved/1048576:.2f} MiB"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
