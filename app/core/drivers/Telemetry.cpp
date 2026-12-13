#include "Telemetry.h"
#include "../I18n.h"
#include "BatteryEstimator.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace telemetry {

const char* modeName(uint8_t mode) {
  switch (mode) {
    case FAVOURITES: return tr("favourites", "favoris");
    case EVERYONE: return tr("everyone", "tous");
    default: return tr("nobody", "personne");
  }
}

uint8_t permissions(uint8_t mode, bool favourite, bool shareLocation, uint8_t inverseMask) {
  uint8_t p = 0;
  if (mode == EVERYONE || (mode == FAVOURITES && favourite)) p = PERM_BASE;
  if (p && shareLocation) p |= PERM_LOCATION;
  p &= (uint8_t)~inverseMask;
  if (!(p & PERM_BASE)) p = 0;   // the battery is the key to the rest, as in MeshCore
  return p;
}

int typeSize(uint8_t type) {
  switch (type) {
    case DIGITAL_INPUT: case DIGITAL_OUTPUT: case PRESENCE: case HUMIDITY: case PERCENTAGE: case SWITCH: return 1;
    case ANALOG_INPUT: case ANALOG_OUTPUT: case LUMINOSITY: case TEMPERATURE: case PRESSURE: case VOLTAGE:
    case CURRENT: case ALTITUDE: case CONCENTRATION: case POWER: case DIRECTION: return 2;
    case COLOUR: return 3;
    case GENERIC: case FREQUENCY: case DISTANCE: case ENERGY: case UNIXTIME: return 4;
    case ACCELEROMETER: case GYROMETER: return 6;
    case GPS: return 9;
    default: return -1;
  }
}

// ------------------------------------------------------------------------------------------------ writer

bool LppWriter::room(size_t n) {
  if (_len + n > _cap) { _ok = false; return false; }
  return true;
}

void LppWriter::put(uint32_t v, int bytes) {
  for (int i = bytes - 1; i >= 0; i--) _buf[_len++] = (uint8_t)(v >> (8 * i));
}

static int32_t roundTo(double v) { return (int32_t)(v < 0 ? v - 0.5 : v + 0.5); }

void LppWriter::addVoltage(uint8_t ch, float volts) {
  if (!room(4)) return;
  double v = volts < 0 ? 0 : volts > 655.35 ? 655.35 : volts;
  _buf[_len++] = ch;
  _buf[_len++] = VOLTAGE;
  put((uint32_t)roundTo(v * 100), 2);
}

void LppWriter::addTemperature(uint8_t ch, float celsius) {
  if (!room(4)) return;
  double c = celsius < -3276.8 ? -3276.8 : celsius > 3276.7 ? 3276.7 : celsius;
  _buf[_len++] = ch;
  _buf[_len++] = TEMPERATURE;
  put((uint32_t)(int32_t)roundTo(c * 10), 2);
}

void LppWriter::addGps(uint8_t ch, double lat, double lon, float altM) {
  if (!room(11)) return;
  _buf[_len++] = ch;
  _buf[_len++] = GPS;
  put((uint32_t)roundTo(lat * 10000), 3);
  put((uint32_t)roundTo(lon * 10000), 3);
  double a = altM < -83886.08 ? -83886.08 : altM > 83886.07 ? 83886.07 : altM;
  put((uint32_t)roundTo(a * 100), 3);
}

// ------------------------------------------------------------------------------------------------ decoder

static uint32_t getU(const uint8_t* p, int bytes) {
  uint32_t v = 0;
  for (int i = 0; i < bytes; i++) v = (v << 8) | p[i];
  return v;
}

static int32_t getS(const uint8_t* p, int bytes) {
  uint32_t v = getU(p, bytes);
  const uint32_t sign = 1u << (8 * bytes - 1);
  if (bytes < 4 && (v & sign)) v |= ~((sign << 1) - 1);   // sign extension
  return (int32_t)v;
}

