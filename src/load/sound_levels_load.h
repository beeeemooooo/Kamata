#pragma once
// The levels the sound ramps are raised to (sim::SoundData::rampLevels, docs/behaviour/fields-sound.md 5): the original makes each ramp's table of 16 levels once at start (0x29BB88, from
// one base level for each of the ramps 0 to 3, which the straight run of stores 0x29BDB8 sets: the same function as the table of ranges). The loader reads the four bases from the user's executable by
// a template of places like the ranges' (load/sound_ranges_load.h) and the selectors' defaults from its data, and makes the tables with the game's formula: ramp 3's steps are all its base; the
// others have 0 at step 0, the base at step 12, and each step on either side one decibel (20 log10) from the next, down to step 1 and up to step 15 (the up steps cut at 0xFFFF). The maths is exact integers, no libm (load/decibel_levels.h), and the loader refuses a selector
// beyond the table.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "core/outcome.h"
#include "sim/sound_ramp_levels.h"

namespace kamata::load {

core::Outcome<sim::RampLevels> loadRampLevels(const assets::ExecutableImage& image);

}  // namespace kamata::load
