#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::stopCarEngine (car_sound_loops.h): a0 the car. Its engine records for both listeners are cleared; the handles of its voices are the words of the table.
void thunk_29b718(Call& call) {
  const std::uint32_t car = call.argument(0);
  sim::EngineVoiceTable engines;
  globals::readEngines(call, engines, car, car + 1);
  GuestSoundTables tables(call);
  sim::stopCarEngine(tables, engines, car);
  tables.flush();
  globals::writeEngines(call, engines, car, car + 1);
}

}  // namespace kamata::v1
