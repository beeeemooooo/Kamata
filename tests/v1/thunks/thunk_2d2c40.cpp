#include "core/convert.h"
#include "thunk.h"

namespace kamata::v1 {

// A float to a 32-bit integer (the game's soft-float conversion): the argument is in f12, the result in v0.
void thunk_2d2c40(Call& call) { call.setResult(core::softFloatToInt32(call.floatRegister(12))); }

}  // namespace kamata::v1
