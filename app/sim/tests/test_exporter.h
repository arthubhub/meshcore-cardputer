// Exports to the SD card (CONNECTIVITY-6, batch F2). Included from test_drivers.cpp.
#include "../../core/drivers/Exporter.h"

// A minimal RFC 4180 reader: what a spreadsheet would see
static std::vector<std::string> csvParse(const std::string& line) {
  std::vector<std::string> f(1);
  bool q = false;
  for (size_t i = 0; i < line.size(); i++) {
    const char c = line[i];
    if (q) {
      if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { f.back() += '"'; i++; }
      else if (c == '"') q = false;
      else f.back() += c;
    } else if (c == '"') q = true;
    else if (c == ',') f.emplace_back();
    else f.back() += c;
  }
  return f;
}

TEST(export_formats) {
  using namespace exporter;
  char b[64];
  csvField("Bob", b, sizeof(b));
  CHECK(!strcmp(b, "Bob"));
  csvField("Smith, \"Bob\"", b, sizeof(b));
  CHECK(!strcmp(b, "\"Smith, \"\"Bob\"\"\""));
  csvField(" lead", b, sizeof(b));
  CHECK(!strcmp(b, "\" lead\""));
  csvField("Zoé 🦉", b, sizeof(b));
  CHECK(!strcmp(b, "Zoé 🦉"));
  char tiny[6];
  csvField("ééééé", tiny, sizeof(tiny));   // cut between characters
  CHECK(!strcmp(tiny, "éé"));
  csvField("\"\"\"\"", tiny, sizeof(tiny));
  CHECK(strlen(tiny) < sizeof(tiny) && tiny[0] == '"');
  char fn[48];
  fileName("#Bidet & Co", nullptr, fn, sizeof(fn));
  CHECK(!strcmp(fn, "bidet_co"));   // folded: lower case, accents off
  fileName("Sébastien", "8273c7", fn, sizeof(fn));
  CHECK(!strcmp(fn, "sebastien_8273c7"));
  fileName("🦉🦉", nullptr, fn, sizeof(fn));
  CHECK(!strcmp(fn, "x"));
  fileName("../../etc/passwd", nullptr, fn, sizeof(fn));   // never a path
  CHECK(!strchr(fn, '/') && !strstr(fn, ".."));
  char line[256];
  messageLine(1793541600, 60, true, "me", "On my way", "delivered", line, sizeof(line));
  CHECK(!strcmp(line, "2026-11-01 15:00  > me: On my way  [delivered]\r\n"));
  messageLine(1793541600, 0, false, "Bob", "Hi, \"you\"", "", line, sizeof(line));
  CHECK(!strcmp(line, "2026-11-01 14:00  < Bob: Hi, \"you\"\r\n"));
  // Round trip through a CSV reader, with random names
  fuzz::Rng rng(0xC5C5);
  for (int it = 0; it < 5000; it++) {
    std::string name = fuzz::text(rng, 30);
    std::string row;
    char f1[128], f2[128];
    csvField(name.c_str(), f1, sizeof(f1));
    csvField("x", f2, sizeof(f2));
    row = std::string(f1) + "," + f2;
    const auto parsed = csvParse(row);
    CHECK(parsed.size() == 2 && parsed[0] == name && parsed[1] == "x");
    char safe[48];
    fileName(name.c_str(), "ab12", safe, sizeof(safe));
    CHECK(strlen(safe) > 0 && !strchr(safe, '/') && !strchr(safe, '\\\\') && !strchr(safe, ':'));
  }
}
