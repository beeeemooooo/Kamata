#pragma once
// (tests/: a fake of a screen, used by the tests only.) The stand-ins (docs/behaviour/flow.md 3) that hold a place until the real screen is ported (register D489; the debt ended when the title became the flow's screen, D522, and the class is now the tests' stand-in for a screen; the logo is the real
// `host::LogoFlowScreen` since D496): a screen that shows nothing, waits, and is done after a number of ticks or when the player presses Start. Neither draws or draws from the random stream.
#include <cstdint>

#include "flow/screen.h"

namespace kamata::flow {

class HoldScreen final : public Screen {
 public:
  static HoldScreen forTicks(std::uint64_t ticks) { return HoldScreen(ticks, false); }   // done on its `ticks`-th tick; Start does nothing
  static HoldScreen untilStart() { return HoldScreen(0, true); }                         // done on the first tick with Start held

  ScreenStatus step(const ScreenInput& input, ScreenContext&) override {
    ++stepped_;
    const bool done = untilStart_ ? input.start : stepped_ >= ticks_;
    return done ? ScreenStatus::Done : ScreenStatus::Running;
  }

 private:
  HoldScreen(std::uint64_t ticks, bool untilStart) : ticks_(ticks), untilStart_(untilStart) {}

  std::uint64_t ticks_;
  bool untilStart_;
  std::uint64_t stepped_ = 0;
};

}  // namespace kamata::flow
