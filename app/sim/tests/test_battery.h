// Battery time remaining (POWER-4, batch E1). Included from test_drivers.cpp.
#include "../../core/drivers/BatteryEstimator.h"

// The voltage of a cell at `pct` %, on the same curve (to simulate a discharge at a constant current)
static int mvAt(double pct) {
  static const int V[] = {3300, 3500, 3600, 3700, 3750, 3800, 3850, 3920, 4000, 4080, 4200};
  if (pct <= 0) return 3300;
  if (pct >= 100) return 4200;
  const int i = (int)(pct / 10);
  return (int)(V[i] + (V[i + 1] - V[i]) * (pct - i * 10) / 10.0 + 0.5);
}

TEST(battery_curve) {
  CHECK_EQ(BatteryEstimator::percentFromMv(4200), 100);
  CHECK_EQ(BatteryEstimator::percentFromMv(3300), 0);
  CHECK_EQ(BatteryEstimator::percentFromMv(3850), 60);
  CHECK_EQ(BatteryEstimator::percentFromMv(3960), 75);
  CHECK_EQ(BatteryEstimator::percentFromMv(5000), -1);   // USB without battery, or another pack
  CHECK_EQ(BatteryEstimator::percentFromMv(2500), -1);
  for (int mv = 3300; mv < 4200; mv += 7) CHECK(BatteryEstimator::percentFromMv(mv) <= BatteryEstimator::percentFromMv(mv + 7));
  for (int p = 0; p <= 100; p++) CHECK(abs(BatteryEstimator::percentFromMv(BatteryEstimator::mvFromPercent(p)) - p) <= 1);
}

TEST(battery_time_left_from_the_trend) {
  // 1750 mAh at 125 mA: 14 h from full, about 7 %/h. Readings every 10 s with +-15 mV of noise.
  fuzz::Rng rng(0xBA77);
  BatteryEstimator e;
  const double perMs = 100.0 / (14.0 * 3600000.0);
  uint32_t t = 0;
  double pct = 85;
  for (; t < 10u * 60000u; t += 10000, pct -= perMs * 10000) e.sample(t, mvAt(pct) + (int)(rng.next() % 31) - 15, false);
  CHECK_EQ(e.minutesLeft(), -1);                        // 10 minutes: too early
  for (; t < 45u * 60000u; t += 10000, pct -= perMs * 10000) e.sample(t, mvAt(pct) + (int)(rng.next() % 31) - 15, false);
  const double truth = pct / (100.0 / 14.0) * 60;       // minutes
  const int got = e.minutesLeft();
  CHECK(got > 0 && got > truth * 0.75 && got < truth * 1.25);
  CHECK(e.drainPerHour() > 5 && e.drainPerHour() < 9);
  // Plugged in: no estimate, and the trend starts again afterwards
  e.sample(t, 4150, true);
  CHECK_EQ(e.minutesLeft(), -1);
  CHECK_EQ(e.samples(), 0);
  for (int i = 0; i < 20 * 6; i++, t += 10000) e.sample(t, 4100, false);
  CHECK_EQ(e.minutesLeft(), -1);                        // flat: no estimate
  // Noise only, on a battery that rests: never a silly number
  BatteryEstimator n;
  for (uint32_t k = 0; k < 120u * 60000u; k += 10000) n.sample(k, 3900 + (int)(rng.next() % 41) - 20, false);
  CHECK(n.minutesLeft() == -1 || n.minutesLeft() > 24 * 60);
  // Garbage voltages are ignored
  BatteryEstimator g;
  for (uint32_t k = 0; k < 30u * 60000u; k += 10000) g.sample(k, (int)(rng.next() % 6000), false);
  CHECK(g.minutesLeft() >= -1 && g.minutesLeft() <= 99 * 60);
}
