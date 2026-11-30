#pragma once
// The calling convention of 0x207570 as the tree uses it (the body step, 0x203560, is the only caller): a0 and a1 are the car's `angles`, in and out,
// and a2 is the change of angle at +0xB0 of the game's work record (the scratchpad). The port holds the change as an argument of the stage
// (sim/orientation_stage.h); the thunk of the body step puts it in the work record for the original's function, and the thunk of 0x207570 reads it from
// there. The caller and the adapter of the callee both take the offsets from here.
#include <cstddef>
#include <cstdint>

#include "car_map.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kAnglesInCar = KAMATA_GAME_OFFSET(kCarMap, sim::Car, angles);
inline constexpr std::uint32_t kChangeInWork = 0xB0;

}  // namespace kamata::v1
