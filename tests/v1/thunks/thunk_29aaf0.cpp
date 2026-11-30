#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::warpedPan (sound_space.h): f12 the factor, a0 the address of the pan word, which is read and written.
void thunk_29aaf0(Call& call) {
  const std::uint32_t at = call.argument(0);
  call.writeU32(at, static_cast<std::uint32_t>(sim::warpedPan(call.readS32(at), call.floatRegister(12))));
}

}  // namespace kamata::v1
