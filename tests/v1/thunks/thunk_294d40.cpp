#include "sound_map.h"

namespace kamata::v1 {

// A ramp for ramp a0 to the value a1 in a2 + 1 steps (sim::startSoundRamp); nothing for a negative a2.
void thunk_294d40(Call& call) {
  GuestSoundTables tables(call);
  sim::startSoundRamp(tables, static_cast<std::int32_t>(call.argument(0)), call.argument(1), static_cast<std::int32_t>(call.argument(2)));
  tables.flush();
}

}  // namespace kamata::v1
