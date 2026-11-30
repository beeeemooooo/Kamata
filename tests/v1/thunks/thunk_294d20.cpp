#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::setRampLevel (sound_master.h): a0 the ramp, a1 its level (the low half).
void thunk_294d20(Call& call) {
  GuestSoundTables tables(call);
  sim::setRampLevel(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::uint16_t>(call.argument(1)));
  tables.flush();
}

}  // namespace kamata::v1
