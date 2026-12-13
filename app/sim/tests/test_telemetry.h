// Telemetry (batch B1): Cayenne LPP as MeshCore and the phone app use it, who gets an answer, the request in flight.
// Included from test_drivers.cpp (TEST, CHECK, fuzz:: helpers).
#include "../../core/drivers/Telemetry.h"

TEST(telemetry_lpp_known_vectors) {
  using namespace telemetry;
  // Cayenne LPP documentation: temperature 27.2 C on channel 3; GPS 42.3519, -87.9094, 10 m on channel 1
  uint8_t b[32];
  LppWriter w(b, sizeof(b));
  w.addTemperature(3, 27.2f);
  w.addGps(1, 42.3519, -87.9094, 10.0f);
  w.addVoltage(1, 4.12f);   // MeshCore: battery 4.12 V on TELEM_CHANNEL_SELF
  const uint8_t want[] = {0x03, 0x67, 0x01, 0x10, 0x01, 0x88, 0x06, 0x76, 0x5f, 0xf2, 0x96, 0x0a,
                          0x00, 0x03, 0xe8, 0x01, 0x74, 0x01, 0x9c};
  CHECK(w.ok());
  CHECK_EQ(w.size(), sizeof(want));
  CHECK(!memcmp(b, want, sizeof(want)));
  Reading r[4];
  CHECK_EQ(decode(b, w.size(), r, 4), 3);
  CHECK(r[0].channel == 3 && r[0].type == TEMPERATURE && fabs(r[0].v[0] - 27.2) < 1e-9);
  CHECK(r[1].type == GPS && r[1].count == 3);
  CHECK(fabs(r[1].v[0] - 42.3519) < 1e-9 && fabs(r[1].v[1] + 87.9094) < 1e-9 && fabs(r[1].v[2] - 10) < 1e-9);
  CHECK(r[2].type == VOLTAGE && fabs(r[2].v[0] - 4.12) < 1e-9);
  // Negative temperature, other types MeshCore sensors send
  const uint8_t more[] = {0x02, 0x67, 0xFF, 0x9C,          // -10.0 C
                          0x02, 0x68, 0x61,                // 48.5 %
                          0x02, 0x73, 0x27, 0x77,          // 1010.3 hPa
                          0x04, 0x75, 0x01, 0xF4,          // 0.5 A
                          0x05, 0x79, 0xFF, 0xF6};         // -10 m
  Reading m[8];
  CHECK_EQ(decode(more, sizeof(more), m, 8), 5);
  CHECK(fabs(m[0].v[0] + 10.0) < 1e-9);
  CHECK(fabs(m[1].v[0] - 48.5) < 1e-9);
  CHECK(fabs(m[2].v[0] - 1010.3) < 1e-9);
  CHECK(fabs(m[3].v[0] - 0.5) < 1e-9);
  CHECK(fabs(m[4].v[0] + 10.0) < 1e-9);
  // An answer as it comes out of MeshCore's decryption: zero padding up to 16 bytes is not three readings
  uint8_t padded[32] = {0x01, 0x74, 0x01, 0x83, 0x01, 0x67, 0x01, 0x3B};
  CHECK_EQ(decode(padded, sizeof(padded), m, 8), 2);
  // A full buffer drops the reading and says so
  uint8_t small[6];
  LppWriter s(small, sizeof(small));
  s.addVoltage(1, 3.9f);
  s.addGps(1, 1, 2, 3);
  CHECK_EQ(s.size(), 4u);
  CHECK(!s.ok());
}

TEST(telemetry_who_gets_an_answer) {
  using namespace telemetry;
  // Off by default (as the companion): nobody, favourite or not
  CHECK_EQ(permissions(NOBODY, true, true, 0), 0);
  CHECK_EQ(permissions(FAVOURITES, false, true, 0), 0);
  CHECK_EQ(permissions(FAVOURITES, true, false, 0), PERM_BASE);
  CHECK_EQ(permissions(FAVOURITES, true, true, 0), PERM_BASE | PERM_LOCATION);
  CHECK_EQ(permissions(EVERYONE, false, false, 0), PERM_BASE);
  CHECK_EQ(permissions(EVERYONE, false, true, 0), PERM_BASE | PERM_LOCATION);
  // The asker's inverse mask removes what it does not want; without the battery nothing is sent
  CHECK_EQ(permissions(EVERYONE, false, true, PERM_LOCATION), PERM_BASE);
  CHECK_EQ(permissions(EVERYONE, false, true, PERM_BASE), 0);
  CHECK_EQ(permissions(EVERYONE, false, true, 0xFF), 0);
  CHECK_EQ(permissions(7, true, true, 0), 0);   // a damaged setting answers nobody
}

