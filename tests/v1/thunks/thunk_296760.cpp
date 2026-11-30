#include "sound_map.h"

namespace kamata::v1 {

// Releases voice a0 (sim::releaseVoiceAt); 0 in v0 when it is locked, else 1.
void thunk_296760(Call& call) {
  GuestSoundTables tables(call);
  const bool released = sim::releaseVoiceAt(tables, static_cast<std::int32_t>(call.argument(0)));
  tables.flush();
  call.setResult(released ? 1 : 0);
}

}  // namespace kamata::v1
