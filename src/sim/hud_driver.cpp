#include "sim/hud_driver.h"
#include "sim/lap_times_stage.h"

#include <algorithm>

namespace kamata::sim {

namespace hud_detail {

// The player the sign tests read (the original always reads the first).
const Car& firstPlayer(const SimState& state) { return bound::poolCar(state, state.race.playerList[0]); }

// The lap-time rows of a player: the lap in progress (and the ones before it, up to five back) from the race's table; the row of the lap in progress shows the
// best lap less one millisecond when it equals the best lap (0x218060 at 0x2182A4), the others their own time.
void feedLapRows(const Race& race, const Car& car, std::int32_t player, std::vector<HudEvent>& out) {
  const std::int32_t lap = static_cast<std::int32_t>(car.lap);
  std::int32_t first = std::min(lap, race.lapThreshold) - kLapRowsBefore;
  if (first < 0) first = 0;
  const std::int32_t rows = hudLapRowCount(race.lapThreshold);
  for (std::int32_t row = 0; row < rows; ++row) {
    const std::int32_t index = first + row;
    const std::size_t perPlayer = lap_times_detail::lapLimit(race);   // two players share the table: the second one's half starts at lap 50 (0x213A30)
    if (static_cast<std::size_t>(index) >= perPlayer) bound::fail("the HUD driver", "a lap row beyond the lap table");
    std::int32_t time = race.lapMilliseconds[static_cast<std::size_t>(player) * perPlayer + static_cast<std::size_t>(index)];
    if (index == lap - 1 && race.bestLap == time) time = race.bestLap - 1;
    out.push_back(hud_call::Slot{player, kSlotFirstRow + row, time});
  }
}

}  // namespace hud_detail

std::int32_t hudLapRowCount(std::int32_t lapThreshold) {
  const std::int32_t rows = lapThreshold <= kHudMaxLapRows ? lapThreshold : kHudMaxLapRows;
  return rows < 0 ? 0 : rows;
}

}  // namespace kamata::sim
