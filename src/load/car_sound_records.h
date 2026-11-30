#pragma once
// What the cars' sound is told of the race's cars before the load (docs/behaviour/car-sound.md 4.6; the game's 0x217528, which the loader runs after the line-up): for each of the
// 20 car records of the sound (the bytes from 0x1E36820, 0x90 a car) whether the car sounds, its model and its class, the three bytes the engines' rows are picked by
// (`SoundLoadRequest::engineCars`), and the byte that selects the row of the sound's table of ranges (the course group, 0x1E36810). The players' cars take the menu's two words
// (the class of car and its variant); the computer cars, which start at record 2 whatever the number of players, take their entry's model number: a model from 12 up is the
// model less 6 with class 0; below that the model is half the number, and the class is 0 for an even number and, for an odd one, the variant of the last player (1 when the race has
// none).
#include <array>
#include <cstdint>

#include "core/outcome.h"
#include "load/grid_order.h"
#include "load/race_selection.h"
#include "load/sound_load.h"
#include "sim/engine_bank.h"

namespace kamata::load {

struct CarSoundRecords {
  std::array<EngineCarSound, sim::kEngineCars> cars{};  // the records as 0x217528 leaves them (the loader's own clamps, `loadedCarSound`, come after)
  std::uint8_t rangeSelector = 0;                       // the low byte of the course group
};

// `selection` is valid (`validateSelection`) and `entries` are its cars' entries (`gridEntries`). Fails for a race whose computer cars do not fit the records after the players' two.
core::Outcome<CarSoundRecords> carSoundRecordsOf(const RaceSelection& selection, const GridEntries& entries);

}  // namespace kamata::load
