#include "ShortcutsScreen.h"
#include "../Widgets.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

void ShortcutsScreen::show(const Screen* of) {
  _top = 0;
  _n = 0;
  if (!of) return;
  utf8Copy(_of, sizeof(_of), of->title());
  _text = of->wantsText();
  _n = HelpLine::split(of->help(), _items, MAX - 4);
  // The convention, the same on every screen
  auto add = [&](const char* key, const char* action) {
    if (_n >= MAX) return;
    for (int i = 0; i < _n; i++) {
      if (!strcmp(_items[i].key, key)) return;   // the screen already says it
    }
    snprintf(_items[_n].key, sizeof(_items[_n].key), "%s", key);
    snprintf(_items[_n].action, sizeof(_items[_n].action), "%s", action);
    _n++;
  };
  add(_text ? "Fn+; Fn+." : "; .", tr("up / down", "haut / bas"));
  add(_text ? "Fn+, Fn+/" : ", /", tr("left / right", "gauche / droite"));
  add(_text ? "Fn+`" : "`", tr("back", "retour"));
  add("Fn+H", tr("this list", "cette liste"));
}

bool ShortcutsScreen::onKey(App&, const KeyEvent& e) {
  const int rows = LIST_VISIBLE_ROWS - 1;
  if (e.code == KeyCode::Up && _top > 0) _top--;
  else if (e.code == KeyCode::Down && _top + rows < _n) _top++;
  else return e.code != KeyCode::Esc;
  return true;
}

void ShortcutsScreen::draw(App&, lgfx::LovyanGFX& g) {
  int y = CONTENT_Y + 1;
  g.setFont(&fontSmall);
  g.setTextColor(DIM);
  char head[48];
  snprintf(head, sizeof(head), tr("On \"%s\"%s", "Sur « %s »%s"), _of, _text ? tr(" (typing)", " (saisie)") : "");
  g.drawString(head, MARGIN, y + 2);
  y += LINE_H;
  const int rows = LIST_VISIBLE_ROWS - 1;
  g.setFont(&fontText);
  for (int r = 0; r < rows && _top + r < _n; r++) {
    const HelpItem& it = _items[_top + r];
    // The ` key is printed "esc" on the Cardputer (and the backtick hardly shows in this font)
    char key[24];
    size_t o = 0;
    for (const char* k = it.key; *k && o + 4 < sizeof(key); k++) {
      if (*k == '`') { memcpy(key + o, "esc", 3); o += 3; }
      else key[o++] = *k;
    }
    key[o] = 0;
    g.setTextColor(ACCENT);
    g.drawString(key, MARGIN, y);
    g.setTextColor(FG);
    char shown[48];
    fitText(g, it.action, SCREEN_W - 2 * MARGIN - 78, shown, sizeof(shown));
    g.drawString(shown, MARGIN + 78, y);
    y += LINE_H;
  }
  if (_n > rows) drawScrollbar(g, _top, rows, _n);
}
