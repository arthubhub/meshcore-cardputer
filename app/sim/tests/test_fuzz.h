// Breakage tests (VALIDATION-3, improvement batch A): every parser that reads something from outside - the GPS, the
// air, the SD card, the keyboard, a file of the data partition - is fed thousands of random and mutated inputs.
// They must never crash, never write or read out of bounds (run them with `make asan`) and keep their invariants.
// Deterministic: the generator is seeded, a failure is replayed by running the test again.
// Included by test_drivers.cpp (its TEST / CHECK harness), before main().
#pragma once
#include <string>
#include <vector>

namespace fuzz {

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 1) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
  bool chance(int percent) { return below(100) < (uint32_t)percent; }
};

// Random text: any byte except NUL, or mostly printable, or from a small alphabet that hits the parsers' syntax
inline std::string text(Rng& r, size_t maxLen, const char* alphabet = nullptr) {
  std::string s;
  const size_t n = r.below((uint32_t)maxLen + 1);
  const int mode = (int)r.below(3);
  for (size_t i = 0; i < n; i++) {
    char c;
    if (alphabet && mode != 0) c = alphabet[r.below((uint32_t)strlen(alphabet))];
    else if (mode == 1) c = (char)(32 + r.below(95));
    else c = (char)(1 + r.below(255));
    s += c;
  }
  return s;
}

// A valid input, damaged: bytes flipped, cut, repeated, spliced with random text
inline std::string mutate(Rng& r, const std::string& seed) {
  std::string s = seed;
  const int edits = 1 + (int)r.below(4);
  for (int e = 0; e < edits; e++) {
    switch (r.below(6)) {
      case 0: if (!s.empty()) s[r.below((uint32_t)s.size())] ^= (char)(1 << r.below(8)); break;
      case 1: s = s.substr(0, r.below((uint32_t)s.size() + 1)); break;
      case 2: if (!s.empty()) { size_t a = r.below((uint32_t)s.size()); s.insert(a, s.substr(a, r.below(20))); } break;
      case 3: s.insert(r.below((uint32_t)s.size() + 1), text(r, 12)); break;
      case 4: if (!s.empty()) s.erase(r.below((uint32_t)s.size()), r.below(8)); break;
      default: if (!s.empty()) s[r.below((uint32_t)s.size())] = (char)(1 + r.below(255)); break;
    }
  }
  for (char& c : s) if (!c) c = ' ';   // C strings: the parsers stop at a NUL anyway
  return s;
}

inline bool terminatedWithin(const char* buf, size_t cap) { return memchr(buf, 0, cap) != nullptr; }

}  // namespace fuzz

TEST(fuzz_nmea_parser) {
  fuzz::Rng r(0xA11CE);
  const std::string valid[] = {
      "$GNRMC,123519.00,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W,A*6A",
      "$GNGGA,123519.00,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47",
      "$GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1*39", "$GPGSV,2,1,08,01,40,083,46,02,17,308,41,12,07,344,39,14,22,228,45*75",
      "$GNZDA,201530.00,04,07,2002,00,00*60"};
  for (int i = 0; i < 6000; i++) {
    NmeaParser p;
    std::string in = r.chance(50) ? fuzz::mutate(r, valid[r.below(5)]) : fuzz::text(r, 200, "$GPNRMCA,.*0123456789EWNS\r\n");
    in += r.chance(50) ? "\r\n" : "";
    for (char c : in) p.feed(c, 1000);
    const GpsState& s = p.state();
    if (s.valid) {
      CHECK(s.lat >= -90 && s.lat <= 90);
      CHECK(s.lon >= -180 && s.lon <= 180);
    }
  }
}

