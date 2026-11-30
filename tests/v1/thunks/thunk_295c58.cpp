#include "sound_map.h"
#include "sim/sound_master.h"

namespace kamata::v1 {

// sim::setReverbDepth (sound_master.h): a0 the half of the voices, a1 and a2 the two depths (the low halves), a3 the mode or -1.
void thunk_295c58(Call& call) {
  GuestSoundTables tables(call);
  sim::setReverbDepth(tables.reverb(static_cast<std::int32_t>(call.argument(0))), static_cast<std::int16_t>(call.argument(1)), static_cast<std::int16_t>(call.argument(2)),
                      call.argument(3));
  tables.flush();
}

}  // namespace kamata::v1
