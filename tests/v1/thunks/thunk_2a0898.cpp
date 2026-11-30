#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// Stops the game's handle (gp - 0x5A10) when its bit 0 is set (0x2967D8), then, if the current channel is idle, asks for the channel to stop
// (sim::stopCurrentSound; the request is delivered as the original's jump to 0x298668, last).
void thunk_2a0898(Call& call) {
  GuestSoundTables tables(call);
  const std::optional<sim::ChannelStop> stop = sim::stopCurrentSound(tables);
  tables.flush();
  if (stop) deliverSoundEvent(call, *stop);
}

}  // namespace kamata::v1
