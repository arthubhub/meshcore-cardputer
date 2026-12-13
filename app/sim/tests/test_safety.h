// Safety (batch D): SOS beacon and check-in. Included from test_drivers.cpp.
#include "../../core/drivers/Safety.h"

TEST(sos_beacon_timing_and_restart) {
  MemoryStorage disk;
  Safety s;
  s.begin(&disk);
  CHECK(!s.sosActive() && !s.sosDue(0));
  CHECK(s.config().sosMinutes == 5 && s.config().sosToFavourites == 1 && s.config().checkInHours == 0);
  CHECK(s.startSos(1793541600));
  CHECK(s.sosDue(1000));                 // the first one at once
  s.sosSent(1000);
  CHECK(!s.sosDue(1000 + 299999));
  CHECK(s.sosNextInMs(1000 + 240000) == 60000);
  CHECK(s.sosDue(1000 + 300000));
  s.sosSent(301000);
  CHECK(s.sosCount() == 2);
  // A restart (crash, empty battery): still on, sends at once, the count goes on
  Safety again;
  again.begin(&disk);
  CHECK(again.sosActive() && again.sosCount() == 2 && again.sosStartedUnix() == 1793541600);
  CHECK(again.sosDue(5));
  again.sosSent(5);
  CHECK(again.sosCount() == 3);
  again.stopSos();
  CHECK(!again.sosActive() && !again.sosDue(999999999));
  Safety off;
  off.begin(&disk);
  CHECK(!off.sosActive());
}

TEST(check_in_after_hours_without_a_key) {
  MemoryStorage disk;
  Safety s;
  s.begin(&disk);
  CHECK(!s.checkInDue(100u * 3600000u, 0));   // off by default
  Safety::Config c = s.config();
  c.checkInHours = 3;                          // not in the list: brought to 4
  CHECK(s.setConfig(c));
  CHECK(s.config().checkInHours == 4);
  CHECK(!s.checkInAsking(4u * 3600000u - 1, 0) && !s.checkInDue(4u * 3600000u - 1, 0));
  CHECK(s.checkInAsking(4u * 3600000u, 0) && !s.checkInDue(4u * 3600000u, 0));   // "Are you OK?" first
  CHECK(s.checkInAsking(4u * 3600000u + Safety::GRACE_MS - 1, 0));
  CHECK(s.checkInDue(4u * 3600000u + Safety::GRACE_MS, 0) && !s.checkInAsking(4u * 3600000u + Safety::GRACE_MS, 0));
  s.checkInSent();
  CHECK(!s.checkInDue(10u * 3600000u, 0));     // once per quiet period
  s.activity();                                // a key re-arms it
  CHECK(!s.checkInDue(10u * 3600000u, 10u * 3600000u - 1000));
  CHECK(s.checkInDue(15u * 3600000u, 10u * 3600000u));
  CHECK(Safety::isSos("SOS from Bob #1: 47.2,-1.5") && Safety::isSos("SOS de Bob") && Safety::isSos("SOS!") &&
        Safety::isSos("SOS: help") && Safety::isSos("SOS"));
  CHECK(!Safety::isSos("SOSIE") && !Safety::isSos("sos") && !Safety::isSos("my SOS") && !Safety::isSos(nullptr));
  // Lists
  CHECK(Safety::stepMinutes(5, 1) == 10 && Safety::stepMinutes(30, 1) == 30 && Safety::stepMinutes(2, -1) == 2);
  CHECK(Safety::stepHours(0, 1) == 1 && Safety::stepHours(24, 1) == 24 && Safety::stepHours(1, -1) == 0);
  CHECK(Safety::stepMinutes(200, 0) == 30 && Safety::stepHours(7, 0) == 8);
}

TEST(safety_texts_and_damaged_file) {
  char t[MSG_TEXT_MAX + 1];
  i18n::set(LANG_EN);
  Safety::sosText("Raphael", 3, true, 47.21840, -1.55360, 45, t, sizeof(t));
  CHECK(!strcmp(t, "SOS from Raphael #3: 47.21840,-1.55360 bat 45%. Please help or relay."));
  Safety::sosText("Raphael", 1, false, 0, 0, -1, t, sizeof(t));
  CHECK(!strcmp(t, "SOS from Raphael #1: position unknown. Please help or relay."));
  Safety::checkInText("Raphael", 4, true, 47.2, -1.5, 80, t, sizeof(t));
  CHECK(!strncmp(t, "Check-in: no key pressed on Raphael's Cardputer for 4 h.", 56));
  i18n::set(LANG_FR);
  Safety::sosText("Raphaël", 2, true, 1, 2, 10, t, sizeof(t));
  CHECK(!strncmp(t, "SOS de Raphaël n°2 : 1.00000,2.00000", 37));
  i18n::set(LANG_EN);
  // The longest name still fits a message, cut between characters
  Safety::checkInText("ÉÉÉÉÉÉÉÉÉÉÉÉÉÉÉ", 24, true, -89.99999, -179.99999, 100, t, sizeof(t));
  CHECK(strlen(t) <= MSG_TEXT_MAX);
  char small[20];
  Safety::sosText("Raphael", 3, true, 1, 2, 3, small, sizeof(small));
  CHECK(strlen(small) < sizeof(small));
  // A damaged file: defaults and SOS off, never a crash
  fuzz::Rng rng(0x5AFE);
  for (int it = 0; it < 3000; it++) {
    std::vector<uint8_t> junk(rng.next() % 80);
    for (auto& b : junk) b = (uint8_t)rng.next();
    if (it % 2 && junk.size() >= 4) { const uint32_t magic = 0x45464153; memcpy(junk.data(), &magic, 4); }
    MemoryStorage d;
    d.write(Safety::PATH, 0, junk.data(), (uint32_t)junk.size());
    Safety s;
    s.begin(&d);
    const Safety::Config& c = s.config();
    CHECK(Safety::stepMinutes(c.sosMinutes, 0) == c.sosMinutes && Safety::stepHours(c.checkInHours, 0) == c.checkInHours);
    CHECK(c.sosChannel.kind == ConvKey::NONE || c.sosChannel.kind == ConvKey::CHANNEL);
  }
}

TEST(soak_guard_keeps_the_sos_off) {
  MemoryStorage disk;
  Safety s;
  s.begin(&disk);
  soak::set(true);
  CHECK(!s.startSos(1) && !s.sosActive());
  Safety::Config c = s.config();
  c.checkInHours = 1;
  CHECK(!s.setConfig(c));
  CHECK(s.config().checkInHours == 0);   // unchanged
  soak::set(false);
}
