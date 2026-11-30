#pragma once
// The game's replay overlay (K8 RP, docs/behaviour/menus/replay_offer.md): the screen RP (`0x25F870`), which the replay handler `0x216620` calls once a tick after the race's tick, stepped over the menus' own
// state (`MenuFlowScreen::stepRaceSide`, as the results are) and drawn over the replay's race through the race-side conversion the pause and the results use (none of them is up while the replay plays). Beside
// `GamePause` and `GameResults`: the replay's flow screen lends it the race's words and draws its picture; it owns the row, the layer key and the picture.
#include <cstddef>

#include "flow/screen.h"
#include "host/race_session.h"
#include "host/screen_picture.h"

namespace kamata::host {

class MenuFlowScreen;
class MenuLayers;

class GameReplayOverlay {
 public:
  struct Parts {
    MenuFlowScreen& menus;
    MenuLayers& layers;
  };
  explicit GameReplayOverlay(Parts parts);

  // The replay's start (`0x216408`): the overlay's counter to 0 (`0x25F868`) and no picture until its first step.
  void start();
  // One call of the overlay over the race's words as the replay's tick left them. It reads no pad and makes no sound: the pads are idle and the menus' sound is left alone (the race's sound writes the output).
  void step(const RaceSession::OverlayFacts& words, flow::ScreenContext& context);
  // The last step's picture, drawn over the race; null before the first step since `start`.
  const MenuScenePicture* picture() const { return shown_ ? &picture_ : nullptr; }

 private:
  Parts parts_;
  std::size_t row_ = 0;
  MenuScenePicture picture_;
  bool shown_ = false;
};

}  // namespace kamata::host
