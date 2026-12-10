#pragma once
// Time on air of a LoRa packet (Semtech's formula, as RadioLib and MeshCore compute it) and the size of MeshCore's
// text packets, for the compose line's cost (MESSAGING-18). An estimate: MeshCore's preamble is 32 symbols at SF 5-8,
// 16 above (RadioLibWrapper::preambleLengthForSF); explicit header, CRC on; low data rate optimisation when a symbol
// lasts 16 ms or more.
#include <stdint.h>
#include "RadioConfig.h"

class LoraAirtime {
public:
  static uint32_t micros(int payloadBytes, const RadioParams& p);
  static uint32_t micros(int payloadBytes, float bwKHz, uint8_t sf, uint8_t cr, int preambleSymbols);

  // Bytes on air of a MeshCore text message (header, path length, hashes, MAC, AES blocks of timestamp + flags + text)
  static int channelPacketBytes(int nameLen, int textLen, bool scoped);   // "name: text" on a channel
  static int directPacketBytes(int textLen);
};
