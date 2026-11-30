// V0 execution layer: the callee of the update tree that has no generated body.
#pragma once
#include <cstdint>
#include "ps2_runtime.h"

namespace ps2_stubs {
void memset(std::uint8_t* ram, R5900Context* cpu, PS2Runtime* host);
}  // namespace ps2_stubs
