#include "QuickReplies.h"
#include "../Geo.h"
#include "../I18n.h"
#include "../hal/Storage.h"
#include "SoakGuard.h"
#include "GeoText.h"
#include <stdio.h>
#include <string.h>

namespace {
const char* PATH = "/quick";
constexpr uint32_t MAGIC = 0x31525143;   // "CQR1"
struct Builtin { const char* en; const char* fr; };
const Builtin BUILTIN[] = {
    {"OK", "OK"},
    {"On my way, about {eta}", "J'arrive, dans {eta} environ"},
    {"I'm here: {pos}", "Je suis ici : {pos}"},
    {"All good at {time}, battery {batt}", "Tout va bien à {time}, batterie {batt}"},
    {"Can't talk now, later", "Pas dispo, plus tard"},
    {"Where are you?", "Tu es où ?"},
};
}  // namespace

int QuickReplies::builtinCount() { return (int)(sizeof(BUILTIN) / sizeof(BUILTIN[0])); }
int QuickReplies::count() const { return builtinCount() + _n; }

const char* QuickReplies::at(int i) const {
  if (i < 0) return "";
  if (i < builtinCount()) return tr(BUILTIN[i].en, BUILTIN[i].fr);
  i -= builtinCount();
  return i < _n ? _user[i] : "";
}

void QuickReplies::begin(Storage* st) {
  _st = st;
  _n = 0;
  if (!st) return;
  uint32_t head[2];
  if (!st->read(PATH, 0, head, sizeof(head)) || head[0] != MAGIC || head[1] > (uint32_t)MAX_USER) return;
  if (head[1] && !st->read(PATH, sizeof(head), _user, head[1] * sizeof(_user[0]))) return;
  _n = (int)head[1];
  for (int i = 0; i < _n; i++) _user[i][TEXT_LEN] = 0;
}

bool QuickReplies::save() {
  if (!_st) return true;
  const uint32_t head[2] = {MAGIC, (uint32_t)_n};
  return _st->writeFile(PATH, head, sizeof(head), _user, (uint32_t)(_n * sizeof(_user[0])));
}

bool QuickReplies::add(const char* text) {
  if (soak::refuse("quick reply add")) return false;
  while (*text == ' ') text++;
  if (!*text || _n >= MAX_USER) return false;
  snprintf(_user[_n], sizeof(_user[_n]), "%s", text);
  _n++;
  return save();
}

bool QuickReplies::removeUser(int k) {
  if (soak::refuse("quick reply remove")) return false;
  if (k < 0 || k >= _n) return false;
  for (int i = k; i + 1 < _n; i++) memcpy(_user[i], _user[i + 1], sizeof(_user[i]));
  _n--;
  return save();
}

void QuickReplies::expand(const char* tpl, const TemplateContext& c, char* out, size_t n) {
  size_t o = 0;
  for (const char* p = tpl; *p && o + 1 < n;) {
    if (*p != '{') {
      out[o++] = *p++;
      continue;
    }
    const char* end = strchr(p, '}');
    if (!end) {
      out[o++] = *p++;
      continue;
    }
    char var[8] = {};
    snprintf(var, sizeof(var), "%.*s", (int)(end - p - 1), p + 1);
    char val[40] = "?";
    if (!strcmp(var, "pos")) {
      if (c.hasPos) geotext::format(c.lat, c.lon, val, sizeof(val));
    } else if (!strcmp(var, "batt")) {
      if (c.batteryPercent >= 0) snprintf(val, sizeof(val), "%d%%", c.batteryPercent);
    } else if (!strcmp(var, "time")) {
      if (c.unixTime > 1600000000u) {
        const uint32_t local = c.unixTime + c.utcOffsetMinutes * 60;
        snprintf(val, sizeof(val), "%02u:%02u", (unsigned)(local / 3600 % 24), (unsigned)(local / 60 % 60));
      }
    } else if (!strcmp(var, "eta")) {
      if (c.hasPos && c.otherHasPos) {
        const double m = geo::distanceM(c.lat, c.lon, c.otherLat, c.otherLon);
        const int minutes = (int)(m / (5000.0 / 60.0) + 0.5);   // walking, 5 km/h
        if (minutes < 60) snprintf(val, sizeof(val), "%d min", minutes < 1 ? 1 : minutes);
        else snprintf(val, sizeof(val), "%dh%02d", minutes / 60, minutes % 60);
      }
    } else if (!strcmp(var, "name")) {
      snprintf(val, sizeof(val), "%s", c.name && *c.name ? c.name : "?");
    } else {
      snprintf(val, sizeof(val), "{%s}", var);   // not a variable: left as typed
    }
    for (const char* v = val; *v && o + 1 < n;) out[o++] = *v++;
    p = end + 1;
  }
  out[o] = 0;
}
