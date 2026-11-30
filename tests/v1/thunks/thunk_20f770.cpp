#include "pad_map.h"
#include "sim/pad_vibration_stage.h"

namespace kamata::v1 {

// sim::setPadOutput on the pad record of player a0 (pad_map.h): the kind in a1 and the strength in a2.
void thunk_20f770(Call& call) {
  PadInFlight pad(call, pad::recordOf(call.argument(0)));
  sim::setPadOutput(pad.record(), static_cast<std::int32_t>(call.argument(1)), static_cast<std::int32_t>(call.argument(2)));
  pad.flush();
}

}  // namespace kamata::v1
