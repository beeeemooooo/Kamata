#include "sim/voice_api.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::setHandleVolume (voice_api.h): the volume a1 of the voice the handle a0 holds.
void thunk_296e00(Call& call) {
  GuestSoundTables tables(call);
  sim::setHandleVolume(tables, call.argument(0), static_cast<std::uint16_t>(call.argument(1)), soundPanTable(call));
  tables.flush();
}

}  // namespace kamata::v1
