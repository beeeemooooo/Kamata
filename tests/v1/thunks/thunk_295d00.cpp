#include "sound_map.h"

namespace kamata::v1 {

// Whether voice a0 is in group a1 and in use (sim::voiceInGroupAndUsedAt), in v0.
void thunk_295d00(Call& call) {
  GuestSoundTables tables(call);
  const bool result = sim::voiceInGroupAndUsedAt(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)));
  tables.flush();
  call.setResult(result ? 1 : 0);
}

}  // namespace kamata::v1
