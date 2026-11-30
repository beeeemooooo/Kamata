#include "sound_map.h"

namespace kamata::v1 {

// A new sound for group a0 (a1, a2, a3 the pan, t0 low half, t1 the handle, t2 beside): sim::chooseVoiceOrDrop chooses a voice (0x295D60 with a0
// and a3). With none, a handle that holds a voice is stopped if it plays (0x2967D8) and unlinked (0x296848). With one, 0x296078 is entered (a
// jump) with the same a0 to a3 and t1, t0 masked to its low half, the voice in t2 and the original t2 in t3. The result in v0 on the first path
// is as the original leaves it: -1 for no handle, the handle word shifted right once when it holds nothing, else the base of the voice table when
// it held a voice and -1 when not.
void thunk_2963f0(Call& call) {
  constexpr std::uint32_t kStartSound = 0x296078;
  GuestSoundTables tables(call);
  const std::uint32_t t0 = call.argument(4) & 0xFFFF, t2 = call.argument(6);
  const sim::VoiceChoice choice =
      sim::chooseVoiceOrDrop(tables, static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(3)), call.argument(5));
  tables.flush();
  if (!choice.voice) {
    using Kind = sim::HandleDrop::Kind;
    switch (choice.drop.kind) {
      case Kind::NoHandle: call.setResult(-1); break;
      case Kind::HoldsNothing: call.setResult(static_cast<std::int32_t>(choice.drop.shiftedWord)); break;
      case Kind::Unlinked: call.setResult(static_cast<std::int32_t>(sound_memory::kVoices)); break;
      case Kind::NotHeld: call.setResult(-1); break;
    }
    return;
  }
  call.setResult(-1);  // the original's v0 here is the -1 it compared the choice with (0x296078 sets its own)
  call.setArgument(4, t0);
  call.setArgument(6, static_cast<std::uint32_t>(*choice.voice));
  call.setArgument(7, t2);
  call.tailCall(kStartSound);
}

}  // namespace kamata::v1
