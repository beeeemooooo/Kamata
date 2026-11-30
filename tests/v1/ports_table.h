#pragma once
// The ported functions V0 checks: the generated function, its thunk, and the name. The table is generated at configure time
// from tests/v1/thunks (tests/v1/CMakeLists.txt).
#include <cstdint>

#include "ps2_runtime.h"
#include "thunk.h"

namespace kamata::v1 {

struct PortEntry {
  std::uint32_t address;
  const char* name;
  void (*reference)(std::uint8_t*, R5900Context*, PS2Runtime*);
  Thunk thunk;
};
extern const PortEntry kPorts[];
extern const unsigned kPortCount;

}  // namespace kamata::v1
