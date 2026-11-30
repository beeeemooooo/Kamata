#include "sim/random.h"
#include "thunk.h"

namespace kamata::v1 {

// randomFraction of the next value of the state at the address in a0 (a car's, at its +0xE18), divided by the float global at
// gp - 0x7A5C; the result is returned in f0.
void thunk_211c10(Call& call) {
  const sim::RandomFractionStep draw = sim::nextRandomFraction(call.readU32(call.argument(0)), call.readFloat(call.globalPointer() - 0x7A5C));
  call.writeU32(call.argument(0), draw.state);
  call.setFloatRegister(0, draw.fraction);
}

}  // namespace kamata::v1
