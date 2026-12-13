// Repeater administration (MESSAGING-4, batch C). Included from test_drivers.cpp.
#include "../../core/drivers/RepeaterAdmin.h"

// The struct of meshcore/examples/simple_repeater/MyMesh.h (v1.18), as the repeater copies it into its answer
struct SimpleRepeaterStats {
  uint16_t batt_milli_volts;
  uint16_t curr_tx_queue_len;
  int16_t noise_floor;
  int16_t last_rssi;
  uint32_t n_packets_recv;
  uint32_t n_packets_sent;
  uint32_t total_air_time_secs;
  uint32_t total_up_time_secs;
  uint32_t n_sent_flood, n_sent_direct;
  uint32_t n_recv_flood, n_recv_direct;
  uint16_t err_events;
  int16_t last_snr;
  uint16_t n_direct_dups, n_flood_dups;
  uint32_t total_rx_air_time_secs;
  uint32_t n_recv_errors;
};
static_assert(sizeof(SimpleRepeaterStats) == repadmin::STATUS_FULL, "RepeaterStats layout");

TEST(repeater_status_and_login_answers) {
  using namespace repadmin;
  SimpleRepeaterStats st = {};
  st.batt_milli_volts = 4012;
  st.curr_tx_queue_len = 2;
  st.noise_floor = -108;
  st.last_rssi = -97;
  st.n_packets_recv = 123456;
  st.n_packets_sent = 7890;
  st.total_air_time_secs = 3600;
  st.total_up_time_secs = 3 * 86400 + 4 * 3600 + 5;
  st.n_sent_flood = 11;
  st.n_sent_direct = 22;
  st.n_recv_flood = 33;
  st.n_recv_direct = 44;
  st.err_events = 1;
  st.last_snr = -38;
  st.n_direct_dups = 5;
  st.n_flood_dups = 6;
  st.total_rx_air_time_secs = 7200;
  st.n_recv_errors = 77;
  Status s;
  CHECK(parseStatus((const uint8_t*)&st, sizeof(st), s));
  CHECK(s.battMv == 4012 && s.txQueue == 2 && s.noiseFloor == -108 && s.lastRssi == -97);
  CHECK(s.recv == 123456 && s.sent == 7890 && s.airSecs == 3600 && s.upSecs == 3 * 86400 + 4 * 3600 + 5);
  CHECK(s.sentFlood == 11 && s.sentDirect == 22 && s.recvFlood == 33 && s.recvDirect == 44);
  CHECK(s.errEvents == 1 && fabs(s.lastSnr + 9.5f) < 1e-6 && s.directDups == 5 && s.floodDups == 6);
  CHECK(s.hasRx && s.rxAirSecs == 7200 && s.recvErrors == 77);
  // An older repeater stops after n_recv_direct (+ err/snr): still read, without the newer fields
  CHECK(parseStatus((const uint8_t*)&st, STATUS_MIN, s));
  CHECK(!s.hasRx && s.recvDirect == 44);
  CHECK(!parseStatus((const uint8_t*)&st, STATUS_MIN - 1, s));
  char t[24];
  formatDuration(st.total_up_time_secs, t, sizeof(t));
  CHECK(!strcmp(t, "3 d 04 h"));
  formatDuration(5 * 3600 + 12 * 60, t, sizeof(t));
  CHECK(!strcmp(t, "5 h 12 min"));
  formatDuration(42 * 60 + 5, t, sizeof(t));
  CHECK(!strcmp(t, "42 min"));
  formatDuration(17, t, sizeof(t));
  CHECK(!strcmp(t, "17 s"));
  // Login: RESP_SERVER_LOGIN_OK, keep-alive, admin, permissions (simple_repeater handleLoginReq); legacy "OK"
  const uint8_t ok[] = {0, 0, 1, 3, 0, 0, 0, 0, 2};
  Login l;
  CHECK(parseLogin(ok, sizeof(ok), l) && l.ok && l.admin && l.permissions == 3);
  const uint8_t guest[] = {0, 0, 0, 2};
  CHECK(parseLogin(guest, sizeof(guest), l) && l.ok && !l.admin);
  CHECK(parseLogin((const uint8_t*)"OK", 2, l) && l.ok);
  CHECK(!parseLogin((const uint8_t*)"\x01", 1, l) && !l.ok);
  CHECK(!parseLogin(nullptr, 0, l));
}

