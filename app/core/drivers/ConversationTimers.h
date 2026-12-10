#pragma once
// Disappearing messages (MESSAGING-20): a timer per conversation ("/expire 24h" in it). Messages older than the
// timer lose their text on this device (MessageStore::eraseOlderThan), a few at a time (sweep()). Kept in a small file
// of its own (/mtimers): the conversation index keeps its format. Portable, unit-tested.
#include <stdint.h>
#include "../MessageStore.h"

class ConversationTimers {
public:
  static constexpr int MAX = 16;
  static constexpr uint32_t MAX_SECONDS = 30u * 86400u;

  void begin(Storage* st);
  // 0 removes the timer. False when MAX conversations already have one, or the file could not be written.
  bool set(const ConvKey& k, uint32_t seconds);
  uint32_t get(const ConvKey& k) const;     // 0: none
  int count() const { return _n; }
  // Erases what expired in every conversation with a timer: at most `budget` messages per call. Nothing without a
  // valid clock. Reads nothing from the flash while nothing is due (it knows the date of the next message to go).
  int sweep(MessageStore& store, uint32_t nowUnix, int budget, ConvKey* touched = nullptr);   // touched: one conversation that changed

  // "30m", "1h", "24h", "7d", "off" (spaces and case ignored)
  static bool parse(const char* text, uint32_t& seconds);
  static void format(uint32_t seconds, char* out, size_t n);   // "24h", "7d", "30m" (one day reads "24h")

private:
  struct Entry {               // the file holds key and seconds
    ConvKey key;
    uint32_t seconds;
  };
  struct Progress {            // RAM only: where the sweep stands in each conversation
    uint32_t cursor = 0;       // first sequence number still to look at
    uint32_t dueUnix = 0;      // nothing expires before (0: look when there is something new)
    uint32_t seenTotal = 0;    // messages in the conversation when it was last looked at
  };
  bool save();
  Storage* _st = nullptr;
  Entry _e[MAX];
  Progress _p[MAX];
  int _n = 0;
  int _next = 0;                             // the conversation the next sweep starts with
};