TEST(fuzz_chat_commands) {
  fuzz::Rng r(0xC0FFEE);
  const char* words[] = {"/me", "/join", "/leave", "/msg", "/who", "/nick", "/roll", "/flip", "/poll", "/help", "/expire",
                         "/meet", "/q", "/q+", "/q-", "/geo", "//", "/", "/x"};
  for (int i = 0; i < 20000; i++) {
    std::string d = std::string(words[r.below(19)]) + (r.chance(80) ? " " : "") + fuzz::text(r, 200, " ?|@[]#0123456789dDhmjoffa");
    const ChatCommand c = ChatCommands::parse(d.c_str());
    CHECK(fuzz::terminatedWithin(c.arg, sizeof(c.arg)) && fuzz::terminatedWithin(c.text, sizeof(c.text)));
    CHECK(c.optionCount >= 0 && c.optionCount <= 4);
    char out[MSG_TEXT_MAX + 1];
    if (ChatCommands::format(c, out, sizeof(out), [](uint32_t n, void*) { return n ? n - 1 : 0u; }, nullptr)) {
      CHECK(strlen(out) <= MSG_TEXT_MAX);
    }
    const int opts = ChatCommands::pollOptions(d.c_str());
    CHECK(opts >= 0 && opts <= 9);
    const int v = ChatCommands::pollVote(d.c_str(), 9);
    CHECK(v >= 0 && v <= 9);
  }
}

TEST(fuzz_theme_files) {
  fuzz::Rng r(0x7E3E);
  const std::string valid = "name = Ocean\nbase = Dark\nbackground = #001830\ntext = #E8F4FF\naccent = #00C8AA\n# comment\n";
  for (int i = 0; i < 3000; i++) {
    ThemeCatalog cat;
    for (int k = 0; k < 6; k++) {
      const std::string t = r.chance(60) ? fuzz::mutate(r, valid) : fuzz::text(r, 400, "=#\n abcdefABCDEF0123456789nametextbg_");
      char err[64];
      memset(err, 'X', sizeof(err));
      int warnings = -1;
      cat.add(t.c_str(), "Card", err, sizeof(err), warnings);
      CHECK(fuzz::terminatedWithin(err, sizeof(err)));
      CHECK(warnings >= 0);
    }
    CHECK(cat.count() >= ThemeCatalog::BUILTIN && cat.count() <= ThemeCatalog::BUILTIN + ThemeCatalog::MAX_CUSTOM);
    for (int k = 0; k < cat.count(); k++) CHECK(fuzz::terminatedWithin(cat.at(k).name, sizeof(cat.at(k).name)));
  }
}

TEST(fuzz_tile_catalog_and_pack_files) {
  fuzz::Rng r(0x711E);
  for (int i = 0; i < 5000; i++) {
    TileCatalog c;
    for (int k = 0; k < 12; k++) c.addEntry(fuzz::text(r, 6, "0123456789px.").c_str());
    for (int k = 0; k < 4; k++) {
      const std::string d = r.chance(50) ? fuzz::mutate(r, "48.8566 2.3522 10 15\nParis\n") : fuzz::text(r, 80, "0123456789.- e\n");
      c.addDescription(d.c_str(), r.chance(30));
    }
    if (c.hasLevels()) CHECK(c.zmin() >= 0 && c.zmin() <= c.zmax() && c.zmax() <= 22);
    if (c.hasView()) CHECK(c.lat() >= -90 && c.lat() <= 90 && c.lon() >= -180 && c.lon() <= 180);
  }
}

TEST(fuzz_data_partition_files) {
  // QuickReplies, ConversationTimers, DistanceRecords read their own small files: a damaged or foreign file must give
  // a sane state (counts within limits, terminated strings), never a crash
  fuzz::Rng r(0xF11E5);
  for (int i = 0; i < 3000; i++) {
    MemoryStorage disk;
    for (const char* path : {"/quick", "/mtimers", "/records"}) {
      std::vector<uint8_t> bytes(r.below(1200));
      for (auto& b : bytes) b = (uint8_t)r.next();
      if (bytes.size() >= 8 && r.chance(60)) {   // keep the real magic sometimes, so the counts get read
        const uint32_t magic = !strcmp(path, "/quick") ? 0x31525143u : !strcmp(path, "/mtimers") ? 0x31544D43u : 0x31524443u;
        memcpy(bytes.data(), &magic, 4);
      }
      disk.files[path] = bytes;
    }
    QuickReplies q;
    q.begin(&disk);
    CHECK(q.userCount() >= 0 && q.userCount() <= QuickReplies::MAX_USER);
    for (int k = 0; k < q.count(); k++) CHECK(strlen(q.at(k)) <= QuickReplies::TEXT_LEN);
    ConversationTimers t;
    t.begin(&disk);
    CHECK(t.count() >= 0 && t.count() <= ConversationTimers::MAX);
    DistanceRecords d;
    d.begin(&disk);
    CHECK(fuzz::terminatedWithin(d.best(true).name, sizeof(d.best(true).name)));
    CHECK(fuzz::terminatedWithin(d.best(false).name, sizeof(d.best(false).name)));
    // Templates with variables into buffers of every small size
    TemplateContext ctx;
    ctx.hasPos = r.chance(50);
    ctx.lat = (double)r.below(18000) / 100 - 90;
    ctx.lon = (double)r.below(36000) / 100 - 180;
    ctx.batteryPercent = (int)r.below(120) - 10;
    ctx.unixTime = r.next();
    ctx.name = "Name";
    const std::string tpl = fuzz::text(r, 120, "{}posbatimenaeqx ");
    char out[64];
    const size_t cap = 1 + r.below(sizeof(out));
    memset(out, 'X', sizeof(out));
    QuickReplies::expand(tpl.c_str(), ctx, out, cap);
    CHECK(strlen(out) < cap);
  }
}

