#pragma once
// Whether a race's pad setup has the game's vibration switch on: a run played by hand has it, every other run has it off (docs/behaviour/pads.md 4.6). A named choice and not a bool, because it
// travels through the options, the default race and the race source.
#include <cstdint>

namespace kamata::host {

enum class Vibration : std::uint8_t { Off, On };

}  // namespace kamata::host
