#pragma once
// The career distance and what it unlocks (rule RL01; the game's `0x24D008`, called when a race ends). The race's distance, scaled by 621 per thousand,
// is added to the career's odometer (except in two race kinds); passing 250,000, 500,000 and 1,500,000 changes unlock state and raises an award.
// The game's call to a per-kind routine afterwards does nothing (every entry of its table is the epilogue), and its text line is the screen's.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

// Race kinds that add no distance (the game's race-kind word is 6 and 8).
inline constexpr std::uint32_t kRaceKindNoDistanceA = 6;
inline constexpr std::uint32_t kRaceKindNoDistanceB = 8;

// `distance` is the race's distance in the game's unit (an int; the product with 621 wraps at 32 bits as the game's does). `race_kind` is the race's
// kind word, which lives outside the record. Writes `career_distance`, `mode_unlocked[5]`, `mode_unlocked[6]`, `mode_unlocked_count`, `list_unlock_level`,
// `car_state[22]` and the award list.
void add_race_distance(Record& record, std::int32_t distance, std::uint32_t race_kind);

}  // namespace kamata::career
