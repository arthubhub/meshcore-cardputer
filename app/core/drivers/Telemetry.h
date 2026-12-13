#pragma once
// Telemetry, as the MeshCore phone app does it (batch B1): a contact asks, we answer with Cayenne LPP readings
// (battery voltage, MCU temperature, our position only when we share it); we can ask a contact the same way.
// Portable: the encoder, the decoder (other nodes send any Cayenne type), the permission rule and the tracker of the
// request in flight. MeshCore's companion uses the same request (REQ_TYPE_GET_TELEMETRY_DATA = 0x03) and answer
// (4 bytes of tag, then the LPP bytes).
#include <stddef.h>
#include <stdint.h>
#include "../MessageStore.h"   // ConvKey

namespace telemetry {

constexpr uint8_t REQ_TYPE = 0x03;          // REQ_TYPE_GET_TELEMETRY_DATA
constexpr uint8_t PERM_BASE = 0x01;         // battery (MeshCore TELEM_PERM_BASE): nothing is sent without it
constexpr uint8_t PERM_LOCATION = 0x02;
constexpr uint8_t PERM_ENVIRONMENT = 0x04;
constexpr uint8_t CHANNEL_SELF = 1;         // TELEM_CHANNEL_SELF

// Who gets an answer (UiSettings::telemetry). Off by default, as in the companion.
enum Mode : uint8_t { NOBODY = 0, FAVOURITES = 1, EVERYONE = 2, MODES = 3 };
const char* modeName(uint8_t mode);

// What a request may receive. `inverseMask` is the request's first reserved byte: bits the asker does not want.
// The position goes only to someone who already gets the battery, and only while "Share location" is on.
uint8_t permissions(uint8_t mode, bool favourite, bool shareLocation, uint8_t inverseMask);

// Cayenne LPP types used by MeshCore (and their sizes in bytes)
enum Type : uint8_t {
  DIGITAL_INPUT = 0, DIGITAL_OUTPUT = 1, ANALOG_INPUT = 2, ANALOG_OUTPUT = 3, GENERIC = 100, LUMINOSITY = 101,
  PRESENCE = 102, TEMPERATURE = 103, HUMIDITY = 104, ACCELEROMETER = 113, PRESSURE = 115, VOLTAGE = 116,
  CURRENT = 117, FREQUENCY = 118, PERCENTAGE = 120, ALTITUDE = 121, CONCENTRATION = 125, POWER = 128,
  DISTANCE = 130, ENERGY = 131, DIRECTION = 132, UNIXTIME = 133, GYROMETER = 134, COLOUR = 135, GPS = 136,
  SWITCH = 142,
};
int typeSize(uint8_t type);   // -1: unknown type (the rest of the frame cannot be read)

// Writes readings; a reading that does not fit is dropped and ok() turns false.
class LppWriter {
public:
  LppWriter(uint8_t* buf, size_t cap) : _buf(buf), _cap(cap) {}
  void addVoltage(uint8_t ch, float volts);
  void addTemperature(uint8_t ch, float celsius);
  void addGps(uint8_t ch, double lat, double lon, float altM);
  size_t size() const { return _len; }
  bool ok() const { return _ok; }

private:
  bool room(size_t n);
  void put(uint32_t v, int bytes);
  uint8_t* _buf;
  size_t _cap;
  size_t _len = 0;
  bool _ok = true;
};

struct Reading {
  uint8_t channel = 0;
  uint8_t type = 0;
  uint8_t count = 0;   // values used: 1, or 3 (GPS lat/lon/alt, accelerometer, gyrometer, colour)
  double v[3] = {};
};

// Reads up to `max` readings; stops at channel 0 (the zero padding of the encryption, found by the wire test), an
// unknown type or a truncated reading. Returns the number read.
int decode(const uint8_t* data, size_t len, Reading* out, int max);

// The reading for a person: label ("Battery", "Temperature"...) and value ("3.92 V (75 %)", "21.5 °C"...).
void describe(const Reading& r, char* label, size_t labelLen, char* value, size_t valueLen);

// Our answer: battery voltage, MCU temperature (NaN: none), position when `perms` allows it.
size_t buildReply(uint8_t perms, uint16_t batteryMv, float mcuTempC, bool hasPos, double lat, double lon,
                  float altM, uint8_t* out, size_t cap);

// What we can tell about ourselves
struct Self {
  uint16_t batteryMv = 0;
  float mcuTempC = 0;        // NaN: no sensor
  bool hasPos = false;       // a fix, already blurred as our adverts are (SECURITY-8)
  double lat = 0, lon = 0;
  float altM = 0;
};

// The whole answer to a request received (MeshCore's onContactRequest): 0 when it is not a telemetry request or the
// asker may not have it; else the reply length: the asker's tag (senderTimestamp), then the LPP readings.
// `granted` (optional) receives the permissions applied.
size_t answerRequest(const uint8_t* data, size_t len, uint32_t senderTimestamp, uint8_t mode, bool favourite,
                     bool shareLocation, const Self& self, uint8_t* reply, size_t cap, uint8_t* granted = nullptr);

// The one request in flight (the app also keeps one). The answer is matched by its tag.
class Request {
public:
  enum class State : uint8_t { Idle, Waiting, Answered, NoAnswer };
  static constexpr size_t MAX_DATA = 160;

  void start(const ConvKey& key, uint32_t tag, uint32_t nowMs, uint32_t estTimeoutMs);
  // true: it was ours. rxSnr: how we heard the answer (the range test, RADIO-3), NaN when unknown
  bool onResponse(uint32_t tag, const uint8_t* lpp, size_t len, uint32_t nowMs, float rxSnr = 0.0f / 0.0f);
  float rxSnr() const { return _rxSnr; }
  bool tick(uint32_t nowMs);                                                    // true: just gave up
  void clear() { _state = State::Idle; _len = 0; }

  State state() const { return _state; }
  const ConvKey& key() const { return _key; }
  uint32_t tag() const { return _tag; }
  uint32_t elapsedMs(uint32_t nowMs) const { return (_state == State::Answered ? _answeredAt : nowMs) - _askedAt; }
  uint32_t timeoutMs() const { return _timeout; }
  const uint8_t* data() const { return _data; }
  size_t size() const { return _len; }

  static uint32_t timeoutFor(uint32_t estTimeoutMs);   // MeshCore's estimate + margin, 8 to 60 s

private:
  State _state = State::Idle;
  ConvKey _key;
  uint32_t _tag = 0;
  uint32_t _askedAt = 0, _answeredAt = 0, _timeout = 0;
  uint8_t _data[MAX_DATA] = {};
  size_t _len = 0;
  float _rxSnr = 0;
};

}  // namespace telemetry
