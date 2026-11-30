#pragma once
// The tables of the executable's read-only data that `SimData` holds besides the constants: the arctangent and the sound's pan weights.
// The sound's other tables are not in the file (docs/formats/EXECUTABLE.md 4).
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "load/race_selection.h"
#include "core/outcome.h"
#include "sim/sim_data.h"

namespace kamata::load {

// The game's table of the arctangent (core/atan_table.h): 16,384 floats.
core::Outcome<std::vector<float>> loadAtanTable(const assets::ExecutableImage& image);

// The 128 pan weights of the sound (`SoundData::pan`).
core::Outcome<std::array<std::uint16_t, sim::kSoundPanWeights>> loadPanWeights(const assets::ExecutableImage& image);

// 0x214D30's rank limit for the finish's voice: the entry of the table at 0x3054B8 the selection's menu class and round pick.
core::Outcome<std::int32_t> loadFinishRankLimit(const assets::ExecutableImage& image, const RaceSelection& selection);   // the rank table's entry the selection's menu words name (`rankTableEntry`, race_selection.h)

}  // namespace kamata::load
