#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::speedVolume and sim::shiftedPitch (sound_space.h): f12 the speed, f13 the pitch ratio, f14 the volume's scale, a0 the pitch word's address (or 0), a1 the volume word's
// address (or 0), a2 the pitch offset, a3 whether the volume goes through the soft curve; the volume's cap is the word at gp - 0x6D28. The volume is written first.
void thunk_2a14a0(Call& call) {
  const std::uint32_t pitchAt = call.argument(0), volumeAt = call.argument(1);
  if (volumeAt != 0) {
    const float cap = call.readFloat(call.globalPointer() - 0x6D28u);
    call.writeU32(volumeAt, static_cast<std::uint32_t>(sim::speedVolume(call.floatRegister(12), call.floatRegister(14), call.readS32(volumeAt), cap, call.argument(3) != 0)));
  }
  if (pitchAt != 0)
    call.writeU32(pitchAt, static_cast<std::uint32_t>(sim::shiftedPitch(call.readS32(pitchAt), static_cast<std::int32_t>(call.argument(2)), call.floatRegister(13))));
}

}  // namespace kamata::v1
