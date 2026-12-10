#include "SetupScreen.h"
#include "../drivers/Places.h"
#include "../drivers/RadioConfig.h"
#include "../drivers/TimeZone.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace theme;

const char* SetupScreen::title() const {
  switch (_step) {
    case LANGUAGE: return "Welcome / Bienvenue";
    case PLACE: return tr("Where are you?", "Où es-tu ?");
    case LIST: return tr("Choose your area", "Choisis ta zone");
    case CHECK: return tr("Check", "Vérifier");
    default: return tr("All set", "C'est prêt");
  }
}

const char* SetupScreen::help() const {
  switch (_step) {
    case LANGUAGE: return tr(";. or ,/ choose  Enter: ok", ";. ou ,/ choisir  Entrée : ok");
    case PLACE: return tr("Enter: next  L: list  `: back", "Entrée: suite  L: liste  `: retour");
    case LIST: return tr(";. choose  Enter: ok  `: back", ";. choisir  Entrée: ok  `: retour");
    case CHECK: return tr(";. row  ,/ change  Enter: ok", ";. ligne  ,/ changer  Entrée: ok");
    default: return tr("Enter: tour  `: skip it", "Entrée: visite  `: plus tard");
  }
}

void SetupScreen::onEnter(App& app) {
  _draft = app.services().settings->get();
  _step = LANGUAGE;
  _place = -1;
  _fromGps = _guessedOutside = false;
  _list = ListState();
  _row = 0;
}

void SetupScreen::onResume(App& app) {
  // Back from the name input: next step (the name was saved by onNameDone, or kept on cancel)
  if (_step == NAME) {
    _draft.nodeName[0] = 0;
    snprintf(_draft.nodeName, sizeof(_draft.nodeName), "%s", app.services().settings->get().nodeName);
    _step = DONE;
  }
}

void SetupScreen::usePlace(int i) {
  _place = i;
  _guessedOutside = false;
  if (i < 0) return;
  const places::Place& p = places::at(i);
  RadioConfig::choose(_draft, p.preset);
  _draft.utcOffsetMinutes = p.offsetMinutes;
  _draft.dstRule = p.dstRule;
}

void SetupScreen::useLongitude(double lon) {
  _place = -1;
  _guessedOutside = true;
  int h = (int)lround(lon / 15.0);
  if (h < -12) h = -12;
  if (h > 14) h = 14;
  _draft.utcOffsetMinutes = (int16_t)(h * 60);
  _draft.dstRule = timezone_rules::OFF;
}

void SetupScreen::onNameDone(App& app, const char* text, void*) {
  if (!*text) return;                       // empty: keep the name
  UiSettings s = app.services().settings->get();
  snprintf(s.nodeName, sizeof(s.nodeName), "%s", text);
  app.services().settings->save(s);
}

void SetupScreen::finish(App& app, bool tour) {
  UiSettings s = app.services().settings->get();
  s.setupDone = 1;
  app.services().settings->save(s);
  app.pop();
  if (tour) app.startTutorial();
  else app.notify(tr("Ready", "Prêt"), tr("Fn+H shows the keys of any screen", "Fn+H montre les touches de chaque écran"), 3500);
}

bool SetupScreen::tick(App& app) {
  if (_step != PLACE || app.now() - _lastTick < 1000) return false;
  _lastTick = app.now();
  return true;                              // satellites and the guess change while waiting
}

