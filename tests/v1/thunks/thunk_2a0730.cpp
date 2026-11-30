#include "sound_map.h"

namespace kamata::v1 {

// The first of the eight request slots of the game that is not in use (sim::firstFreeRequestSlotAt), in v0; -1 when none.
void thunk_2a0730(Call& call) {
  GuestSoundTables tables(call);
  const std::optional<std::int32_t> slot = sim::firstFreeRequestSlotAt(tables);
  tables.flush();
  call.setResult(slot ? *slot : -1);
}

}  // namespace kamata::v1
