#include "ui/menu/kit/ext/results_history.h"

#include <algorithm>

#include "career/rules/awards.h"
#include "career/rules/history.h"
#include "career/rules/points_to_unlock.h"
#include "ui/menu/kit/ext/race_helpers.h"

namespace kamata::ui::menu::kit::ext::race {

namespace {

constexpr std::uint32_t kHelperHistory = 0x28B990, kHelperAward = 0x251240, kHelperBestLap = 0x27FC88, kHelperPoints = 0x273FA8;
constexpr std::uint32_t kHistoryCars = 0x304A48;   // the game's table of the history's car bytes: a halfword per car, 12 bytes apart
constexpr Site kBestLapInHistory = 0x28BA1C;       // where `0x28B990` calls `0x27FC88` (for the 99 trial's entry)

}  // namespace

std::int32_t bestLap(const RaceFacts& race) {
  std::int32_t best = 599999;
  const std::int32_t laps = std::min<std::int32_t>(static_cast<std::int32_t>(race.modeSub) - 1, static_cast<std::int32_t>(race.lapTimes.size()));   // the host lends the count: never past the block
  for (std::int32_t i = 0; i < laps; ++i) best = std::min(best, static_cast<std::int32_t>(race.lapTimes[static_cast<std::size_t>(i)]));
  return best;
}

std::int32_t bestLapCall(MenuKit& kit, Site site) {
  helper(kit, site, kHelperBestLap, {});
  return bestLap(kit.state().race);
}

void pushHistory(MenuKit& kit, Site site, std::uint32_t kind, std::uint32_t code, std::uint32_t result, std::uint32_t detail) {
  pushHistoryOfMode(kit, site, kit.state().outside[outside_word::kRaceMode], kind, code, result, detail);
}

void pushHistoryOfMode(MenuKit& kit, Site site, std::uint32_t raceMode, std::uint32_t kind, std::uint32_t code, std::uint32_t result, std::uint32_t detail) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  helper(kit, site, kHelperHistory, {kind, code, result, detail});
  std::uint32_t trialValue = 0;
  if (kind == kHistoryKindTrial99) trialValue = static_cast<std::uint32_t>(bestLapCall(kit, kBestLapInHistory));
  career::HistoryPush push;
  push.mode_kind = static_cast<std::uint8_t>(kind);
  push.mode_code = static_cast<std::uint8_t>(code);
  push.result = static_cast<std::uint8_t>(result);
  push.detail = detail;
  push.car = static_cast<std::uint8_t>(kit.exeHalf(kHistoryCars + static_cast<std::uint32_t>(static_cast<std::int32_t>(record.selected_car)) * 12));
  push.course = static_cast<std::uint8_t>(racef.course);
  push.direction = static_cast<std::uint8_t>(racef.direction);
  push.time_word = career::history_time_word(raceMode, racef.modeSub, trialValue, racef.raceTime);
  career::push_history(record, push);
}

void raiseAward(MenuKit& kit, Site site, std::int32_t kind, std::int32_t a, std::int32_t b, std::int32_t c) {
  helper(kit, site, kHelperAward, {static_cast<std::uint32_t>(kind), static_cast<std::uint32_t>(a), static_cast<std::uint32_t>(b), static_cast<std::uint32_t>(c)});
  career::raise_award(kit.record(), kind, a, b, c);
}

void takePoints(MenuKit& kit, Site site, std::int32_t taken) {
  helper(kit, site, kHelperPoints, {static_cast<std::uint32_t>(taken)});
  const career::PointsAward award = career::take_points_to_unlock(kit.record(), taken);
  if (award.raised) helper(kit, site, kHelperAward, {static_cast<std::uint32_t>(award.kind), static_cast<std::uint32_t>(award.a), 0, 0});   // the helper tail-calls the award: the trace logs it at the same site
}

}  // namespace kamata::ui::menu::kit::ext::race
