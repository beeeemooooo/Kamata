#pragma once
// The results' award scenes reached with no race (playtest 4 O4, docs/status/k8/playtest-4-menus3d.md 6; the results scenes, docs/status/k8/results-scenes.md): the menus' state and the race's words the oracle's
// runs had when their results began, stepped through the results' own states with the player's controls. For the picture tool (`kamata --menus --shot T --shots ... --jump <scene>`, host/live/results_shot.h)
// and the tests; the window reaches the scenes by a race.
//   - `standings`: the Grand Prix's standings and points page of a won final round (run `pt4-trophy`: `MenuFlowScreen::putGrandPrixFinalRound` and `wonFinalRoundFacts`): the list 0xB, the loads 0xE, the page 0xF;
//   - `duel`: the Duel's winner page and medal (run `rs-duel-a`): the bank 0xB, the page 0xC;
//   - `duel-fifth`: the same against the fifth opponent (run `rs-duelfifth-a`: the opponent 4 and the record's class 4, so the medal is award model 7);
//   - `duel-lost`: the Duel's page of a lost race, second place, played to its end (run `rs-duellost-a`): the choice page 0xD;
//   - `eat-it`: the Eat It trophy (run `rs-eat-a`): the list 0xB, the loads 0xC, the scene 0xD;
//   - `trial99`: the 99 Trial's hundred-lap trophy (run `rs-trial-a`): the list 0xB, the loads 0xC, the scene 0xD.
#include <cstddef>
#include <cstdint>
#include <memory>

#include "core/outcome.h"
#include "flow/screen.h"
#include "host/control_state.h"
#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "host/menu_pad_driver.h"
#include "host/results_scene.h"
#include "host/screen_picture.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::host {

// The race's words the results read after the last round of class 0 finished first (the oracle's pokes: laps 0, the place 0; the lap word equals the mode's laps, so the round is finished).
ui::menu::RaceFacts wonFinalRoundFacts();

// The race's words of a scene's run at its results' first tick (the traces' blocks: the lap threshold `0x1DBFD0C`, the race's laps `0x1DC09FC`, the places, the opponent `0x1DBFCEC`).
ui::menu::RaceFacts resultsSceneFacts(ResultsScene scene);

// The race mode word the results' dispatcher reads for a scene.
std::uint32_t resultsSceneMode(ResultsScene scene);

class ResultsJump {
 public:
  // `menus` has run its first tick; it is primed here (the Grand Prix's words for `standings`, the race's start words for every scene). `layers`: the race-side conversion (`MenuSetup::data->pauseLayers`, what the
  // results are drawn through). Both outlive the jump. Fails, priming nothing, when the screens' registry has no results dispatcher.
  static core::Outcome<std::unique_ptr<ResultsJump>> make(MenuFlowScreen& menus, MenuLayers& layers, ResultsScene scene);

  // One tick of the results over the menus' state, with the player's `controls` (the Cross is NEXT or OK, the list's first item). Returns what the screen answered.
  ui::menu::MenuResult step(const ControlState& controls, flow::ScreenContext& context);

  // The tick's picture: the menus' calls through the race-side layers, a screen of its own on black.
  ScreenPicture picture() const { return &picture_; }
  // The results' state word after the last tick.
  std::uint32_t state() const;

 private:
  ResultsJump(MenuFlowScreen& menus, MenuLayers& layers, ResultsScene scene, std::size_t row);

  MenuFlowScreen& menus_;
  MenuLayers& layers_;
  std::size_t row_ = 0;
  std::uint32_t mode_ = 0;
  ui::menu::RaceFacts facts_;
  MenuPadDriver pads_;
  MenuScenePicture picture_;
};

}  // namespace kamata::host