TEST(fuzz_text_helpers) {
  fuzz::Rng r(0x7E47);
  for (int i = 0; i < 15000; i++) {
    const std::string s = fuzz::text(r, 200, "@[]:+-<3okl, .geo:0123456789#/\xC3\xA9");
    // Reactions
    char target[24];
    const int k = Reactions::parse(s.c_str(), target, 1 + r.below(sizeof(target)));
    CHECK(k >= -1 && k < Reactions::KINDS);
    // Help lines
    HelpItem items[6];
    const int n = HelpLine::split(s.c_str(), items, 6);
    CHECK(n >= 0 && n <= 6);
    for (int j = 0; j < n; j++) CHECK(fuzz::terminatedWithin(items[j].key, sizeof(items[j].key)) &&
                                      fuzz::terminatedWithin(items[j].action, sizeof(items[j].action)));
    // Positions in text
    double lat, lon;
    if (geotext::find(s.c_str(), lat, lon)) CHECK(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180);
    // Mentions shown, completed
    char shown[MSG_TEXT_MAX + 1];
    MentionSpan spans[4];
    const int sp = MentionText::toDisplay(s.c_str(), shown, 1 + r.below(sizeof(shown)), spans, 4);
    CHECK(sp >= 0 && sp <= 4);
    char draft[MSG_TEXT_MAX + 1];
    snprintf(draft, sizeof(draft), "%s", s.c_str());
    MentionText::complete(draft, sizeof(draft), r.below((uint32_t)strlen(draft) + 1), "Bob");
    CHECK(fuzz::terminatedWithin(draft, sizeof(draft)));
    // Shortening never makes a text longer
    char shorter[MSG_TEXT_MAX + 1];
    snprintf(shorter, sizeof(shorter), "%s", s.c_str());
    const size_t before = strlen(shorter);
    Abbreviator::shorten(shorter);
    CHECK(strlen(shorter) <= before);
    // Key names
    KeyEvent e;
    parseKeyName(fuzz::text(r, 12, "fnshiftctrlalt+enteresc;./`").c_str(), e);
  }
}

TEST(fuzz_serial_line_and_morse) {
  fuzz::Rng r(0x5E41);
  for (int i = 0; i < 3000; i++) {
    UnclaimedSerial u;
    const std::string s = fuzz::text(r, 500, "boot standalone\r\nhelp ");
    for (char c : s) {
      if (u.feed(c)) CHECK(strlen(u.line()) <= UnclaimedSerial::LINE_LEN);
    }
    MorsePlayer m;
    m.start(fuzz::text(r, 200).c_str(), 0);
    uint16_t tone;
    uint32_t t = 0;
    int beeps = 0;
    while (m.active() && t < 10u * 3600 * 1000) {   // always ends: at most 160 characters of at most 7 signals
      if (m.poll(t, tone)) { beeps++; CHECK(tone == MorsePlayer::UNIT_MS || tone == 3 * MorsePlayer::UNIT_MS); }
      t += MorsePlayer::UNIT_MS;
    }
    CHECK(!m.active());
    CHECK(beeps <= 160 * 7);
  }
}

