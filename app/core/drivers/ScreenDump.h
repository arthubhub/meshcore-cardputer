#pragma once
// Screenshots from the device over USB (UX-3): the console command `shot` writes the framebuffer as text lines that
// survive being mixed with other log lines, and tools/device_shot.py rebuilds a PNG:
//   SHOT BEGIN <width> <height>
//   SHOT <row> <base64 of the row: RGB565, big endian, width x 2 bytes>
//   SHOT END <rows sent>
// Portable, unit-tested; the firmware reads the pixels.
#include <stddef.h>
#include <stdint.h>

class ScreenDump {
public:
  // Base64 (RFC 4648, with padding) of `n` bytes; `out` holds 4 * ceil(n / 3) + 1 bytes. Returns the length.
  static size_t base64(const uint8_t* in, size_t n, char* out);
  // "SHOT <row> <base64>" for one row of RGB565 pixels; `out` holds at least lineSize(width) bytes
  static size_t rowLine(int row, const uint16_t* pixels, int width, char* out);
  static constexpr size_t lineSize(int width) { return 16 + 4 * ((size_t)width * 2 + 2) / 3 + 1; }
};
