#include "SettingsScreens.h"
#include "../KeyLayouts.h"
#include "../drivers/AutoAdvert.h"
#include "../drivers/PositionBlur.h"
#include "../drivers/Telemetry.h"
#include "../drivers/TimeZone.h"
#include "../drivers/NotifyPolicy.h"
#include "PacketsScreen.h"
#include "../RadioPresets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace theme;

// ---------------------------------------------------------------- TextInputScreen

void TextInputScreen::setup(const char* title, const char* initial, size_t maxBytes, DoneFn done, void* ctx) {
  _title = title;
  _max = maxBytes < sizeof(_buf) - 1 ? maxBytes : sizeof(_buf) - 1;
  _buf[0] = 0;
  utf8Append(_buf, _max + 1, initial ? initial : "");
  _done = done;
  _ctx = ctx;
  _cursorOn = true;
  _masked = false;
}

bool TextInputScreen::onKey(App& app, const KeyEvent& e) {
  _cursorOn = true;
  _lastBlink = app.now();
  switch (e.code) {
    case KeyCode::Enter:
      if (_done) _done(app, _buf, _ctx);
      if (_masked) memset(_buf, 0, sizeof(_buf));   // a passphrase does not stay in memory
      app.pop();
      return true;
    case KeyCode::Backspace:
      utf8PopBack(_buf);
      return true;
    case KeyCode::Char:
      if (e.mods & MOD_ALT) {
        composeAccent(_buf, _max + 1, e.ch);
      } else if (e.text) {
        utf8Append(_buf, _max + 1, e.text);
      } else if (e.ch >= 0x20 && e.ch < 0x7F) {
        char s[2] = {e.ch, 0};
        utf8Append(_buf, _max + 1, s);
      }
      return true;
    default:
      return false;   // Esc (Fn+`) falls through: App pops the screen = cancel
  }
}

const char* LayoutsScreen::help() const {
  if (keyLayoutEnabledCount(_mask) > 1)
    return tr("Enter:on/off Ctrl+Spc:switch `:back", "Entrée:oui/non Ctrl+Espace `:retour");
  return tr("Enter:on/off `:back", "Entrée:oui/non `:retour");
}

void LayoutsScreen::onEnter(App& app) {
  _list = ListState();
  _mask = keyLayoutEnabledMask(app.services().settings->get().keyLayoutMask);
}

void LayoutsScreen::toggle(App& app, size_t index) {
  if (index >= KEY_LAYOUT_COUNT) return;
  if (index == 0) {   // Latin is the identity and always available
    app.notify(tr("English is always on", "L'anglais reste toujours actif"),
               keyLayoutEnabledCount(_mask) > 1 ? tr("Ctrl+Space switches layouts", "Ctrl+Espace change de clavier")
                                                 : tr("Enable another layout below", "Activez une autre disposition ci-dessous"), 1800);
    return;
  }
  UiSettings s = app.services().settings->get();
  uint8_t mask = keyLayoutEnabledMask(s.keyLayoutMask);
  const bool was = (mask & (1u << index)) != 0;
  if (was) mask = (uint8_t)(mask & ~(1u << index));
  else mask = (uint8_t)(mask | (1u << index));
  mask = keyLayoutEnabledMask(mask);
  s.keyLayoutMask = mask;
  if (!was) s.keyLayout = (uint8_t)index;   // enabling a layout makes it the one to try right away
  else s.keyLayout = (uint8_t)keyLayoutCurrent(s.keyLayout, mask);
  app.services().settings->save(s);
  _mask = mask;
  if (keyLayoutEnabledCount(mask) > 1) {
    app.notify(keyLayoutName(index), tr("Ctrl+Space switches layouts", "Ctrl+Espace change de clavier"), 2500);
  }
}

bool LayoutsScreen::onKey(App& app, const KeyEvent& e) {
  switch (e.code) {
    case KeyCode::Up: _list.move(-1, (int)KEY_LAYOUT_COUNT, LIST_VISIBLE_ROWS); return true;
    case KeyCode::Down: _list.move(1, (int)KEY_LAYOUT_COUNT, LIST_VISIBLE_ROWS); return true;
    case KeyCode::Enter:
    case KeyCode::Left:
    case KeyCode::Right: toggle(app, (size_t)_list.sel); return true;
    default: return false;   // Esc: back
  }
}

