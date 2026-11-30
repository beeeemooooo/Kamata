#include "sound_map.h"

namespace kamata::v1 {

// The state of streamed channel a0 (sim::channelStateAt), in v0.
void thunk_296f70(Call& call) {
  GuestSoundTables tables(call);
  const std::int32_t state = sim::channelStateAt(tables, static_cast<std::int32_t>(call.argument(0)));
  tables.flush();
  call.setResult(state);
}

}  // namespace kamata::v1
