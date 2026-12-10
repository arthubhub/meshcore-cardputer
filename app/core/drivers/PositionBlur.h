#pragma once
// Blurred location (SECURITY-8): every position this node sends (adverts, "send my position", /meet, {pos}) can be
// rounded to a fixed grid. A grid rather than random noise: the same place always gives the same point, so repeated
// messages cannot be averaged back to the exact spot. Portable, unit-tested.
#include <stdint.h>

struct UiSettings;

class PositionBlur {
public:
  enum Level : uint8_t { EXACT = 0, M100 = 1, KM1 = 2, LEVELS = 3 };
  // The centre of the grid cell: 0.001 deg (~110 m north-south, less east-west away from the equator) or 0.01 deg
  static void apply(uint8_t level, double& lat, double& lon);
  static void apply(const UiSettings& s, double& lat, double& lon);
  static const char* name(uint8_t level);   // in the UI language
};