TEST(telemetry_reply_content) {
  using namespace telemetry;
  uint8_t b[64];
  CHECK_EQ(buildReply(0, 3900, 30.0f, true, 47.2, -1.55, 12, b, sizeof(b)), 0u);
  size_t n = buildReply(PERM_BASE, 3900, 30.0f, true, 47.2, -1.55, 12, b, sizeof(b));
  Reading r[4];
  CHECK_EQ(decode(b, n, r, 4), 2);   // no position without the location permission
  CHECK(r[0].type == VOLTAGE && fabs(r[0].v[0] - 3.9) < 1e-9);
  CHECK(r[1].type == TEMPERATURE && fabs(r[1].v[0] - 30.0) < 1e-9);
  n = buildReply(PERM_BASE | PERM_LOCATION, 3900, NAN, true, 47.2184, -1.5536, 12, b, sizeof(b));
  CHECK_EQ(decode(b, n, r, 4), 2);   // no temperature sensor: no temperature
  CHECK(r[1].type == GPS && fabs(r[1].v[0] - 47.2184) < 1e-9 && fabs(r[1].v[1] + 1.5536) < 1e-9);
  n = buildReply(PERM_BASE | PERM_LOCATION, 3900, NAN, false, 0, 0, 0, b, sizeof(b));
  CHECK_EQ(decode(b, n, r, 4), 1);   // no fix: no position
}

TEST(telemetry_readings_for_people) {
  using namespace telemetry;
  char l[32], v[48];
  Reading r;
  r.channel = CHANNEL_SELF;
  r.type = VOLTAGE;
  r.v[0] = 3.92;
  r.count = 1;
  i18n::set(LANG_EN);
  describe(r, l, sizeof(l), v, sizeof(v));
  CHECK(!strcmp(l, "Battery"));
  CHECK(!strncmp(v, "3.92 V (~", 9));
  r.v[0] = 12.6;   // not one Li-ion cell: no percentage guessed
  describe(r, l, sizeof(l), v, sizeof(v));
  CHECK(!strcmp(v, "12.60 V"));
  r.channel = 2;
  r.type = TEMPERATURE;
  r.v[0] = -4.5;
  describe(r, l, sizeof(l), v, sizeof(v));
  CHECK(!strcmp(l, "Temperature 2"));
  CHECK(!strcmp(v, "-4.5 \xC2\xB0" "C"));
  i18n::set(LANG_FR);
  describe(r, l, sizeof(l), v, sizeof(v));
  CHECK(!strcmp(l, "Température 2"));
  CHECK(!strcmp(modeName(FAVOURITES), "favoris"));
  i18n::set(LANG_EN);
  // Short buffers are cut, never overrun (the sanitizer build checks it)
  char tiny[4];
  describe(r, tiny, sizeof(tiny), tiny, sizeof(tiny));
  CHECK_EQ(strlen(tiny), 3u);
}

TEST(telemetry_request_in_flight) {
  using namespace telemetry;
  CHECK_EQ(Request::timeoutFor(0), 8000u);
  CHECK_EQ(Request::timeoutFor(20000), 27000u);
  CHECK_EQ(Request::timeoutFor(1000000), 60000u);
  Request q;
  CHECK(q.state() == Request::State::Idle);
  ConvKey k;
  k.kind = ConvKey::DIRECT;
  k.id[0] = 0xAB;
  q.start(k, 1234, 1000, 4000);
  CHECK(q.state() == Request::State::Waiting && q.key() == k);
  const uint8_t lpp[] = {0x01, 0x74, 0x01, 0x86};
  CHECK(!q.onResponse(999, lpp, sizeof(lpp), 2000));   // another tag: not ours
  CHECK(!q.tick(8999));
  CHECK(q.tick(9000));                                 // 8 s: gave up
  CHECK(!q.tick(9500));                                // only once
  CHECK(q.state() == Request::State::NoAnswer);
  CHECK(q.onResponse(1234, lpp, sizeof(lpp), 9800, 6.5f));   // a late answer still counts
  CHECK(q.rxSnr() == 6.5f);
  CHECK(q.state() == Request::State::Answered);
  CHECK_EQ(q.elapsedMs(50000), 8800u);
  CHECK_EQ(q.size(), sizeof(lpp));
  CHECK(!q.onResponse(1234, lpp, sizeof(lpp), 9900));  // and only once
  // An oversized answer is cut to what the buffer holds
  std::vector<uint8_t> big(400, 0x55);
  q.start(k, 7, 0, 0);
  CHECK(q.onResponse(7, big.data(), big.size(), 10));
  CHECK_EQ(q.size(), Request::MAX_DATA);
  q.start(k, 8, 0, 0);
  CHECK(q.onResponse(8, nullptr, 0, 10));
  CHECK_EQ(q.size(), 0u);
}

