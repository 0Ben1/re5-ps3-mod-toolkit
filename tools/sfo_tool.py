#!/usr/bin/env python3
"""Read and inspect PS3 PARAM.SFO files."""
import argparse
import json
import struct
import sys


def parse_sfo(path: str) -> dict[str, int | str]:
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 20:
        raise ValueError("File too small to be a PS3 PARAM.SFO")
    magic, _ver, key_off, data_off, count = struct.unpack("<4sIIII", data[:20])
    if magic != b"\x00PSF":
        raise ValueError(f"Not a valid SFO file (magic={magic!r})")
    result: dict[str, int | str] = {}
    for i in range(count):
        base = 20 + i * 16
        k_off, fmt, d_len, _d_max, v_off = struct.unpack("<HHIII", data[base : base + 16])
        k_end = data.index(b"\x00", key_off + k_off)
        key = data[key_off + k_off : k_end].decode("utf-8", "replace")
        raw = data[data_off + v_off : data_off + v_off + d_len]
        if fmt == 0x0404:
            result[key] = struct.unpack("<I", raw[:4])[0]
        else:
            result[key] = raw.rstrip(b"\x00").decode("utf-8", "replace")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect PS3 PARAM.SFO files")
    parser.add_argument("sfo", help="Path to PARAM.SFO")
    parser.add_argument("--key", help="Print only the value for a single key")
    parser.add_argument("--json", action="store_true", help="Output all keys as JSON")
    args = parser.parse_args()

    info = parse_sfo(args.sfo)
    if args.key:
        if args.key not in info:
            print(f"Key not found: {args.key}", file=sys.stderr)
            return 1
        print(info[args.key])
        return 0
    if args.json:
        print(json.dumps(info, indent=2))
        return 0
    for k, v in info.items():
        print(f"{k} = {v}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
