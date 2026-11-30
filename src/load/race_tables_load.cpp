#include "load/race_tables_load.h"

#include <string>

#include "core/byte_io.h"
#include "core/race_mode.h"
#include "load/race_selection.h"
#include "sim/race_mode_rules.h"

namespace kamata::load {
namespace {

constexpr std::int32_t kRaceTimeLimitClassWord = 2;
constexpr std::int64_t kRaceTimeLimitPerChoice = 0x3F, kRaceTimeLimitPerGroup = 9, kTrialTimeLimitPerChoice = 0x129;
constexpr std::uint32_t kRaceTimeExtensions = 9, kTrialTimeExtensions = 0x129;   // 0x213C18's counts
constexpr std::size_t kLineUpRecordBytes = 8;

}  // namespace

std::optional<std::uint32_t> lineUpEntry(const assets::EntryNumbers& entries, core::RaceMode mode, std::int32_t selection) {
  if (!sim::racesNamedOpponents(mode) || selection < 0) return std::nullopt;
  return entries.lineUpFirst + static_cast<std::uint32_t>(selection);
}

core::Outcome<std::array<sim::LineUpLimits, sim::kClassSpecCount>> loadLineUp(std::span<const std::uint8_t> entry) {
  using Result = core::Outcome<std::array<sim::LineUpLimits, sim::kClassSpecCount>>;
  if (entry.size() < kLineUpRecordBytes * sim::kClassSpecCount) {
    return Result::failure("the line-up table is " + std::to_string(entry.size()) + " bytes, shorter than " + std::to_string(sim::kClassSpecCount) + " records of 8");
  }
  core::ByteReader reader(entry);
  std::array<sim::LineUpLimits, sim::kClassSpecCount> limits{};
  for (sim::LineUpLimits& record : limits) {
    record.leading = static_cast<std::int32_t>(reader.u32());
    record.trailing = static_cast<std::int32_t>(reader.u32());
  }
  return Result::success(limits);
}

std::optional<TimeLimitPlace> timeLimitPlace(const assets::EntryNumbers& entries, core::RaceMode mode, std::int32_t classWord, std::int32_t selection, std::int32_t group) {
  if (mode == core::RaceMode::GrandPrix && classWord == kRaceTimeLimitClassWord) {
    return TimeLimitPlace{entries.raceTimeLimit, selection * kRaceTimeLimitPerChoice + group * kRaceTimeLimitPerGroup, kRaceTimeExtensions};
  }
  if (mode == core::RaceMode::NinetyNineTrial) return TimeLimitPlace{entries.trialTimeLimit, selection * kTrialTimeLimitPerChoice, kTrialTimeExtensions};
  return std::nullopt;
}

core::Outcome<std::uint8_t> loadTimeLimit(std::span<const std::uint8_t> entry, const TimeLimitPlace& place) {
  if (place.offset < 0 || place.offset >= static_cast<std::int64_t>(entry.size())) {
    return core::Outcome<std::uint8_t>::failure("the time limit at offset " + std::to_string(place.offset) + " is not inside its entry (" + std::to_string(entry.size()) + " bytes)");
  }
  return core::Outcome<std::uint8_t>::success(entry[static_cast<std::size_t>(place.offset)]);
}

core::Outcome<std::vector<std::uint8_t>> loadTimeExtensions(std::span<const std::uint8_t> entry, const TimeLimitPlace& place) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  if (place.offset < 0 || place.offset + static_cast<std::int64_t>(place.count) > static_cast<std::int64_t>(entry.size())) {
    return Result::failure("the time extensions at offset " + std::to_string(place.offset) + " (" + std::to_string(place.count) + " bytes) are not inside their entry (" + std::to_string(entry.size()) + " bytes)");
  }
  const auto first = entry.begin() + static_cast<std::ptrdiff_t>(place.offset);
  return Result::success(std::vector<std::uint8_t>(first, first + place.count));
}

core::Outcome<std::int32_t> classCountOf(std::span<const std::uint8_t> classTable) {
  core::ByteReader reader(classTable);
  const std::int32_t count = static_cast<std::int32_t>(reader.u32());
  if (!reader.ok()) return core::Outcome<std::int32_t>::failure("the class table is empty");
  return core::Outcome<std::int32_t>::success(count);
}

}  // namespace kamata::load
