#pragma once
// Repeater administration (MESSAGING-4, batch C), the useful part of the phone app's: log in with a password (admin
// or guest), read the status (battery, uptime, packets, airtime, noise), the neighbours it hears, sync its clock, make
// it advertise, restart it. Formats of MeshCore's simple_repeater (v1.18): status = RepeaterStats after the 4-byte
// tag; neighbours = total, count, then (key prefix, seconds since heard, SNR x 4); CLI commands as text ("clock sync",
// "advert", "reboot") answered by text. Portable: building the requests, reading the answers, the session.
#include <stddef.h>
#include <stdint.h>

namespace repadmin {

constexpr uint8_t REQ_STATUS = 0x01;       // REQ_TYPE_GET_STATUS (guests may ask too)
constexpr uint8_t REQ_NEIGHBOURS = 0x06;   // REQ_TYPE_GET_NEIGHBOURS
constexpr uint8_t NEIGHBOUR_PREFIX = 4;    // key bytes asked per neighbour

struct Login {
  bool ok = false;
  bool admin = false;
  uint8_t permissions = 0;
};
// The answer to a login (after its 4-byte timestamp): RESP_SERVER_LOGIN_OK, or the legacy "OK"
bool parseLogin(const uint8_t* d, size_t len, Login& out);

struct Status {
  uint16_t battMv = 0, txQueue = 0;
  int16_t noiseFloor = 0, lastRssi = 0;
  uint32_t recv = 0, sent = 0, airSecs = 0, upSecs = 0;
  uint32_t sentFlood = 0, sentDirect = 0, recvFlood = 0, recvDirect = 0;
  uint16_t errEvents = 0;
  float lastSnr = 0;
  uint16_t directDups = 0, floodDups = 0;
  uint32_t rxAirSecs = 0, recvErrors = 0;
  bool hasRx = false;          // the last two fields (newer repeaters)
};
constexpr size_t STATUS_MIN = 44;    // up to n_recv_direct: older repeaters
constexpr size_t STATUS_FULL = 56;   // sizeof(RepeaterStats) in v1.18
bool parseStatus(const uint8_t* d, size_t len, Status& out);   // after the tag

struct Neighbour {
  uint8_t prefix[NEIGHBOUR_PREFIX] = {};
  uint32_t heardSecsAgo = 0;
  float snr = 0;
};
// [REQ_NEIGHBOURS, version 0, count, offset (2), order (2: strongest first), prefix length, 4 random bytes]
size_t buildNeighboursRequest(uint8_t count, uint16_t offset, uint32_t random, uint8_t* out, size_t cap);
// Returns the entries read (up to max); `total` = how many the repeater knows. -1: not a neighbours answer.
int parseNeighbours(const uint8_t* d, size_t len, Neighbour* out, int max, int* total);

// "3 d 04 h", "5 h 12 min", "42 min", "17 s"
void formatDuration(uint32_t secs, char* out, size_t n);

// The session with one repeater: login, then one request at a time
class Session {
public:
  enum class State : uint8_t { Idle, LoggingIn, Ready, Failed };
  enum class Ask : uint8_t { None, Status, Neighbours, Command };
  static constexpr int MAX_NEIGHBOURS = 24;

  void begin(const uint8_t* key6, uint32_t nowMs, uint32_t estTimeoutMs);   // a login was sent
  bool onLogin(const uint8_t* key6, const uint8_t* d, size_t len, uint32_t nowMs);   // true: ours
  void asked(Ask what, uint32_t tag, uint32_t nowMs, uint32_t estTimeoutMs);         // a request was sent
  bool onResponse(const uint8_t* key6, uint32_t tag, const uint8_t* d, size_t len, uint32_t nowMs);
  bool onText(const uint8_t* key6, const char* text, uint32_t nowMs);               // a CLI answer
  bool tick(uint32_t nowMs);   // true: what was pending just timed out
  void end() { _state = State::Idle; _ask = Ask::None; }

  State state() const { return _state; }
  Ask pending() const { return _ask; }
  bool timedOut() const { return _timedOut; }   // the last login or request got no answer
  bool admin() const { return _login.admin; }
  const uint8_t* key() const { return _key; }
  bool hasStatus() const { return _hasStatus; }
  const Status& status() const { return _status; }
  int neighbourCount() const { return _nCount; }
  int neighbourTotal() const { return _nTotal; }
  const Neighbour& neighbour(int i) const { return _n[i]; }
  const char* lastReply() const { return _reply; }
  uint32_t lastAnswerMs() const { return _answeredAt; }

  static uint32_t timeoutFor(uint32_t est);   // estimate + margin, 6 to 60 s

private:
  bool mine(const uint8_t* key6) const;
  State _state = State::Idle;
  Ask _ask = Ask::None;
  bool _timedOut = false;
  uint8_t _key[6] = {};
  uint32_t _tag = 0, _since = 0, _timeout = 0, _answeredAt = 0;
  Login _login;
  Status _status;
  bool _hasStatus = false;
  Neighbour _n[MAX_NEIGHBOURS];
  int _nCount = 0, _nTotal = 0;
  char _reply[80] = {};
};

}  // namespace repadmin
