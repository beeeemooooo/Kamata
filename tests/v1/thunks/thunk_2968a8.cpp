#include "sim/voice_api.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::swapHandles (voice_api.h): the voice the handle a1 holds is handed to the handle a0.
void thunk_2968a8(Call& call) {
  GuestSoundTables tables(call);
  sim::swapHandles(tables, call.argument(0), call.argument(1));
  tables.flush();
}

}  // namespace kamata::v1
