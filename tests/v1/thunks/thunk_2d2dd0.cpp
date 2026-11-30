#include <bit>

#include "core/double_math.h"
#include "thunk.h"

namespace kamata::v1 {

// widen(f12): a float as a double, returned in v0 (all 64 bits).
void thunk_2d2dd0(Call& call) { call.setResult64(std::bit_cast<std::uint64_t>(core::widen(call.floatRegister(12)))); }

}  // namespace kamata::v1
