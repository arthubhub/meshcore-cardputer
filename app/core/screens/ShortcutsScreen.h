#pragma once
// Every key of the screen underneath, one per line, and the navigation convention (UX-2). Fn+H from any screen opens
// it (App::handleKey); it reads the screen's own help line, so a new screen needs nothing more.
#include "../App.h"
#include "../drivers/HelpLine.h"

class ShortcutsScreen : public Screen {
public:
  void show(const Screen* of);
  const char* title() const override { return tr("Keys", "Touches"); }
  const char* help() const override { return tr(";. scroll  ` back", ";. défiler  ` retour"); }
  bool onKey(App& app, const KeyEvent& e) override;
  void draw(App& app, lgfx::LovyanGFX& g) override;

private:
  static constexpr int MAX = 16;
  HelpItem _items[MAX];
  int _n = 0;
  int _top = 0;
  char _of[32] = {};
  bool _text = false;          // the screen underneath takes text: arrows and Esc need Fn
};
