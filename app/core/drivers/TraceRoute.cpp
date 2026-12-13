#include "TraceRoute.h"
#include "../I18n.h"
#include <string.h>

namespace traceroute {

uint8_t sizeCode(int pathHashBytes) { return pathHashBytes >= 2 ? 1 : 0; }

size_t buildPath(const PathView& route, uint8_t code, uint8_t* out, size_t cap) {
  const int n = route.heldHops();
  const int id = idBytes(code);
  if (!out || n < 1 || route.truncated() || !route.validSize() || id > route.hashBytes()) return 0;
  const int entries = 2 * n - 1;   // out through every repeater, back through all but the last
  if ((size_t)entries * id > cap || entries + 1 > MAX_LINKS) return 0;
  size_t k = 0;
  for (int i = 0; i < n; i++, k += id) memcpy(out + k, route.hash(i), id);
  for (int i = n - 2; i >= 0; i--, k += id) memcpy(out + k, route.hash(i), id);
  return k;
}

float Result::worstSnr() const {
  const int w = worstLink();
  return w < 0 ? 0 : link[w].snr;
}

int Result::worstLink() const {
  int w = -1;
  for (int i = 0; i < count; i++) {
    if (w < 0 || link[i].snr < link[w].snr) w = i;
  }
  return w;
}

bool parse(const uint8_t* snrs, int snrCount, const uint8_t* hashes, int hashLen, uint8_t flags, float lastSnr,
           Result& out) {
  out = Result();
  const int id = idBytes(flags);
  if (!snrs || !hashes || hashLen <= 0 || hashLen % id) return false;
  const int hops = hashLen / id;
  if (hops != snrCount || hops + 1 > MAX_LINKS) return false;
  out.idBytes = id;
  for (int i = 0; i < hops; i++) {
    Link& l = out.link[i];
    l.fromSelf = i == 0;
    if (i > 0) memcpy(l.from, hashes + (i - 1) * id, id);
    memcpy(l.to, hashes + i * id, id);
    l.snr = (int8_t)snrs[i] / 4.0f;
  }
  Link& last = out.link[hops];
  memcpy(last.from, hashes + (hops - 1) * id, id);
  last.toSelf = true;
  last.snr = lastSnr;
  out.count = hops + 1;
  return true;
}

uint32_t Request::timeoutFor(uint32_t est) {
  uint32_t t = est + est / 2 + 2000;
  if (t < 5000) t = 5000;
  if (t > 60000) t = 60000;
  return t;
}

void Request::start(const uint8_t* key, uint32_t tag, uint32_t nowMs, uint32_t est) {
  _state = State::Waiting;
  if (key) memcpy(_key, key, sizeof(_key));
  _tag = tag;
  _askedAt = nowMs;
  _answeredAt = 0;
  _timeout = timeoutFor(est);
  _result = Result();
}

bool Request::onTrace(uint32_t tag, const Result& r, uint32_t nowMs) {
  if ((_state != State::Waiting && _state != State::NoAnswer) || tag != _tag) return false;
  _state = State::Answered;
  _answeredAt = nowMs;
  _result = r;
  return true;
}

bool Request::tick(uint32_t nowMs) {
  if (_state != State::Waiting || nowMs - _askedAt < _timeout) return false;
  _state = State::NoAnswer;
  return true;
}

const char* quality(float snr) {
  if (snr >= 5) return tr("good", "bon");
  if (snr >= -5) return tr("fair", "moyen");
  if (snr >= -10) return tr("weak", "faible");
  return tr("at the limit", "à la limite");
}

}  // namespace traceroute
