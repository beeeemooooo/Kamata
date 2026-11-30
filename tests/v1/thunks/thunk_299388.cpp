#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::optionLevel (sound_master.h): a0 the ramp; the level the options give it, in v0 (a halfword, zero extended).
void thunk_299388(Call& call) {
  call.setResult(sim::optionLevel(globals::readLevelOptions(call), static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
