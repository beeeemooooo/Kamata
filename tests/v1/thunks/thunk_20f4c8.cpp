#include "pad_map.h"
#include "sim/pad_vibration_stage.h"

namespace kamata::v1 {

// sim::applyPadChannel on the pad record of player a0 (pad_map.h), for the request in a1 (a 64-bit register) and the level in a2.
void thunk_20f4c8(Call& call) {
  PadInFlight pad(call, pad::recordOf(call.argument(0)));
  sim::applyPadChannel(pad.record(), static_cast<std::int64_t>(call.argument64(1)), call.argument(2));
  pad.flush();
}

}  // namespace kamata::v1
