#include "pad_map.h"
#include "sim/pad_input_stage.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::padInputOf on the pad record of player a0 (pad_map.h), for the input number in a1 and the tick in a2 (nonzero: the buttons that went down this tick); the
// reading is returned in v0. Nothing is stored.
void thunk_20fc80(Call& call) {
  PadInFlight pad(call, pad::recordOf(call.argument(0)));
  call.setResult(sim::padInputOf(pad.record(), call.argument(1), call.argument64(2) != 0));
}

}  // namespace kamata::v1