TEST(fuzz_location_math) {
  fuzz::Rng r(0x10CA);
  for (int i = 0; i < 20000; i++) {
    const double lat = ((double)r.next() / 4294967295.0) * 220 - 110;   // out of range too
    const double lon = ((double)r.next() / 4294967295.0) * 400 - 200;
    const int place = places::guess(lat, lon);
    CHECK(place >= -1 && place < places::count());
    char g[13];
    geohash::encode(lat, lon, (int)r.below(16) - 2, g);
    CHECK(strlen(g) >= 1 && strlen(g) <= 12);
    const uint32_t unix = r.next();
    const int off = timezone_rules::offsetMinutes((uint8_t)r.below(8) | (r.chance(10) ? 0xF8 : 0), (int)r.below(1561) - 720, unix);
    CHECK(off >= -720 - 60 && off <= 840 + 60);
    double la = lat, lo = lon;
    PositionBlur::apply((uint8_t)r.below(5), la, lo);
    if (lat >= -90 && lat <= 90) CHECK(la >= -90.01 && la <= 90.01);
    const SunDay d = SunTimes::forDay(lat > 89 ? 89 : lat < -89 ? -89 : lat, lon, unix);
    CHECK(d.kind == SunDay::NORMAL || d.kind == SunDay::ALWAYS_UP || d.kind == SunDay::ALWAYS_DOWN);
  }
}

TEST(fuzz_packets_from_the_air) {
  // The packet log, the live tracer and the echo receipts decode frames heard from anyone: random headers, path bytes
  // that claim up to 63 hops of up to 4 bytes, payloads of any length
  fuzz::Rng r(0xA112);
  PacketLog log;
  TrafficTracer tracer;
  EchoTracker echoes;
  log.addObserver(&tracer);
  log.addObserver(&echoes);
  uint8_t path[256], payload[256];
  for (int i = 0; i < 30000; i++) {
    for (auto& b : path) b = (uint8_t)r.next();
    PacketLogFrame f;
    f.header = (uint8_t)r.next();
    f.pathLen = (uint8_t)r.next();
    const int claimed = (f.pathLen & 63) * ((f.pathLen >> 6) + 1);   // what the wire byte says
    f.path = r.chance(95) ? path : nullptr;
    (void)claimed;                                                    // always within the 256 bytes above
    f.payloadLen = r.below(256);
    std::vector<uint8_t> exact(payload, payload + f.payloadLen);     // a buffer of exactly payloadLen bytes
    for (auto& b : exact) b = (uint8_t)r.next();
    f.payload = f.payloadLen ? exact.data() : nullptr;
    f.rawLen = (int)r.below(300);
    f.snr = (float)((int)r.below(80) - 40) / 4;
    f.rssi = -(float)r.below(140);
    f.ms = (uint32_t)i * 1000;
    f.tx = r.chance(10);
    log.add(f);
    if (r.chance(5)) { EchoTracker::Tag t; echoes.expect(t); }
    EchoTracker::Tag tag;
    int n;
    while (echoes.takeChanged(f.ms, tag, n)) CHECK(n >= 0);
  }
  CHECK(log.count() > 0 && log.count() <= PacketLog::CAPACITY);
  CHECK(tracer.nodes() <= TrafficTracer::MAX_NODES && tracer.links() <= TrafficTracer::MAX_LINKS);
}

TEST(fuzz_tutorial_and_screen_dump) {
  fuzz::Rng r(0x70A5);
  for (int i = 0; i < 2000; i++) {
    Tutorial t;
    t.start();
    for (int k = 0; k < 200 && t.active(); k++) {
      KeyEvent e;
      e.code = (KeyCode)r.below(12);
      e.ch = (char)(32 + r.below(95));
      e.mods = (uint8_t)r.below(32);
      if (t.before(e, e) == Tutorial::Result::PASS) t.after(e, e);
      CHECK(t.step() >= 0 && t.step() <= Tutorial::count());
    }
    uint16_t px[240];
    for (auto& p : px) p = (uint16_t)r.next();
    static char line[ScreenDump::lineSize(240)];
    const int w = 1 + (int)r.below(240);
    const size_t n = ScreenDump::rowLine((int)r.below(1000), px, w, line);
    CHECK(n < sizeof(line) && strlen(line) == n);
  }
}

