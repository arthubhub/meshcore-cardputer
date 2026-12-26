#include "App.h"
#include "Emoji.h"
#include "KeyLayouts.h"
#include "drivers/Safety.h"
#include "drivers/MotionDetector.h"
#include "drivers/Exporter.h"
#include "drivers/SoakGuard.h"
#include "drivers/NodeLookup.h"
#include "drivers/Telemetry.h"
#include <math.h>
#include "Geo.h"
#include "drivers/TraceRoute.h"
#include "hal/Storage.h"
#include "drivers/TimeZone.h"
#include "screens/ShortcutsScreen.h"
#include "Widgets.h"
#include "Log.h"
#include <string.h>
#include <stdlib.h>
#include "drivers/NotifyPolicy.h"
#include "drivers/Mentions.h"
#include <stdio.h>

using namespace theme;

void App::loadThemes() {
  _themes.clearCustom();
  ThemeSource* src = _svc.themes;
  const int n = src ? src->count() : 0;
  if (!n) {
    _themeWanted[0] = 0;
    return;
  }
  char* text = (char*)malloc(2048);           // one theme file at a time, only while loading (boot)
  if (!text) {
    CORE_LOGE("THEME", "no memory to read the theme files");
    return;
  }
  for (int i = 0; i < n; i++) {
    char name[Palette::NAME_LEN + 1], err[80];
    int warnings = 0;
    if (!src->read(i, name, sizeof(name), text, 2048)) {
      CORE_LOGW("THEME", "theme file %d (%s) cannot be read", i, name);
      continue;
    }
    if (!_themes.add(text, name, err, sizeof(err), warnings)) {
      CORE_LOGW("THEME", "theme '%s' not loaded: %s", name, err);
      continue;
    }
    const Palette& p = _themes.at(_themes.count() - 1);
    if (warnings) CORE_LOGW("THEME", "theme '%s': %d line(s) ignored, first: %s", p.name, warnings, err);
    const char* weak[4];
    const int w = p.weakPairs(weak, 4);
    if (w) CORE_LOGW("THEME", "theme '%s': hard to read: %s%s", p.name, weak[0], w > 1 ? " and more" : "");
    CORE_LOGI("THEME", "theme '%s' loaded from the card", p.name);
  }
  free(text);
  _themeWanted[0] = 0;                        // applied again at the next loop
}

void App::begin(Screen* root) {
  installEmojiRenderer(_g);
  i18n::set(_svc.settings->get().language);
  loadThemes();
  applyTheme();
  _depth = 0;
  push(root);
}

void App::push(Screen* s) {
  if (!s || _depth >= MAX_DEPTH) return;
  _stack[_depth++] = s;
  s->onEnter(*this);
  _dirty = true;
}

void App::pop() {
  if (_depth <= 1) return;  // never pop the root screen
  _depth--;
  top()->onResume(*this);
  _dirty = true;
}

namespace {
ShortcutsScreen g_shortcuts;   // UX-2, one for the whole UI
}

namespace {
// Appends to a file of the SD card through a small buffer (one write per 1 KB, not per line)
struct SdAppender {
  Storage* st;
  const char* path;
  uint32_t off = 0;
  char buf[1024];
  size_t len = 0;
  bool ok = true;
  SdAppender(Storage* s, const char* p) : st(s), path(p) { st->remove(path); }
  void add(const char* s, size_t n) {
    if (len + n > sizeof(buf)) flush();
    if (n > sizeof(buf)) { ok = ok && st->write(path, off, s, (uint32_t)n); off += (uint32_t)n; return; }
    memcpy(buf + len, s, n);
    len += n;
  }
  void add(const char* s) { add(s, strlen(s)); }
  bool flush() {
    if (len) { ok = ok && st->write(path, off, buf, (uint32_t)len); off += (uint32_t)len; len = 0; }
    return ok;
  }
};
const char* stateWord(uint8_t s) {
  switch (s) {
    case MSG_DELIVERED: return "delivered";
    case MSG_FAILED: return "failed";
    case MSG_WAITING: return "waiting";
    case MSG_SENT_FLOOD: case MSG_SENT_DIRECT: case MSG_PENDING: return "sent";
    default: return "";
  }
}
}  // namespace

