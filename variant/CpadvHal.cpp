#include "CpadvHal.h"
#include <M5Unified.h>
#include "CpadvLog.h"

static constexpr uint32_t FREQ = 400000;

// Internal I2C of the Cardputer ADV: SDA 8 / SCL 9 on I2C port 1 (Wire stays on the Grove port, 2/1).
//
// Two things can leave this bus unusable at boot, and both make the keyboard (0x34), the Cap
// expander (0x43) and the codec (0x18) look absent:
//
// 1. The firmware that ran before held SDA low (a transfer cut by a reset, a launcher leaving the
//    slave mid-byte). No slave answers until the bus is clocked free: seen on hardware 2026-12-04,
//    right after replacing the launcher's firmware -- the first two boots reported no device at all.
// 2. M5Unified opens the bus only when M5GFX identifies the board as the ADV: for the plain
//    Cardputer its pin table has 255/255, so _setup_i2c() skips In_I2C.begin() and only calls
//    setPort(I2C_NUM_MAX). A boot where detection picked board 14 (also seen on hardware
//    2026-12-04) then has no port bound, and every transfer fails silently.
//
// recoverInternalI2c() runs before M5.begin() so detection itself sees a working bus, and
// ensureInternalBus() binds the port if M5Unified still left it closed.
static constexpr int CPADV_INTERNAL_SDA = 8;
static constexpr int CPADV_INTERNAL_SCL = 9;

void recoverInternalI2c() {
  pinMode(CPADV_INTERNAL_SDA, INPUT_PULLUP);
  pinMode(CPADV_INTERNAL_SCL, OUTPUT);
  digitalWrite(CPADV_INTERNAL_SCL, HIGH);
  delayMicroseconds(5);

  const bool held = digitalRead(CPADV_INTERNAL_SDA) == LOW;
  if (!held) {
    return;  // nothing to recover, leave the pins alone
  }

  int clocks = 0;
  while (digitalRead(CPADV_INTERNAL_SDA) == LOW && clocks < 9) {
    digitalWrite(CPADV_INTERNAL_SCL, LOW);
    delayMicroseconds(5);
    digitalWrite(CPADV_INTERNAL_SCL, HIGH);
    delayMicroseconds(5);
    clocks++;
  }
  // STOP: SDA low while SCL is high, then SDA high.
  pinMode(CPADV_INTERNAL_SDA, OUTPUT);
  digitalWrite(CPADV_INTERNAL_SDA, LOW);
  delayMicroseconds(5);
  digitalWrite(CPADV_INTERNAL_SCL, HIGH);
  delayMicroseconds(5);
  digitalWrite(CPADV_INTERNAL_SDA, HIGH);
  delayMicroseconds(5);
  pinMode(CPADV_INTERNAL_SDA, INPUT_PULLUP);

  const bool freed = digitalRead(CPADV_INTERNAL_SDA) == HIGH;
  CPLOG_W("I2C", "internal bus was held low: clocked %d time(s), SDA %s after the STOP", clocks,
          freed ? "released" : "STILL LOW");
}

static void ensureInternalBus() {
  static bool done = false;
  if (done) return;
  done = true;
  if (M5.In_I2C.getSDA() >= 0) return;  // already opened by M5Unified (board detected as ADV)
  M5.In_I2C.begin(I2C_NUM_1, CPADV_INTERNAL_SDA, CPADV_INTERNAL_SCL);
  CPLOG_W("I2C", "M5Unified left the internal bus closed (board %d): opened SDA %d / SCL %d on port 1",
          (int)M5.getBoard(), CPADV_INTERNAL_SDA, CPADV_INTERNAL_SCL);
}

bool M5InternalI2c::probe(uint8_t addr) { return M5.In_I2C.scanID(addr, FREQ); }

bool M5InternalI2c::readReg(uint8_t addr, uint8_t reg, uint8_t& value) {
  return M5.In_I2C.readRegister(addr, reg, &value, 1, FREQ);
}

bool M5InternalI2c::writeReg(uint8_t addr, uint8_t reg, uint8_t value) {
  return M5.In_I2C.writeRegister8(addr, reg, value, FREQ);
}

M5InternalI2c& internalI2c() {
  ensureInternalBus();
  static M5InternalI2c bus;
  return bus;
}
