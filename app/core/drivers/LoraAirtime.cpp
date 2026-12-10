#include "LoraAirtime.h"
#include <math.h>

uint32_t LoraAirtime::micros(int payloadBytes, float bwKHz, uint8_t sf, uint8_t cr, int preambleSymbols) {
  const double tsym = (double)(1u << sf) / (bwKHz * 1000.0);        // seconds
  const int de = tsym >= 0.016 ? 1 : 0;                              // low data rate optimisation
  const int crIdx = cr >= 5 ? cr - 4 : 1;                            // 4/5 -> 1 ... 4/8 -> 4
  const double num = 8.0 * payloadBytes - 4.0 * sf + 28 + 16;        // CRC on, explicit header
  double n = ceil(num / (4.0 * (sf - 2 * de)));
  if (n < 0) n = 0;
  const double payloadSymbols = 8 + n * (crIdx + 4);
  const double preamble = (preambleSymbols + 4.25) * tsym;
  return (uint32_t)lround((preamble + payloadSymbols * tsym) * 1e6);
}

uint32_t LoraAirtime::micros(int payloadBytes, const RadioParams& p) {
  return micros(payloadBytes, p.bwKHz, p.sf, p.cr, p.sf <= 8 ? 32 : 16);
}

namespace {
int aesBytes(int plain) { return ((plain + 15) / 16) * 16; }
}  // namespace

int LoraAirtime::channelPacketBytes(int nameLen, int textLen, bool scoped) {
  // header + path length (+ 4 transport bytes when scoped) + channel hash + MAC 2 + AES(ts 4, flags 1, "name: text")
  return 2 + (scoped ? 4 : 0) + 1 + 2 + aesBytes(5 + nameLen + 2 + textLen);
}

int LoraAirtime::directPacketBytes(int textLen) {
  // header + path length + dest hash + src hash + MAC 2 + AES(ts 4, flags 1, text)
  return 2 + 1 + 1 + 2 + aesBytes(5 + textLen);
}
