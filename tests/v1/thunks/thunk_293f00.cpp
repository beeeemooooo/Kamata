#include "sound_map.h"

namespace kamata::v1 {

// The priority byte of sound group a0 (sim::groupPriorityAt), in v0.
void thunk_293f00(Call& call) {
  GuestSoundTables tables(call);
  const std::uint8_t priority = sim::groupPriorityAt(tables, static_cast<std::int32_t>(call.argument(0)));
  tables.flush();
  call.setResult(priority);
}

}  // namespace kamata::v1
