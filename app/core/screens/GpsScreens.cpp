#include "GpsScreens.h"
#include "../drivers/MagneticModel.h"
#include "../drivers/SunTimes.h"
#include "../drivers/TimeZone.h"
#include "../Geo.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace theme;

// The number and its unit apart: the unit is written in the normal font (VALIDATION-4: doubled in bold, "m" became a
// solid block)
void formatDistance(double m, char* value, size_t n, const char** unit) {
  if (m < 1000) { snprintf(value, n, "%.0f", m); *unit = "m"; }
  else if (m < 10000) { snprintf(value, n, "%.2f", m / 1000); *unit = "km"; }
  else { snprintf(value, n, "%.1f", m / 1000); *unit = "km"; }
}

namespace {

void formatCoord(double v, bool lat, char* out, size_t n) {
  char hemi = lat ? (v >= 0 ? 'N' : 'S') : (v >= 0 ? 'E' : 'O');
  snprintf(out, n, "%.5f\xC2\xB0 %c", fabs(v), hemi);
}

}  // namespace

// =============================================================== GpsScreen

bool GpsScreen::onKey(App& app, const KeyEvent& e) {
  GpsService& gps = *app.services().gps;
  if (e.is('a')) {
    if (!gps.state().valid) {
      app.notify(tr("No position", "Pas de position"), tr("Wait for a GPS fix (outdoors)", "Attendre le fix GPS (en extérieur)"), 2500);
      return true;
    }
    bool ok = app.services().mesh->sendAdvert(true, true);
    app.notify(ok ? tr("Advert sent", "Annonce envoyée") : tr("Cannot advertise", "Annonce impossible"),
               ok ? tr("With your GPS position", "Avec ta position GPS") : tr("Radio unavailable", "Radio indisponible"), 2000);
    return true;
  }
  if (e.is('b')) {
    app.push(&_compass);
    return true;
  }
  if (e.is('t')) {   // MAP-1: record the track to the SD card, or stop
    if (app.track().active()) {
      char t[48];
      snprintf(t, sizeof(t), tr("%u points, %.2f km", "%u points, %.2f km"), (unsigned)app.track().points(),
               app.track().distanceM() / 1000);
      app.stopTrack();
      app.notify(tr("Track saved", "Trace enregistrée"), t, 3000);
    } else {
      char msg[48];
      const bool ok = app.startTrack(msg, sizeof(msg));
      app.notify(ok ? tr("Recording the track", "Enregistrement de la trace") : tr("Cannot record", "Enregistrement impossible"),
                 msg, 3000);
    }
    return true;
  }
  if (e.code == KeyCode::Up || e.code == KeyCode::Down) {
    const int maxTop = ROWS - LIST_VISIBLE_ROWS;
    _top += e.code == KeyCode::Down ? 1 : -1;
    if (_top < 0) _top = 0;
    if (_top > maxTop) _top = maxTop;
    return true;
  }
  if (e.is('r')) {
    if (_confirm.check(app, 0, tr("Cold-restart the GPS?", "Redémarrer le GPS à froid ?"))) {
      gps.coldRestart();
      app.notify(tr("GPS restarted", "GPS redémarré"), tr("A fix can take a few minutes", "Le fix peut prendre quelques minutes"), 2500);
    }
    return true;
  }
  return false;
}

bool GpsScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 1000) { _lastRefresh = app.now(); return true; }
  return false;
}