void LayoutsScreen::draw(App&, lgfx::LovyanGFX& g) {
  _list.clamp((int)KEY_LAYOUT_COUNT, LIST_VISIBLE_ROWS);
  for (size_t i = 0; i < KEY_LAYOUT_COUNT && i < (size_t)LIST_VISIBLE_ROWS; i++) {
    const bool on = keyLayoutIsEnabled(_mask, i);
    const char* value = i == 0 ? tr("always on", "toujours actif") : on ? tr("on", "oui") : tr("off", "non");
    drawListRow(g, CONTENT_Y + 1 + (int)i * LINE_H, keyLayoutName(i), value, (int)i == _list.sel, on ? ACCENT : DIM, i == 0);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, (int)KEY_LAYOUT_COUNT);
}

bool TextInputScreen::tick(App& app) {
  if (app.now() - _lastBlink >= 500) {
    _lastBlink = app.now();
    _cursorOn = !_cursorOn;
    return true;
  }
  return false;
}

void TextInputScreen::draw(App&, lgfx::LovyanGFX& g) {
  const int boxY = CONTENT_Y + 30, boxH = LINE_H + 8;
  g.setFont(&fontBold);
  g.setTextColor(ACCENT);
  g.drawString(_title, MARGIN, CONTENT_Y + 8);

  g.drawRect(MARGIN, boxY, SCREEN_W - 2 * MARGIN, boxH, ACCENT);
  g.setFont(&fontText);
  g.setTextColor(FG);
  // Show the end of the text if it is wider than the box
  const int maxW = SCREEN_W - 2 * MARGIN - 12;
  char stars[sizeof(_buf)];
  if (_masked) {   // one star per character
    size_t k = 0;
    for (const char* q = _buf; *q && k + 1 < sizeof(stars); q++) if ((*q & 0xC0) != 0x80) stars[k++] = '*';
    stars[k] = 0;
  }
  const char* p = _masked ? stars : _buf;
  while (*p && g.textWidth(p) > maxW) {
    p++;
    while ((*p & 0xC0) == 0x80) p++;
  }
  g.drawString(p, MARGIN + 4, boxY + 4);
  if (_cursorOn) {
    int cx = MARGIN + 4 + g.textWidth(p) + 1;
    g.fillRect(cx, boxY + 4, 2, LINE_H - 1, FG);
  }

  char info[24];
  snprintf(info, sizeof(info), "%u/%u", (unsigned)strlen(_buf), (unsigned)_max);
  g.setFont(&fontSmall);
  g.setTextColor(DIM);
  g.setTextDatum(lgfx::top_right);
  g.drawString(info, SCREEN_W - MARGIN, boxY + boxH + 3);
  g.setTextDatum(lgfx::top_left);
  g.drawString(tr("Accents: Alt+e, Alt+a, Alt+c...", "Accents : Alt+e, Alt+a, Alt+c..."), MARGIN, boxY + boxH + 3);
}

// ---------------------------------------------------------------- SystemScreen

namespace {
constexpr int SYSTEM_ROWS = 14;
}

bool SystemScreen::onKey(App&, const KeyEvent& e) {
  if (e.code == KeyCode::Up) { _list.move(-1, SYSTEM_ROWS, LIST_VISIBLE_ROWS); return true; }
  if (e.code == KeyCode::Down) { _list.move(1, SYSTEM_ROWS, LIST_VISIBLE_ROWS); return true; }
  return false;
}

bool SystemScreen::tick(App& app) {
  if (app.now() - _lastRefresh >= 1000) { _lastRefresh = app.now(); return true; }
  return false;
}

