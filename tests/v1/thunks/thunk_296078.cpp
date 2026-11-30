#include "library_record.h"
#include "sound_delivery.h"
#include "sound_map.h"

namespace kamata::v1 {

// A new sound on voice t2 (a0 the sound group, a1 the pitch or -1, a2 the volume, a3 the pan, t0 the low half is a flag, t1 the handle of the
// caller, t3 the ramp): sim::startVoiceOn fills the voice, the handle that held the voice and the caller's handle are let go of or made to hold
// it, the voice's levels are worked out (0x294038), the voice is asked to start (by the group's kind) and its word of the state table is set to 1.
// The result in v0 is the base of the state table, as the original leaves it.
void thunk_296078(Call& call) {
  GuestSoundTables tables(call);
  sim::NewSound sound{};
  sound.group = static_cast<std::int32_t>(call.argument(0));
  sound.givenPitch = static_cast<std::int32_t>(call.argument(1));
  sound.volume = call.argument(2);
  sound.pan = call.argument(3);
  sound.flag = static_cast<std::uint16_t>(call.argument(4));
  sound.voice = static_cast<std::int32_t>(call.argument(6));
  sound.ramp = static_cast<std::int32_t>(call.argument(7));
  library_record::LazyRandom random(call, tables.guard());
  sim::startVoiceOn(tables, sound, call.argument(5), random, soundPanTable(call));
  random.flush();
  tables.flush();
  call.setResult(static_cast<std::int32_t>(sound_memory::kStateTable));
}

}  // namespace kamata::v1
