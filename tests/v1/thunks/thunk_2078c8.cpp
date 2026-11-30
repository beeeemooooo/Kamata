#include "step_globals.h"
#include "car_io.h"
#include "sim/spin_stage.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {
constexpr std::uint32_t kSteeringModeInRecord = 4;   // the word of the record the car's spec points at that holds the steering mode
}  // namespace

// sim::stepWheelAngles on the car in a0. The steering mode is a word of the record the car's spec points at; the game's floats are
// globals_fields.h's.
void thunk_2078c8(Call& call) {
  CarInFlight f(call, call.argument(0));
  const std::int32_t mode = call.readS32(f.body().spec + kSteeringModeInRecord);
  sim::stepWheelAngles(f.car(), f.body(), mode, globals::timeStep(call), globals::wheelSpinConstants(call), globals::steeringAngleConstants(call),
                       [&](std::uint32_t carClass) { return globals::classUnit(call, carClass); });
  f.flush();
}

}  // namespace kamata::v1
