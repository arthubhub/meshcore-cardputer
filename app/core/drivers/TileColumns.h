#pragma once
// Which tile columns (/tiles/<z>/<x>) exist on the SD card, remembered (found in the device soak test, VALIDATION-14):
// outside the area of the packs, every redraw of the map tried to open each missing tile and its less detailed
// fallbacks, each a slow failed lookup on the card that also printed a framework error. A column checked once is
// remembered; a missing column means no tile to open. Small and fixed: the oldest entry makes room.
#include <stdint.h>

class TileColumns {
public:
  static constexpr int SIZE = 96;
  enum Known : int8_t { UNKNOWN = -1, MISSING = 0, PRESENT = 1 };
  Known lookup(int z, int x) const;
  void put(int z, int x, bool present);
  void clear();   // the card changed

private:
  struct Entry { int32_t x = 0; int8_t z = -1; int8_t present = 0; };
  Entry _e[SIZE];
  int _next = 0;
};
