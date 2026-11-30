#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::announcerBusy (sound_master.h): the answer in v0.
void thunk_2a0818(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(sim::announcerBusy(tables) ? 1 : 0);
}

}  // namespace kamata::v1
