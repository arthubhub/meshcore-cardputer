#include "MotionDetector.h"
#include <math.h>

void MotionDetector::reset() { *this = MotionDetector(); }

MotionDetector::Event MotionDetector::feed(uint32_t now, float x, float y, float z) {
  if (!isfinite(x) || !isfinite(y) || !isfinite(z) || fabsf(x) > 16 || fabsf(y) > 16 || fabsf(z) > 16) return Event::None;
  const float mag = sqrtf(x * x + y * y + z * z);
  const float jolt = fabsf(mag - 1.0f);
  // A smoothed reading for the orientation (a step or a bump does not turn the device over)
  if (!_primed) { _lx = x; _ly = y; _lz = z; _primed = true; }
  _lx += 0.3f * (x - _lx);
  _ly += 0.3f * (y - _ly);
  _lz += 0.3f * (z - _lz);
  const bool quiet = jolt < 0.08f;

  // Shake: separate jolts (rising edges) within the window
  const bool jolting = jolt > SHAKE_G;
  if (jolting && !_wasJolting) {
    if (_nj == SHAKE_JOLTS) {
      for (int i = 1; i < SHAKE_JOLTS; i++) _jolts[i - 1] = _jolts[i];
      _nj--;
    }
    _jolts[_nj++] = now;
    if (_nj == SHAKE_JOLTS && now - _jolts[0] <= SHAKE_WINDOW_MS && now - _lastEventMs > 1500) {
      _nj = 0;
      _wasJolting = jolting;
      _lastEventMs = now;
      _armed = false;
      return Event::Shake;
    }
  }
  _wasJolting = jolting;

  // Face down / up: the screen side towards the ground (z about -1 g), held still
  if (_lz < -0.8f && quiet) {
    if (!_downSince) _downSince = now;
    if (!_faceDown && now - _downSince >= STILL_MS) {
      _faceDown = true;
      _upSince = 0;
      _lastEventMs = now;
      return Event::FaceDown;
    }
  } else {
    _downSince = 0;
  }
  if (_faceDown && _lz > 0.3f) {
    if (!_upSince) _upSince = now;
    if (now - _upSince >= 300) {
      _faceDown = false;
      _lastEventMs = now;
      _armed = false;
      return Event::FaceUp;
    }
  } else if (_faceDown) {
    _upSince = 0;
  }

  // Lift: the orientation was steady (a pure rotation keeps |a| at 1 g, so steadiness is about the direction, not
  // the size), about flat, for STILL_MS; then z falls from that rest by LIFT_TILT: picked up towards the eyes
  _sz += 0.1f * (_lz - _sz);
  const bool stable = fabsf(_lz - _sz) < 0.03f && jolt < 0.15f;
  if (stable) {
    if (!_stableSince) _stableSince = now;
    _unstableSince = 0;
    if (!_armed && now - _stableSince >= STILL_MS && _lz > 0.75f && !_faceDown) {
      _armed = true;
      _restZ = _lz;
    }
    if (_armed && _lz > 0.75f) _restZ += 0.1f * (_lz - _restZ);   // it may settle a little
  } else {
    _stableSince = 0;
    if (!_unstableSince) _unstableSince = now;
    if (_armed && now - _unstableSince > 3000) _armed = false;   // moved about without a lift: wait for rest again
  }
  if (_armed && _restZ - _lz > LIFT_TILT && _lz > -0.2f && now - _lastEventMs > 1500) {
    _armed = false;
    _lastEventMs = now;
    return Event::Lift;
  }
  return Event::None;
}