TEST(store_damaged_message_files_read_safely) {
  // A history file damaged on the flash (or written by something else): every record read must still be safe to show
  fuzz::Rng r(0x5701E);
  for (int i = 0; i < 400; i++) {
    MemoryStorage disk;
    MessageStore st;
    st.begin(&disk);
    ConvKey k;
    k.kind = ConvKey::DIRECT;
    k.id[0] = (uint8_t)i;
    for (int m = 0; m < 5; m++) {
      StoredMsg msg;
      msg.ts = 1700000000 + m;
      snprintf(msg.text, sizeof(msg.text), "message %d", m);
      st.append(k, "Bob", msg, true);
    }
    st.flush();
    char path[24];
    k.path(path, sizeof(path));
    auto& f = disk.files[path];
    for (int e = 0; e < 200; e++) f[r.below((uint32_t)f.size())] = (uint8_t)r.next();   // garbage over the records
    if (r.chance(50)) {                              // and whole records with no zero byte at all
      const size_t from = r.below((uint32_t)f.size());
      for (size_t b = from; b < f.size() && b < from + sizeof(StoredMsg) * 2; b++) f[b] = (uint8_t)(1 + r.below(255));
    }
    if (r.chance(30)) f.resize(r.below((uint32_t)f.size() + 1));
    MessageStore again;
    again.begin(&disk);
    StoredMsg out[MessageStore::MAX_MSGS];
    const int n = again.loadRecent(k, out, MessageStore::MAX_MSGS, 0);
    CHECK(n >= 0 && n <= 5);
    for (int m = 0; m < n; m++) {
      CHECK(fuzz::terminatedWithin(out[m].text, sizeof(out[m].text)));
      CHECK(fuzz::terminatedWithin(out[m].sender, sizeof(out[m].sender)));
      CHECK(out[m].route.view().hops() <= 64);
    }
    StoredMsg one;
    if (again.read(k, 0, one)) CHECK(fuzz::terminatedWithin(one.text, sizeof(one.text)) && fuzz::terminatedWithin(one.sender, sizeof(one.sender)));
  }
}

TEST(store_damaged_index_starts_sane) {
  fuzz::Rng r(0x1D3E);
  for (int i = 0; i < 2000; i++) {
    MemoryStorage disk;
    std::vector<uint8_t> idx(r.below(6000));
    for (auto& b : idx) b = (uint8_t)r.next();
    if (idx.size() >= 12 && r.chance(70)) {          // a plausible header over garbage records
      MessageStore probe;
      probe.begin(&disk);
      ConvKey k;
      k.kind = ConvKey::CHANNEL;
      StoredMsg m;
      probe.append(k, "Public", m, false);
      probe.flush();
      auto good = disk.files["/mindex"];
      if (good.size() >= 12) memcpy(idx.data(), good.data(), 12);
      disk.files.clear();
    }
    disk.files["/mindex"] = idx;
    MessageStore st;
    st.begin(&disk);
    CHECK(st.count() >= 0 && st.count() <= MessageStore::MAX_CONVS);
    for (int c = 0; c < st.count(); c++) {
      const ConvMeta* m = st.at(c);
      CHECK(m && fuzz::terminatedWithin(m->name, sizeof(m->name)) && fuzz::terminatedWithin(m->last, sizeof(m->last)));
      StoredMsg out[4];
      const int n = st.loadRecent(m->key, out, 4, 0);
      CHECK(n >= 0 && n <= 4);
    }
    // Still usable: a new conversation can be written and read back
    ConvKey k;
    k.kind = ConvKey::DIRECT;
    k.id[0] = 0xAB;
    k.id[5] = 0xCD;
    StoredMsg m;
    strcpy(m.text, "after");
    if (st.count() < MessageStore::MAX_CONVS) {
      CHECK(st.append(k, "New", m, true) >= 0);
      StoredMsg back;
      CHECK(st.read(k, st.find(k)->total - 1, back) && !strcmp(back.text, "after"));
    }
  }
}

