#include "core/trig.h"
#include "thunk.h"

namespace kamata::v1 {

// remPio2(x = f12): the two floats of the remainder go to the address in a0, the quadrant is returned in v0.
void thunk_2cd580(Call& call) {
  const core::RemPio2 r = core::remPio2(call.floatRegister(12));
  call.writeFloat(call.argument(0), r.y[0]);
  call.writeFloat(call.argument(0) + 4, r.y[1]);
  call.setResult(r.quadrant);
}

}  // namespace kamata::v1
