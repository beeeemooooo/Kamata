#pragma once
// The game's table of the arctangent in guest memory (core/atan_table.h): 16384 floats at 0x002E2820; the callable reads the entry the
// arithmetic picks.
#include "thunk.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kAtanTable = 0x2E2820u;

inline auto atanTable(Call& call) {
  return [&call](std::int32_t index) { return call.readFloat(kAtanTable + 4u * static_cast<std::uint32_t>(index)); };
}

}  // namespace kamata::v1
