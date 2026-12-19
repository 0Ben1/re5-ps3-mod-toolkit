#!/usr/bin/env python3
"""Capcom MT Framework PS3 SFH (\x00SFH) Game Data container encoder/decoder.

Verified 100% bit-for-bit against retail BLES00816 gamedata00.pkg (flags=1)
and gamedata01.pkg uPl00ChrisNormal.arc (flags=0, 9,043,968 bytes).
"""
from __future__ import annotations

import pathlib
import struct
import sys

import numpy as np

SFH_MAGIC = b"\x00SFH"
SFH_BLOCK_SIZE = 0x20000
SFH_DATA_PER_BLOCK = 0x1FFF0
SFH_INIT_VEC = np.frombuffer(bytes.fromhex("875507b54b04a5aec767becb01505844"), dtype=np.uint8)
SFH_ROT_VEC = np.frombuffer(bytes.fromhex("07020504060301040206070305070105"), dtype=np.uint8)


def sfh_block_hash(block: bytes) -> bytes:
    """Compute Capcom RE5 PS3 16-byte AltiVec (vaddubm + vrlb) block checksum."""
    assert len(block) % 16 == 0, f"SFH block length must be 16-byte aligned, got {len(block)}"
    arr = np.frombuffer(block, dtype=np.uint8).reshape(-1, 16)
    acc = (SFH_INIT_VEC.astype(np.uint32) + arr.sum(axis=0, dtype=np.uint32)) & 0xFF
    acc8 = acc.astype(np.uint8)
    s = SFH_ROT_VEC & 7
    rot = (((acc8.astype(np.uint16) << s) | (acc8.astype(np.uint16) >> (8 - s))) & 0xFF).astype(np.uint8)
    return rot.tobytes()


def encode_sfh(raw: bytes, flags: int = 0) -> bytes:
    """Wrap a raw file in Capcom's \x00SFH container (flags=0 = 128 KiB blocks for gdata:)."""
    out = bytearray()
    out.extend(struct.pack(">4sHHII", SFH_MAGIC, 1, flags, len(raw), 0))
    if flags == 0:
        out.extend(b"\x00" * (SFH_BLOCK_SIZE - 16))
        pos = 0
        while pos < len(raw):
            chunk = raw[pos : pos + SFH_DATA_PER_BLOCK]
            pos += len(chunk)
            if len(chunk) < SFH_DATA_PER_BLOCK:
                chunk = chunk + b"\x00" * (SFH_DATA_PER_BLOCK - len(chunk))
            out.extend(chunk)
            out.extend(sfh_block_hash(chunk))
    elif flags == 1:
        pos = 0
        while pos < len(raw):
            chunk = raw[pos : pos + SFH_DATA_PER_BLOCK]
            pos += len(chunk)
            rem16 = len(chunk) % 16
            if rem16:
                chunk = chunk + b"\x00" * (16 - rem16)
            out.extend(chunk)
            out.extend(sfh_block_hash(chunk))
    else:
        raise ValueError(f"Unsupported SFH flags: {flags}")
    return bytes(out)


def verify_and_decode_sfh(sfh: bytes) -> bytes:
    """Verify SFH header and every 16-byte block hash, returning original raw bytes."""
    magic, ver, flags, raw_sz, res = struct.unpack_from(">4sHHII", sfh, 0)
    assert magic == SFH_MAGIC and ver == 1 and res == 0, (magic, ver, res)
    if flags == 0:
        assert len(sfh) >= SFH_BLOCK_SIZE and (len(sfh) % SFH_BLOCK_SIZE) == 0
        assert sfh[16:SFH_BLOCK_SIZE] == b"\x00" * (SFH_BLOCK_SIZE - 16)
        out = bytearray()
        for off in range(SFH_BLOCK_SIZE, len(sfh), SFH_BLOCK_SIZE):
            chunk = sfh[off : off + SFH_DATA_PER_BLOCK]
            got_hash = sfh[off + SFH_DATA_PER_BLOCK : off + SFH_BLOCK_SIZE]
            exp_hash = sfh_block_hash(chunk)
            assert got_hash == exp_hash, f"SFH hash mismatch at block {off:#x}"
            out.extend(chunk)
        assert len(out) >= raw_sz
        return bytes(out[:raw_sz])
    elif flags == 1:
        out = bytearray()
        pos = 16
        rem = raw_sz
        while rem > 0:
            take = min(rem, SFH_DATA_PER_BLOCK)
            padded = (take + 15) & ~15
            chunk = sfh[pos : pos + padded]
            got_hash = sfh[pos + padded : pos + padded + 16]
            exp_hash = sfh_block_hash(chunk)
            assert got_hash == exp_hash, f"SFH flags=1 hash mismatch at {pos:#x}"
            out.extend(chunk[:take])
            pos += padded + 16
            rem -= take
        assert pos == len(sfh), f"Trailing SFH flags=1 bytes: {pos} != {len(sfh)}"
        return bytes(out)
    raise ValueError(f"Unsupported SFH flags={flags}")


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    in_dir = root / "mods/nativePS3/Image/Archive"
    out_dir = root / "mods/hdd_sfh"
    out_dir.mkdir(parents=True, exist_ok=True)
    arcs = sorted(in_dir.glob("*.arc"))
    assert len(arcs) == 11, f"Expected 11 .arc files, found {len(arcs)}"
    for ap in arcs:
        raw = ap.read_bytes()
        assert raw[:4] == b"\x00CRA", f"Expected raw \\x00CRA input: {ap}"
        sfh = encode_sfh(raw, flags=0)
        decoded = verify_and_decode_sfh(sfh)
        assert decoded == raw, f"Round-trip mismatch for {ap.name}"
        dst = out_dir / ap.name
        dst.write_bytes(sfh)
        print(f"  SFH OK {ap.name:24s} raw={len(raw):10,d} -> sfh={len(sfh):10,d} ({len(sfh)//SFH_BLOCK_SIZE:3d} blks)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
