#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::setMasterVolume (sound_master.h): a0 the left level, a1 the right (the low halves).
void thunk_294440(Call& call) {
  GuestSoundTables tables(call);
  sim::setMasterVolume(tables.common(), static_cast<std::uint16_t>(call.argument(0)), static_cast<std::uint16_t>(call.argument(1)));
  tables.flush();
}

}  // namespace kamata::v1
