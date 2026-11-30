#pragma once
// The demo race of the attract as a screen of the flow (docs/behaviour/flow.md 5.1, register D541): `host::RaceSession` of the demo (mode 8) behind `flow::Screen`. The flow knows the pad's Start and the end of a
// screen; the session knows the race; this host-side adapter is the one place that knows both, as `TitleFlowScreen` is for the title. A step is one tick of the demo race (`RaceSession::stepDemo`); the screen is done
// when the demo is over (its clock, 7,200 ticks) or Start is held, and then the race starts over from its start state for the next entry. The picture is the facts of the last two ticks, which the loop builds a frame
// of (`RacePicture`). The library's random stream goes into the session at the first tick and its state comes back after each tick, so the run has one stream (flow.md 5.5).
#include <cstdint>

#include "flow/screen.h"
#include "host/demo_source.h"
#include "host/race_session.h"
#include "host/race_picture.h"

namespace kamata::host {

class DemoFlowScreen final : public flow::Screen, public RacePictureSource {
 public:
  // `source` holds the demo race in place (fresh, no tick run) and chooses the next one; it outlives the screen. The screen reads the session through it at every tick: a replaced demo is the source's pointer exchange.
  explicit DemoFlowScreen(DemoSource& source) : source_(source) {}

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return exit_; }
  // Whether the demo's ticks render a sound block of their own (K8 A2: the source has a sound), so that the screens' music writes none in them.
  bool rendersSound() const { return source_.demosHaveSound(); }
  RacePicture race() const override { return {.previous = &source_.session().previous(), .current = &source_.session().current(), .frames = &source_.frames(), .scene = SceneId::Demo}; }

 private:
  flow::ScreenStatus finish(flow::ScreenExit exit);

  DemoSource& source_;
  flow::ScreenExit exit_ = flow::ScreenExit::Next;
  std::uint32_t ticks_ = 0;   // the ticks of this entry so far
  bool restartFailed_ = false;   // the race could not start over: every later entry ends at once
};

}  // namespace kamata::host
