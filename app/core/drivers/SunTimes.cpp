#include "SunTimes.h"
#include <math.h>

namespace {
constexpr double DEG = 3.14159265358979323846 / 180.0;

struct SolarPosition {
  double declination;    // degrees
  double eqTimeMin;      // equation of time, minutes
};

SolarPosition position(double julianDay) {
  const double t = (julianDay - 2451545.0) / 36525.0;   // Julian centuries since J2000
  const double l0 = fmod(280.46646 + t * (36000.76983 + t * 0.0003032), 360.0);
  const double m = 357.52911 + t * (35999.05029 - 0.0001537 * t);
  const double e = 0.016708634 - t * (0.000042037 + 0.0000001267 * t);
  const double c = sin(m * DEG) * (1.914602 - t * (0.004817 + 0.000014 * t)) + sin(2 * m * DEG) * (0.019993 - 0.000101 * t) +
                   sin(3 * m * DEG) * 0.000289;
  const double trueLong = l0 + c;
  const double omega = 125.04 - 1934.136 * t;
  const double lambda = trueLong - 0.00569 - 0.00478 * sin(omega * DEG);
  const double eps0 = 23 + (26 + (21.448 - t * (46.815 + t * (0.00059 - t * 0.001813))) / 60) / 60;
  const double eps = eps0 + 0.00256 * cos(omega * DEG);
  SolarPosition p;
  p.declination = asin(sin(eps * DEG) * sin(lambda * DEG)) / DEG;
  const double y = tan(eps * DEG / 2) * tan(eps * DEG / 2);
  p.eqTimeMin = 4 / DEG * (y * sin(2 * l0 * DEG) - 2 * e * sin(m * DEG) + 4 * e * y * sin(m * DEG) * cos(2 * l0 * DEG) -
                           0.5 * y * y * sin(4 * l0 * DEG) - 1.25 * e * e * sin(2 * m * DEG));
  return p;
}

double julian(uint32_t unix) { return unix / 86400.0 + 2440587.5; }

// Hour angle (degrees) at which the sun's centre reaches `elevation`; NAN when it never does that day
double hourAngle(double lat, double decl, double elevation) {
  const double cosH = (sin(elevation * DEG) - sin(lat * DEG) * sin(decl * DEG)) / (cos(lat * DEG) * cos(decl * DEG));
  if (cosH > 1 || cosH < -1) return NAN;
  return acos(cosH) / DEG;
}
}  // namespace

SunDay SunTimes::forDay(double lat, double lon, uint32_t unix) {
  SunDay d;
  const uint32_t day0 = unix - unix % 86400;
  // Two passes: the second one evaluates the sun at the noon found by the first
  double noonMin = 720 - 4 * lon;
  SolarPosition p = position(julian(day0 + (uint32_t)(noonMin > 0 ? noonMin * 60 : 0)));
  noonMin = 720 - 4 * lon - p.eqTimeMin;
  p = position(julian((uint32_t)((int64_t)day0 + (int64_t)(noonMin * 60))));
  noonMin = 720 - 4 * lon - p.eqTimeMin;
  d.noon = (uint32_t)((int64_t)day0 + (int64_t)lround(noonMin * 60));
  const double h = hourAngle(lat, p.declination, -0.833);   // refraction and the sun's radius
  if (isnan(h)) {
    d.kind = (lat > 0) == (p.declination > 0) ? SunDay::ALWAYS_UP : SunDay::ALWAYS_DOWN;
    return d;
  }
  d.sunrise = (uint32_t)((int64_t)d.noon - (int64_t)lround(h * 4 * 60));
  d.sunset = (uint32_t)((int64_t)d.noon + (int64_t)lround(h * 4 * 60));
  const double g = hourAngle(lat, p.declination, 6.0);
  if (!isnan(g)) d.goldenEvening = (uint32_t)((int64_t)d.noon + (int64_t)lround(g * 4 * 60));
  return d;
}

double SunTimes::elevation(double lat, double lon, uint32_t unix) {
  const SolarPosition p = position(julian(unix));
  const double minutes = fmod(unix, 86400.0) / 60.0;
  const double trueSolar = fmod(minutes + p.eqTimeMin + 4 * lon + 1440.0, 1440.0);
  const double ha = trueSolar / 4 - 180;
  const double cosZ = sin(lat * DEG) * sin(p.declination * DEG) + cos(lat * DEG) * cos(p.declination * DEG) * cos(ha * DEG);
  return 90 - acos(cosZ > 1 ? 1 : cosZ < -1 ? -1 : cosZ) / DEG;
}
