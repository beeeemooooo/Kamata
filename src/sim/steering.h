#pragma once
// 0x210F08: the response of the steering value to the signed steering input of the pad (one byte, -128 to 127). The role is
// assumed from the arithmetic; the names say what each value does in it. A pure function of values; the stage that fills it from the
// car is stepCarSteeringResponse (steering_stage.h).
#include <cstdint>

#include "core/float_bits.h"

namespace kamata::sim {

namespace steering_detail {

// THE ONE DESIGNED FLUSH (ours, D144, behaviour/arithmetic.md 6.12): a denormal becomes a zero of the same sign. The original's unit flushes the denormal result of every float operation;
// Kamata computes plain float and keeps them (D28), and this is the one place where keeping one changes a decision: the product below, a denormal, reaches the sign test of
// `moveSteeringAngle` (`value < 0` chooses the sign of the target), which the flushed zero fails. One site, one comparison; no float state of the machine is modelled.
inline float flushedIfDenormal(float product) {
  const std::uint32_t bits = core::floatToBits(product);
  return (bits & core::kExponentMask) == 0 ? core::bitsToFloat(bits & core::kSignBit) : product;
}

}  // namespace steering_detail

// What the original reads from the car's data (steering_tuning.h sets it each tick; this function does not change it).
struct SteeringTuning {
  float negativeScale;  // the bound for a negative input is this times |input| / 127: the value is held at most at it
  float positiveScale;  // the same for a positive input: the value is held at least at it
  float negativeStep;   // added to the value each tick the input is negative
  float positiveStep;   // added each tick the input is positive
};

struct SteeringResult {
  float negativeLimit;  // the value is at most this after a negative input
  float positiveLimit;  // and at least this after a positive one
  float value;       // the steering value after this tick
  float normalised;  // |value / negativeLimit|, 0 when the limit is 0
};

// `dt` is the game's time step (a global); with no input the value is multiplied by dt * 12 per tick (a denormal product is flushed: `steering_detail::flushedIfDenormal`).
//
// `direct` (ours, not the original's): an absolute steering wheel's response. The original ramps the value toward its bound by a fixed step a
// tick and lets it decay when the input is centred, which smooths a d-pad or a stick but puts a lag and a curve between a wheel and the car.
// With `direct` the value is the bound itself (or zero at the centre): the same speed-dependent scale, linear in the input and with no ramp.
// Only the wheel's pad type asks for it (BoundTree::steering), so the pads the original was checked with are unchanged.
inline SteeringResult steeringResponse(const SteeringTuning& tuning, std::int8_t input, float dt, float value, bool direct = false) {
  float magnitude = static_cast<float>(input);
  if (magnitude < 0.0f) magnitude = -magnitude;
  SteeringResult out;
  out.negativeLimit = (tuning.negativeScale * magnitude) / 127.0f;
  out.positiveLimit = (tuning.positiveScale * magnitude) / 127.0f;
  if (direct) {
    value = input == 0 ? 0.0f : input < 0 ? out.negativeLimit : out.positiveLimit;
  } else if (input == 0) {
    value = steering_detail::flushedIfDenormal(value * (dt * 12.0f));
  } else if (input < 0) {
    value = value + tuning.negativeStep;
    if (out.negativeLimit < value) value = out.negativeLimit;
  } else {
    value = value + tuning.positiveStep;
    if (value < out.positiveLimit) value = out.positiveLimit;
  }
  out.value = value;
  if (out.negativeLimit == 0.0f) {
    out.normalised = 0.0f;
  } else {
    const float ratio = value / out.negativeLimit;
    out.normalised = ratio < 0.0f ? -ratio : ratio;
  }
  return out;
}

}  // namespace kamata::sim
