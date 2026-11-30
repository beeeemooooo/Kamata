#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::handleLevel (sound_master.h): a0 the address of a handle word (0: none); the level in v0.
void thunk_294e00(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(static_cast<std::int32_t>(sim::handleLevel(tables, call.argument(0))));
}

}  // namespace kamata::v1
