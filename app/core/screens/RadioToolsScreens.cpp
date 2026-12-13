#include "RadioToolsScreens.h"
#include "../drivers/PacketLog.h"
#include "../drivers/TraceRoute.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace theme;

RangeTestScreen& rangeTestScreen() {
  static RangeTestScreen s;
  return s;
}

SignalScreen& signalScreen() {
  static SignalScreen s;
  return s;
}

static uint16_t snrColor(float snr) { return snr >= 5 ? COLOR_OK : snr >= -5 ? FG : snr >= -10 ? COLOR_WARN : COLOR_BAD; }

// ---------------------------------------------------------------- range test

void RangeTestScreen::show(const ConvKey& node, const char* name, bool person) {
  _node = node;
  _person = person;
  utf8Copy(_name, sizeof(_name), name);
}

bool RangeTestScreen::onKey(App& app, const KeyEvent& e) {
  const bool mine = !memcmp(app.rangeNode().id, _node.id, 6);
  if (e.code == KeyCode::Enter) {
    if (app.range().active() && mine) {
      app.stopRange();
      char t[48];
      snprintf(t, sizeof(t), tr("%u probes, %u answered", "%u sondes, %u réponses"), (unsigned)app.range().sent(),
               (unsigned)app.range().answered());
      app.notify(tr("Range test stopped", "Test de portée arrêté"), t, 3000);
    } else {
      char msg[64];
      const bool ok = app.startRange(_node, _name, _interval, msg, sizeof(msg), _person);
      app.notify(ok ? tr("Range test started", "Test de portée lancé") : tr("Cannot start", "Impossible"), msg, 3000);
    }
    return true;
  }
  if (e.code == KeyCode::Left || e.code == KeyCode::Right) {
    static const uint8_t STEPS[] = {10, 30, 60};
    int i = _interval == 10 ? 0 : _interval == 30 ? 1 : 2;
    i = (i + (e.code == KeyCode::Right ? 1 : 2)) % 3;
    _interval = STEPS[i];
    return true;
  }
  return false;
}

bool RangeTestScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 500) { _lastRefresh = app.now(); return true; }
  return false;
}

void RangeTestScreen::draw(App& app, lgfx::LovyanGFX& g) {
  const RangeTest& r = app.range();
  const bool mine = !memcmp(app.rangeNode().id, _node.id, 6);
  const bool on = r.active() && mine;
  char v[48];
  int row = 0;
  auto line = [&](const char* label, const char* value, uint16_t color) {
    drawListRow(g, CONTENT_Y + 1 + row * LINE_H, label, value, false, color, true);
    row++;
  };
  line(_person ? tr("Contact", "Contact") : tr("Repeater", "Relais"), _name, ACCENT);
  snprintf(v, sizeof(v), "%s%s", on ? tr("running", "en cours") : tr("stopped", "arrêté"),
           on && r.waiting() ? tr(", probing...", ", sonde...") : "");
  line(tr("Status", "État"), v, on ? COLOR_OK : DIM);
  snprintf(v, sizeof(v), "< %u s >", (unsigned)(on ? r.intervalS() : _interval));
  line(tr("Every", "Toutes les"), v, FG);
  if (!mine || !r.sent()) {
    line("", "", FG);
    drawWrapped(g, _person ? tr("Walk away: each probe asks its telemetry (it must allow you) and says how well you hear "
                                "the answer, with your positions, in a CSV file on the SD card.",
                                "Éloigne-toi : chaque sonde demande sa télémétrie (il doit te l'autoriser) et dit comment "
                                "tu entends la réponse, avec vos positions, dans un CSV de la carte SD.")
                       : tr("Walk away from the repeater: each probe says how well it hears you and you hear it, with your "
                            "position, in a CSV file on the SD card.",
                            "Éloigne-toi du relais : chaque sonde dit comment il t'entend et comment tu l'entends, avec ta "
                            "position, dans un fichier CSV de la carte SD."),
                4, CONTENT_Y + 3 + row * LINE_H, SCREEN_W - 8, DIM, LIST_VISIBLE_ROWS - row);
    return;
  }
  snprintf(v, sizeof(v), "%u / %u (%u %%)", (unsigned)r.answered(), (unsigned)r.sent(),
           (unsigned)(r.sent() ? 100 * r.answered() / r.sent() : 0));
  line(tr("Answered", "Réponses"), v, FG);
  if (r.lastOk()) {
    if (isnan(r.lastUp())) snprintf(v, sizeof(v), "%s", tr("- (not measured)", "- (non mesuré)"));
    else snprintf(v, sizeof(v), "%+.1f dB %s", r.lastUp(), traceroute::quality(r.lastUp()));
    line(tr("It hears me", "Il m'entend"), v, isnan(r.lastUp()) ? DIM : snrColor(r.lastUp()));
    snprintf(v, sizeof(v), "%+.1f dB %s", r.lastDown(), traceroute::quality(r.lastDown()));
    line(tr("I hear it", "Je l'entends"), v, snrColor(r.lastDown()));
  } else {
    line(tr("Last probe", "Dernière sonde"), tr("no answer", "sans réponse"), COLOR_WARN);
  }
  if (app.rangeDistance() >= 0) {
    const double d = app.rangeDistance();
    if (d < 1000) snprintf(v, sizeof(v), "%.0f m", d);
    else snprintf(v, sizeof(v), "%.2f km", d / 1000);
  } else {
    snprintf(v, sizeof(v), "%s", tr("? (position)", "? (position)"));
  }
  line("Distance", v, FG);
  line(tr("Log", "Journal"), app.rangeLogged() ? tr("SD card", "carte SD") : tr("none (no SD)", "aucun (pas de SD)"), DIM);
}

