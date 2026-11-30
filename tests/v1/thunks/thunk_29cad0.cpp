#include "car_sound_globals.h"
#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::headingMatch (sound_space.h): f12, f13 and f14 the three headings; the factor in f0.
void thunk_29cad0(Call& call) { call.setFloatRegister(0, sim::headingMatch(call.floatRegister(12), call.floatRegister(13), call.floatRegister(14), globals::coneConstants(call))); }

}  // namespace kamata::v1
