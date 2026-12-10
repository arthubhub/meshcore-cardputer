#include "PositionBlur.h"
#include "../I18n.h"
#include "../Services.h"
#include <math.h>

void PositionBlur::apply(uint8_t level, double& lat, double& lon) {
  if (level != M100 && level != KM1) return;
  const double step = level == M100 ? 0.001 : 0.01;
  lat = (floor(lat / step) + 0.5) * step;
  lon = (floor(lon / step) + 0.5) * step;
  if (lat > 90) lat = 90;
  if (lat < -90) lat = -90;
}

void PositionBlur::apply(const UiSettings& s, double& lat, double& lon) { apply(s.positionBlur, lat, lon); }

const char* PositionBlur::name(uint8_t level) {
  switch (level) {
    case M100: return tr("about 100 m", "environ 100 m");
    case KM1: return tr("about 1 km", "environ 1 km");
    default: return tr("exact", "exacte");
  }
}
