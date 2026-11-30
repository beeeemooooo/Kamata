// V0 execution layer: the one callee of the update tree that has no generated
// body, memset (Fukami replaces it with host code; the oracle keeps that
// replacement). The game's maths helpers that Fukami replaces too come from the
// oracle's overlay as generated bodies (skill kamata-oracle).
#include "ps2_stubs.h"

#include "ps2_runtime_macros.h"

namespace ps2_stubs {

// void* memset(void* dest, int value, size_t count): a0, a1, a2; returns dest in v0.
void memset(std::uint8_t* ram, R5900Context* cpu, PS2Runtime* host) {
  const std::uint32_t dest = GPR_U32(cpu, 4);
  const auto value = static_cast<std::uint8_t>(GPR_U32(cpu, 5));
  const std::uint32_t count = GPR_U32(cpu, 6);
  for (std::uint32_t i = 0; i < count; ++i) host->guestStore<std::uint8_t>(ram, dest + i, value);
  SET_GPR_U32(cpu, 2, dest);
}

}  // namespace ps2_stubs
