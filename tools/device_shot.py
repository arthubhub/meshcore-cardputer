#!/usr/bin/env python3
"""Screenshot of the Cardputer's screen over USB (UX-3).

Sends the console command `shot` to the standalone firmware, reads the lines it prints
("SHOT BEGIN w h", "SHOT <row> <base64 RGB565 big endian>", "SHOT END n") and writes a PNG.
Other log lines in between are ignored. Needs pyserial (installed with esptool / PlatformIO).

  python3 tools/device_shot.py                      # /dev/ttyACM0 -> shot.png, scaled x3
  python3 tools/device_shot.py -p COM5 -o home.png --scale 1
  python3 tools/device_shot.py --from-log capture.txt   # lines already captured by a serial monitor
"""
import argparse
import base64
import re
import struct
import sys
import time
import zlib


def parse(lines):
    size = None
    rows = {}
    for line in lines:
        line = line.strip()
        m = re.search(r"SHOT BEGIN (\d+) (\d+)", line)
        if m:
            size = (int(m.group(1)), int(m.group(2)))
            rows = {}
            continue
        m = re.search(r"SHOT (\d+) ([A-Za-z0-9+/=]+)$", line)
        if m and size:
            data = base64.b64decode(m.group(2))
            if len(data) == size[0] * 2:
                rows[int(m.group(1))] = data
            continue
        if re.search(r"SHOT END (\d+)", line) and size:
            return size, rows
    return size, rows


def write_png(path, size, rows, scale):
    w, h = size
    raw = bytearray()
    for y in range(h):
        row = rows.get(y, bytes(w * 2))
        rgb = bytearray()
        for x in range(w):
            v = (row[2 * x] << 8) | row[2 * x + 1]
            r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
            px = bytes(((r * 527 + 23) >> 6, (g * 259 + 33) >> 6, (b * 527 + 23) >> 6))
            rgb += px * scale
        line = b"\x00" + bytes(rgb)
        raw += line * scale

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def capture(port, timeout):
    try:
        import serial
    except ImportError:
        sys.exit("pyserial is missing: pip install pyserial (or use PlatformIO's Python)")
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    s.dtr = s.rts = False          # toggling them resets the ESP32-S3 (that is how esptool does it)
    s.open()
    with s:
        time.sleep(0.3)
        s.reset_input_buffer()
        lines, buf, end, tries = [], "", time.time() + timeout, 0
        s.write(b"\r\nshot\r\n")   # a fresh line first: whatever was half typed is dropped
        while time.time() < end:
            buf += s.read(65536).decode("utf8", "replace")
            *done, buf = buf.split("\n")
            lines += done
            if any("SHOT END" in l for l in done):
                # The first connection after flashing can restart the Cardputer: a dump taken during its boot is black.
                # Then wait for the screen to be drawn and take it again.
                if any("boot complete in" in l for l in lines) and tries == 0:
                    tries += 1
                    lines = []
                    time.sleep(3)
                    s.write(b"\r\nshot\r\n")
                    continue
                return lines
    sys.exit("no complete screenshot within %d s (standalone firmware running? console free?)" % timeout)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-p", "--port", default="/dev/ttyACM0")
    ap.add_argument("-o", "--output", default="shot.png")
    ap.add_argument("--scale", type=int, default=3)
    ap.add_argument("--timeout", type=int, default=15)
    ap.add_argument("--from-log", help="read the lines from a file instead of the device")
    a = ap.parse_args()
    lines = open(a.from_log, encoding="utf8", errors="replace").read().splitlines() if a.from_log else capture(a.port, a.timeout)
    size, rows = parse(lines)
    if not size:
        sys.exit("no 'SHOT BEGIN' line found")
    missing = [y for y in range(size[1]) if y not in rows]
    write_png(a.output, size, rows, max(1, a.scale))
    print("%s: %dx%d%s" % (a.output, size[0], size[1], (", %d row(s) missing (black)" % len(missing)) if missing else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
