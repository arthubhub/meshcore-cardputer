#include "TileColumns.h"

TileColumns::Known TileColumns::lookup(int z, int x) const {
  for (const Entry& e : _e) {
    if (e.z == z && e.x == x) return e.present ? PRESENT : MISSING;
  }
  return UNKNOWN;
}

void TileColumns::put(int z, int x, bool present) {
  if (z < 0 || z > 30) return;
  for (Entry& e : _e) {
    if (e.z == z && e.x == x) { e.present = present; return; }
  }
  Entry& e = _e[_next];
  _next = (_next + 1) % SIZE;
  e.z = (int8_t)z;
  e.x = x;
  e.present = present;
}

void TileColumns::clear() {
  for (Entry& e : _e) e = Entry();
  _next = 0;
}
