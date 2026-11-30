#pragma once
// The race's exit word (sim/race_end.h) in the original's memory: one word at 0x1DDF590, outside the hub and the world record. Hand-written, like the flyover's clock.
#include <array>

#include "field_map.h"
#include "sim/race_end.h"

namespace kamata::v1 {

namespace race_end {
inline constexpr std::uint32_t kExitWord = 0x1DDF590, kBytes = 4;
}  // namespace race_end

inline constexpr auto kRaceEndMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::RaceEnd, exitCode, 0x0, State),
});
static_assert(validMap<race_end::kBytes>(kRaceEndMap, sizeof(sim::RaceEnd), alignof(sim::RaceEnd)));

}  // namespace kamata::v1
