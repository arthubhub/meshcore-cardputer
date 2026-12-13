#include "RadioTools.h"
#include "GpxTrack.h"
#include "PacketLog.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void SignalHistory::reset() { *this = SignalHistory(); }

void SignalHistory::add(uint32_t nowMs, int rssi, float snr) {
  if (!_init) {
    for (int i = 0; i < SLOTS; i++) { _best[i] = NONE; _second[i] = 0xFFFFFFFF; }
    _init = true;
  }
  const uint32_t sec = nowMs / 1000;
  const int i = (int)(sec % SLOTS);
  if (_second[i] != sec) { _second[i] = sec; _best[i] = (int16_t)rssi; }
  else if (rssi > _best[i]) _best[i] = (int16_t)rssi;
  _lastRssi = rssi;
  _lastSnr = snr;
  _lastMs = nowMs;
  _count++;
}

int SignalHistory::slot(uint32_t nowMs, int ago) const {
  if (!_init || ago < 0 || ago >= SLOTS) return NONE;
  const uint32_t sec = nowMs / 1000 - (uint32_t)ago;
  const int i = (int)(sec % SLOTS);
  return _second[i] == sec ? _best[i] : NONE;
}

int SignalHistory::peakRssi(uint32_t nowMs) const {
  int best = NONE;
  for (int a = 0; a < 10; a++) {
    const int v = slot(nowMs, a);
    if (v != NONE && (best == NONE || v > best)) best = v;
  }
  return best;
}

uint32_t SignalHistory::beepPeriodMs(int rssi) {
  if (rssi == NONE) return 0;
  int r = rssi < -120 ? -120 : rssi > -40 ? -40 : rssi;
  return (uint32_t)(1500 - (r + 120) * (1500 - 100) / 80);
}

uint16_t SignalHistory::beepHz(int rssi) {
  int r = rssi < -120 ? -120 : rssi > -40 ? -40 : rssi;
  return (uint16_t)(600 + (r + 120) * (2400 - 600) / 80);
}

bool SignalHistory::fromNode(const PacketRecord& r, const uint8_t* prefix, int len) {
  if (r.tx() || !prefix || len <= 0) return false;
  if (r.hops == 0) {
    const int n = r.fromLen < len ? r.fromLen : len;
    return r.source == PacketRecord::SRC_NODE && n > 0 && !memcmp(r.from, prefix, n);
  }
  const int n = r.hashBytes < len ? r.hashBytes : len;
  return n > 0 && !memcmp(r.lastHop, prefix, n);
}

const char* const RangeTest::CSV_HEADER = "time_utc,latitude,longitude,distance_m,answered,snr_up_db,snr_down_db\r\n";

void RangeTest::start(uint32_t nowMs, uint8_t intervalS) {
  *this = RangeTest();
  _active = true;
  _interval = intervalS < 5 ? 5 : intervalS;
  _lastProbeMs = nowMs - (uint32_t)_interval * 1000;   // the first probe at once
}

bool RangeTest::due(uint32_t nowMs) const {
  return _active && !_waiting && nowMs - _lastProbeMs >= (uint32_t)_interval * 1000;
}

void RangeTest::probing(uint32_t nowMs) {
  _lastProbeMs = nowMs;
  _waiting = true;
  _sent++;
}

void RangeTest::result(bool ok, float up, float down) {
  _waiting = false;
  _lastOk = ok;
  if (ok) { _ok++; _up = up; _down = down; }
}

size_t RangeTest::csvLine(uint32_t unix, bool hasPos, double lat, double lon, double dist, bool ok, float up, float down,
                          char* out, size_t n) {
  char t[24] = "", la[16] = "", lo[16] = "", d[16] = "", su[12] = "", sd[12] = "";
  if (unix) gpx::isoTime(unix, t, sizeof(t));
  if (hasPos) { snprintf(la, sizeof(la), "%.6f", lat); snprintf(lo, sizeof(lo), "%.6f", lon); }
  if (dist >= 0) snprintf(d, sizeof(d), "%.0f", dist);
  if (ok) {   // a person's probe (telemetry) does not say how it heard us: left empty
    if (!isnan(up)) snprintf(su, sizeof(su), "%.2f", up);
    snprintf(sd, sizeof(sd), "%.2f", down);
  }
  const int k = snprintf(out, n, "%s,%s,%s,%s,%d,%s,%s\r\n", t, la, lo, d, ok ? 1 : 0, su, sd);
  return k < 0 ? 0 : (size_t)k < n ? (size_t)k : n - 1;
}
