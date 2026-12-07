#pragma once
// The `RaceStart` result every mode runner returns on the tick its state word reaches the game's Now Loading (D1947 3): the words of `MenuResult::payload` (`race_start::`, `menu_screen.h`) from the runner's own words
// and the record's car and points. The result type is the registry's, so the helper sits here; what the runners' kit calls repeat is `kit/ext/runner_flow.h`.
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu::runner_start {

inline constexpr std::uint32_t kRunnerGroup = 5;   // `MenuResult::code` of every runner's race start

// The words that vary from one runner to the next; the car and the points come from the record.
struct RaceStartWords {
  std::uint32_t course = 0, timeOfDay = 0, classWord = 0, round = 0, laps = 0, reverse = 0, mode = 0, variant = 0;
};

// The `RaceStart` result of a runner (the course card's music, `kTrack`, is left 0: the Grand Prix's runner writes it itself).
MenuResult raceStart(MenuKit& kit, const RaceStartWords& words);

}  // namespace kamata::ui::menu::runner_start
