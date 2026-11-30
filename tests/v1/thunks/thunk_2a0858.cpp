#include "sound_map.h"

namespace kamata::v1 {

// Whether the current channel is running (sim::currentChannelRunning: the game's handle word holds no voice and the channel is live), in v0.
void thunk_2a0858(Call& call) {
  GuestSoundTables tables(call);
  const bool running = sim::currentChannelRunning(tables);
  tables.flush();
  call.setResult(running ? 1 : 0);
}

}  // namespace kamata::v1
