#pragma once
// Distance records (RADIO-18): the farthest node heard, by the distance between my GPS position and the position in
// its advert. Two kinds: heard directly (no repeater: the range of the radio itself) and through the mesh. The best
// of all time is kept in /records (written only when it is beaten), the best of today in RAM. Portable, unit-tested.
#include <stddef.h>
#include <stdint.h>

class Storage;

struct DistanceRecord {
  char name[24] = {};
  uint32_t meters = 0;         // 0: none yet
  uint8_t hops = 0;
  uint32_t when = 0;           // unix
};

class DistanceRecords {
public:
  static constexpr uint32_t MAX_METERS = 2000000;   // farther than 2000 km: a wrong position, not a record

  void begin(Storage* st);
  // A node heard at `meters` through `hops` repeaters (0: directly). `localDay` is the local date (days since 1970)
  // that "today" means. Returns true for a new record of all time.
  bool offer(const char* name, double meters, int hops, uint32_t unix, int32_t localDay);
  const DistanceRecord& best(bool direct) const { return direct ? _allDirect : _allMesh; }
  // Today's best (none when the day changed since)
  const DistanceRecord* today(bool direct, int32_t localDay) const;

  // "12.3 km" / "850 m"
  static void formatMeters(uint32_t m, char* out, size_t n);

private:
  bool save();
  Storage* _st = nullptr;
  DistanceRecord _allDirect, _allMesh, _dayDirect, _dayMesh;
  int32_t _day = -1;
};
