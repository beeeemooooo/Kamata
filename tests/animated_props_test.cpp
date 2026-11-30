// The animated props' choice (src/sim/animated_props.h, the original's `0x221770`, D65 and D170): which chain each of the two patches shows, from the race mode, the silence word, the race's track and the counter
// `0x334AC0` (`StartSignal::counter`). Over made-up words; the match against the game is by the oracle's counter (`v1_trace_lockstep` reads 0x334AC0) and the pictures (docs/formats/COURSE_MODEL.md 9).
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/animated_props.h"
#include "sim/start_signal.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr AnimatedPropsChoice kDefaults{0, 0};

void testChoice() {
  // The small patch: the frame is bits 3 to 5 of the counter, so one frame lasts 8 ticks and the eight repeat every 64; the big one is the track's picture.
  CHECK((animatedPropsChoice(0, 0, 0, 1) == AnimatedPropsChoice{1, 1}));    // the first tick of a race: counter 1, track 0
  CHECK((animatedPropsChoice(0, 0, 0, 7) == AnimatedPropsChoice{1, 1}));
  CHECK((animatedPropsChoice(0, 0, 0, 8) == AnimatedPropsChoice{2, 1}));
  CHECK((animatedPropsChoice(0, 0, 5, 63) == AnimatedPropsChoice{8, 6}));
  CHECK((animatedPropsChoice(0, 0, 13, 64) == AnimatedPropsChoice{1, 14}));
  CHECK((animatedPropsChoice(0, 0, 13, 64 * 1000 + 24) == AnimatedPropsChoice{4, 14}));
  // A negative counter (it never is one): the original adds 7 before its shift.
  CHECK((animatedPropsChoice(0, 0, 0, -1) == AnimatedPropsChoice{1, 1}) && (animatedPropsChoice(0, 0, 0, -9) == AnimatedPropsChoice{8, 1}));

  // The modes that animate: 0 to 2 and 4 to 6. The free run (3), the demo (8) and the words no writer makes show the defaults.
  for (std::int32_t mode : {0, 1, 2, 4, 5, 6}) CHECK((animatedPropsChoice(mode, 0, 2, 20) == AnimatedPropsChoice{3, 3}));
  for (std::int32_t mode : {3, 7, 8, 9, -1, 100}) CHECK(animatedPropsChoice(mode, 0, 2, 20) == kDefaults);
  // The silence word (the results, the pause: nonzero) turns both off; no music (-1) shows the defaults, and so does a track no race has (the original sends nothing there and keeps what was sent last).
  CHECK(animatedPropsChoice(0, 1, 2, 20) == kDefaults);
  CHECK(animatedPropsChoice(0, -5, 2, 20) == kDefaults);
  CHECK(animatedPropsChoice(0, 0, -1, 20) == kDefaults);
  CHECK(animatedPropsChoice(0, 0, 14, 20) == kDefaults && animatedPropsChoice(0, 0, 1000, 20) == kDefaults);
}

// The choice is always one of the 9 small and 15 big chains the props file holds (the ranges are the sim's: `kAnimatedSmallFrames`, `kAnimatedBigPictures`).
void testRange() {
  for (std::int32_t mode : {0, 3, 8}) {
    for (std::int32_t track : {-1, 0, 5, 13, 14}) {
      for (std::int32_t counter : {0, 1, 2, 9, 1000, 100000}) {
        const AnimatedPropsChoice shown = animatedPropsChoice(mode, 0, track, counter);
        CHECK(shown.smallFrame >= 0 && shown.smallFrame <= kAnimatedSmallFrames && shown.bigPicture >= 0 && shown.bigPicture <= kAnimatedBigPictures);
      }
    }
  }
}

// `0x221528` adds one after each call of the signal's state: the counter is the number of ticks it has run, from 0 at the course's load.
void testCounter() {
  StartSignal signal;
  CHECK(signal.counter == 0);
  StartSignalInput in;
  in.raceMode = kamata::core::RaceMode::GrandPrix;
  in.gameMode = 1;
  in.startNode = 100;
  in.lapThreshold = 3;
  in.nodeCount = 1000;
  in.node = 100;
  for (std::int32_t tick = 1; tick <= 200; ++tick) {
    in.clock = tick;
    stepStartSignal(signal, in);
    CHECK(signal.counter == tick);
  }
  in.raceMode = kamata::core::RaceMode::Demo;   // the state's own mode test does not stop the add
  stepStartSignal(signal, in);
  CHECK(signal.counter == 201);
}

}  // namespace

int main() {
  testChoice();
  testRange();
  testCounter();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("animated props: all checks passed\n");
  return 0;
}
