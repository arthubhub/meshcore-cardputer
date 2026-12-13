// Radio in the field (batch G): range test and signal finder. Included from test_drivers.cpp.
#include "../../core/drivers/RadioTools.h"

TEST(signal_history_and_beep) {
  SignalHistory h;
  CHECK_EQ(h.peakRssi(0), SignalHistory::NONE);
  CHECK(!h.recent(0));
  h.add(1000, -100, -5.0f);
  h.add(1400, -90, -2.0f);   // the same second: the best is kept
  h.add(3000, -110, -8.0f);
  CHECK_EQ(h.slot(3000, 2), -90);
  CHECK_EQ(h.slot(3000, 0), -110);
  CHECK_EQ(h.slot(3000, 1), SignalHistory::NONE);
  CHECK_EQ(h.peakRssi(3000), -90);
  CHECK_EQ(h.lastRssi(), -110);
  CHECK(h.recent(17000) && !h.recent(18001));
  CHECK_EQ(h.peakRssi(14000), SignalHistory::NONE);   // the peak holds 10 s
  CHECK_EQ(h.slot(62000, 59), -110);                  // 59 s ago: still in the minute
  CHECK_EQ(h.slot(63000, 59), SignalHistory::NONE);   // 60 s: out of it
  CHECK_EQ(SignalHistory::beepPeriodMs(-120), 1500u);
  CHECK_EQ(SignalHistory::beepPeriodMs(-40), 100u);
  CHECK(SignalHistory::beepPeriodMs(-80) < SignalHistory::beepPeriodMs(-100));
  CHECK_EQ(SignalHistory::beepHz(-200), 600);
  CHECK_EQ(SignalHistory::beepHz(0), 2400);
  // Which packets come from the node: its own heard directly, or one it relayed
  const uint8_t node[3] = {0xA1, 0xB2, 0xC3};
  PacketRecord own;
  own.hops = 0;
  own.source = PacketRecord::SRC_NODE;
  own.fromLen = 3;
  memcpy(own.from, node, 3);
  CHECK(SignalHistory::fromNode(own, node, 3));
  PacketRecord relayed;
  relayed.hops = 2;
  relayed.hashBytes = 1;
  relayed.lastHop[0] = 0xA1;
  CHECK(SignalHistory::fromNode(relayed, node, 3));
  relayed.lastHop[0] = 0xA2;
  CHECK(!SignalHistory::fromNode(relayed, node, 3));
  PacketRecord mine = own;
  mine.flags = PacketRecord::TX;
  CHECK(!SignalHistory::fromNode(mine, node, 3));
  PacketRecord channel = own;
  channel.source = PacketRecord::SRC_CHANNEL;
  CHECK(!SignalHistory::fromNode(channel, node, 3));
}

TEST(range_test_schedule_and_log) {
  RangeTest r;
  CHECK(!r.due(0));
  r.start(100000, 30);
  CHECK(r.due(100000));                 // the first probe at once
  r.probing(100000);
  CHECK(!r.due(200000));                // one at a time: waits for its answer
  r.result(true, 6.25f, -3.5f);
  CHECK(!r.due(129999) && r.due(130000));
  r.probing(130000);
  r.result(false, 0, 0);
  CHECK(r.sent() == 2 && r.answered() == 1 && !r.lastOk() && r.lastUp() == 6.25f);
  r.start(0, 1);                         // under 5 s: 5 s
  CHECK(r.intervalS() == 5);
  char line[160];
  RangeTest::csvLine(1793541600, true, 47.2184, -1.5536, 1234.4, true, 6.25f, -3.5f, line, sizeof(line));
  CHECK(!strcmp(line, "2026-11-01T14:00:00Z,47.218400,-1.553600,1234,1,6.25,-3.50\r\n"));
  RangeTest::csvLine(0, false, 0, 0, -1, false, 0, 0, line, sizeof(line));
  CHECK(!strcmp(line, ",,,,0,,\r\n"));
  CHECK(!strncmp(RangeTest::CSV_HEADER, "time_utc,", 9));
  // A person's probe (telemetry): how it heard us is unknown, left empty
  RangeTest::csvLine(1793541600, true, 47.2184, -1.5536, 50, true, NAN, 4.75f, line, sizeof(line));
  CHECK(!strcmp(line, "2026-11-01T14:00:00Z,47.218400,-1.553600,50,1,,4.75\r\n"));
}
