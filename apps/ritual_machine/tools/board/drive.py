#!/usr/bin/env python3
"""Drives the machine through its screens over serial: a list of steps on one open port.

    python tools/board/drive.py --port /dev/ttyACM0 "ev tap F4" "sleep 0.3" "screen page.png"

A step is a serial command (docs/SERIAL_COMMANDS.md; `ev` for the controls), "sleep S", or "screen FILE.png" (the frame on the
display, scaled 3 times). Every [CMD] and [CAT] line the board sends is printed. Needs the firmware built with -DDEV_SERIAL_CMD and,
for the script, pyserial (the PlatformIO python has it).
"""
import argparse
import os
import struct
import sys
import time
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "..", "framework", "tools"))
from board_serial import Port  # noqa: E402


def write_png(path, rows, scale=3):
    """rows: lists of (r, g, b)."""
    raw = bytearray()
    for row in rows:
        line = bytearray([0])
        for px in row:
            line += bytes(px) * scale
        raw += line * scale

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    head = struct.pack(">IIBBBBB", len(rows[0]) * scale, len(rows) * scale, 8, 2, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(bytes(raw))) + chunk(b"IEND", b""))


def rgb(v565):
    return ((v565 >> 11) * 255 // 31, ((v565 >> 5) & 63) * 255 // 63, (v565 & 31) * 255 // 31)


def screen(port, path, timeout=6.0):
    t0 = time.time()
    port.send("screen")
    while time.time() - t0 < timeout:
        lines = [x for _, x in port.take(t0) if x.startswith("[SCREEN]") or x.startswith("[CMD] screen")]
        if any(x.startswith("[CMD] screen") for x in lines):
            break
        if "[SCREEN] end" in lines:
            w, h = (int(v) for v in lines[0].split()[2:4])
            pal = [rgb(int(v, 16)) for v in lines[1].split()[2:]]
            rows = {}
            for x in lines[2:-1]:
                _, y, data = x.split(" ", 2)
                if len(data) == 2 * w:
                    rows[int(y)] = [pal[int(data[2 * i:2 * i + 2], 16) % len(pal)] for i in range(w)]
            missing = h - len(rows)
            write_png(path, [rows.get(y, [(255, 0, 255)] * w) for y in range(h)])
            print(f"screen -> {path}" + (f" ({missing} rows lost)" if missing else ""))
            return True
        time.sleep(0.05)
    print("screen: no picture from the board")
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyACM0" if os.name == "posix" else "COM8")
    ap.add_argument("--wait", type=float, default=0.25, help="seconds after each command")
    ap.add_argument("--log", help="every received line, to a file")
    ap.add_argument("steps", nargs="+")
    a = ap.parse_args()
    port = Port(a.port, 115200, a.log)
    time.sleep(0.2)
    seen = 0

    def replies():                                # what came in since the last call, a `sleep` step's included
        nonlocal seen
        lines = port.take()
        for _, x in lines[seen:]:
            if x.startswith("[CMD]") or x.startswith("[CAT]"):
                print(x)
        seen = len(lines)

    for step in a.steps:
        word, _, rest = step.partition(" ")
        if word == "sleep":
            time.sleep(float(rest))
        elif word == "screen" and rest:
            time.sleep(0.2)                       # (the frame the last step asked for)
            screen(port, rest)
        else:
            port.send(step)
            time.sleep(a.wait)
        replies()
    port.close()


if __name__ == "__main__":
    main()
