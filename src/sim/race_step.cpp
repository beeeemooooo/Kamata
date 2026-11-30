#include "sim/race_mode_rules.h"
#include "sim/race_step.h"

#include <string>

#include "core/race_mode.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/demo_rules_stage.h"
#include "sim/hud_driver.h"
#include "sim/intro_stage.h"
#include "sim/lap_times_stage.h"
#include "sim/particle_step.h"
#include "sim/race_end_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/race_music_stage.h"
#include "sim/race_pause_stage.h"
#include "sim/race_step_detail.h"
#include "sim/replay_tape.h"
#include "sim/race_setup.h"
#include "sim/random.h"
#include "sim/sim_fault.h"
#include "sim/sound_start_stage.h"
#include "sim/start_countdown_sound.h"
#include "sim/state_sound_tables.h"
#include "sim/step.h"

namespace kamata::sim {

namespace {

using bound::fail;
using namespace race_step_detail;

// The voice a HUD sign starts (0x2963F0 from 0x218060, 0x2A0440 for the time sign): group 6 with the pitch the group gives, no handle and no ramp. A run with no table of sounds starts none.
constexpr std::int32_t kSignGroup = 6;       // the sound group of the signs' voices
constexpr std::int32_t kSignVolume = 48000;
constexpr std::int32_t kSignFlag = 1;
class HudBinding final {
 public:
  HudBinding(SimState& state, const SimData& data) : state_(state), data_(data) {}
  void startSignVoice(std::int32_t pan) {
    if (!data_.sound.hasTable()) return;
    StateSoundTables tables(state_.sound, data_.sound);
    LibraryRandomView random(state_.libraryRandom);
    startSound(tables, kSignGroup, kNoGivenPitch, kSignVolume, pan, kSignFlag, HandleRef{0}, 0, random, tables.panTable());
  }

 private:
  SimState& state_;
  const SimData& data_;
};
static_assert(HudCallees<HudBinding>);

void require(RulesOutcome outcome, const char* function) {
  switch (outcome) {
    case RulesOutcome::Done: return;
    case RulesOutcome::NoPlayerTables: fail(function, "a player the race has no tables for (a player index of 2 or more, or the second in a race of one)");
    case RulesOutcome::TableOverrun: fail(function, "a lap beyond the hundred the tables hold");
  }
}

// 0x215578: the lap and section of the players' and the computer-driven cars.
void stepRules(SimState& state, const RulesView& view, RulesBinding& callees) {
  Race& race = state.race;
  if (race.playerCount < 0 || race.playerCount > static_cast<std::int32_t>(std::size(race.playerList))) fail("rules", "the count of players is beyond the hub's list");
  if (race.computerCount < 0 || race.computerCount > static_cast<std::int32_t>(std::size(race.computerList))) fail("rules", "the count of computer-driven cars is beyond the hub's list");
  stepLeaderPlayer(state);   // 0x215578 writes the leader before the players
  for (std::int32_t i = 0; i < race.playerCount; ++i) require(stepPlayerLap(race, callees.playerCar(i), view, callees), "rules");
  for (std::int32_t i = 0; i < race.computerCount; ++i)
    require(stepCarSections(race, bound::poolCar(state, static_cast<std::uint32_t>(race.computerList[static_cast<std::size_t>(i)])), view, callees), "rules");
}

// What the frame handler does at its end whether or not the race is paused (0x212748 after the pause check): the countdown's routine, the HUD driver, the time limit and the leave when
// the mode machine reached 6. The views (the camera, the flyover's clock) are the view side's and the flyover's `stepIntro`, which only a tick that is not paused runs.
void stepHandlerTail(SimState& state, const SimData& data, Events& events, RulesBinding& callees) {
  stepStartCountdownSound(state.race, state.sound.startCountdown, callees);  // the countdown routine 0x216900, called just before the HUD driver
  HudBinding hudCallees(state, data);
  stepHud(state, data, events, hudCallees);  // the frame handler's last word on the race: the HUD driver (0x218060), which also counts the signs' timers
  if (raceHasLeft(state)) return;            // a retire or a quit has ended it in this tick: the time limit and race mode 2 may not rewrite the exit word
  stepTimeUp(state.race, callees);           // the time limit and the time attack's second ending
  if (state.race.gameMode == kModeAfter) leaveRace(state.pads, state.raceLeft);
}

}  // namespace

void stepRaceBeforeTree(SimState& state, const SimData& data, ReplayTape* tape) {
  if (raceModeOf(state.race) != core::RaceMode::Demo) {
    if (tape != nullptr && state.race.gameMode == kModeStart) tape->begin(state.cars);   // 0x216188 -> 0x215EB0(_, 0): the pool as the start tick finds it, before the tree
    stepRecordingMode(state.race);
    countModeWait(state.race);  // 0x212748 counts the wait word between 0x216188 and 0x2090B8; the demo's handler (0x2191F8) does not
  }
  stepParticles(state, data);
}

void stepRaceAfterTree(SimState& state, const SimData& data, Events& events) {
  const RulesView view = viewOf(state, data);
  RulesBinding callees(state, data, events);
  if (raceModeOf(state.race) == core::RaceMode::Demo) {
    stepDemoRules(state, view);
    stepRecordingClock(state.race);
    return;
  }
  stepRules(state, view, callees);
  stepRecordingClock(state.race);
  stepRaceMusic(state, data, events);  // before the mode machine counts and changes the mode: the calls are decided from the state it reads (race_music_stage.h)
  stepRaceFlow(state.race, view, callees);
  if (const std::int32_t starter = pauseStarter(state.race, state.pads); pauseBegins(state.race, starter)) beginPause(state.race, state.sound.ramps, starter);  // 0x212748, after 0x221528
  stepHandlerTail(state, data, events, callees);
  stepIntro(state, data, events);  // the view driver's, after the frame handler (0x2123E8): the flyover's clock and its end (docs/behaviour/intro.md 2)
}

void stepPausedRace(SimState& state, const SimData& data, Events& events, PauseInput choice) {
  RulesBinding callees(state, data, events);
  stepPausedMenu(state.race, state.pads, state.sound.ramps, choice.choice(), callees, state.raceLeft);
  race_step_detail::stepPauseMusic(state, data, events, choice);
  stepHandlerTail(state, data, events, callees);
}

void stepRace(SimState& state, const SimData& data, Events& events, PauseInput choice, ReplayTape* tape) {
  if (raceHasLeft(state)) fail("the race", "it has left (race_end.h): a restart is a fresh state from the load, never a reset in place");
  if (raceIsPaused(state.race)) {
    stepPausedRace(state, data, events, choice);
    return;
  }
  stepRaceBeforeTree(state, data, tape);
  step(state, data, events, tape);
  stepRaceAfterTree(state, data, events);
}

}  // namespace kamata::sim
