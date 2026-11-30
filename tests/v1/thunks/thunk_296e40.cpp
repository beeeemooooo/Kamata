#include "sim/voice_api.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::setHandlePitchAndVolume (voice_api.h): the pitch a1 and the volume a2 of the voice the handle a0 holds.
void thunk_296e40(Call& call) {
  GuestSoundTables tables(call);
  sim::setHandlePitchAndVolume(tables, call.argument(0), static_cast<std::uint16_t>(call.argument(1)), static_cast<std::uint16_t>(call.argument(2)), soundPanTable(call));
  tables.flush();
}

}  // namespace kamata::v1
