#include "car_sound_globals.h"
#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::panOfSource (sound_space.h): f12 the view's angle, a0 the source, a1 the listener (x and z are read); the pan byte in v0.
void thunk_2a1660(Call& call) {
  const core::Vec4 source = call.readVec4(call.argument(0)), listener = call.readVec4(call.argument(1));
  call.setResult(sim::panOfSource(call.floatRegister(12), source, listener, globals::headingConstants(call), globals::panConstants(call)));
}

}  // namespace kamata::v1
