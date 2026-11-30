#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// Asks for the current channel to restart with the id a0 and the value a1 (sim::restartCurrentChannel; delivered as the original's jump to the
// first channel function).
void thunk_2a13d0(Call& call) {
  GuestSoundTables tables(call);
  const sim::ChannelRestart restart = sim::restartCurrentChannel(tables, sim::ChannelRestart::Source::SoundMemory, call.argument(0), call.argument(1));
  tables.flush();
  deliverSoundEvent(call, restart);
}

}  // namespace kamata::v1
