#include "BatteryGuard.h"

bool BatteryGuard::update(uint16_t mv, bool charging, uint32_t nowMs) {
  if (!mv || charging || mv >= CRITICAL_MV) {
    _below = false;
    _fired = false;                          // recharged: may protect again later
    return false;
  }
  if (!_below) {
    _below = true;
    _since = nowMs;
  }
  if (_fired || nowMs - _since < HOLD_MS) return false;
  _fired = true;
  return true;
}