int decode(const uint8_t* d, size_t len, Reading* out, int max) {
  if (!d || !out) return 0;
  int n = 0;
  size_t i = 0;
  while (i + 2 <= len && n < max) {
    const uint8_t ch = d[i], type = d[i + 1];
    if (ch == 0) break;   // the encryption pads the answer with zeros to 16 bytes; MeshCore channels start at 1
    const int size = typeSize(type);
    if (size < 0 || i + 2 + (size_t)size > len) break;
    const uint8_t* p = d + i + 2;
    Reading& r = out[n];
    r = Reading();
    r.channel = ch;
    r.type = type;
    r.count = 1;
    switch (type) {
      case ANALOG_INPUT: case ANALOG_OUTPUT: r.v[0] = getS(p, 2) / 100.0; break;
      case TEMPERATURE: r.v[0] = getS(p, 2) / 10.0; break;
      case HUMIDITY: r.v[0] = p[0] / 2.0; break;
      case PRESSURE: r.v[0] = getU(p, 2) / 10.0; break;
      case VOLTAGE: r.v[0] = getU(p, 2) / 100.0; break;
      case CURRENT: r.v[0] = getU(p, 2) / 1000.0; break;
      case ALTITUDE: r.v[0] = getS(p, 2); break;
      case DISTANCE: case ENERGY: r.v[0] = getU(p, 4) / 1000.0; break;
      case ACCELEROMETER:
        r.count = 3;
        for (int k = 0; k < 3; k++) r.v[k] = getS(p + 2 * k, 2) / 1000.0;
        break;
      case GYROMETER:
        r.count = 3;
        for (int k = 0; k < 3; k++) r.v[k] = getS(p + 2 * k, 2) / 100.0;
        break;
      case COLOUR:
        r.count = 3;
        for (int k = 0; k < 3; k++) r.v[k] = p[k];
        break;
      case GPS:
        r.count = 3;
        r.v[0] = getS(p, 3) / 10000.0;
        r.v[1] = getS(p + 3, 3) / 10000.0;
        r.v[2] = getS(p + 6, 3) / 100.0;
        break;
      default: r.v[0] = getU(p, size); break;   // counts, lux, %, W, Hz, ppm, degrees, unix time, switches
    }
    n++;
    i += 2 + (size_t)size;
  }
  return n;
}

// A single Li-ion cell, at rest: rough enough for "about half" (the curve of the battery estimate, POWER-4)
static int cellPercent(double v) { return BatteryEstimator::percentFromMv((int)(v * 1000 + 0.5)); }

void describe(const Reading& r, char* label, size_t ln, char* value, size_t vn) {
  const char* l = nullptr;
  switch (r.type) {
    case VOLTAGE: {
      l = r.channel == CHANNEL_SELF ? tr("Battery", "Batterie") : tr("Voltage", "Tension");
      const int pc = r.channel == CHANNEL_SELF ? cellPercent(r.v[0]) : -1;
      if (pc >= 0) snprintf(value, vn, "%.2f V (~%d %%)", r.v[0], pc);
      else snprintf(value, vn, "%.2f V", r.v[0]);
      break;
    }
    case TEMPERATURE:
      l = r.channel == CHANNEL_SELF ? tr("Chip temp.", "Temp. puce") : tr("Temperature", "Température");
      snprintf(value, vn, "%.1f \xC2\xB0" "C", r.v[0]);
      break;
    case HUMIDITY: l = tr("Humidity", "Humidité"); snprintf(value, vn, "%.1f %%", r.v[0]); break;
    case PRESSURE: l = tr("Pressure", "Pression"); snprintf(value, vn, "%.1f hPa", r.v[0]); break;
    case CURRENT: l = tr("Current", "Courant"); snprintf(value, vn, "%.3f A", r.v[0]); break;
    case POWER: l = tr("Power", "Puissance"); snprintf(value, vn, "%.0f W", r.v[0]); break;
    case LUMINOSITY: l = tr("Light", "Lumière"); snprintf(value, vn, "%.0f lux", r.v[0]); break;
    case ALTITUDE: l = "Altitude"; snprintf(value, vn, "%.0f m", r.v[0]); break;
    case PERCENTAGE: l = tr("Level", "Niveau"); snprintf(value, vn, "%.0f %%", r.v[0]); break;
    case DISTANCE: l = "Distance"; snprintf(value, vn, "%.3f m", r.v[0]); break;
    case ENERGY: l = tr("Energy", "Énergie"); snprintf(value, vn, "%.3f kWh", r.v[0]); break;
    case FREQUENCY: l = tr("Frequency", "Fréquence"); snprintf(value, vn, "%.0f Hz", r.v[0]); break;
    case CONCENTRATION: l = "Concentration"; snprintf(value, vn, "%.0f ppm", r.v[0]); break;
    case DIRECTION: l = "Direction"; snprintf(value, vn, "%.0f\xC2\xB0", r.v[0]); break;
    case GPS:
      l = "Position";
      snprintf(value, vn, "%.4f, %.4f", r.v[0], r.v[1]);
      break;
    case PRESENCE: l = tr("Presence", "Présence"); snprintf(value, vn, "%s", r.v[0] ? tr("yes", "oui") : tr("no", "non")); break;
    case SWITCH: case DIGITAL_INPUT: case DIGITAL_OUTPUT:
      l = tr("Switch", "Contact");
      snprintf(value, vn, "%s", r.v[0] ? tr("on", "fermé") : tr("off", "ouvert"));
      break;
    case ANALOG_INPUT: case ANALOG_OUTPUT: l = tr("Analog", "Analogique"); snprintf(value, vn, "%.2f", r.v[0]); break;
    case ACCELEROMETER:
      l = tr("Accel.", "Accél.");
      snprintf(value, vn, "%.2f %.2f %.2f g", r.v[0], r.v[1], r.v[2]);
      break;
    case GYROMETER:
      l = tr("Rotation", "Rotation");
      snprintf(value, vn, "%.0f %.0f %.0f \xC2\xB0/s", r.v[0], r.v[1], r.v[2]);
      break;
    case COLOUR: l = tr("Colour", "Couleur"); snprintf(value, vn, "#%02X%02X%02X", (int)r.v[0], (int)r.v[1], (int)r.v[2]); break;
    case UNIXTIME: l = tr("Clock", "Horloge"); snprintf(value, vn, "%.0f", r.v[0]); break;
    default: l = tr("Sensor", "Capteur"); snprintf(value, vn, "%.0f", r.v[0]); break;
  }
  if (r.channel != CHANNEL_SELF && r.channel) snprintf(label, ln, "%s %u", l, (unsigned)r.channel);
  else snprintf(label, ln, "%s", l);
}

