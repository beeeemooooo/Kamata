// The pause of the playable race (docs/behaviour/race-flow.md 1) against the oracle's recording: `docs/research/k5-pause-trace.tsv` holds the words of ticks 3590 to 3770 of
// `k5-pause-a` (r4 with Start pressed at ticks 3600 and 3760 on the oracle: docs/BASELINES.md, "K5-A"), and the stages replay them from the pad presses: the pause begins in the tick
// of the first press, holds for 159 ticks counting its own ticks, the second press resumes. Plus the cases the recording does not reach (retire, quit, the entry's refusals), by hand.
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "core/race_mode.h"
#include "sim/lap_times_stage.h"
#include "sim/race_end_stage.h"
#include "sim/race_pause_stage.h"
#include "sim/events.h"
#include "sim/race_step.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/sim_fault.h"
#include "sim/race_flow_stage.h"
#include "sim/pad_driver.h"

#ifndef KAMATA_K5_PAUSE_TABLE
#error "the table's path is a compile definition of this test (tests/CMakeLists.txt)"
#endif

using namespace kamata::sim;

int g_failures = 0;

namespace {

struct Callees {
  Car car{};
  std::int32_t exitCode = 0;
  std::uint32_t draw() { return 0; }
  void requestSound(std::int32_t) {}
  void startExtensionVoice() {}
  void engageClutches() {}
  void carsSoundTheirMarks() {}
  Car& playerCar(std::int32_t) { return car; }
  std::uint16_t padWordOf(std::int32_t) { return 0; }
  void setExitCode(std::int32_t code) { exitCode = code; }
};
static_assert(RulesCallees<Callees>);

struct Row {
  std::uint32_t tick, pressed, padsHeld, modeWait, pausedTicks, pauser, strength, mute[3];
};

std::vector<Row> readTable() {
  std::vector<Row> rows;
  std::ifstream in(KAMATA_K5_PAUSE_TABLE);
  std::string line;
  std::getline(in, line);  // the header
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    Row r{};
    fields >> r.tick >> r.pressed >> r.padsHeld >> r.modeWait >> r.pausedTicks >> r.pauser >> r.strength >> r.mute[0] >> r.mute[1] >> r.mute[2];
    if (fields) rows.push_back(r);
  }
  return rows;
}

struct Fixture {
  Race race{};
  std::array<Pad, kPadCount> pads{};
  std::array<SoundRamp, 16> ramps{};  // the game's sixteen (sound_state.h)
  Callees callees;
  std::uint32_t left = 0;
  Fixture() {
    race.gameMode = kModeRacing;
    race.modeSeen = kModeRacing;
    race.playerCount = 1;
  }
  void paused(PauseChoice choice) {
    stepPausedMenu(race, pads, ramps, choice, callees, left);
  }
};

// The words of every tick of the recording, from the pad presses and the menu's one result: what the host would give.
void theRecordedPauseIsReplayedExactly() {
  const std::vector<Row> rows = readTable();
  CHECK(rows.size() == 181);
  Fixture f;
  std::size_t compared = 0;
  for (const Row& r : rows) {
    f.pads[0].pressedButtons = static_cast<std::uint16_t>(r.pressed);
    if (r.tick < 3599) continue;  // the first row the recording's race is running, unpaused, with no wait
    if (f.race.padsHeld == 0) {
      if (const std::int32_t starter = pauseStarter(f.race, f.pads); pauseBegins(f.race, starter)) beginPause(f.race, f.ramps, starter);
      else countModeWait(f.race);
    } else {
      f.paused(r.tick == 3760 ? PauseChoice::Resume : PauseChoice::None);
    }
    CHECK(f.race.padsHeld == r.padsHeld);
    CHECK(f.race.modeWait == static_cast<std::int32_t>(r.modeWait));
    CHECK(f.race.pausedTicks == static_cast<std::int32_t>(r.pausedTicks));
    CHECK(f.race.pauser == static_cast<std::int32_t>(r.pauser));
    for (std::size_t k = 0; k < 3; ++k) CHECK(f.ramps[k].mutes == r.mute[k]);
    if (r.tick >= 3601 && r.tick <= 3760) CHECK(f.pads[0].outputStrength == r.strength);  // after the resume the strength is the pad envelope's, not the pause's
    ++compared;
  }
  CHECK(compared == 172);
}

void aPauseNeedsTheRightMode() {
  Fixture f;
  f.pads[0].pressedButtons = kPadStartButton;
  const std::int32_t starter = pauseStarter(f.race, f.pads);
  CHECK(starter == 0 && pauseBegins(f.race, starter));
  f.race.gameMode = kModeFlyover;
  CHECK(!pauseBegins(f.race, starter));  // not in the flyover
  f.race.gameMode = kModeFinished;
  CHECK(!pauseBegins(f.race, starter));  // nor after the finish
  f.race.gameMode = kModeStart;
  f.race.modeWait = 1;
  CHECK(!pauseBegins(f.race, starter));  // the wait word must be below 1 (the start sets 4, a resume 30)
  f.race.modeWait = 0;
  CHECK(pauseBegins(f.race, starter));
  CHECK(!pauseBegins(f.race, -1));
  f.race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  f.pads[1].pressedButtons = kPadStartButton;
  CHECK(pauseStarter(f.race, f.pads) == 1);  // the second player's Start wins in race mode 6
}

