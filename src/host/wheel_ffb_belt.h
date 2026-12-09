#pragma once
// The arcade wheel's belt drive, without the belt (RRV-arcade/FFB-ARCADE-MATCH-PLAN.md 3.2): the V257 drove a
// ~3.5 Nm servo through a belt, and the belt's compliance, friction and inertia are a large part of what the
// cabinet feels like. A direct-drive base is stiff and fast, so at arcade torque it feels harsh; this second-order
// stage gives the same torque a softer, slower, more loaded path to the rim. The friction terms use the hand
// wheel's own rate and are applied by the sender after this filter.
#include <algorithm>
#include <cmath>

#include "host/wheel_ffb.h"

namespace kamata::host {

// x'' + 2 zeta omega x' + omega^2 x = omega^2 target: a low-pass with a belt's natural frequency. Zeta 0.8 gives
// no audible resonance peak; a lower value would ring like a loose belt. The filter's DC gain is 1, so a steady
// torque is unchanged. `reset` is called when the wheel goes quiet, so a menu does not leave the belt loaded.
struct BeltFilter {
  float torque = 0.0f;     // Nm after the belt
  float velocity = 0.0f;   // Nm a second

  void reset() { torque = 0.0f; velocity = 0.0f; }

  float step(float targetNm, float dt, const FfbTuning& tuning) {
    if (!tuning.belt) return targetNm;
    constexpr float kTwoPi = 6.28318530717959f;
    const float omega = kTwoPi * std::clamp(tuning.beltResonanceHz, 5.0f, 100.0f);
    const float zeta = std::clamp(tuning.beltDampingRatio, 0.1f, 2.0f);
    const float step = std::clamp(dt, 0.0005f, 0.05f);
    // A stalled frame must not make the second-order stage unstable: substep so that omega * h stays small.
    const int substeps = std::max(1, static_cast<int>(std::ceil(step * omega / 0.2f)));
    const float h = step / static_cast<float>(substeps);
    for (int i = 0; i < substeps; ++i) {
      velocity += (omega * omega * (targetNm - torque) - 2.0f * zeta * omega * velocity) * h;
      torque += velocity * h;
    }
    // A stalled frame (or a wildly wrong tuning) must not leave a state that takes seconds to unwind.
    const float bound = 2.0f * std::max(std::fabs(targetNm), tuning.maxTorqueNm) + 1.0f;
    torque = std::clamp(torque, -bound, bound);
    velocity = std::clamp(velocity, -bound * 100.0f, bound * 100.0f);
    return torque;
  }
};

}  // namespace kamata::host
