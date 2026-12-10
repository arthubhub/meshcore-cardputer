#pragma once
// First-start setup (UX-1): language, where the Cardputer is (from the GPS, or chosen from a list), what follows from
// it (the legal radio preset, the time zone and summer time, all editable), the name on the mesh, then the offer of the
// tour (UX-18). Opened by the firmware when there were no settings yet, and from Settings > First-start setup.
#include "../App.h"
#include "../Widgets.h"
#include "SettingsScreens.h"

class SetupScreen : public Screen {
public:
  explicit SetupScreen(TextInputScreen& input) : _input(input) {}

  const char* title() const override;
  const char* help() const override;
  void onEnter(App& app) override;
  void onResume(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

  enum Step : uint8_t { LANGUAGE, PLACE, LIST, CHECK, NAME, DONE };
  Step step() const { return _step; }

private:
  enum Row : uint8_t { ROW_PLACE, ROW_RADIO, ROW_TIMEZONE, ROW_SUMMER, ROW_COUNT };
  void usePlace(int place);                 // its preset, time zone and summer time into the draft
  void useLongitude(double lon);            // outside every place: the time zone from the longitude
  void finish(App& app, bool tour);
  static void onNameDone(App& app, const char* text, void* ctx);
  void drawLanguage(lgfx::LovyanGFX& g);
  void drawPlace(App& app, lgfx::LovyanGFX& g);
  void drawList(lgfx::LovyanGFX& g);
  void drawCheck(lgfx::LovyanGFX& g);
  void drawDone(lgfx::LovyanGFX& g);

  TextInputScreen& _input;
  Step _step = LANGUAGE;
  UiSettings _draft;
  int _place = -1;                          // places::at() index, -1: none
  bool _fromGps = false;                    // the place came from the GPS (not chosen)
  bool _guessedOutside = false;             // a GPS fix outside every place
  ListState _list;
  int _row = 0;
  uint32_t _lastTick = 0;
};
