#include "sound_map.h"

namespace kamata::v1 {

// The voice to use for sound group a0 and the pan a1 (sim::pickVoiceFor), in v0; -1 when none.
void thunk_295d60(Call& call) {
  GuestSoundTables tables(call);
  const std::optional<std::int32_t> voice = sim::pickVoiceFor(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)));
  tables.flush();
  call.setResult(voice ? *voice : -1);
}

}  // namespace kamata::v1
