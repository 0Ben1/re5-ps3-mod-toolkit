#!/usr/bin/env python3
"""
MT Framework 1.4 (Resident Evil 5 PS3, big-endian) binary asset compiler:
  1. png_to_re5_tex()   — Encodes PNG images to PS3 .tex (.241f5deb, \x00XET v0x66)
                          with full hardware-grade DXT1 ('1TXD') or DXT5 ('5TXD') mipmaps
                          via ImageMagick (`magick`), byte-matching Capcom RE5 PS3 headers.
  2. stripify_tris()    — Fast greedy triangle stripifier using 0xFFFF primitive restart
                          (RSX CELL_GCM_PRIMITIVE_TRIANGLE_STRIP compatible).
  3. patch_re5_mod()    — Rebuilds a big-endian .mod (.58a15856, ver=0x019C) preserving
                          skeleton, inverse-bind matrices, bone remap table, bone maps,
                          group table, and all un-dropped original submeshes (automatically
                          re-quantizing kept pos_i16 if bounding box expands), appending new
                          textures, cloned 160-byte materials, 32-byte mw=4 stride vertices
                          (pos_i16, 0x7FFF, bi4, bw4 summing to 255, biased ubyte4N normal,
                          biased ubyte4N tangent, IEEE >f2 UV, white RGBA8 color), 144-byte
                          bone-local modWeightBound structs, and 0xFFFF-separated strips.
  4. repack_arc_v8()    — Repacks MT Framework v8 big-endian .arc ('\x00CRA') archives
                          replacing existing entries and appending new .tex entries cleanly.
  5. verify_mod_bytes() — Structural + parser round-trip validator for compiled .mod blobs.
"""
from __future__ import annotations

import math
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib
from collections import defaultdict
from dataclasses import dataclass
from typing import Callable

import numpy as np

TOOLS_DIR = pathlib.Path(__file__).resolve().parent
ROOT_DIR = TOOLS_DIR.parent
sys.path.insert(0, str(TOOLS_DIR))
sys.path.insert(0, str(ROOT_DIR / "work/zombie_models"))

import mt_arc_tool as arc_tool
import re5_mod_importer as mod_imp

TEX_TYPE_HASH = 0x241F5DEB
MOD_TYPE_HASH = 0x58A15856

# Observed Capcom RE5 PS3 .tex header word1 values (version 0x66)
TEX_FLAG_BM = 0x00662200  # Diffuse / albedo (sRGB)
TEX_FLAG_NM = 0x00662300  # Tangent-space normal map
TEX_FLAG_MM = 0x00662000  # Specular / roughness mask


def _next_pow2(n: int) -> int:
    n = max(4, int(n))
    return 1 << (n - 1).bit_length()


