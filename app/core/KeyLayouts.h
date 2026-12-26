#pragma once
// Keyboard layouts for text-entry screens. A layout is data: a code shown in the status bar,
// a name in English and French, and a table from the physical QWERTY key to UTF-8 letters.
// Latin (the identity layout, index 0) is always enabled; other layouts can be enabled in Settings.
#include <stddef.h>
#include <stdint.h>

struct KeyMapEntry {
  char key;             // physical key after keyLayoutNormalize()
  const char* lower;    // UTF-8 letter without Shift
  const char* upper;    // UTF-8 letter with Shift
};

struct KeyLayout {
  const char* code;     // short indicator: "EN", "RU"...
  const char* nameEn;
  const char* nameFr;
  const KeyMapEntry* map;   // nullptr for the identity (Latin) layout
  size_t count;
};

// Defined in KeyLayouts.cpp. Entry 0 is Latin and must stay the identity layout.
extern const KeyLayout KEY_LAYOUTS[];
extern const size_t KEY_LAYOUT_COUNT;

// Separates the physical Shift handling from the layout: "{" is Shift+"[" for every layout.
struct KeyStroke {
  char key;
  bool upper;
};
KeyStroke keyLayoutNormalize(char key);

// The UTF-8 letter for a physical key in the layout, or nullptr to keep the physical ASCII key.
const char* keyLayoutForKey(size_t layout, char key);

// Enabled layouts are a bit mask: bit i stands for KEY_LAYOUTS[i]. Bit 0 is always set.
uint8_t keyLayoutEnabledMask(uint8_t mask);
bool keyLayoutIsEnabled(uint8_t mask, size_t layout);
size_t keyLayoutEnabledCount(uint8_t mask);
// The active layout after validating a stored value, and the next enabled layout (cyclic).
size_t keyLayoutCurrent(uint8_t current, uint8_t mask);
size_t keyLayoutNext(uint8_t current, uint8_t mask);
// Name in the current UI language.
const char* keyLayoutName(size_t layout);

