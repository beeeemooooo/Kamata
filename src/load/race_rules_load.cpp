#include "load/race_rules_load.h"

#include <string>

#include "load/data_tables_load.h"

namespace kamata::load {

namespace {

constexpr std::int32_t kClassesWithChoice = 6, kFirstRowAfterChoices = 0x12;

}  // namespace

core::Outcome<sim::RulesData> loadRulesData(const assets::CoursePack& pack, const RaceSelection& selection, const assets::ExecutableImage& image) {
  using Result = core::Outcome<sim::RulesData>;
  const std::size_t direction = selection.reverse ? 1 : 0;
  sim::RulesData rules;
  for (std::size_t i = 0; i < sim::kRuleZones; ++i)
    rules.zones[i] = {static_cast<std::int32_t>(pack.zones[direction][i].first), static_cast<std::int32_t>(pack.zones[direction][i].second)};
  const PlayerMenu& menu = selection.players[0];  // the words are the hub's whether a player plays or not
  const std::int32_t row = menu.carClass < kClassesWithChoice ? menu.carClass * 3 + menu.variant : menu.carClass + kFirstRowAfterChoices;
  if (row < 0 || static_cast<std::size_t>(row) >= assets::kCourseClassRows)
    return Result::failure("the first player's class " + std::to_string(menu.carClass) + " and choice " + std::to_string(menu.variant) + " name the row " +
                           std::to_string(row) + " of the class rows, which has " + std::to_string(assets::kCourseClassRows));
  for (std::size_t i = 0; i < rules.zoneLimits.size(); ++i) rules.zoneLimits[i] = static_cast<std::int32_t>(pack.classRows[direction][static_cast<std::size_t>(row)][i]);
  const auto limit = loadFinishRankLimit(image, selection);
  if (!limit.ok()) return Result::failure(limit.error);
  rules.finishRankLimit = limit.value;
  return Result::success(std::move(rules));
}

}  // namespace kamata::load
