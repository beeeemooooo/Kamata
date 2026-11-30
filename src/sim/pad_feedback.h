#pragma once
// 0x2115E0 (second entry of 0x211500): the vibration the pad is told to make for a car, from its steering and a signal. The role is
// assumed from the arithmetic and the target (a record of the pad outputs); the names say what each value does in it. A pure
// function of values; the stage that fills it from the car and the pad
// is stepPadVibration (pad_vibration_stage.h).
#include <cstdint>

#include "core/convert.h"
#include "core/trig.h"

namespace kamata::sim {

struct PadFeedbackInputs {
  std::uint32_t mode;         // the car's mode: 0 and 1 steer by the pad, others only by the signal
  std::int8_t steering;       // the pad's first byte
  std::int32_t reference;     // mode 1: the steering is compared with this
  float scaleMode0;           // the steering's weight in mode 0 and mode 1
  float scaleMode1;
  float signal;
  float signalThreshold;      // a signal below this gives the strongest output
  bool hasMotor;
  std::int32_t gameMode;      // 4 and above: no output
  bool disabled;              // a flag of the game: no output
};

struct PadFeedback {
  std::int32_t kind;      // stored as a halfword in the pad's record
  std::int32_t strength;  // stored as a byte
};

// From this game mode on the pad does not vibrate (0x211778 uses the same threshold for its pad feedback stage).
inline constexpr std::int32_t kPadFeedbackSilentMode = 4;

namespace pad_feedback_detail {
constexpr std::int32_t kMaxSteps = 0x40;      // the steering counts up to this many steps...
constexpr float kRadiansPerStep = 0.015625f;  // ...of this size
constexpr float kStrengthScale = 12.0f;
constexpr std::int32_t kBaseStrength = 3;
constexpr std::int32_t kFullStrength = 15;
}  // namespace pad_feedback_detail

inline PadFeedback padFeedback(const PadFeedbackInputs& in) {
  using namespace pad_feedback_detail;
  std::int32_t kind = 0;
  std::int32_t strength = kFullStrength;
  if (in.mode <= 1) {
    std::int32_t steps;
    if (in.mode == 0) {
      steps = in.steering;
    } else {
      steps = static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::int32_t>(in.steering)) -
                                        static_cast<std::uint32_t>(in.reference));
      kind = steps >= 0 ? 2 : 1;
    }
    if (steps < 0) steps = static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(steps));
    if (!(steps < kMaxSteps + 1)) steps = kMaxSteps;
    const float scale = in.mode == 0 ? in.scaleMode0 : in.scaleMode1;
    const float x = (static_cast<float>(steps) * kRadiansPerStep) * scale;
    strength = static_cast<std::int32_t>(static_cast<std::uint32_t>(core::softFloatToInt32(core::gameSin(x) * kStrengthScale)) +
                                         static_cast<std::uint32_t>(kBaseStrength));
  }
  if (!in.hasMotor) strength = 0;
  if (in.signal < in.signalThreshold) {
    kind = 0;
    strength = kFullStrength;
  }
  if (in.disabled || in.gameMode >= kPadFeedbackSilentMode) return {0, 0};
  return {kind, strength};
}

}  // namespace kamata::sim
