#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::rampActive (sound_master.h): a0 the ramp; whether it moves, in v0.
void thunk_294e88(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(sim::rampActive(tables, static_cast<std::int32_t>(call.argument(0))) ? 1 : 0);
}

}  // namespace kamata::v1
