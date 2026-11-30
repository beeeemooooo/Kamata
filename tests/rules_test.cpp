// The race's rules (K3 S2, src/sim/checkpoint_stage.h, lap_times_stage.h, race_flow_stage.h, lap_clock.h): hand-worked cases for each branch the two recordings
// reach and for the refusals. The comparison with the game's own code is the lockstep of the rules (tests/v1/rules_lockstep.cpp); these run without the game.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "core/race_mode.h"
#include "sim/checkpoint_stage.h"
#include "sim/lap_clock.h"
#include "sim/lap_times_stage.h"
#include "sim/race_end_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/rules_view.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// The callees of the rules over plain values: a draw that counts, the requests it was asked for, and a player's car.
struct Callees {
  std::uint32_t nextDraw = 0;
  unsigned draws = 0, clutches = 0;
  std::vector<std::int32_t> requests;
  Car* player = nullptr;
  std::uint32_t draw() {
    ++draws;
    return nextDraw;
  }
  void requestSound(std::int32_t id) { requests.push_back(id); }
  unsigned extensionVoices = 0;
  void startExtensionVoice() { ++extensionVoices; }
  void engageClutches() { ++clutches; }
  unsigned marks = 0;
  void carsSoundTheirMarks() { ++marks; }
  Car& playerCar(std::int32_t) { return *player; }
  std::uint16_t pad = 0;
  std::int32_t exitCode = 0;
  std::uint16_t padWordOf(std::int32_t) { return pad; }
  void setExitCode(std::int32_t code) { exitCode = code; }
};
static_assert(RulesCallees<Callees>);

struct Fixture {
  Race race{};
  Car car{};
  RulesData data{};
  Callees callees;
  RulesView view() const { return {data, {1000, 100, true, {30, 60}}, 1.0f / 60.0f, 1.0f / 60.0f}; }
  Fixture() {
    callees.player = &car;
    race.lapThreshold = 3;
    race.playerCount = 1;
    race.carCount = 2;
    car.lap = 1;
  }
};

void theLapCountsUpWhenTheKeyReachesTheLapAndTheSectionsAtTheGates() {
  Car car{};
  const CheckpointWorld world{1000, 100, true, {30, 60}};
  car.lap = 1;
  car.segmentKey = 999;
  CHECK(stepCheckpoint(car, world) == 1 && car.lap == 1 && car.finishedLaps == 0 && car.standing == 0);
  car.segmentKey = 1000;  // the key reaches 1 x the ring: the second lap
  car.standing = 1;
  CHECK(stepCheckpoint(car, world) == 1 && car.lap == 2 && car.standing == 0 && car.otherStanding == 1 && car.finishedLaps == 1 && car.previousLap == 1);
  // a gate: the car was at node 29 and is at node 31, going forwards, with its segment changed
  car.segmentKey = 1500;
  car.previousNode = 29;
  car.node = 31;
  car.segmentChanged = 1;
  stepCheckpoint(car, world);
  CHECK(car.standing == 1 && car.otherStanding == 0);
  car.segmentChanged = 0;  // no change of segment, no crossing
  car.node = 61, car.previousNode = 59;
  stepCheckpoint(car, world);
  CHECK(car.standing == 1);
  car.segmentChanged = 1;  // the second gate
  stepCheckpoint(car, world);
  CHECK(car.standing == 2);
  stepCheckpoint(car, world);  // section 2 waits for the lap
  CHECK(car.standing == 2 && car.otherStanding == 2);
  // a car whose lap is not the one its key says (it was put back) does not count a gate
  car.standing = 0, car.lap = 5;
  car.previousNode = 29, car.node = 31;
  stepCheckpoint(car, world);
  CHECK(car.standing == 0);
}

void theShownTimeJittersInItsLastDigit() {
  CHECK(displayMilliseconds(60, 1.0f / 60.0f, 0) == 1000);
  CHECK(displayMilliseconds(60, 1.0f / 60.0f, 0x12345) == 1005);
  CHECK(displayMilliseconds(-60, 1.0f / 60.0f, 0) == -1000);
}

