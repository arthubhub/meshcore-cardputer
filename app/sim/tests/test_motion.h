// Motion from the accelerometer (HARDWARE-1, batch E3): made-up traces at 20 samples per second.
#include "../../core/drivers/MotionDetector.h"

namespace {
struct Trace {
  MotionDetector d;
  uint32_t t = 0;
  fuzz::Rng rng{0x1A0};
  float noise(float a) { return ((int)(rng.next() % 2001) - 1000) / 1000.0f * a; }
  // Feeds `ms` of samples at the given orientation (tilt of the screen from flat, in degrees), counts the events
  int run(uint32_t ms, float tiltDeg, float shake, MotionDetector::Event want, float jitter = 0.01f) {
    int n = 0;
    for (uint32_t k = 0; k < ms; k += 50, t += 50) {
      const float r = tiltDeg * 3.14159265f / 180;
      const float x = noise(jitter), y = sinf(r) + noise(jitter), z = cosf(r) + noise(jitter) + shake;
      if (d.feed(t, x, y, z) == want) n++;
    }
    return n;
  }
};
}  // namespace

TEST(motion_lift_to_wake) {
  using E = MotionDetector::Event;
  Trace tr;
  CHECK_EQ(tr.run(3000, 0, 0, E::Lift), 0);           // on the table
  int lifts = 0;
  for (int deg = 0; deg <= 50; deg += 5) lifts += tr.run(50, (float)deg, 0, E::Lift, 0.05f);   // picked up, 0.6 s
  lifts += tr.run(1000, 50, 0, E::Lift, 0.03f);
  CHECK_EQ(lifts, 1);
  // Put down, still, lifted again: again one
  for (int deg = 50; deg >= 0; deg -= 5) tr.run(50, (float)deg, 0, E::None, 0.03f);
  tr.run(3000, 0, 0, E::None);
  lifts = 0;
  for (int deg = 0; deg <= 60; deg += 6) lifts += tr.run(50, (float)deg, 0, E::Lift, 0.05f);
  lifts += tr.run(500, 60, 0, E::Lift, 0.03f);
  CHECK_EQ(lifts, 1);
  // Tilted a little on the table (a slope): not a lift
  Trace slope;
  slope.run(3000, 0, 0, E::None);
  CHECK_EQ(slope.run(3000, 12, 0, E::Lift), 0);
}

TEST(motion_shake_and_face_down) {
  using E = MotionDetector::Event;
  Trace tr;
  tr.run(1000, 0, 0, E::None);
  int shakes = 0;
  for (int k = 0; k < 3; k++) { shakes += tr.run(100, 0, 1.3f, E::Shake); shakes += tr.run(200, 0, 0, E::Shake); }
  CHECK_EQ(shakes, 1);
  // Two jolts only (a bump, a step): no shake
  Trace bump;
  bump.run(2000, 0, 0, E::None);
  int b = bump.run(100, 0, 1.3f, E::Shake) + bump.run(400, 0, 0, E::Shake) + bump.run(100, 0, 1.3f, E::Shake) +
          bump.run(2000, 0, 0, E::Shake);
  CHECK_EQ(b, 0);
  // Face down for 2 s: quiet; turned over: back
  Trace fd;
  fd.run(1000, 0, 0, E::None);
  CHECK_EQ(fd.run(1500, 180, 0, E::FaceDown), 0);
  CHECK_EQ(fd.run(1500, 180, 0, E::FaceDown), 1);
  CHECK(fd.d.faceDown());
  CHECK_EQ(fd.run(1000, 0, 0, E::FaceUp), 1);
  CHECK(!fd.d.faceDown());
}

TEST(motion_noise_and_garbage) {
  using E = MotionDetector::Event;
  // Carried around gently (orientation wandering, +-0.15 g): no shake, no face down
  Trace walk;
  int bad = 0;
  for (int k = 0; k < 600; k++) {
    const float tilt = 30 + 20 * sinf(k * 0.05f);
    const E e = walk.d.feed(walk.t += 50, walk.noise(0.15f), sinf(tilt / 57.3f) + walk.noise(0.15f), cosf(tilt / 57.3f) + walk.noise(0.15f));
    bad += e == E::Shake || e == E::FaceDown;
  }
  CHECK_EQ(bad, 0);
  // Impossible readings are ignored
  MotionDetector d;
  CHECK(d.feed(0, NAN, 0, 1) == E::None);
  CHECK(d.feed(50, 0, INFINITY, 1) == E::None);
  CHECK(d.feed(100, 0, 0, 1000) == E::None);
  fuzz::Rng rng(0xACC);
  for (int i = 0; i < 20000; i++) {
    const float x = (int)(rng.next() % 64001 - 32000) / 1000.0f, y = (int)(rng.next() % 64001 - 32000) / 1000.0f,
                z = (int)(rng.next() % 64001 - 32000) / 1000.0f;
    d.feed(rng.next() % 2 ? i * 50 : rng.next(), x, y, z);
  }
  CHECK(true);
}
