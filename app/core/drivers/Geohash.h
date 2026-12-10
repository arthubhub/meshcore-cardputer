#pragma once
// Geohash (geohash.org; MESSAGING-21: area channels, as in bitchat). The name of the cell containing a position, one
// base-32 character per level: 4 characters ~ 39 x 20 km, 5 ~ 4.9 x 4.9 km, 6 ~ 1.2 x 0.6 km. Portable, unit-tested.
#include <stddef.h>

namespace geohash {

constexpr int MIN_PRECISION = 4;
constexpr int MAX_PRECISION = 6;
constexpr int DEFAULT_PRECISION = 5;

// `out` holds precision + 1 bytes (precision 1..12)
void encode(double lat, double lon, int precision, char* out);
// The size of a cell, for the user: "about 5 km"
const char* areaLabel(int precision);

}  // namespace geohash
