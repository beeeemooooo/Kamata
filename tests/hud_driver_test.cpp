// The HUD driver (K3 R5, src/sim/hud_driver.cpp, docs/behaviour/hud.md 3): hand-worked cases for its branches. The comparison with the game's own code is
// tests/v1/v0_hud_driver.cpp (the generated function, fuzzed) and the rules lockstep (the record the oracle holds, tick by tick).
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "core/race_mode.h"
#include "sim/hud_driver.h"
#include "sim/rules_view.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// The signs' voice starts the driver asks for, in order, by pan.
struct VoiceRecorder {
  std::vector<std::int32_t> pans;
  void startSignVoice(std::int32_t pan) { pans.push_back(pan); }
};

struct Fixture {
  VoiceRecorder voices;
  std::unique_ptr<SimState> state = std::make_unique<SimState>();
  std::unique_ptr<SimData> data = std::make_unique<SimData>();
  Events events;
  Fixture() {
    Race& race = state->race;
    race.playerCount = 1;
    race.playerList[0] = 1;   // the car of pool slot 0
    race.lapThreshold = 3;
    race.gameMode = kModeRacing;
    race.raceMode = 0;
    race.timeLimit = 0;
    state->cars[0].lap = 1;
    state->cars[0].rank = 4;
    state->cars[0].gear = 3;
    state->cars[0].speedPerHour = 141.9f;
    state->cars[0].outputRevs = 6153.5f;
    data->carBodies[0].manual = 1;
  }
  void step() { stepHud(*state, *data, events, voices); }
  template <class Call>
  std::vector<Call> of() const {
    std::vector<Call> out;
    for (const HudEvent& e : events.hud)
      if (const Call* call = std::get_if<Call>(&e)) out.push_back(*call);
    return out;
  }
};

void theLapRowsAreTheLapsUpToFive() {
  CHECK(hudLapRowCount(-3) == 0 && hudLapRowCount(0) == 0 && hudLapRowCount(3) == 3 && hudLapRowCount(5) == 5 && hudLapRowCount(6) == 5 && hudLapRowCount(99) == 5);
}

void aPlayerInTheRaceIsDescribedByItsCar() {
  Fixture f;
  f.state->race.lapSums[0] = 4085;
  f.step();
  const auto dynamics = f.of<hud_call::Dynamics>();
  CHECK(dynamics.size() == 1 && dynamics[0].revs == 6153 && dynamics[0].speed == 141 && dynamics[0].gear == 3 && dynamics[0].manual == 1);
  const auto place = f.of<hud_call::Place>();
  CHECK(place.size() == 1 && place[0].place == 5);
  const auto slots = f.of<hud_call::Slot>();
  CHECK(slots.size() == 4 && slots[0].slot == kSlotTotal && slots[0].milliseconds == 4085 && slots[1].slot == kSlotFirstRow && slots[3].slot == kSlotFirstRow + 2);
  CHECK(std::holds_alternative<hud_call::Player>(f.events.hud.back()));
}

void theRowOfTheLapInProgressShowsTheBestLapLessOneMillisecond() {
  Fixture f;
  f.state->cars[0].lap = 2;
  f.state->race.bestLap = 59765;
  f.state->race.lapMilliseconds[0] = 70000;
  f.state->race.lapMilliseconds[1] = 59765;
  f.step();
  const auto slots = f.of<hud_call::Slot>();
  CHECK(slots.size() == 4 && slots[1].milliseconds == 70000 && slots[2].milliseconds == 59764);
}

void theLapSignCountsItsTimerOnceAtTheStart() {
  Fixture f;
  f.state->race.signTimers[0] = 61234;
  f.state->race.signTimers[4] = 0x168;
  f.state->cars[0].lap = 2;
  f.step();
  CHECK(f.state->race.signTimers[4] == 0x167);
  const auto banner = f.of<hud_call::Banner>();
  CHECK(banner.size() == 1 && banner[0].kind == kBannerLap && banner[0].value == 61234 && banner[0].timer == 0);
  CHECK(f.voices.pans == std::vector<std::int32_t>({kVoiceLapSign}) && kVoiceLapSign == 0x60);
  f.events.clear();
  f.step();   // the rules count it down from here, not the driver
  CHECK(f.state->race.signTimers[4] == 0x167 && f.voices.pans.size() == 1);   // no second voice
  CHECK(f.of<hud_call::Banner>()[0].timer == 1);
}

void theFirstLapOfTheRaceHasItsOwnSign() {
  Fixture f;
  f.state->race.signTimers[4] = 100;
  f.state->cars[0].standing = 0;
  f.step();
  CHECK(f.of<hud_call::Banner>().size() == 1 && f.of<hud_call::Banner>()[0].kind == kBannerFirstLap && f.of<hud_call::Banner>()[0].timer == 0x168 - 100);
}

