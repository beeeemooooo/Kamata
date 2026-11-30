#pragma once
// Reading a pad record (pad_record.h): the input named by a number (0x20FC80) and the steering value (0x20FE78), over the arithmetic of pad_input.h.
// The fields are named in docs/behaviour/fields-pad.md.
#include <cstdint>

#include "sim/pad_input.h"
#include "sim/pad_record.h"

namespace kamata::sim {

// The reading of the pad that pad_input.h works on: this tick's buttons held, or the ones that went down in it.
inline PadReading padReadingOf(const Pad& pad, bool pressed) { return {pressed ? pad.pressedButtons : pad.buttons, pad.analog, pad.wheel}; }

// 0x20FC80: the input named by `number` (1 to 35) of the pad; `pressed` reads the buttons that went down this tick.
inline std::int32_t padInputOf(const Pad& pad, std::uint32_t number, bool pressed) { return padInput(padReadingOf(pad, pressed), number); }

// 0x20FE78: the steering value from the pad's buttons and pressures; `analogMode` is the player's setting (0 digital) and `rangeOfRow(row)` the
// table of ranges, asked only for a mode other than 0.
template <class RangeOfRow>
std::int32_t padSteeringOf(const Pad& pad, std::uint32_t analogMode, RangeOfRow rangeOfRow) {
  return padSteering(padReadingOf(pad, false), analogMode, rangeOfRow);
}

}  // namespace kamata::sim
