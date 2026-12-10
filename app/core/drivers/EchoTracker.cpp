#include "EchoTracker.h"
#include <string.h>

uint32_t EchoTracker::hashOf(uint8_t payloadType, const uint8_t* payload, size_t len) {
  uint32_t h = 2166136261u;   // FNV-1a over the payload type and the payload: what repeaters never change
  h = (h ^ payloadType) * 16777619u;
  for (size_t i = 0; i < len; i++) h = (h ^ payload[i]) * 16777619u;
  return h;
}

void EchoTracker::expect(const Tag& t) {
  if (_expectCount == 4) {                   // the oldest expectation never matched a packet: dropped
    for (int i = 1; i < 4; i++) _expect[i - 1] = _expect[i];
    _expectCount = 3;
  }
  _expect[_expectCount++] = t;
}

void EchoTracker::onPacket(const PacketLogFrame& f, const PacketRecord& r) {
  if (!f.payload) return;
  const bool channel = r.type == wire::PL_GRP_TXT, advert = r.type == wire::PL_ADVERT;
  if (!channel && !advert) return;
  const uint32_t h = hashOf(r.type, f.payload, f.payloadLen);
  if (r.tx()) {
    if (!r.flood()) return;
    // Our packet leaves: it belongs to the first expectation of its kind
    int e = -1;
    for (int i = 0; i < _expectCount && e < 0; i++) {
      const bool isAdvert = _expect[i].key.kind != ConvKey::CHANNEL && _expect[i].key.kind != ConvKey::DIRECT;
      if (isAdvert == advert) e = i;
    }
    if (e < 0) return;
    Slot* slot = &_s[0];
    for (Slot& s : _s) {                     // a free slot, or the oldest
      if (!s.used) { slot = &s; break; }
      if ((int32_t)(s.sentMs - slot->sentMs) < 0) slot = &s;
    }
    *slot = Slot();
    slot->used = true;
    slot->hash = h;
    slot->tag = _expect[e];
    slot->sentMs = f.ms;
    for (int i = e + 1; i < _expectCount; i++) _expect[i - 1] = _expect[i];
    _expectCount--;
    if (advert) _advertEcho = 0;
    return;
  }
  // Heard: one of ours coming back through a repeater (the last one of its path)
  const int hops = f.pathLen & 63, bytes = (f.pathLen >> 6) + 1;
  if (!hops || !f.path) return;
  for (Slot& s : _s) {
    if (!s.used || s.hash != h || f.ms - s.sentMs > KEEP_MS) continue;
    const uint8_t* id = f.path + (hops - 1) * bytes;
    for (int k = 0; k < s.n; k++) {
      const int common = s.idBytes[k] < bytes ? s.idBytes[k] : bytes;
      if (memcmp(s.ids[k], id, (size_t)common) == 0) return;   // this repeater was counted already
    }
    if (s.n >= MAX_REPEATERS) return;
    memcpy(s.ids[s.n], id, (size_t)(bytes > 3 ? 3 : bytes));
    s.idBytes[s.n] = (uint8_t)(bytes > 3 ? 3 : bytes);
    s.n++;
    s.dirty = true;
    s.changedMs = f.ms;
    if (s.tag.key.kind != ConvKey::CHANNEL && s.tag.key.kind != ConvKey::DIRECT) _advertEcho = s.n;
    return;
  }
}

bool EchoTracker::takeChanged(uint32_t nowMs, Tag& tag, int& repeaters) {
  for (Slot& s : _s) {
    if (!s.used || !s.dirty || nowMs - s.changedMs < QUIET_MS) continue;
    s.dirty = false;
    tag = s.tag;
    repeaters = s.n;
    return true;
  }
  return false;
}

int EchoTracker::repeaters(const Tag& t) const {
  for (const Slot& s : _s) {
    if (s.used && s.tag.key == t.key && s.tag.seq == t.seq) return s.n;
  }
  return -1;
}