void SystemScreen::draw(App& app, lgfx::LovyanGFX& g) {
  SystemService& sys = *app.services().sys;
  RadioStats rs = app.services().mesh->radioStats();
  uint32_t up = sys.millis() / 1000;
  char v[SYSTEM_ROWS][40];
  const char* labels[SYSTEM_ROWS] = {"Version", tr("Free memory", "Mémoire libre"), tr("Lowest memory", "Mémoire min"),
                                     tr("Uptime", "Allumé depuis"), tr("Battery", "Batterie"),
                                     tr("Time left", "Autonomie restante"), tr("Packets received", "Paquets reçus"), tr("Packets sent", "Paquets émis"),
                                     tr("Radio errors", "Erreurs radio"), tr("Last RSSI", "Dernier RSSI"),
                                     tr("Last SNR", "Dernier SNR"), tr("Transmit, 1 h", "Émission, 1 h"), "Radio",
                                     tr("SD card", "Carte SD")};
  snprintf(v[0], 40, "%s", sys.firmwareVersion());
  snprintf(v[1], 40, tr("%u KB", "%u Ko"), (unsigned)(sys.freeHeap() / 1024));
  snprintf(v[2], 40, tr("%u KB", "%u Ko"), (unsigned)(sys.minFreeHeap() / 1024));
  snprintf(v[3], 40, tr("%ud %02uh%02um%02us", "%uj %02uh%02um%02us"), (unsigned)(up / 86400), (unsigned)(up / 3600 % 24),
           (unsigned)(up / 60 % 60), (unsigned)(up % 60));
  int pct = sys.status().batteryPercent;
  if (pct >= 0) snprintf(v[4], 40, "%d %% (%u mV)", pct, (unsigned)sys.batteryMilliVolts());
  else snprintf(v[4], 40, "%u mV", (unsigned)sys.batteryMilliVolts());
  const int left = app.battery().minutesLeft();   // POWER-4: from the trend of the last hour
  if (sys.status().charging) snprintf(v[5], 40, "%s", tr("charging", "en charge"));
  else if (left >= 0) snprintf(v[5], 40, tr("about %d h %02d", "environ %d h %02d"), left / 60, left % 60);
  else if (app.battery().samples() < BatteryEstimator::MIN_SAMPLES) snprintf(v[5], 40, "%s", tr("measuring...", "mesure en cours..."));
  else snprintf(v[5], 40, "%s", tr("steady", "stable"));
  snprintf(v[6], 40, "%u", (unsigned)rs.rxPackets);
  snprintf(v[7], 40, "%u", (unsigned)rs.txPackets);
  snprintf(v[8], 40, "%u", (unsigned)rs.rxErrors);
  snprintf(v[9], 40, "%.0f dBm", rs.lastRssi);
  snprintf(v[10], 40, "%.1f dB", rs.lastSnr);
  if (rs.txAirLimitPercent > 0) {
    snprintf(v[11], 40, "%us  %.2f %% / %g %%", (unsigned)(rs.txAirMsHour / 1000), rs.txAirPercent, rs.txAirLimitPercent);
  } else {
    snprintf(v[11], 40, "%us  %.2f %%", (unsigned)(rs.txAirMsHour / 1000), rs.txAirPercent);
  }
  snprintf(v[12], 40, "%.3f SF%u", rs.freqMHz, rs.spreadingFactor);
  BackupService* bk = app.services().backup;
  TileSource* tl = app.services().tiles;
  if (!bk || !bk->available()) snprintf(v[13], 40, "%s", tr("missing", "absente"));
  else snprintf(v[13], 40, "ok%s", tl ? (tl->available() ? tr(", map ok", ", carte ok") : tr(", no map", ", sans carte")) : "");

  _list.clamp(SYSTEM_ROWS, LIST_VISIBLE_ROWS);
  for (int i = 0; i < LIST_VISIBLE_ROWS && _list.top + i < SYSTEM_ROWS; i++) {
    int k = _list.top + i;
    bool hot = k == 10 && rs.txAirLimitPercent > 0 && rs.txAirPercent >= rs.txAirLimitPercent * AirtimeMeter::WARN_SHARE;
    drawListRow(g, CONTENT_Y + 1 + i * LINE_H, labels[k], v[k], k == _list.sel, hot ? COLOR_WARN : FG);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, SYSTEM_ROWS);
}

// ---------------------------------------------------------------- SettingsScreen

