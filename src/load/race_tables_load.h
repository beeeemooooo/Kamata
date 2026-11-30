#pragma once
// The small tables of a race that the disc's entries hold (docs/formats/SPECIFICATIONS.md 8): the computer drivers' catch-up limits by class (entry
// `0xD4 + choice`, the duel and Pac-Man), the time limit (entry 0xF4 or 0xF5) and the class table's first word, the number of cars the demo's line-up takes.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "assets/release.h"
#include "core/outcome.h"
#include "core/race_mode.h"
#include "sim/sim_data.h"

namespace kamata::load {

// The entry of the line-up table, or nothing for a mode that has none.
std::optional<std::uint32_t> lineUpEntry(const assets::EntryNumbers& entries, core::RaceMode mode, std::int32_t selection);

// Fifteen records of two words (the leading and the trailing limit). Fails when the entry is shorter than the table.
core::Outcome<std::array<sim::LineUpLimits, sim::kClassSpecCount>> loadLineUp(std::span<const std::uint8_t> entry);

// Where the time limit is: an entry and the offset in it of the byte that gives the minutes.
struct TimeLimitPlace {
  std::uint32_t entry = 0;
  std::int64_t offset = 0;  // wide: the choice and group are the hub's words
  std::uint32_t count = 0;  // the bytes of the table the race reads from `offset` (0x213C18's word at 0x1DC0068): the oval's nine, the 99 Trial's 0x129
};

// The place of the race's time limit, or nothing for a race that is not timed (the Grand Prix with the word at hub +0xC equal to 2, and the 99 Trial, are).
std::optional<TimeLimitPlace> timeLimitPlace(const assets::EntryNumbers& entries, core::RaceMode mode, std::int32_t classWord, std::int32_t selection, std::int32_t group);

// The byte at `place.offset` of the entry. Fails when the offset is not inside the entry.
core::Outcome<std::uint8_t> loadTimeLimit(std::span<const std::uint8_t> entry, const TimeLimitPlace& place);

// The `place.count` bytes from `place.offset`: the checkpoint race's time extensions (sim::RulesData::timeExtensions, 0x2149E0). Fails when they are not inside the entry.
core::Outcome<std::vector<std::uint8_t>> loadTimeExtensions(std::span<const std::uint8_t> entry, const TimeLimitPlace& place);

// The class table's first word. Fails for an empty table.
core::Outcome<std::int32_t> classCountOf(std::span<const std::uint8_t> classTable);

}  // namespace kamata::load