bool App::exportToSd(char* msg, size_t n) {
  if (soak::refuse("export")) { snprintf(msg, n, "%s", tr("Blocked (test)", "Bloqué (test)")); return false; }
  Storage* sd = _svc.sdFiles;
  if (!sd || !sd->makeDir("/export") || !sd->makeDir("/export/messages")) {
    snprintf(msg, n, "%s", tr("No SD card", "Pas de carte SD"));
    return false;
  }
  MeshService& mesh = *_svc.mesh;
  // Contacts
  SdAppender csv(sd, "/export/contacts.csv");
  csv.add(exporter::CONTACTS_HEADER);
  ContactView c;
  int contacts = 0;
  for (int i = 0, all = mesh.contactCount(); i < all; i++) {
    if (!mesh.contactAt(i, c)) continue;
    char name[100], key[65], heard[24] = "", lat[16] = "", lon[16] = "", line[300];
    exporter::csvField(c.name, name, sizeof(name));
    for (int k = 0; k < 32; k++) snprintf(key + 2 * k, 3, "%02x", c.pubKey[k]);
    if (c.lastHeard) gpx::isoTime(c.lastHeard, heard, sizeof(heard));
    if (c.hasPos) { snprintf(lat, sizeof(lat), "%.5f", c.latE6 / 1e6); snprintf(lon, sizeof(lon), "%.5f", c.lonE6 / 1e6); }
    const char* type = c.type == CONTACT_REPEATER ? "repeater" : c.type == CONTACT_ROOM ? "room" : c.type == CONTACT_SENSOR ? "sensor" : "person";
    snprintf(line, sizeof(line), "%s,%s,%s,%d,%d,%s,%s,%s\r\n", name, type, key, c.favourite ? 1 : 0, c.hops, heard, lat, lon);
    csv.add(line);
    contacts++;
  }
  bool ok = csv.flush();
  // Conversations, oldest message first
  MessageStore& st = mesh.messages();
  const int tz = _svc.settings->get().utcOffsetMinutes;
  int convs = 0;
  for (int i = 0; i < st.count() && ok; i++) {
    const ConvMeta* m = st.at(i);
    if (!m) continue;
    const ConvKey key = m->key;
    char convName[32], suffix[8], file[64], path[96];
    snprintf(convName, sizeof(convName), "%s", m->name);
    snprintf(suffix, sizeof(suffix), "%02x%02x%02x", key.id[0], key.id[1], key.id[2]);
    exporter::fileName(convName, suffix, file, sizeof(file));
    snprintf(path, sizeof(path), "/export/messages/%s.txt", file);
    SdAppender out(sd, path);
    char head[64];
    snprintf(head, sizeof(head), "# %s\r\n", convName);
    out.add(head);
    StoredMsg msgs[6];
    for (uint32_t remaining = st.total(key); remaining && out.ok;) {
      const int take = remaining < 6 ? (int)remaining : 6;
      const int got = st.loadRecent(key, msgs, take, (int)(remaining - take));
      if (got <= 0) break;
      for (int k = 0; k < got; k++) {
        const StoredMsg& sm = msgs[k];
        const char* who = sm.outgoing ? mesh.selfName() : (key.kind == ConvKey::CHANNEL ? sm.sender : convName);
        char line[MSG_TEXT_MAX + 120];
        const size_t len = exporter::messageLine(sm.ts, tz, sm.outgoing, who, sm.text[0] ? sm.text : tr("(erased)", "(effacé)"),
                                                 sm.outgoing ? stateWord(sm.state) : "", line, sizeof(line));
        out.add(line, len);
      }
      remaining -= (uint32_t)take;
    }
    ok = out.flush();
    convs++;
    _svc.sys->yield();   // the radio keeps being served between files
  }
  if (!ok) {
    snprintf(msg, n, "%s", tr("Write error (card full?)", "Erreur d'écriture (carte pleine ?)"));
    return false;
  }
  snprintf(msg, n, tr("%d contacts, %d conversations", "%d contacts, %d conversations"), contacts, convs);
  CORE_LOGI("EXPORT", "to /export: %d contacts, %d conversations", contacts, convs);
  return true;
}

bool App::startRange(const ConvKey& node, const char* name, uint8_t intervalS, char* msg, size_t n, bool person) {
  if (soak::refuse("range test")) { snprintf(msg, n, "%s", tr("Blocked (test)", "Bloqué (test)")); return false; }
  _rangeNode = node;
  _rangePerson = person;
  utf8Copy(_rangeName, sizeof(_rangeName), name && *name ? name : "?");
  _rangePath[0] = 0;
  _rangeOff = 0;
  Storage* sd = _svc.sdFiles;
  if (sd && sd->makeDir("/rangetest")) {
    char iso[24], file[40];
    gpx::isoTime(_svc.sys->status().unixTime, iso, sizeof(iso));
    exporter::fileName(_rangeName, nullptr, file, sizeof(file));
    snprintf(_rangePath, sizeof(_rangePath), "/rangetest/%.4s%.2s%.2s-%.2s%.2s_%s.csv", iso, iso + 5, iso + 8, iso + 11,
             iso + 14, file);
    sd->remove(_rangePath);
    if (sd->write(_rangePath, 0, RangeTest::CSV_HEADER, (uint32_t)strlen(RangeTest::CSV_HEADER))) _rangeOff = (uint32_t)strlen(RangeTest::CSV_HEADER);
    else _rangePath[0] = 0;
  }
  _range.start(now(), intervalS);
  _coverage.clear();
  if (_rangePath[0]) snprintf(msg, n, "%s", _rangePath + 1);
  else snprintf(msg, n, "%s", tr("not logged (no SD card)", "sans journal (pas de carte SD)"));
  CORE_LOGI("RANGE", "range test with %s every %u s, log %s", _rangeName, (unsigned)_range.intervalS(), _rangePath[0] ? _rangePath : "none");
  return true;
}