namespace {
const uint16_t TIMEOUTS[] = {15, 30, 60, 120, 300, 0};
constexpr int TIMEOUT_COUNT = sizeof(TIMEOUTS) / sizeof(TIMEOUTS[0]);
// Row labels in the UI language. "Language / Langue" stays bilingual so it can be found in either.
const char* label(int item) {
  switch (item) {
    case SettingsScreen::LANGUAGE: return "Language / Langue";
    case SettingsScreen::LAYOUTS: return tr("Keyboard layouts", "Claviers");
    case SettingsScreen::NAME: return tr("Name", "Nom");
    case SettingsScreen::RADIO: return tr("Radio preset", "Réglage radio");
    case SettingsScreen::RADIO_INFO: return tr("  Details", "  Détail");
    case SettingsScreen::TX_POWER: return tr("TX power", "Puissance émission");
    case SettingsScreen::REGION: return tr("Region", "Région");
    case SettingsScreen::PATH_ID: return tr("Path ID size", "Taille ID chemin");
    case SettingsScreen::TIMEZONE: return tr("Time zone", "Fuseau horaire");
    case SettingsScreen::SUMMER_TIME: return tr("  Summer time", "  Heure d'été");
    case SettingsScreen::SCREEN_TIMEOUT: return tr("Screen timeout", "Veille écran");
    case SettingsScreen::BRIGHTNESS: return tr("Brightness", "Luminosité");
    case SettingsScreen::SAVER: return tr("Battery saver", "Économie batterie");
    case SettingsScreen::THEME: return tr("Theme", "Thème");
    case SettingsScreen::SOUND: return tr("Sound", "Son");
    case SettingsScreen::SILENT: return tr("Silent mode", "Mode silencieux");
    case SettingsScreen::SHARE_LOCATION: return tr("Share location", "Partager position");
    case SettingsScreen::LOCATION_BLUR: return tr("  Precision", "  Précision");
    case SettingsScreen::AUTO_SHARE: return tr("  Auto share", "  Partage auto");
    case SettingsScreen::TELEMETRY: return tr("Telemetry to", "Télémétrie pour");
    case SettingsScreen::BACKUP: return tr("Back up to SD", "Sauvegarder sur SD");
    case SettingsScreen::RESTORE: return tr("Restore from SD", "Restaurer depuis SD");
    case SettingsScreen::PACKETS: return tr("Packet log", "Journal radio");
    case SettingsScreen::PHONE_MODE: return tr("Phone mode", "Mode téléphone");
    case SettingsScreen::SYSTEM: return tr("System", "Système");
    case SettingsScreen::SETUP_AGAIN: return tr("First-start setup", "Configuration de départ");
    case SettingsScreen::TOUR: return tr("Tour of the keys", "Visite des touches");
    case SettingsScreen::MOTION: return tr("Motion", "Mouvement");
    case SettingsScreen::EXPORT: return tr("Export to SD", "Exporter sur SD");
    default: return "";
  }
}
}  // namespace

void SettingsScreen::onEnter(App&) {}

void SettingsScreen::onBackupPass(App& app, const char* text, void*) {
  char msg[64];
  const bool ok = app.services().backup->exportConfig(text, msg, sizeof(msg));
  app.notify(ok ? tr("Backup done", "Sauvegarde faite") : tr("Failed", "Échec"), msg, 4000);
}

void SettingsScreen::onRestorePass(App& app, const char* text, void*) {
  char msg[64];
  const bool ok = app.services().backup->importConfig(text, msg, sizeof(msg));
  app.notify(ok ? tr("Configuration restored", "Configuration restaurée") : tr("Failed", "Échec"), msg, 4000);
}

void SettingsScreen::onNameDone(App& app, const char* text, void*) {
  if (!*text) return;   // empty name: keep the old one
  UiSettings s = app.services().settings->get();
  utf8Copy(s.nodeName, sizeof(s.nodeName), text);   // never half a character (found by the QR test, B3)
  app.services().settings->save(s);
}

void SettingsScreen::onRegionDone(App& app, const char* text, void*) {
  char name[sizeof(UiSettings::region)];
  floodopt::RegionName r = floodopt::normalizeRegion(text, name, sizeof(name));
  if (r == floodopt::RegionName::Private || r == floodopt::RegionName::Invalid) {
    app.notify(tr("Region not changed", "Région inchangée"),
               r == floodopt::RegionName::Private ? tr("Private regions need their key", "Région privée : il faut sa clé")
                                                  : tr("Letters, digits and - only", "Lettres, chiffres et - seulement"), 3000);
    return;
  }
  UiSettings s = app.services().settings->get();
  if (strcmp(s.region, name) == 0) return;
  strcpy(s.region, name);
  app.services().settings->save(s);
  if (name[0]) app.notify(name, tr("Repeaters must know this region", "Les routeurs doivent la connaître"), 4000);
  else app.notify(tr("No region", "Aucune région"), tr("Every repeater forwards you", "Tous les routeurs te relaient"), 3000);
}

