#pragma once
#include "../App.h"
#include "../Widgets.h"

// Administration of a repeater or room server (MESSAGING-4, batch C): password, then its status (battery, uptime,
// packets, airtime, noise), the neighbours it hears, clock sync, advert, restart (R twice). The password is typed here
// and never stored. Opened with L on a repeater (Nearby repeaters, or its contact sheet).
class RepeaterAdminScreen;
RepeaterAdminScreen& repeaterAdminScreen();

class RepeaterAdminScreen : public Screen {
public:
  void show(const ConvKey& node, const char* name);
  const char* title() const override { return _title; }
  const char* help() const override;
  bool wantsText() const override { return _typing; }
  void onEnter(App& app) override;
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void ask(App& app, uint8_t what);
  void command(App& app, const char* cli, const char* what);
  ConvKey _node;
  char _name[32] = {};
  char _title[40] = {};
  char _password[32] = {};
  bool _typing = true;
  bool _neighbours = false;       // N: the neighbours instead of the status
  int _top = 0;
  uint32_t _rebootArmedUntil = 0;
  uint32_t _lastRefresh = 0;
};
