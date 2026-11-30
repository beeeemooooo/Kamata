#include "sound_map.h"

namespace kamata::v1 {

// A ramp for ramp a0 to the value 0 in a1 + 1 steps (sim::fadeSoundRamp); ramp 2 also raises the game's flag word first.
void thunk_299418(Call& call) {
  GuestSoundTables tables(call);
  sim::fadeSoundRamp(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)));
  tables.flush();
}

}  // namespace kamata::v1
