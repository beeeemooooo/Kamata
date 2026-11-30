#include "host/cinematic_flow_screen.h"

namespace kamata::host {

namespace {

// The stream is ready in the tick the set-up first asks (the poll stays true, D900) and the library's random stream is the flow's.
class FlowServices final : public ui::CinematicServices {
 public:
  explicit FlowServices(core::LibraryRandomStream& random) : random_(random) {}
  bool streamReady() override { return true; }
  core::LibraryRandomStream& random() override { return random_; }

 private:
  core::LibraryRandomStream& random_;
};

}  // namespace

// Shot 37's rings draw from the library's stream (cinematic.md 4.2); the next screen continues from the state the cinematic leaves.
flow::ScreenStatus CinematicFlowScreen::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  if (!screen_) screen_.emplace(plan_);
  FlowServices services(context.random);
  ui::CinematicInput pad;
  pad.start = input.start;
  pad.viewBack = input.l1;   // L1 takes the view back, R1 on (cinematic.md 2.4)
  pad.viewNext = input.r1;
  pad.fieldOffset = (ticks_++ & 1u) != 0 ? 0u : 8u;   // the game's 0x346EC4 is 8 on its even ticks, and the screen's first tick is the game's 360 (docs/behaviour/cinematic.md 4.6)
  frame_ = screen_->step(pad, services);
  if (stream_ != nullptr) {
    for (const view::CinematicSound event : frame_.sounds) stream_->onStream(event);
  }
  if (!frame_.done()) return flow::ScreenStatus::Running;
  screen_.reset();   // the next entry starts again from the set-up
  ticks_ = 0;
  return flow::ScreenStatus::Done;
}

}  // namespace kamata::host
