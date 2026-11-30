#include "sim/sound_voice.h"
#include "thunk.h"

namespace kamata::v1 {

// Whether pans a0 and a1 are on the same side of 128 (sim::samePanSide), in v0.
void thunk_295cc8(Call& call) {
  call.setResult(sim::samePanSide(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1))) ? 1 : 0);
}

}  // namespace kamata::v1
