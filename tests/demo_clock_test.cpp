// The demo wrapper's clock and fades (src/sim/demo_clock.h, docs/behaviour/flow.md 5.4): the white fade-in over the first 120 ticks, nothing until the clock passes 7,079, the black fade-out over
// the last 120 and the end at tick 7,200, and the press of Start that ends it at once. The values are those of the game's 0x21E968 calls with the fade drawn before the clock's step.
#include <array>
#include <cstdint>

#include "check.h"
#include "sim/demo_clock.h"
#include "sim/demo_sound_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// The step of tick `tick` (from 0) of a clock nobody presses Start for.
DemoClockStep tickAt(std::int32_t tick) {
  DemoClock clock;
  DemoClockStep step;
  for (std::int32_t t = 0; t <= tick; ++t) step = stepDemoClock(clock, false);
  return step;
}

void theWhiteFadeInRunsDownOverTheFirst120Ticks() {
  CHECK(tickAt(0).fade.alpha == 127 && tickAt(0).fade.colour == (std::array<std::uint8_t, 3>{255, 255, 255}));
  CHECK(tickAt(1).fade.alpha == 119 * 127 / 120);            // counter 119
  CHECK(tickAt(119).fade.alpha == 1);                        // counter 1
  CHECK(tickAt(120).fade.alpha == 0);                        // the state is "no fade" from the tick after
  CHECK(!tickAt(0).over && !tickAt(119).over && !tickAt(120).over);
}

void theDemoPlaysUntilTheClockPasses7079ThenFadesToBlack() {
  CHECK(tickAt(7078).fade.alpha == 0 && !tickAt(7078).over);
  CHECK(tickAt(7079).fade.alpha == 0 && !tickAt(7079).over);   // the clock passes 7,079 at the end of this tick: the fade-out is drawn from the next
  CHECK(tickAt(7080).fade.alpha == 0 && tickAt(7080).fade.colour == (std::array<std::uint8_t, 3>{0, 0, 0}));   // 127 - 120 * 127 / 120
  CHECK(tickAt(7081).fade.alpha == 127 - 119 * 127 / 120);
  CHECK(tickAt(7199).fade.alpha == 126 && tickAt(7199).over);   // counter 1: 127 - 127 / 120; the last tick
  CHECK(!tickAt(7198).over);
}

void theDemoIs7200TicksLong() {
  DemoClock clock;
  std::int32_t ticks = 0;
  while (!stepDemoClock(clock, false).over) ++ticks;
  CHECK(ticks + 1 == 7200 && clock.state == DemoClock::State::Over);
}

void aPressOfStartEndsItAtOnce() {
  DemoClock clock;
  for (int t = 0; t < 50; ++t) CHECK(!stepDemoClock(clock, false).over);
  CHECK(stepDemoClock(clock, true).over);
  DemoClock first;
  CHECK(stepDemoClock(first, true).over);   // even on the first tick
}

// The clock's calls on the sound (0x219070, demo_sound_stage.h; docs/status/k8/playtest-2.md 1): the ramps fade once, on the tick the demo turns from playing to its fade out (the tick index 7,079), and the
// sound ends once, on the tick the fade out's counter reaches 10 (110 ticks later); Start, which ends Kamata's demo at once, makes neither.
void theClockFadesTheRampsThenEndsTheSoundAtTheCounters10() {
  DemoClock clock;
  std::int32_t fades = 0, ends = 0, fadeTick = -1, endTick = -1;
  for (std::int32_t t = 0; t < 7200; ++t) {
    const DemoClock before = clock;
    stepDemoClock(clock, false);
    const DemoSoundCalls calls = demoSoundCalls(before, clock);
    if (calls.fadeRamps) {
      ++fades;
      fadeTick = t;
    }
    if (calls.endSound) {
      ++ends;
      endTick = t;
      CHECK(clock.counter == kDemoStopFade);
    }
  }
  CHECK(fades == 1 && fadeTick == 7079 && ends == 1 && endTick == 7079 + 110);
  DemoClock pressed;
  for (int t = 0; t < 200; ++t) stepDemoClock(pressed, false);
  const DemoClock before = pressed;
  stepDemoClock(pressed, true);
  const DemoSoundCalls calls = demoSoundCalls(before, pressed);
  CHECK(!calls.fadeRamps && !calls.endSound);
}

// The music player's preview (+0xC = 1): neither the clock's limit nor Start ends it; the player's -99 starts the fade out, the music stops at its count 10 (110 ticks on) and the demo ends 10 ticks later
// (the game measured: -99 at 4771, the music's stop at 4881, the menus' handler at 4891).
void thePreviewEndsOnlyAtThePlayersAnswer() {
  DemoClock clock;
  for (int t = 0; t < 8000; ++t) CHECK(!stepDemoClock(clock, t == 5000, DemoClockMode::Preview).over);
  CHECK(clock.state == DemoClock::State::Playing);
  beginDemoFadeOut(clock);
  CHECK(clock.state == DemoClock::State::FadeOut && clock.counter == kDemoFadeTicks);
  int stopAt = -1, overAt = -1;
  for (int t = 1; t <= kDemoFadeTicks && overAt < 0; ++t) {
    const DemoClock before = clock;
    const bool over = stepDemoClock(clock, false, DemoClockMode::Preview).over;
    if (demoFadeReached(before, clock, kDemoStopFade)) stopAt = t;
    if (over) overAt = t;
  }
  CHECK(stopAt == 110 && overAt == 120);
  beginDemoFadeOut(clock);   // an end already reached is left as it is
  CHECK(clock.state == DemoClock::State::Over);
}

}  // namespace

int main() {
  thePreviewEndsOnlyAtThePlayersAnswer();
  theClockFadesTheRampsThenEndsTheSoundAtTheCounters10();
  theWhiteFadeInRunsDownOverTheFirst120Ticks();
  theDemoPlaysUntilTheClockPasses7079ThenFadesToBlack();
  theDemoIs7200TicksLong();
  aPressOfStartEndsItAtOnce();
  return g_failures == 0 ? 0 : 1;
}
