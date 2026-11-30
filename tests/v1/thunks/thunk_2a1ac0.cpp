#include "car_sound_globals.h"
#include "sim/sound_heard.h"
#include "sim/voice_api.h"
#include "sound_map.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::heardStart (sound_heard.h), then the voice start 0x2963F0 with its words: f12 the pitch ratio, f13 the volume's scale; a0 the sound group, a1 the volume, a2 the
// ramp (passed on), a3 and t0 the source's place and velocity, t1 the listener's number (the listener records are 0x70 bytes from 0x01E37370: the place at +0, the view at
// +0x24, the velocity at +0x30), t2 the handle (passed on; the start's flag is whether it is none), t3 non-zero to keep the pan as it is. The result is the start's.
void thunk_2a1ac0(Call& call) {
  constexpr std::uint32_t kListeners = 0x1E37370u, kListenerBytes = 0x70u, kVelocity = 0x30u, kView = 0x24u, kVoiceStart = 0x2963F0u;
  const std::uint32_t group = call.argument(0), ramp = call.argument(2), handle = call.argument(6);
  const std::uint32_t listenerAt = kListeners + call.argument(5) * kListenerBytes;
  const sim::HearingEnd listener{call.readVec4(listenerAt), call.readVec4(listenerAt + kVelocity)}, source{call.readVec4(call.argument(3)), call.readVec4(call.argument(4))};
  GuestSoundTables tables(call);
  const sim::HeardStart start = sim::heardStart(sim::groupBasePitch(tables, static_cast<std::int32_t>(group)), call.argument(1), call.argument(7) == 0, listener, source,
                                                call.readFloat(listenerAt + kView), call.floatRegister(12), call.floatRegister(13),
                                                call.readFloat(call.globalPointer() - 0x6D28u), globals::hearingConstants(call), globals::pitchSteps(call));
  call.setArgument(1, static_cast<std::uint32_t>(start.pitch));
  call.setArgument(2, static_cast<std::uint32_t>(start.volume));
  call.setArgument(3, static_cast<std::uint32_t>(start.pan));
  call.setArgument(4, handle == 0 ? 1u : 0u);
  call.setArgument(5, handle);
  call.setArgument(6, ramp);
  call.tailCall(kVoiceStart);
}

}  // namespace kamata::v1
