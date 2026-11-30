#include "sound_map.h"

namespace kamata::v1 {

// The voice the handle a0 holds (sim::voiceHeldBy), in v0; -1 when none.
void thunk_296710(Call& call) {
  GuestSoundTables tables(call);
  const std::optional<std::int32_t> voice = sim::voiceHeldBy(tables, call.argument(0));
  tables.flush();
  call.setResult(voice ? *voice : -1);
}

}  // namespace kamata::v1
