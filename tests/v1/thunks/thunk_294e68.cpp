#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::rampLevel (sound_master.h): a0 the ramp; the level in v0.
void thunk_294e68(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(sim::rampLevel(tables, static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
