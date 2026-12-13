#pragma once
#include "../App.h"
#include "../Widgets.h"
#include "MessagingScreens.h"
#include "../drivers/HeadingFilter.h"

// "850" "m" / "2.35" "km": the number and its unit apart
void formatDistance(double m, char* value, size_t n, const char** unit);

// Compass towards a contact: arrow, distance, bearing, age of the contact's position.
// No magnetometer on the Cardputer: the arrow is relative to the direction of travel when
// moving (GPS course, through HeadingFilter), otherwise north is up.
class CompassScreen : public Screen {
public:
  void setTarget(const ConvKey& key) { _target = key; }

  const char* title() const override { return tr("Compass", "Boussole"); }
  const char* help() const override { return tr(",/ contact  M write  ` back", ",/ contact  M écrire  ` retour"); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

  void setChat(ChatScreen* chat) { _chat = chat; }
  bool headingUp() const { return _heading.headingUp(); }

private:
  bool pickTarget(App& app, int step, ContactView& out);   // step 0: current (or first)
  HeadingFilter _heading;
  ConvKey _target;
  ChatScreen* _chat = nullptr;
  uint32_t _lastRefresh = 0;
};

class GpsScreen : public Screen {
public:
  explicit GpsScreen(CompassScreen& compass) : _compass(compass) {}
  const char* title() const override { return "GPS"; }
  const char* help() const override { return tr("A:advert+pos B:compass T:track R:restart", "A:annonce+pos B:boussole T:trace R:redém."); }
  bool onKey(App& app, const KeyEvent& e) override;
  bool tick(App& app) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  static constexpr int ROWS = 11;
  CompassScreen& _compass;
  ConfirmPress _confirm;
  int _top = 0;                // first row shown (;. scroll: sun and magnetic north are below)
  uint32_t _lastRefresh = 0;
};
