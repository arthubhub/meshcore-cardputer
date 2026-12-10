#include "DistanceRecords.h"
#include "../hal/Storage.h"
#include <stdio.h>
#include <string.h>

namespace {
const char* PATH = "/records";
constexpr uint32_t MAGIC = 0x31524443;   // "CDR1"

void fill(DistanceRecord& r, const char* name, uint32_t m, int hops, uint32_t unix) {
  snprintf(r.name, sizeof(r.name), "%s", name ? name : "");
  r.meters = m;
  r.hops = (uint8_t)(hops < 0 ? 0 : hops > 255 ? 255 : hops);
  r.when = unix;
}
}  // namespace

void DistanceRecords::begin(Storage* st) {
  _st = st;
  _allDirect = _allMesh = DistanceRecord();
  if (!st) return;
  uint32_t magic = 0;
  DistanceRecord r[2];
  if (!st->read(PATH, 0, &magic, sizeof(magic)) || magic != MAGIC || !st->read(PATH, sizeof(magic), r, sizeof(r))) return;
  r[0].name[sizeof(r[0].name) - 1] = 0;
  r[1].name[sizeof(r[1].name) - 1] = 0;
  _allDirect = r[0];
  _allMesh = r[1];
}

bool DistanceRecords::save() {
  if (!_st) return true;
  const DistanceRecord r[2] = {_allDirect, _allMesh};
  return _st->writeFile(PATH, &MAGIC, sizeof(MAGIC), r, sizeof(r));
}

bool DistanceRecords::offer(const char* name, double meters, int hops, uint32_t unix, int32_t localDay) {
  if (!(meters >= 1) || meters > MAX_METERS) return false;
  const uint32_t m = (uint32_t)(meters + 0.5);
  if (localDay != _day) {                    // a new day: today's records start again
    _day = localDay;
    _dayDirect = _dayMesh = DistanceRecord();
  }
  const bool direct = hops == 0;
  DistanceRecord& day = direct ? _dayDirect : _dayMesh;
  if (m > day.meters) fill(day, name, m, hops, unix);
  DistanceRecord& all = direct ? _allDirect : _allMesh;
  if (m <= all.meters) return false;
  fill(all, name, m, hops, unix);
  save();
  return true;
}

const DistanceRecord* DistanceRecords::today(bool direct, int32_t localDay) const {
  if (localDay != _day) return nullptr;
  const DistanceRecord& r = direct ? _dayDirect : _dayMesh;
  return r.meters ? &r : nullptr;
}

void DistanceRecords::formatMeters(uint32_t m, char* out, size_t n) {
  if (m < 1000) snprintf(out, n, "%u m", (unsigned)m);
  else if (m < 100000) snprintf(out, n, "%.1f km", m / 1000.0);
  else snprintf(out, n, "%u km", (unsigned)((m + 500) / 1000));
}
