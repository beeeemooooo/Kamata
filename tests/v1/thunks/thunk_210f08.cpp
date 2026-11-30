#include "car_io.h"
#include "sim/steering_stage.h"

namespace kamata::v1 {

// sim::stepCarSteeringResponse on the car in a0 (the field map: car_map.h) and the pad's steering byte at the address in a1; the time step is the
// float at gp - 0x590C. The original ends by jumping into the middle of 0x20FFA8 for the steering mode (+0xE20) 0 (entry 0x210860) and 1 (0x210958):
// the stage's callee stores the car and jumps through the registry (the tail call ends the thunk; nothing is read after it).
void thunk_210f08(Call& call) {
  CarInFlight f(call, call.argument(0));
  sim::stepCarSteeringResponse(f.car(), call.readS8(call.argument(1)), globals::timeStep(call), [&](std::uint32_t mode) {
    f.flush();
    call.tailCall(mode == 0 ? 0x210860 : 0x210958);
  });
  f.flush();
}

}  // namespace kamata::v1
