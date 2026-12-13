#include "ReachQueue.h"
#include "../hal/Storage.h"
#include <string.h>

namespace {
constexpr uint32_t MAGIC = 0x48434552;   // "REAC"
struct Header { uint32_t magic; uint32_t count; };
}  // namespace

void ReachQueue::begin(Storage* st) {
  _st = st;
  for (Entry& e : _e) e = Entry();
  Header h{};
  if (!st || !st->read(PATH, 0, &h, sizeof(h)) || h.magic != MAGIC || h.count > (uint32_t)SIZE) return;
  Entry tmp[SIZE];
  if (h.count && !st->read(PATH, sizeof(h), tmp, h.count * sizeof(Entry))) return;
  for (uint32_t i = 0; i < h.count; i++) {
    Entry& e = tmp[i];
    // A damaged entry is dropped, never trusted
    if (e.used != 1 || e.resends > MAX_RESENDS || e.key.kind != ConvKey::DIRECT) continue;
    e.lastTryMs = 0;   // millis restart from 0
    _e[i] = e;
  }
}

bool ReachQueue::save() {
  if (!_st) return true;
  Entry out[SIZE];
  uint32_t n = 0;
  for (const Entry& e : _e) if (e.used) out[n++] = e;
  Header h{MAGIC, n};
  return _st->writeFile(PATH, &h, sizeof(h), out, n * sizeof(Entry));
}

bool ReachQueue::add(const ConvKey& key, uint32_t seq, uint32_t nowUnix) {
  if (key.kind != ConvKey::DIRECT) return false;
  for (Entry& e : _e) {
    if (e.used && e.key == key && e.seq == seq) return e.resends < MAX_RESENDS;
  }
  Entry* slot = nullptr;
  for (Entry& e : _e) if (!e.used) { slot = &e; break; }
  if (!slot) {   // full: the oldest message goes
    slot = &_e[0];
    for (Entry& e : _e) if (e.queuedUnix < slot->queuedUnix) slot = &e;
  }
  *slot = Entry();
  slot->key = key;
  slot->used = 1;
  slot->seq = seq;
  slot->queuedUnix = nowUnix;
  save();
  return true;
}

void ReachQueue::heard(const ConvKey& key, uint32_t nowUnix, uint32_t nowMs, uint32_t* seqs, int* nSeqs,
                       uint32_t* gaveUp, int* nGaveUp, int max) {
  int ns = 0, ng = 0;
  bool changed = false;
  for (Entry& e : _e) {
    if (!e.used || !(e.key == key)) continue;
    const bool tooOld = nowUnix > e.queuedUnix && nowUnix - e.queuedUnix > MAX_AGE_S;
    if (tooOld || e.resends >= MAX_RESENDS) {
      if (gaveUp && ng < max) gaveUp[ng++] = e.seq;
      e = Entry();
      changed = true;
      continue;
    }
    if (e.lastTryMs && nowMs - e.lastTryMs < MIN_GAP_MS) continue;
    if (seqs && ns < max) {
      seqs[ns++] = e.seq;
      e.resends++;
      e.lastTryMs = nowMs ? nowMs : 1;
      changed = true;
    }
  }
  if (changed) save();
  if (nSeqs) *nSeqs = ns;
  if (nGaveUp) *nGaveUp = ng;
}

bool ReachQueue::remove(const ConvKey& key, uint32_t seq) {
  for (Entry& e : _e) {
    if (e.used && e.key == key && e.seq == seq) {
      e = Entry();
      save();
      return true;
    }
  }
  return false;
}

int ReachQueue::count() const {
  int n = 0;
  for (const Entry& e : _e) n += e.used;
  return n;
}

int ReachQueue::count(const ConvKey& key) const {
  int n = 0;
  for (const Entry& e : _e) n += e.used && e.key == key;
  return n;
}

bool ReachQueue::contains(const ConvKey& key, uint32_t seq) const {
  for (const Entry& e : _e) if (e.used && e.key == key && e.seq == seq) return true;
  return false;
}