void GpsScreen::draw(App& app, lgfx::LovyanGFX& g) {
  GpsService& gps = *app.services().gps;
  const GpsState& s = gps.state();
  const int tz = localOffsetMinutes(app.services().settings->get(), s.utcUnix);
  char v[ROWS][40];
  const char* labels[ROWS] = {tr("Status", "État"), "Latitude", "Longitude", "Altitude", "HDOP", tr("Speed", "Vitesse"),
                              tr("GPS time", "Heure GPS"), tr("Last fix", "Dernier fix"), tr("Sunrise/set", "Lever/couch."),
                              tr("Magnetic N.", "Nord magn."), tr("Track", "Trace")};
  uint16_t stateColor = DIM;
  if (!gps.present()) {
    snprintf(v[0], 40, "%s", tr("no data from the module", "aucun signal du module"));
    stateColor = COLOR_BAD;
  } else if (s.valid) {
    snprintf(v[0], 40, "fix %s \xC2\xB7 %u sat.", s.fixType == 2 ? "2D" : "3D", s.sats);
    stateColor = COLOR_OK;
  } else {
    snprintf(v[0], 40, tr("searching... %u sat.", "recherche... %u sat."), s.sats);
    stateColor = COLOR_WARN;
  }
  bool pos = s.valid || s.fixMillis;
  if (pos) {
    formatCoord(s.lat, true, v[1], 40);
    formatCoord(s.lon, false, v[2], 40);
    snprintf(v[3], 40, "%.0f m", s.altM);
  } else {
    strcpy(v[1], "-");
    strcpy(v[2], "-");
    strcpy(v[3], "-");
  }
  const char* quality = s.hdop < 1.5f ? tr("excellent", "excellente") : s.hdop < 3 ? tr("good", "bonne")
                      : s.hdop < 6 ? tr("fair", "moyenne") : tr("poor", "faible");
  if (s.sats) snprintf(v[4], 40, "%.1f (%s)", s.hdop, quality);
  else strcpy(v[4], "-");
  if (s.valid && s.speedKmh >= 1.0f) {
    snprintf(v[5], 40, "%.1f km/h  %s %.0f\xC2\xB0", s.speedKmh, geo::compassLabel(s.courseDeg), s.courseDeg);
  } else if (s.valid) {
    snprintf(v[5], 40, "%s", tr("stationary", "à l'arrêt"));
  } else {
    strcpy(v[5], "-");
  }
  if (s.utcUnix) {
    uint32_t t = s.utcUnix + tz * 60;
    snprintf(v[6], 40, "%02u:%02u:%02u", (unsigned)(t / 3600 % 24), (unsigned)(t / 60 % 60), (unsigned)(t % 60));
  } else {
    strcpy(v[6], "-");
  }
  if (s.fixMillis) {
    char ago[12];
    formatAgo((app.now() - s.fixMillis) / 1000, ago, sizeof(ago));
    snprintf(v[7], 40, tr("%s ago", "il y a %s"), ago);
  } else if (gps.present()) {
    snprintf(v[7], 40, tr("never (%u sentences)", "jamais (%u trames)"), (unsigned)s.sentences);
  } else {
    snprintf(v[7], 40, "%s", tr("module silent", "module muet"));
  }
  // MAP-18: the day's sunrise and sunset, and how far a magnetic compass points from true north
  const DeviceStatus st = app.services().sys->status();
  const uint32_t now = st.unixTime;
  if (st.hasPosition && now > 1600000000u) {
    const SunDay d = SunTimes::forDay(st.lat, st.lon, now + tz * 60);   // the local day
    char rise[8], set[8];
    if (d.kind == SunDay::ALWAYS_UP) snprintf(v[8], 40, "%s", tr("midnight sun", "soleil de minuit"));
    else if (d.kind == SunDay::ALWAYS_DOWN) snprintf(v[8], 40, "%s", tr("polar night", "nuit polaire"));
    else {
      formatClock(d.sunrise, localOffsetMinutes(app.services().settings->get(), d.sunrise), rise, sizeof(rise));
      formatClock(d.sunset, localOffsetMinutes(app.services().settings->get(), d.sunset), set, sizeof(set));
      snprintf(v[8], 40, "%s - %s", rise, set);
    }
    const double decl = magnetic::declination(st.lat, st.lon, magnetic::decimalYear(now));
    snprintf(v[9], 40, "%.1f\xC2\xB0 %s%s", fabs(decl), decl >= 0 ? "E" : (i18n::french() ? "O" : "W"),
             magnetic::valid(magnetic::decimalYear(now)) ? "" : " (?)");
  } else {
    snprintf(v[8], 40, "%s", st.hasPosition ? tr("needs the time", "il faut l'heure") : tr("needs a position", "il faut une position"));
    strcpy(v[9], "-");
  }
  if (app.track().active()) snprintf(v[10], 40, tr("REC %.2f km, %u pts", "ENR. %.2f km, %u pts"), app.track().distanceM() / 1000, (unsigned)app.track().points());
  else snprintf(v[10], 40, "%s", tr("off (T: record)", "non (T : démarrer)"));
  for (int r = 0; r < LIST_VISIBLE_ROWS && _top + r < ROWS; r++) {
    const int i = _top + r;
    drawListRow(g, CONTENT_Y + 1 + r * LINE_H, labels[i], v[i], false, i == 0 ? stateColor : i == 10 && app.track().active() ? COLOR_WARN : FG, true);
  }
  drawScrollbar(g, _top, LIST_VISIBLE_ROWS, ROWS);
}