void App::stopRange() {
  if (!_range.active()) return;
  CORE_LOGI("RANGE", "stopped: %u probes, %u answered", (unsigned)_range.sent(), (unsigned)_range.answered());
  _range.stop();
}

// RADIO-3: one probe at a time; its answer (or its silence) makes a line of the log
void App::runRange() {
  if (!_range.active()) return;
  MeshService& mesh = *_svc.mesh;
  if (_range.waiting()) {
    bool ok = false, hasPeer = false;
    float up = NAN, down = 0;
    double peerLat = 0, peerLon = 0;
    if (_rangePerson) {   // a telemetry answer: how we heard it; its position when it shares it
      const telemetry::Request* q = mesh.telemetryRequest();
      if (!q || q->key() != _rangeNode) { _range.result(false, NAN, 0); return; }   // another request took over
      if (q->state() == telemetry::Request::State::Waiting) return;
      ok = q->state() == telemetry::Request::State::Answered;
      down = ok ? q->rxSnr() : 0;
      telemetry::Reading r[8];
      const int nr = ok ? telemetry::decode(q->data(), q->size(), r, 8) : 0;
      for (int i = 0; i < nr; i++) {
        if (r[i].type == telemetry::GPS) { hasPeer = true; peerLat = r[i].v[0]; peerLon = r[i].v[1]; }
      }
      ContactView cv;
      if (!hasPeer && mesh.findContact(_rangeNode, cv) && cv.hasPos) { hasPeer = true; peerLat = cv.latE6 / 1e6; peerLon = cv.lonE6 / 1e6; }
    } else {
      const traceroute::Request* q = mesh.traceRequest();
      if (!q || memcmp(q->key(), _rangeNode.id, 6)) { _range.result(false, 0, 0); return; }   // another trace took over
      if (q->state() == traceroute::Request::State::Waiting) return;
      ok = q->state() == traceroute::Request::State::Answered && q->result().count >= 2;
      up = ok ? q->result().link[0].snr : 0;
      down = ok ? q->result().link[1].snr : 0;
      NodeMatch m;
      NodeLookup lookup(mesh);   // the archive, or the contacts when there is none
      if (lookup.find(_rangeNode.id, 6, NodeLookup::Kind::Relay, &m, 1) > 0 && m.hasPos) {
        hasPeer = true;
        peerLat = m.latE6 / 1e6;
        peerLon = m.lonE6 / 1e6;
      }
    }
    _range.result(ok, up, down);
    const DeviceStatus st = _svc.sys->status();
    if (st.hasPosition) _coverage.add(st.lat, st.lon, ok, isnan(up) || down < up ? down : up);   // the weaker direction
    _rangeDist = st.hasPosition && hasPeer ? geo::distanceM(st.lat, st.lon, peerLat, peerLon) : -1;
    if (_rangePath[0] && _svc.sdFiles) {
      char line[160];
      const size_t len = RangeTest::csvLine(st.unixTime, st.hasPosition, st.lat, st.lon, _rangeDist, ok, up, down, line, sizeof(line));
      if (_svc.sdFiles->write(_rangePath, _rangeOff, line, (uint32_t)len)) _rangeOff += (uint32_t)len;
    }
    _dirty = true;
    return;
  }
  if (_range.due(now())) {
    _range.probing(now());
    if (!(_rangePerson ? mesh.requestTelemetry(_rangeNode) : mesh.probeRepeater(_rangeNode))) _range.result(false, 0, 0);
  }
}

