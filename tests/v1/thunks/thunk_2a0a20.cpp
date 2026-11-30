#include "sound_map.h"

namespace kamata::v1 {

// The field of the sound entry a0 (sim::soundWaitLimitAt: ids from 0x1F40 up; below it 0), in v0.
void thunk_2a0a20(Call& call) {
  GuestSoundTables tables(call);
  const std::int32_t field = sim::soundWaitLimitAt(tables, static_cast<std::int32_t>(call.argument(0)));
  tables.flush();
  call.setResult(field);
}

}  // namespace kamata::v1
