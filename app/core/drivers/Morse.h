#pragma once
// Morse playback (UX-15): a message played as beeps. International Morse (ITU-R M.1677), letters, digits and common
// punctuation; accented letters are played as their base letter, anything else is skipped. Timing on the PARIS standard:
// a dot is one unit, a dash three, one unit between signals, three between letters, seven between words.
// Portable, unit-tested; App ticks the player and beeps through SystemService.
#include <stddef.h>
#include <stdint.h>

class Morse {
public:
  // The code of a character ("..." for 's'), nullptr when it has none
  static const char* code(char c);
};

class MorsePlayer {
public:
  static constexpr uint16_t UNIT_MS = 80;   // 15 words per minute

  void start(const char* text, uint32_t nowMs);
  void stop() { _active = false; }
  bool active() const { return _active; }
  // Each loop: true when a beep starts now, for `toneMs`
  bool poll(uint32_t nowMs, uint16_t& toneMs);

private:
  bool nextSignal(char& sig, uint32_t& gapUnits);
  char _text[161] = {};
  size_t _pos = 0;          // the character being played
  const char* _code = nullptr;
  bool _active = false;
  uint32_t _nextMs = 0;
};