bool App::startTrack(char* msg, size_t n) {
  if (soak::refuse("track")) { snprintf(msg, n, "%s", tr("Blocked (test)", "Bloqué (test)")); return false; }
  Storage* sd = _svc.sdFiles;
  if (!sd || !sd->makeDir("/tracks")) {
    snprintf(msg, n, "%s", tr("No SD card", "Pas de carte SD"));
    return false;
  }
  const uint32_t t = _svc.sys->status().unixTime;
  char iso[24], path[48], name[48];
  gpx::isoTime(t, iso, sizeof(iso));   // 2026-12-11T08:45:00Z -> /tracks/20261211-0845.gpx
  snprintf(path, sizeof(path), "/tracks/%.4s%.2s%.2s-%.2s%.2s.gpx", iso, iso + 5, iso + 8, iso + 11, iso + 14);
  snprintf(name, sizeof(name), "%s %.10s %.5s", _svc.mesh->selfName(), iso, iso + 11);
  if (!_gpx.begin(sd, path, name)) {
    snprintf(msg, n, "%s", tr("Cannot write to the SD card", "Écriture impossible sur la SD"));
    return false;
  }
  _track.start();
  _trail.clear();
  snprintf(msg, n, "%s", path + 1);
  CORE_LOGI("TRACK", "recording to %s", path);
  return true;
}

void App::stopTrack() {
  if (!_track.active()) return;
  CORE_LOGI("TRACK", "stopped: %u points, %.0f m in %s", (unsigned)_track.points(), _track.distanceM(), _gpx.path());
  _track.stop();
  _gpx.close();
}

// MAP-1: a point when it moved enough (TrackRecorder), screen on or off
void App::runTrack() {
  if (!_track.active() || now() - _lastTrackMs < 1000) return;
  _lastTrackMs = now();
  const GpsState& g = _svc.gps->state();
  if (!g.valid || !_track.due(g.lat, g.lon, now())) return;
  const uint32_t t = g.utcUnix ? g.utcUnix : _svc.sys->status().unixTime;
  if (_gpx.add(g.lat, g.lon, g.fixType == 3, g.altM, t)) {   // an altitude only with a 3D fix
    _track.added(g.lat, g.lon, now());
    _trail.add(g.lat, g.lon);
  } else {   // the card went away: stop, the file stays valid up to its last point
    notify(tr("Track stopped", "Trace arrêtée"), tr("SD card missing or full", "Carte SD absente ou pleine"), 4000);
    CORE_LOGW("TRACK", "write failed: stopped after %u points", (unsigned)_track.points());
    _track.stop();
    _gpx.close();
  }
}

bool App::motion(uint8_t event) {
  const uint8_t mode = _svc.settings->get().motion;
  switch ((MotionDetector::Event)event) {
    case MotionDetector::Event::Lift:
    case MotionDetector::Event::Shake:
      if (mode < 1) return false;
      noteActivity();   // picked up: alive, for the check-in too
      CORE_LOGI("MOTION", "%s: wake the screen", event == (uint8_t)MotionDetector::Event::Lift ? "picked up" : "shaken");
      return true;
    case MotionDetector::Event::FaceDown:
      if (mode < 2) return false;
      _svc.sys->setQuiet(true);
      CORE_LOGI("MOTION", "face down: quiet");
      return false;
    case MotionDetector::Event::FaceUp:
      if (_svc.sys->quiet()) CORE_LOGI("MOTION", "face up: sounds back");
      _svc.sys->setQuiet(false);
      return mode >= 1;
    default:
      return false;
  }
}

void App::noteActivity() {
  _lastKeyMs = now();
  if (_svc.safety) _svc.safety->activity();
}

