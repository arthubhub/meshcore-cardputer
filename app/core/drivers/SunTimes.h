#pragma once
// Sunrise, sunset and golden hour (MAP-18) from the position and the date: NOAA's solar position equations (the same
// as its online solar calculator), good to about a minute between the polar circles. Portable, unit-tested.
#include <stdint.h>

struct SunDay {
  enum Kind : uint8_t { NORMAL, ALWAYS_UP, ALWAYS_DOWN };
  Kind kind = NORMAL;          // midnight sun / polar night: no rise or set that day
  uint32_t sunrise = 0;        // unix (UTC)
  uint32_t sunset = 0;
  uint32_t goldenEvening = 0;  // the sun 6 degrees above the horizon, going down (0: does not happen)
  uint32_t noon = 0;           // solar noon
};

class SunTimes {
public:
  // The UTC day containing `unix`
  static SunDay forDay(double latDeg, double lonDeg, uint32_t unix);
  // The sun's elevation now, in degrees (negative: below the horizon)
  static double elevation(double latDeg, double lonDeg, uint32_t unix);
};
