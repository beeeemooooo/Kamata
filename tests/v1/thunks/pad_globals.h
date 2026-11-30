#pragma once
// Words of the game's data the pad stages (conversion group D) read, named once (docs/behaviour/simstate.md 7.6): the word that silences the pads'
// vibration (the pad code calls it the held word; the race record names it `silence`) and the three floats the car's vibration is tuned by.
#include <cstdint>

#include "sim/pad_vibration_stage.h"
#include "sim/wheel_rumble.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kPadSilence = 0x1DC0BD8;  // nonzero: no vibration; 1 also blocks the channel's requests
inline constexpr std::uint32_t kVibrationWeight0FromGp = 0x7A90, kVibrationWeight1FromGp = 0x7A8C, kVibrationThresholdFromGp = 0x7A88;

inline sim::PadVibrationTuning padVibrationTuning(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - kVibrationWeight0FromGp), call.readFloat(gp - kVibrationWeight1FromGp), call.readFloat(gp - kVibrationThresholdFromGp)};
}

// The three limits of the rumble (0x204018, first entry): gp - 0x7D24, gp - 0x7D20 and gp - 0x7D1C.
inline sim::RumbleLimits rumbleLimits(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - 0x7D24), call.readFloat(gp - 0x7D20), call.readFloat(gp - 0x7D1C)};
}

}  // namespace kamata::v1::globals