// Not recorded (no menu walk on the oracle): the choices that leave, as the handler's switch reads them.
void retireAndQuitLeaveInTheTick() {
  Fixture f;
  beginPause(f.race, f.ramps, 0);
  f.race.signTimers[5] = 9;
  f.paused(PauseChoice::Retire);
  CHECK(f.left == 1 && f.callees.exitCode == kExitRetire && f.race.modeSeen == kModeFinished && f.race.modeWait == kResultsWait);
  CHECK(f.race.signTimers[5] == 0 && f.race.padsHeld == 1 && f.race.pausedTicks == 1);

  Fixture g;
  beginPause(g.race, g.ramps, 0);
  g.paused(PauseChoice::Quit);
  CHECK(g.left == 1 && g.callees.exitCode == kExitQuit && g.race.padsHeld == kPauseQuit && g.race.modeSeen == kModeFinished);
}

void theMenuHoldsThePadsVibration() {
  Fixture f;
  f.pads[0].channelPeak = 77;
  f.pads[1].channelPeak = 55;
  beginPause(f.race, f.ramps, 0);
  f.paused(PauseChoice::None);
  CHECK(f.pads[0].channelPeak == 0 && f.pads[1].channelPeak == 0);  // 0x20F538 clears both
  CHECK(f.pads[0].outputEnabled == 1 && f.pads[0].outputStrength == kPausedMenuStrength && f.pads[0].outputKind == 0);
  CHECK(f.pads[1].outputEnabled == 0);  // one player
}

void theEndsOfTheRaceLeaveThePadsClear() {
  std::array<Pad, kPadCount> pads{};
  std::uint32_t left = 0;
  pads[0].outputStrength = 9;
  pads[1].channelMode = 3;
  leaveRace(pads, left);
  CHECK(pads[0].outputStrength == 0 && pads[1].channelMode == 0 && left == 1);
}

// The host's rule while it has no menu (stepTick: `pauseChoiceFromPads`): a pad stream with Start down for three ticks at 3600 and again at 3760 pauses the race and resumes it at the
// oracle's ticks of `k5-pause-a`, driven through the pad record as the pad step makes it (`presentPad`), so a replay of the samples reproduces it.
void theHostsPauseRuleFollowsTheSamples() {
  Fixture f;
  f.race.gameMode = kModeRacing;
  f.race.modeSeen = kModeRacing;
  std::uint32_t pausedAt = 0, resumedAt = 0;
  for (std::uint32_t tick = 3590; tick <= 3770; ++tick) {
    PadSamples samples{};
    samples[0].present = true;
    samples[0].buttons = (tick >= 3600 && tick <= 3602) || (tick >= 3760 && tick <= 3762) ? kPadStartButton : 0;
    const PauseChoice choice = pauseChoiceFromPads(f.race, f.pads, samples);  // as stepTick: before the pad step, the record still holds the tick before's buttons
    presentPad(f.pads[0], samples[0]);
    if (!raceIsPaused(f.race)) {
      if (pauseBegins(f.race, pauseStarter(f.race, f.pads))) {
        beginPause(f.race, f.ramps, 0);
        pausedAt = tick;
      } else {
        countModeWait(f.race);
      }
    } else {
      f.paused(choice);
      if (!raceIsPaused(f.race)) resumedAt = tick;
    }
  }
  CHECK(pausedAt == 3600 && resumedAt == 3760);
  CHECK(!raceIsPaused(f.race) && f.race.modeWait == kPauseCooldown - 10);  // counting down again from the resume
}

// The pure function: Start down now and not before is a Resume, only while paused, only for a present pad.
void thePauseChoiceIsAPressOfStart() {
  Race race{};
  std::array<Pad, kPadCount> pads{};
  PadSamples samples{};
  samples[0].present = true;
  samples[0].buttons = kPadStartButton;
  CHECK(pauseChoiceFromPads(race, pads, samples) == PauseChoice::None);  // not paused
  race.padsHeld = kPauseMenuUp;
  CHECK(pauseChoiceFromPads(race, pads, samples) == PauseChoice::Resume);
  pads[0].buttons = kPadStartButton;
  CHECK(pauseChoiceFromPads(race, pads, samples) == PauseChoice::None);  // still held: not a new press
  pads[0].buttons = 0;
  samples[0].present = false;
  CHECK(pauseChoiceFromPads(race, pads, samples) == PauseChoice::None);
}

void aRaceThatHasLeftIsNotSteppedAgain() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  Events events;
  CHECK(raceOutcome(*state) == RaceOutcome::Running);
  state->raceLeft = 1;
  state->end.exitCode = kExitFinished;
  CHECK(raceOutcome(*state) == RaceOutcome::Finished);
  bool refused = false;
  try {
    stepRace(*state, *data, events);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);  // the host checks `raceOutcome` before stepping (`stepTick` gives `TickKind::Ended`); this is the simulation's own guard
}

}  // namespace

int main() {
  theRecordedPauseIsReplayedExactly();
  aPauseNeedsTheRightMode();
  retireAndQuitLeaveInTheTick();
  theMenuHoldsThePadsVibration();
  theEndsOfTheRaceLeaveThePadsClear();
  theHostsPauseRuleFollowsTheSamples();
  thePauseChoiceIsAPressOfStart();
  aRaceThatHasLeftIsNotSteppedAgain();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("race pause tests passed\n");
  return 0;
}
