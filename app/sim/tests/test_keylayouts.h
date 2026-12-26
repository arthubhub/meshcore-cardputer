// Keyboard layout data and the shared Shift handling. Included from test_drivers.cpp.
#include "../../core/KeyLayouts.h"

TEST(key_layout_maps_russian_with_shift) {
  CHECK_EQ(KEY_LAYOUT_COUNT, 2u);
  CHECK(!strcmp(KEY_LAYOUTS[0].code, "EN"));
  CHECK(KEY_LAYOUTS[0].map == nullptr && KEY_LAYOUTS[0].count == 0);
  CHECK(!strcmp(KEY_LAYOUTS[1].code, "RU"));
  CHECK_EQ(KEY_LAYOUTS[1].count, 33u);
  const char* physical = "`qwertyuiop[]asdfghjkl;'zxcvbnm,.";
  static const char* const lower[] = {
      "ё", "й", "ц", "у", "к", "е", "н", "г", "ш", "щ", "з", "х", "ъ", "ф", "ы", "в", "а",
      "п", "р", "о", "л", "д", "ж", "э", "я", "ч", "с", "м", "и", "т", "ь", "б", "ю"};
  static const char* const upper[] = {
      "Ё", "Й", "Ц", "У", "К", "Е", "Н", "Г", "Ш", "Щ", "З", "Х", "Ъ", "Ф", "Ы", "В", "А",
      "П", "Р", "О", "Л", "Д", "Ж", "Э", "Я", "Ч", "С", "М", "И", "Т", "Ь", "Б", "Ю"};
  CHECK_EQ(strlen(physical), 33u);
  for (size_t i = 0; i < 33; i++) {
    const char* lo = keyLayoutForKey(1, physical[i]);
    if (!lo || strcmp(lo, lower[i]) != 0) printf("  RU key '%c': lower got '%s' want '%s'\n", physical[i], lo ? lo : "(null)", lower[i]);
    CHECK(lo && !strcmp(lo, lower[i]));
    if (physical[i] >= 'a' && physical[i] <= 'z') {
      const char* up = keyLayoutForKey(1, (char)(physical[i] - 32));
      CHECK(up && !strcmp(up, upper[i]));
      const KeyStroke s = keyLayoutNormalize((char)(physical[i] - 32));
      CHECK_EQ(s.key, physical[i]);
      CHECK(s.upper);
    }
  }
  // Shifted punctuation belongs to the physical keyboard, not to Russian: it selects the upper letter.
  const char* shifted[] = {"~", "{", "}", ":", "\"", "<", ">"};
  const char* shiftedWant[] = {"Ё", "Х", "Ъ", "Ж", "Э", "Б", "Ю"};
  for (int i = 0; i < 7; i++) {
    const char* got = keyLayoutForKey(1, shifted[i][0]);
    CHECK(got && !strcmp(got, shiftedWant[i]));
  }
  // Digits and keys absent from the map keep the physical ASCII key; Latin is the identity layout.
  CHECK(keyLayoutForKey(1, '1') == nullptr);
  CHECK(keyLayoutForKey(1, '-') == nullptr);
  CHECK(keyLayoutForKey(0, 'q') == nullptr);
  CHECK(!keyLayoutForKey(9, 'q'));
  const Lang prev = i18n::current;
  i18n::set(LANG_EN); CHECK(!strcmp(keyLayoutName(1), "Russian"));
  i18n::set(LANG_FR); CHECK(!strcmp(keyLayoutName(1), "Russe"));
  i18n::set(prev);
}

TEST(keyboard_layout_enabled_mask_and_cycle) {
  CHECK_EQ(keyLayoutEnabledMask(0), 1);                 // Latin is always on
  CHECK_EQ(keyLayoutEnabledMask(0xFC), 1);              // unknown bits are dropped
  CHECK_EQ(keyLayoutEnabledMask(0xFE), 3);              // known bit 1 (RU) is kept, Latin is forced
  CHECK_EQ(keyLayoutEnabledMask(0xFD), 1);              // Latin bit is forced, RU stays off
  CHECK_EQ(keyLayoutEnabledCount(1), 1u);
  CHECK_EQ(keyLayoutEnabledCount(3), 2u);
  CHECK_EQ(keyLayoutCurrent(1, 1), 0u);                 // stored RU, but RU disabled: fall back to Latin
  CHECK_EQ(keyLayoutCurrent(9, 3), 0u);                 // corrupt index: English
  CHECK_EQ(keyLayoutCurrent(1, 3), 1u);
  CHECK_EQ(keyLayoutNext(0, 1), 0u);                    // nothing else to switch to
  CHECK_EQ(keyLayoutNext(0, 3), 1u);
  CHECK_EQ(keyLayoutNext(1, 3), 0u);
  CHECK_EQ(keyLayoutNext(1, 0xFC), 0u);                 // RU no longer enabled: only Latin
}
