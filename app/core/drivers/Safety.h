#pragma once
// Safety in the field (batch D): the SOS beacon (SECURITY-5) and the check-in (SECURITY-6). Portable: the settings, the
// state and the timing; App sends the messages through the mesh service (core/App.cpp, SafetyRunner).
//  - SOS: a message with our exact position (an emergency: not blurred) to the favourites and / or a channel, again
//    every N minutes until stopped. Still on after a restart (a crash or an empty battery must not end it).
//  - Check-in: no key pressed for N hours -> "Are you OK?" with beeps for 5 minutes; still no key -> one message to
//    the favourites, with the last position; a key re-arms it.
//  - An SOS received (a message starting with "SOS"): an alarm that wakes the screen even in silent mode (App).
// Kept on the data partition (/safety).
#include <stddef.h>
#include <stdint.h>
#include "../MessageStore.h"   // ConvKey

class Storage;

class Safety {
public:
  struct Config {
    uint8_t sosMinutes = 5;          // 2, 5, 10, 15, 30
    uint8_t sosToFavourites = 1;
    ConvKey sosChannel;              // invalid: no channel
    uint8_t checkInHours = 0;        // 0 off, 1, 2, 4, 8, 12, 24
  };
  static constexpr int MAX_TARGETS = 5;   // 4 favourites + 1 channel
  static constexpr const char* PATH = "/safety";

  void begin(Storage* st);   // a damaged file: defaults, SOS off
  const Config& config() const { return _cfg; }
  bool setConfig(const Config& c);   // values outside the lists are brought back to the nearest allowed

  // SOS
  bool startSos(uint32_t nowUnix);
  void stopSos();
  bool sosActive() const { return _st.sosActive; }
  uint16_t sosCount() const { return _st.sosSent; }
  uint32_t sosStartedUnix() const { return _st.sosStartedUnix; }
  bool sosDue(uint32_t nowMs) const;          // the first one at once, then every sosMinutes
  void sosSent(uint32_t nowMs);
  uint32_t sosNextInMs(uint32_t nowMs) const;

  // Check-in
  static constexpr uint32_t GRACE_MS = 5 * 60000u;   // "Are you OK?" before it goes
  bool checkInAsking(uint32_t nowMs, uint32_t lastKeyMs) const;   // in the grace time
  bool checkInDue(uint32_t nowMs, uint32_t lastKeyMs) const;      // the grace time is over
  void checkInSent();
  void activity();                            // a key: re-armed
  bool checkInFired() const { return _st.checkInFired; }

  // The texts (at most MSG_TEXT_MAX bytes), position as "47.21840,-1.55360" (the app opens it on a map)
  static size_t sosText(const char* name, int count, bool hasPos, double lat, double lon, int batteryPct, char* out,
                        size_t n);
  static size_t checkInText(const char* name, int hours, bool hasPos, double lat, double lon, int batteryPct,
                            char* out, size_t n);
  // A received message that is an SOS: "SOS" then a space, '!' or ':' (ours, or typed by hand in another app)
  static bool isSos(const char* text);
  // Step lists for the settings
  static uint8_t stepMinutes(uint8_t v, int delta);
  static uint8_t stepHours(uint8_t v, int delta);

private:
  struct State {
    uint8_t sosActive = 0;
    uint8_t checkInFired = 0;
    uint16_t sosSent = 0;
    uint32_t sosStartedUnix = 0;
  };
  bool save();
  Config _cfg;
  State _st;
  uint32_t _lastSosMs = 0;
  bool _sentSinceBoot = false;
  Storage* _stg = nullptr;
};
