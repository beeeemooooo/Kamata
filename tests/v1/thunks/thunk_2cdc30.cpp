#include <array>

#include "core/long_reduction.h"
#include "thunk.h"

namespace kamata::v1 {

// __kernel_rem_pio2f(x = a0, y = a1, e0 = a2, nx = a3, precision = t0, table of 2/pi = t1): core::longReduction. The pieces of the argument
// and the table are read from memory, the remainder (one float for precision 0, two otherwise) goes to y, the quadrant is returned in v0.
// The game calls it with three pieces at most and precision 2; other values are outside what the port covers.
void thunk_2cdc30(Call& call) {
  const std::uint32_t pieces = call.argument(3), precision = call.argument(4), table = call.argument(5);
  if (pieces < 1 || 3 < pieces || 2 < precision) {
    call.trap("the long reduction is ported for one to three pieces and a precision of 0 to 2");
    return;
  }
  std::array<float, 3> x{};
  for (std::uint32_t i = 0; i < pieces; ++i) x[i] = call.readFloat(call.argument(0) + 4 * i);
  std::array<std::int32_t, core::kTwoOverPi.size()> twoOverPi{};
  for (std::uint32_t i = 0; i < twoOverPi.size(); ++i) twoOverPi[i] = call.readS32(table + 4 * i);
  const core::LongReduction r = core::longReduction(std::span<const float>(x.data(), pieces), static_cast<std::int32_t>(call.argument(2)),
                                                    static_cast<std::int32_t>(precision), twoOverPi);
  call.writeFloat(call.argument(1), r.remainder[0]);
  if (0 < precision) call.writeFloat(call.argument(1) + 4, r.remainder[1]);
  call.setResult(r.quadrant);
}

}  // namespace kamata::v1
