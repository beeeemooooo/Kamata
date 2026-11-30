#pragma once
// Words of the game's data that the engine and the gearbox (conversion group D) read, named once (docs/behaviour/simstate.md 7.6): the five
// constants of the gearbox and the fifteen of the engine, two runs of floats below the global pointer. A header of the group's own, because the
// groups touch no shared file.
#include <cstdint>

#include "sim/engine.h"
#include "sim/gearbox.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kGearboxConstantsFromGp = 0x7A20;  // five floats, in the order of sim::GearboxConstants
inline constexpr std::uint32_t kEngineConstantsFromGp = 0x7A0C;   // fifteen floats, in the order of sim::EngineConstants

inline sim::GearboxConstants gearboxConstants(Call& call) {
  const std::uint32_t at = call.globalPointer() - kGearboxConstantsFromGp;
  return {call.readFloat(at), call.readFloat(at + 4), call.readFloat(at + 8), call.readFloat(at + 12), call.readFloat(at + 16)};
}

inline sim::EngineConstants engineConstants(Call& call) {
  const std::uint32_t at = call.globalPointer() - kEngineConstantsFromGp;
  const auto constant = [&](std::uint32_t n) { return call.readFloat(at + 4 * n); };
  return {constant(0), constant(1), constant(2),  constant(3),  constant(4),  constant(5),  constant(6),  constant(7),
          constant(8), constant(9), constant(10), constant(11), constant(12), constant(13), constant(14)};
}

}  // namespace kamata::v1::globals
