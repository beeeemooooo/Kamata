#include "core/vec4.h"
#include "thunk.h"

namespace kamata::v1 {

// fromIntegers: the four words at a1 converted to floats and stored at a0.
void thunk_2ca530(Call& call) {
  const std::uint32_t source = call.argument(1);
  call.writeVec4(call.argument(0), core::fromIntegers(call.readS32(source), call.readS32(source + 4), call.readS32(source + 8), call.readS32(source + 12)));
}

}  // namespace kamata::v1
