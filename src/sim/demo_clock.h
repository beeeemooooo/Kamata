#pragma once
// The demo wrapper's clock and fades (the game's 0x2191F8 with 0x219070; docs/behaviour/flow.md 5.4, demo-camera.md 8): a white fade-in over the first 120 ticks, the demo playing until its clock passes
// 0x1BA7 = 7,079, a black fade-out over 120 ticks, and the end: 7,200 ticks in all, or at once when the player presses Start. A pure step over a small record, held beside the state like the camera's; the fade is
// what the wrapper hands `0x21E968` (a colour and an alpha from 0 to 127 of the flyover's scale), so the view takes it through the flyover's own path.
#include <cstdint>

#include "sim/intro_fade.h"

namespace kamata::sim {

inline constexpr std::int32_t kDemoFadeTicks = kHandlerFadeTicks;   // 0x78 = 120: each fade's counter starts here
inline constexpr std::int32_t kDemoPlayLimit = 0x1BA7;        // the clock passes this (7,079) and the fade-out starts

struct DemoClock {
  enum class State : std::uint8_t { FadeIn, Playing, FadeOut, Over };   // the game's state word 0, 1, 2, 3
  State state = State::FadeIn;
  std::int32_t counter = kDemoFadeTicks;   // the fade's counter, counting down
  std::int32_t ticks = 0;                  // the clock (0x1DC0BF0): the ticks stepped
};

// What a tick of the clock says: the fade the wrapper draws in it and whether it is the demo's last tick.
struct DemoClockStep {
  IntroFade fade;
  bool over = false;
};

// One tick: the fade is drawn from the state **before** the clock's step (0x2191F8 calls `0x21E968` before `0x219070`); then the clock counts, the fades' counters run down (a fade-in that reaches 0 leaves "no fade",
// a fade-out that reaches 0 ends the demo) and the end test starts the fade-out when the clock has passed `kDemoPlayLimit`. `start` is the pad's Start button held: the tick is then the last, at once.
inline DemoClockStep stepDemoClock(DemoClock& clock, bool start) {
  DemoClockStep out;
  if (clock.state == DemoClock::State::FadeIn) out.fade = handlerFadeIn({255, 255, 255}, clock.counter);
  if (clock.state == DemoClock::State::FadeOut) out.fade = handlerFadeOut(clock.counter);
  ++clock.ticks;
  if (clock.state == DemoClock::State::FadeIn && --clock.counter == 0) clock.state = DemoClock::State::Playing;
  else if (clock.state == DemoClock::State::FadeOut && --clock.counter == 0) clock.state = DemoClock::State::Over;
  if (clock.state != DemoClock::State::FadeOut && clock.state != DemoClock::State::Over && clock.ticks > kDemoPlayLimit) {
    clock.state = DemoClock::State::FadeOut;
    clock.counter = kDemoFadeTicks;
  }
  out.over = start || clock.state == DemoClock::State::Over;
  return out;
}

}  // namespace kamata::sim
