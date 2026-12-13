#pragma once
// Trace route (MESSAGING-5, batch B2), as the phone app's "trace path": a MeshCore TRACE packet goes through the
// repeaters of a contact's route and back to us; each repeater appends the SNR at which it heard the previous one.
// Only repeaters relay a trace, so the contact itself is not in it: the trace measures every link up to its last
// repeater, both ways. Portable: the path out and back, the reading of the answer, the trace in flight.
#include <stddef.h>
#include <stdint.h>
#include "PathView.h"

namespace traceroute {

constexpr int MAX_LINKS = 24;

// The size code of the trace's IDs (flags bits 0-1: IDs of 1 << code bytes). A trace has no 3-byte IDs: with the
// 3-byte path option, 2 bytes of each ID are used (still a match on each repeater's key).
uint8_t sizeCode(int pathHashBytes);
inline int idBytes(uint8_t code) { return 1 << (code & 3); }

// The IDs to give MeshCore's sendDirect for a route r1..rn: r1..rn then rn-1..r1, cut to the trace's ID size.
// Returns the byte count; 0 when the route has no repeater (a direct neighbour), is not readable, or does not fit.
size_t buildPath(const PathView& route, uint8_t code, uint8_t* out, size_t cap);

struct Link {
  uint8_t from[4] = {};    // ID (first bytes of the key); fromSelf: us
  uint8_t to[4] = {};
  bool fromSelf = false, toSelf = false;
  float snr = 0;           // dB, measured by the receiver of this link
};

struct Result {
  int count = 0;
  int idBytes = 1;
  Link link[MAX_LINKS];
  float worstSnr() const;
  int worstLink() const;   // index of the weakest link, -1 if none
};

// MeshCore's onTraceRecv: `snrs` (path_len entries of SNR x 4), `hashes` (hashLen bytes, the IDs sent), the SNR of the
// last link (to us). False when the shape does not match a trace of ours (it may be someone else's).
bool parse(const uint8_t* snrs, int snrCount, const uint8_t* hashes, int hashLen, uint8_t flags, float lastSnr,
           Result& out);

// The trace in flight, matched by its tag
class Request {
public:
  enum class State : uint8_t { Idle, Waiting, Answered, NoAnswer };
  void start(const uint8_t* keyPrefix6, uint32_t tag, uint32_t nowMs, uint32_t estTimeoutMs);
  bool onTrace(uint32_t tag, const Result& r, uint32_t nowMs);   // true: it was ours
  bool tick(uint32_t nowMs);                                     // true: just gave up
  State state() const { return _state; }
  uint32_t tag() const { return _tag; }
  const uint8_t* key() const { return _key; }                    // 6 bytes of the contact's key
  uint32_t elapsedMs(uint32_t nowMs) const { return (_state == State::Answered ? _answeredAt : nowMs) - _askedAt; }
  uint32_t timeoutMs() const { return _timeout; }
  const Result& result() const { return _result; }
  static uint32_t timeoutFor(uint32_t estTimeoutMs);             // estimate + margin, 5 to 60 s

private:
  State _state = State::Idle;
  uint8_t _key[6] = {};
  uint32_t _tag = 0, _askedAt = 0, _answeredAt = 0, _timeout = 0;
  Result _result;
};

// Words for a link's SNR: "good" (>= 5 dB), "fair" (>= -5), "weak" (>= -10), "at the limit"
const char* quality(float snr);

}  // namespace traceroute
