#include "random_record.h"

namespace kamata::v1 {

// A fraction from the game's random state (gp - 0x5BEC, 0x211AA0's) over the float constant at gp - 0x7A64; returned in f0.
void thunk_211b20(Call& call) {
  sim::RandomStream random = random_memory::readFirst(call);
  const float fraction = random.fraction();
  random_memory::writeFirst(call, random);
  call.setFloatRegister(0, fraction);
}

}  // namespace kamata::v1