bool SetupScreen::onKey(App& app, const KeyEvent& e) {
  switch (_step) {
    case LANGUAGE:
      if (e.code == KeyCode::Up || e.code == KeyCode::Down || e.code == KeyCode::Left || e.code == KeyCode::Right) {
        _draft.language = (uint8_t)((_draft.language + 1) % LANG_COUNT);
        i18n::set(_draft.language);
      } else if (e.code == KeyCode::Enter) {
        UiSettings s = app.services().settings->get();
        s.language = _draft.language;
        app.services().settings->save(s);
        _step = PLACE;
      }
      return true;                          // never leaves: the setup goes to its end

    case PLACE: {
      if (e.code == KeyCode::Esc) { _step = LANGUAGE; return true; }
      if (e.is('l')) { _step = LIST; _list = ListState(); return true; }
      if (e.code != KeyCode::Enter) return true;
      const GpsState& gps = app.services().gps->state();
      if (!gps.valid) { _step = LIST; _list = ListState(); return true; }   // no fix: the list
      const int i = places::guess(gps.lat, gps.lon);
      if (i >= 0) usePlace(i);
      else useLongitude(gps.lon);
      _fromGps = true;
      _step = CHECK;
      _row = 0;
      return true;
    }

    case LIST: {
      const int n = places::listCount() + 1;   // the last line: "Somewhere else"
      if (e.code == KeyCode::Esc) { _step = PLACE; return true; }
      if (e.code == KeyCode::Up) _list.move(-1, n, LIST_VISIBLE_ROWS);
      else if (e.code == KeyCode::Down) _list.move(1, n, LIST_VISIBLE_ROWS);
      else if (e.code == KeyCode::Enter) {
        if (_list.sel < n - 1) usePlace(places::listAt(_list.sel));
        else { _place = -1; _guessedOutside = false; }   // somewhere else: keep the values, edited on the next page
        _fromGps = false;
        _step = CHECK;
        _row = _list.sel < n - 1 ? 0 : ROW_RADIO;
      }
      return true;
    }

    case CHECK:
      if (e.code == KeyCode::Esc) { _step = PLACE; return true; }
      if (e.code == KeyCode::Up) _row = (_row + ROW_COUNT - 1) % ROW_COUNT;
      else if (e.code == KeyCode::Down) _row = (_row + 1) % ROW_COUNT;
      else if (e.code == KeyCode::Left || e.code == KeyCode::Right) {
        const int d = e.code == KeyCode::Right ? 1 : -1;
        if (_row == ROW_PLACE) { _step = LIST; _list = ListState(); }
        else if (_row == ROW_RADIO) RadioConfig::step(_draft, d);
        else if (_row == ROW_TIMEZONE) {
          int m = _draft.utcOffsetMinutes + d * 60;
          if (m < -12 * 60) m = -12 * 60;
          if (m > 14 * 60) m = 14 * 60;
          _draft.utcOffsetMinutes = (int16_t)m;
        } else {
          const int r = timezone_rules::effective(_draft.dstRule, _draft.utcOffsetMinutes);
          _draft.dstRule = (uint8_t)((r + d + timezone_rules::RULE_COUNT) % timezone_rules::RULE_COUNT);
        }
      } else if (e.code == KeyCode::Enter) {       // Enter confirms everything, whichever row is selected
        // Saved: radio, time zone, summer time (the radio switches to the preset now)
        UiSettings s = app.services().settings->get();
        s.radioPreset = _draft.radioPreset;
        s.pathHashBytes = _draft.pathHashBytes;
        s.customSf = _draft.customSf;
        s.customCr = _draft.customCr;
        s.customBwX100 = _draft.customBwX100;
        s.customFreqKHz = _draft.customFreqKHz;
        s.utcOffsetMinutes = _draft.utcOffsetMinutes;
        s.dstRule = (uint8_t)timezone_rules::effective(_draft.dstRule, _draft.utcOffsetMinutes);
        app.services().settings->save(s);
        _step = NAME;
        _input.setup(tr("Your name", "Ton nom"), s.nodeName, sizeof(s.nodeName) - 1, onNameDone, this);
        app.push(&_input);
      }
      return true;

    case NAME:
      return true;

    default:   // DONE
      if (e.code == KeyCode::Enter) finish(app, true);
      else if (e.code == KeyCode::Esc) finish(app, false);
      return true;
  }
}

void SetupScreen::drawLanguage(lgfx::LovyanGFX& g) {
  g.setFont(&fontText);
  g.setTextColor(FG);
  g.drawString("Choose your language", MARGIN + 4, CONTENT_Y + 6);
  g.drawString("Choisis ta langue", MARGIN + 4, CONTENT_Y + 6 + LINE_H);
  const char* names[2] = {"English", "Français"};
  for (int i = 0; i < 2; i++) {
    const int y = CONTENT_Y + 12 + (3 + i) * LINE_H;
    const bool sel = _draft.language == i;
    if (sel) g.fillRoundRect(MARGIN + 20, y - 1, 120, LINE_H + 2, 3, SELECT_BG);
    g.setTextColor(sel ? FG : DIM);
    g.drawString(sel ? ">" : " ", MARGIN + 26, y);
    g.drawString(names[i], MARGIN + 40, y);
  }
}

void SetupScreen::drawPlace(App& app, lgfx::LovyanGFX& g) {
  const GpsState& gps = app.services().gps->state();
  int y = CONTENT_Y + 6;
  g.setFont(&fontText);
  g.setTextColor(FG);
  g.drawString(tr("The radio frequency and the time", "La fréquence radio et l'heure"), MARGIN + 4, y);
  g.drawString(tr("depend on your country.", "dépendent de ton pays."), MARGIN + 4, y + LINE_H);
  y += 3 * LINE_H;
  char line[64];
  if (gps.valid) {
    const int i = places::guess(gps.lat, gps.lon);
    g.setTextColor(COLOR_OK);
    snprintf(line, sizeof(line), tr("GPS: %s", "GPS : %s"), i >= 0 ? places::name(places::at(i)) : tr("not in my list", "hors de ma liste"));
    char fitted[64];
    fitText(g, line, SCREEN_W - 2 * MARGIN - 8, fitted, sizeof(fitted));
    g.drawString(fitted, MARGIN + 4, y);
    g.setTextColor(DIM);
    g.drawString(tr("Enter: use it, then check it", "Entrée : l'utiliser, puis vérifier"), MARGIN + 4, y + LINE_H);
  } else {
    g.setTextColor(COLOR_WARN);
    if (!app.services().gps->present()) snprintf(line, sizeof(line), "%s", tr("No GPS answer", "Le GPS ne répond pas"));
    else snprintf(line, sizeof(line), tr("Looking for satellites: %u", "Recherche des satellites : %u"), gps.sats);
    g.drawString(line, MARGIN + 4, y);
    g.setTextColor(DIM);
    g.drawString(tr("Outdoors it takes a few minutes.", "Dehors, quelques minutes suffisent."), MARGIN + 4, y + LINE_H);
    g.drawString(tr("Enter or L: choose from a list", "Entrée ou L : choisir dans une liste"), MARGIN + 4, y + 2 * LINE_H);
  }
}

