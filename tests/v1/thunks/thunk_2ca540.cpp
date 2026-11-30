#include "thunk.h"

#include "core/vec4.h"

namespace kamata::v1 {

// identity(): a0 = result.
void thunk_2ca540(Call& call) { call.writeMat4(call.argument(0), core::identity()); }

}  // namespace kamata::v1