// SOS beacon (SECURITY-5) and check-in (SECURITY-6): the messages leave from here, screen on or off
bool App::runSafety() {
  Safety* sf = _svc.safety;
  if (!sf) return false;
  const bool sos = sf->sosDue(now());
  const bool check = !sos && sf->checkInDue(now(), _lastKeyMs);
  // "Are you OK?": in the grace time before the check-in, a banner and beeps every 30 s; any key re-arms it
  if (!sos && !check && sf->checkInAsking(now(), _lastKeyMs)) {
    if (now() - _lastAskMs >= 30000) {
      _lastAskMs = now();
      _svc.sys->beep(2200, 250);
      _svc.sys->beep(2200, 250);
      notify(tr("Are you OK?", "Tout va bien ?"), tr("Press a key, or a message goes out", "Appuie sur une touche, sinon alerte"), 10000);
      _wake = true;
      return true;
    }
    return false;
  }
  if (!sos && !check) return false;
  const DeviceStatus st = _svc.sys->status();
  char text[MSG_TEXT_MAX + 1];
  if (sos) Safety::sosText(_svc.mesh->selfName(), sf->sosCount() + 1, st.hasPosition, st.lat, st.lon, st.batteryPercent, text, sizeof(text));
  else Safety::checkInText(_svc.mesh->selfName(), sf->config().checkInHours, st.hasPosition, st.lat, st.lon, st.batteryPercent, text, sizeof(text));
  // To the favourites (people, up to 4) and, for the SOS, its channel
  int sent = 0, tried = 0;
  if (!sos || sf->config().sosToFavourites) {
    ContactView c;
    for (int i = 0, n = _svc.mesh->contactCount(); i < n && tried < 4; i++) {
      if (!_svc.mesh->contactAt(i, c) || !c.favourite || c.type != CONTACT_CHAT) continue;
      tried++;
      sent += _svc.mesh->sendText(c.key, text);
    }
  }
  if (sos && sf->config().sosChannel.valid()) {
    tried++;
    sent += _svc.mesh->sendText(sf->config().sosChannel, text);
  }
  if (sos) {
    sf->sosSent(now());   // counted even when nothing could go: the next one comes at its time
    for (int i = 0; i < 3; i++) _svc.sys->beep(2600, 180);
    char t[48];
    snprintf(t, sizeof(t), tr("SOS #%u sent", "SOS n°%u envoyé"), (unsigned)sf->sosCount());
    notify(t, sent ? tr("Again until stopped", "Répété jusqu'à l'arrêt")
                   : tr("Nobody to send to: add favourites", "Personne à qui l'envoyer : ajoute des favoris"), 4000);
  } else {
    sf->checkInSent();
    notify(tr("Check-in sent", "Message de veille envoyé"), tr("No key pressed for a long time", "Aucune touche depuis longtemps"), 4000);
  }
  _wake = true;
  CORE_LOGI("SAFE", "%s sent to %d of %d target(s)", sos ? "SOS" : "check-in", sent, tried);
  return true;
}

void App::handleKey(const KeyEvent& raw) {
  Screen* s = top();
  if (!s) return;
  noteActivity();
  if (bannerVisible()) _bannerUntil = 0;   // any key dismisses the notification
  if (_morse.active()) {                   // any key stops the Morse, and does only that
    _morse.stop();
    _dirty = true;
    return;
  }
  KeyEvent e = s->wantsText() ? raw : toNavigation(raw);
  // The tour (UX-18) sees the key first: a card to read keeps it
  if (_tutorial.active()) {
    _dirty = true;
    if (_tutorial.before(raw, e) == Tutorial::Result::KEEP) {
      if (!_tutorial.active() && _tutorial.step() < Tutorial::count() - 1)
        notify(tr("Tour closed", "Visite fermée"), tr("Settings > Tour shows it again", "Réglages > Visite la relance"), 2500);
      return;
    }
  }
  // Fn+H on any screen: its keys
  if (raw.code == KeyCode::Char && (raw.mods & MOD_FN) && (raw.ch == 'h' || raw.ch == 'H') && s != &g_shortcuts) {
    g_shortcuts.show(s);
    push(&g_shortcuts);
    _tutorial.after(raw, e);
    return;
  }
  // Layout switching is a text-entry action shared by every wantsText() screen. Ctrl+Space only cycles
  // the layouts enabled in Settings; with one enabled it is consumed without inserting a space.
  if (s->wantsText() && raw.code == KeyCode::Char && raw.ch == ' ' && (raw.mods & MOD_CTRL)) {
    UiSettings st = _svc.settings->get();
    const uint8_t mask = keyLayoutEnabledMask(st.keyLayoutMask);
    const size_t current = keyLayoutCurrent(st.keyLayout, mask);
    const size_t next = keyLayoutNext(current, mask);
    if (next != current) {
      st.keyLayout = (uint8_t)next;
      st.keyLayoutMask = mask;
      _svc.settings->save(st);
    }
    _tutorial.after(raw, e);
    _dirty = true;
    return;
  }
  // Translate once here, after App has decided text-vs-navigation and before any wantsText() screen sees
  // the key. Alt/Fn/Ctrl chords stay physical (accent composition, arrows, shortcuts); plain and Shift
  // keys come from the active layout as UTF-8. An unmapped key (digits, punctuation without a letter in
  // the layout) keeps its ASCII KeyEvent::ch.
  if (s->wantsText() && raw.code == KeyCode::Char && !(raw.mods & (MOD_CTRL | MOD_ALT | MOD_FN))) {
    const UiSettings& st = _svc.settings->get();
    const size_t active = keyLayoutCurrent(st.keyLayout, st.keyLayoutMask);
    if (const char* text = keyLayoutForKey(active, raw.ch)) {
      e.text = text;
      e.ch = 0;
    }
  }
  bool used = s->onKey(*this, e);
  if (!used && e.code == KeyCode::Esc) pop();
  _tutorial.after(raw, e);
  _dirty = true;
}

