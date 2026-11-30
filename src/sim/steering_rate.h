#pragma once
// What the steering response (steering.h, 0x210F08) hands on to, by the car's mode (the word at +0xE20): the two entries of 0x20FFA8 it
// jumps into, 0x210860 for mode 0 and 0x210958 for mode 1. Both move the car's angle rate (+0x390) and target rate (+0x394) toward what
// the steering value (+0xD70) asks and keep the mode's latch (+0xE40) and the mode itself. The roles are assumed from the arithmetic. Pure
// functions of values; the guest offsets are in tests/v1/thunks/thunk_20ffa8.cpp and docs/behaviour/fields-car.md.
#include <cstdint>
#include <optional>

#include "core/angle.h"

namespace kamata::sim {

// Mode 0 (0x210860). The angle rate follows the steering value by the angle between them over the handling record's time constant (a
// whole step when the time step reaches it); the target rate decays by the time step over a constant. The latch: cleared while the large
// flag (+0xD94) is not set; with the flag set, a mode 0 car whose latch is clear and whose speed is over a limit passes to mode 1;
// a car against the course edge sets the latch.
struct RateFollowInputs {
  bool touching;             // the halfword at +0x3D8: a wheel of the first two touches the ground
  float steering;            // +0xD70
  float angleRate;           // +0x390
  float targetRate;          // +0x394
  float step;                // the time step (gp - 0x590C)
  float timeConstant;        // the handling record's +0x10
  float targetDivisor;       // gp - 0x7AF8
  std::uint32_t largeFlag;   // +0xD94
  std::uint32_t mode, latch; // +0xE20 and +0xE40
  float speed;               // +0xCA8
  float switchSpeed;         // gp - 0x7AF4
  bool againstEdge;          // the halfword at +0x1E6
};

// The products are the intermediate values the original forms (`angleProduct` is 0 when it forms none): one below the smallest normal float is flushed to
// zero by the processor (behaviour/arithmetic.md 3.6) and kept by plain float, which the tests count (tests/v1/denormal_count.h).
struct RateFollowOutputs {
  float angleRate, targetRate;
  std::uint32_t mode, latch;
  float angleProduct, targetProduct;
};

inline RateFollowOutputs followRates(const RateFollowInputs& in) {
  RateFollowOutputs out{in.angleRate, in.targetRate, in.mode, in.latch, 0.0f, 0.0f};
  if (in.touching) {
    const float difference = core::angleDifference(in.steering, in.angleRate);
    if (in.step < in.timeConstant) {
      out.angleProduct = difference * in.step;
      out.angleRate = in.angleRate + out.angleProduct / in.timeConstant;
    } else {
      out.angleRate = in.angleRate + difference;
    }
  }
  out.targetProduct = in.targetRate * in.step;
  out.targetRate = out.targetProduct / in.targetDivisor;
  if (in.largeFlag == 0) out.latch = 0;
  else if (in.latch == 0 && in.switchSpeed < in.speed) out.mode = 1;
  if (in.againstEdge) out.latch = 1;
  return out;
}

// Mode 1 (0x210958), in the stages the original runs it in: the angle rate is moved by the steering value and the lateral value
// (pullAngleRate), by the car's load (loadAngleRate) and cut to a fixed size when it is large (snapAngleRate); then, with the aim of the
// car at the course's node (0x211060, between the stages: it reads the car), the target rate and a factor (the progress, +0xD00) are
// made from the angle between the aim and the tracked angle (+0x3D4) (aimedRates); last, a settled car goes back to mode 0 (`settled`).

// The two scales of a pull: while the time step is under the time constant, the steering value times the step over the constant times
// `ramped`; otherwise the steering value times `direct`.
struct PullScales {
  float ramped, direct;
};

struct AnglePull {
  float lateral;              // +0xD90
  float steering;             // +0xD70
  float step, timeConstant;
  float steeringResponse;     // the tuning record's (+0xE50) +0x108
  PullScales steeringRight;   // for a negative lateral value and a positive steering value (gp - 0x7AF0, -0x7AEC)
  PullScales steeringLeft;    // for a positive or zero lateral value and a negative steering value (gp - 0x7AE8, -0x7AE4)
};

// The angle rate after the pull; only a car with a wheel on the ground (the halfword at +0x3D8) is pulled.
inline float pullAngleRate(float angleRate, const AnglePull& in) {
  const auto pulled = [&](const PullScales& scales) {
    const float pull = in.step < in.timeConstant ? ((in.steering * in.step) / in.timeConstant) * scales.ramped : in.steering * scales.direct;
    return angleRate + pull;
  };
  if (in.lateral < 0.0f && 0.0f < in.steering) return pulled(in.steeringRight);
  if (!(in.lateral < 0.0f) && in.steering < 0.0f) return pulled(in.steeringLeft);
  return angleRate + ((in.steering * in.steeringResponse) * in.step) / in.timeConstant;
}

// The window of the lateral value in which the load acts: above minus `negative` and below `positive`.
struct LateralWindow {
  float negative, positive;
};

struct AngleLoad {
  float lateral;
  float step;
  float pushResponse;         // the tuning record's +0xC; when it is over zero the first window applies, else the second
  float load;                 // +0xD0C
  LateralWindow pushing, idle;  // gp - 0x7AE0, -0x7ADC and -0x7AD8, -0x7AD4
};

// The angle rate after the load, for a car with two wheels or more down: it gains the rate times the step, the response and the load when
// the lateral value is inside the window and has the sign that opposes the rate.
inline float loadAngleRate(float angleRate, const AngleLoad& in) {
  const float gain = ((angleRate * in.step) * in.pushResponse) * in.load;
  const LateralWindow& window = 0.0f < in.pushResponse ? in.pushing : in.idle;
  const bool inside = in.lateral < 0.0f ? -in.lateral < window.negative : in.lateral < window.positive;
  if (!inside) return angleRate;
  const bool opposes = angleRate < 0.0f ? 0.0f < in.lateral : in.lateral < 0.0f;
  return opposes ? angleRate + gain : angleRate;
}

// A rate beyond `step * limit` is cut to a fixed size of the step: `up` times it when positive, minus `down` times it when not.
struct SnapScales {
  float limit, up, down;
};

inline float snapAngleRate(float angleRate, float step, const SnapScales& scales) {
  const float limit = step * scales.limit;
  const bool beyond = angleRate < 0.0f ? limit < -angleRate : limit < angleRate;
  if (!beyond) return angleRate;
  return 0.0f < angleRate ? step * scales.up : -(step * scales.down);
}

struct AimedRates {
  float lateral;              // +0xD90
  float step;
  float tracked;              // +0x3D4
  float aim;                  // the aim at the node
  std::int32_t wheelsDown;    // +0xC44
  float pushResponse;         // the tuning record's (+0xE50) +0xC
  float blend, mix;           // its +0x100 and +0x104
  float ratio;                // +0xCA0
  float lateralCap, lateralScale, centre;  // gp - 0x7AC4, -0x7AC0, -0x7ABC
};

struct AimedRatesResult {
  float targetRate;
  std::optional<float> progress;  // +0xD00, written only when a wheel is down (the count at +0xC44 is not 0)
};

inline AimedRatesResult aimedRates(const AimedRates& in) {
  const float difference = core::angleDifference(in.aim, in.tracked);
  if (in.wheelsDown == 0) return {0.0f, std::nullopt};
  const float heading = (difference * in.step) * in.blend;
  if (0.0f < in.pushResponse) {
    float lateral = in.lateral < 0.0f ? -in.lateral : in.lateral;
    if (in.lateralCap < lateral) lateral = in.lateralCap;
    const float fraction = lateral / in.lateralScale;
    const float progress = (0.5f - fraction) + in.centre;
    return {heading * ((1.0f - in.mix) + fraction * in.mix), progress};
  }
  return {heading * ((1.0f - in.mix) + ((in.ratio + 1.0f) * 0.5f) * in.mix), 1.0f};
}

struct Settle {
  float angleRate, lateral, speed;
  float magnitude;            // +0xCC8
  float scale;                // gp - 0x7AB8
  float speedFloor;           // gp - 0x7AB4
  std::uint32_t largeFlag;    // +0xD94
};

// A car whose angle rate, lateral value or speed has settled (a rate under the magnitude's share, a lateral value under the magnitude,
// a speed under the floor) goes back to mode 0 and its progress factor to 1; none of it with the large flag set.
inline bool settled(const Settle& in) {
  if (in.largeFlag != 0) return false;
  const float share = in.magnitude * in.scale;
  const bool rate = in.angleRate < 0.0f ? -in.angleRate < share : in.angleRate < share;
  const bool lateral = in.lateral < 0.0f ? -in.lateral < in.magnitude : in.lateral < in.magnitude;
  return rate || lateral || in.speed < in.speedFloor;
}

}  // namespace kamata::sim