TEST(store_power_cut_at_every_step) {
  // A day of use: conversations created, messages in and out, acknowledgements, a rename, read marks, a deletion, a
  // timer erasing old texts, flushes in between. The power goes at the k-th flash change, for every k: after the
  // reboot the store opens, everything it lists can be read, and it keeps working.
  auto workload = [](MessageStore& st) {
    ConvKey a, b, ch;
    a.kind = ConvKey::DIRECT; a.id[0] = 1;
    b.kind = ConvKey::DIRECT; b.id[0] = 2;
    ch.kind = ConvKey::CHANNEL; ch.id[0] = 3;
    for (int i = 0; i < 70; i++) {                  // more than MAX_MSGS: the ring wraps
      StoredMsg m;
      m.ts = 1700000000 + i * 60;
      m.outgoing = i % 3 == 0;
      snprintf(m.text, sizeof(m.text), "message %d", i);
      const ConvKey& k = i % 5 == 0 ? b : i % 2 ? ch : a;
      const int32_t seq = st.append(k, k == ch ? "Public" : k == a ? "Alice" : "Bob", m, !m.outgoing);
      if (seq >= 0 && m.outgoing) { m.state = MSG_DELIVERED; st.update(k, (uint32_t)seq, m); }
      if (i % 9 == 0) st.flush();
    }
    st.rename(a, "Alice B.");
    st.markRead(ch);
    st.eraseOlderThan(a, 1700000000 + 30 * 60, 10);
    st.remove(b);
    st.flush();
  };
  FakeStorage probe;
  {
    MessageStore st;
    st.begin(&probe);
    workload(st);
  }
  const uint32_t total = probe.changes();
  CHECK(total > 50);
  for (uint32_t cut = 0; cut <= total; cut++) {
    for (uint32_t keep : {0u, 7u}) {                // a write cut at its start, or after a few bytes (FAT)
      FakeStorage disk;
      disk.cutAt(cut, keep);
      {
        MessageStore st;
        st.begin(&disk);
        workload(st);                                // every operation after the cut fails: no crash either
      }
      disk.reboot();
      MessageStore st;
      st.begin(&disk);
      CHECK(st.count() >= 0 && st.count() <= MessageStore::MAX_CONVS);
      for (int c = 0; c < st.count(); c++) {
        const ConvMeta* m = st.at(c);
        CHECK(fuzz::terminatedWithin(m->name, sizeof(m->name)));
        StoredMsg out[MessageStore::MAX_MSGS];
        const int n = st.loadRecent(m->key, out, MessageStore::MAX_MSGS, 0);
        CHECK(n >= 0 && (uint32_t)n <= st.total(m->key));
        for (int i = 0; i < n; i++) CHECK(fuzz::terminatedWithin(out[i].text, sizeof(out[i].text)));
      }
      // Keeps working: a new message is written and read back
      ConvKey k;
      k.kind = ConvKey::DIRECT;
      k.id[0] = 9;
      StoredMsg m;
      strcpy(m.text, "after the cut");
      const int32_t seq = st.append(k, "Zoe", m, true);
      CHECK(seq >= 0);
      StoredMsg back;
      CHECK(seq >= 0 && st.read(k, (uint32_t)seq, back) && !strcmp(back.text, "after the cut"));
      CHECK(st.flush());
    }
  }
}

