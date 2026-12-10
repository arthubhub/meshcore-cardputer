#pragma once
// Safe shutdown on an empty battery (POWER-2). Below about 3.3 V the 3.3 V regulator drops out and the ESP32's
// brown-out reset can hit in the middle of a LittleFS write. The guard asks for a shutdown (everything written, then deep
// sleep) once the battery has stayed below CRITICAL_MV for HOLD_MS while not charging: one reading at or above it, a
// charger, or an unknown reading starts the count again, so the dips of a radio transmission never trigger it.
// Portable, unit-tested; the firmware does the flush and the sleep.
#include <stdint.h>

class BatteryGuard {
public:
  static constexpr uint16_t CRITICAL_MV = 3300;   // 0 % on M5Unified's scale
  static constexpr uint32_t HOLD_MS = 60000;

  // A reading (0: unknown). True once: time to shut down.
  bool update(uint16_t milliVolts, bool charging, uint32_t nowMs);
  bool low() const { return _below; }               // below the threshold, counting
  uint32_t lowForMs(uint32_t nowMs) const { return _below ? nowMs - _since : 0; }

private:
  bool _below = false;
  bool _fired = false;
  uint32_t _since = 0;
};