void App::notify(const char* title, const char* text, uint32_t ms) {
  utf8Copy(_bannerTitle, sizeof(_bannerTitle), title ? title : "");
  char shown[MSG_WRAP_BUF];
  MentionText::toDisplay(text ? text : "", shown, sizeof(shown), nullptr, 0);   // "@[name]" -> "@name"
  utf8Copy(_bannerText, sizeof(_bannerText), shown);
  _bannerUntil = now() + ms;
  if (!_bannerUntil) _bannerUntil = 1;
  _dirty = true;
}

bool App::pollEvents() {
  const bool safety = runSafety();
  runTrack();
  runRange();
  if (now() - _lastBatteryMs >= 10000) {   // POWER-4: a reading every 10 s, screen on or off
    _lastBatteryMs = now();
    _battery.sample(now(), _svc.sys->batteryMilliVolts(), _svc.sys->status().charging);
  }
  uint16_t toneMs;
  if (_morse.poll(now(), toneMs)) _svc.sys->beep(700, toneMs);
  // MAP-3: share the position while moving (once every few seconds is enough to look)
  if (now() - _lastAutoCheck >= 5000) {
    _lastAutoCheck = now();
    const uint8_t every = _svc.settings->get().autoAdvertMin;
    const DeviceStatus st = _svc.sys->status();
    if (_autoAdvert.due(every, st.gpsFix && st.hasPosition, st.lat, st.lon, now()) && _svc.mesh->sendAdvert(true, true)) {
      _autoAdvert.sent(st.lat, st.lon, now());
      CORE_LOGI("MAP", "automatic advert with position (every %u min while moving)", (unsigned)every);
    }
  }
  MeshEvent ev;
  bool any = false;
  int guard = 8;   // bounded work per loop
  const uint8_t mode = _svc.settings->get().wakeOn;
  while (guard-- && _svc.mesh->pollEvent(ev)) {
    any = true;
    _dirty = true;
    const Notice n = NotifyPolicy::decide(ev, mode);
    if (n.wake && !_svc.sys->quiet()) _wake = true;   // face down: the screen stays off (an SOS still wakes it)
    // An SOS received (SECURITY-5): an alarm, and the screen wakes even in silent mode
    const bool sosIn = (ev.type == MeshEvent::MESSAGE || ev.type == MeshEvent::MENTION) && Safety::isSos(ev.text);
    if (sosIn) {
      _wake = true;
      const bool wasQuiet = _svc.sys->quiet();   // an SOS sounds even face down
      _svc.sys->setQuiet(false);
      for (int i = 0; i < 6; i++) _svc.sys->beep(i % 2 ? 1700 : 2700, 220);
      _svc.sys->setQuiet(wasQuiet);
      char t[64];
      snprintf(t, sizeof(t), tr("SOS received: %s", "SOS reçu : %s"), ev.title);
      CORE_LOGW("SAFE", "SOS received from %s: %s", ev.title, ev.text);
      notify(t, ev.text, 20000);
      if (Screen* s = top()) s->onEvent(*this, ev);
      continue;
    }
    Screen* s = top();
    if (s && s->onEvent(*this, ev)) continue;
    switch (ev.type) {
      case MeshEvent::MESSAGE:
        notify(ev.title, ev.text);
        break;
      case MeshEvent::MENTION: {
        char t[64];
        snprintf(t, sizeof(t), tr("@ you, %s", "@ toi, %s"), ev.title);
        notify(t, ev.text, 4000);
        break;
      }
      case MeshEvent::FAILED: {
        char t[64];
        snprintf(t, sizeof(t), tr("Not delivered: %s", "Échec d'envoi : %s"), ev.title);
        notify(t, tr("No acknowledgement received", "Pas d'accusé de réception"), 3500);
        break;
      }
      case MeshEvent::WAITING: {
        char t[64];
        snprintf(t, sizeof(t), tr("Not delivered yet: %s", "Pas encore remis : %s"), ev.title);
        notify(t, tr("Sent again as soon as heard", "Renvoyé dès qu'on l'entend"), 3500);
        break;
      }
      case MeshEvent::AIRTIME:
        notify(tr("Transmit time is high", "Temps d'émission élevé"), ev.text, 5000);
        break;
      case MeshEvent::CONTACTS_NEAR_FULL:
        notify(tr("Contacts almost full", "Contacts presque pleins"), ev.text, 4000);
        break;
      case MeshEvent::CONTACTS_REPLACING:
        notify(tr("Contact list full", "Liste de contacts pleine"),
               tr("Oldest replaced, favourites kept", "Les plus anciens sont remplacés"), 5000);
        break;
      case MeshEvent::CONTACTS_BLOCKED:
        notify(tr("New contact refused", "Nouveau contact refusé"),
               tr("All are favourites: remove one", "Tous favoris : en retirer un"), 5000);
        break;
      case MeshEvent::RECORD: {                  // RADIO-18: silent, a banner only
        char t[64];
        snprintf(t, sizeof(t), tr("Distance record: %s", "Record de distance : %s"), ev.title);
        notify(t, ev.text, 4000);
        break;
      }
      case MeshEvent::CONTACT_NEW:
        notify(tr("New contact", "Nouveau contact"), ev.title, 2000);
        break;
      default:
        break;
    }
    if (n.sound) _svc.sys->playSound(n.soundKind);
  }
  return any || safety;
}

