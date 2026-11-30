#include "host/replay_flow_screen.h"

#include <optional>

#include "host/game_replay_overlay.h"

namespace kamata::host {

RacePicture ReplayFlowScreen::race() const {
  RaceStage& stage = races_.stage();
  // Before the first Replay of the race has made a tick (the tick the results hand over to it) the session's facts are still the race's last, HUD and all (playtest 2 B): a picture of nothing, as
  // `0x216408`'s first tick draws nothing. (Before a later Replay they are the last one's, which has no HUD.)
  static const view::FrameFacts kNothing{};
  if (stage.replayTicks() == 0) return {.previous = &kNothing, .current = &kNothing, .frames = &stage.frames(), .scene = SceneId::Race};
  return {.previous = &stage.session().previous(), .current = &stage.session().current(), .frames = &stage.frames(), .scene = SceneId::Race,
          .gameOverlay = overlay_ != nullptr ? overlay_->picture() : nullptr};
}

flow::ScreenStatus ReplayFlowScreen::step(const flow::ScreenInput&, flow::ScreenContext& context) {
  RaceStage& stage = races_.stage();
  std::optional<ControlState> live = controls_.controls();
  TickResult result;
  const bool entry = !stage.session().replayPlaying();
  if (entry && stage.devWon()) return flow::ScreenStatus::Done;   // a race won with the developer's key (D2013) has no replay: back to the results at once
  if (entry) {   // the entry: the results' choice is the first tick (the cars go back to the race's start), made with idle pads, and Start is masked until it has been let go
    mask_.arm();
    result = stage.startReplay(std::nullopt);
    if (overlay_ != nullptr) overlay_->start();   // `0x216408`'s `0x25F868`: the overlay starts from its first tick
  } else {
    if (live) {
      *live = mask_.apply(*live);
      if (live->escape) live->start = true;   // Escape is the Start press that ends the replay's fade, as it pauses the race (register D1051)
    }
    result = stage.tickReplay(live);
  }
  if (result.kind == TickKind::BadInput || result.kind == TickKind::Refused) {
    failure_.set("the replay ended: " + result.message);
    return flow::ScreenStatus::Done;
  }
  if (!entry && overlay_ != nullptr) overlay_->step(stage.session().overlayFacts(), context);   // every tick of the replay handler, its last too
  return result.kind == TickKind::Ended || !stage.session().replayPlaying() ? flow::ScreenStatus::Done : flow::ScreenStatus::Running;
}

}  // namespace kamata::host