TEST(fuzz_telemetry_frames) {
  using namespace telemetry;
  fuzz::Rng rng(0x7E1E);
  Reading r[16];
  char l[24], v[40];
  // Valid frames, then the same frames damaged: decode never reads past the end, describe never overruns
  for (int it = 0; it < 20000; it++) {
    uint8_t b[96];
    size_t n = 0;
    if (it % 3 == 0) {
      const size_t len = rng.next() % sizeof(b);
      for (size_t i = 0; i < len; i++) b[i] = (uint8_t)rng.next();
      n = len;
    } else {
      LppWriter w(b, sizeof(b));
      for (int k = 0, c = (int)(rng.next() % 8); k < c; k++) {
        switch (rng.next() % 3) {
          case 0: w.addVoltage((uint8_t)rng.next(), (float)(rng.next() % 70000) / 100.0f); break;
          case 1: w.addTemperature((uint8_t)rng.next(), (float)((int)(rng.next() % 8000) - 4000) / 10.0f); break;
          default: w.addGps((uint8_t)rng.next(), (double)((int)(rng.next() % 1800000) - 900000) / 10000.0,
                            (double)((int)(rng.next() % 3600000) - 1800000) / 10000.0, (float)(rng.next() % 9000));
        }
      }
      n = w.size();
      if (it % 3 == 2 && n) {   // damage: cut, flip, or change a type byte
        switch (rng.next() % 3) {
          case 0: n = rng.next() % n; break;
          case 1: b[rng.next() % n] ^= (uint8_t)(1 + rng.next() % 255); break;
          default: { const size_t at = rng.next() % n; b[at] = (uint8_t)rng.next(); } break;
        }
      }
    }
    std::vector<uint8_t> exact(b, b + n);   // exactly n bytes: the sanitizer sees any read past the end
    const int got = decode(exact.data(), exact.size(), r, 16);
    CHECK(got >= 0 && got <= 16);
    for (int i = 0; i < got; i++) {
      describe(r[i], l, sizeof(l), v, sizeof(v));
      CHECK(strlen(l) < sizeof(l) && strlen(v) < sizeof(v));
    }
  }
}

TEST(telemetry_answer_to_a_request) {
  using namespace telemetry;
  Self me;
  me.batteryMv = 3700;
  me.mcuTempC = NAN;
  uint8_t reply[80];
  const uint8_t req[5] = {REQ_TYPE, 0, 0, 0, 0};
  const uint8_t other[5] = {0x01, 0, 0, 0, 0};   // REQ_TYPE_GET_STATUS and the like: not ours to answer here
  uint8_t granted = 0xFF;
  CHECK_EQ(answerRequest(other, sizeof(other), 1, EVERYONE, true, true, me, reply, sizeof(reply), &granted), 0u);
  CHECK_EQ(granted, 0);
  CHECK_EQ(answerRequest(req, sizeof(req), 1, NOBODY, true, true, me, reply, sizeof(reply)), 0u);
  CHECK_EQ(answerRequest(nullptr, 0, 1, EVERYONE, true, true, me, reply, sizeof(reply)), 0u);
  CHECK_EQ(answerRequest(req, 1, 0xA1B2C3D4, EVERYONE, false, false, me, reply, 3), 0u);   // no room for the tag
  // The tag comes back first, as MeshCore's memcpy writes it; then the battery only (no sensor, no fix)
  const size_t n = answerRequest(req, 1, 0xA1B2C3D4, EVERYONE, false, true, me, reply, sizeof(reply), &granted);
  CHECK_EQ(n, 8u);
  uint32_t tag;
  memcpy(&tag, reply, 4);
  CHECK_EQ(tag, 0xA1B2C3D4u);
  CHECK_EQ(granted, PERM_BASE | PERM_LOCATION);
  Reading r[4];
  CHECK_EQ(decode(reply + 4, n - 4, r, 4), 1);
  // A tight buffer keeps what fits
  CHECK_EQ(answerRequest(req, 1, 7, EVERYONE, false, false, me, reply, 6), 4u);
}