void App::chime(const MeshEvent& ev, SoundKind kind) {
  if (NotifyPolicy::soundOnScreen(ev, _svc.settings->get().wakeOn)) _svc.sys->playSound(kind);
}

void App::applyTheme() {
  const char* want = _svc.settings->get().theme;
  if (!strcmp(want, _themeWanted)) return;
  snprintf(_themeWanted, sizeof(_themeWanted), "%s", want);
  const Palette& p = _themes.find(want);
  theme::apply(p);
  if (strcmp(p.name, want) != 0) CORE_LOGW("THEME", "theme '%s' not found: %s instead", want, p.name);
  _dirty = true;
}

bool App::loop() {
  i18n::set(_svc.settings->get().language);   // follows the setting (cheap)
  applyTheme();                                // and the theme
  pollEvents();
  _wake = false;                               // the screen is on: nothing to wake
  if (_bannerUntil && !bannerVisible()) { _bannerUntil = 0; _dirty = true; }
  Screen* s = top();
  if (s && s->tick(*this)) _dirty = true;
  if (_dirty) {
    drawAll();
    return true;
  }
  // Status bar shows a clock: refresh it alone once per second (no content redraw:
  // the map would otherwise be re-read from the SD card every second).
  if (now() - _lastStatusDraw >= 1000) {
    _lastStatusDraw = now();
    _g.startWrite();
    drawStatusBar();
    _g.endWrite();
    return true;
  }
  return false;
}

void App::drawAll() {
  _dirty = false;
  _lastStatusDraw = now();
  _g.startWrite();
  _g.fillScreen(BG);
  if (Screen* s = top()) {
    _g.setClipRect(0, CONTENT_Y, SCREEN_W, CONTENT_H);
    s->draw(*this, _g);
    _g.clearClipRect();
  }
  if (_tutorial.active()) drawTutorialCard();
  if (bannerVisible()) drawBanner();
  drawStatusBar();
  drawHelpLine();
  _g.endWrite();
}

void App::startTutorial() {
  popToRoot();
  _tutorial.start();
  _dirty = true;
}

void App::drawTutorialCard() {
  // At the bottom of the content area, over the screen: the step and its two lines
  const int h = 2 * 11 + 8, y = CONTENT_Y + CONTENT_H - h - 1;
  _g.fillRoundRect(2, y, SCREEN_W - 4, h, 4, BAR_BG);
  _g.drawRoundRect(2, y, SCREEN_W - 4, h, 4, COLOR_WARN);
  _g.setFont(&fontSmall);
  _g.setTextDatum(lgfx::top_left);
  _g.setTextColor(FG);
  _g.drawString(_tutorial.line(0), 7, y + 4);
  _g.drawString(_tutorial.line(1), 7, y + 4 + 11);
  // The step on a tab above the card's corner (the lines use the whole width)
  char n[16];
  snprintf(n, sizeof(n), tr("tour %d/%d", "visite %d/%d"), _tutorial.step() + 1, Tutorial::count());
  const int tw = _g.textWidth(n) + 8;
  _g.fillRoundRect(SCREEN_W - 4 - tw, y - 10, tw, 12, 3, COLOR_WARN);
  _g.setTextColor(BG);
  _g.drawString(n, SCREEN_W - tw, y - 9);
}

void App::drawBanner() {
  const int y = CONTENT_Y + 2, h = 2 * LINE_H + 4;
  _g.fillRoundRect(4, y, SCREEN_W - 8, h, 4, BAR_BG);
  _g.drawRoundRect(4, y, SCREEN_W - 8, h, 4, ACCENT);
  char line[96];
  _g.setTextDatum(lgfx::top_left);
  _g.setFont(&fontBold);
  _g.setTextColor(ACCENT);
  fitText(_g, _bannerTitle, SCREEN_W - 20, line, sizeof(line));
  _g.drawString(line, 10, y + 2);
  _g.setFont(&fontText);
  _g.setTextColor(FG);
  fitText(_g, _bannerText, SCREEN_W - 20, line, sizeof(line));
  _g.drawString(line, 10, y + 2 + LINE_H);
}

