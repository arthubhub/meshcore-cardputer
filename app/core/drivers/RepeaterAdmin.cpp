#include "RepeaterAdmin.h"
#include <stdio.h>
#include <string.h>

namespace repadmin {

static uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }   // little-endian, as the ESP32
static uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

bool parseLogin(const uint8_t* d, size_t len, Login& out) {
  out = Login();
  if (!d || len < 1) return false;
  if (len >= 2 && d[0] == 'O' && d[1] == 'K') { out.ok = true; return true; }   // legacy repeaters
  if (d[0] != 0) return false;                                                 // RESP_SERVER_LOGIN_OK
  out.ok = true;
  out.admin = len > 2 && d[2] != 0;
  out.permissions = len > 3 ? d[3] : 0;
  return true;
}

bool parseStatus(const uint8_t* d, size_t len, Status& s) {
  s = Status();
  if (!d || len < STATUS_MIN) return false;
  s.battMv = u16(d);
  s.txQueue = u16(d + 2);
  s.noiseFloor = (int16_t)u16(d + 4);
  s.lastRssi = (int16_t)u16(d + 6);
  s.recv = u32(d + 8);
  s.sent = u32(d + 12);
  s.airSecs = u32(d + 16);
  s.upSecs = u32(d + 20);
  s.sentFlood = u32(d + 24);
  s.sentDirect = u32(d + 28);
  s.recvFlood = u32(d + 32);
  s.recvDirect = u32(d + 36);
  s.errEvents = u16(d + 40);
  s.lastSnr = (int16_t)u16(d + 42) / 4.0f;
  if (len >= 48) {
    s.directDups = u16(d + 44);
    s.floodDups = u16(d + 46);
  }
  if (len >= STATUS_FULL) {
    s.rxAirSecs = u32(d + 48);
    s.recvErrors = u32(d + 52);
    s.hasRx = true;
  }
  return true;
}

size_t buildNeighboursRequest(uint8_t count, uint16_t offset, uint32_t random, uint8_t* out, size_t cap) {
  if (!out || cap < 11) return 0;
  out[0] = REQ_NEIGHBOURS;
  out[1] = 0;   // request version
  out[2] = count;
  out[3] = (uint8_t)offset;
  out[4] = (uint8_t)(offset >> 8);
  out[5] = 2;   // strongest first
  out[6] = NEIGHBOUR_PREFIX;
  memcpy(out + 7, &random, 4);
  return 11;
}

int parseNeighbours(const uint8_t* d, size_t len, Neighbour* out, int max, int* total) {
  if (!d || len < 4) return -1;
  const int all = (int16_t)u16(d), count = (int16_t)u16(d + 2);
  if (all < 0 || count < 0 || count > all) return -1;
  if (total) *total = all;
  const size_t entry = NEIGHBOUR_PREFIX + 5;
  int n = 0;
  for (int i = 0; i < count && n < max && 4 + (size_t)(i + 1) * entry <= len; i++) {
    const uint8_t* p = d + 4 + i * entry;
    memcpy(out[n].prefix, p, NEIGHBOUR_PREFIX);
    out[n].heardSecsAgo = u32(p + NEIGHBOUR_PREFIX);
    out[n].snr = (int8_t)p[NEIGHBOUR_PREFIX + 4] / 4.0f;
    n++;
  }
  return n;
}

void formatDuration(uint32_t s, char* out, size_t n) {
  if (s >= 86400) snprintf(out, n, "%u d %02u h", (unsigned)(s / 86400), (unsigned)(s % 86400 / 3600));
  else if (s >= 3600) snprintf(out, n, "%u h %02u min", (unsigned)(s / 3600), (unsigned)(s % 3600 / 60));
  else if (s >= 60) snprintf(out, n, "%u min", (unsigned)(s / 60));
  else snprintf(out, n, "%u s", (unsigned)s);
}

// ------------------------------------------------------------------------------------------------ session

uint32_t Session::timeoutFor(uint32_t est) {
  uint32_t t = est + est / 2 + 2000;
  if (t < 6000) t = 6000;
  if (t > 60000) t = 60000;
  return t;
}

bool Session::mine(const uint8_t* key6) const { return key6 && !memcmp(key6, _key, sizeof(_key)); }

void Session::begin(const uint8_t* key6, uint32_t nowMs, uint32_t est) {
  if (!mine(key6)) {   // another repeater: forget what the last one said
    _hasStatus = false;
    _nCount = _nTotal = 0;
    _reply[0] = 0;
  }
  if (key6) memcpy(_key, key6, sizeof(_key));
  _state = State::LoggingIn;
  _ask = Ask::None;
  _timedOut = false;
  _login = Login();
  _since = nowMs;
  _timeout = timeoutFor(est);
}

bool Session::onLogin(const uint8_t* key6, const uint8_t* d, size_t len, uint32_t nowMs) {
  if (_state != State::LoggingIn || !mine(key6)) return false;
  Login l;
  if (!parseLogin(d, len, l)) return false;
  _login = l;
  _state = State::Ready;
  _answeredAt = nowMs;
  return true;
}

void Session::asked(Ask what, uint32_t tag, uint32_t nowMs, uint32_t est) {
  _ask = what;
  _tag = tag;
  _since = nowMs;
  _timeout = timeoutFor(est);
  _timedOut = false;
  if (what == Ask::Command) _reply[0] = 0;
}

bool Session::onResponse(const uint8_t* key6, uint32_t tag, const uint8_t* d, size_t len, uint32_t nowMs) {
  if (_state != State::Ready || !mine(key6) || tag != _tag) return false;
  if (_ask == Ask::Status) {
    Status s;
    if (!parseStatus(d, len, s)) return false;
    _status = s;
    _hasStatus = true;
  } else if (_ask == Ask::Neighbours) {
    int total = 0;
    const int n = parseNeighbours(d, len, _n, MAX_NEIGHBOURS, &total);
    if (n < 0) return false;
    _nCount = n;
    _nTotal = total;
  } else {
    return false;
  }
  _ask = Ask::None;
  _answeredAt = nowMs;
  return true;
}

bool Session::onText(const uint8_t* key6, const char* text, uint32_t nowMs) {
  if (_state != State::Ready || !mine(key6) || !text) return false;
  snprintf(_reply, sizeof(_reply), "%s", text);
  if (_ask == Ask::Command) _ask = Ask::None;
  _answeredAt = nowMs;
  return true;
}

bool Session::tick(uint32_t nowMs) {
  const bool waiting = _state == State::LoggingIn || _ask != Ask::None;
  if (!waiting || nowMs - _since < _timeout) return false;
  _timedOut = true;
  if (_state == State::LoggingIn) _state = State::Failed;
  _ask = Ask::None;
  return true;
}

}  // namespace repadmin
