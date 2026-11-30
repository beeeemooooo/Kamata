// The sounds of the start countdown's draw routine (src/sim/start_countdown_sound.h, docs/behaviour/start-countdown-sound.md): the clock, the four requests in order, the count's reset.
// The comparison with the game is the voice starts of the oracle's trace over r4 (BASELINES "K4 Q6"): a voice at ticks 402, 472, 532 and 602 with the levels the oracle has.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "sim/race_record.h"
#include "sim/start_countdown_sound.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

struct Recorder {
  std::vector<std::int32_t> ids;
  void requestSound(std::int32_t id) { ids.push_back(id); }
};

Race raceAtFrame(std::int32_t frame) {
  Race race{};
  race.gameMode = kModeRacing;
  race.frameCounter = frame;
  return race;
}

void theClockIsTheFrameCounterLessTheStartWhileTheRoutineDraws() {
  CHECK(startCountdownClock(raceAtFrame(kCountdownStartFrame)) == 0);          // the clock is 0: nothing
  CHECK(startCountdownClock(raceAtFrame(kCountdownStartFrame + 1)) == 1);
  CHECK(startCountdownClock(raceAtFrame(kCountdownStartFrame + 0x11A)) == 0x11A);
  CHECK(startCountdownClock(raceAtFrame(kCountdownStartFrame + 0x11B)) == 0);  // the routine ends at 0x11B
  Race idle = raceAtFrame(kCountdownStartFrame + 5);
  idle.gameMode = 0;                                                          // the game's mode must be above 0
  CHECK(startCountdownClock(idle) == 0);
}

void theFourSoundsAreAskedForAtTheirClocksOneAfterTheOther() {
  Recorder rec;
  StartCountdownSound sound{0};
  for (std::int32_t frame = 0; frame < 700; ++frame) {
    stepStartCountdownSound(raceAtFrame(frame), sound, rec);
    if (frame == kCountdownStartFrame + 0x28) CHECK(rec.ids == std::vector<std::int32_t>({0x12C}));
  }
  CHECK(rec.ids == std::vector<std::int32_t>({0x12C, 0x12D, 0x12E, 0x12F}));
  CHECK(sound.asked == 4);
}

void aSoundIsAskedForOnlyWhenTheCountIsAtItsTurn() {
  Recorder rec;
  StartCountdownSound sound{1};                                                      // the first is done: the clock 0x28 asks for nothing
  stepStartCountdownSound(raceAtFrame(kCountdownStartFrame + 0x28), sound, rec);
  CHECK(rec.ids.empty() && sound.asked == 1);
  stepStartCountdownSound(raceAtFrame(kCountdownStartFrame + 0x6E), sound, rec);
  CHECK(rec.ids == std::vector<std::int32_t>({0x12D}) && sound.asked == 2);
  sound.asked = 0;                                                                   // the 2 comes with the count at 0: no
  Recorder none;
  stepStartCountdownSound(raceAtFrame(kCountdownStartFrame + 0x6E), sound, none);
  CHECK(none.ids.empty() && sound.asked == 0);
}

void theFirstClockStartsTheCountAgain() {
  Recorder rec;
  StartCountdownSound sound{4};
  stepStartCountdownSound(raceAtFrame(kCountdownStartFrame + 2), sound, rec);
  CHECK(sound.asked == 4);
  stepStartCountdownSound(raceAtFrame(kCountdownStartFrame + 1), sound, rec);
  CHECK(sound.asked == 0 && rec.ids.empty());
}

}  // namespace

int main() {
  theClockIsTheFrameCounterLessTheStartWhileTheRoutineDraws();
  theFourSoundsAreAskedForAtTheirClocksOneAfterTheOther();
  aSoundIsAskedForOnlyWhenTheCountIsAtItsTurn();
  theFirstClockStartsTheCountAgain();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("start countdown sound tests passed\n");
  return 0;
}
