#include "sim/voice_api.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::setHandlePitch (voice_api.h): the pitch a1 of the voice the handle a0 holds.
void thunk_296bf8(Call& call) {
  GuestSoundTables tables(call);
  sim::setHandlePitch(tables, call.argument(0), static_cast<std::uint16_t>(call.argument(1)));
  tables.flush();
}

}  // namespace kamata::v1
