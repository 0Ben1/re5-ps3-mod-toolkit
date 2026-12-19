#!/usr/bin/env python3
"""Low-latency auto-switching PS3 HDMI audio bridge (PipeWire MS2109 -> default sink).

Automatically handles BOTH:
  - Raw 2ch 48kHz Linear PCM (PS3 XMB, multiMAN, PCM games) -> direct low-latency passthrough
  - IEC 61937 SPDIF bitstreams (Dolby Digital AC3 / DTS in RE5) -> ffmpeg -f spdif decode

Never emits raw SPDIF 'brrrr' noise (checks every chunk for IEC 61937 sync before PCM output)
and auto-recovers cleanly if ffmpeg exits on a mode switch.
"""
import os
import signal
import subprocess
import sys
import threading
import time

SYNC_LE = b"\x72\xf8\x1f\x4e"
SYNC_BE = b"\xf8\x72\x4e\x1f"
CHUNK_BYTES = 6144  # 32 ms @ 48kHz 2ch s16le (1536 frames = 1 full AC3 IEC61937 burst!)


def find_ms2109_source() -> str:
    out = subprocess.check_output(["pactl", "list", "short", "sources"], text=True)
    for line in out.splitlines():
        parts = line.split("\t")
        if len(parts) >= 2 and "MACROSILICON" in parts[1] and ".monitor" not in parts[1]:
            return parts[1]
    raise RuntimeError("MACROSILICON capture source not found")


def main() -> None:
    src = sys.argv[1] if len(sys.argv) > 1 else find_ms2109_source()
    stop = False

    def _sig(_s, _f):
        nonlocal stop
        stop = True

    signal.signal(signal.SIGTERM, _sig)
    signal.signal(signal.SIGINT, _sig)

    play_lock = threading.Lock()
    play = subprocess.Popen(
        ["pw-cat", "--playback", "--raw", "--format", "s16", "--rate", "48000", "--channels", "2", "--latency", "40ms", "-"],
        stdin=subprocess.PIPE,
    )
    rec = subprocess.Popen(
        ["pw-cat", "--record", "--raw", "--target", src, "--format", "s16", "--rate", "48000", "--channels", "2", "--latency", "40ms", "-"],
        stdout=subprocess.PIPE,
    )

    ff = None
    ff_thread = None

    def stop_ff():
        nonlocal ff, ff_thread
        if ff is not None:
            try:
                if ff.stdin:
                    ff.stdin.close()
            except Exception:
                pass
            try:
                ff.terminate()
                ff.wait(timeout=1.0)
            except Exception:
                try:
                    ff.kill()
                except Exception:
                    pass
            ff = None
        ff_thread = None

    def start_ff():
        nonlocal ff, ff_thread
        stop_ff()
        p = subprocess.Popen(
            [
                "ffmpeg", "-loglevel", "error",
                "-fflags", "nobuffer", "-flags", "low_delay",
                "-probesize", "16384", "-analyzeduration", "0",
                "-f", "spdif", "-i", "pipe:0",
                "-ac", "2", "-ar", "48000", "-f", "s16le", "-flush_packets", "1", "pipe:1",
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )
        ff = p

        def pump(proc):
            try:
                while not stop and proc.stdout:
                    data = proc.stdout.read(4096)
                    if not data:
                        break
                    with play_lock:
                        if play.stdin:
                            play.stdin.write(data)
                            play.stdin.flush()
            except Exception:
                pass

        ff_thread = threading.Thread(target=pump, args=(p,), daemon=True)
        ff_thread.start()

    mode = "pcm"
    no_sync_chunks = 0
    # Hold 1st chunk when switching out of silence to detect SPDIF before emitting PCM
    was_silent = True

    try:
        while not stop and rec.stdout:
            buf = rec.stdout.read(CHUNK_BYTES)
            if not buf:
                break
            has_sync = (SYNC_LE in buf) or (SYNC_BE in buf)
            is_zero = (buf == b"\x00" * len(buf))

            if has_sync:
                no_sync_chunks = 0
                was_silent = False
                if mode != "spdif" or ff is None or ff.poll() is not None:
                    mode = "spdif"
                    start_ff()
                try:
                    ff.stdin.write(buf)
                    ff.stdin.flush()
                except Exception:
                    start_ff()
                continue

            if mode == "spdif":
                no_sync_chunks += 1
                # Keep feeding ffmpeg briefly during short gaps (up to ~0.6s = 20 chunks)
                if no_sync_chunks < 20 and ff is not None and ff.poll() is None:
                    try:
                        ff.stdin.write(buf)
                        ff.stdin.flush()
                    except Exception:
                        stop_ff()
                        mode = "pcm"
                        was_silent = True
                    continue
                # Sustained non-SPDIF -> switch back to clean PCM mode
                stop_ff()
                mode = "pcm"
                was_silent = True

            if is_zero:
                was_silent = True
                with play_lock:
                    play.stdin.write(buf)
                    play.stdin.flush()
                continue

            # If transitioning from silence, peek next chunk to be 100% sure it's not the 2nd half of a split SPDIF burst
            if was_silent:
                was_silent = False
                buf2 = rec.stdout.read(CHUNK_BYTES)
                if not buf2:
                    break
                if (SYNC_LE in buf2) or (SYNC_BE in buf2) or (SYNC_LE in (buf[-8:] + buf2[:8])):
                    mode = "spdif"
                    no_sync_chunks = 0
                    start_ff()
                    try:
                        ff.stdin.write(buf + buf2)
                        ff.stdin.flush()
                    except Exception:
                        start_ff()
                    continue
                with play_lock:
                    play.stdin.write(buf + buf2)
                    play.stdin.flush()
            else:
                with play_lock:
                    play.stdin.write(buf)
                    play.stdin.flush()
    finally:
        stop_ff()
        for p in (rec, play):
            try:
                p.terminate()
            except Exception:
                pass


if __name__ == "__main__":
    main()
