#include "Morse.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
const char* const LETTERS[26] = {".-",   "-...", "-.-.", "-..",  ".",   "..-.", "--.",  "....", "..",
                                 ".---", "-.-",  ".-..", "--",   "-.",  "---",  ".--.", "--.-", ".-.",
                                 "...",  "-",    "..-",  "...-", ".--", "-..-", "-.--", "--.."};
const char* const DIGITS[10] = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."};
struct Punct { char c; const char* code; };
const Punct PUNCT[] = {{'.', ".-.-.-"}, {',', "--..--"}, {'?', "..--.."}, {'\'', ".----."}, {'!', "-.-.--"},
                       {'/', "-..-."},  {'(', "-.--."},  {')', "-.--.-"}, {'&', ".-..."},  {':', "---..."},
                       {';', "-.-.-."}, {'=', "-...-"},  {'+', ".-.-."},  {'-', "-....-"}, {'"', ".-..-."},
                       {'@', ".--.-."}};

// The base letter of a Latin-1 accented letter in UTF-8 (é -> e), 0 if none
char baseLetter(unsigned char lead, unsigned char next) {
  if (lead != 0xC3) return 0;
  static const char* const MAP = "aaaaaaaceeeeiiiidnooooo/ouuuuyps";   // U+00E0..U+00FF
  if (next >= 0xA0 && next <= 0xBF) return MAP[next - 0xA0];
  if (next >= 0x80 && next <= 0x9F) return MAP[next - 0x80];          // capitals U+00C0..U+00DF
  return 0;
}
}  // namespace

const char* Morse::code(char c) {
  c = (char)tolower((unsigned char)c);
  if (c >= 'a' && c <= 'z') return LETTERS[c - 'a'];
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  for (const Punct& p : PUNCT) {
    if (p.c == c) return p.code;
  }
  return nullptr;
}

void MorsePlayer::start(const char* text, uint32_t nowMs) {
  // Kept as plain ASCII: accented letters become their base letter, other multi-byte characters a space
  size_t o = 0;
  for (const unsigned char* p = (const unsigned char*)text; *p && o + 1 < sizeof(_text); p++) {
    if (*p < 0x80) { _text[o++] = (char)*p; continue; }
    const char b = p[1] ? baseLetter(p[0], p[1]) : 0;
    _text[o++] = b && b != '/' ? b : ' ';
    while ((p[1] & 0xC0) == 0x80) p++;
  }
  _text[o] = 0;
  _pos = 0;
  _code = nullptr;
  _active = o > 0;
  _nextMs = nowMs;
}

bool MorsePlayer::nextSignal(char& sig, uint32_t& gapUnits) {
  // The next dot or dash, and the silence after it
  while (true) {
    if (_code && *_code) {
      sig = *_code++;
      gapUnits = 1;
      if (!*_code) {                         // the end of a letter: three units, seven before a word
        size_t k = _pos;
        bool word = false;
        while (_text[k] && !Morse::code(_text[k])) {
          if (_text[k] == ' ') word = true;
          k++;
        }
        gapUnits = word ? 7 : 3;
      }
      return true;
    }
    while (_text[_pos] && !Morse::code(_text[_pos])) _pos++;
    if (!_text[_pos]) return false;
    _code = Morse::code(_text[_pos++]);
  }
}

bool MorsePlayer::poll(uint32_t nowMs, uint16_t& toneMs) {
  if (!_active || (int32_t)(nowMs - _nextMs) < 0) return false;
  char sig;
  uint32_t gap;
  if (!nextSignal(sig, gap)) {
    _active = false;
    return false;
  }
  const uint32_t on = sig == '-' ? 3u * UNIT_MS : UNIT_MS;
  toneMs = (uint16_t)on;
  _nextMs = nowMs + on + gap * UNIT_MS;
  return true;
}
