#pragma once
// What 0x211778 decides when it steps a car and its player: which of two functions picks the pad's input, whether the pad word is
// cleared, and whether the pad feedback stage follows. The mode is the game mode (docs/behaviour/fields-car.md, the word at 0x01DC0140),
// not the input mode that 0x2160A0 reads. Roles assumed from the comparisons. Pure functions of values.
#include <cstdint>

#include "sim/pad_feedback.h"

namespace kamata::sim {

inline constexpr std::int32_t kAutopilotGameMode = 5;  // from this game mode on the autopilot steers (0x211388), below it the pad source is chosen

inline bool autopilotSteers(std::int32_t gameMode) { return !(gameMode < kAutopilotGameMode); }
inline bool clearsPadWord(std::int32_t gameMode) { return !(0 < gameMode); }
// The pad feedback stage (the second entry of 0x211500) follows unless the vibration is suppressed and the game mode is silent.
inline bool runsPadFeedback(bool vibrationSuppressed, std::int32_t gameMode) { return !vibrationSuppressed || gameMode < kPadFeedbackSilentMode; }

// 0x211778: the clutch torque is added to the car's +0x348 while the car is driven.
inline float withClutchTorque(float value, float clutchTorque) { return value + clutchTorque; }

}  // namespace kamata::sim
