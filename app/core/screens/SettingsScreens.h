#pragma once
#include "RadioScreens.h"
#include "../App.h"
#include "../Widgets.h"

// Single-line text entry (UTF-8). Enter validates, Fn+` cancels, Alt+letter types accents.
class TextInputScreen : public Screen {
public:
  using DoneFn = void (*)(App& app, const char* text, void* ctx);

  // Prepares the screen; call before App::push().
  void setup(const char* title, const char* initial, size_t maxBytes, DoneFn done, void* ctx);
  // A passphrase (SECURITY-1): shown as stars, wiped from memory once used. Call after setup().
  void setMasked(bool on) { _masked = on; }

  const char* title() const override { return _title; }
  const char* help() const override { return tr("Enter ok  Fn+` cancel  Alt+e é è ê", "Entrée ok  Fn+` annuler  Alt+e é è ê"); }
  bool wantsText() const override { return true; }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  const char* _title = "";
  char _buf[96] = {};
  size_t _max = 31;
  DoneFn _done = nullptr;
  void* _ctx = nullptr;
  bool _cursorOn = true;
  bool _masked = false;
  uint32_t _lastBlink = 0;
};

class SystemScreen : public Screen {
public:
  const char* title() const override { return tr("System", "Système"); }
  const char* help() const override { return tr("; . scroll  ` back", "; . défiler  ` retour"); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;
private:
  ListState _list;
  uint32_t _lastRefresh = 0;
};

class PacketsScreen;

// Keyboard layouts available to text-entry screens (core/KeyLayouts): Latin is always on, the other
// layouts are opt-in. The current layout still cycles with Ctrl+Space on any wantsText() screen.
class LayoutsScreen : public Screen {
public:
  const char* title() const override { return tr("Keyboard layouts", "Claviers"); }
  const char* help() const override;
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void toggle(App& app, size_t index);
  ListState _list;
  uint8_t _mask = 1;
};

class SettingsScreen : public Screen {
public:
  SettingsScreen(TextInputScreen& input, SystemScreen& system, PacketsScreen& packets)
    : _input(input), _system(system), _packets(packets), _radioCustom(input), _radioPresets(_radioCustom) {}
  const char* title() const override { return tr("Settings", "Réglages"); }
  const char* help() const override { return tr(";. select  ,/ change  Enter: edit", ";. choisir  ,/ changer  Entrée: modif."); }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

  enum Item { LANGUAGE, NAME, RADIO, RADIO_INFO, TX_POWER, REGION, PATH_ID, TIMEZONE, SUMMER_TIME, SCREEN_TIMEOUT, BRIGHTNESS, SAVER, THEME, SOUND,
              SILENT, SHARE_LOCATION, LOCATION_BLUR, AUTO_SHARE, TELEMETRY, BACKUP, RESTORE, PACKETS, PHONE_MODE, SYSTEM, SETUP_AGAIN, TOUR, MOTION, EXPORT,
              LAYOUTS, COUNT };

private:
  void change(App& app, int item, int delta);
  void formatValue(App& app, int item, char* out, size_t n);
  static void onNameDone(App& app, const char* text, void* ctx);
  static void onRegionDone(App& app, const char* text, void* ctx);
  static void onBackupPass(App& app, const char* text, void* ctx);
  static void onRestorePass(App& app, const char* text, void* ctx);

  TextInputScreen& _input;
  SystemScreen& _system;
  PacketsScreen& _packets;
  LayoutsScreen _layouts;
  RadioCustomScreen _radioCustom;      // the radio screens belong to the settings
  RadioPresetScreen _radioPresets;
  ListState _list;
  uint32_t _confirmUntil = 0;
  int _confirmItem = -1;
};
