#include "ScreenDump.h"
#include <stdio.h>

size_t ScreenDump::base64(const uint8_t* in, size_t n, char* out) {
  static const char* const A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t o = 0;
  for (size_t i = 0; i < n; i += 3) {
    const uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
    out[o++] = A[(v >> 18) & 63];
    out[o++] = A[(v >> 12) & 63];
    out[o++] = i + 1 < n ? A[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < n ? A[v & 63] : '=';
  }
  out[o] = 0;
  return o;
}

size_t ScreenDump::rowLine(int row, const uint16_t* px, int width, char* out) {
  size_t o = (size_t)snprintf(out, 16, "SHOT %d ", row);
  uint8_t bytes[3 * 2];   // encoded three bytes at a time from the pixels, big endian
  size_t have = 0;
  const size_t total = (size_t)width * 2;
  for (size_t i = 0; i < total; i++) {
    const uint16_t p = px[i / 2];
    bytes[have++] = i % 2 ? (uint8_t)(p & 0xFF) : (uint8_t)(p >> 8);
    if (have == 3 || i + 1 == total) {
      o += base64(bytes, have, out + o);
      have = 0;
    }
  }
  return o;
}
