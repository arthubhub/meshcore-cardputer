#include "Safety.h"
#include "../hal/Storage.h"
#include "../I18n.h"
#include "SoakGuard.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr uint32_t MAGIC = 0x45464153;   // "SAFE"
const uint8_t MINUTES[] = {2, 5, 10, 15, 30};
const uint8_t HOURS[] = {0, 1, 2, 4, 8, 12, 24};

template <size_t N>
uint8_t step(const uint8_t (&list)[N], uint8_t v, int delta) {
  int i = 0;
  while (i + 1 < (int)N && list[i] < v) i++;   // the nearest allowed value at or above v
  i += delta;
  if (i < 0) i = 0;
  if (i >= (int)N) i = (int)N - 1;
  return list[i];
}
}  // namespace

uint8_t Safety::stepMinutes(uint8_t v, int delta) { return step(MINUTES, v, delta); }
uint8_t Safety::stepHours(uint8_t v, int delta) { return step(HOURS, v, delta); }

void Safety::begin(Storage* st) {
  _stg = st;
  _cfg = Config();
  _st = State();
  _sentSinceBoot = false;   // a (re)start: an SOS that was on goes at once
  _lastSosMs = 0;
  struct { uint32_t magic; Config c; State s; } f;
  if (!st || !st->read(PATH, 0, &f, sizeof(f)) || f.magic != MAGIC) return;
  Config c = f.c;
  if (c.sosChannel.kind != ConvKey::NONE && c.sosChannel.kind != ConvKey::CHANNEL) c.sosChannel = ConvKey();
  c.sosToFavourites = c.sosToFavourites ? 1 : 0;
  c.sosMinutes = stepMinutes(c.sosMinutes, 0);
  c.checkInHours = stepHours(c.checkInHours, 0);
  _cfg = c;
  _st.sosActive = f.s.sosActive == 1;
  _st.checkInFired = f.s.checkInFired == 1;
  _st.sosSent = f.s.sosSent;
  _st.sosStartedUnix = f.s.sosStartedUnix;
}

bool Safety::save() {
  if (!_stg) return true;
  struct { uint32_t magic; Config c; State s; } f{MAGIC, _cfg, _st};
  return _stg->writeFile(PATH, &f, sizeof(f), nullptr, 0);
}

bool Safety::setConfig(const Config& c) {
  if (soak::refuse("safety settings")) return false;
  _cfg = c;
  _cfg.sosToFavourites = c.sosToFavourites ? 1 : 0;
  _cfg.sosMinutes = stepMinutes(c.sosMinutes, 0);
  _cfg.checkInHours = stepHours(c.checkInHours, 0);
  if (_cfg.sosChannel.kind != ConvKey::CHANNEL) _cfg.sosChannel = ConvKey();
  return save();
}

bool Safety::startSos(uint32_t nowUnix) {
  if (soak::refuse("SOS")) return false;
  _st.sosActive = 1;
  _st.sosSent = 0;
  _st.sosStartedUnix = nowUnix;
  _sentSinceBoot = false;
  return save();
}

void Safety::stopSos() {
  if (!_st.sosActive) return;
  _st.sosActive = 0;
  save();
}

bool Safety::sosDue(uint32_t nowMs) const {
  if (!_st.sosActive) return false;
  if (!_sentSinceBoot) return true;   // at once, and at once again after a restart
  return nowMs - _lastSosMs >= (uint32_t)_cfg.sosMinutes * 60000u;
}

void Safety::sosSent(uint32_t nowMs) {
  _lastSosMs = nowMs;
  _sentSinceBoot = true;
  if (_st.sosSent < 0xFFFF) _st.sosSent++;
  save();
}

uint32_t Safety::sosNextInMs(uint32_t nowMs) const {
  if (!_st.sosActive || !_sentSinceBoot) return 0;
  const uint32_t period = (uint32_t)_cfg.sosMinutes * 60000u, gone = nowMs - _lastSosMs;
  return gone >= period ? 0 : period - gone;
}

bool Safety::checkInAsking(uint32_t nowMs, uint32_t lastKeyMs) const {
  if (!_cfg.checkInHours || _st.checkInFired) return false;
  const uint32_t idle = nowMs - lastKeyMs, limit = (uint32_t)_cfg.checkInHours * 3600000u;
  return idle >= limit && idle < limit + GRACE_MS;
}

bool Safety::checkInDue(uint32_t nowMs, uint32_t lastKeyMs) const {
  if (!_cfg.checkInHours || _st.checkInFired) return false;
  return nowMs - lastKeyMs >= (uint32_t)_cfg.checkInHours * 3600000u + GRACE_MS;
}

bool Safety::isSos(const char* t) {
  if (!t || strncmp(t, "SOS", 3)) return false;
  return t[3] == ' ' || t[3] == '!' || t[3] == ':' || t[3] == 0;
}

void Safety::checkInSent() {
  _st.checkInFired = 1;
  save();
}

void Safety::activity() {
  if (!_st.checkInFired) return;   // nothing to write at each key
  _st.checkInFired = 0;
  save();
}

static void position(bool hasPos, double lat, double lon, char* out, size_t n) {
  if (hasPos) snprintf(out, n, "%.5f,%.5f", lat, lon);
  else snprintf(out, n, "%s", tr("position unknown", "position inconnue"));
}

size_t Safety::sosText(const char* name, int count, bool hasPos, double lat, double lon, int battery, char* out,
                       size_t n) {
  char pos[40], bat[16] = "";
  position(hasPos, lat, lon, pos, sizeof(pos));
  if (battery >= 0) snprintf(bat, sizeof(bat), " bat %d%%", battery);
  char text[MSG_TEXT_MAX + 1];
  snprintf(text, sizeof(text), tr("SOS from %s #%d: %s%s. Please help or relay.", "SOS de %s n°%d : %s%s. Aide ou relaie."),
           name && *name ? name : "?", count, pos, bat);
  utf8Copy(out, n < sizeof(text) ? n : sizeof(text), text);
  return strlen(out);
}

size_t Safety::checkInText(const char* name, int hours, bool hasPos, double lat, double lon, int battery, char* out,
                           size_t n) {
  char pos[40], bat[16] = "";
  position(hasPos, lat, lon, pos, sizeof(pos));
  if (battery >= 0) snprintf(bat, sizeof(bat), " bat %d%%", battery);
  char text[MSG_TEXT_MAX + 1];
  snprintf(text, sizeof(text),
           tr("Check-in: no key pressed on %s's Cardputer for %d h. Last position %s%s.",
              "Veille : aucune touche sur le Cardputer de %s depuis %d h. Dernière position %s%s."),
           name && *name ? name : "?", hours, pos, bat);
  utf8Copy(out, n < sizeof(text) ? n : sizeof(text), text);
  return strlen(out);
}
