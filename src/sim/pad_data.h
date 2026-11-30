#pragma once
// What the pad driver reads of the game's data (docs/behaviour/pads.md 3): the tables of ranges the control schemes scale by (the pressure rows, the steering
// rows, the wheel's two tables) and the vibration patterns. The loader makes it from the executable's data section (src/load/pad_data_load.h); a lookup beyond a
// table is a refusal (the sizes are the gaps to the next table, assumed: the records do not say how many there are).
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sim/pad_input.h"

namespace kamata::sim {

inline constexpr std::size_t kPadPressureRows = 3, kPadSteeringRows = 3, kPadWheelUpperEntries = 6, kPadWheelLowerEntries = 5, kVibrationModes = 4;

// One step of a vibration pattern: the small motor's level and the big one's, as signed bytes the original compares (so a level of 0x80 and over never raises
// the peak: observed in the instructions, `lb`), and how many ticks the step lasts. A pattern ends with a step whose duration is negative.
struct VibrationStep {
  std::int8_t small;
  std::int8_t large;
  std::int16_t duration;
};

struct PadData {
  std::array<AxisRange, kPadPressureRows> pressure{};
  std::array<AxisRange, kPadSteeringRows> steering{};
  std::array<std::int32_t, kPadWheelUpperEntries> wheelUpper{};
  std::array<std::int32_t, kPadWheelLowerEntries> wheelLower{};
  std::array<std::vector<VibrationStep>, kVibrationModes> vibration;  // the pattern of each channel mode, 1 to 4 (entry mode - 1)
};

}  // namespace kamata::sim
