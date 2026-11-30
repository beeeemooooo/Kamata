#include "car_sound_globals.h"
#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::ringDistance (sound_space.h): a0 and a1 two nodes; the number of nodes of the ring is the word at gp - 0x592C; the distance in v0.
void thunk_299178(Call& call) {
  call.setResult(sim::ringDistance(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)), call.readS32(call.globalPointer() - globals::kRingNodeCountFromGp)));
}

}  // namespace kamata::v1
