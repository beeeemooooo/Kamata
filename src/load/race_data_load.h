#pragma once
// `SimData` of a race from the user's game: the loader's parts put together (constants, specifications, course, car models, tables) for the words of the
// hub that choose them. The loader reads no file: the caller gives the executable's image and a function that returns an archive entry unpacked
// (`assets::R5Archive::readUnpacked` behind a `GameFiles`, or a test's).
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "load/entry_reader.h"
#include "load/grid_order.h"
#include "load/race_selection.h"
#include "sim/sim_data.h"

namespace kamata::load {

struct LoadedRace {
  std::unique_ptr<sim::SimData> data;  // never null in a success
  GridEntries entries;                 // the cars' entries (their model numbers are the bodies' classes)
};

// Everything the stages read for this race. `SoundData::entries` and `ranges` are not made (they are not in the disc's files, EXECUTABLE.md 4). Fails, naming
// the part, for a selection no race can have (`validateSelection`), when an entry cannot be read or a table is not what its format says.
core::Outcome<LoadedRace> loadRaceData(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry);

}  // namespace kamata::load