void App::drawStatusBar() {
  DeviceStatus st = _svc.sys->status();
  _g.fillRect(0, 0, SCREEN_W, STATUS_H, BAR_BG);
  _g.setFont(&fontSmall);
  _g.setTextDatum(lgfx::top_left);

  // Left: local time (from GPS / phone), or --:--
  char buf[24];
  formatClock(st.unixTime, localOffsetMinutes(_svc.settings->get(), st.unixTime), buf, sizeof(buf));
  _g.setTextColor(FG);
  _g.drawString(buf, 2, 1);

  // Then the current screen title
  int titleX = 36;
  const UiSettings& stg = _svc.settings->get();
  const uint8_t layoutMask = keyLayoutEnabledMask(stg.keyLayoutMask);
  if (keyLayoutEnabledCount(layoutMask) > 1) {
    const size_t active = keyLayoutCurrent(stg.keyLayout, layoutMask);
    _g.setTextColor(DIM);
    _g.drawString(KEY_LAYOUTS[active].code, titleX, 1);
    titleX += _g.textWidth(KEY_LAYOUTS[active].code) + 4;
  }
  if (Screen* s = top()) {
    _g.setTextColor(ACCENT);
    _g.drawString(s->title(), titleX, 1);
  }

  // Right side, drawn right-to-left: battery, BLE, GPS, unread
  int x = SCREEN_W - 2;
  _g.setTextDatum(lgfx::top_right);

  if (st.batteryPercent >= 0) snprintf(buf, sizeof(buf), "%d%%%s", st.batteryPercent, st.charging ? "+" : "");
  else snprintf(buf, sizeof(buf), "?%%");
  _g.setTextColor(st.batteryPercent >= 0 && st.batteryPercent < 15 ? COLOR_BAD : FG);
  _g.drawString(buf, x, 1);
  x -= _g.textWidth(buf) + 6;

  if (st.bleEnabled) {
    _g.setTextColor(st.bleConnected ? ACCENT : DIM);
    _g.drawString("BLE", x, 1);
    x -= _g.textWidth("BLE") + 6;
  }

  if (st.gpsFix) snprintf(buf, sizeof(buf), "GPS%d", st.gpsSatellites);
  else snprintf(buf, sizeof(buf), "GPS-");
  _g.setTextColor(st.gpsFix ? COLOR_OK : DIM);
  _g.drawString(buf, x, 1);
  x -= _g.textWidth(buf) + 6;

  // Silent mode: a bell, crossed out when nothing wakes the screen, with "@" when only what is for me does
  const uint8_t wake = _svc.settings->get().wakeOn;
  if (wake == WAKE_NEVER || wake == WAKE_TO_ME) {
    const int bx = x - 7, by = 2;
    const uint16_t c = wake == WAKE_NEVER ? COLOR_WARN : DIM;
    _g.fillRoundRect(bx + 1, by, 5, 6, 2, c);   // the bell
    _g.drawFastHLine(bx, by + 6, 7, c);
    _g.fillRect(bx + 3, by + 7, 1, 1, c);       // its clapper
    if (wake == WAKE_NEVER) _g.drawLine(bx - 1, by + 8, bx + 7, by - 1, COLOR_BAD);
    x -= 10;
    if (wake == WAKE_TO_ME) {
      _g.setTextColor(DIM);
      _g.drawString("@", x, 1);
      x -= _g.textWidth("@") + 4;
    }
  }

  int unread = _svc.mesh->unreadCount();
  if (unread > 0) {
    snprintf(buf, sizeof(buf), "*%d", unread);
    _g.setTextColor(COLOR_WARN);
    _g.drawString(buf, x, 1);
    x -= _g.textWidth(buf) + 6;
  }
  if (_svc.safety && _svc.safety->sosActive()) {   // an SOS going on shows on every screen
    _g.setTextColor(COLOR_BAD);
    _g.drawString("SOS", x, 1);
    x -= _g.textWidth("SOS") + 6;
  }
  if (_track.active()) {   // MAP-1: recording
    _g.setTextColor(COLOR_WARN);
    _g.drawString("TRK", x, 1);
  }
  _g.setTextDatum(lgfx::top_left);
}

void App::drawHelpLine() {
  const int y = SCREEN_H - HELP_H;
  _g.fillRect(0, y, SCREEN_W, HELP_H, BAR_BG);
  if (Screen* s = top()) {
    _g.setFont(&fontSmall);
    _g.setTextColor(DIM);
    char line[96];
    fitText(_g, s->help(), SCREEN_W - 4, line, sizeof(line));
    _g.drawString(line, 2, y + 1);
  }
}
