#include "load/race_rules_load.h"

#include <string>

#include "load/data_tables_load.h"

namespace kamata::load {

namespace {

constexpr std::int32_t kClassesWithChoice = 6, kFirstRowAfterChoices = 0x12;

}  // namespace

std::int32_t classRowNumber(std::int32_t carClass, std::int32_t variant) {
  return carClass < kClassesWithChoice ? carClass * 3 + variant : carClass + kFirstRowAfterChoices;
}

core::Outcome<sim::RulesData> loadRulesData(const assets::CoursePack& pack, const RaceSelection& selection, const assets::ExecutableImage& image) {
  using Result = core::Outcome<sim::RulesData>;
  const std::size_t direction = selection.reverse ? 1 : 0;
  sim::RulesData rules;
  for (std::size_t i = 0; i < sim::kRuleZones; ++i)
    rules.zones[i] = {static_cast<std::int32_t>(pack.zones[direction][i].first), static_cast<std::int32_t>(pack.zones[direction][i].second)};
  const PlayerMenu& menu = selection.players[0];  // the words are the hub's whether a player plays or not
  // The original reads the row at its address with no bound (`CoursePack::classRowAt`): a class of 9 and up names a row past the direction's 27.
  const std::int32_t row = classRowNumber(menu.carClass, menu.variant);
  const auto classRow = pack.classRowAt(direction, row);
  if (!classRow.ok())
    return Result::failure("the first player's class " + std::to_string(menu.carClass) + " and choice " + std::to_string(menu.variant) + " name the row " + std::to_string(row) + ": " +
                           classRow.error);
  for (std::size_t i = 0; i < rules.zoneLimits.size(); ++i) rules.zoneLimits[i] = static_cast<std::int32_t>(classRow.value[i]);
  const auto limit = loadFinishRankLimit(image, selection);
  if (!limit.ok()) return Result::failure(limit.error);
  rules.finishRankLimit = limit.value;
  return Result::success(std::move(rules));
}

}  // namespace kamata::load
