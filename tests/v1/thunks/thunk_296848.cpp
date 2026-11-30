#include "sound_map.h"

namespace kamata::v1 {

// Unlinks the handle a0 from its voice (sim::unlinkHandleAt): the handle holds and plays nothing, the voice has no owner. The result in v0
// is the base of the voice table when it held one and -1 when not, as the original leaves it.
void thunk_296848(Call& call) {
  GuestSoundTables tables(call);
  const bool held = sim::unlinkHandleAt(tables, call.argument(0));
  tables.flush();
  call.setResult(held ? static_cast<std::int32_t>(sound_memory::kVoices) : -1);
}

}  // namespace kamata::v1
