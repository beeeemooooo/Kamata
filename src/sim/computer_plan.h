#pragma once
// Which computer-driven cars a race creates, and with which specification and on which grid slot (docs/behaviour/setup-and-seed.md 5.1 step 12): the part of
// 0x213D58 that chooses the arguments of 0x21A150 by the game's mode. Pure over the mode, the class word and the counts the line-up left; the one thing
// it draws from the game is the shuffle of Pac-Man's grid, which takes the draws as a callable (the first stream, `sim::setup` passes it). The roles of
// the words are assumed.
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/race_mode.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"

namespace kamata::sim {

// One computer-driven car: the class of the table of specifications it is made from and its slot on the grid. Its number in the pool is `players + i`.
struct ComputerPlace {
  std::int32_t specIndex;
  std::int32_t slot;
};

// The room of the hub's list of computer-driven cars.
inline constexpr std::size_t kMaxComputers = 13;
static_assert(sizeof(Race::computerList) == kMaxComputers * sizeof(std::uint32_t));

struct ComputerPlan {
  std::array<ComputerPlace, kMaxComputers> places{};
  std::int32_t count = 0;
};

inline constexpr std::int32_t kGridSlots = static_cast<std::int32_t>(kMaxRaceCars);  // the slots of the grid: a car's slot counts back from the last
inline constexpr std::int32_t kFirstFixedSlot = 9;       // the four opponents of Battle Royal and Pac-Man take the slots 9 to 12
inline constexpr std::size_t kFixedOpponents = 4;
inline constexpr std::int32_t kFixedSpecFirst = 4, kShuffledSpecFirst = 8;  // their classes: from 4 in Battle Royal, from 8 in Pac-Man
inline constexpr std::int32_t kShuffleSwaps = 4;         // Pac-Man swaps two slots, picked by two draws, this many times
inline constexpr std::uint32_t kSlotMask = 3;            // a draw's low two bits pick a slot of the four
inline constexpr std::int32_t kSpecsPerCourse = 4;       // the two-player race takes four classes for each step of the class word (hub +0xC)

// 0x213D58's loops. `players` and `computers` are the counts of the lists (hub +0xAC and +0xB0); `drawFirstStream()` is 0x211AA0. Mode 5 draws eight values
// (four swaps of two) even when it makes no car, as the original does. Ours, where the original reads past the arrays it keeps: a count beyond the room of the
// list gives an empty plan (after the shuffle's draws), and the four opponents of Battle Royal and Pac-Man stop at four.
template <class Draw>
[[nodiscard]] ComputerPlan planComputers(core::RaceMode mode, std::int32_t classWord, std::int32_t players, std::int32_t computers, Draw&& drawFirstStream) {
  ComputerPlan plan;
  const auto add = [&plan](std::int32_t specIndex, std::int32_t slot) { plan.places[static_cast<std::size_t>(plan.count++)] = {specIndex, slot}; };
  const bool oneOpponent = mode == core::RaceMode::Duel && !isBattleRoyal(mode, classWord);
  if (oneOpponent) {  // one opponent, whatever the count says
    add(classWord, kGridSlots - computers - players);
    return plan;
  }
  std::array<std::int32_t, kFixedOpponents> slots{};
  const bool fixed = racesNamedOpponents(mode);
  if (fixed) {  // four opponents on slots 9 to 12, shuffled in Pac-Man
    for (std::size_t i = 0; i < kFixedOpponents; ++i) slots[i] = kFirstFixedSlot + static_cast<std::int32_t>(i);
    if (mode == core::RaceMode::PacMan) {
      for (std::int32_t k = 0; k < kShuffleSwaps; ++k) {
        const std::size_t first = drawFirstStream() & kSlotMask;
        const std::size_t second = drawFirstStream() & kSlotMask;
        if (first != second) std::swap(slots[first], slots[second]);
      }
    }
  }
  if (players < 0 || computers < 0 || computers > static_cast<std::int32_t>(plan.places.size())) return plan;
  if (fixed) {
    const std::int32_t firstSpec = mode == core::RaceMode::PacMan ? kShuffledSpecFirst : kFixedSpecFirst;
    for (std::int32_t i = 0; i < computers && static_cast<std::size_t>(i) < kFixedOpponents; ++i) add(firstSpec + i, slots[static_cast<std::size_t>(i)]);
    return plan;
  }
  if (mode == core::RaceMode::TwoPlayers) {
    for (std::int32_t i = 0; i < computers; ++i) add((classWord - 1) * kSpecsPerCourse + i, kGridSlots - computers - players + i);
    return plan;
  }
  const std::int32_t base = players > 0 ? players : 1;  // a race with no player counts one
  for (std::int32_t i = 0; i < computers; ++i) add(i, kGridSlots - computers - base + i);
  return plan;
}

}  // namespace kamata::sim
