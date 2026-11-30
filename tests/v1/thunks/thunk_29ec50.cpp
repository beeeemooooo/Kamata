#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::nearestOthers (car_sound_loops.h): a0 the six words the numbers of the nearest of the 18 other cars are written to (-1 where there are fewer).
void thunk_29ec50(Call& call) {
  const std::array<std::int32_t, sim::kNearestCount> chosen = sim::nearestOthers(globals::readCars(call, sim::kSoundPlayers, sim::kEngineCars));
  for (std::uint32_t n = 0; n < chosen.size(); ++n) call.writeU32(call.argument(0) + 4 * n, static_cast<std::uint32_t>(chosen[n]));
}

}  // namespace kamata::v1
