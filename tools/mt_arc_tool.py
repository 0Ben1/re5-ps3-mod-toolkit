#!/usr/bin/env python3
"""Read-only inspector and unpacker for MT Framework v7 .arc archives (RE5 PS3/PC).

Repacking is intentionally omitted until verified against your target RE5 PS3 dump;
for production repacking right away, use FluffyQuack's ARCtool (`wine ARCtool.exe -ps3 -re5`).
"""
import argparse
from dataclasses import dataclass
import pathlib
import struct
import sys
import zlib


@dataclass
class ArcEntry:
    path: str
    type_hash: int
    comp_size: int
    raw_size: int
    flags: int
    offset: int


def parse_arc(data: bytes) -> tuple[str, int, list[ArcEntry]]:
    if len(data) < 8:
        raise ValueError("Archive smaller than 8-byte header")
    magic = data[:4]
    if magic in (b"\x00CRA", b"\x00ARC"):
        endian = ">"
    elif magic == b"ARC\x00":
        endian = "<"
    else:
        raise ValueError(f"Unsupported ARC magic: {magic!r} (expected b'\\x00CRA', b'\\x00ARC', or b'ARC\\x00')")

    version, count = struct.unpack(f"{endian}HH", data[4:8])
    if version not in (7, 8):
        raise ValueError(f"Unsupported ARC version {version} (expected 7 or 8 for RE5)")

    entry_size = 80
    table_end = 8 + count * entry_size
    if table_end > len(data):
        raise ValueError(f"Truncated entry table (need {table_end} bytes, file has {len(data)})")

    entries: list[ArcEntry] = []
    for i in range(count):
        off = 8 + i * entry_size
        raw_path = data[off : off + 64].split(b"\x00", 1)[0]
        rel_path = raw_path.decode("ascii", "replace").replace("\\", "/")
        type_hash, comp_size, raw_field, file_off = struct.unpack(
            f"{endian}IIII", data[off + 64 : off + 80]
        )
        # PowerPC MSB-first bitfields place the 3 flag bits in the low bits on big-endian PS3.
        if endian == ">":
            raw_size = raw_field >> 3
            flags = raw_field & 0x7
        else:
            raw_size = raw_field & 0x1FFFFFFF
            flags = (raw_field >> 29) & 0x7
        if file_off + comp_size > len(data):
            raise ValueError(f"Entry {i} ({rel_path}) exceeds archive length")
        entries.append(ArcEntry(rel_path, type_hash, comp_size, raw_size, flags, file_off))
    return ("big" if endian == ">" else "little"), version, entries


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect or unpack MT Framework v7 .arc files")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_list = sub.add_parser("list", help="List entries in an .arc archive")
    p_list.add_argument("arc", type=pathlib.Path)

    p_unpack = sub.add_parser("unpack", help="Unpack entries from an .arc archive")
    p_unpack.add_argument("arc", type=pathlib.Path)
    p_unpack.add_argument("out_dir", type=pathlib.Path)

    args = parser.parse_args()
    data = args.arc.read_bytes()
    endian, version, entries = parse_arc(data)
    print(f"{args.arc.name}: magic={data[:4]!r} endian={endian} version={version} files={len(entries)}")

    if args.cmd == "list":
        for idx, e in enumerate(entries):
            print(f"{idx:4d}  off=0x{e.offset:08X}  comp={e.comp_size:8d}  raw={e.raw_size:8d}  type=0x{e.type_hash:08X}  {e.path}")
        return 0

    out_root = args.out_dir.resolve()
    out_root.mkdir(parents=True, exist_ok=True)
    for idx, e in enumerate(entries):
        blob = data[e.offset : e.offset + e.comp_size]
        payload = zlib.decompress(blob) if e.comp_size != e.raw_size else blob
        rel = pathlib.Path(f"{e.path}.{e.type_hash:08x}")
        dest = (out_root / rel).resolve()
        if not dest.is_relative_to(out_root):
            print(f"Skipping unsafe entry path at index {idx}: {e.path}", file=sys.stderr)
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(payload)
    print(f"Extracted {len(entries)} entries to {out_root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
