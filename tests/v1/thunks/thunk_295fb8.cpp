#include "sound_map.h"

namespace kamata::v1 {

// Asks the reverb of voice a0 to be switched on (a1 is 1) or off (sim::askVoiceReverbAt): its bit goes to the pending words of its half, as in the original.
void thunk_295fb8(Call& call) {
  GuestSoundTables tables(call);
  sim::askVoiceReverbAt(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)));
  tables.flush();
}

}  // namespace kamata::v1
