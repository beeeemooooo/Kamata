#pragma once
// The game's random numbers in guest memory (0x211AA0, 0x211AE0, 0x211B20): the first state at gp - 0x5BEC, the second at
// gp - 0x5BE8, the float constant for fractions of the first at gp - 0x7A64. The car's own state is in the car (thunk_211c10.cpp).
#include "sim/random.h"
#include "thunk.h"

namespace kamata::v1::random_memory {

constexpr std::uint32_t kFirstState = 0x5BEC;
constexpr std::uint32_t kSecondState = 0x5BE8;
constexpr std::uint32_t kFractionDivisor = 0x7A64;

inline sim::RandomStream readFirst(Call& call) {
  return {call.readU32(call.globalPointer() - kFirstState), call.readFloat(call.globalPointer() - kFractionDivisor)};
}
inline void writeFirst(Call& call, const sim::RandomStream& random) { call.writeU32(call.globalPointer() - kFirstState, random.state); }

}  // namespace kamata::v1::random_memory