// =============================================================== CompassScreen

bool CompassScreen::pickTarget(App& app, int step, ContactView& out) {
  MeshService& mesh = *app.services().mesh;
  int n = mesh.contactCount();
  int cur = -1, count = 0;
  ContactView c;
  // Contacts with a known position only
  for (int i = 0; i < n; i++) {
    if (!mesh.contactAt(i, c) || !c.hasPos) continue;
    if (c.key == _target) cur = count;
    count++;
  }
  if (!count) return false;
  int want = cur < 0 ? 0 : ((cur + step) % count + count) % count;
  int k = 0;
  for (int i = 0; i < n; i++) {
    if (!mesh.contactAt(i, c) || !c.hasPos) continue;
    if (k++ == want) {
      out = c;
      _target = c.key;
      return true;
    }
  }
  return false;
}

bool CompassScreen::onKey(App& app, const KeyEvent& e) {
  ContactView c;
  if (e.code == KeyCode::Left) { pickTarget(app, -1, c); return true; }
  if (e.code == KeyCode::Right) { pickTarget(app, +1, c); return true; }
  if (e.is('m') && _chat && pickTarget(app, 0, c)) {
    _chat->open(app, c.key, c.name);
    app.push(_chat);
    return true;
  }
  return false;
}

bool CompassScreen::tick(App& app) {
  if (app.now() - _lastRefresh < 500) return false;
  _lastRefresh = app.now();
  const GpsState& s = app.services().gps->state();
  _heading.update(s.valid, s.speedKmh, s.courseDeg, app.now());
  return true;
}

