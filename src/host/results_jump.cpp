#include "host/results_jump.h"

#include "core/race_mode.h"
#include "ui/menu/machine/menu_screen.h"

namespace kamata::host {

namespace {

std::uint32_t modeWord(core::RaceMode mode) { return static_cast<std::uint32_t>(core::word(mode)); }

}  // namespace

ui::menu::RaceFacts wonFinalRoundFacts() {
  ui::menu::RaceFacts facts;
  facts.lapCount = 0;          // 0x1DBFD0C: poked to 0
  facts.modeSub = 1;           // laps plus one: the lap word equals the mode's laps, the round is finished
  facts.position = 0;          // 0x1DBFD14: poked to 0
  facts.finishPosition = 0;    // 0x1DC09F4: poked to 0, the first place
  return facts;
}

ui::menu::RaceFacts resultsSceneFacts(ResultsScene scene) {
  ui::menu::RaceFacts facts = wonFinalRoundFacts();   // every run poked the threshold and the places to 0
  switch (scene) {
    case ResultsScene::Standings: break;
    case ResultsScene::DuelWin:        // rs-duel-a at 5684: the race's laps 1 (the lap word poked to 1), opponent 0, course 4, time 0x13
      facts.opponent = 0;
      facts.course = 4;
      facts.raceTime = 0x13;
      break;
    case ResultsScene::DuelFifthWin:   // rs-duelfifth-a at 5684: rs-duel-a's words with the opponent poked to 4 (`0x1DBFCEC`)
      facts.opponent = 4;
      facts.course = 4;
      facts.raceTime = 0x13;
      break;
    case ResultsScene::DuelLost:       // rs-duellost-a at 5684: rs-duel-a's words with the places poked to 1 (`0x1DBFD14`, `0x1DC09F4`): the second place, the race played to its end
      facts.opponent = 0;
      facts.course = 4;
      facts.raceTime = 0x13;
      facts.position = 1;
      facts.finishPosition = 1;
      break;
    case ResultsScene::EatItWin:       // rs-eat-a at 5284: the race's laps 4 (the lap word poked to 4: three laps run), course 2, time 0x1E
      facts.modeSub = 4;
      facts.course = 2;
      facts.raceTime = 0x1E;
      break;
    case ResultsScene::TrialHundred:   // rs-trial-a at 5284: the race's laps 100 (the lap word poked to 0x64), course 0, time 0x1B
      facts.modeSub = 100;
      facts.course = 0;
      facts.raceTime = 0x1B;
      break;
  }
  return facts;
}

std::uint32_t resultsSceneMode(ResultsScene scene) {
  switch (scene) {
    case ResultsScene::Standings: return modeWord(core::RaceMode::GrandPrix);
    case ResultsScene::DuelWin:
    case ResultsScene::DuelFifthWin:
    case ResultsScene::DuelLost: return modeWord(core::RaceMode::Duel);
    case ResultsScene::EatItWin: return modeWord(core::RaceMode::PacMan);
    case ResultsScene::TrialHundred: return modeWord(core::RaceMode::NinetyNineTrial);
  }
  return 0;
}

core::Outcome<std::unique_ptr<ResultsJump>> ResultsJump::make(MenuFlowScreen& menus, MenuLayers& layers, ResultsScene scene) {
  using Result = core::Outcome<std::unique_ptr<ResultsJump>>;
  const int row = ui::menu::findScreenByName("results_dispatch");
  if (row < 0) return Result::failure("the screens' registry has no results dispatcher (results_dispatch): the results' scenes cannot be reached");
  return Result::success(std::unique_ptr<ResultsJump>(new ResultsJump(menus, layers, scene, static_cast<std::size_t>(row))));
}

ResultsJump::ResultsJump(MenuFlowScreen& menus, MenuLayers& layers, ResultsScene scene, std::size_t row)
    : menus_(menus), layers_(layers), row_(row), mode_(resultsSceneMode(scene)), facts_(resultsSceneFacts(scene)) {
  picture_.layers = &layers_;
  picture_.overlay = false;
  if (scene == ResultsScene::Standings) {
    menus_.putGrandPrixFinalRound();
  } else {
    if (scene == ResultsScene::DuelFifthWin) menus_.putRecordClass(4);   // rs-duelfifth-a's poke of the duel class: the fifth class's medal
    menus_.startRaceWords();   // the other modes' runs read none of the Grand Prix's words: the race's start words only
  }
  menus_.putSettledFades();   // the menus' first tick stepped the entering fade; the oracle's results start with none under way (a lost Duel's page selects EXIT at its fade's first step)
  menus_.beginRaceSide();
}

ui::menu::MenuResult ResultsJump::step(const ControlState& controls, flow::ScreenContext& context) {
  flow::ScreenInput input;
  input.pads = pads_.step(std::optional<ControlState>(controls));
  const ui::menu::MenuResult result = menus_.stepRaceSide(row_, input.pads, mode_, facts_, context);
  picture_.frame = &menus_.frame();
  layers_.observe(menus_.frame(), kLayerKeyResults);
  return result;
}

std::uint32_t ResultsJump::state() const { return menus_.state().block[ui::menu::word::kState]; }

}  // namespace kamata::host
