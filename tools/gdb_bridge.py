#!/usr/bin/env python3
"""Minimal zero-dependency GDB Remote Serial Protocol (RSP) bridge for RPCS3.

Tier 1 testing console: read/write big-endian PS3 memory live against RPCS3's
built-in GDB server (default 127.0.0.1:2345) before wiring an in-game overlay.
"""
import argparse
import cmd
import pathlib
import socket
import struct


def rsp_frame(payload: str) -> bytes:
    raw = payload.encode("ascii")
    checksum = sum(raw) & 0xFF
    return b"$" + raw + f"#{checksum:02x}".encode("ascii")


class RspClient:
    def __init__(self, host: str, port: int, timeout: float = 5.0) -> None:
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)

    def close(self) -> None:
        self.sock.close()

    def _recv_byte(self) -> bytes:
        ch = self.sock.recv(1)
        if not ch:
            raise ConnectionError("RPCS3 GDB server closed the connection")
        return ch

    def command(self, payload: str, expect_reply: bool = True) -> str:
        self.sock.sendall(rsp_frame(payload))
        if not expect_reply:
            return ""
        while True:
            ch = self._recv_byte()
            if ch == b"+":
                break
            if ch == b"-":
                self.sock.sendall(rsp_frame(payload))
        while self._recv_byte() != b"$":
            pass
        buf = bytearray()
        while True:
            ch = self._recv_byte()
            if ch == b"#":
                break
            buf.extend(ch)
        _csum = self._recv_byte() + self._recv_byte()
        self.sock.sendall(b"+")
        return buf.decode("ascii", "replace")

    def halt(self) -> str:
        self.sock.sendall(b"\x03")
        while self._recv_byte() != b"$":
            pass
        buf = bytearray()
        while (ch := self._recv_byte()) != b"#":
            buf.extend(ch)
        _ = self._recv_byte() + self._recv_byte()
        self.sock.sendall(b"+")
        return buf.decode("ascii", "replace")

    def cont(self) -> None:
        self.command("c", expect_reply=False)

    def read_mem(self, addr: int, size: int) -> bytes:
        reply = self.command(f"m{addr:x},{size:x}")
        if reply.startswith("E"):
            raise RuntimeError(f"GDB read error {reply} at 0x{addr:08X}")
        return bytes.fromhex(reply)

    def write_mem(self, addr: int, data: bytes) -> None:
        reply = self.command(f"M{addr:x},{len(data):x}:{data.hex()}")
        if reply != "OK":
            raise RuntimeError(f"GDB write error {reply!r} at 0x{addr:08X}")


def parse_int(token: str) -> int:
    return int(token, 0)


def hexdump(base: int, data: bytes) -> None:
    for off in range(0, len(data), 16):
        chunk = data[off : off + 16]
        hex_part = " ".join(f"{b:02X}" for b in chunk)
        ascii_part = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        print(f"0x{base + off:08X}  {hex_part:<47}  |{ascii_part}|")


class BridgeShell(cmd.Cmd):
    intro = "Connected to RPCS3 GDB server (big-endian PS3). Type 'help' for commands."
    prompt = "re5-ps3> "

    def __init__(self, client: RspClient) -> None:
        super().__init__()
        self.c = client

    def do_halt(self, _arg: str) -> None:
        """Pause target PPU execution (Ctrl-C)."""
        print(self.c.halt())

    def do_cont(self, _arg: str) -> None:
        """Resume target execution."""
        self.c.cont()
        print("resumed")

    def do_u32(self, arg: str) -> None:
        """Read big-endian u32: u32 <addr>"""
        addr = parse_int(arg.strip())
        val = struct.unpack(">I", self.c.read_mem(addr, 4))[0]
        print(f"0x{addr:08X} = 0x{val:08X} ({val})")

    def do_w32(self, arg: str) -> None:
        """Write big-endian u32: w32 <addr> <value>"""
        a_s, v_s = arg.split()
        addr, val = parse_int(a_s), parse_int(v_s) & 0xFFFFFFFF
        self.c.write_mem(addr, struct.pack(">I", val))
        print(f"wrote 0x{val:08X} -> 0x{addr:08X}")

    def do_f32(self, arg: str) -> None:
        """Read big-endian float32: f32 <addr>"""
        addr = parse_int(arg.strip())
        val = struct.unpack(">f", self.c.read_mem(addr, 4))[0]
        print(f"0x{addr:08X} = {val:.6f}")

    def do_wf32(self, arg: str) -> None:
        """Write big-endian float32: wf32 <addr> <float>"""
        a_s, v_s = arg.split()
        addr, val = parse_int(a_s), float(v_s)
        self.c.write_mem(addr, struct.pack(">f", val))
        print(f"wrote {val:.6f} -> 0x{addr:08X}")

    def do_read(self, arg: str) -> None:
        """Hexdump memory: read <addr> [length=64]"""
        parts = arg.split()
        addr = parse_int(parts[0])
        length = parse_int(parts[1]) if len(parts) > 1 else 64
        hexdump(addr, self.c.read_mem(addr, length))

    def do_dump(self, arg: str) -> None:
        """Save memory region to file: dump <addr> <length> <out_path>"""
        a_s, l_s, out_s = arg.split()
        addr, length = parse_int(a_s), parse_int(l_s)
        data = bytearray()
        step = 0x1000
        for off in range(0, length, step):
            data.extend(self.c.read_mem(addr + off, min(step, length - off)))
        pathlib.Path(out_s).write_bytes(data)
        print(f"dumped {len(data)} bytes from 0x{addr:08X} -> {out_s}")

    def do_raw(self, arg: str) -> None:
        """Send raw RSP packet payload: raw <packet>"""
        print(self.c.command(arg.strip()))

    def do_quit(self, _arg: str) -> bool:
        """Disconnect and exit."""
        return True

    do_exit = do_quit
    do_EOF = do_quit


def main() -> int:
    parser = argparse.ArgumentParser(description="RPCS3 GDB RSP live memory bridge for RE5 (PS3)")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=2345)
    parser.add_argument("--timeout", type=float, default=5.0)
    args = parser.parse_args()

    client = RspClient(args.host, args.port, timeout=args.timeout)
    try:
        BridgeShell(client).cmdloop()
    finally:
        client.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
