#include "sim/pad_input.h"
#include "thunk.h"

namespace kamata::v1 {

// rescaleAxis(value = a0, lower = a1, upper = a2); the result is returned in v0. A width of 0 after the check cannot happen.
void thunk_20fde8(Call& call) {
  call.setResult(sim::rescaleAxis(static_cast<std::int32_t>(call.argument(0)), static_cast<std::int32_t>(call.argument(1)),
                                  static_cast<std::int32_t>(call.argument(2))));
}

}  // namespace kamata::v1
