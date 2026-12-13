// The SD backup file format (SECURITY-1, batch D4): kinds of file, records in pieces. Included from test_drivers.cpp.
// The encryption itself is tested by the wire tests (they build rweather/Crypto).
#include "../../core/drivers/BackupFile.h"

namespace {
struct CollectSink : backupfile::RecordParser::Sink {
  std::vector<std::pair<int, std::vector<uint8_t>>> files;
  int refuseAt = -1;
  bool begin(int i, uint32_t len) override {
    if ((int)files.size() == refuseAt) return false;
    files.push_back({i, {}});
    files.back().second.reserve(len);
    return true;
  }
  bool data(const uint8_t* d, size_t n) override { files.back().second.insert(files.back().second.end(), d, d + n); return true; }
  bool end() override { return true; }
};
std::vector<uint8_t> record(int idx, const std::vector<uint8_t>& data) {
  std::vector<uint8_t> r{(uint8_t)idx};
  const uint32_t n = (uint32_t)data.size();
  for (int k = 0; k < 4; k++) r.push_back((uint8_t)(n >> (8 * k)));
  r.insert(r.end(), data.begin(), data.end());
  return r;
}
}  // namespace

TEST(backup_file_kinds_and_records) {
  using namespace backupfile;
  uint8_t plain[6];
  const uint32_t magic = MAGIC;
  uint16_t v = V_PLAIN;
  memcpy(plain, &magic, 4);
  memcpy(plain + 4, &v, 2);
  CHECK(kind(plain, 6) == Kind::Plain);
  SealedHeader h{MAGIC, V_SEALED, CIPHER_PBKDF2_AES256GCM, 10000, {}, {}};
  CHECK(kind((const uint8_t*)&h, sizeof(h)) == Kind::Sealed);
  CHECK(kind((const uint8_t*)&h, 20) == Kind::Invalid);          // cut header
  h.iterations = 5;
  CHECK(kind((const uint8_t*)&h, sizeof(h)) == Kind::Invalid);   // too few iterations: refused
  h.iterations = 10000;
  h.cipher = 9;
  CHECK(kind((const uint8_t*)&h, sizeof(h)) == Kind::Invalid);
  plain[0] ^= 1;
  CHECK(kind(plain, 6) == Kind::Invalid);
  // Records split anywhere come back whole, an empty file included
  std::vector<uint8_t> stream;
  std::vector<std::vector<uint8_t>> want = {{1, 2, 3}, {}, std::vector<uint8_t>(3000, 0xAB), {9}};
  for (int i = 0; i < 4; i++) { auto r = record(i, want[i]); stream.insert(stream.end(), r.begin(), r.end()); }
  for (size_t chunk : {(size_t)1, (size_t)2, (size_t)5, (size_t)64, (size_t)4096}) {
    RecordParser p(4);
    CollectSink s;
    bool ok = true;
    for (size_t i = 0; i < stream.size(); i += chunk) ok &= p.feed(stream.data() + i, std::min(chunk, stream.size() - i), &s);
    CHECK(ok && p.complete() && p.files() == 4 && s.files.size() == 4);
    for (int i = 0; i < 4 && i < (int)s.files.size(); i++) CHECK(s.files[i].first == i && s.files[i].second == want[i]);
  }
  // Damaged: an unknown index, a huge length, a cut stream, the sink refusing
  RecordParser bad(4);
  const uint8_t unknown[] = {7, 1, 0, 0, 0, 5};
  CHECK(!bad.feed(unknown, sizeof(unknown), nullptr) && !bad.complete());
  RecordParser huge(4);
  const uint8_t big[] = {0, 0xFF, 0xFF, 0xFF, 0x7F};
  CHECK(!huge.feed(big, sizeof(big), nullptr));
  RecordParser cut(4);
  CHECK(cut.feed(stream.data(), 7, nullptr) && !cut.complete());
  RecordParser refused(4);
  CollectSink no;
  no.refuseAt = 1;
  CHECK(!refused.feed(stream.data(), stream.size(), &no));
  // Garbage never crashes the parser
  fuzz::Rng rng(0xBAC0);
  for (int it = 0; it < 5000; it++) {
    std::vector<uint8_t> g(rng.next() % 300);
    for (auto& b : g) b = (uint8_t)rng.next();
    RecordParser p(4);
    p.feed(g.data(), g.size(), nullptr);
    CHECK(p.files() >= 0);
    kind(g.data(), g.size());
  }
}
