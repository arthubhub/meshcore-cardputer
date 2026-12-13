#include "BatteryEstimator.h"

int BatteryEstimator::percentFromMv(int mv) {
  static const int V[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3920, 4000, 4080, 4200};
  if (mv < 3000 || mv > 4350) return -1;   // not one Li-ion cell (or no battery): no guess
  if (mv <= V[0]) return 0;
  for (int i = 1; i < 11; i++) {
    if (mv <= V[i]) return (i - 1) * 10 + ((mv - V[i - 1]) * 10 + (V[i] - V[i - 1]) / 2) / (V[i] - V[i - 1]);
  }
  return 100;
}

int BatteryEstimator::mvFromPercent(int pct) {
  static const int V[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3920, 4000, 4080, 4200};
  if (pct <= 0) return V[0];
  if (pct >= 100) return V[10];
  const int i = pct / 10;
  return V[i] + (V[i + 1] - V[i]) * (pct - i * 10) / 10;
}

void BatteryEstimator::reset() {
  _n = _head = 0;
  _minute = 0xFFFFFFFF;
  _sumMv = 0;
  _count = 0;
}

void BatteryEstimator::close() {
  if (!_count) return;
  const int mv = (int)(_sumMv / _count);
  _sumMv = 0;
  _count = 0;
  // A finer level than the integer percent: the curve between its two points
  static const int V[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3920, 4000, 4080, 4200};
  float pct = -1;
  if (mv >= 3000 && mv <= 4350) {
    if (mv <= V[0]) pct = 0;
    else if (mv >= V[10]) pct = 100;
    else for (int i = 1; i < 11; i++) if (mv <= V[i]) { pct = (i - 1) * 10 + 10.0f * (mv - V[i - 1]) / (V[i] - V[i - 1]); break; }
  }
  if (pct < 0) return;
  _s[_head] = {_minute, pct};
  _head = (_head + 1) % SLOTS;
  if (_n < SLOTS) _n++;
}

void BatteryEstimator::sample(uint32_t nowMs, int mv, bool charging) {
  if (charging) {   // a charge breaks the trend: start again once it stops
    _charging = true;
    reset();
    return;
  }
  if (_charging) { _charging = false; reset(); }
  const uint32_t minute = nowMs / 60000;
  if (minute != _minute) {
    if (_minute != 0xFFFFFFFF) close();
    _minute = minute;
  }
  _sumMv += mv;
  _count++;
}

float BatteryEstimator::drainPerHour() const {
  if (_n < MIN_SAMPLES) return 0;
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  const uint32_t base = _s[(_head - _n + SLOTS) % SLOTS].minute;
  for (int i = 0; i < _n; i++) {
    const Slot& s = _s[(_head - _n + i + SLOTS) % SLOTS];
    const double x = (double)(s.minute - base), y = s.pct;
    sx += x; sy += y; sxx += x * x; sxy += x * y;
  }
  const double den = _n * sxx - sx * sx;
  if (den <= 0) return 0;
  const double slope = (_n * sxy - sx * sy) / den;   // % per minute
  return slope < 0 ? (float)(-slope * 60) : 0;
}

int BatteryEstimator::minutesLeft() const {
  const float drain = drainPerHour();
  if (drain < 0.5f) return -1;   // flat or rising: no honest estimate
  const float now = _s[(_head - 1 + SLOTS) % SLOTS].pct;
  const float minutes = now / drain * 60;
  return minutes > 99 * 60 ? 99 * 60 : (int)minutes;
}
