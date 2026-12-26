#include "KeyLayouts.h"
#include "I18n.h"

// Russian JCUKEN on the physical QWERTY keyboard. Keep this table in sync with tools/fonts
// and its Unicode range: every UTF-8 letter here must be present in FontData.h.
static const KeyMapEntry RU_MAP[] = {
  {'`', "ё", "Ё"},
  {'q', "й", "Й"}, {'w', "ц", "Ц"}, {'e', "у", "У"}, {'r', "к", "К"}, {'t', "е", "Е"},
  {'y', "н", "Н"}, {'u', "г", "Г"}, {'i', "ш", "Ш"}, {'o', "щ", "Щ"}, {'p', "з", "З"},
  {'[', "х", "Х"}, {']', "ъ", "Ъ"},
  {'a', "ф", "Ф"}, {'s', "ы", "Ы"}, {'d', "в", "В"}, {'f', "а", "А"}, {'g', "п", "П"},
  {'h', "р", "Р"}, {'j', "о", "О"}, {'k', "л", "Л"}, {'l', "д", "Д"}, {';', "ж", "Ж"},
  {'\'', "э", "Э"},
  {'z', "я", "Я"}, {'x', "ч", "Ч"}, {'c', "с", "С"}, {'v', "м", "М"}, {'b', "и", "И"},
  {'n', "т", "Т"}, {'m', "ь", "Ь"}, {',', "б", "Б"}, {'.', "ю", "Ю"},
};

const KeyLayout KEY_LAYOUTS[] = {
  {"EN", "English", "Anglais", nullptr, 0},
  {"RU", "Russian", "Russe", RU_MAP, sizeof(RU_MAP) / sizeof(RU_MAP[0])},
};
const size_t KEY_LAYOUT_COUNT = sizeof(KEY_LAYOUTS) / sizeof(KEY_LAYOUTS[0]);
static_assert(KEY_LAYOUT_COUNT <= 8, "the enabled-layout mask in UiSettings is one byte");

KeyStroke keyLayoutNormalize(char key) {
  bool upper = (key >= 'A' && key <= 'Z') || key == '~' || key == '{' || key == '}' || key == ':' ||
               key == '"' || key == '<' || key == '>';
  if (key >= 'A' && key <= 'Z') key = (char)(key + 32);
  else {
    switch (key) {
      case '~': key = '`'; break;
      case '{': key = '['; break;
      case '}': key = ']'; break;
      case ':': key = ';'; break;
      case '"': key = '\''; break;
      case '<': key = ','; break;
      case '>': key = '.'; break;
      default: break;
    }
  }
  return {key, upper};
}

const char* keyLayoutForKey(size_t layout, char key) {
  if (layout >= KEY_LAYOUT_COUNT) return nullptr;
  const KeyLayout& l = KEY_LAYOUTS[layout];
  if (!l.map) return nullptr;   // identity layout: keep the physical ASCII key
  const KeyStroke stroke = keyLayoutNormalize(key);
  for (size_t i = 0; i < l.count; i++) {
    if (l.map[i].key == stroke.key) return stroke.upper ? l.map[i].upper : l.map[i].lower;
  }
  return nullptr;
}

uint8_t keyLayoutEnabledMask(uint8_t mask) {
  uint8_t valid = 1;   // Latin is always enabled
  for (size_t i = 1; i < KEY_LAYOUT_COUNT; i++) if (mask & (1u << i)) valid |= (uint8_t)(1u << i);
  return valid;
}

bool keyLayoutIsEnabled(uint8_t mask, size_t layout) {
  if (layout >= KEY_LAYOUT_COUNT) return false;
  return (keyLayoutEnabledMask(mask) & (1u << layout)) != 0;
}

size_t keyLayoutEnabledCount(uint8_t mask) {
  const uint8_t valid = keyLayoutEnabledMask(mask);
  size_t n = 0;
  for (size_t i = 0; i < KEY_LAYOUT_COUNT; i++) if (valid & (1u << i)) n++;
  return n;
}

size_t keyLayoutCurrent(uint8_t current, uint8_t mask) {
  const uint8_t valid = keyLayoutEnabledMask(mask);
  return current < KEY_LAYOUT_COUNT && (valid & (1u << current)) ? current : 0;
}

size_t keyLayoutNext(uint8_t current, uint8_t mask) {
  const uint8_t valid = keyLayoutEnabledMask(mask);
  const size_t start = keyLayoutCurrent(current, valid);
  for (size_t step = 1; step <= KEY_LAYOUT_COUNT; step++) {
    const size_t i = (start + step) % KEY_LAYOUT_COUNT;
    if (valid & (1u << i)) return i;
  }
  return 0;
}

const char* keyLayoutName(size_t layout) {
  if (layout >= KEY_LAYOUT_COUNT) return "";
  return i18n::french() ? KEY_LAYOUTS[layout].nameFr : KEY_LAYOUTS[layout].nameEn;
}

