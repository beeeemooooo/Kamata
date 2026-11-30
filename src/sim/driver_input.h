#pragma once
// 0x206C98: the pad word a computer-driven car gives itself (pad_word.h): its pedal levels are rebuilt each tick from the car's speed
// and its place in the course, with a counter that holds the brake for a while. Ported from the instruction order. The roles are
// assumed from the arithmetic; the names say what each value does in it. A pure function of values; it also says whether the
// swerve planner (swerve.h) is to run; where the values live is in src/sim/driver_input_stage.h and
// docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/convert.h"
#include "sim/pad_word.h"

namespace kamata::sim {

struct DriverInputState {
  std::uint32_t padWord;
  std::int32_t brakeCounter;
};

struct DriverInputs {
  float position;           // the car's value compared with the limit
  float limit;
  float speed;
  std::int32_t mode;        // 1 and 2 shape the throttle
  bool restart;             // the brake counter is set to its lowest value
  float brakeAboveSpeed;    // mode 1: above this speed the car brakes
  float slowSpeed;          // mode 1: below this speed the throttle level falls with the speed
  float slowOffset;
  float slowScale;
};

struct DriverInputResult {
  DriverInputState state;
  bool runSwervePlanner;
};

namespace driver_input_detail {
constexpr std::int32_t kLowestCounter = -0xF0;
constexpr float kOvershoot = 1.5f;             // the car is this many times past the limit: full brake
constexpr float kCrawlSpeed = 5.5f;            // below this speed with no throttle: full throttle, no brake
constexpr std::uint32_t kSlowLevelBase = 5;    // the throttle level in mode 1 when slow is this minus the speed's steps
constexpr std::uint32_t kLowThrottleLevel = 1;  // mode 1: the throttle level before the speed rules apply
constexpr std::uint32_t kModeTwoLevelLimit = 5;  // mode 2: a throttle level at or above this is cut to...
constexpr std::uint32_t kModeTwoLevel = 4;       // ...this
}  // namespace driver_input_detail

inline DriverInputResult updateDriverInput(DriverInputState s, const DriverInputs& in) {
  using namespace driver_input_detail;
  bool runSwervePlanner = false;
  s.padWord &= ~kPedalBits;
  if (in.position < in.limit) {
    s.padWord |= kThrottleBits;
  } else {
    if (in.limit * kOvershoot <= in.position) s.padWord |= kBrakeBits;
    runSwervePlanner = in.limit <= in.position;
  }
  if (in.mode == 1) {
    s.padWord = withThrottleLevel(s.padWord, kLowThrottleLevel);
    if (in.brakeAboveSpeed < in.speed) s.padWord = withBrakeLevel(withThrottleLevel(s.padWord, 0), kMaxLevel);
    if (in.speed < in.slowSpeed) {
      float over = in.speed - in.slowOffset;
      if (over < 0.0f) over = 0.0f;
      const std::int32_t steps = core::softFloatToInt32(over * in.slowScale);
      s.padWord = withThrottleLevel(s.padWord, kSlowLevelBase - static_cast<std::uint32_t>(steps));
    }
  } else if (in.mode == 2) {
    if (!(throttleLevel(s.padWord) < kModeTwoLevelLimit)) s.padWord = withThrottleLevel(s.padWord, kModeTwoLevel);
  }
  if (0 < s.brakeCounter) {
    s.padWord = withBrakeLevel(withThrottleLevel(s.padWord, 0), kMaxLevel);
    if (in.restart) s.brakeCounter = kLowestCounter;
  }
  if (0 < s.brakeCounter) {
    s.brakeCounter = s.brakeCounter - 1;
    if (s.brakeCounter == 0) s.brakeCounter = kLowestCounter;
  } else if (s.brakeCounter < 0) {
    s.brakeCounter = s.brakeCounter + 1;
  }
  if (in.speed < kCrawlSpeed && throttleLevel(s.padWord) == 0) s.padWord = withBrakeLevel(withThrottleLevel(s.padWord, kMaxLevel), 0);
  return {s, runSwervePlanner};
}

}  // namespace kamata::sim
