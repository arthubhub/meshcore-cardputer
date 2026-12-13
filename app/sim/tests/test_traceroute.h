// Trace route (MESSAGING-5, batch B2). Included from test_drivers.cpp.
#include "../../core/drivers/TraceRoute.h"

TEST(trace_path_out_and_back) {
  using namespace traceroute;
  CHECK_EQ(sizeCode(1), 0);
  CHECK_EQ(sizeCode(2), 1);
  CHECK_EQ(sizeCode(3), 1);   // no 3-byte IDs in a trace: 2 bytes still match the repeater
  uint8_t out[64];
  // Route A1 > B2 > C3 (1-byte IDs): A1 B2 C3 B2 A1
  const uint8_t r1[] = {0xA1, 0xB2, 0xC3};
  PathView p1(3, r1, sizeof(r1));
  CHECK_EQ(buildPath(p1, 0, out, sizeof(out)), 5u);
  const uint8_t want1[] = {0xA1, 0xB2, 0xC3, 0xB2, 0xA1};
  CHECK(!memcmp(out, want1, 5));
  // One repeater: just it
  PathView one(1, r1, 1);
  CHECK_EQ(buildPath(one, 0, out, sizeof(out)), 1u);
  CHECK_EQ(out[0], 0xA1);
  // 3-byte IDs, traced with 2 bytes of each
  const uint8_t r3[] = {1, 2, 3, 4, 5, 6};
  PathView p3((2 << 6) | 2, r3, sizeof(r3));
  CHECK_EQ(buildPath(p3, sizeCode(3), out, sizeof(out)), 6u);
  const uint8_t want3[] = {1, 2, 4, 5, 1, 2};
  CHECK(!memcmp(out, want3, 6));
  // Nothing to trace: a direct neighbour, IDs shorter than asked, a cut route, no room
  PathView none(0, r1, 0);
  CHECK_EQ(buildPath(none, 0, out, sizeof(out)), 0u);
  CHECK_EQ(buildPath(p1, 1, out, sizeof(out)), 0u);
  PathView cut(5, r1, 3);
  CHECK_EQ(buildPath(cut, 0, out, sizeof(out)), 0u);
  CHECK_EQ(buildPath(p1, 0, out, 4), 0u);
}

TEST(trace_answer_read_link_by_link) {
  using namespace traceroute;
  const uint8_t hashes[] = {0xA1, 0xB2, 0xA1};
  const uint8_t snrs[] = {(uint8_t)(int8_t)30, (uint8_t)(int8_t)-38, (uint8_t)(int8_t)-6};   // 7.5, -9.5, -1.5 dB
  Result r;
  CHECK(parse(snrs, 3, hashes, 3, 0, 6.25f, r));
  CHECK_EQ(r.count, 4);
  CHECK(r.link[0].fromSelf && r.link[0].to[0] == 0xA1 && fabs(r.link[0].snr - 7.5f) < 1e-6);
  CHECK(r.link[1].from[0] == 0xA1 && r.link[1].to[0] == 0xB2 && fabs(r.link[1].snr + 9.5f) < 1e-6);
  CHECK(r.link[2].from[0] == 0xB2 && r.link[2].to[0] == 0xA1);
  CHECK(r.link[3].from[0] == 0xA1 && r.link[3].toSelf && fabs(r.link[3].snr - 6.25f) < 1e-6);
  CHECK_EQ(r.worstLink(), 1);
  CHECK(fabs(r.worstSnr() + 9.5f) < 1e-6);
  // 2-byte IDs
  const uint8_t h2[] = {1, 2, 3, 4};
  CHECK(parse(snrs, 2, h2, 4, 1, 0, r));
  CHECK(r.count == 3 && r.idBytes == 2 && r.link[1].from[1] == 2 && r.link[1].to[1] == 4);
  // Shapes that are not ours
  CHECK(!parse(snrs, 2, hashes, 3, 0, 0, r));    // a repeater did not add its SNR
  CHECK(!parse(snrs, 1, h2, 3, 1, 0, r));        // not a whole number of IDs
  CHECK(!parse(snrs, 0, hashes, 0, 0, 0, r));
  CHECK(!parse(nullptr, 3, hashes, 3, 0, 0, r));
  CHECK_EQ(r.count, 0);
  i18n::set(LANG_FR);
  CHECK(!strcmp(quality(-12), "à la limite"));
  i18n::set(LANG_EN);
  CHECK(!strcmp(quality(6), "good") && !strcmp(quality(0), "fair") && !strcmp(quality(-7), "weak"));
}

TEST(trace_in_flight) {
  using namespace traceroute;
  CHECK_EQ(Request::timeoutFor(0), 5000u);
  CHECK_EQ(Request::timeoutFor(10000), 17000u);
  CHECK_EQ(Request::timeoutFor(500000), 60000u);
  Request q;
  const uint8_t key[6] = {1, 2, 3, 4, 5, 6};
  q.start(key, 42, 100, 2000);
  CHECK(q.state() == Request::State::Waiting && q.key()[5] == 6);
  Result r;
  r.count = 2;
  CHECK(!q.onTrace(41, r, 200));                 // someone else's trace
  CHECK(!q.tick(5099));
  CHECK(q.tick(5100));
  CHECK(q.onTrace(42, r, 6000));                 // late, still ours
  CHECK(q.state() == Request::State::Answered && q.result().count == 2 && q.elapsedMs(99999) == 5900u);
  CHECK(!q.onTrace(42, r, 6100));
}

TEST(fuzz_trace_answers) {
  using namespace traceroute;
  fuzz::Rng rng(0x7ACE);
  for (int it = 0; it < 20000; it++) {
    const int n = (int)(rng.next() % 40), h = (int)(rng.next() % 80);
    std::vector<uint8_t> snrs(n), hashes(h);
    for (auto& b : snrs) b = (uint8_t)rng.next();
    for (auto& b : hashes) b = (uint8_t)rng.next();
    Result r;
    const bool ok = parse(snrs.data(), n, hashes.data(), h, (uint8_t)rng.next(), (float)((int)(rng.next() % 80) - 40),
                          r);
    CHECK(ok ? (r.count >= 2 && r.count <= MAX_LINKS) : r.count == 0);
    // A random route: the path built fits its buffer and is out-and-back
    uint8_t wire = (uint8_t)rng.next();
    std::vector<uint8_t> route(rng.next() % MSG_PATH_MAX);
    for (auto& b : route) b = (uint8_t)rng.next();
    PathView v(wire, route.data(), route.size());
    uint8_t out[48];
    const size_t k = buildPath(v, (uint8_t)(rng.next() & 1), out, sizeof(out));
    CHECK(k <= sizeof(out));
    if (k) CHECK(!memcmp(out, out + k - (k / (2 * v.heldHops() - 1)), k / (2 * v.heldHops() - 1)));
  }
}
