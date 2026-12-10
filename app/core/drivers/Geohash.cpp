#include "Geohash.h"
#include "../I18n.h"

namespace geohash {

void encode(double lat, double lon, int precision, char* out) {
  static const char* const B32 = "0123456789bcdefghjkmnpqrstuvwxyz";
  if (precision < 1) precision = 1;
  if (precision > 12) precision = 12;
  double latLo = -90, latHi = 90, lonLo = -180, lonHi = 180;
  bool even = true;                         // bits alternate, longitude first
  int bit = 0, ch = 0, n = 0;
  while (n < precision) {
    if (even) {
      const double mid = (lonLo + lonHi) / 2;
      if (lon >= mid) { ch = ch * 2 + 1; lonLo = mid; } else { ch *= 2; lonHi = mid; }
    } else {
      const double mid = (latLo + latHi) / 2;
      if (lat >= mid) { ch = ch * 2 + 1; latLo = mid; } else { ch *= 2; latHi = mid; }
    }
    even = !even;
    if (++bit == 5) {
      out[n++] = B32[ch];
      bit = 0;
      ch = 0;
    }
  }
  out[n] = 0;
}

const char* areaLabel(int precision) {
  switch (precision) {
    case 4: return tr("about 30 km", "environ 30 km");
    case 5: return tr("about 5 km", "environ 5 km");
    case 6: return tr("about 1 km", "environ 1 km");
    default: return "";
  }
}

}  // namespace geohash