TEST(crash_ring_survives_only_what_it_wrote) {
  static CrashRing ring;                      // as in RTC memory: no constructor
  // Power-on: random memory is never taken for a log
  fuzz::Rng r(0xC4A5);
  int accepted = 0;
  for (int i = 0; i < 20000; i++) {
    uint8_t* raw = reinterpret_cast<uint8_t*>(&ring);
    for (size_t b = 0; b < sizeof(ring); b++) raw[b] = (uint8_t)r.next();
    if (r.chance(20)) ring.magic = CrashRing::MAGIC;   // even with the right magic
    accepted += ring.valid();
    char out[64];
    ring.copy(out, sizeof(out));
    CHECK(fuzz::terminatedWithin(out, sizeof(out)));
  }
  CHECK_EQ(accepted, 0);
  // Written: kept, oldest first; wrapped: the newest SIZE bytes
  ring.reset();
  ring.append("first line\n", 11);
  ring.append("second line\n", 12);
  char out[CrashRing::SIZE + 1];
  CHECK(ring.valid());
  CHECK_EQ(ring.copy(out, sizeof(out)), 23u);
  CHECK(!strcmp(out, "first line\nsecond line\n"));
  std::string big;
  for (int i = 0; i < 300; i++) big += "line " + std::to_string(i) + "\n";
  ring.append(big.c_str(), big.size());
  CHECK_EQ(ring.copy(out, sizeof(out)), CrashRing::SIZE);
  CHECK(!strcmp(out + CrashRing::SIZE - 9, "line 299\n"));
  // Bytes that are not text come out as '?'; a short buffer is cut and terminated
  ring.reset();
  ring.append("a\x01\xff" "b\n", 5);
  ring.copy(out, sizeof(out));
  CHECK(!strcmp(out, "a??b\n"));
  char small[4];
  CHECK_EQ(ring.copy(small, sizeof(small)), 3u);
  CHECK(!strcmp(small, "a??"));
  // A damaged ring (a crash in the middle of an update) is dropped, then restarted by the next line
  ring.head = CrashRing::SIZE + 5;
  CHECK(!ring.valid());
  ring.append("new\n", 4);
  CHECK(ring.valid());
  ring.copy(out, sizeof(out));
  CHECK(!strcmp(out, "new\n"));
}

// Soak guard (VALIDATION-14): while a soak test types random keys, the user's timers and quick replies stay as
// they were; everything works again once the guard is off, and a fresh start has it off.
TEST(soak_guard_blocks_changes_while_on) {
  CHECK(!soak::active());
  MemoryStorage disk;
  ConversationTimers t;
  t.begin(&disk);
  QuickReplies q;
  q.begin(&disk);
  const int quick = q.count();
  CHECK(q.add("kept"));
  soak::set(true);
  CHECK(soak::active());
  CHECK(!t.set(directConv(1), 3600));
  CHECK_EQ(t.count(), 0);
  CHECK(!q.add("random keys"));
  CHECK(!q.removeUser(0));
  CHECK_EQ(q.count(), quick + 1);
  CHECK_EQ(soak::blocked(), 3u);
  soak::set(false);
  CHECK_EQ(soak::blocked(), 0u);
  CHECK(t.set(directConv(1), 3600));
  CHECK(q.removeUser(0));
  CHECK_EQ(q.count(), quick);
}

// Tile columns known to exist or not on the SD card (found by the soak test: missing tiles were looked up on every redraw)
TEST(tile_columns_remember_what_the_card_holds) {
  TileColumns c;
  CHECK(c.lookup(12, 2034) == TileColumns::UNKNOWN);
  c.put(12, 2034, false);
  c.put(12, 2035, true);
  CHECK(c.lookup(12, 2034) == TileColumns::MISSING);
  CHECK(c.lookup(12, 2035) == TileColumns::PRESENT);
  CHECK(c.lookup(11, 2034) == TileColumns::UNKNOWN);   // another zoom is another column
  c.put(12, 2034, true);                               // updated, not duplicated
  CHECK(c.lookup(12, 2034) == TileColumns::PRESENT);
  // Full: the oldest makes room, the newest are kept
  for (int i = 0; i < TileColumns::SIZE; i++) c.put(5, i, (i & 1) != 0);
  CHECK(c.lookup(12, 2035) == TileColumns::UNKNOWN);
  CHECK(c.lookup(5, TileColumns::SIZE - 1) == TileColumns::PRESENT);
  CHECK(c.lookup(5, 0) == TileColumns::MISSING);
  c.put(-1, 3, true);                                  // nonsense zoom: ignored
  CHECK(c.lookup(-1, 3) == TileColumns::UNKNOWN);
  c.clear();
  CHECK(c.lookup(5, 1) == TileColumns::UNKNOWN);
  // Random use never loses the most recent answer
  fuzz::Rng rng(77);
  for (int i = 0; i < 20000; i++) {
    const int z = (int)(rng.next() % 23), x = (int)(rng.next() % 300);
    const bool p = rng.next() & 1;
    c.put(z, x, p);
    CHECK(c.lookup(z, x) == (p ? TileColumns::PRESENT : TileColumns::MISSING));
  }
}
