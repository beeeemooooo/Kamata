// The start signal's state (src/sim/start_signal.h, the original's `0x2210C8`, docs/behaviour/course-draw-passes.md 9.2) over made-up inputs: the lamps' fades, the countdown's message ids, the first lap's
// and the roadside signs' choices. The match against the game's own words is by the picture (fields 2955 to 3115 of the owner's race: the board shows 3, then GO!, the red lamp is lit, then the green).
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/sim_fault.h"
#include "sim/start_signal.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

StartSignalInput racing(std::int32_t clock) {
  StartSignalInput in;
  in.raceMode = kamata::core::RaceMode::GrandPrix;
  in.gameMode = 1;   // neither before the race (0) nor after the green (2): the clock decides
  in.clock = clock;
  in.startNode = 100;
  in.lapThreshold = 3;
  in.nodeCount = 1000;
  in.lap = 0;
  in.node = 100;
  return in;
}

}  // namespace

int main() {
  // The three seconds of the countdown: nothing on the board for the first four seconds, then 3, 2 and GO! (ids 7, 8 and 9), the red lamp lit up to the green's turn 13 ticks before the GO! second ends.
  StartSignal s;
  for (std::int32_t clock = 0; clock < 240; ++clock) stepStartSignal(s, racing(clock));
  CHECK(s.message == -1 && s.light == 0 && s.redFade == 0x80 && s.greenFade == 0x10 && s.yellowFade == 0);   // the red fades up by 10 a tick: full after 13 ticks
  stepStartSignal(s, racing(240));
  CHECK(s.message == 7);
  for (std::int32_t clock = 241; clock < 300; ++clock) stepStartSignal(s, racing(clock));
  CHECK(s.message == 7);
  stepStartSignal(s, racing(300));
  CHECK(s.message == 8);
  for (std::int32_t clock = 301; clock < 360; ++clock) stepStartSignal(s, racing(clock));
  stepStartSignal(s, racing(360));
  CHECK(s.message == 9 && s.light == 0 && s.redFade == 0x80);
  for (std::int32_t clock = 361; clock < 407; ++clock) stepStartSignal(s, racing(clock));
  CHECK(s.light == 0);
  stepStartSignal(s, racing(407));   // (clock + 13) / 60 - 4 is above 2: the light turns green while the board still says GO!
  CHECK(s.light == 1 && s.message == 9 && s.redFade == 0x80 - 2 && s.greenFade == 0x10 + 10);
  for (std::int32_t clock = 408; clock < 420; ++clock) stepStartSignal(s, racing(clock));
  CHECK(s.greenFade == 0x80 && s.redFade == 0x80 - 2 * 13);

  // Past the countdown on the first lap (the car's lap is 0) the board shows 10 and the light stays green; the sign at the start line is 0xC.
  stepStartSignal(s, racing(420));
  CHECK(s.message == 10 && s.light == 1);
  StartSignalInput atLine = racing(500);
  atLine.node = 100 - 951;   // the distance is start - node = 951, the window 0x30 to 0x32 nodes before the lap's end (n = 1000)
  stepStartSignal(s, atLine);
  CHECK(s.sign == 0xC && s.lastSign == -1);

  // The roadside sign off the first lap: a sign is chosen in the window before the lap's end by the car's rank (0x12 from the sixth); chosen again after the middle of the lap clears it, it is raised by one
  // when it repeats the last (so the ids reach 0x13).
  StartSignal roadsideSign;
  StartSignalInput lap2 = racing(2000);
  lap2.lap = 2;
  lap2.rank = 8;
  lap2.node = 100 - 951;   // the window
  stepStartSignal(roadsideSign, lap2);
  CHECK(roadsideSign.sign == 0x12 && roadsideSign.lastSign == 0x12);
  StartSignalInput middle = lap2;
  middle.node = 100 - 500;   // the middle of the lap clears the sign
  stepStartSignal(roadsideSign, middle);
  CHECK(roadsideSign.sign == -1);
  stepStartSignal(roadsideSign, lap2);
  CHECK(roadsideSign.sign == 0x13 && roadsideSign.lastSign == 0x13);

  // The first line crossed (lap 1) and more than 10 nodes on, the light is yellow and its lamp blinks between the floor and full; the board is off.
  StartSignalInput lap1 = racing(900);
  lap1.lap = 1;
  lap1.node = 100 - 20;   // 20 nodes past the line
  stepStartSignal(s, lap1);
  CHECK(s.light == 2 && s.message == -1);
  bool blinked = false;
  for (int i = 0; i < 200; ++i) {
    stepStartSignal(s, lap1);
    CHECK(s.yellowFade >= 0x10 && s.yellowFade <= 0x80);
    blinked = blinked || s.yellowFade != 0x10;
  }
  CHECK(blinked);

  // The state before the race starts (game state 0): red full, nothing else; at game state 2 the green is full.
  StartSignal before;
  StartSignalInput waiting = racing(0);
  waiting.gameMode = 0;
  stepStartSignal(before, waiting);
  CHECK(before.light == 0 && before.redFade == 0x80 && before.message == -1);
  waiting.gameMode = 2;
  stepStartSignal(before, waiting);
  CHECK(before.light == 1 && before.greenFade == 0x80 && before.redFade == 0x10 && before.message == 10);

  // A race mode the routine does not run in leaves yellow, no ids, and the fades at their floor.
  StartSignal other;
  StartSignalInput mode3 = racing(1000);
  mode3.raceMode = kamata::core::RaceMode::FreeRun;
  stepStartSignal(other, mode3);
  CHECK(other.light == 2 && other.message == -1 && other.sign == -1 && other.redFade == 0x10 && other.greenFade == 0x10);
  // The two-player race runs the routine as the one-player race does (its input is made from both players' cars: startSignalInputOf).
  StartSignal both, alone;
  StartSignalInput two = racing(1000);
  two.raceMode = kamata::core::RaceMode::TwoPlayers;
  StartSignalInput one = racing(1000);
  stepStartSignal(both, two);
  stepStartSignal(alone, one);
  CHECK(both.light == alone.light && both.message == alone.message && both.redFade == alone.redFade && both.greenFade == alone.greenFade);

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("start signal: ok\n");
  return 0;
}
