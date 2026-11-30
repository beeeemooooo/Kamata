#include "ui/menu/screens/results_dispatch/results_dispatch.h"

#include "core/race_mode.h"
#include "ui/menu/screens/results_duel/results_duel.h"
#include "ui/menu/screens/results_two_players/results_two_players.h"
#include "ui/menu/screens/results_eat_it/results_eat_it.h"
#include "ui/menu/screens/results_time_attack/results_time_attack.h"
#include "ui/menu/screens/results_trial99/results_trial99.h"
#include "ui/menu/screens/results_free_run/results_free_run.h"
#include "ui/menu/screens/results_gp_standings/results_gp_standings.h"

namespace kamata::ui::menu {

namespace {

// The modes the dispatcher's switch (`0x274018`: cases 0 to 6) has no case for: the demo, 8, and a word no writer produces (7, 9, a negative one). The game's answer is its initial 0, which the results handler
// `0x212DA8` takes in its default clause (`0x1DC0130` = 0): nothing happens, the results go on. Proved unreachable from the game's code: `0x274018` has one caller, `0x212DA8` (the flow's handler 0x20002); the flow reaches
// 0x20002 only from the race handler `0x212748` (time up, the second end, the replay's end), and the race's start `0x212098` (handler 0x20000) sends mode 8 to the demo's handler (`0x218FA8`, then 0x20005, which ends by
// 0x50001 or 0x50002 and never by 0x20002) and every other mode but 0 to 6 has no writer (`docs/research/k6-modes.md` 1). So the refusal is not a gap and no walk can reach it.
MenuResult refuseModeWithoutResults() { return MenuResult{}; }

}  // namespace

MenuResult stepResultsOfMode(MenuKit& kit, std::size_t row, std::uint32_t modeWord) {
  switch (core::raceModeOfWord(static_cast<std::int32_t>(modeWord)).value_or(core::RaceMode::Demo)) {
    case core::RaceMode::GrandPrix: return stepResultsGpStandings(kit, row);   // the handler keeps no pool of its own: the menu block holds its words
    case core::RaceMode::FreeRun: return stepResultsFreeRun(kit, row);
    case core::RaceMode::TwoPlayers: return stepResultsTwoPlayers(kit, row);
    case core::RaceMode::Duel: return stepResultsDuel(kit, row);
    case core::RaceMode::NinetyNineTrial: return stepResultsTrial99(kit, row);
    case core::RaceMode::PacMan: return stepResultsEatIt(kit, row);
    case core::RaceMode::TimeAttack: return stepResultsTimeAttack(kit, row);
    case core::RaceMode::Demo: break;   // the demo and the preview end without results; a word no writer produces ends here too
  }
  return refuseModeWithoutResults();
}

MenuResult stepResultsDispatch(MenuKit& kit, std::size_t row) {
  const std::uint32_t mode = kit.state().outside[outside_word::kRaceMode];
  auto& calls = kit.context().frame.calls;
  const std::size_t before = calls.size();
  kit.drawState(0x27404C, {1, 6, 0x40, 1, 0, 0, 1, 2});
  const MenuResult result = stepResultsOfMode(kit, row, mode);
  if (result.kind == MenuResultKind::Unported) {   // an unported tick draws nothing (the registry's contract): the calls made so far are withdrawn
    calls.resize(before);
    return result;
  }
  kit.drawState(0x274108, {1, 6, 0x40, 1, 0, 0, 0, 2});
  return result;
}

}  // namespace kamata::ui::menu
