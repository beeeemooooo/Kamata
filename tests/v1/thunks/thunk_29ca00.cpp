#include "sim/sound_space.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::kPassingLoudness (sound_space.h): the factor in f0; nothing is read.
void thunk_29ca00(Call& call) { call.setFloatRegister(0, sim::kPassingLoudness); }

}  // namespace kamata::v1
