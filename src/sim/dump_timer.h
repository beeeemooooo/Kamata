#pragma once
// 0x209658: the dump timer of a car: a timer that charges while the clutch is held and dumps when it is let go, and while it runs
// down asks the body for particles (particle.h). Car state, unlike the particles themselves. Ported from the instruction order; the
// roles are assumed. Pure function of values; where the values live is in tests/v1/thunks/thunk_209658.cpp and
// docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

// 0x209658: a timer that charges to 2 while the clutch is held (above one half), and when the clutch falls below `releaseBelow`
// with the timer full it dumps: the timer goes negative by the class's value, and while it is negative (counting up by the time
// step) the body throws particles. `strength` is 255 less the dump's size, which is the class value above the release point
// doubled, times 127, clamped to 0..127.
struct DumpTimerInputs {
  float clutch;
  float timer;
  float timeStep;
  float releaseBelow;  // the game's constant
  float classValue;    // the class's row of the game's table
  bool particlesAllowed;  // the car throws particles at all
};

struct DumpTimerResult {
  float timer;
  std::int32_t strength;
  bool throwParticles;
};

inline DumpTimerResult stepDumpTimer(const DumpTimerInputs& in) {
  constexpr float kFull = 2.0f;
  constexpr float kHeld = 0.5f;
  constexpr float kStrengthScale = 127.0f;
  DumpTimerResult out{};
  float timer = in.timer;
  if (kHeld < in.clutch) {
    if (timer < 0.0f) timer = 0.0f;
    timer = timer + in.timeStep;
    if (kFull < timer) timer = kFull;
  }
  out.strength = 0;
  if (in.clutch < in.releaseBelow && kFull <= timer) {
    timer = -in.classValue;
    const float over = in.classValue - in.releaseBelow;
    std::int32_t size = core::softFloatToInt32((over + over) * kStrengthScale);
    if (!(size < 0x80)) size = 0x7F;
    if (size < 0) size = 0;
    out.strength = 0xFF - size;
  }
  if (timer < 0.0f) {
    out.throwParticles = in.particlesAllowed;
    timer = timer + in.timeStep;
  }
  out.timer = timer;
  return out;
}

}  // namespace kamata::sim
