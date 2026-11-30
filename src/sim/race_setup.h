#pragma once
// The small functions of the race set-up that fill the records of `SimState` (docs/behaviour/setup-and-seed.md 5 and 12, batch S1): the seed of the
// second random stream, the start of the world record and of the demo, the race clock and the engagement of the clutch of every car. Pure functions
// over the records; the rest of the set-up (the car build, the line-up, the driver) comes with the batches that need `SimData`. The roles of the
// hub's configuration words are assumed (setup-and-seed.md 11.3).
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "core/convert.h"
#include "core/race_mode.h"
#include "sim/car_record.h"
#include "sim/global_words_record.h"
#include "sim/race.h"
#include "sim/race_record.h"

namespace kamata::sim {


// 0x211A88: the second stream starts from `seed`.
inline void seedSecondStream(GlobalWords& words, std::uint32_t seed) { words.randomSecond = seed; }

// setup-and-seed.md 5.2 (the arithmetic of 0x213D58 before it calls 0x211A88): the seed of the second stream in a race that is not the demo, from two
// words of the hub (+0x18, which is `Race::surfaceWord`, and +0xC, which no record holds); the product wraps as the game's 32-bit integers do.
inline std::uint32_t secondStreamSeed(std::int32_t surfaceWord, std::int32_t hubWordC) {
  return (static_cast<std::uint32_t>(surfaceWord) + 5u) * (static_cast<std::uint32_t>(hubWordC) + 3u) + 1u;
}

// 0x213BC0: the world record starts a race of `mode`: the mode word is 2 for the demo and 0 otherwise (0x218FA8 makes it 3 for the demo, below), and the
// frame counter and the count beside it are zero. The two words that copy the mode (+0x14 and +0x18, `modeSeen` and `modePrevious`) are the rules': the flow
// takes `modeSeen` as the mode asked for.
inline void startWorldRecord(Race& race, core::RaceMode mode) {
  race.gameMode = mode == core::RaceMode::Demo ? 2 : 0;
  race.modeSeen = race.gameMode;
  race.modePrevious = race.gameMode;
  race.worldCount = 0;
  race.frameCounter = 0;
}

// 0x218FA8, the part of the demo's start that the simulation keeps (the rest starts the view and the sound): the mode word is 3 and the pad vibration is
// silenced. The original first calls 0x240F68 (the view) and 0x2042F0 (the clutches, `engageAllClutches`): the set-up calls that before this.
inline void startDemoWorld(Race& race) {
  race.gameMode = 3;
  race.silence = 1;
}


// 0x214700: the race clock in milliseconds from the limit in ticks and the length of a tick (the game's float for 1/60): the limit as a float times the
// tick times a thousand, truncated.
inline std::int32_t raceClockMilliseconds(std::int32_t limit, float tick) {
  return core::softFloatToInt32(static_cast<float>(limit) * tick * 1000.0f);
}

// 0x2042F0: the clutch of every car of the race is fully engaged. `carAt(ref)` is the car a ref of the hub's list names; the count and each entry are read
// once, in order, as the original does (a count under one ends it); the room of the list is the hub's (a count beyond it stops, ours).
template <class CarAt>
[[nodiscard]] bool engageAllClutches(const Race& race, CarAt&& carAt) {
  for (std::int32_t i = 0; i < race.carCount; ++i) {
    if (static_cast<std::size_t>(i) >= std::size(race.allCars)) return false;
    carAt(race.allCars[static_cast<std::size_t>(i)]).engagement = 1.0f;
  }
  return true;
}

// 0x213D58 step 4: the slipstream strength the race starts with, by the hub's word +8: `first` for 0, `second` for 1, `other` for the rest; the two-player race jumps
// to the store of the strength for 1 whatever the word is.
inline float slipstreamStrengthFor(core::RaceMode mode, std::int32_t choice, float first, float second, float other) {
  if (mode == core::RaceMode::TwoPlayers) return second;
  if (choice == 0) return first;
  return choice == 1 ? second : other;
}

// 0x213D58 step 6 (setup-and-seed.md 5.1; the jump table at 0x31E6E0 is read from the oracle's snapshots): the limit word of the race clock, in ticks, by the mode.
// The Grand Prix and Pac-Man take the ten-minute limit (35,999 ticks) unless the class word is 2 (the oval), when it is the first byte of the table of time limits times
// sixty; the duel and the time attack take the ten-minute limit; the 99 Trial takes the table's byte times sixty; the two-player race the thirty-minute limit (107,999); free run
// and the demo have none (-1). (The original's table also has entries for 7 and 9, which no writer produces, core/race_mode.h.) Some cases also count the original's world
// +0x8EC up (`Race::bonusIndex`, 0x2149E0's index: `raceTimeFromTable`).
inline constexpr std::int32_t kTenMinutesLimit = 0x8C9F, kThirtyMinutesLimit = 0x1A5DF, kNoLimit = -1, kTicksPerMinute = 60;
inline constexpr std::int32_t kTimedClassWord = 2;  // the class word that makes the Grand Prix and Pac-Man timed by the table: the oval

// The races whose limit is a byte of the table (the oval and the 99 Trial): 0x213D58 counts the world's +0x8EC up after taking the first byte, so the first time extension takes the second.
[[nodiscard]] inline bool raceTimeFromTable(core::RaceMode mode, std::int32_t classWord) {
  return mode == core::RaceMode::NinetyNineTrial || ((mode == core::RaceMode::GrandPrix || mode == core::RaceMode::PacMan) && classWord == kTimedClassWord);
}

[[nodiscard]] inline std::int32_t raceTimeLimit(core::RaceMode mode, std::int32_t classWord, std::uint8_t tableMinutes) {
  const std::int32_t fromTable = static_cast<std::int32_t>(tableMinutes) * kTicksPerMinute;
  switch (mode) {
    case core::RaceMode::Duel:
    case core::RaceMode::TimeAttack: return kTenMinutesLimit;
    case core::RaceMode::FreeRun:
    case core::RaceMode::Demo: return kNoLimit;
    case core::RaceMode::NinetyNineTrial: return fromTable;
    case core::RaceMode::TwoPlayers: return kThirtyMinutesLimit;
    case core::RaceMode::GrandPrix:
    case core::RaceMode::PacMan: return classWord == kTimedClassWord ? fromTable : kTenMinutesLimit;
  }
  return kTenMinutesLimit;
}

}  // namespace kamata::sim
