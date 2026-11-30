#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopRaceSounds (car_sound_loops.h): the end of the race. The players' tyre voices are the handle words at gp - 0x5A48 and the next, the road's at gp - 0x62E8, the rain's two
// at gp - 0x5A30.
void thunk_29f1d0(Call& call) {
  const std::array<sim::EffectCar, sim::kEngineCars> cars = globals::readCars(call, 0, sim::kSoundPlayers);
  sim::CarEffectState effects = globals::readEffectState(call, 0, sim::kSoundPlayers);
  sim::EngineVoiceTable engines;
  globals::readEngines(call, engines, 0, sim::kSoundPlayers);
  GuestSoundTables tables(call);
  sim::stopRaceSounds(tables, cars, effects, engines);
  tables.flush();
  globals::writeEngines(call, engines, 0, sim::kSoundPlayers);
}

}  // namespace kamata::v1
