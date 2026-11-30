#include "car_effect_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::passingPlace (passing_voices.h): the place of the car a0 in the pool of passing voices; the answer in v0.
void thunk_29c6b8(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(sim::passingPlace(tables, globals::readPassingPool(call), static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
