#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopOtherEngines (car_sound_loops.h): the engines of the 18 cars after the players' are stopped.
void thunk_29f270(Call& call) {
  sim::EngineVoiceTable engines;
  globals::readEngines(call, engines, sim::kSoundPlayers, sim::kEngineCars);
  GuestSoundTables tables(call);
  sim::stopOtherEngines(tables, engines);
  tables.flush();
  globals::writeEngines(call, engines, sim::kSoundPlayers, sim::kEngineCars);
}

}  // namespace kamata::v1
