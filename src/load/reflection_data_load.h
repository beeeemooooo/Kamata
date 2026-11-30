#pragma once
// `sim::ReflectionData` from the executable (docs/formats/ENV_MAP.md 3): the tables of reflection modes that `0x226298` reads, one for each surface word. Each is a run of rows of three
// words (two floats and the mode) that ends with the row whose end is the release's `modeTableEnd`; the rows are read as they lie, from the lowest table to the end of the highest. No file is read.
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "sim/draw_data.h"

namespace kamata::load {

// Fails, saying why, for a table the executable's file does not hold, a region that does not end (at the highest table's row ending at `modeTableEnd`) within `kMaxReflectionRows` rows, or rows whose ends do not follow their starts.
core::Outcome<sim::ReflectionData> loadReflectionData(const assets::ExecutableImage& image, const assets::ReflectionRelease& release);

// D2004: the game draws mode 3 (the third strip picture) only on the groups whose table holds a mode 3 row (surface words 0, 1, 3, 5 and 6 on the US disc; a capture of its own draws), and the reflection files
// of the odd course keys (entries 261, 263, 265 and 267), which hold no mode 3 picture, belong only to the groups that have none. Fails, saying so, for a race whose group's table has a mode 3 row while its
// reflection file has no mode 3 picture (`hasModeThree` false): no picture exists for what the cars would draw there. The table of group `group` is the rows from `first[group]` to the next table's first row.
core::Status checkModeThreePicture(const sim::ReflectionData& modes, std::uint32_t group, bool hasModeThree);

}  // namespace kamata::load
