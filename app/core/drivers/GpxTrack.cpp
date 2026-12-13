#include "GpxTrack.h"
#include "../Geo.h"
#include "../hal/Storage.h"
#include <stdio.h>
#include <string.h>

namespace gpx {

const char* const FOOTER = "</trkseg></trk></gpx>\n";

size_t escapeXml(const char* in, char* out, size_t n) {
  if (!out || !n) return 0;
  size_t k = 0;
  for (const char* p = in ? in : ""; *p; p++) {
    const char* rep = *p == '&' ? "&amp;" : *p == '<' ? "&lt;" : *p == '>' ? "&gt;" : *p == '"' ? "&quot;" : *p == '\'' ? "&apos;" : nullptr;
    const size_t need = rep ? strlen(rep) : 1;
    if (k + need >= n) break;
    if (rep) { memcpy(out + k, rep, need); k += need; }
    else out[k++] = *p;
  }
  out[k] = 0;
  return k;
}

void isoTime(uint32_t t, char* out, size_t n) {
  // Days from the epoch to a civil date (Howard Hinnant's algorithm)
  const int64_t z = (int64_t)(t / 86400) + 719468;
  const int64_t era = z / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const unsigned d = doy - (153 * mp + 2) / 5 + 1;
  const unsigned m = mp < 10 ? mp + 3 : mp - 9;
  const int64_t y = (int64_t)yoe + era * 400 + (m <= 2);
  const unsigned s = t % 86400;
  snprintf(out, n, "%04d-%02u-%02uT%02u:%02u:%02uZ", (int)y, m, d, s / 3600, s / 60 % 60, s % 60);
}

size_t header(char* out, size_t n, const char* name) {
  char esc[96];
  escapeXml(name, esc, sizeof(esc));
  const int k = snprintf(out, n,
                         "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                         "<gpx version=\"1.1\" creator=\"MeshCore Cardputer\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n"
                         "<trk><name>%s</name><trkseg>\n",
                         esc);
  return k < 0 || (size_t)k >= n ? 0 : (size_t)k;
}

size_t point(char* out, size_t n, double lat, double lon, bool hasEle, float ele, uint32_t unix) {
  char t[24], e[32] = "";
  isoTime(unix, t, sizeof(t));
  if (hasEle) snprintf(e, sizeof(e), "<ele>%.1f</ele>", ele);
  const int k = snprintf(out, n, "<trkpt lat=\"%.6f\" lon=\"%.6f\">%s<time>%s</time></trkpt>\n", lat, lon, e, t);
  return k < 0 || (size_t)k >= n ? 0 : (size_t)k;
}

}  // namespace gpx

bool TrackRecorder::due(double lat, double lon, uint32_t nowMs) const {
  if (!_active) return false;
  if (!_points) return true;
  const double d = geo::distanceM(_lat, _lon, lat, lon);
  if (d > MAX_JUMP_M && nowMs - _lastMs < 60000) return false;   // a GPS jump, not a walk
  const uint32_t gap = nowMs - _lastMs;
  if (d >= MIN_M && gap >= MIN_GAP_MS) return true;
  return d >= SLOW_M && gap >= IDLE_MS;
}

void TrackRecorder::added(double lat, double lon, uint32_t nowMs) {
  if (_points) _dist += geo::distanceM(_lat, _lon, lat, lon);
  _lat = lat;
  _lon = lon;
  _lastMs = nowMs;
  _points++;
}

void MapPoints::add(double lat, double lon, bool ok, float snr) {
  if (_n == MAX) {   // full: keep every other point (the last one included), half the detail, the same shape
    int k = 0;
    for (int i = 0; i < _n; i += 2) _p[k++] = _p[i];
    if ((_n - 1) % 2) _p[k++] = _p[_n - 1];
    _n = k;
  }
  const float s = snr * 4 > 127 ? 127 : snr * 4 < -128 ? -128 : snr * 4;
  _p[_n++] = {(float)lat, (float)lon, (int8_t)s, (uint8_t)(ok ? 1 : 0)};
}

bool GpxFile::begin(Storage* st, const char* path, const char* name) {
  _st = nullptr;
  if (!st || !path) return false;
  snprintf(_path, sizeof(_path), "%s", path);
  char head[320];
  const size_t h = gpx::header(head, sizeof(head), name);
  if (!h || !st->writeFile(_path, head, (uint32_t)h, gpx::FOOTER, (uint32_t)strlen(gpx::FOOTER))) return false;
  _end = (uint32_t)h;
  _st = st;
  return true;
}

bool GpxFile::add(double lat, double lon, bool hasEle, float ele, uint32_t unix) {
  if (!_st) return false;
  char buf[160];
  size_t n = gpx::point(buf, sizeof(buf), lat, lon, hasEle, ele, unix);
  const size_t f = strlen(gpx::FOOTER);
  if (!n || n + f >= sizeof(buf)) return false;
  memcpy(buf + n, gpx::FOOTER, f);
  // Over the old footer: the file is the old one plus a point, closed again
  if (!_st->write(_path, _end, buf, (uint32_t)(n + f))) return false;
  _end += (uint32_t)n;
  return true;
}
