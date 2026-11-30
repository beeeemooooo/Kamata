#include "car_update_callees.h"
#include "sim/car_update_stage.h"
#include "world_globals.h"

namespace kamata::v1 {

// sim::stepComputerCarUpdate on the car in a0: the update of a computer driver's car in the order of the original, the callees as the registry runs
// them (car_update_callees.h); the mode word chooses the longer sequence (the computer drivers') or the short one, and the last is a jump into
// 0x203DF0. The symbol also holds a function at 0x207360 that nothing calls (the generated code has no entry for it): not converted.
void thunk_207268(Call& call) {
  ComputerCarCallees callees(call);
  const std::uint32_t car = call.argument(0);  // before the clear, which sets the arguments of its own call
  callees.clearWorkRecord();
  sim::stepComputerCarUpdate(car, call.readS32(world::kMode), callees);
}

}  // namespace kamata::v1
