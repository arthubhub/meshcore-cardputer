#include "ConversationTimers.h"
#include "../hal/Storage.h"
#include "SoakGuard.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
const char* PATH = "/mtimers";
constexpr uint32_t MAGIC = 0x31544D43;   // "CMT1"
struct Header { uint32_t magic; uint32_t count; };
}  // namespace

void ConversationTimers::begin(Storage* st) {
  _st = st;
  _n = 0;
  if (!st) return;
  Header h;
  if (!st->read(PATH, 0, &h, sizeof(h)) || h.magic != MAGIC || h.count > (uint32_t)MAX) return;
  if (h.count && !st->read(PATH, sizeof(h), _e, h.count * sizeof(Entry))) return;
  _n = (int)h.count;
  for (Progress& p : _p) p = Progress();
}

bool ConversationTimers::save() {
  if (!_st) return true;
  Header h{MAGIC, (uint32_t)_n};
  return _st->writeFile(PATH, &h, sizeof(h), _e, (uint32_t)(_n * sizeof(Entry)));
}

uint32_t ConversationTimers::get(const ConvKey& k) const {
  for (int i = 0; i < _n; i++) {
    if (_e[i].key == k) return _e[i].seconds;
  }
  return 0;
}

bool ConversationTimers::set(const ConvKey& k, uint32_t seconds) {
  if (soak::refuse("conversation timer")) return false;
  if (seconds > MAX_SECONDS) seconds = MAX_SECONDS;
  for (int i = 0; i < _n; i++) {
    if (!(_e[i].key == k)) continue;
    if (seconds) {
      _e[i].seconds = seconds;
      _p[i] = Progress();                    // a shorter timer can make older messages due at once
    } else {
      _n--;
      _e[i] = _e[_n];
      _p[i] = _p[_n];
    }
    return save();
  }
  if (!seconds) return true;
  if (_n >= MAX) return false;
  _e[_n].key = k;
  _e[_n].seconds = seconds;
  _p[_n] = Progress();
  _n++;
  return save();
}

int ConversationTimers::sweep(MessageStore& store, uint32_t nowUnix, int budget, ConvKey* touched) {
  if (!_n || nowUnix < 1600000000u) return 0;   // no clock: nothing can be dated
  int erased = 0;
  for (int k = 0; k < _n && erased < budget; k++) {
    const int i = (_next + k) % _n;
    Progress& p = _p[i];
    const ConvMeta* c = store.find(_e[i].key);
    if (!c) {                                // the conversation was deleted: its timer goes with it
      set(_e[i].key, 0);
      break;                                 // the entries moved: carry on at the next call
    }
    const bool fresh = c->total != p.seenTotal;   // new messages since the last look
    if (!fresh && (!p.dueUnix || nowUnix < p.dueUnix)) continue;
    uint32_t nextTs = 0;
    const int got = store.eraseOlderThan(_e[i].key, nowUnix - _e[i].seconds, budget - erased, p.cursor, nextTs);
    if (got && touched) *touched = _e[i].key;
    erased += got;
    p.dueUnix = nextTs ? nextTs + _e[i].seconds + 1 : 0;   // erased once strictly older than the timer
    // Everything looked at (or the next one is not due): new messages only matter once they arrive
    if (p.cursor >= c->total || nextTs) p.seenTotal = c->total;
    else p.dueUnix = nowUnix;                // stopped by the budget: carry on at the next call
  }
  _next = _n ? (_next + 1) % _n : 0;         // the next call starts with another conversation
  return erased;
}

bool ConversationTimers::parse(const char* text, uint32_t& seconds) {
  char buf[16];
  size_t n = 0;
  for (const char* p = text; *p && n + 1 < sizeof(buf); p++) {
    if (*p != ' ') buf[n++] = (char)tolower((unsigned char)*p);
  }
  buf[n] = 0;
  if (!strcmp(buf, "off") || !strcmp(buf, "0") || !strcmp(buf, "non") || !strcmp(buf, "none")) {
    seconds = 0;
    return true;
  }
  char* end;
  const long v = strtol(buf, &end, 10);
  if (end == buf || v <= 0) return false;
  long mult;
  if (!strcmp(end, "m") || !strcmp(end, "min")) mult = 60;
  else if (!strcmp(end, "h") || !*end) mult = 3600;
  else if (!strcmp(end, "d") || !strcmp(end, "j")) mult = 86400;   // "j": jour
  else return false;
  if ((uint64_t)v * (uint64_t)mult > MAX_SECONDS) return false;
  seconds = (uint32_t)(v * mult);
  return true;
}

void ConversationTimers::format(uint32_t s, char* out, size_t n) {
  if (!s) snprintf(out, n, "off");
  else if (s % 86400 == 0 && s > 86400) snprintf(out, n, "%ud", (unsigned)(s / 86400));
  else if (s % 3600 == 0) snprintf(out, n, "%uh", (unsigned)(s / 3600));
  else snprintf(out, n, "%um", (unsigned)(s / 60));
}
