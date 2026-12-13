#pragma once
// GPS track recording (MAP-1, batch F1): a GPX file on the SD card, valid after every point (the closing tags are
// written again after each one, so a power cut or a removed card leaves a file every app opens). Portable: the GPX text,
// when to add a point, and the file kept valid through a Storage.
#include <stddef.h>
#include <stdint.h>

class Storage;

namespace gpx {
size_t header(char* out, size_t n, const char* trackName);   // XML declaration, <gpx>, <trk><name>, <trkseg>
size_t point(char* out, size_t n, double lat, double lon, bool hasEle, float ele, uint32_t unix);
extern const char* const FOOTER;                             // </trkseg></trk></gpx>
size_t escapeXml(const char* in, char* out, size_t n);       // & < > " '
void isoTime(uint32_t unix, char* out, size_t n);            // 2026-12-11T08:00:00Z
}  // namespace gpx

// When to add a point: the first fix, then every MIN_M metres (but not more than once in MIN_GAP_MS), and at least
// every IDLE_MS when it moved a little (a slow walk is still drawn); GPS jumps over MAX_JUMP_M at once are skipped.
class TrackRecorder {
public:
  static constexpr double MIN_M = 10, SLOW_M = 3, MAX_JUMP_M = 2000;
  static constexpr uint32_t MIN_GAP_MS = 3000, IDLE_MS = 30000;
  void start() { *this = TrackRecorder(); _active = true; }
  void stop() { _active = false; }
  bool active() const { return _active; }
  bool due(double lat, double lon, uint32_t nowMs) const;
  void added(double lat, double lon, uint32_t nowMs);
  uint32_t points() const { return _points; }
  double distanceM() const { return _dist; }

private:
  bool _active = false;
  uint32_t _points = 0, _lastMs = 0;
  double _lat = 0, _lon = 0, _dist = 0;
};

// The points drawn on the map (MAP-1 breadcrumb, RADIO-3 coverage): at most MAX in RAM; when full, every other point
// goes, so the whole walk keeps its shape at half the detail. Floats: under a metre at any latitude.
class MapPoints {
public:
  static constexpr int MAX = 256;
  struct Point { float lat, lon; int8_t snrX4; uint8_t ok; };
  void clear() { _n = 0; }
  void add(double lat, double lon, bool ok = true, float snr = 0);
  int count() const { return _n; }
  const Point& at(int i) const { return _p[i]; }

private:
  Point _p[MAX];
  int _n = 0;
};

// The file: header + footer at once, then each point goes where the footer was, followed by the footer again
class GpxFile {
public:
  bool begin(Storage* st, const char* path, const char* trackName);
  bool add(double lat, double lon, bool hasEle, float ele, uint32_t unix);
  const char* path() const { return _path; }
  bool open() const { return _st != nullptr; }
  void close() { _st = nullptr; }

private:
  Storage* _st = nullptr;
  char _path[48] = {};
  uint32_t _end = 0;   // where the footer starts
};
