#include "KeyNames.h"
#include <string.h>

bool parseKeyName(const char* k, KeyEvent& e) {
  e = KeyEvent();
  for (;;) {
    if (!strncmp(k, "fn+", 3) && k[3]) { e.mods |= MOD_FN; k += 3; }
    else if (!strncmp(k, "shift+", 6) && k[6]) { e.mods |= MOD_SHIFT; k += 6; }
    else if (!strncmp(k, "ctrl+", 5) && k[5]) { e.mods |= MOD_CTRL; k += 5; }
    else if (!strncmp(k, "alt+", 4) && k[4]) { e.mods |= MOD_ALT; k += 4; }
    else break;
  }
  if (!strcmp(k, "enter")) e.code = KeyCode::Enter;
  else if (!strcmp(k, "esc")) e.code = KeyCode::Esc;
  else if (!strcmp(k, "bksp")) e.code = KeyCode::Backspace;
  else if (!strcmp(k, "tab")) e.code = KeyCode::Tab;
  else if (!strcmp(k, "up")) e.code = KeyCode::Up;
  else if (!strcmp(k, "down")) e.code = KeyCode::Down;
  else if (!strcmp(k, "left")) e.code = KeyCode::Left;
  else if (!strcmp(k, "right")) e.code = KeyCode::Right;
  else if (!strcmp(k, "space")) { e.code = KeyCode::Char; e.ch = ' '; }
  else if (k[0] && !k[1]) {
    e.code = KeyCode::Char;
    e.ch = k[0];
    // Same translation as the hardware driver: Fn + arrow-printed keys = arrows, Fn + ` = Esc
    if (e.mods & MOD_FN) {
      KeyEvent n = toNavigation(e);
      n.mods = e.mods;
      e = n;
    } else if ((e.mods & MOD_SHIFT) && e.ch >= 'a' && e.ch <= 'z') {
      e.ch -= 32;
    }
  } else {
    return false;
  }
  return true;
}
