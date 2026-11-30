#include "car_sound_globals.h"
#include "sim/sound_heard.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::hearWords (sound_heard.h): f12 the listener's view, f13 the pitch ratio, f14 the volume's scale; a0 and a1 the listener's place and velocity, a2 and a3 the
// source's; t0 the pitch word's address and t1 the volume word's (each or 0), t2 the pan's. The volume's cap is the word at gp - 0x6D28.
void thunk_2a1c08(Call& call) {
  const sim::HearingEnd listener{call.readVec4(call.argument(0)), call.readVec4(call.argument(1))}, source{call.readVec4(call.argument(2)), call.readVec4(call.argument(3))};
  const std::uint32_t pitchAt = call.argument(4), volumeAt = call.argument(5);
  std::optional<std::int32_t> pitch, volume;
  if (pitchAt != 0) pitch = call.readS32(pitchAt);
  if (volumeAt != 0) volume = call.readS32(volumeAt);
  const sim::HeardWords words = sim::hearWords(listener, source, call.floatRegister(12), call.floatRegister(13), call.floatRegister(14), pitch, volume,
                                               call.readFloat(call.globalPointer() - 0x6D28u), globals::hearingConstants(call), globals::pitchSteps(call));
  call.writeU32(call.argument(6), static_cast<std::uint32_t>(words.pan));
  if (words.volume) call.writeU32(volumeAt, static_cast<std::uint32_t>(*words.volume));
  if (words.pitch) call.writeU32(pitchAt, static_cast<std::uint32_t>(*words.pitch));
}

}  // namespace kamata::v1
