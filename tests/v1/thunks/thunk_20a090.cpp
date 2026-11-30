#include "car_io.h"
#include "handling_map.h"
#include "sim/steering_tuning_stage.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {

// Entry 0x20A090: a0 points at two floats (factor, bias), t = f12; the blend is returned in f0.
void blend(Call& call) {
  const std::uint32_t at = call.argument(0);
  call.setFloatRegister(0, sim::speedBlend(call.readFloat(at), call.readFloat(at + 4), call.floatRegister(12)));
}

// Entry 0x20A0B8, the car in a0: sim::stepCarSteeringTuning on the car (car_map.h) and the handling data its `handling` word points at (handling_map.h).
// The time step is globals_fields.h's.
void tuning(Call& call) {
  CarInFlight f(call, call.argument(0));
  const sim::Handling handling = readHandling(call, call.argument(0), f.body());
  sim::stepCarSteeringTuning(f.car(), handling, globals::timeStep(call));
  f.flush();
}

}  // namespace

// One function, entered at 0x20A090 or 0x20A0B8.
void thunk_20a090(Call& call) {
  if (call.entry() == 0x20A0B8) tuning(call);
  else if (call.entry() == 0x20A090) blend(call);
  else call.trap("0x20A090 entered at an address the thunk does not know");
}

}  // namespace kamata::v1
