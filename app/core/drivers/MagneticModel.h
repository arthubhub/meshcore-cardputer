#pragma once
// Magnetic declination (MAP-18) from the World Magnetic Model 2025 (NOAA NCEI / BGS, public domain), degree and order
// 12, valid 2025.0 to 2030.0. The compass points to magnetic north: adding the declination gives true north, which is
// what the map and the bearings to contacts use. Portable; checked against NOAA's official test values.
#include <stdint.h>

namespace magnetic {

constexpr double EPOCH = 2025.0;
constexpr double VALID_UNTIL = 2030.0;

struct Field {
  double declination;   // degrees, east positive
  double inclination;   // degrees, down positive
  double x, y, z;       // north, east, down (nT)
  double h, f;          // horizontal, total intensity (nT)
};

// Geodetic latitude and longitude in degrees, altitude above the WGS84 ellipsoid in km, date as a decimal year
Field compute(double latDeg, double lonDeg, double altKm, double decimalYear);
double declination(double latDeg, double lonDeg, double decimalYear);
double decimalYear(uint32_t unix);
bool valid(double decimalYear);         // inside the model's five years (it still answers outside, less accurately)

}  // namespace magnetic
