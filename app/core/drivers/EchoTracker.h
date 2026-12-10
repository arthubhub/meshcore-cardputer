#pragma once
// Mesh echo receipts (RADIO-13): the repeaters heard re-flooding what we sent - a channel message or an advert - so
// the user knows it reached the mesh, without a packet more. A repeater only adds to a packet's path: the echo has
// the same payload, recognised by a hash of it. Fed by the packet log (PacketObserver). Portable, fixed RAM.
//
// The mesh says which message the next channel packet sent belongs to (expect()); takeChanged() then reports a
// message whose count grew, once the echoes stopped for QUIET_MS (one flash write for a burst of echoes).
#include <stdint.h>
#include "PacketLog.h"
#include "../MessageStore.h"

class EchoTracker : public PacketObserver {
public:
  static constexpr int SLOTS = 6;            // messages followed at once
  static constexpr int MAX_REPEATERS = 12;   // distinct repeaters counted per message
  static constexpr uint32_t QUIET_MS = 3000;
  static constexpr uint32_t KEEP_MS = 120000;   // echoes later than this are not counted

  struct Tag {
    ConvKey key;              // the conversation; kind NONE: our advert
    uint32_t seq = 0;         // the message in it
  };

  void expect(const Tag& t);  // the next channel message or advert sent is this one
  void onPacket(const PacketLogFrame& f, const PacketRecord& r) override;
  // A message whose echo count changed and is quiet now: false when none
  bool takeChanged(uint32_t nowMs, Tag& tag, int& repeaters);
  int repeaters(const Tag& t) const;          // -1: not followed (any more)
  int lastAdvertEcho() const { return _advertEcho; }

  static uint32_t hashOf(uint8_t payloadType, const uint8_t* payload, size_t len);

private:
  struct Slot {
    bool used = false, dirty = false;
    uint32_t hash = 0;
    Tag tag;
    uint8_t ids[MAX_REPEATERS][3] = {};
    uint8_t idBytes[MAX_REPEATERS] = {};
    uint8_t n = 0;
    uint32_t sentMs = 0, changedMs = 0;
  };
  Slot _s[SLOTS];
  Tag _expect[4];
  int _expectCount = 0;
  int _advertEcho = -1;
};