size_t buildReply(uint8_t perms, uint16_t batteryMv, float mcuTempC, bool hasPos, double lat, double lon,
                  float altM, uint8_t* out, size_t cap) {
  if (!(perms & PERM_BASE) || !out) return 0;
  LppWriter w(out, cap);
  w.addVoltage(CHANNEL_SELF, batteryMv / 1000.0f);
  if (!isnan(mcuTempC)) w.addTemperature(CHANNEL_SELF, mcuTempC);
  if ((perms & PERM_LOCATION) && hasPos) w.addGps(CHANNEL_SELF, lat, lon, altM);
  return w.size();
}

size_t answerRequest(const uint8_t* data, size_t len, uint32_t senderTimestamp, uint8_t mode, bool favourite,
                     bool shareLocation, const Self& self, uint8_t* reply, size_t cap, uint8_t* granted) {
  if (granted) *granted = 0;
  if (!data || len < 1 || data[0] != REQ_TYPE || !reply || cap < 4) return 0;
  const uint8_t perms = permissions(mode, favourite, shareLocation, len > 1 ? data[1] : 0);
  if (granted) *granted = perms;
  if (!perms) return 0;
  memcpy(reply, &senderTimestamp, 4);   // the asker's tag, reflected (little-endian, as MeshCore's memcpy)
  return 4 + buildReply(perms, self.batteryMv, self.mcuTempC, self.hasPos, self.lat, self.lon, self.altM, reply + 4,
                        cap - 4);
}

// ------------------------------------------------------------------------------------------------ request

uint32_t Request::timeoutFor(uint32_t est) {
  uint32_t t = est + est / 4 + 2000;
  if (t < 8000) t = 8000;
  if (t > 60000) t = 60000;
  return t;
}

void Request::start(const ConvKey& key, uint32_t tag, uint32_t nowMs, uint32_t estTimeoutMs) {
  _state = State::Waiting;
  _key = key;
  _tag = tag;
  _askedAt = nowMs;
  _answeredAt = 0;
  _timeout = timeoutFor(estTimeoutMs);
  _len = 0;
}

bool Request::onResponse(uint32_t tag, const uint8_t* lpp, size_t len, uint32_t nowMs, float rxSnr) {
  // A late answer still counts: the contact did answer, the radio was just slow
  if ((_state != State::Waiting && _state != State::NoAnswer) || tag != _tag) return false;
  _state = State::Answered;
  _answeredAt = nowMs;
  _rxSnr = rxSnr;
  _len = lpp ? (len > MAX_DATA ? MAX_DATA : len) : 0;
  if (_len) memcpy(_data, lpp, _len);
  return true;
}

bool Request::tick(uint32_t nowMs) {
  if (_state != State::Waiting || nowMs - _askedAt < _timeout) return false;
  _state = State::NoAnswer;
  return true;
}

}  // namespace telemetry
