#include "TileCatalog.h"
#include <stdio.h>
#include <stdlib.h>

void TileCatalog::addEntry(const char* name) {
  if (!name || !*name) return;
  for (const char* p = name; *p; p++) {
    if (*p < '0' || *p > '9') return;           // "packs", "info.txt": not a zoom level
  }
  const int z = atoi(name);
  if (z < 0 || z > 22) return;
  if (z < _zmin) _zmin = z;
  if (z > _zmax) _zmax = z;
}

void TileCatalog::addDescription(const char* text, bool isInfo) {
  if (!isInfo) _packs++;
  double lat, lon;
  int a, b;
  if (!text || sscanf(text, "%lf %lf %d %d", &lat, &lon, &a, &b) != 4) return;
  if (lat < -90 || lat > 90 || lon < -180 || lon > 180) return;
  if (isInfo || _viewFrom == NONE) {           // info.txt wins; otherwise the first pack read
    if (_viewFrom == INFO) return;
    _lat = lat;
    _lon = lon;
    _viewFrom = isInfo ? INFO : PACK;
  }
}