void SettingsScreen::change(App& app, int item, int delta) {
  UiSettings s = app.services().settings->get();
  const uint8_t pathBefore = s.pathHashBytes;
  switch (item) {
    case RADIO:
      RadioConfig::step(s, delta);     // the presets in display order, then Custom
      break;
    case TX_POWER: {
      int p = s.txPowerDbm + delta;
      if (p < 2) p = 2;
      if (p > 22) p = 22;
      s.txPowerDbm = p;
      break;
    }
    case TIMEZONE: {
      int m = s.utcOffsetMinutes + delta * 60;
      if (m < -12 * 60) m = -12 * 60;
      if (m > 14 * 60) m = 14 * 60;
      s.dstRule = (uint8_t)timezone_rules::effective(s.dstRule, s.utcOffsetMinutes);   // the rule shown stays
      s.utcOffsetMinutes = m;
      break;
    }
    case SUMMER_TIME: {
      const int r = timezone_rules::effective(s.dstRule, s.utcOffsetMinutes);
      s.dstRule = (uint8_t)((r + delta + timezone_rules::RULE_COUNT) % timezone_rules::RULE_COUNT);
      break;
    }
    case SCREEN_TIMEOUT: {
      int i = 0;
      while (i < TIMEOUT_COUNT && TIMEOUTS[i] != s.screenTimeoutSecs) i++;
      if (i == TIMEOUT_COUNT) i = 2;
      s.screenTimeoutSecs = TIMEOUTS[(i + delta + TIMEOUT_COUNT) % TIMEOUT_COUNT];
      break;
    }
    case PATH_ID:
      s.pathHashBytes = floodopt::stepPathBytes(s.pathHashBytes, delta);
      if (s.pathHashBytes > 1) {
        app.notify(tr("Repeaters must be 1.14+", "Routeurs 1.14+ obligatoires"),
                   tr("Older ones drop these packets", "Les anciens jettent ces paquets"), 3500);
      }
      break;
    case BRIGHTNESS: s.brightness = (s.brightness + delta + 3) % 3; break;
    case MOTION: s.motion = (uint8_t)((s.motion + delta + 3) % 3); break;
    case SAVER:   // POWER-3: a few settings at once, and back as they were
      if (!s.saver) {
        s.saverPrevTimeout = s.screenTimeoutSecs;
        s.saverPrevBrightness = s.brightness;
        s.saverPrevAutoShare = s.autoAdvertMin;
        s.screenTimeoutSecs = 15;
        s.brightness = 0;
        s.autoAdvertMin = 0;
        s.saver = 1;
        app.notify(tr("Battery saver on", "Économie batterie activée"),
                   tr("Screen 15 s, dim, no auto share", "Écran 15 s, faible, sans auto"), 3000);
      } else {
        s.screenTimeoutSecs = s.saverPrevTimeout;
        s.brightness = s.saverPrevBrightness % 3;
        s.autoAdvertMin = s.saverPrevAutoShare;
        s.saver = 0;
        app.notify(tr("Battery saver off", "Économie batterie désactivée"), tr("Settings as before", "Réglages comme avant"), 2500);
      }
      break;
    case THEME:   // built-in themes, then those of the SD card (/themes/*.txt)
      snprintf(s.theme, sizeof(s.theme), "%s", app.themes().step(s.theme, delta));
      break;
    case SOUND: s.sound = !s.sound; break;
    case SILENT: s.wakeOn = (uint8_t)((s.wakeOn + delta + WAKE_MODES) % WAKE_MODES); break;
    case SHARE_LOCATION: s.shareLocation = !s.shareLocation; break;
    case AUTO_SHARE:
      s.autoAdvertMin = AutoAdvert::step(s.autoAdvertMin, delta);
      if (s.autoAdvertMin) app.notify(tr("Shared while you move", "Partagée quand tu bouges"),
                                      tr("Each advert uses the whole mesh", "Chaque annonce occupe tout le réseau"), 3000);
      break;
    case LOCATION_BLUR: s.positionBlur = (uint8_t)((s.positionBlur + delta + PositionBlur::LEVELS) % PositionBlur::LEVELS); break;
    case TELEMETRY:   // who may ask our battery, temperature (and position, if shared): nobody / favourites / everyone
      s.telemetryMode = (uint8_t)((s.telemetryMode % telemetry::MODES + delta + telemetry::MODES) % telemetry::MODES);
      if (s.telemetryMode) app.notify(tr("Battery and temperature", "Batterie et température"),
                                      s.shareLocation ? tr("and your position (blurred)", "et ta position (floutée)")
                                                      : tr("Position: only if shared", "Position : si partagée"), 3000);
      break;
    case LANGUAGE:
      s.language = (uint8_t)((s.language + delta + LANG_COUNT) % LANG_COUNT);
      i18n::set(s.language);   // immediately, for the redraw that follows
      break;
    default: return;
  }
  app.services().settings->save(s);
  if (item == RADIO && s.pathHashBytes != pathBefore) {   // a preset that sets its network's path ID size
    char t[48];
    snprintf(t, sizeof(t), tr("Path ID size: %u bytes", "Taille ID chemin : %u octets"), (unsigned)s.pathHashBytes);
    app.notify(t, tr("This network's choice", "Le choix de ce réseau"), 3500);
  }
}

