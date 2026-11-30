#include "pad_globals.h"
#include "pad_map.h"
#include "sim/pad_vibration_stage.h"
#include "world_globals.h"

namespace kamata::v1 {

// sim::askPadChannel on the pad record of player a0 (pad_map.h), the kind in a1 (a 64-bit register) and the level in a2. The two state words: the
// game's mode (2 or 3 while racing) and the silence word (1 blocks the request; pad_globals.h).
void thunk_203f78(Call& call) {
  PadInFlight pad(call, pad::recordOf(call.argument(0)));
  sim::askPadChannel(pad.record(), call.readU32(world::kMode), call.readS32(globals::kPadSilence), static_cast<std::int64_t>(call.argument64(1)),
                     call.argument(2));
  pad.flush();
}

}  // namespace kamata::v1
