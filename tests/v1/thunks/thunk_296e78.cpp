#include "sim/voice_api.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::groupBasePitch (voice_api.h): the base pitch of sound group a0, in v0.
void thunk_296e78(Call& call) {
  GuestSoundTables tables(call);
  call.setResult(sim::groupBasePitch(tables, static_cast<std::int32_t>(call.argument(0))));
}

}  // namespace kamata::v1
