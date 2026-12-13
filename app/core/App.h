#pragma once
// UI application: screen stack, status bar, key routing, redraw scheduling.
// Portable: runs unchanged on the Cardputer and in the simulator.
#include "I18n.h"
#include "drivers/Tutorial.h"
#include "drivers/Morse.h"
#include "drivers/AutoAdvert.h"
#include "drivers/BatteryEstimator.h"
#include "drivers/GpxTrack.h"
#include "drivers/RadioTools.h"
#include "Keys.h"
#include "Services.h"
#include "Theme.h"

class App;

class Screen {
public:
  virtual ~Screen() {}
  virtual const char* title() const = 0;
  // Key hint shown on the bottom line (UTF-8, Latin-1 range).
  virtual const char* help() const { return tr("` back", "` retour"); }
  // true: the screen receives raw characters (text entry), arrows need Fn.
  virtual bool wantsText() const { return false; }
  virtual void onEnter(App&) {}    // pushed (opened)
  virtual void onResume(App&) {}   // visible again after the screen above was closed
  // Return true if the key was consumed. Esc not consumed => App pops the screen.
  virtual bool onKey(App&, const KeyEvent&) { return false; }
  // Draw the content area: y in [theme::CONTENT_Y, theme::CONTENT_Y + theme::CONTENT_H).
  virtual void draw(App&, lgfx::LovyanGFX& g) = 0;
  // Called every loop; return true to request a redraw (e.g. live data changed).
  virtual bool tick(App&) { return false; }
  // Mesh event (new message, delivery...). Return true if the screen handled it itself;
  // otherwise the App shows a notification banner.
  virtual bool onEvent(App&, const MeshEvent&) { return false; }
};

class App {
public:
  static constexpr int MAX_DEPTH = 8;

  App(Services svc, lgfx::LovyanGFX& canvas) : _svc(svc), _g(canvas) {}

  void begin(Screen* root);
  // A key pressed outside handleKey (the one that wakes the screen): the check-in counts it too
  void noteActivity();
  const BatteryEstimator& battery() const { return _battery; }
  // An accelerometer event (HARDWARE-1, core/drivers/MotionDetector): true when the screen should wake
  bool motion(uint8_t event);
  // GPS track to the SD card (MAP-1): start (false + msg when it cannot), stop, and how it goes
  bool startTrack(char* msg, size_t n);
  void stopTrack();
  const TrackRecorder& track() const { return _track; }
  const char* trackPath() const { return _gpx.path(); }
  // Exports to the SD card (CONNECTIVITY-6): /export/contacts.csv and /export/messages/*.txt. msg: the result
  bool exportToSd(char* msg, size_t n);
  // Range test against a repeater in direct range (RADIO-3): a probe every intervalS, a CSV line each on the SD card
  // person: the probe is a telemetry request (it must allow us: Settings > Telemetry to), not a trace through a repeater
  bool startRange(const ConvKey& node, const char* name, uint8_t intervalS, char* msg, size_t n, bool person = false);
  void stopRange();
  const RangeTest& range() const { return _range; }
  const ConvKey& rangeNode() const { return _rangeNode; }
  const char* rangeName() const { return _rangeName; }
  bool rangeLogged() const { return _rangePath[0] != 0; }
  double rangeDistance() const { return _rangeDist; }   // m, -1 unknown
  // Drawn on the map: the track being (or last) recorded, and the range test's probes where they were sent from
  const MapPoints& trail() const { return _trail; }
  const MapPoints& coverage() const { return _coverage; }
  // Feed one key press. Returns true if it caused a redraw request.
  void handleKey(const KeyEvent& raw);
  // Call often. Returns true if the canvas was redrawn this call (caller then pushes it to the panel).
  bool loop();

  void push(Screen* s);
  void pop();
  Screen* top() const { return _depth ? _stack[_depth - 1] : nullptr; }
  void invalidate() { _dirty = true; }

  Services& services() { return _svc; }
  uint32_t now() { return _svc.sys->millis(); }

  void drawAll();

  // Banner over the top of the content area, for `ms` milliseconds.
  void notify(const char* title, const char* text, uint32_t ms = 2500);
  bool bannerVisible() { return _bannerUntil && (int32_t)(now() - _bannerUntil) < 0; }
  // Mesh events only, no drawing (used while the screen is off). Returns true if any.
  bool pollEvents();
  // The UI themes: built-in ones and the files of the SD card (read by loadThemes, at begin())
  const ThemeCatalog& themes() const { return _themes; }
  void loadThemes();
  void applyTheme();                          // the theme of the settings, when it changed
  // An event since the last call deserved waking the screen (NotifyPolicy and the silent mode); clears the request
  bool takeWakeRequest() { bool w = _wake; _wake = false; return w; }
  // The sound of an event shown by a screen itself (a message in the open conversation), if the silent mode allows it
  void chime(const MeshEvent& ev, SoundKind kind);
  // Plays a text in Morse (UX-15); any key stops it
  void playMorse(const char* text) { _morse.start(text, now()); }
  // The interactive tour (UX-18): back to the home screen, then cards over the real screens
  void startTutorial();
  bool tutorialActive() const { return _tutorial.active(); }
  int tutorialStep() const { return _tutorial.step(); }
  // The first-start setup (UX-1): registered by the firmware; opened at the first start and from Settings
  void setSetupScreen(Screen* s) { _setup = s; }
  void startSetup() { if (_setup) push(_setup); }
  void popToRoot() { while (_depth > 1) pop(); }
  bool morsePlaying() const { return _morse.active(); }

private:
  void drawStatusBar();
  void drawHelpLine();
  void drawBanner();
  void drawTutorialCard();

  Services _svc;
  lgfx::LovyanGFX& _g;
  Screen* _stack[MAX_DEPTH] = {};
  int _depth = 0;
  bool _dirty = true;
  uint32_t _lastStatusDraw = 0;
  uint32_t _bannerUntil = 0;
  bool _wake = false;
  ThemeCatalog _themes;
  char _themeWanted[16] = "";        // the setting last applied (a missing theme falls back to Dark once)
  char _bannerTitle[32] = {};
  char _bannerText[64] = {};
  MorsePlayer _morse;                // UX-15
  Tutorial _tutorial;                // UX-18
  Screen* _setup = nullptr;          // UX-1
  AutoAdvert _autoAdvert;            // MAP-3, checked with the mesh events (screen on or off)
  uint32_t _lastAutoCheck = 0;
  uint32_t _lastKeyMs = 0;          // check-in (SECURITY-6): the last key pressed
  uint32_t _lastAskMs = 0;          // "Are you OK?" beeps
  uint32_t _lastBatteryMs = 0;
  BatteryEstimator _battery;        // POWER-4: time left from the trend
  TrackRecorder _track;             // MAP-1
  MapPoints _trail;                 // MAP-1 breadcrumb
  MapPoints _coverage;              // RADIO-3 dots
  RangeTest _range;                 // RADIO-3
  ConvKey _rangeNode;
  char _rangeName[32] = {};
  bool _rangePerson = false;
  char _rangePath[64] = {};
  uint32_t _rangeOff = 0;
  double _rangeDist = -1;
  void runRange();
  GpxFile _gpx;
  uint32_t _lastTrackMs = 0;
  void runTrack();
  bool runSafety();                 // SOS beacon and check-in (batch D), from pollEvents; true: one went
};
