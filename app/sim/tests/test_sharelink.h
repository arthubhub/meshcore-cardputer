// Links the MeshCore app scans (MESSAGING-1 / -2, batch B3). Included from test_drivers.cpp.
#include "../../core/drivers/ShareLink.h"

TEST(share_links_match_the_documented_examples) {
  using namespace sharelink;
  // docs.meshcore.io/qr_codes: the Public channel and "Example Contact", verbatim
  const uint8_t publicSecret[16] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
                                    0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};
  char uri[256];
  CHECK(channelUri("Public", publicSecret, uri, sizeof(uri)));
  CHECK(!strcmp(uri, "meshcore://channel/add?name=Public&secret=8b3387e9c5cdea6ac9e5edbaa115cd72"));
  uint8_t key[32];
  const char* hexKey = "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1";
  for (int i = 0; i < 32; i++) sscanf(hexKey + 2 * i, "%2hhx", &key[i]);
  CHECK(contactUri("Example Contact", key, 1, uri, sizeof(uri)));
  CHECK(!strcmp(uri, "meshcore://contact/add?name=Example+Contact&public_key=9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1&type=1"));
  Parsed p;
  CHECK(parse(uri, p));
  CHECK(p.kind == Parsed::CONTACT && !strcmp(p.name, "Example Contact") && p.type == 1 && !memcmp(p.key, key, 32));
  CHECK(parse("meshcore://channel/add?name=Public&secret=8b3387e9c5cdea6ac9e5edbaa115cd72", p));
  CHECK(p.kind == Parsed::CHANNEL && !strcmp(p.name, "Public") && !memcmp(p.key, publicSecret, 16));
  // region_scope (app 1.47+) or parameters in another order are fine
  CHECK(parse("meshcore://channel/add?secret=8b3387e9c5cdea6ac9e5edbaa115cd72&name=%23hike&region_scope=fr", p));
  CHECK(!strcmp(p.name, "#hike"));
}

TEST(share_links_with_any_name) {
  using namespace sharelink;
  char enc[64], dec[64];
  CHECK_EQ(urlEncode("92R-M_GIT/arthubhub", enc, sizeof(enc)), 21);
  CHECK(!strcmp(enc, "92R-M_GIT%2Farthubhub"));
  CHECK(urlEncode("Raphaël 🦉&=?", enc, sizeof(enc)) > 0);
  CHECK(!strcmp(enc, "Rapha%C3%ABl+%F0%9F%A6%89%26%3D%3F"));
  urlDecode(enc, strlen(enc), dec, sizeof(dec));
  CHECK(!strcmp(dec, "Raphaël 🦉&=?"));
  CHECK_EQ(urlEncode("", enc, sizeof(enc)), 0);   // an empty name is a name
  CHECK_EQ(urlEncode("ééééé", enc, 10), -1);   // does not fit: nothing half written
  CHECK(!enc[0]);
  urlDecode("a%2", 3, dec, sizeof(dec));       // a broken escape stays as it is
  CHECK(!strcmp(dec, "a%2"));
  uint8_t key[32] = {0xAB};
  char uri[256];
  CHECK(!contactUri("x", key, 1, uri, 60));    // too small
  CHECK(!uri[0]);
  // Not ours, or damaged
  Parsed p;
  CHECK(!parse("https://meshcore.io", p));
  CHECK(!parse("meshcore://contact/add?name=a&public_key=12&type=1", p));
  CHECK(!parse("meshcore://contact/add?name=a&type=1", p));
  CHECK(!parse("meshcore://contact/add?name=a&public_key=9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1&type=9", p));
  CHECK(!parse("meshcore://channel/add?name=a&secret=zz3387e9c5cdea6ac9e5edbaa115cd72", p));
  CHECK(p.kind == Parsed::NONE);
  char groups[64];
  const uint8_t s[16] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a, 0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};
  hexGroups(s, 16, 2, groups, sizeof(groups));
  CHECK(!strcmp(groups, "8b3387e9 c5cdea6a\nc9e5edba a115cd72"));
  hexGroups(s, 16, 2, groups, 12);
  CHECK(strlen(groups) < 12);
}

TEST(fuzz_share_links) {
  using namespace sharelink;
  fuzz::Rng rng(0x5A4E);
  for (int it = 0; it < 20000; it++) {
    // Any name of up to 31 bytes: the link reads back to the same name and key
    char name[32];
    const int n = (int)(rng.next() % 32);
    for (int i = 0; i < n; i++) name[i] = (char)(1 + rng.next() % 255);
    name[n] = 0;
    uint8_t key[32];
    for (auto& b : key) b = (uint8_t)rng.next();
    char uri[256];
    Parsed p;
    if (it & 1) {
      CHECK(contactUri(name, key, (uint8_t)(1 + rng.next() % 4), uri, sizeof(uri)));
      CHECK(parse(uri, p) && p.kind == Parsed::CONTACT && !strcmp(p.name, name) && !memcmp(p.key, key, 32));
    } else {
      CHECK(channelUri(name, key, uri, sizeof(uri)));
      CHECK(parse(uri, p) && p.kind == Parsed::CHANNEL && !strcmp(p.name, name) && !memcmp(p.key, key, 16));
    }
    // A damaged link never crashes the reader
    std::string bad(uri);
    for (int k = 0, c = 1 + (int)(rng.next() % 4); k < c && !bad.empty(); k++) {
      switch (rng.next() % 3) {
        case 0: bad.erase(rng.next() % bad.size(), 1); break;
        case 1: bad[rng.next() % bad.size()] = (char)rng.next(); break;
        default: bad.resize(rng.next() % bad.size()); break;
      }
    }
    std::vector<char> exact(bad.begin(), bad.end());
    exact.push_back(0);
    parse(exact.data(), p);
    CHECK(strlen(p.name) < sizeof(p.name));
  }
}

TEST(a_long_accented_name_is_cut_between_characters) {
  char name[32];
  utf8Copy(name, sizeof(name), "Équipe-Sécurité-Vallée-Été");   // 32 bytes: the last 'é' does not fit
  CHECK(!strcmp(name, "Équipe-Sécurité-Vallée-Ét"));
  char uri[256];
  uint8_t key[32] = {};
  CHECK(sharelink::contactUri(name, key, 1, uri, sizeof(uri)));
  sharelink::Parsed p;
  CHECK(sharelink::parse(uri, p) && !strcmp(p.name, name));
}
