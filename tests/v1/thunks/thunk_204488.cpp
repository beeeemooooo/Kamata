#include "car_update_callees.h"
#include "sim/car_update_stage.h"

namespace kamata::v1 {

// sim::stepPlayerCarUpdate on the car in a0: the update of a player's car in the order of the original, the callees as the registry runs them
// (car_update_callees.h); the last is a jump into 0x204170, the second entry of 0x204018 (the countdown, thunk_204018.cpp).
void thunk_204488(Call& call) {
  PlayerCarCallees callees(call);
  const std::uint32_t car = call.argument(0);  // before the clear, which sets the arguments of its own call
  callees.clearWorkRecord();
  sim::stepPlayerCarUpdate(car, callees);
}

}  // namespace kamata::v1
