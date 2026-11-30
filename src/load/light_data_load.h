#pragma once
// `sim::LightData` from a course's light file (docs/behaviour/draw-select.md 4): a bundle (a count and that many offsets from its start; the first block is the light data) whose block
// holds a count of records and the offsets, from the block, of the table of directions, the table of colours, two run-length tables and five station tables. The load's fix-up
// (0x22A648) is made here: each record of the table of directions has the lanes of its first three rows negated and its rows normalised, and the matrix transposed. The tint scale
// is the executable's. The loader reads no file: the caller hands it the file's bytes.
#include <cstdint>
#include <span>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "sim/draw_data.h"

namespace kamata::load {

// The number of the archive entry that holds the light of course key `courseKey` (hub +0x18 times the courses of a group plus hub +0x1C): the release's first light entry plus the
// executable's byte for the key. A key past the table is refused.
core::Outcome<std::uint32_t> lightEntryOf(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::uint32_t courseKey);

// Fails, saying why, for a bundle with no block, a table outside the file, tables out of order, run-length tables that are not whole pairs, name a record the file does not have or cover
// different numbers of nodes, a station table with fewer nibbles than nodes, or a word the executable does not hold. A direction of zero
// length stays zero, as the vector unit's divide by zero makes it.
core::Outcome<sim::LightData> loadLightData(std::span<const std::uint8_t> file, const assets::ExecutableImage& image, const assets::LightRelease& release);

}  // namespace kamata::load
