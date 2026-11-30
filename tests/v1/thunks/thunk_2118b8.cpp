#include "core/atan_table.h"
#include "thunk.h"

namespace kamata::v1 {

// atan2FromTable(y = f12, x = f13); the result is returned in f0. The table is the game's static data at 0x2E2820 (16384
// floats); only the entry the arithmetic picks is read.
void thunk_2118b8(Call& call) {
  constexpr std::uint32_t kTable = 0x2E2820u;
  const auto table = [&call](std::int32_t index) { return call.readFloat(kTable + 4u * static_cast<std::uint32_t>(index)); };
  call.setFloatRegister(0, core::atan2FromTable(call.floatRegister(12), call.floatRegister(13), table));
}

}  // namespace kamata::v1
