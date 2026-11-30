#pragma once
// The game's Replay of the race that finished, as a screen of the flow (K6 H1c, D1126): its first tick is the results' choice (`RaceStage::startReplay`), the others the replay handler's over the controls, with Start masked
// until it has been let go (the Start that chose is not the player's skip) and Escape as the Start press, as in the race. Done (exit `Replay`: back to the results) when the replay is over; a tick the simulation refuses ends the
// run with the cause in `RaceFailure`, as the race screen's does. The picture is the race's own, with the game's overlay over it when one is lent (`useOverlay`).
#include "flow/screen.h"
#include "host/player_races.h"
#include "host/race_controls.h"
#include "host/race_failure.h"
#include "host/race_picture.h"
#include "host/start_mask.h"

namespace kamata::host {

class GameReplayOverlay;

class ReplayFlowScreen final : public flow::Screen, public RacePictureSource {
 public:
  ReplayFlowScreen(PlayerRaces& races, const RaceControls& controls, RaceFailure& failure) : races_(races), controls_(controls), failure_(failure) {}
  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return flow::ScreenExit::Replay; }
  RacePicture race() const override;

  // K8 RP: the game's replay overlay (`GameReplayOverlay`), started with the replay and stepped after every replay tick, its last too (`0x216620` calls `0x25F870` before it writes the results' handler word),
  // as the handler calls it. Null (the default): the replay draws the race alone. Not owned.
  void useOverlay(GameReplayOverlay* overlay) { overlay_ = overlay; }

 private:
  PlayerRaces& races_;
  const RaceControls& controls_;
  RaceFailure& failure_;
  StartMask mask_;
  GameReplayOverlay* overlay_ = nullptr;
};

}  // namespace kamata::host
