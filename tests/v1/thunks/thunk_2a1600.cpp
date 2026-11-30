#include "car_sound_globals.h"
#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::headingOf (sound_space.h): a0 the direction (x and z are read); the heading in f0.
void thunk_2a1600(Call& call) {
  const std::uint32_t at = call.argument(0);
  const float x = call.readFloat(at), z = call.readFloat(at + 8);
  call.setFloatRegister(0, sim::headingOf(x, z, globals::headingConstants(call)));
}

}  // namespace kamata::v1