bool SettingsScreen::onKey(App& app, const KeyEvent& e) {
  switch (e.code) {
    case KeyCode::Up:
      _list.move(-1, COUNT, LIST_VISIBLE_ROWS);
      if (_list.sel == RADIO_INFO) _list.move(-1, COUNT, LIST_VISIBLE_ROWS);   // info row is not selectable
      return true;
    case KeyCode::Down:
      _list.move(1, COUNT, LIST_VISIBLE_ROWS);
      if (_list.sel == RADIO_INFO) _list.move(1, COUNT, LIST_VISIBLE_ROWS);
      return true;
    case KeyCode::Left: change(app, _list.sel, -1); return true;
    case KeyCode::Right: change(app, _list.sel, +1); return true;
    case KeyCode::Enter:
      if (_list.sel == RADIO) {
        app.push(&_radioPresets);      // every preset, and Custom
      } else if (_list.sel == LAYOUTS) {
        app.push(&_layouts);
      } else if (_list.sel == NAME) {
        _input.setup(tr("Device name", "Nom de l'appareil"), app.services().settings->get().nodeName,
                     sizeof(UiSettings::nodeName) - 1, onNameDone, this);
        app.push(&_input);
      } else if (_list.sel == REGION) {
        _input.setup(tr("Region (empty = none)", "Région (vide = aucune)"), app.services().settings->get().region,
                     floodopt::REGION_MAX, onRegionDone, this);
        app.push(&_input);
      } else if (_list.sel == SYSTEM) {
        app.push(&_system);
      } else if (_list.sel == SETUP_AGAIN) {
        app.startSetup();                // UX-1: language, place, radio, time, name
      } else if (_list.sel == TOUR) {
        app.startTutorial();             // UX-18: back home, then the cards
      } else if (_list.sel == PACKETS) {
        app.push(&_packets);
      } else if (_list.sel == PHONE_MODE) {
        SystemService* sys = app.services().sys;
        if (!sys->companionInstalled()) {
          app.notify(tr("Phone mode not installed", "Mode téléphone absent"), tr("Flash firmware-dual.bin", "Flasher firmware-dual.bin"), 3500);
          return true;
        }
        // Restarts the device into the phone firmware: ask twice
        if (!(_confirmItem == PHONE_MODE && (int32_t)(app.now() - _confirmUntil) < 0)) {
          _confirmItem = PHONE_MODE;
          _confirmUntil = app.now() + 3000;
          app.notify(tr("Switch to phone mode?", "Passer en mode téléphone ?"), tr("Enter again to restart", "Entrée encore pour redémarrer"), 3000);
          return true;
        }
        _confirmItem = -1;
        app.notify(tr("Phone mode", "Mode téléphone"), tr("To come back: press esc 3 times", "Retour : touche esc 3 fois"), 5000);
        sys->requestCompanionBoot();
      } else if (_list.sel == EXPORT) {   // CONNECTIVITY-6
        char msg[64];
        const bool ok = app.exportToSd(msg, sizeof(msg));
        app.notify(ok ? tr("Exported to /export", "Exporté dans /export") : tr("Failed", "Échec"), msg, 4000);
      } else if (_list.sel == BACKUP || _list.sel == RESTORE) {
        BackupService* b = app.services().backup;
        if (!b || !b->available()) {
          app.notify(tr("No SD card", "Pas de carte SD"), tr("Insert a microSD card (FAT32)", "Insérer une carte microSD (FAT32)"), 2500);
          return true;
        }
        bool restore = _list.sel == RESTORE;
        // Restoring replaces the identity and contacts: ask twice
        if (restore && !(_confirmItem == RESTORE && (int32_t)(app.now() - _confirmUntil) < 0)) {
          _confirmItem = RESTORE;
          _confirmUntil = app.now() + 3000;
          app.notify(tr("Replace the configuration?", "Remplacer la configuration ?"), tr("Enter again to confirm", "Entrée encore pour confirmer"), 3000);
          return true;
        }
        _confirmItem = -1;
        // SECURITY-1: a passphrase encrypts the backup (empty: plain, as before); an encrypted one asks for it
        if (!restore) {
          _input.setup(tr("Passphrase, or empty", "Phrase, ou vide"), "", 31, onBackupPass, this);
          _input.setMasked(true);
          app.push(&_input);
        } else if (b->backupKind() == 2) {
          _input.setup(tr("Backup passphrase", "Phrase de la sauvegarde"), "", 31, onRestorePass, this);
          _input.setMasked(true);
          app.push(&_input);
        } else {
          onRestorePass(app, "", this);
        }
      } else {
        change(app, _list.sel, +1);
      }
      return true;
    default:
      return false;
  }
}