TEST(repeater_neighbours_answer) {
  using namespace repadmin;
  uint8_t req[16];
  CHECK_EQ(buildNeighboursRequest(20, 0, 0x01020304, req, sizeof(req)), 11u);
  CHECK(req[0] == REQ_NEIGHBOURS && req[1] == 0 && req[2] == 20 && req[3] == 0 && req[4] == 0 && req[5] == 2 &&
        req[6] == NEIGHBOUR_PREFIX);
  CHECK_EQ(buildNeighboursRequest(20, 0, 0, req, 10), 0u);
  // As simple_repeater builds it: total (2), count (2), then key prefix, seconds since heard (4), SNR x 4 (1)
  std::vector<uint8_t> a;
  auto put16 = [&](int v) { a.push_back((uint8_t)v); a.push_back((uint8_t)(v >> 8)); };
  put16(5);
  put16(2);
  const uint8_t k1[4] = {0xA1, 1, 2, 3}, k2[4] = {0xB2, 4, 5, 6};
  a.insert(a.end(), k1, k1 + 4);
  uint32_t ago = 125;
  a.insert(a.end(), (uint8_t*)&ago, (uint8_t*)&ago + 4);
  a.push_back((uint8_t)(int8_t)26);
  a.insert(a.end(), k2, k2 + 4);
  ago = 3601;
  a.insert(a.end(), (uint8_t*)&ago, (uint8_t*)&ago + 4);
  a.push_back((uint8_t)(int8_t)-40);
  Neighbour n[4];
  int total = 0;
  CHECK_EQ(parseNeighbours(a.data(), a.size(), n, 4, &total), 2);
  CHECK(total == 5 && n[0].prefix[0] == 0xA1 && n[0].heardSecsAgo == 125 && fabs(n[0].snr - 6.5f) < 1e-6);
  CHECK(n[1].prefix[0] == 0xB2 && n[1].heardSecsAgo == 3601 && fabs(n[1].snr + 10.0f) < 1e-6);
  CHECK_EQ(parseNeighbours(a.data(), a.size() - 3, n, 4, &total), 1);   // cut: whole entries only
  CHECK_EQ(parseNeighbours(a.data(), a.size(), n, 1, &total), 1);
  const uint8_t bad[] = {1, 0, 9, 0};                                    // more entries than the total
  CHECK_EQ(parseNeighbours(bad, sizeof(bad), n, 4, &total), -1);
  CHECK_EQ(parseNeighbours(bad, 3, n, 4, &total), -1);
}

TEST(repeater_session) {
  using namespace repadmin;
  Session s;
  const uint8_t key[6] = {1, 2, 3, 4, 5, 6}, other[6] = {9, 9, 9, 9, 9, 9};
  CHECK_EQ(Session::timeoutFor(0), 6000u);
  s.begin(key, 0, 2000);
  CHECK(s.state() == Session::State::LoggingIn);
  const uint8_t ok[] = {0, 0, 1, 3};
  CHECK(!s.onLogin(other, ok, sizeof(ok), 100));          // another node
  CHECK(s.onLogin(key, ok, sizeof(ok), 100));
  CHECK(s.state() == Session::State::Ready && s.admin());
  SimpleRepeaterStats st = {};
  st.batt_milli_volts = 3900;
  s.asked(Session::Ask::Status, 77, 200, 1000);
  CHECK(!s.onResponse(key, 76, (uint8_t*)&st, sizeof(st), 300));   // another tag
  CHECK(!s.onResponse(key, 77, (uint8_t*)&st, 10, 300));           // not a status
  CHECK(s.onResponse(key, 77, (uint8_t*)&st, sizeof(st), 300));
  CHECK(s.hasStatus() && s.status().battMv == 3900 && s.pending() == Session::Ask::None);
  s.asked(Session::Ask::Command, 0, 400, 1000);
  CHECK(s.onText(key, "OK - clock set: 15:00 - 11/12/2026 UTC", 500));
  CHECK(!strncmp(s.lastReply(), "OK - clock set", 14) && s.pending() == Session::Ask::None);
  // A request without answer times out, the session stays open
  s.asked(Session::Ask::Neighbours, 5, 1000, 1000);
  CHECK(!s.tick(6999));
  CHECK(s.tick(7000) && s.timedOut() && s.state() == Session::State::Ready);
  // A wrong password: no answer at all, then Failed
  s.begin(other, 10000, 0);
  CHECK(!s.hasStatus());                                    // another repeater: the old status is gone
  CHECK(s.tick(16000) && s.state() == Session::State::Failed);
  CHECK(!s.onResponse(other, 5, (uint8_t*)&st, sizeof(st), 16100));
}

TEST(fuzz_repeater_answers) {
  using namespace repadmin;
  fuzz::Rng rng(0xADE1);
  for (int it = 0; it < 20000; it++) {
    std::vector<uint8_t> d(rng.next() % 140);
    for (auto& b : d) b = (uint8_t)rng.next();
    Status s;
    parseStatus(d.data(), d.size(), s);
    Neighbour n[Session::MAX_NEIGHBOURS];
    int total = 0;
    const int k = parseNeighbours(d.data(), d.size(), n, Session::MAX_NEIGHBOURS, &total);
    CHECK(k >= -1 && k <= Session::MAX_NEIGHBOURS);
    Login l;
    parseLogin(d.data(), d.size(), l);
    char t[16];
    formatDuration(rng.next(), t, sizeof(t));
    CHECK(strlen(t) < sizeof(t));
  }
}
