#pragma once
// The last lines of the log, kept in memory that survives a crash reboot (VALIDATION-2): RTC memory not cleared at
// reset on the ESP32-S3 (RTC_NOINIT_ATTR). A panic, a watchdog or a brown-out restarts the chip but keeps it, so the
// next boot can tell what happened just before. At power-on that memory holds random bytes: valid() only accepts a
// ring this code wrote. Plain data (no constructor), so that it can live in that memory. Portable, unit-tested.
#include <stddef.h>
#include <stdint.h>

struct CrashRing {
  static constexpr uint32_t MAGIC = 0x31485243;   // "CRH1"
  static constexpr size_t SIZE = 2048;

  uint32_t magic;
  uint32_t head;      // where the next byte goes
  uint32_t used;      // bytes held (SIZE once it wrapped)
  uint32_t check;     // magic ^ head ^ used ^ a constant: random memory almost never passes
  char buf[SIZE];

  void reset();
  bool valid() const;
  void append(const char* s, size_t n);
  // The text held, oldest first, made printable (other bytes become '?', lines kept), NUL-terminated; its length
  size_t copy(char* out, size_t n) const;
};
