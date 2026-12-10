#include "AutoAdvert.h"
#include "../Geo.h"

constexpr uint8_t AutoAdvert::CHOICES[];

bool AutoAdvert::due(uint8_t every, bool hasFix, double lat, double lon, uint32_t nowMs) const {
  if (!every || !hasFix) return false;
  if (!_any) return true;                    // the first fix with the setting on
  if (nowMs - _atMs < (uint32_t)every * 60000u) return false;
  return geo::distanceM(_lat, _lon, lat, lon) >= MIN_MOVE_M;
}

void AutoAdvert::sent(double lat, double lon, uint32_t nowMs) {
  _any = true;
  _lat = lat;
  _lon = lon;
  _atMs = nowMs;
}

uint8_t AutoAdvert::step(uint8_t current, int delta) {
  int i = 0;
  while (i < CHOICE_COUNT && CHOICES[i] != current) i++;
  if (i == CHOICE_COUNT) i = 0;
  return CHOICES[((i + delta) % CHOICE_COUNT + CHOICE_COUNT) % CHOICE_COUNT];
}