void SetupScreen::drawList(lgfx::LovyanGFX& g) {
  const int n = places::listCount() + 1;
  _list.clamp(n, LIST_VISIBLE_ROWS);
  for (int r = 0; r < LIST_VISIBLE_ROWS && _list.top + r < n; r++) {
    const int k = _list.top + r;
    const char* label = k < n - 1 ? places::name(places::at(places::listAt(k))) : tr("Somewhere else", "Ailleurs");
    drawListRow(g, CONTENT_Y + r * LINE_H, label, "", k == _list.sel);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, n);
}

void SetupScreen::drawCheck(lgfx::LovyanGFX& g) {
  char v[ROW_COUNT][40];
  const char* labels[ROW_COUNT] = {tr("Place", "Lieu"), tr("Radio", "Radio"), tr("Time zone", "Fuseau"), tr("Summer time", "Heure d'été")};
  if (_place >= 0) snprintf(v[0], sizeof(v[0]), "< %s >", places::name(places::at(_place)));
  else snprintf(v[0], sizeof(v[0]), "< %s >", _guessedOutside ? tr("not in my list", "hors liste") : tr("chosen by hand", "à la main"));
  snprintf(v[1], sizeof(v[1]), "< %s >", RadioConfig::name(_draft));
  if (_draft.utcOffsetMinutes % 60) snprintf(v[2], sizeof(v[2]), "< UTC%+d:%02d >", _draft.utcOffsetMinutes / 60, abs(_draft.utcOffsetMinutes % 60));
  else snprintf(v[2], sizeof(v[2]), "< UTC%+d >", _draft.utcOffsetMinutes / 60);
  snprintf(v[3], sizeof(v[3]), "< %s >", timezone_rules::name(timezone_rules::effective(_draft.dstRule, _draft.utcOffsetMinutes)));
  for (int r = 0; r < ROW_COUNT; r++) drawListRow(g, CONTENT_Y + 1 + r * LINE_H, labels[r], v[r], r == _row);
  int y = CONTENT_Y + 2 + ROW_COUNT * LINE_H + 4;
  char details[48];
  RadioConfig::describe(RadioConfig::of(_draft), details, sizeof(details));
  g.setFont(&fontSmall);
  g.setTextColor(DIM);
  g.drawString(details, MARGIN + 4, y);
  y += 12;
  g.setTextColor(COLOR_WARN);
  g.drawString(tr("Use the radio of the people near you:", "Prends la radio des gens autour de toi :"), MARGIN + 4, y);
  g.drawString(tr("ask them, or a local MeshCore group.", "demande-leur, ou à un groupe MeshCore."), MARGIN + 4, y + 11);
}

void SetupScreen::drawDone(lgfx::LovyanGFX& g) {
  int y = CONTENT_Y + 8;
  g.setFont(&fontBold);
  g.setTextColor(COLOR_OK);
  g.drawString(tr("Your Cardputer is ready.", "Ton Cardputer est prêt."), MARGIN + 4, y);
  y += LINE_H + 6;
  g.setFont(&fontText);
  g.setTextColor(FG);
  g.drawString(tr("Take the 2-minute tour of the keys?", "Une visite des touches (2 min) ?"), MARGIN + 4, y);
  y += LINE_H;
  g.setTextColor(DIM);
  g.drawString(tr("Enter: yes     `: later", "Entrée : oui     ` : plus tard"), MARGIN + 4, y);
  y += 2 * LINE_H;
  g.setFont(&fontSmall);
  char line[64];
  snprintf(line, sizeof(line), tr("Name: %s", "Nom : %s"), _draft.nodeName);
  g.drawString(line, MARGIN + 4, y);
  g.drawString(tr("Later: Settings > Tour of the keys", "Plus tard : Réglages > Visite"), MARGIN + 4, y + 11);
}

void SetupScreen::draw(App& app, lgfx::LovyanGFX& g) {
  switch (_step) {
    case LANGUAGE: drawLanguage(g); break;
    case PLACE: drawPlace(app, g); break;
    case LIST: drawList(g); break;
    case CHECK: drawCheck(g); break;
    case NAME: break;
    default: drawDone(g); break;
  }
}
