#include <bit>

#include "thunk.h"

namespace kamata::v1 {

// The soft-float double subtract (the operator of `double`; core/double_math.h): a0 and a1 are doubles in the 64-bit argument registers, the result a0 minus a1 is returned in v0.
void thunk_2d1230(Call& call) {
  const double a = std::bit_cast<double>(call.argument64(0));
  const double b = std::bit_cast<double>(call.argument64(1));
  call.setResult64(std::bit_cast<std::uint64_t>(a - b));
}

}  // namespace kamata::v1