void aTickOfALapCountsFramesAndSumsTheLapTimes() {
  Fixture f;
  f.race.gameMode = 3;
  f.callees.nextDraw = 3;
  f.car.lap = 2;
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.lapFrames[1] == 1 && f.race.lapMilliseconds[1] == 16 + 3 && f.race.lapSums[0] == 19 && f.callees.draws == 1);
  f.race.lapFrames[1] = 0x34BBF;  // the counter stops at its cap
  stepPlayerLap(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.lapFrames[1] == 0x34BBF);
  f.race.gameMode = 4;  // after the race the laps stop counting
  const unsigned draws = f.callees.draws;
  stepPlayerLap(f.race, f.car, f.view(), f.callees);
  CHECK(f.callees.draws == draws);
}

void aNewLapMakesEveryCarSoundItsMarks() {
  Fixture f;
  f.race.gameMode = 3;
  f.car.segmentKey = 999;   // the key is short of the second lap: no new lap, no flag (0x2150E4 is after the early return)
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done && f.callees.marks == 0);
  f.car.segmentKey = 1000;  // the key reaches the ring: lap 2
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done && f.car.lap == 2 && f.callees.marks == 1);
}

void aPlayerWithoutTablesOrALapBeyondThemIsRefused() {
  Fixture f;
  f.car.padWord = 1;   // the second player of a race of one has no tables
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::NoPlayerTables);
  f.car.padWord = 0;
  f.race.gameMode = 3;
  f.car.lap = 101;
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::TableOverrun);
  f.race.playerCount = 2;   // two share the hundred laps: fifty each
  f.car.lap = 51;
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::TableOverrun);
}

