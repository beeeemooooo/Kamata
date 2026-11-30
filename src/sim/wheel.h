#pragma once
// The car's wheels (docs/behaviour/fields-wheel.md): what the wheel code of the update tree walks.
#include <array>

namespace kamata::sim {

inline constexpr int kWheelCount = 4;
inline constexpr int kFirstRearWheel = 2;

// The car keeps a count of the wheels that are on the ground (assumed from the code that waits for it to be 4: the pulse, the swerve
// planner and the automatic gearbox).
inline bool allWheelsDown(int count) { return count == kWheelCount; }

// 0x2020B8: which pairs of wheels touch the ground (the car keeps a word for each wheel that is not zero when it does) and whether a
// pair that the mode word of the wheel record names is among them. The mode word is the one steering_angle.h reads (its kSplitMode and
// kBothMode): bit 1 names the pair of the last two contact words, bit 2 the pair of the first two; whether that is the pair
// steering_angle.h calls first or second is not known (assumed roles; debt register).
struct WheelContacts {
  bool firstPair, secondPair;  // a wheel of the pair (the first two contact words, the last two) touches the ground
  bool driven;                 // a pair that the mode names touches
};

inline constexpr int kModeBitSecondPair = 1;
inline constexpr int kModeBitFirstPair = 2;

inline WheelContacts wheelContacts(const std::array<bool, kWheelCount>& touching, int mode) {
  const bool firstPair = touching[0] || touching[1];
  const bool secondPair = touching[2] || touching[3];
  return {firstPair, secondPair, ((mode & kModeBitSecondPair) != 0 && secondPair) || ((mode & kModeBitFirstPair) != 0 && firstPair)};
}

}  // namespace kamata::sim