void SettingsScreen::formatValue(App& app, int item, char* out, size_t n) {
  const UiSettings& s = app.services().settings->get();
  const RadioParams p = RadioConfig::of(s);
  out[0] = 0;
  switch (item) {
    case LANGUAGE: snprintf(out, n, "< %s >", i18n::name(s.language)); break;
    case LAYOUTS: {
      const uint8_t mask = keyLayoutEnabledMask(s.keyLayoutMask);
      size_t used = 0;
      for (size_t i = 0; i < KEY_LAYOUT_COUNT; i++) {
        if (!keyLayoutIsEnabled(mask, i)) continue;
        const int wrote = used ? snprintf(out + used, n - used, ", %s", keyLayoutName(i))
                               : snprintf(out, n, "%s", keyLayoutName(i));
        if (wrote > 0) used += (size_t)wrote < n - used ? (size_t)wrote : n - used - 1;
        if (used + 1 >= n) break;
      }
      if (used + 3 < n) snprintf(out + used, n - used, " >");
      break;
    }
    case NAME: snprintf(out, n, "%s", s.nodeName); break;
    case RADIO: snprintf(out, n, "< %s >", RadioConfig::name(s)); break;
    case RADIO_INFO: snprintf(out, n, "%.3f BW%g SF%u", p.freqMHz, p.bwKHz, p.sf); break;
    case TX_POWER: snprintf(out, n, "< %d dBm >", s.txPowerDbm); break;
    case REGION: snprintf(out, n, "%s", s.region[0] ? s.region : tr("none", "aucune")); break;
    case PATH_ID: {
      int bytes = floodopt::validPathBytes(s.pathHashBytes);
      snprintf(out, n, tr("< %d byte%s >", "< %d octet%s >"), bytes, bytes > 1 ? "s" : "");
      break;
    }
    case TIMEZONE:
      if (s.utcOffsetMinutes % 60) snprintf(out, n, "< UTC%+d:%02d >", s.utcOffsetMinutes / 60, abs(s.utcOffsetMinutes % 60));
      else snprintf(out, n, "< UTC%+d >", s.utcOffsetMinutes / 60);
      break;
    case SUMMER_TIME: {
      const timezone_rules::Rule r = timezone_rules::effective(s.dstRule, s.utcOffsetMinutes);
      const uint32_t now = app.services().sys->status().unixTime;
      // With the clock known: whether it is in force now
      if (r != timezone_rules::OFF && now > 1600000000u && timezone_rules::summer(r, s.utcOffsetMinutes, now))
        snprintf(out, n, "< %s, +1h >", timezone_rules::name(r));
      else snprintf(out, n, "< %s >", timezone_rules::name(r));
      break;
    }
    case SCREEN_TIMEOUT:
      if (s.screenTimeoutSecs == 0) snprintf(out, n, "< %s >", tr("never", "jamais"));
      else if (s.screenTimeoutSecs < 60) snprintf(out, n, "< %u s >", s.screenTimeoutSecs);
      else snprintf(out, n, "< %u min >", s.screenTimeoutSecs / 60);
      break;
    case BRIGHTNESS: {
      const char* L[] = {tr("low", "faible"), tr("medium", "moyenne"), tr("high", "forte")};
      snprintf(out, n, "< %s >", L[s.brightness < 3 ? s.brightness : 1]);
      break;
    }
    case SAVER: snprintf(out, n, "< %s >", s.saver ? tr("on", "oui") : tr("off", "non")); break;
    case THEME: {
      const Palette& t = app.themes().find(s.theme);
      // The built-in names in the UI language; a theme file keeps its own
      const char* shown = t.name;
      if (!strcmp(t.name, "Dark")) shown = tr("Dark", "Sombre");
      else if (!strcmp(t.name, "Light")) shown = tr("Light", "Clair");
      else if (!strcmp(t.name, "High contrast")) shown = tr("High contrast", "Contrasté");
      else if (!strcmp(t.name, "Night")) shown = tr("Night", "Nuit");
      else if (!strcmp(t.name, "Amber")) shown = tr("Amber", "Ambre");
      snprintf(out, n, "< %s >", shown);
      break;
    }
    case SOUND: snprintf(out, n, "%s", s.sound ? tr("yes", "oui") : tr("no", "non")); break;
    case SILENT: {
      // What still wakes the screen and sounds: everything, what is for me, nothing
      const char* v = s.wakeOn == WAKE_TO_ME ? tr("for me only", "pour moi") : s.wakeOn == WAKE_NEVER ? tr("on", "oui")
                                                                                                        : tr("off", "non");
      snprintf(out, n, "< %s >", v);
      break;
    }
    case SHARE_LOCATION: snprintf(out, n, "%s", s.shareLocation ? tr("yes", "oui") : tr("no", "non")); break;
    case LOCATION_BLUR: snprintf(out, n, "< %s >", PositionBlur::name(s.positionBlur)); break;
    case TELEMETRY: snprintf(out, n, "< %s >", telemetry::modeName(s.telemetryMode)); break;
    case AUTO_SHARE:
      if (s.autoAdvertMin) snprintf(out, n, tr("< every %u min >", "< %u min >"), (unsigned)s.autoAdvertMin);
      else snprintf(out, n, "< %s >", tr("off", "non"));
      break;
    case BACKUP:
    case RESTORE: {
      BackupService* b = app.services().backup;
      snprintf(out, n, "%s", b && b->available() ? ">" : tr("(no SD)", "(pas de SD)"));
      break;
    }
    case PHONE_MODE: snprintf(out, n, "%s", app.services().sys->companionInstalled() ? "Bluetooth >" : tr("(not installed)", "(non installé)")); break;
    case PACKETS:
    case SYSTEM: snprintf(out, n, ">"); break;
    case SETUP_AGAIN: snprintf(out, n, ">"); break;
    case TOUR: snprintf(out, n, ">"); break;
    case EXPORT: snprintf(out, n, "%s", app.services().sdFiles && app.services().backup && app.services().backup->available() ? ">" : tr("(no SD)", "(pas de SD)")); break;
    case MOTION: {
      const char* L[] = {tr("off", "non"), tr("wake", "réveil"), tr("wake + quiet", "réveil + muet")};
      if (!app.services().sys->hasMotionSensor()) snprintf(out, n, "%s", tr("(no sensor)", "(pas de capteur)"));
      else snprintf(out, n, "< %s >", L[s.motion < 3 ? s.motion : 2]);
      break;
    }
  }
}

void SettingsScreen::draw(App& app, lgfx::LovyanGFX& g) {
  _list.clamp(COUNT, LIST_VISIBLE_ROWS);
  char value[48];
  for (int i = 0; i < LIST_VISIBLE_ROWS && _list.top + i < COUNT; i++) {
    int k = _list.top + i;
    formatValue(app, k, value, sizeof(value));
    BackupService* b = app.services().backup;
    bool info = (k == RADIO_INFO) || ((k == BACKUP || k == RESTORE) && !(b && b->available())) ||
                (k == PHONE_MODE && !app.services().sys->companionInstalled());
    drawListRow(g, CONTENT_Y + 1 + i * LINE_H, label(k), value, k == _list.sel,
                info ? DIM : ACCENT, info);
  }
  drawScrollbar(g, _list.top, LIST_VISIBLE_ROWS, COUNT);
}