void theTimeSignAnimatesAndStopsAtItsCap() {
  Fixture f;
  f.state->race.timeLimit = 3000;
  f.state->race.timeShown = 77;
  f.state->race.hudHold[0] = 0xF5;
  f.step();
  const auto banner = f.of<hud_call::Banner>();
  CHECK(banner.size() == 1 && banner[0].kind == kBannerTime && banner[0].value == 77 && banner[0].timer == 0xF0 && f.state->race.hudHold[0] == 0xF6);
  CHECK(f.voices.pans.empty() && f.of<hud_call::Message>().size() == 1);
  Fixture g;
  g.state->race.timeLimit = 3000;
  g.step();
  CHECK(g.voices.pans == std::vector<std::int32_t>({kVoiceTimeSign}) && kVoiceTimeSign == 0x40 && g.state->race.hudHold[0] == 1);
  Fixture h;   // no sign while nothing asks for it: the counter returns to zero
  h.state->race.timeLimit = 0xE11;
  h.state->race.hudHold[0] = 9;
  h.step();
  CHECK(h.state->race.hudHold[0] == 0 && h.of<hud_call::Banner>().empty());
}

void theSectionSignStartsItsVoiceOnItsFirstTickAndTheGainSignItsOwn() {
  Fixture f;
  f.state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TimeAttack);
  f.state->race.signTimers[kSignTarget] = kSignTicks;
  f.step();
  CHECK(f.voices.pans == std::vector<std::int32_t>({kVoiceSectionSign}) && kVoiceSectionSign == 0x50 && f.state->race.signTimers[kSignTarget] == kSignTicks - 1);
  Fixture g;   // the gain sign (the target timer spent, the hold timer at its start) has the lap sign's pan
  g.state->race.signTimers[kSignTarget] = 0;
  g.state->race.signTimers[kSignHold] = kSignTicks;
  g.step();
  CHECK(g.voices.pans == std::vector<std::int32_t>({kVoiceLapSign}) && g.state->race.signTimers[kSignHold] == kSignTicks - 1);
}

void aSecondPlayerOutsideTheTwoPlayerRaceAndAnOverrunAreRefused() {
  Fixture f;
  f.state->race.playerCount = 2;   // two players in race mode 0
  bool refused = false;
  try { f.step(); } catch (const SimFault&) { refused = true; }
  CHECK(refused);
  Fixture g;
  g.state->race.lapThreshold = 110;
  g.state->cars[0].lap = 200;
  refused = false;
  try { g.step(); } catch (const SimFault&) { refused = true; }
  CHECK(refused);
}

// The two-player race (K6 M2): the loop makes the calls of both players in order (the second one's lap rows from its half of the table, lap 50 on) and no sign, no timer and no state.
void theTwoPlayerRaceHasTheCallsOfBothPlayersAndNoSigns() {
  Fixture f;
  f.state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  f.state->race.playerCount = 2;
  f.state->race.playerList[1] = 2;   // the car of pool slot 1
  f.state->cars[1].lap = 1;
  f.state->cars[1].rank = 0;
  f.state->race.timeLimit = 3000;
  f.state->race.lapMilliseconds[50] = 1234;   // the second player's first lap
  f.state->race.lapMilliseconds[0] = 777;
  f.state->race.hudHold[0] = f.state->race.hudHold[1] = 5;
  f.step();
  CHECK(f.of<hud_call::Player>().size() == 2 && f.of<hud_call::Dynamics>().size() == 2 && f.of<hud_call::Place>().size() == 2 && f.of<hud_call::Place>()[1].place == 1);
  CHECK(f.of<hud_call::Banner>().empty() && f.state->race.hudHold[0] == 5 && f.state->race.hudHold[1] == 5 && f.voices.pans.empty());
  int second = 0, first = 0;
  for (const auto& slot : f.of<hud_call::Slot>()) {
    if (slot.slot == kSlotFirstRow && slot.player == 1) second = slot.milliseconds;
    if (slot.slot == kSlotFirstRow && slot.player == 0) first = slot.milliseconds;
  }
  CHECK(first == 777 && second == 1234);
}

void nothingRunsBeforeTheRaceHasAMode() {
  Fixture f;
  f.state->race.gameMode = 0;
  f.step();
  CHECK(f.events.hud.empty());
}

}  // namespace

int main() {
  theLapRowsAreTheLapsUpToFive();
  aPlayerInTheRaceIsDescribedByItsCar();
  theRowOfTheLapInProgressShowsTheBestLapLessOneMillisecond();
  theLapSignCountsItsTimerOnceAtTheStart();
  theFirstLapOfTheRaceHasItsOwnSign();
  theTimeSignAnimatesAndStopsAtItsCap();
  theSectionSignStartsItsVoiceOnItsFirstTickAndTheGainSignItsOwn();
  aSecondPlayerOutsideTheTwoPlayerRaceAndAnOverrunAreRefused();
  theTwoPlayerRaceHasTheCallsOfBothPlayersAndNoSigns();
  nothingRunsBeforeTheRaceHasAMode();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("HUD driver tests passed\n");
  return 0;
}
