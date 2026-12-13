#pragma once
#include "../App.h"
#include "../Widgets.h"
#include "../drivers/RadioTools.h"

// Range test (RADIO-3): probes of a repeater in direct range every 10 / 30 / 60 s, both directions' SNR, the distance,
// a CSV log on the SD card. Enter starts / stops, , / change the interval. Opened with G in Nearby repeaters.
class RangeTestScreen : public Screen {
public:
  void show(const ConvKey& node, const char* name, bool person = false);
  const char* title() const override { return tr("Range test", "Test de portée"); }
  const char* help() const override { return tr("Enter: start/stop  ,/: every", "Entrée : départ/arrêt  ,/ : période"); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  ConvKey _node;
  char _name[32] = {};
  uint8_t _interval = 30;
  bool _person = false;
  uint32_t _lastRefresh = 0;
};

// Signal finder (RADIO-1): the signal of one node, packet by packet, as a gauge with its peak, the last minute as bars,
// and a beep that gets faster and higher as it gets stronger. P provokes an answer (a probe). Opened with F.
class SignalScreen : public Screen {
public:
  void show(const ConvKey& node, const char* name);
  const char* title() const override { return tr("Signal finder", "Chercheur de signal"); }
  const char* help() const override { return tr("P: probe  B: beep on/off", "P : sonder  B : bip oui/non"); }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;
  const SignalHistory& history() const { return _h; }   // for the tests

private:
  void collect(App& app);
  ConvKey _node;
  char _name[32] = {};
  SignalHistory _h;
  uint32_t _seenSeq = 0, _probeTag = 0;
  bool _beep = true, _probing = false;
  uint32_t _lastBeep = 0, _lastRefresh = 0;
};

RangeTestScreen& rangeTestScreen();
SignalScreen& signalScreen();
