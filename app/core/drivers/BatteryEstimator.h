#pragma once
// Battery time remaining (POWER-4, batch E1): from the trend of the last hour, no calibration needed. One sample per
// minute (the average of what was read during that minute); the charge level of each comes from a single Li-ion cell
// curve at rest; a least-squares line over the window gives the drain per hour. Charging, or a level that does not
// fall, gives no estimate. Portable.
#include <stdint.h>

class BatteryEstimator {
public:
  static constexpr int SLOTS = 60;             // minutes kept
  static constexpr int MIN_SAMPLES = 15;       // a quarter of an hour before any estimate
  static int percentFromMv(int mv);            // 3.30 V..4.20 V -> 0..100; -1 outside a single cell's range
  static int mvFromPercent(int pct);           // the reverse, on the same curve (simulator, tests)

  void sample(uint32_t nowMs, int mv, bool charging);
  int minutesLeft() const;                     // -1: unknown
  float drainPerHour() const;                  // % per hour (positive when draining); 0 when unknown
  int samples() const { return _n; }
  void reset();

private:
  struct Slot { uint32_t minute; float pct; };
  Slot _s[SLOTS];
  int _n = 0, _head = 0;
  uint32_t _minute = 0xFFFFFFFF;
  int32_t _sumMv = 0;
  int _count = 0;
  bool _charging = false;
  void close();                                // the minute is over: one slot
};
