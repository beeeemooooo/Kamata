#include "sim/car_contact_voices.h"
#include "thunk.h"

namespace kamata::v1 {

// sim::groundDistance (car_contact_voices.h): a0 the place the distance is from, a1 the place it is to (x and z are read); the distance in f0.
void thunk_29c580(Call& call) {
  call.setFloatRegister(0, sim::groundDistance(call.readVec4(call.argument(0)), call.readVec4(call.argument(1))));
}

}  // namespace kamata::v1
