#include "sim/random.h"
#include "thunk.h"

namespace kamata::v1 {

// nextRandom on the state at the address in a0; the 16-bit value is returned in v0.
void thunk_211bd0(Call& call) {
  const sim::RandomStep step = sim::nextRandom(call.readU32(call.argument(0)));
  call.writeU32(call.argument(0), step.state);
  call.setResult(static_cast<std::int32_t>(step.value));
}

}  // namespace kamata::v1
