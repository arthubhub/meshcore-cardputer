// Search ignoring case and accents (MESSAGING-14, batch B4). Included from test_drivers.cpp.
#include "../../core/drivers/TextMatch.h"

TEST(search_ignores_case_and_accents) {
  using namespace textmatch;
  char f[64];
  fold("Sébastien ÉTÉ Ærø Łódź Œuvre ß", f, sizeof(f));
  CHECK(!strcmp(f, "sebastien ete aro lodz ouvre s"));
  CHECK(contains("Sébastien", "seb"));
  CHECK(contains("Sébastien", "BAST"));
  CHECK(contains("Gaëlle 🦉", "gaelle"));
  CHECK(contains("#🦉Gaultier", "🦉"));      // other characters still match themselves
  CHECK(contains("FR78 BDRC TESTRLY", "bdrc"));
  CHECK(contains("anything", ""));
  CHECK(!contains("Bob", "alice"));
  CHECK(!contains("", "a"));
  // Cyrillic folds to lower case per code point, so a lowercase query finds a capitalised name.
  fold("АЛЕКСЕЙ Ёж", f, sizeof(f));
  CHECK(!strcmp(f, "алексей ёж"));
  CHECK(contains("Алексей", "ал"));
  CHECK(contains("Алексей", "ЛЕКС"));
  CHECK(contains("Ёлка", "ёЛк"));
  CHECK(!contains("Алексей", "олек"));
  // Mention highlighting uses the same folding now.
  CHECK(MentionText::sameName("Алексей", "алексей"));
  CHECK(MentionText::mentions("@[алексей] привет", "Алексей"));
  CHECK(!MentionText::mentions("@[борис] привет", "Алексей"));
  // × and ÷ are not letters: kept
  fold("2×3÷1", f, sizeof(f));
  CHECK(!strcmp(f, "2×3÷1"));
  // A small buffer is cut between characters
  fold("ééé🦉", f, 6);
  CHECK(!strcmp(f, "eee"));
  fold("🦉🦉", f, 6);
  CHECK(!strcmp(f, "🦉"));
  char s[16] = "Zoé🦉";
  dropLastChar(s);
  CHECK(!strcmp(s, "Zoé"));
  dropLastChar(s);
  CHECK(!strcmp(s, "Zo"));
  char e[1] = "";
  dropLastChar(e);
  CHECK(!e[0]);
}

TEST(fuzz_search_text) {
  using namespace textmatch;
  fuzz::Rng rng(0x5EA7);
  for (int it = 0; it < 30000; it++) {
    std::string a = fuzz::text(rng, 40), b = fuzz::text(rng, 8);
    if (it % 4 == 0) {   // raw bytes, broken UTF-8 included
      a.clear();
      for (int i = 0, n = (int)(rng.next() % 40); i < n; i++) a += (char)(1 + rng.next() % 255);
    }
    char f[24];
    const size_t n = fold(a.c_str(), f, sizeof(f));
    CHECK(n < sizeof(f) && strlen(f) == n);
    contains(a.c_str(), b.c_str());
    CHECK(contains(a.c_str(), a.substr(0, a.size() / 2).c_str()) || (unsigned char)a[a.size() / 2 ? a.size() / 2 - 1 : 0] >= 0x80);
    std::vector<char> buf(a.begin(), a.end());
    buf.push_back(0);
    dropLastChar(buf.data());
    CHECK(strlen(buf.data()) <= a.size());
  }
}
