#pragma once
// Radio in the field (batch G): the range test against a repeater (RADIO-3) and the signal finder (RADIO-1).
// Portable: the history of a node's signal, the beep that follows it, the probe schedule and the CSV log.
// A probe is a TRACE through that repeater alone: it says how well it heard us (SNR up) and how well we heard its
// answer (SNR down), with one packet each way and no login.
#include <stddef.h>
#include <stdint.h>

struct PacketRecord;

class SignalHistory {
public:
  static constexpr int SLOTS = 60;            // the last minute, one slot per second (the best packet of that second)
  static constexpr int NONE = -999;
  void reset();
  void add(uint32_t nowMs, int rssi, float snr);
  int lastRssi() const { return _lastRssi; }
  float lastSnr() const { return _lastSnr; }
  uint32_t lastMs() const { return _lastMs; }
  int count() const { return _count; }
  int peakRssi(uint32_t nowMs) const;         // the best of the last 10 s; NONE when nothing heard
  int slot(uint32_t nowMs, int secondsAgo) const;   // the best RSSI of that second, NONE when nothing
  bool recent(uint32_t nowMs) const { return _count && nowMs - _lastMs < 15000; }
  // The beep: faster and higher when the signal is stronger (-120 dBm slow and low, -40 dBm fast and high)
  static uint32_t beepPeriodMs(int rssi);
  static uint16_t beepHz(int rssi);
  // A packet whose last transmitter was this node: its own heard directly, or one it relayed to us
  static bool fromNode(const PacketRecord& r, const uint8_t* prefix, int prefixLen);

private:
  int16_t _best[SLOTS];
  uint32_t _second[SLOTS];
  int _lastRssi = NONE, _count = 0;
  float _lastSnr = 0;
  uint32_t _lastMs = 0;
  bool _init = false;
};

class RangeTest {
public:
  static const char* const CSV_HEADER;
  void start(uint32_t nowMs, uint8_t intervalS);
  void stop() { _active = false; }
  bool active() const { return _active; }
  uint8_t intervalS() const { return _interval; }
  bool due(uint32_t nowMs) const;             // time for the next probe (none waiting)
  void probing(uint32_t nowMs);
  bool waiting() const { return _waiting; }
  void result(bool ok, float snrUp, float snrDown);
  uint32_t sent() const { return _sent; }
  uint32_t answered() const { return _ok; }
  float lastUp() const { return _up; }
  float lastDown() const { return _down; }
  bool lastOk() const { return _lastOk; }
  static size_t csvLine(uint32_t unix, bool hasPos, double lat, double lon, double distanceM, bool ok, float snrUp,
                        float snrDown, char* out, size_t n);

private:
  bool _active = false, _waiting = false, _lastOk = false;
  uint8_t _interval = 30;
  uint32_t _lastProbeMs = 0, _sent = 0, _ok = 0;
  float _up = 0, _down = 0;
};
