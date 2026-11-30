#pragma once
// 0x205D38: the pulse's second target for a computer driver that has nothing planned, chosen from the total of its two turns by a
// latch with two thresholds, and the one case (a car of the variant class and its burst variant) that asks for burst particles from its rear
// wheels instead, a quarter of the time. Ported from the instruction order; the roles are assumed. Pure function of values; where
// the values live is in tests/v1/thunks/thunk_205d38.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "sim/race.h"
#include "sim/random.h"

namespace kamata::sim {

struct PulseTargetInputs {
  std::int32_t driverMode;  // only mode 1 acts
  bool planned, blocked;  // the pulse notes: nothing to do while either is set
  std::int32_t carClass, variant;
  float leftTurn, rightTurn;
  std::int32_t latch;       // 0 or 1
  float latchOn;            // a total below this sets the latch (when it is negative)
  float latchOff;           // a total above this clears it (when it is not)
  float targetFree;         // the second target while the latch is clear
  float targetLatched;      // ... and while it is set
  RandomStream random;
};

enum class PulseTargetAction {
  None,         // nothing changes (the random state may have)
  SpawnBursts,  // asks both rear wheels for a burst particle
  SetTarget     // store the target and set up the pulse with kind 1
};

struct PulseTargetResult {
  PulseTargetAction action;
  std::int32_t latch;
  float target;
  RandomStream random;
};

inline PulseTargetResult choosePulseTarget(const PulseTargetInputs& in) {
  constexpr float kBurstChance = 0.25f;
  PulseTargetResult out{PulseTargetAction::None, in.latch, 0.0f, in.random};
  if (in.driverMode != 1 || in.planned || in.blocked) return out;
  if (in.carClass == kVariantClass && in.variant == kBurstVariant) {
    if (out.random.fraction() < kBurstChance) out.action = PulseTargetAction::SpawnBursts;
    return out;
  }
  const float total = in.leftTurn + in.rightTurn;
  if (total < 0.0f) {
    if (out.latch == 0 && total < in.latchOn) out.latch = 1;
  } else if (out.latch == 1 && in.latchOff < total) {
    out.latch = 0;
  }
  out.target = out.latch == 0 ? in.targetFree : in.targetLatched;
  out.action = PulseTargetAction::SetTarget;
  return out;
}

}  // namespace kamata::sim
