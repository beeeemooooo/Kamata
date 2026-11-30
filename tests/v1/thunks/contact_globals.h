#pragma once
// Words of the game's data the car contact (conversion group D: 0x20D028, 0x20CA88) reads, named once (docs/behaviour/simstate.md 7.6): the
// margins and the slack of the contact, and the thresholds of the footprint test, floats of the data section below the global pointer
// or in the game's constants (the two words at 0x333B18 and 0x333B1C are -0.0).
#include <cstdint>

#include "course_globals.h"
#include "sim/car_contact.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kCornerMarginFromGp = 0x7B1C, kEdgeMarginFromGp = 0x7B18, kPushSlackFromGp = 0x7B14;
inline constexpr std::uint32_t kCornerThresholdFromGp = 0x7B24, kPointThresholdFromGp = 0x7B20;
inline constexpr std::uint32_t kEdgeSideWord = 0x333B18, kOtherEdgeSideWord = 0x333B1C;

inline sim::OverlapThresholds overlapThresholds(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kCornerThresholdFromGp), call.readFloat(gp - kPointThresholdFromGp), call.readFloat(kEdgeSideWord)};
}

inline sim::ContactConstants contactConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kCornerMarginFromGp),
          call.readFloat(gp - kEdgeMarginFromGp),
          call.readFloat(gp - kPushSlackFromGp),
          call.readFloat(kOtherEdgeSideWord),
          overlapThresholds(call)};
}

}  // namespace kamata::v1::globals
