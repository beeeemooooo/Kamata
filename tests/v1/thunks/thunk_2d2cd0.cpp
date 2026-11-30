#include <bit>

#include "core/convert.h"
#include "thunk.h"

namespace kamata::v1 {

// truncateToUint32(f12); the result is returned in v0.
void thunk_2d2cd0(Call& call) { call.setResult(static_cast<std::int32_t>(core::truncateToUint32(call.floatRegister(12)))); }

}  // namespace kamata::v1
