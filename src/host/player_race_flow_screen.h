#pragma once
// The player's race as a screen of the flow (race-flow-host.md 2 to 4; register D1040): one tick of the race in place each step, over the controls the lead-in sampled for the tick. At each entry it masks Start, hands the
// race the library's random state of the screens before it, and starts over; it turns Escape into the Start press that opens the pause, runs the game's pause (`RacePause`, given at construction) over the paused ticks (its answer is
// the tick's pause choice), and ends with the exit the race ended with: Finished (a finish or the time limit), Restart (the pause's retire: the next race is a fresh load) or Left (the pause's quit, or a race that failed: a tick the simulation refused, an input the source could not give, a race that cannot start, or a retire with nothing to load; the cause is then in `RaceFailure`, which ends the run). The race in place
// is `PlayerRaces`'s: it is replaced between entries. The picture is the race's own, with the game's pause over it while it is paused (`RacePicture::gameOverlay`).
#include <cstdint>
#include <optional>

#include "career/record.h"
#include "flow/screen.h"
#include "host/control_state.h"
#include "host/player_races.h"
#include "host/race_controls.h"
#include "host/race_failure.h"
#include "host/race_pause.h"
#include "host/race_picture.h"
#include "host/start_mask.h"

namespace kamata::host {

class PlayerRaceFlowScreen final : public flow::Screen, public RacePictureSource {
 public:
  // `failure` receives the cause of a race that failed (the lead-in shows it to the loop); `pause` is the race's pause (the game's, K8 H3: `RacePause`); both outlive the screen.
  PlayerRaceFlowScreen(PlayerRaces& races, const RaceControls& controls, RaceFailure& failure, RacePause& pause) : races_(races), controls_(controls), failure_(failure), pause_(pause) {}

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return exit_; }
  // The race in place as the facts of its last two ticks, and the game's pause while the race is paused.
  RacePicture race() const override;
  bool paused() const { return paused_; }
  // The career whose odometer the race's end moves (K8 H4: `0x2144C0` calls `0x24D008` with the first player's distance once a race, at a finish, a time-up, a retire or a quit; not in race modes 6 and 8, the function's own
  // test). Null (the default: a run with no career): nothing is moved. Not owned; it outlives the screen.
  void useRecord(career::Record* record) { record_ = record; }

 private:
  bool enter(flow::ScreenContext& context);   // false when the race cannot start
  flow::ScreenStatus leave(flow::ScreenExit exit);

  PlayerRaces& races_;
  const RaceControls& controls_;
  RaceFailure& failure_;
  StartMask mask_;
  RacePause& pause_;
  career::Record* record_ = nullptr;
  bool unportedNoted_ = false;
  bool entered_ = false;   // the first tick of this entry has been made
  bool paused_ = false;
  bool escapeHeld_ = false;
  flow::ScreenExit exit_ = flow::ScreenExit::Next;
};

}  // namespace kamata::host