// The two-player race (K6 M2): the second player's tables are the second half of the first's, its signs the next pair, and a section done in race mode 6 stamps the other player's table too.
void theSecondPlayerHasTablesOfItsOwn() {
  Fixture f;
  f.race.raceMode = 6;
  f.race.playerCount = 2;
  f.race.gameMode = 3;
  f.car.padWord = 1;
  f.car.lap = 2;
  f.car.segmentKey = 1500;
  f.race.signTimers[6] = 10;   // player 1's target sign
  f.race.signCountdown[1] = 5;
  CHECK(stepPlayerLap(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.lapFrames[50 + 1] == 1 && f.race.lapFrames[1] == 0 && f.race.lapMilliseconds[51] != 0);   // lap 2 is slot 1 of its half
  CHECK(f.race.lapSums[1] == f.race.lapMilliseconds[50] + f.race.lapMilliseconds[51] && f.race.lapSums[0] == 0);
  CHECK(f.race.signTimers[6] == 9 && f.race.signCountdown[1] == 4);
  CHECK(f.callees.draws == 1);
}

void aSectionDoneInTheTwoPlayerRaceStampsTheOtherPlayersTableToo() {
  Fixture f;
  f.race.raceMode = 6;
  f.race.playerCount = 2;
  f.race.raceClock = 800;
  f.callees.nextDraw = 2;
  Car first{};
  first.lap = 1;
  first.standing = 1;
  first.otherStanding = 0;
  first.previousLap = 1;
  first.padWord = 0;
  CHECK(stepSectionDone(f.race, first, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.sectionStamps[0] == -800 && f.race.sectionStamps[150] == 800 && f.race.signCountdown[0] == kSignTicks);   // its own stamp is the negative clock (the first to cross), the other table has the clock
  f.race.raceClock = 1000;
  Car second = first;
  second.padWord = 1;
  CHECK(stepSectionDone(f.race, second, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.sectionStamps[150] == 800 && f.race.sectionStamps[0] == 1000 && f.race.signTimers[2] == displayMilliseconds(1000 - 800, 1.0f / 60.0f, 2) && f.race.signCountdown[1] == kSignTicks);
}

void aComputerCarsSectionStampsEachPlayersTable() {
  Fixture f;
  f.race.raceMode = 6;
  f.race.playerCount = 2;
  f.race.raceClock = 500;
  f.race.sectionStamps[0] = -100;
  f.race.sectionStamps[150] = -200;
  f.callees.nextDraw = 2;
  f.car.lap = 1, f.car.standing = 0, f.car.segmentKey = 500, f.car.segmentChanged = 1, f.car.previousNode = 29, f.car.node = 31;   // past the first gate, as in the one-player test below
  CHECK(stepCarSections(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.sectionStamps[0] == 500 && f.race.sectionStamps[150] == 500);
  CHECK(f.race.signTimers[1] == -displayMilliseconds(-100 + 500, 1.0f / 60.0f, 2) && f.race.signTimers[3] == -displayMilliseconds(-200 + 500, 1.0f / 60.0f, 2) && f.callees.draws == 2);
  CHECK(f.race.signTimers[5] == kSignTicks && f.race.signTimers[7] == kSignTicks);
}

void theTwoPlayerWinnerIsTheOneNotBehind() {
  Race race{};
  race.finishRank[0] = 0, race.finishRank[1] = 1;
  CHECK(twoPlayerWinner(race) == 0);
  race.finishRank[0] = 1, race.finishRank[1] = 0;
  CHECK(twoPlayerWinner(race) == 1);
  race.finishRank[0] = race.finishRank[1] = 0;   // equal places: the second player (the original's `<=`)
  CHECK(twoPlayerWinner(race) == 1);
}

void theFinishAsksForModeFourOnceAndSpeaksByThePlace() {
  Fixture f;
  f.race.gameMode = 3;
  f.car.lap = 4;  // past the three laps
  f.car.rank = 0;
  f.data.finishRankLimit = 4;
  f.race.modeSeen = 3;
  stepPlayerLap(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.modeSeen == 4 && f.race.modeWait == 0xF0 && f.race.finishRank[0] == 0);
  CHECK(f.race.finishLap[0] == 4 && f.race.finishKey[0] == static_cast<std::int32_t>(f.car.trackKey) && f.callees.exitCode == kExitFinished);
  CHECK(!f.callees.requests.empty() && f.callees.requests.front() == 0x13A);  // the winner's voice
  f.race.modeWait = 7;
  stepPlayerLap(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.modeWait == 7);  // already asked for: not again
  CHECK(lap_times_detail::finishVoice(1, 4) == 0x13B && lap_times_detail::finishVoice(1, 2) == 0x10E && lap_times_detail::finishVoice(3, 4) == 0x10E && lap_times_detail::finishVoice(4, 4) == 0x13C);
}

// 0x2144C0 beyond the place (race-flow.md 3): the signs 4 to 7 are cleared and the car takes the pad word in both halves of its word.
void theEndOfTheRaceClearsTheSignsAndHandsOverThePad() {
  Fixture f;
  f.race.gameMode = 3;
  f.race.modeSeen = 3;
  f.car.lap = 5;
  f.car.trackKey = 777;
  f.callees.pad = 0x1234;
  for (std::size_t k = 0; k < 8; ++k) f.race.signTimers[k] = 9;
  stepFinish(f.race, f.callees);
  CHECK(f.race.finishLap[0] == 5 && f.race.finishKey[0] == 777 && f.car.pulsePlanned == 0x12341234u);
  CHECK(f.race.signTimers[3] == 9 && f.race.signTimers[4] == 0 && f.race.signTimers[7] == 0);
  f.car.pulsePlanned = 1;
  stepFinish(f.race, f.callees);
  CHECK(f.car.pulsePlanned == 1);  // already ended: nothing again
}

// The handler's time-up check (race-flow.md 1): the limit at 0 below mode 4 ends the race with `failed` and the time-up word, once.
void theTimeLimitEndsTheRace() {
  Fixture f;
  f.race.gameMode = 3;
  f.race.modeSeen = 3;
  f.race.timeLimit = 1;
  stepTimeUp(f.race, f.callees);
  CHECK(f.race.failed == 0 && f.callees.exitCode == 0);
  f.race.timeLimit = 0;
  stepTimeUp(f.race, f.callees);
  CHECK(f.race.failed == 1 && f.race.modeSeen == 4 && f.race.modeWait == kResultsWait && f.callees.exitCode == kExitTimeUp);
  f.callees.exitCode = 0;
  stepTimeUp(f.race, f.callees);
  CHECK(f.callees.exitCode == 0);  // modeSeen is 4 already
}

// Race mode 2's second ending (race-flow.md 1; not recorded): the first player's lap 0 and the two car words that agree and differ from the course's direction.
void raceModeTwoEndsWhenTheCarWordsAgree() {
  Fixture f;
  f.race.raceMode = kamata::core::word(kamata::core::RaceMode::TimeAttack);
  f.race.gameMode = kModeRacing;
  f.race.modeSeen = kModeRacing;
  f.race.timeLimit = 100;
  f.race.reverse = 1;
  f.car.lap = 0;
  f.car.facingAlong = 0;
  f.car.movingAlong = 0;
  stepTimeUp(f.race, f.callees);
  CHECK(f.race.failed == 1 && f.callees.exitCode == kExitTimeUp);  // 0 == 0 and 0 != 1
  Fixture g;
  g.race = f.race;
  g.race.failed = 0;
  g.race.modeSeen = kModeRacing;
  g.car.lap = 1;
  stepTimeUp(g.race, g.callees);
  CHECK(g.race.failed == 0 && g.callees.exitCode == 0);  // a lap in progress
  g.car.lap = 0;
  g.car.movingAlong = 1;  // equals the course's direction word
  stepTimeUp(g.race, g.callees);
  CHECK(g.race.failed == 0);
}

// A zero from the table is a limit of zero, not "no limit" (0x213D58 stores the byte times 60; only the modes 3 and 8 store -1): the race ends at its first tick, as the original's does.
void aLimitOfZeroEndsTheRaceAndMinusOneNever() {
  Fixture f;
  f.race.gameMode = kModeFlyover;
  f.race.modeSeen = kModeFlyover;
  f.race.timeLimit = 0;
  stepTimeUp(f.race, f.callees);
  CHECK(f.race.failed == 1 && f.callees.exitCode == kExitTimeUp);
  Fixture g;
  g.race.timeLimit = -1;  // no limit
  stepTimeUp(g.race, g.callees);
  CHECK(g.race.failed == 0 && g.callees.exitCode == 0);
}

// The frame handler counts the wait word down while it is positive, and only then.
void theWaitCountsDown() {
  Race race{};
  race.modeWait = 2;
  countModeWait(race);
  countModeWait(race);
  countModeWait(race);
  CHECK(race.modeWait == 0);
}

void theFlowTakesTheModeAskedForAndCountsDown() {
  Fixture f;
  askForCountdown(f.race);
  CHECK(f.race.modeSeen == kModeCountdown && f.race.frameCounter == kCountdownStartFrame);
  stepRaceFlow(f.race, f.view(), f.callees);  // takes the mode asked for
  CHECK(f.race.gameMode == kModeCountdown && f.race.frameCounter == kCountdownStartFrame + 1 && f.race.raceClock == 1 && f.race.worldCount == 0);
  while (f.race.gameMode == kModeCountdown) stepRaceFlow(f.race, f.view(), f.callees);
  CHECK(f.race.gameMode == kModeStart && f.race.frameCounter == kRaceStartFrame + 1 && f.callees.clutches == 1 && f.race.modeWait == 4);
  f.race.timeLimit = 100;
  f.callees.nextDraw = 1;
  stepRaceFlow(f.race, f.view(), f.callees);  // mode 2 to 3: the limit counts down in modes 2 to 4
  CHECK(f.race.gameMode == kModeRacing && f.race.timeLimit == 99 && f.race.timeShown == displayMilliseconds(99, 1.0f / 60.0f, 1));
  f.race.padsHeld = 1;  // paused: nothing moves
  const std::int32_t frame = f.race.frameCounter;
  stepRaceFlow(f.race, f.view(), f.callees);
  CHECK(f.race.frameCounter == frame);
  f.race.padsHeld = 0;
  f.race.timeLimit = 0;
  stepRaceFlow(f.race, f.view(), f.callees);
  CHECK(f.race.timeShown == 0 && f.race.timeLimit == 0);
}

void theRecordingFollowsTheMode() {
  Race race{};
  race.playerCount = 1;
  race.gameMode = kModeStart;
  stepRecordingMode(race);
  CHECK(race.inputMode == kInputRecording && race.recordingLimit == kOnePlayerRecordingLimit && race.recordedPlayers == 0);
  race.recordingLimit = 2;
  stepRecordingClock(race);
  CHECK(race.recordingFrame == 1 && race.inputMode == kInputRecording);
  stepRecordingClock(race);  // the limit
  CHECK(race.recordingFrame == 2 && race.inputMode == kInputIdle && race.recordedFrames == 2);
  race.gameMode = kModeFinished;
  stepRecordingMode(race);
  CHECK(race.inputMode == kInputRecordingEnds);
  stepRecordingClock(race);
  CHECK(race.inputMode == kInputIdle);
  race.inputMode = kInputPlayback;
  race.recordedFrames = 2;
  race.playbackFrame = 0;
  stepRecordingClock(race);
  stepRecordingClock(race);
  CHECK(race.inputMode == kInputPlaybackEnds && race.playbackCount == 2);
}

void aComputerCarStampsThePlayersTableWhenASectionIsDone() {
  Fixture f;
  f.race.raceClock = 500;
  // lap 1, key 500 of 1000, going past the first gate (node 30) with its segment changed: section 0 is done
  const auto atTheGate = [](Car& car) {
    car.lap = 1, car.standing = 0, car.segmentKey = 500, car.segmentChanged = 1, car.previousNode = 29, car.node = 31;
  };
  atTheGate(f.car);
  f.race.sectionStamps[0] = -100;  // a stamp below zero is a time still to show
  f.callees.nextDraw = 2;
  CHECK(stepCarSections(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.car.standing == 1 && f.car.otherStanding == 0 && f.car.previousLap == 1);
  CHECK(f.race.sectionStamps[0] == 500 && f.race.signTimers[1] == -displayMilliseconds(-100 + 500, 1.0f / 60.0f, 2) && f.race.signTimers[5] == kSignTicks && f.callees.draws == 1);
  f.car.segmentChanged = 0;  // no gate passed: nothing is stamped
  f.race.sectionStamps[1] = 7;
  stepCarSections(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.sectionStamps[1] == 7 && f.race.sectionStamps[0] == 500);
  atTheGate(f.car);
  f.car.lap = 101, f.car.segmentKey = 100500;  // a lap beyond the tables
  f.race.lapThreshold = 200;
  CHECK(stepCarSections(f.race, f.car, f.view(), f.callees) == RulesOutcome::TableOverrun);
  atTheGate(f.car);
  f.race.playerCount = 3;
  CHECK(stepCarSections(f.race, f.car, f.view(), f.callees) == RulesOutcome::NoPlayerTables);
}

void aZoneIsEnteredAtItsFirstNodeAndLeftAtItsSecond() {
  Fixture f;
  f.data.zones[1] = {40, 20};
  f.data.zones[2] = {50, 50};  // equal nodes: none
  f.car.segmentChanged = 1;
  f.car.previousNode = 39, f.car.node = 41;
  CHECK(zoneEntered(f.car, f.view(), 0) == 2);
  f.car.previousNode = 49, f.car.node = 51;
  CHECK(zoneEntered(f.car, f.view(), 0) == 0);
  f.car.previousNode = 19, f.car.node = 21;
  CHECK(zoneEntered(f.car, f.view(), 2) == 1 && zoneEntered(f.car, f.view(), 1) == 0);
  f.car.segmentChanged = 0;
  CHECK(zoneEntered(f.car, f.view(), 2) == 0);
}

void aSectionDoneKeepsTheMarksAndSpans() {
  Fixture f;
  f.race.raceClock = 900;
  f.car.lap = 2, f.car.previousLap = 1, f.car.otherStanding = 1, f.car.standing = 2;
  f.race.lapMilliseconds[0] = 700;
  f.race.sectionMarks[0] = 300;
  f.race.sectionStamps[1] = 400;  // positive: a time to show
  f.callees.nextDraw = 1;
  CHECK(stepSectionDone(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.sectionMarks[1] == 700 && f.race.sectionSpans[1] == 400 && f.race.signCountdown[0] == kSignTicks);
  CHECK(f.race.signTimers[0] == displayMilliseconds(500, 1.0f / 60.0f, 1) && f.race.signTimers[4] == kSignTicks);
  f.race.sectionStamps[1] = 0;  // no stamp yet: the clock is kept, negated
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.sectionStamps[1] == -900);
}

// 0x2149E0's last step (D1080): a checkpoint race adds the byte the index names, in minutes, to the limit, to the cap, and starts the voice; only while the race runs and the table has a byte left.
void aCheckpointRaceExtendsItsTimeWhenASectionIsDone() {
  Fixture f;
  f.car.lap = 2, f.car.previousLap = 1, f.car.otherStanding = 1, f.car.standing = 2;
  f.race.raceClock = 900;
  f.race.checkpointRace = 1;
  f.race.gameMode = 3;
  f.race.timeLimit = 1000;
  f.race.bonusIndex = 1;
  f.data.timeExtensions = {2, 3, 4, 0xFF, 5};
  CHECK(stepSectionDone(f.race, f.car, f.view(), f.callees) == RulesOutcome::Done);
  CHECK(f.race.timeLimit == 1000 + 3 * 60 && f.race.bonusIndex == 2 && f.callees.extensionVoices == 1);
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.timeLimit == 1180 + 4 * 60 && f.race.bonusIndex == 3 && f.callees.extensionVoices == 2);
  stepSectionDone(f.race, f.car, f.view(), f.callees);   // 255 minutes: the cap
  CHECK(f.race.timeLimit == kExtendedLimitCap && f.race.bonusIndex == 4);
  stepSectionDone(f.race, f.car, f.view(), f.callees);   // the last byte
  CHECK(f.race.timeLimit == kExtendedLimitCap && f.race.bonusIndex == 5 && f.callees.extensionVoices == 4);
  stepSectionDone(f.race, f.car, f.view(), f.callees);   // none left: the section is done as in any race
  CHECK(f.race.bonusIndex == 5 && f.callees.extensionVoices == 4);
  f.race.bonusIndex = 1;
  f.race.timeLimit = 1000;
  f.race.gameMode = 4;   // the race is over
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.timeLimit == 1000 && f.race.bonusIndex == 1);
  f.race.gameMode = 3;
  f.race.modeSeen = 4;
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.timeLimit == 1000);
  f.race.modeSeen = 0;
  f.race.checkpointRace = 0;   // not a checkpoint race
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.timeLimit == 1000 && f.callees.extensionVoices == 4);
  f.race.checkpointRace = 1;
  f.race.bonusIndex = -1;   // a negative index (the word is signed in the original) takes no byte
  stepSectionDone(f.race, f.car, f.view(), f.callees);
  CHECK(f.race.timeLimit == 1000);
}

}  // namespace

