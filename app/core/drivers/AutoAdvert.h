#pragma once
// Automatic position sharing (MAP-3): while moving, an advert with the position every N minutes, so friends see you on
// their maps without pressing anything. A flood advert costs the whole mesh airtime, so it is sparing: off by default,
// 15 minutes at least, and only after moving MIN_MOVE_M since the last one (plus one at the first fix). Portable,
// unit-tested; App calls it and sends through MeshService::sendAdvert.
#include <stdint.h>

class AutoAdvert {
public:
  static constexpr double MIN_MOVE_M = 200;
  static constexpr uint8_t CHOICES[] = {0, 15, 30, 60};   // minutes, 0: off (Settings)
  static constexpr int CHOICE_COUNT = 4;

  // True when an advert with the position should go now (the caller sends it, then calls sent())
  bool due(uint8_t everyMinutes, bool hasFix, double lat, double lon, uint32_t nowMs) const;
  void sent(double lat, double lon, uint32_t nowMs);
  static uint8_t step(uint8_t current, int delta);   // the next choice

private:
  bool _any = false;
  double _lat = 0, _lon = 0;
  uint32_t _atMs = 0;
};
