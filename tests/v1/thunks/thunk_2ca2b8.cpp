#include "core/vec4.h"
#include "thunk.h"

namespace kamata::v1 {

// core::innerProduct (vec4.h): a0 and a1 the vectors; the product of their x, y, z parts in f0.
void thunk_2ca2b8(Call& call) { call.setFloatRegister(0, core::innerProduct(call.readVec4(call.argument(0)), call.readVec4(call.argument(1)))); }

}  // namespace kamata::v1