void CompassScreen::draw(App& app, lgfx::LovyanGFX& g) {
  ContactView c;
  if (!pickTarget(app, 0, c)) {
    g.setTextDatum(lgfx::middle_center);
    g.setFont(&fontText);
    g.setTextColor(DIM);
    g.drawString(tr("No contact with a position", "Aucun contact avec position"), SCREEN_W / 2, CONTENT_Y + CONTENT_H / 2 - 8);
    g.drawString(tr("(they must share their position)", "(il faut qu'il partage sa position)"), SCREEN_W / 2,
                 CONTENT_Y + CONTENT_H / 2 + 8);
    g.setTextDatum(lgfx::top_left);
    return;
  }
  DeviceStatus st = app.services().sys->status();
  const bool me = st.hasPosition;
  const double tlat = c.latE6 / 1e6, tlon = c.lonE6 / 1e6;

  // ---- dial
  const int cx = 58, cy = CONTENT_Y + CONTENT_H / 2, r = 50;
  g.drawCircle(cx, cy, r, DIM);
  g.drawCircle(cx, cy, r - 1, BAR_BG);
  const bool moving = _heading.headingUp();
  const double ref = _heading.heading();   // what "up" means
  // tick marks every 45 degrees, north marker
  for (int k = 0; k < 8; k++) {
    double a = (k * 45 - ref) * geo::DEG;
    int x1 = cx + (int)lround((r - 4) * sin(a)), y1 = cy - (int)lround((r - 4) * cos(a));
    int x2 = cx + (int)lround(r * sin(a)), y2 = cy - (int)lround(r * cos(a));
    g.drawLine(x1, y1, x2, y2, k == 0 ? COLOR_BAD : DIM);
  }
  {
    double a = -ref * geo::DEG;
    g.setFont(&fontSmall);
    g.setTextColor(COLOR_BAD);
    g.setTextDatum(lgfx::middle_center);
    g.drawString("N", cx + (int)lround((r - 11) * sin(a)), cy - (int)lround((r - 11) * cos(a)));
  }

  double dist = 0, brg = 0;
  if (me) {
    dist = geo::distanceM(st.lat, st.lon, tlat, tlon);
    brg = geo::bearingDeg(st.lat, st.lon, tlat, tlon);
    double a = (brg - ref) * geo::DEG;
    auto pt = [&](double ang, double rad, int& x, int& y) {
      x = cx + (int)lround(rad * sin(ang));
      y = cy - (int)lround(rad * cos(ang));
    };
    int tx, ty, lx, ly, rx, ry, bx, by;
    pt(a, r - 9, tx, ty);
    pt(a + 2.5, r * 0.55, lx, ly);
    pt(a - 2.5, r * 0.55, rx, ry);
    pt(a + 3.14159, r * 0.25, bx, by);
    g.fillTriangle(tx, ty, lx, ly, bx, by, ACCENT);
    g.fillTriangle(tx, ty, rx, ry, bx, by, 0x03EF);
    g.fillCircle(cx, cy, 3, FG);
  } else {
    g.setFont(&fontSmall);
    g.setTextColor(COLOR_WARN);
    g.setTextDatum(lgfx::middle_center);
    g.drawString("GPS ?", cx, cy);
  }
  g.setTextDatum(lgfx::top_left);

  // ---- info panel
  const int x = 118, w = SCREEN_W - x - 4;
  char buf[48], line[48];
  int y = CONTENT_Y + 2;
  g.setFont(&fontBold);
  g.setTextColor(FG);
  fitText(g, c.name, w, line, sizeof(line));
  g.drawString(line, x, y);
  y += LINE_H + 4;
  if (me) {
    const char* unit = "";
    formatDistance(dist, buf, sizeof(buf), &unit);
    g.setFont(&fontText);
    const int unitW = g.textWidth(unit) + 3;
    g.setFont(&fontBold);
    g.setTextSize(2);
    g.setTextColor(ACCENT);
    fitText(g, buf, w - unitW, line, sizeof(line));
    g.drawString(line, x, y);
    const int numberW = g.textWidth(line);
    g.setTextSize(1);
    g.setFont(&fontText);
    g.drawString(unit, x + numberW + 3, y + LINE_H);   // on the baseline of the big number
    y += 2 * LINE_H + 2;
    g.setFont(&fontText);
    g.setTextColor(FG);
    snprintf(buf, sizeof(buf), "%s  %.0f\xC2\xB0", geo::compassLabel(brg), brg);
    g.drawString(buf, x, y);
  } else {
    g.setFont(&fontText);
    g.setTextColor(COLOR_WARN);
    g.drawString(tr("Waiting for", "En attente"), x, y);
    g.drawString(tr("a GPS fix", "du fix GPS"), x, y + LINE_H);
    y += LINE_H;
  }
  y += LINE_H + 2;
  g.setFont(&fontSmall);
  g.setTextColor(DIM);
  // The age of the position itself, not of the last advert (VALIDATION-10). Its time is the contact's clock.
  uint32_t now = st.unixTime;
  if (c.posTime && clockValid(now) && clockValid(c.posTime)) {
    char ago[12];
    formatAgo(now > c.posTime ? now - c.posTime : 0, ago, sizeof(ago));
    snprintf(buf, sizeof(buf), tr("position %s old", "position de %s"), ago);
  } else {
    snprintf(buf, sizeof(buf), "%s", tr("position, age unknown", "position d'âge inconnu"));
  }
  fitText(g, buf, w, line, sizeof(line));
  g.drawString(line, x, y);
  y += 11;
  const char* source = c.posSource == (uint8_t)PositionSource::Message ? tr("from a message", "par message") : tr("from an advert", "par annonce");
  g.drawString(source, x, y);
  y += 11;
  g.drawString(moving ? tr("up = my heading", "haut = ma direction") : tr("up = north", "haut = nord"), x, y);
}
