#pragma once
// Motion from the accelerometer (HARDWARE-1, batch E3): pick it up or shake it to wake the screen, lay it face down to
// keep it quiet. Portable: fed with samples in g (x, y, z, ~20 per second), it says what just happened. The device
// reads the BMI270 through M5Unified (variant glue); the simulator and the tests feed made-up traces.
#include <stdint.h>

class MotionDetector {
public:
  enum class Event : uint8_t { None, Shake, Lift, FaceDown, FaceUp };
  // nowMs: when the sample was taken. Returns at most one event per sample.
  Event feed(uint32_t nowMs, float x, float y, float z);
  bool faceDown() const { return _faceDown; }
  void reset();

  // Tuning (in g and ms)
  static constexpr float SHAKE_G = 0.8f;          // |a| - 1 g beyond this is a jolt
  static constexpr int SHAKE_JOLTS = 3;           // jolts within SHAKE_WINDOW_MS
  static constexpr uint32_t SHAKE_WINDOW_MS = 1200;
  static constexpr uint32_t STILL_MS = 2000;      // lying still that long before a lift counts, or face down holds
  static constexpr float LIFT_TILT = 0.35f;       // z falls from flat by this much (picked up towards the eyes)

private:
  uint32_t _jolts[SHAKE_JOLTS] = {};
  int _nj = 0;
  bool _wasJolting = false;
  uint32_t _stableSince = 0;   // the orientation stopped changing
  bool _armed = false;         // it lay still long enough: a lift now counts
  uint32_t _unstableSince = 0;
  float _restZ = 0, _sz = 1;   // the z at rest; a slow average of z
  bool _faceDown = false;
  uint32_t _downSince = 0;
  uint32_t _upSince = 0;
  float _lx = 0, _ly = 0, _lz = 1;
  bool _primed = false;
  uint32_t _lastEventMs = 0;
};
