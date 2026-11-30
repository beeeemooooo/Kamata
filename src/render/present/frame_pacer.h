#pragma once
// What a frame loop needs of a presenter for the timing alone (docs/behaviour/render-present.md 3): wait for the next picture and decide it, and hand the finished picture over. No
// graphics API: the loop of a race (host/race_loop.h) holds this, and `Presenter` adds the target the picture is drawn into.
#include "render/present/plan/pacer.h"

namespace kamata::render {

class FramePacer {
 public:
  virtual ~FramePacer() = default;

  // Blocks until the next picture should be started (a waitable swap chain, the pacer's own wait, nothing in deterministic mode), then decides it.
  virtual FrameTiming beginFrame() = 0;
  // The picture is recorded and submitted: hand it to the display.
  virtual void endFrame() = 0;
  // The loop was idle (no input focus, a minimised window: no picture was timed and no tick stepped) and goes on: the time that passed is not the pacer's to count, so the next picture starts a tick
  // afresh (docs/behaviour/race-flow-host.md 5: the race is as it was on refocus, not advanced). The default does nothing: a pacer on a counter clock has no time to forget.
  virtual void resume() {}
};

}  // namespace kamata::render