int main() {
  aComputerCarStampsThePlayersTableWhenASectionIsDone();
  aZoneIsEnteredAtItsFirstNodeAndLeftAtItsSecond();
  aSectionDoneKeepsTheMarksAndSpans();
  aCheckpointRaceExtendsItsTimeWhenASectionIsDone();
  theLapCountsUpWhenTheKeyReachesTheLapAndTheSectionsAtTheGates();
  theShownTimeJittersInItsLastDigit();
  aTickOfALapCountsFramesAndSumsTheLapTimes();
  aNewLapMakesEveryCarSoundItsMarks();
  aPlayerWithoutTablesOrALapBeyondThemIsRefused();
  theSecondPlayerHasTablesOfItsOwn();
  aSectionDoneInTheTwoPlayerRaceStampsTheOtherPlayersTableToo();
  aComputerCarsSectionStampsEachPlayersTable();
  theTwoPlayerWinnerIsTheOneNotBehind();
  theFinishAsksForModeFourOnceAndSpeaksByThePlace();
  theEndOfTheRaceClearsTheSignsAndHandsOverThePad();
  theTimeLimitEndsTheRace();
  raceModeTwoEndsWhenTheCarWordsAgree();
  aLimitOfZeroEndsTheRaceAndMinusOneNever();
  theWaitCountsDown();
  theFlowTakesTheModeAskedForAndCountsDown();
  theRecordingFollowsTheMode();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("rules tests passed\n");
  return 0;
}
