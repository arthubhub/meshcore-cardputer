#pragma once
#include "../App.h"
#include "../Widgets.h"

// Safety (batch D): the SOS beacon (SECURITY-5) and the check-in (SECURITY-6), page "Safety" of the home screen (O).
// Enter on the SOS row starts it (twice: never by accident) or stops it (once).
class SafetyScreen : public Screen {
public:
  enum Row { SOS, EVERY, FAVOURITES, CHANNEL, CHECK_IN, ROWS };
  const char* title() const override { return tr("Safety", "Sécurité"); }
  const char* help() const override;
  void onEnter(App& app) override { _sel = 0; (void)app; }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  void stepChannel(App& app, int delta);
  int _sel = 0;
  uint32_t _armedUntil = 0;
  uint32_t _lastRefresh = 0;
};

// Home page summary: SOS on / off, check-in
void safetySummary(App& app, char l[3][48]);
