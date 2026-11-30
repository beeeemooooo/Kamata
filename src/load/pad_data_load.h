#pragma once
// The pad driver's tables, from the executable's data section (docs/behaviour/pads.md 3): the tables of ranges at 0x2E27C8 to 0x2E2824 and the vibration
// patterns (a table of four pointers at 0x2E2688, each to a list of steps that ends with a negative duration). A separate call after `loadRaceData`, because
// the tables do not depend on the race: the caller stores the result in `SimData::pad`.
#include "assets/executable_image.h"
#include "core/outcome.h"
#include "sim/pad_data.h"

namespace kamata::load {

// Fails, naming the address, when the file does not hold a table or a pattern has no end within 16 steps.
core::Outcome<sim::PadData> loadPadData(const assets::ExecutableImage& image);

}  // namespace kamata::load