// ---------------------------------------------------------------- signal finder

void SignalScreen::show(const ConvKey& node, const char* name) {
  if (memcmp(node.id, _node.id, 6)) _h.reset();   // another node: a fresh history
  _node = node;
  utf8Copy(_name, sizeof(_name), name);
}

void SignalScreen::onEnter(App& app) {
  _seenSeq = app.services().mesh->packetLog().total();   // only what comes from now on
  _probing = false;
}

void SignalScreen::collect(App& app) {
  MeshService& mesh = *app.services().mesh;
  const PacketLog& log = mesh.packetLog();
  const uint32_t total = log.total();
  if (total - _seenSeq > (uint32_t)log.count()) _seenSeq = total - (uint32_t)log.count();
  for (int i = (int)(total - _seenSeq) - 1; i >= 0; i--) {   // oldest new one first
    const PacketRecord* r = log.recent(i);
    if (r && SignalHistory::fromNode(*r, _node.id, 3)) _h.add(app.now(), r->rssi, r->snrX4 / 4.0f);
  }
  _seenSeq = total;
  // A probe's answer: how we heard it
  const traceroute::Request* q = mesh.traceRequest();
  if (_probing && q && !memcmp(q->key(), _node.id, 6) && q->state() != traceroute::Request::State::Waiting) {
    _probing = false;
    if (q->state() == traceroute::Request::State::Answered && q->result().count >= 2) {
      _h.add(app.now(), (int)mesh.radioStats().lastRssi, q->result().link[1].snr);
    } else {
      app.notify(_name, tr("No answer to the probe", "Pas de réponse à la sonde"), 2000);
    }
  }
}

bool SignalScreen::onKey(App& app, const KeyEvent& e) {
  if (e.is('p')) {
    if (app.services().mesh->probeRepeater(_node)) _probing = true;
    else app.notify(_name, tr("Cannot probe now", "Sonde impossible"), 2000);
    return true;
  }
  if (e.is('b')) {
    _beep = !_beep;
    app.notify(tr("Beep", "Bip"), _beep ? tr("on", "oui") : tr("off", "non"), 1200);
    return true;
  }
  return false;
}

bool SignalScreen::tick(App& app) {
  collect(app);
  const uint32_t now = app.now();
  if (_beep && _h.recent(now)) {
    const uint32_t period = SignalHistory::beepPeriodMs(_h.lastRssi());
    if (period && now - _lastBeep >= period) {
      _lastBeep = now;
      app.services().sys->beep(SignalHistory::beepHz(_h.lastRssi()), 30);
    }
  }
  if (now - _lastRefresh >= 250) { _lastRefresh = now; return true; }
  return false;
}

void SignalScreen::draw(App& app, lgfx::LovyanGFX& g) {
  const uint32_t now = app.now();
  drawListRow(g, CONTENT_Y + 1, tr("Repeater", "Relais"), _name, false, ACCENT, true);
  char v[48];
  const int y0 = CONTENT_Y + LINE_H + 4;
  if (!_h.count()) {
    drawWrapped(g, tr("Waiting for a packet from it. P sends a probe it answers.", "En attente d'un paquet de lui. P envoie une sonde à laquelle il répond."),
                4, y0, SCREEN_W - 8, DIM, 3);
    return;
  }
  // Big number and gauge: -120 dBm (empty) to -40 dBm (full)
  const int rssi = _h.lastRssi();
  const bool fresh = _h.recent(now);
  g.setFont(&fontBold);
  g.setTextDatum(lgfx::top_left);
  g.setTextColor(fresh ? snrColor(_h.lastSnr()) : DIM);
  snprintf(v, sizeof(v), "%d dBm", rssi);
  g.drawString(v, 4, y0);
  g.setFont(&fontText);
  g.setTextColor(FG);
  char ago[12];
  formatAgo((now - _h.lastMs()) / 1000, ago, sizeof(ago));
  snprintf(v, sizeof(v), "SNR %+.1f dB  %s", _h.lastSnr(), ago);
  g.setTextDatum(lgfx::top_right);
  g.drawString(v, SCREEN_W - 4, y0 + 2);
  g.setTextDatum(lgfx::top_left);
  const int gx = 4, gy = y0 + 20, gw = SCREEN_W - 8, gh = 12;
  auto toX = [&](int r) { int c = r < -120 ? -120 : r > -40 ? -40 : r; return gx + (c + 120) * gw / 80; };
  g.drawRect(gx, gy, gw, gh, DIM);
  g.fillRect(gx + 1, gy + 1, toX(rssi) - gx - 1, gh - 2, fresh ? snrColor(_h.lastSnr()) : DIM);
  const int peak = _h.peakRssi(now);
  if (peak != SignalHistory::NONE) g.fillRect(toX(peak) - 1, gy - 2, 2, gh + 4, ACCENT);
  // The last minute, newest on the right
  const int by = gy + gh + 6, bh = CONTENT_Y + CONTENT_H - by - 2, bw = gw / SignalHistory::SLOTS;
  for (int a = 0; a < SignalHistory::SLOTS; a++) {
    const int s = _h.slot(now, a);
    if (s == SignalHistory::NONE) continue;
    const int h = (s < -120 ? 0 : s > -40 ? 80 : s + 120) * bh / 80;
    g.fillRect(gx + (SignalHistory::SLOTS - 1 - a) * bw, by + bh - h, bw > 1 ? bw - 1 : 1, h > 0 ? h : 1, FG);
  }
}
