#include "host/game_replay_overlay.h"

#include <cassert>

#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/replay_offer/replay_offer.h"

namespace kamata::host {

GameReplayOverlay::GameReplayOverlay(Parts parts) : parts_(parts) {
  const int row = ui::menu::findScreenByName("replay_offer");
  assert(row >= 0 && "the registry has the replay overlay");
  row_ = row < 0 ? 0 : static_cast<std::size_t>(row);
  picture_.layers = &parts_.layers;
  picture_.overlay = true;   // drawn over the race's frame, with no scene and no band
}

void GameReplayOverlay::start() {
  parts_.menus.startRaceSide(row_, ui::menu::replay_offer::resetCounter);
  shown_ = false;
}

// The handler word the screen sees is the results' (`stepRaceSide`): the overlay reads none, and both are race-side (the kit records the texture sends).
void GameReplayOverlay::step(const RaceSession::OverlayFacts& words, flow::ScreenContext& context) {
  ui::menu::RaceFacts facts;
  facts.lapCount = words.lapCount;
  facts.lapRecordCount = words.lap;   // `*0x1DBFD18` + 0x204
  facts.altRecordCount = words.lap;   // `*0x1DC0A28` + 0x204: the first player's car
  facts.secondRecordCount = words.secondLap;
  facts.player = words.winner;
  facts.playerRank = words.rank;
  facts.replayView = words.view;
  parts_.menus.stepRaceSide(row_, {}, words.raceMode, facts, context, MenuFlowScreen::RaceSideSound::None);
  parts_.layers.observe(parts_.menus.frame(), kLayerKeyReplayOverlay);
  picture_.frame = &parts_.menus.frame();
  shown_ = true;
}

}  // namespace kamata::host
