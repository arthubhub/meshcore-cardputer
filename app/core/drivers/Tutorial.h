#pragma once
// The interactive tour (UX-18): cards over the real screens, each asking for one key. A "read" card waits for Enter
// (which it keeps: it does not reach the screen); a "do" card lets the key through to the screen and moves on once
// the right key was pressed. Fn+Q leaves at any time. Portable, unit-tested; App feeds it and draws the card.
#include "../Keys.h"
#include <stdint.h>

class Tutorial {
public:
  struct Step {
    bool read;               // true: a card to read, Enter goes on
    KeyCode code;            // "do" cards: the key to press (as the screen sees it: ; . , / ` already arrows / Esc)
    char ch;                 // KeyCode::Char: the letter
    bool fn;                 // with Fn
    const char* en[2];
    const char* fr[2];
  };
  enum class Result : uint8_t { PASS, KEEP };   // whether the key still goes to the screen

  void start() { _active = true; _step = 0; }
  void stop() { _active = false; }
  bool active() const { return _active; }
  int step() const { return _step; }
  static int count();
  const Step& current() const;
  const char* line(int i) const;            // the card's two lines, in the UI language

  // A key, raw and as the screen will see it. KEEP: the tour used it (a read card, or Fn+Q).
  Result before(const KeyEvent& raw, const KeyEvent& seen);
  // After the screen had it: a "do" card moves on when it was its key
  void after(const KeyEvent& raw, const KeyEvent& seen);

private:
  bool matches(const KeyEvent& raw, const KeyEvent& seen) const;
  void next();
  bool _active = false;
  int _step = 0;
  bool _pendingMatch = false;
};