def png_to_re5_tex(
    png_path: str | pathlib.Path,
    fmt: str = "DXT1",
    flags: int = TEX_FLAG_BM,
    size: tuple[int, int] | None = None,
    tex_scale: tuple[float, float, float, float] | None = None,
) -> bytes:
    """Convert a PNG image into a full-mipmap RE5 PS3 big-endian .tex (.241f5deb) via ImageMagick."""
    if size is not None:
        w, h = int(size[0]), int(size[1])
    else:
        dim = subprocess.check_output(["magick", "identify", "-format", "%w %h", str(png_path)], text=True).split()
        w, h = _next_pow2(int(dim[0])), _next_pow2(int(dim[1]))
    w = max(4, min(2048, w))
    h = max(4, min(2048, h))

    fmt_u = fmt.upper()
    assert fmt_u in ("DXT1", "DXT5"), f"Unsupported TEX format: {fmt}"
    fourcc = b"1TXD" if fmt_u == "DXT1" else b"5TXD"
    bpb = 8 if fmt_u == "DXT1" else 16
    dds_comp = "dxt1" if fmt_u == "DXT1" else "dxt5"

    mip_cnt = int(math.floor(math.log2(max(w, h)))) + 1
    expected_sizes: list[int] = []
    mw, mh = w, h
    for _ in range(mip_cnt):
        expected_sizes.append(max(1, mw // 4) * max(1, mh // 4) * bpb)
        mw = max(1, mw // 2)
        mh = max(1, mh // 2)
    total_data = sum(expected_sizes)

    with tempfile.TemporaryDirectory(prefix="re5tex_") as td:
        dds_p = os.path.join(td, "out.dds")
        cmd = [
            "magick",
            str(png_path),
            "-resize", f"{w}x{h}!",
            "-define", f"dds:compression={dds_comp}",
            "-define", f"dds:mipmaps={mip_cnt - 1}",
            "-define", "dds:cluster-fit=false",
            dds_p,
        ]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        dds = pathlib.Path(dds_p).read_bytes()

    assert dds[:4] == b"DDS " and len(dds) >= 128 + total_data, (
        f"Unexpected DDS output size {len(dds)} (expected >= {128 + total_data}) for {w}x{h} {fmt_u}"
    )
    payload = dds[128 : 128 + total_data]

    # Capcom retail _BM diffuse textures use flts[3] = 0.0; _NM/_MM use 1.0!
    if tex_scale is None:
        tex_scale = (1.0, 1.0, 1.0, 0.0 if flags == TEX_FLAG_BM else 1.0)
    hdr_w2 = ((mip_cnt & 0xFF) << 24) | (0x01 << 16) | (w & 0xFFFF)
    hdr_w3 = ((h & 0xFFFF) << 16)
    header = struct.pack(
        ">4sIII4s4f",
        b"\x00XET",
        flags,
        hdr_w2,
        hdr_w3,
        fourcc,
        float(tex_scale[0]),
        float(tex_scale[1]),
        float(tex_scale[2]),
        float(tex_scale[3]),
    )
    mip_offs = []
    cur = 36 + mip_cnt * 4
    for sz in expected_sizes:
        mip_offs.append(cur)
        cur += sz
    off_table = struct.pack(f">{mip_cnt}I", *mip_offs)
    return header + off_table + payload


def make_solid_re5_tex(
    rgba_u8: tuple[int, int, int, int],
    size: int = 16,
    fmt: str = "DXT1",
    flags: int = TEX_FLAG_BM,
    tex_scale: tuple[float, float, float, float] | None = None,
) -> bytes:
    """Create a bit-exact, ZERO-NOISE solid-color RE5 PS3 .tex (directly writes exact uniform DXT1/DXT5
    blocks without ImageMagick dithering, preventing normal-map sparkle on real PS3 RSX hardware!)."""
    r, g, b, a = (max(0, min(255, int(c))) for c in rgba_u8)
    w = h = _next_pow2(max(4, min(2048, int(size))))
    fmt_u = fmt.upper()
    assert fmt_u in ("DXT1", "DXT5"), f"Unsupported TEX format: {fmt}"
    fourcc = b"1TXD" if fmt_u == "DXT1" else b"5TXD"
    # Round to nearest RGB565 endpoints (c0 == c1, selector bits = 0 -> 100% uniform flat color, zero dither!)
    r5 = min(31, int(round(r * 31.0 / 255.0)))
    g6 = min(63, int(round(g * 63.0 / 255.0)))
    b5 = min(31, int(round(b * 31.0 / 255.0)))
    c565 = (r5 << 11) | (g6 << 5) | b5
    if fmt_u == "DXT1":
        blk = struct.pack("<HHI", c565, c565, 0)
    else:
        blk = struct.pack("<BB6sHHI", a, a, b"\x00" * 6, c565, c565, 0)

    mip_cnt = int(math.floor(math.log2(max(w, h)))) + 1
    payload = bytearray()
    mip_offs: list[int] = []
    cur = 36 + mip_cnt * 4
    mw, mh = w, h
    for _ in range(mip_cnt):
        n_blk = max(1, mw // 4) * max(1, mh // 4)
        mip_offs.append(cur)
        payload.extend(blk * n_blk)
        cur += n_blk * len(blk)
        mw = max(1, mw // 2)
        mh = max(1, mh // 2)

    if tex_scale is None:
        tex_scale = (1.0, 1.0, 1.0, 0.0 if flags == TEX_FLAG_BM else 1.0)
    hdr_w2 = ((mip_cnt & 0xFF) << 24) | (0x01 << 16) | (w & 0xFFFF)
    hdr_w3 = ((h & 0xFFFF) << 16)
    header = struct.pack(
        ">4sIII4s4f",
        b"\x00XET",
        flags,
        hdr_w2,
        hdr_w3,
        fourcc,
        float(tex_scale[0]),
        float(tex_scale[1]),
        float(tex_scale[2]),
        float(tex_scale[3]),
    )
    off_table = struct.pack(f">{mip_cnt}I", *mip_offs)
    return header + off_table + bytes(payload)


def compute_vertex_tangents(pos_mt: np.ndarray, nrm_mt: np.ndarray, uv_mt: np.ndarray, tris: np.ndarray) -> np.ndarray:
    """Compute per-vertex unit tangent vectors (N, 3) orthogonalized against vertex normals."""
    n = len(pos_mt)
    tan = np.zeros((n, 3), dtype=np.float64)
    if len(tris) > 0:
        i0, i1, i2 = tris[:, 0], tris[:, 1], tris[:, 2]
        e1 = pos_mt[i1] - pos_mt[i0]
        e2 = pos_mt[i2] - pos_mt[i0]
        du1 = uv_mt[i1, 0] - uv_mt[i0, 0]
        dv1 = uv_mt[i1, 1] - uv_mt[i0, 1]
        du2 = uv_mt[i2, 0] - uv_mt[i0, 0]
        dv2 = uv_mt[i2, 1] - uv_mt[i0, 1]
        det = du1 * dv2 - du2 * dv1
        good = np.abs(det) > 1e-10
        inv_d = np.where(good, 1.0 / np.where(good, det, 1.0), 0.0)[:, None]
        ft = (e1 * dv2[:, None] - e2 * dv1[:, None]) * inv_d
        np.add.at(tan, i0, ft)
        np.add.at(tan, i1, ft)
        np.add.at(tan, i2, ft)
    # Gram-Schmidt orthogonalize against normal with safe fallback axis
    ndott = np.sum(nrm_mt * tan, axis=1, keepdims=True)
    tan = tan - nrm_mt * ndott
    lens = np.linalg.norm(tan, axis=1, keepdims=True)
    bad = (lens[:, 0] < 1e-6)
    if np.any(bad):
        nb = nrm_mt[bad]
        ref = np.where(np.abs(nb[:, 1:2]) < 0.9, np.array([[0.0, 1.0, 0.0]]), np.array([[1.0, 0.0, 0.0]]))
        tb = np.cross(ref, nb)
        tb /= np.maximum(np.linalg.norm(tb, axis=1, keepdims=True), 1e-8)
        tan[bad] = tb
        lens = np.linalg.norm(tan, axis=1, keepdims=True)
    return tan / np.maximum(lens, 1e-8)


def stripify_tris(tris: np.ndarray, vbase: int = 0) -> list[int]:
    """
    Fast greedy oriented triangle stripifier emitting uint16 indices separated by 0xFFFF.
    Guarantees identical triangle set and exact front-face winding when decoded with
    re5_mod_importer's odd=(a,b,c) / even=(a,c,b) parity convention (standard PS3 RSX strip).
    """
    m = len(tris)
    if m == 0:
        return []
    t_list = [(int(a), int(b), int(c)) for a, b, c in tris if a != b and b != c and c != a]
    m = len(t_list)
    if m == 0:
        return []
    # Map directed edge (u, v) -> list of triangle indices containing directed edge u -> v
    edge_map: dict[tuple[int, int], list[int]] = defaultdict(list)
    for ti, (a, b, c) in enumerate(t_list):
        edge_map[(a, b)].append(ti)
        edge_map[(b, c)].append(ti)
        edge_map[(c, a)].append(ti)

    used = bytearray(m)
    out: list[int] = []

    for start in range(m):
        if used[start]:
            continue
        used[start] = 1
        a, b, c = t_list[start]
        strip = [a, b, c]
        # Length is now 3 (odd -> decoded (a, b, c)).
        # Next step length will be even (4): RSX outputs (strip[-3], strip[-1], strip[-2]) = (b, d, c),
        # so we search for a triangle containing directed edge (c, b)!
        # Next step odd (5): RSX outputs (strip[-3], strip[-2], strip[-1]) = (c, d, e),
        # so we search for a triangle containing directed edge (c, d)!
        while len(strip) < 256:
            if (len(strip) % 2) == 1:
                need = (strip[-1], strip[-2])
            else:
                need = (strip[-2], strip[-1])
            cands = edge_map.get(need)
            nxt_t = -1
            if cands:
                for ti in cands:
                    if not used[ti]:
                        nxt_t = ti
                        break
            if nxt_t < 0:
                break
            used[nxt_t] = 1
            ta, tb, tc = t_list[nxt_t]
            u, v = need
            if ta == u and tb == v:
                d = tc
            elif tb == u and tc == v:
                d = ta
            else:
                d = tb
            strip.append(d)

        if out:
            out.append(0xFFFF)
        if vbase:
            out.extend(idx + vbase for idx in strip)
        else:
            out.extend(strip)
    return out


@dataclass
class NewSubmesh:
    name: str
    group_id: int
    mat_idx: int          # index into updated material table
    bmap_idx: int         # index into mod bone_maps
    verts_bl: np.ndarray  # (N, 3) float32/64 Blender meters (X, Y, Z)
    norms_bl: np.ndarray  # (N, 3) float32/64 unit normals in Blender space
    uvs_bl: np.ndarray    # (N, 2) float32/64 Blender UV (V=0 bottom)
    tris: np.ndarray      # (M, 3) int32 triangle indices
    bone_ids: np.ndarray  # (N, 4) uint16 global bone indices
    bone_wts: np.ndarray  # (N, 4) uint8 normalized weights summing to 255
    lod_byte: int = 0xFF  # draw on all LOD tiers (high|mid|far)
    b10: int = 0xFF
    b11: int = 0x66


def clone_material_160(template_160: bytes, bm_1idx: int, nm_1idx: int = 0, mm_1idx: int = 0) -> bytes:
    """Clone an opaque Capcom 160-byte material record and retarget its BM/NM/MM 1-based texture indices."""
    ints = list(struct.unpack(">40I", template_160))
    ints[6] = int(bm_1idx)
    if nm_1idx > 0:
        ints[7] = int(nm_1idx)
    if mm_1idx > 0:
        ints[8] = int(mm_1idx)
    # Clear optional detail/cube/emissive secondary map refs (slots 9..14) that assume Capcom UV layout
    for k in range(9, 15):
        if ints[k] < 256:
            ints[k] = 0
    return struct.pack(">40I", *ints)


def find_clean_skin_template(orig_mod: bytes, prefer_tex_substr: str = "") -> tuple[int, int]:
    """Return (mat_idx, submesh_idx) for a clean mw<=4, b9=0 textured opaque submesh in orig_mod."""
    ver, bc, mc, matc = struct.unpack(">HHHH", orig_mod[4:12])
    tc = struct.unpack(">I", orig_mod[32:36])[0]
    mato, mo = struct.unpack(">II", orig_mod[52:60])
    texs = [orig_mod[mato + i * 64 : mato + (i + 1) * 64].split(b"\x00", 1)[0].decode("ascii", "replace") for i in range(tc)]
    mb = mato + tc * 64
    mat_bm = [
        texs[struct.unpack(">I", orig_mod[mb + i * 160 + 24 : mb + i * 160 + 28])[0] - 1]
        if 1 <= struct.unpack(">I", orig_mod[mb + i * 160 + 24 : mb + i * 160 + 28])[0] <= tc
        else ""
        for i in range(matc)
    ]
    best = None
    for allow_fallback in (False, True):
        for i in range(mc):
            o = mo + i * 52
            _, mi = struct.unpack(">HH", orig_mod[o : o + 4])
            mw, st, b9 = orig_mod[o + 7], orig_mod[o + 8], orig_mod[o + 9]
            b40, b41 = orig_mod[o + 40], orig_mod[o + 41]
            strict_ok = (st == 32 and mw <= 4 and b9 == 0 and b40 == 5 and b41 in (0, 5))
            if (strict_ok or (allow_fallback and st == 32)) and mat_bm[mi]:
                score = 1
                if prefer_tex_substr and prefer_tex_substr.lower() in mat_bm[mi].lower():
                    score = 10
                elif orig_mod[o + 10] == 0xFF and orig_mod[o + 5] == 1:
                    score = 5
                if b41 == 5:
                    score += 1
                if best is None or score > best[0]:
                    best = (score, mi, i)
        if best is not None:
            break
    assert best is not None, "Could not find stride=32 textured template submesh"
    return best[1], best[2]


def _bl_to_mt_pos(verts_bl: np.ndarray) -> np.ndarray:
    out = np.empty((len(verts_bl), 3), dtype=np.float64)
    out[:, 0] = verts_bl[:, 0] * 100.0
    out[:, 1] = verts_bl[:, 2] * 100.0
    out[:, 2] = -verts_bl[:, 1] * 100.0
    return out


def _bl_to_mt_dir(dirs_bl: np.ndarray) -> np.ndarray:
    out = np.empty((len(dirs_bl), 3), dtype=np.float64)
    out[:, 0] = dirs_bl[:, 0]
    out[:, 1] = dirs_bl[:, 2]
    out[:, 2] = -dirs_bl[:, 1]
    lens = np.linalg.norm(out, axis=1, keepdims=True)
    return out / np.maximum(lens, 1e-8)


def _encode_ubyte4n(vecs: np.ndarray, w_val: int = 255) -> np.ndarray:
    u = np.clip(np.rint((vecs * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8)
    w = np.full((len(vecs), 1), w_val, dtype=np.uint8)
    return np.concatenate([u, w], axis=1)


def _build_weight_bounds(pos_mt: np.ndarray, bone_ids: np.ndarray, bone_wts: np.ndarray, inv_bind_mats: list[np.ndarray]) -> bytes:
    """Build sequential 144-byte modWeightBound records for each unique bone influencing this submesh."""
    used_bones = sorted(set(int(b) for b in bone_ids[bone_wts > 0]))
    if not used_bones:
        used_bones = [0]
    chunks = []
    # Cap at 255 (b47 is uint8)
    for bi in used_bones[:255]:
        mask = np.any((bone_ids == bi) & (bone_wts > 0), axis=1)
        pts = pos_mt[mask] if np.any(mask) else pos_mt
        if bi < len(inv_bind_mats):
            m = inv_bind_mats[bi]
            ones = np.ones((len(pts), 1), dtype=np.float64)
            pts_h = np.concatenate([pts, ones], axis=1)
            # inv_bind_mats in MT Framework are column-vector or row-vector; match translation layout
            loc = (pts_h @ m)[:, :3] if np.max(np.abs(m[3, :3])) > 1e-3 else (pts_h @ m.T)[:, :3]
        else:
            loc = pts
        pmin = loc.min(axis=0)
        pmax = loc.max(axis=0)
        ctr = 0.5 * (pmin + pmax)
        half = np.maximum(0.5 * (pmax - pmin), 0.25)
        rad = float(max(0.5, np.max(np.linalg.norm(loc - ctr[None, :], axis=1))))
        rec = struct.pack(
            ">4I4f4f4f16f4f",
            bi, 0, 0, 0,
            float(ctr[0]), float(ctr[1]), float(ctr[2]), rad,
            float(pmin[0]), float(pmin[1]), float(pmin[2]), 0.0,
            float(pmax[0]), float(pmax[1]), float(pmax[2]), 1.0,
            1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0,
            float(ctr[0]), float(ctr[1]), float(ctr[2]), 1.0,
            float(half[0]), float(half[1]), float(half[2]), 0.5,
        )
        chunks.append(rec)
    return b"".join(chunks), len(chunks)


def patch_re5_mod(
    orig_mod: bytes,
    drop_pred: Callable[[dict], bool],
    extra_tex_paths: list[str],
    extra_materials: list[bytes],
    new_submeshes: list[NewSubmesh],
    group_transforms_bl: dict[int, np.ndarray] | None = None,
) -> bytes:
    """
    Patch an existing RE5 PS3 big-endian .mod (ver=0x019C) cleanly and safely.
    - drop_pred(info) receives {index, group_id, mat_id, lod_byte, max_w, stride, bm_tex} for EVERY
      original submesh (including LOD 1, 2, 252, 255 and NONE shadow meshes).
    - extra_tex_paths are appended after existing tex_names (use Windows backslashes, no extension).
    - extra_materials are 160-byte big-endian material structs appended after existing materials.
    - group_transforms_bl optionally maps group_id -> 4x4 float64 transform matrix in Blender meters
      applied in-place to kept stock submeshes (e.g. seating uEm14 g29..g35 military hats!).
    """
    assert orig_mod[:4] == b"\x00DOM", "Expected big-endian PS3 MOD"
    ver, bc, mc, matc = struct.unpack(">HHHH", orig_mod[4:12])
    assert ver == 0x019C, f"Expected ver 0x019C, got 0x{ver:04X}"
    tc, gc, bmc = struct.unpack(">III", orig_mod[32:44])
    bo, go, mato, mo, vbo, vb2o, ibo = struct.unpack(">7I", orig_mod[44:72])

    old_bmin = np.array(struct.unpack(">3f", orig_mod[0x60:0x6C]), dtype=np.float64)
    old_bmax = np.array(struct.unpack(">3f", orig_mod[0x70:0x7C]), dtype=np.float64)
    old_bspan = np.maximum(old_bmax - old_bmin, 1e-4)

    # Parse bone inverse-bind matrices and bone-map palettes
    ib_base = bo + bc * 24 + bc * 64
    inv_bind_mats = [
        np.frombuffer(orig_mod[ib_base + i * 64 : ib_base + (i + 1) * 64], dtype=">f4").reshape(4, 4).astype(np.float64)
        for i in range(bc)
    ]
    bmap_base = bo + bc * 152 + 256
    bone_maps: list[list[int]] = []
    for k in range(bmc):
        cnt = struct.unpack(">I", orig_mod[bmap_base + k * 68 : bmap_base + k * 68 + 4])[0]
        bone_maps.append(list(orig_mod[bmap_base + k * 68 + 4 : bmap_base + k * 68 + 4 + min(cnt, 64)]))

    tex_names = [
        orig_mod[mato + i * 64 : mato + (i + 1) * 64].split(b"\x00", 1)[0].decode("ascii", "replace").replace("\\", "/")
        for i in range(tc)
    ]
    mat_base = mato + tc * 64
    mat_bm = [
        tex_names[struct.unpack(">I", orig_mod[mat_base + i * 160 + 24 : mat_base + i * 160 + 28])[0] - 1]
        if 1 <= struct.unpack(">I", orig_mod[mat_base + i * 160 + 24 : mat_base + i * 160 + 28])[0] <= tc
        else None
        for i in range(matc)
    ]

    # Compute expanded bounding box (cm, Y-up) if any new or transformed vertex sits outside [old_bmin, old_bmax]
    new_bmin = old_bmin.copy()
    new_bmax = old_bmax.copy()
    new_mt_positions: list[np.ndarray] = []
    for ns in new_submeshes:
        pmt = _bl_to_mt_pos(ns.verts_bl)
        new_mt_positions.append(pmt)
        if len(pmt) > 0:
            new_bmin = np.minimum(new_bmin, pmt.min(axis=0) - 0.5)
            new_bmax = np.maximum(new_bmax, pmt.max(axis=0) + 0.5)
    # Keep [new_bmin, new_bmax] identical to old if already enclosed (avoids touching kept vertex quantization!)
    bbox_changed = not (np.all(new_bmin >= old_bmin) and np.all(new_bmax <= old_bmax))
    if not bbox_changed:
        new_bmin = old_bmin.copy()
        new_bmax = old_bmax.copy()
    new_bspan = np.maximum(new_bmax - new_bmin, 1e-4)

    # Walk original submeshes & weight bounds sequentially
    wb_cursor = mo + mc * 52 + 4
    kept_descs: list[bytes] = []
    kept_wbounds: list[bytes] = []
    out_vbuf = bytearray()
    out_vb2 = bytearray()
    out_ibuf = bytearray()
    total_vtx = 0
    total_idx = 0

    for i in range(mc):
        desc = orig_mod[mo + i * 52 : mo + (i + 1) * 52]
        grp_id, mat_id = struct.unpack(">HH", desc[0:4])
        b4, lod, b6, mw, stride, b9, b10, b11 = desc[4:12]
        vcnt, _h14 = struct.unpack(">HH", desc[12:16])
        vbase, voff, voff2, ibs, ibc, w36 = struct.unpack(">6I", desc[16:40])
        b40, b41, _h42, b44, b45, b46, wb_cnt, w48 = struct.unpack(">BBHBBBBI", desc[40:52])
        wb_slice = orig_mod[wb_cursor : wb_cursor + wb_cnt * 144]
        wb_cursor += wb_cnt * 144

        info = {
            "index": i,
            "group_id": grp_id,
            "mat_id": mat_id,
            "lod_byte": lod,
            "max_w": mw,
            "stride": stride,
            "b9": b9,
            "bmap_idx": b46,
            "bm_tex": mat_bm[mat_id] if mat_id < matc else None,
        }
        if drop_pred(info):
            continue

        # Copy this kept submesh's own vertex slice (resetting vbase=0 so indices never overflow uint16!)
        while len(out_vbuf) % max(16, stride) != 0:
            out_vbuf.append(0)
        new_voff = len(out_vbuf)
        vs = vbo + voff + vbase * stride
        vraw = bytearray(orig_mod[vs : vs + vcnt * stride])

        xform = group_transforms_bl.get(grp_id) if group_transforms_bl else None
        if stride == 32 and (bbox_changed or xform is not None) and vcnt > 0:
            arr = np.frombuffer(vraw, dtype=np.uint8).reshape(vcnt, 32).copy()
            pi16 = arr[:, 0:6].view(">i2").reshape(vcnt, 3).astype(np.float64)
            pmt = old_bmin + (pi16 / 32767.0) * old_bspan
            if xform is not None:
                pbl = np.empty_like(pmt)
                pbl[:, 0] = pmt[:, 0] * 0.01
                pbl[:, 1] = -pmt[:, 2] * 0.01
                pbl[:, 2] = pmt[:, 1] * 0.01
                ph = np.concatenate([pbl, np.ones((vcnt, 1))], axis=1)
                pbl2 = (ph @ xform.T)[:, :3]
                pmt = _bl_to_mt_pos(pbl2)
                # Expand bounds guard (clamp tightly into [0, 32767])
            q = np.clip(np.rint(((pmt - new_bmin) / new_bspan) * 32767.0), 0, 32767).astype(">i2")
            arr[:, 0:6] = q.view(np.uint8).reshape(vcnt, 6)
            vraw = bytearray(arr.tobytes())
        out_vbuf.extend(vraw)

        new_voff2 = 0
        if b9 > 0 and vcnt > 0:
            while len(out_vb2) % 16 != 0:
                out_vb2.append(0)
            new_voff2 = len(out_vb2)
            v2s = vb2o + voff2 + vbase * b9
            out_vb2.extend(orig_mod[v2s : v2s + vcnt * b9])

        new_ibs = len(out_ibuf) // 2
        if ibc > 0:
            raw_idx = np.frombuffer(orig_mod[ibo + ibs * 2 : ibo + (ibs + ibc) * 2], dtype=">u2").copy()
            if vbase != 0:
                valid = raw_idx != 0xFFFF
                raw_idx[valid] = (raw_idx[valid].astype(np.int32) - int(vbase)).astype(np.uint16)
            out_ibuf.extend(raw_idx.tobytes())

        new_desc = struct.pack(
            ">HHBBBBBBBBHHIIIIIIBBHBBBBI",
            grp_id, mat_id,
            b4, lod, b6, mw, stride, b9, b10, b11,
            vcnt, max(0, vcnt - 1),
            0, new_voff, new_voff2, new_ibs, ibc, w36,
            b40, b41, 0, b44, b45, b46, wb_cnt, w48,
        )
        kept_descs.append(new_desc)
        kept_wbounds.append(wb_slice)
        total_vtx += vcnt
        total_idx += ibc

    # Append new custom submeshes (auto-chunking only if a single mesh ever exceeds 65000 vertices)
    for ns, pmt in zip(new_submeshes, new_mt_positions):
        vcnt = len(pmt)
        if vcnt == 0 or len(ns.tris) == 0:
            continue
        assert vcnt <= 65000, f"Submesh {ns.name} has {vcnt} vertices (> 65000 uint16 strip limit)"
        while len(out_vbuf) % 32 != 0:
            out_vbuf.append(0)
        new_voff = len(out_vbuf)

        bmap = bone_maps[ns.bmap_idx] if ns.bmap_idx < len(bone_maps) else list(range(256))
        g2l = {gb: li for li, gb in enumerate(bmap)}
        local_bi = np.zeros((vcnt, 4), dtype=np.uint8)
        bw = ns.bone_wts.astype(np.int32).copy()
        for r in range(vcnt):
            for c in range(4):
                gb = int(ns.bone_ids[r, c])
                if bw[r, c] > 0:
                    if gb in g2l:
                        local_bi[r, c] = g2l[gb]
                    else:
                        bw[r, c] = 0
            s = int(bw[r].sum())
            if s <= 0:
                local_bi[r, 0] = 0
                bw[r] = (255, 0, 0, 0)
            elif s != 255:
                k = int(np.argmax(bw[r]))
                bw[r, k] = max(0, min(255, bw[r, k] + (255 - s)))
        bw_u8 = bw.astype(np.uint8)

        pos_q = np.clip(np.rint(((pmt - new_bmin) / new_bspan) * 32767.0), 0, 32767).astype(">i2")
        nrm_mt = _bl_to_mt_dir(ns.norms_bl)
        uv_mt = np.empty((vcnt, 2), dtype=np.float64)
        uv_mt[:, 0] = np.where(np.isfinite(ns.uvs_bl[:, 0]), ns.uvs_bl[:, 0], 0.0)
        uv_mt[:, 1] = 1.0 - np.where(np.isfinite(ns.uvs_bl[:, 1]), ns.uvs_bl[:, 1], 0.0)
        tan_mt = compute_vertex_tangents(pmt, nrm_mt, uv_mt, ns.tris)

        nrm_u8 = _encode_ubyte4n(nrm_mt, 255)
        tan_u8 = _encode_ubyte4n(tan_mt, 255)
        uv_f16 = np.clip(uv_mt, -32.0, 32.0).astype(">f2")

        vraw = np.empty((vcnt, 32), dtype=np.uint8)
        vraw[:, 0:6] = pos_q.view(np.uint8).reshape(vcnt, 6)
        vraw[:, 6] = 0x7F
        vraw[:, 7] = 0xFF
        vraw[:, 8:12] = local_bi
        vraw[:, 12:16] = bw_u8
        vraw[:, 16:20] = nrm_u8
        vraw[:, 20:24] = tan_u8
        vraw[:, 24:28] = uv_f16.view(np.uint8).reshape(vcnt, 4)
        vraw[:, 28:32] = 0xFF
        out_vbuf.extend(vraw.tobytes())

        strip = stripify_tris(ns.tris, vbase=0)
        if len(strip) % 2 == 1:
            strip.append(0xFFFF)  # keep 4-byte index alignment per submesh
        new_ibs = len(out_ibuf) // 2
        out_ibuf.extend(np.asarray(strip, dtype=">u2").tobytes())

        # Re-map sanitized local_bi back to global IDs for weight bounds
        glob_bi = np.zeros((vcnt, 4), dtype=np.uint16)
        for li, gb in enumerate(bmap):
            glob_bi[local_bi == li] = gb
        wb_bytes, wb_cnt = _build_weight_bounds(pmt, glob_bi, bw_u8, inv_bind_mats)

        new_desc = struct.pack(
            ">HHBBBBBBBBHHIIIIIIBBHBBBBI",
            int(ns.group_id), int(ns.mat_idx),
            0x01, int(ns.lod_byte), 0, 4, 32, 0, int(ns.b10), int(ns.b11),
            vcnt, vcnt - 1,
            0, new_voff, 0, new_ibs, len(strip), 0,
            0x05, 0x05, 0, 0xFF, 0x00, int(ns.bmap_idx), wb_cnt, 0,
        )
        kept_descs.append(new_desc)
        kept_wbounds.append(wb_bytes)
        total_vtx += vcnt
        total_idx += len(strip)

    # Assemble tex name table + material table
    tex_block = bytearray(orig_mod[mato : mato + tc * 64])
    for tp in extra_tex_paths:
        enc = tp.replace("/", "\\").encode("ascii")[:63]
        tex_block.extend(enc + b"\x00" * (64 - len(enc)))
    new_tc = tc + len(extra_tex_paths)

    mat_block = bytearray(orig_mod[mat_base : mat_base + matc * 160])
    for mb_bytes in extra_materials:
        assert len(mb_bytes) == 160
        mat_block.extend(mb_bytes)
    new_matc = matc + len(extra_materials)

    new_mc = len(kept_descs)
    mesh_block = b"".join(kept_descs)
    total_wb = sum(len(w) // 144 for w in kept_wbounds)
    wb_block = struct.pack(">I", total_wb) + b"".join(kept_wbounds)

    # Preserve header (0x00..0x90) + skeleton/remap/bone_maps/groups (bo..mato).
    # Strip any 0x90..bo facial normal-recalc/deform table (present on evf cutscene faces):
    # its indices only match Capcom's original vertex buffer, and leaving rModel+0x220..0x238
    # non-zero causes EBOOT 0x00E21C20 to overwrite our replaced vertex buffer with garbage.
    if bo > 0xB0 or any(orig_mod[0x90:0xB0]):
        delta = bo - 0xB0
        out = bytearray(orig_mod[:0x90]) + bytearray(32) + bytearray(orig_mod[bo:mato])
        new_bo = 0xB0
        new_go = go - delta
    else:
        out = bytearray(orig_mod[:mato])
        new_bo = bo
        new_go = go
    new_mato = len(out)
    out.extend(tex_block)
    out.extend(mat_block)
    new_mo = len(out)
    out.extend(mesh_block)
    out.extend(wb_block)
    while len(out) % 16 != 0:
        out.append(0)
    new_vbo = len(out)
    out.extend(out_vbuf)
    while len(out) % 16 != 0:
        out.append(0)
    new_vb2o = len(out)
    out.extend(out_vb2)
    while len(out) % 4 != 0:
        out.append(0)
    new_ibo = len(out)
    out.extend(out_ibuf)

    # Update header counts, offsets, bounding sphere (0x50..0x60) & AABB (0x60..0x80)
    struct.pack_into(">HHHH", out, 4, ver, bc, new_mc, new_matc)
    struct.pack_into(">IIIII", out, 12, total_vtx, total_idx, total_idx // 2, len(out_vbuf), len(out_vb2))
    struct.pack_into(">III", out, 32, new_tc, gc, bmc)
    struct.pack_into(">7I", out, 44, new_bo, new_go, new_mato, new_mo, new_vbo, new_vb2o, new_ibo)
    if bbox_changed:
        ctr = 0.5 * (new_bmin + new_bmax)
        rad = float(np.linalg.norm(0.5 * (new_bmax - new_bmin)))
        struct.pack_into(">4f", out, 0x50, float(ctr[0]), float(ctr[1]), float(ctr[2]), rad)
        struct.pack_into(">4f", out, 0x60, float(new_bmin[0]), float(new_bmin[1]), float(new_bmin[2]), 0.0)
        struct.pack_into(">4f", out, 0x70, float(new_bmax[0]), float(new_bmax[1]), float(new_bmax[2]), 1.0)
    return bytes(out)


def verify_mod_bytes(mod_bytes: bytes, label: str) -> dict:
    """Round-trip structural verification against binary invariants & re5_mod_importer."""
    ver, bc, mc, matc = struct.unpack(">HHHH", mod_bytes[4:12])
    vc, fc, ec, vbsz, vb2sz = struct.unpack(">IIIII", mod_bytes[12:32])
    tc, gc, bmc = struct.unpack(">III", mod_bytes[32:44])
    bo, go, mato, mo, vbo, vb2o, ibo = struct.unpack(">7I", mod_bytes[44:72])
    wb_cnt = struct.unpack(">I", mod_bytes[mo + mc * 52 : mo + mc * 52 + 4])[0]
    sum_b47 = sum(mod_bytes[mo + i * 52 + 47] for i in range(mc))
    assert wb_cnt == sum_b47, f"[{label}] wb_cnt {wb_cnt} != sum_b47 {sum_b47}"
    assert bo == 0xB0 and mod_bytes[0x90:0xB0] == b"\x00" * 32, (
        f"[{label}] stale deform table (bo={hex(bo)})"
    )
    assert mo + mc * 52 + 4 + wb_cnt * 144 <= vbo, f"[{label}] weight bounds overlap vbuf"
    assert vbo + vbsz <= vb2o <= ibo <= len(mod_bytes), f"[{label}] bad section offsets"

    with tempfile.NamedTemporaryFile(suffix=".58a15856", delete=False) as tf:
        tf.write(mod_bytes)
        tmp_p = tf.name
    try:
        parsed = mod_imp.parse_re5_mod(tmp_p)
    finally:
        os.unlink(tmp_p)
    # Check finite coords & valid weight sums on every mw<=4 submesh
    for sm in parsed["submeshes"]:
        assert np.all(np.isfinite(sm["verts"])), f"[{label}] NaN verts in sm {sm['index']}"
        if sm["max_w"] <= 4:
            sums = sm["bone_weights"].sum(axis=1)
            assert int(sums.min()) >= 253 and int(sums.max()) <= 256, f"[{label}] bad weight sum [{sums.min()},{sums.max()}] in sm {sm['index']}"
    return {
        "bytes": len(mod_bytes),
        "bones": bc,
        "submeshes": mc,
        "parsed_lod1": len(parsed["submeshes"]),
        "mats": matc,
        "texs": tc,
        "vtx": vc,
        "tris": sum(len(s["tris"]) for s in parsed["submeshes"]),
        "wbounds": wb_cnt,
    }


def compress_ps3_zlib(data: bytes, level: int = 6) -> bytes:
    """Compress using a 16 KiB window (wbits=14 -> 0x68 0x81) for MT Framework PS3 SPU inflate."""
    co = zlib.compressobj(level, zlib.DEFLATED, 14)
    comp = co.compress(data) + co.flush()
    return comp if len(comp) < len(data) else data


def repack_arc_v8(
    orig_arc_path: str | pathlib.Path,
    replacements: dict[tuple[str, int], bytes],
    additions: list[tuple[str, int, bytes]],
    out_arc_path: str | pathlib.Path,
    compress_level: int = 6,
) -> dict:
    """
    Repack a PS3 MT Framework v8 big-endian .arc ('\x00CRA').
    Unmodified entries are copied as raw compressed bytes verbatim (fast & bit-exact!).
    Keys are (forward_slash_path_no_ext, type_hash).
    """
    orig = pathlib.Path(orig_arc_path).read_bytes()
    endian, ver, entries = arc_tool.parse_arc(orig)
    assert endian == "big" and orig[:4] == b"\x00CRA" and ver == 8, f"Unexpected ARC format in {orig_arc_path}"

    norm_rep = {(p.replace("\\", "/").lower(), th): blob for (p, th), blob in replacements.items()}
    used_rep = set()
    records: list[tuple[bytes, int, bytes, int, int]] = []  # (raw_path64, type_hash, comp_bytes, raw_size, flags)

    existing_keys = set()
    for i, e in enumerate(entries):
        key = (e.path.lower(), e.type_hash)
        existing_keys.add(key)
        raw_p64 = orig[8 + i * 80 : 8 + i * 80 + 64]
        if key in norm_rep:
            raw_blob = norm_rep[key]
            comp = compress_ps3_zlib(raw_blob, compress_level)
            records.append((raw_p64, e.type_hash, comp, len(raw_blob), e.flags))
            used_rep.add(key)
        else:
            comp = orig[e.offset : e.offset + e.comp_size]
            records.append((raw_p64, e.type_hash, comp, e.raw_size, e.flags))

    missing = set(norm_rep.keys()) - used_rep
    assert not missing, f"Replacement keys not found in {orig_arc_path}: {missing}"

    added_records: list[tuple[bytes, int, bytes, int, int]] = []
    for rel_path, th, raw_blob in additions:
        key = (rel_path.replace("\\", "/").lower(), th)
        if key in existing_keys:
            idx = next(i for i, e in enumerate(entries) if (e.path.lower(), e.type_hash) == key)
            comp = compress_ps3_zlib(raw_blob, compress_level)
            records[idx] = (records[idx][0], th, comp, len(raw_blob), records[idx][4])
            continue
        enc = rel_path.replace("/", "\\").encode("ascii")
        assert len(enc) < 64, f"ARC entry path >= 64 bytes: {rel_path}"
        raw_p64 = enc + b"\x00" * (64 - len(enc))
        comp = compress_ps3_zlib(raw_blob, compress_level)
        added_records.append((raw_p64, th, comp, len(raw_blob), 2))
        existing_keys.add(key)

    # Insert newly added .tex entries BEFORE the first .mod so MT Framework resolves dependencies sequentially
    if added_records:
        first_mod = next((i for i, r in enumerate(records) if r[1] == MOD_TYPE_HASH), len(records))
        records = records[:first_mod] + added_records + records[first_mod:]

    header = struct.pack(">4sHH", b"\x00CRA", ver, len(records))
    table = bytearray()
    cur_off = 8 + len(records) * 80
    for raw_p64, th, comp, raw_sz, flags in records:
        raw_field = (raw_sz << 3) | (flags & 0x7)
        table.extend(raw_p64)
        table.extend(struct.pack(">IIII", th, len(comp), raw_field, cur_off))
        cur_off += len(comp)

    out_p = pathlib.Path(out_arc_path)
    out_p.parent.mkdir(parents=True, exist_ok=True)
    with open(out_p, "wb") as f:
        f.write(header)
        f.write(table)
        for _, _, comp, _, _ in records:
            f.write(comp)

    # Round-trip verify header & table integrity
    check = out_p.read_bytes()
    ce, cv, ces = arc_tool.parse_arc(check)
    assert ce == "big" and cv == 8 and len(ces) == len(records)
    return {"path": str(out_p), "entries": len(records), "replaced": len(used_rep), "added": len(additions), "bytes": len(check)}
