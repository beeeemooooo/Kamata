#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopPassingVoices (car_sound_loops.h): the four passing voices are stopped and their cars cleared.
void thunk_29c650(Call& call) {
  std::array<sim::PassingVoice, sim::kPassingVoices> pool = globals::readPassingPool(call);
  GuestSoundTables tables(call);
  sim::stopPassingVoices(tables, pool);
  tables.flush();
  globals::writePassingPool(call, pool);
}

}  // namespace kamata::v1
