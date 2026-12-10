#pragma once
// A serial command line for a firmware that does not own its serial input (SYNC-6: "boot standalone" typed in phone
// mode, where the only other way back is esc x3 on the keyboard). MeshCore's companion reads the USB serial only in its
// rescue console, which can only be entered in the first 8 s after boot (a long press). So: input left unread for
// UNREAD_MS, after the first NOT_BEFORE_MS, belongs to nobody else, and from then on it is ours. Portable, unit-tested.
#include <stddef.h>
#include <stdint.h>

class UnclaimedSerial {
public:
  static constexpr uint32_t UNREAD_MS = 1500;
  static constexpr uint32_t NOT_BEFORE_MS = 10000;
  static constexpr size_t LINE_LEN = 40;

  // Each loop: the bytes waiting. True when this side may read them.
  bool mayRead(int available, uint32_t nowMs);
  bool owned() const { return _owned; }
  // One byte read; true when a line is complete (then line() holds it, trimmed)
  bool feed(char c);
  const char* line() const { return _line; }

private:
  bool _owned = false;
  int _lastAvailable = 0;
  uint32_t _since = 0;
  char _buf[LINE_LEN + 1] = {};
  char _line[LINE_LEN + 1] = {};
  size_t _len = 0;
};
