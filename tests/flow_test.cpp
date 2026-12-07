// The mode machine (src/flow, register D489) over fake screens: the order of the modes, the tick on which a mode changes, the random stream carried from one screen to the next,
// and the stand-in screens. No disc, no window.
#include <cstdint>
#include <memory>
#include <string>

#include "check.h"
#include "flow/flow.h"
#include "hold_screen.h"

int g_failures = 0;

using namespace kamata;

namespace {

// Records what it was given and draws from the stream; done on every `doneAt`-th tick (a screen that is entered again starts over, as the real ones do).
class ScriptedScreen final : public flow::Screen {
 public:
  explicit ScriptedScreen(std::uint64_t doneAt, unsigned draws = 0) : doneAt_(doneAt), draws_(draws) {}

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override {
    ++steps;
    if (input.start) ++startsSeen;
    lastPads = input.pads;
    lastEntered = context.entered;
    if (steps == 1) firstState = context.random.state;
    for (unsigned i = 0; i < draws_; ++i) context.random.value();
    return steps % doneAt_ == 0 ? flow::ScreenStatus::Done : flow::ScreenStatus::Running;
  }

  flow::ScreenExit exit() const override { return exit_; }
  void exitAs(flow::ScreenExit exit) { exit_ = exit; }

  std::uint64_t steps = 0, startsSeen = 0;
  std::uint32_t firstState = 0;
  flow::PadWordsPair lastPads{};                                // the pad words of the last tick this screen was stepped
  flow::ScreenExit lastEntered = flow::ScreenExit::Next;        // how the screen before it ended, as the last step saw it

 private:
  std::uint64_t doneAt_;
  unsigned draws_;
  flow::ScreenExit exit_ = flow::ScreenExit::Next;
};

void theModesRunInOrderAndChangeOnTheTickAfterDone() {
  ScriptedScreen logo(3), title(2);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  CHECK(flow.mode() == flow::Mode::Logo && flow.ticksInMode() == 0 && flow.ticks() == 0);
  flow.step({});
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Logo && flow.ticksInMode() == 2);
  flow.step({});   // the logo's last tick: the mode is the title's from the next tick
  CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0 && logo.steps == 3 && title.steps == 0);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 1);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Race && flow.hostRunsRace() && flow.ticks() == 5 && title.steps == 2);
  flow.step({});   // the race is not a screen: nothing steps, nothing is counted
  CHECK(flow.ticks() == 5 && logo.steps == 3 && title.steps == 2 && flow.mode() == flow::Mode::Race);
}

// The Replay (K6 H1c, D1126): the results' REPLAY choice leads to it, its end back to the results; a run that has no Replay screen takes the same choice to the menus.
void theResultsLeadToTheReplayAndBack() {
  ScriptedScreen logo(1), title(1), menus(1), race(1), results(1), replay(1), wait(1);
  flow::Screens screens{.logo = logo, .title = title};
  screens.menus = &menus;
  screens.race = &race;
  screens.loading = &wait;
  screens.results = &results;
  screens.replay = &replay;
  flow::Flow flow(screens, 1);
  title.exitAs(flow::ScreenExit::Menus);
  menus.exitAs(flow::ScreenExit::RaceChosen);
  flow.step({});
  flow.step({});   // the title: the menus
  flow.step({});   // the race chosen: the wait
  flow.step({});   // the wait: the race
  CHECK(flow.mode() == flow::Mode::Race);
  race.exitAs(flow::ScreenExit::Finished);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Results);
  results.exitAs(flow::ScreenExit::Replay);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Replay && flow.entered() == flow::ScreenExit::Replay);
  replay.exitAs(flow::ScreenExit::Replay);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Results && flow.entered() == flow::ScreenExit::Replay);   // back at the results, told it came from the Replay
  results.exitAs(flow::ScreenExit::Next);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Menus);

  ScriptedScreen logo2(1), title2(1), menus2(1), race2(1), results2(1), wait2(1);
  flow::Screens without{.logo = logo2, .title = title2};
  without.menus = &menus2;
  without.race = &race2;
  without.loading = &wait2;
  without.results = &results2;
  flow::Flow flow2(without, 1);
  title2.exitAs(flow::ScreenExit::Menus);
  menus2.exitAs(flow::ScreenExit::RaceChosen);
  flow2.step({});
  flow2.step({});
  flow2.step({});
  flow2.step({});
  race2.exitAs(flow::ScreenExit::Finished);
  flow2.step({});
  results2.exitAs(flow::ScreenExit::Replay);
  flow2.step({});
  CHECK(flow2.mode() == flow::Mode::Menus);   // no Replay screen: the choice is not offered, and an exit that names it leaves for the menus
}

// The race as a screen and the results (race-flow-host.md 2): the menus choose the race, the wait loads it, the race's exits lead to the results, a restart's wait or the menus, the results back to the menus. The race,
// the results and the replay need the menus and the wait.
void theRaceIsAScreenWithItsOwnExits() {
  ScriptedScreen logo(1), title(1), menus(1), loading(1), race(1), results(1);
  flow::Screens screens{.logo = logo, .title = title};
  screens.menus = &menus;
  screens.loading = &loading;
  screens.race = &race;
  screens.results = &results;
  flow::Flow flow(screens, 1);
  flow.step({});                                    // the logo
  title.exitAs(flow::ScreenExit::Menus);
  flow.step({});                                    // the title: Start
  CHECK(flow.mode() == flow::Mode::Menus && !flow.hostRunsRace());
  menus.exitAs(flow::ScreenExit::RaceChosen);
  flow.step({});                                    // a race chosen
  CHECK(flow.mode() == flow::Mode::Loading);
  loading.exitAs(flow::ScreenExit::Next);
  flow.step({});                                    // the wait for the player's race ends in it, not in the demo
  CHECK(flow.mode() == flow::Mode::Race && !flow.hostRunsRace() && race.steps == 0);
  race.exitAs(flow::ScreenExit::Restart);
  flow.step({});                                    // the pause menu's retire: the wait again, told it is the race's
  CHECK(flow.mode() == flow::Mode::Loading && race.steps == 1 && flow.entered() == flow::ScreenExit::Restart);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Race);
  race.exitAs(flow::ScreenExit::Finished);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Results);
  flow.step({});                                    // the results' way on
  CHECK(flow.mode() == flow::Mode::Menus);
  menus.exitAs(flow::ScreenExit::RaceChosen);
  flow.step({});
  flow.step({});                                    // the wait
  CHECK(flow.mode() == flow::Mode::Race);
  race.exitAs(flow::ScreenExit::Left);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Menus);          // the pause menu's quit

  // A race screen with no wait is refused when the screens are checked: its retire would have nowhere to load.
  flow::Screens noWait{.logo = logo, .title = title};
  noWait.menus = &menus;
  noWait.race = &race;
  const core::Status refused = flow::checkScreens(noWait);
  CHECK(!refused.ok() && refused.error.find("no loading screen") != std::string::npos);
  CHECK(!flow::Flow::make(noWait, 1).ok() && flow::Flow::make(screens, 1).ok());   // the factory refuses in a release build too
}

void theRandomStreamIsOneStateAcrossTheScreens() {
  ScriptedScreen logo(1, 2), title(1, 3);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({});
  core::LibraryRandomStream expected{1};
  expected.value();
  expected.value();
  CHECK(flow.libraryRandom() == expected.state);
  flow.step({});
  CHECK(title.firstState == expected.state);   // the title continues where the logo stopped
  expected.value();
  expected.value();
  expected.value();
  CHECK(flow.libraryRandom() == expected.state && flow.hostRunsRace());
}

void theInputReachesTheScreenInFront() {
  ScriptedScreen logo(2), title(2);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({true});
  flow.step({});
  flow.step({true});
  CHECK(logo.startsSeen == 1 && title.startsSeen == 1);
}

void theStandInsHoldAndEnd() {
  flow::HoldScreen timed = flow::HoldScreen::forTicks(4);
  flow::HoldScreen start = flow::HoldScreen::untilStart();
  flow::Flow flow({.logo = timed, .title = start}, 7);
  for (int i = 0; i < 3; ++i) flow.step({true});   // Start does not end a timed stand-in
  CHECK(flow.mode() == flow::Mode::Logo);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title && flow.ticks() == 4);
  for (int i = 0; i < 100; ++i) flow.step({});   // and the title waits for Start for as long as it takes
  CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 100);
  flow.step({true});
  CHECK(flow.hostRunsRace() && flow.libraryRandom() == 7);   // neither stand-in draws
}

// How the title ended decides what follows (docs/behaviour/flow.md 2.2): with no demo screen the menus and the demo's turn lead to the race and the attract script's turn is a new title (the cinematic is skipped); with a demo screen see theDemoIsAModeBetweenTheTitleAndItself.
void theTitlesExitDecidesTheNextMode() {
  const flow::ScreenExit exits[] = {flow::ScreenExit::Next, flow::ScreenExit::Menus, flow::ScreenExit::Demo};
  for (const flow::ScreenExit exit : exits) {
    ScriptedScreen logo(1), title(1);
    title.exitAs(exit);
    flow::Flow flow({.logo = logo, .title = title}, 1);
    flow.step({});
    flow.step({});
    CHECK(flow.hostRunsRace());
  }
  ScriptedScreen logo(1), title(2);
  title.exitAs(flow::ScreenExit::Attract);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({});
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title);   // not done yet
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0);   // done as the attract's turn: a new title, its tick count starts again
  CHECK(title.steps == 2);
}

// With a demo screen (docs/behaviour/flow.md 5): the title's Demo and Attract lead to it, its end leads to a new title, and a title whose turn is Menus leads to the race.
void theDemoIsAModeBetweenTheTitleAndItself() {
  const flow::ScreenExit turns[] = {flow::ScreenExit::Demo, flow::ScreenExit::Attract};
  for (const flow::ScreenExit turn : turns) {
    ScriptedScreen logo(1), title(1), demo(3);
    title.exitAs(turn);
    flow::Flow flow({.logo = logo, .title = title, .demo = &demo}, 1);
    flow.step({});
    flow.step({});
    CHECK(flow.mode() == flow::Mode::Demo && flow.ticksInMode() == 0 && !flow.hostRunsRace());
    flow.step({});
    flow.step({});
    CHECK(flow.mode() == flow::Mode::Demo && demo.steps == 2);
    flow.step({});   // the demo's last tick: a new title from the next
    CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0 && demo.steps == 3 && flow.ticks() == 5);
  }
  ScriptedScreen logo(1), title(1), demo(3);
  title.exitAs(flow::ScreenExit::Menus);
  flow::Flow flow({.logo = logo, .title = title, .demo = &demo}, 1);
  flow.step({});
  flow.step({});
  CHECK(flow.hostRunsRace() && demo.steps == 0);
}

// The loop of the attract: title, demo, title, demo, ... until the player's Start; the random stream and the tick count run through all of it.
void theAttractLoopRunsUntilStart() {
  ScriptedScreen logo(1), title(2, 1), demo(2, 2);
  title.exitAs(flow::ScreenExit::Demo);
  flow::Flow flow({.logo = logo, .title = title, .demo = &demo}, 1);
  flow.step({});
  for (int lap = 0; lap < 3; ++lap) {
    CHECK(flow.mode() == flow::Mode::Title);
    flow.step({});
    flow.step({});
    CHECK(flow.mode() == flow::Mode::Demo);
    flow.step({});
    flow.step({});
  }
  CHECK(flow.mode() == flow::Mode::Title && flow.ticks() == 1 + 3 * 4 && title.steps == 6 && demo.steps == 6);
  core::LibraryRandomStream expected{1};
  for (int i = 0; i < 3 * (1 * 2 + 2 * 2); ++i) expected.value();   // the title draws once a tick and the demo twice, three laps of two ticks each
  CHECK(flow.libraryRandom() == expected.state);
  title.exitAs(flow::ScreenExit::Menus);
  flow.step({});
  flow.step({true});
  CHECK(flow.hostRunsRace());
}

// A press of Start that ended the demo is not the next title's: it is read as not held until it has been let go (docs/behaviour/flow.md 5.4); a press made anew is seen.
void aStartThatEndedTheDemoIsNotTheTitlesOwn() {
  ScriptedScreen logo(1), title(5), demo(1);
  demo.exitAs(flow::ScreenExit::Menus);   // the demo's way of saying the player pressed Start
  flow::Flow flow({.logo = logo, .title = title, .demo = &demo}, 1);
  flow.step({});
  title.exitAs(flow::ScreenExit::Demo);
  for (int i = 0; i < 5; ++i) flow.step({});
  CHECK(flow.mode() == flow::Mode::Demo);
  flow.step({true});   // Start ends the demo
  CHECK(flow.mode() == flow::Mode::Title && demo.steps == 1);
  flow.step({true});   // still held: the title does not see it
  flow.step({true});
  CHECK(title.startsSeen == 0);
  flow.step({});       // let go
  flow.step({true});   // pressed anew: the title sees it
  CHECK(title.startsSeen == 1);
}

// With no demo screen the title's Demo goes to the race and its Attract to a new title, as before the demo was a mode.
void withoutADemoScreenTheOldTurnsHold() {
  ScriptedScreen logo(1), title(1);
  title.exitAs(flow::ScreenExit::Demo);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({});
  flow.step({});
  CHECK(flow.hostRunsRace());
}

// With the loading screen (docs/behaviour/loading-screen.md 5.3): the title's Demo and Attract turns lead to it, the wait's end leads to the demo and its Back to a new title. Every tick of the
// wait counts (the demo's first tick is the one after the wait's last, as the oracle's record 4602 follows 4601), and Start is not masked on the way back.
void theLoadingScreenIsAModeBetweenTheTitlesDemoTurnAndTheDemo() {
  {
    ScriptedScreen logo(1), title(1), loading(145), demo(3);
    title.exitAs(flow::ScreenExit::Demo);
    flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
    flow.step({});
    flow.step({});   // the title's last tick
    CHECK(flow.mode() == flow::Mode::Loading && flow.ticksInMode() == 0 && flow.ticks() == 2);
    for (int i = 0; i < 144; ++i) flow.step({});
    CHECK(flow.mode() == flow::Mode::Loading && loading.steps == 144);
    flow.step({});   // the wait's last tick
    CHECK(flow.mode() == flow::Mode::Demo && flow.ticksInMode() == 0 && loading.steps == 145 && flow.ticks() == 2 + 145 && demo.steps == 0);
    flow.step({});   // the demo's first tick comes right after
    CHECK(demo.steps == 1);
  }
  {
    ScriptedScreen logo(1), title(1), loading(5), demo(3);
    title.exitAs(flow::ScreenExit::Attract);
    flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
    flow.step({});
    flow.step({});
    CHECK(flow.mode() == flow::Mode::Loading && loading.steps == 0);   // the cinematic's turn shows the next demo too (ours, D812), so it waits and loads as the demo's does
  }
  {
    ScriptedScreen logo(1), title(1), loading(5), demo(3);
    title.exitAs(flow::ScreenExit::Demo);
    flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
    flow.step({});
    flow.step({});
    loading.exitAs(flow::ScreenExit::Back);
    for (int i = 0; i < 5; ++i) flow.step({true});   // Start held through the wait: the wait's last tick
    CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0 && demo.steps == 0);
    flow.step({true});   // not masked: the game reads the level, and the title sees it (docs 4.3)
    CHECK(title.startsSeen == 1);
  }
  {
    ScriptedScreen logo(1), title(1), demo(3);
    title.exitAs(flow::ScreenExit::Demo);
    flow::Flow flow({.logo = logo, .title = title, .demo = &demo}, 1);   // no loading screen: the demo follows the title as before
    flow.step({});
    flow.step({});
    CHECK(flow.mode() == flow::Mode::Demo);
  }
}

// ---- K8: the menus' mode and its edges (docs/behaviour/flow.md 6) ------------------------------------------------------------------------------------------------------------------------------------

using flow::Mode;
using flow::ScreenExit;

// A flow over one-tick fake screens with the menus and everything that leads to or from them; `with` says which of the optional ones the run has.
struct MenusRig {
  ScriptedScreen logo{1}, title{1}, loading{1}, race{1}, results{1}, replay{1}, menus{1}, ending{1}, musicPlayer{1};
  std::unique_ptr<flow::Flow> flow;

  // `gameResults`: a run with the menus has the game's results and the replay too (K8 H4); without it a menus run has none, as before H4.
  explicit MenusRig(bool haveMenus, bool haveEnding = true, bool haveLoading = true, bool haveResults = true, bool gameResults = false) {
    flow::Screens screens{.logo = logo, .title = title};
    if (haveLoading) screens.loading = &loading;
    if (haveLoading && haveMenus) screens.race = &race;   // a race screen needs the menus (`checkScreens`)
    if (haveResults && haveMenus && gameResults) screens.results = &results;
    if (haveMenus && gameResults) screens.replay = &replay;
    if (haveMenus) screens.menus = &menus;
    if (haveMenus && haveEnding) screens.ending = &ending;
    if (haveMenus && haveEnding) screens.musicPlayer = &musicPlayer;   // the music player rides with the ending: both are the menus' own side trips
    flow = std::make_unique<flow::Flow>(screens, 1);
    flow->step({});   // the logo
  }
  // The title, ended as `exit`.
  void leaveTitle(ScreenExit exit) {
    title.exitAs(exit);
    flow->step({});
  }
  // One tick of the screen in front, which ends as `exit`.
  void end(ScriptedScreen& screen, ScreenExit exit) {
    screen.exitAs(exit);
    flow->step({});
  }
};

void thePadWordsOfBothPortsReachTheScreenInFront() {
  ScriptedScreen logo(1), title(2);
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow::ScreenInput input;
  input.start = true;
  input.pads[0] = {.held = 0x840, .previous = 0x40, .pressed = 0x800, .released = 0x1, .repeat = 0x800, .counter = 7, .decision = 0x800, .cancel = 0x10, .decisionB = 0x40, .cancelB = 0x10};
  input.pads[1].held = 0x1000;
  input.pads[1].repeat = 0x1000;
  flow.step(input);   // the logo
  flow.step(input);   // the title
  CHECK(title.startsSeen == 1);   // the levels as before
  CHECK(title.lastPads[0].held == 0x840 && title.lastPads[0].previous == 0x40 && title.lastPads[0].pressed == 0x800 && title.lastPads[0].released == 0x1);
  CHECK(title.lastPads[0].repeat == 0x800 && title.lastPads[0].counter == 7 && title.lastPads[0].decision == 0x800 && title.lastPads[0].cancel == 0x10);
  CHECK(title.lastPads[0].decisionB == 0x40 && title.lastPads[0].cancelB == 0x10);
  CHECK(title.lastPads[1].held == 0x1000 && title.lastPads[1].repeat == 0x1000 && title.lastPads[1].pressed == 0 && title.lastPads[1].decision == 0);
  flow.step({});   // a tick with no pad words hands zeros
  CHECK(title.lastPads[0].held == 0 && title.lastPads[1].held == 0);
}

void theTitlesStartLeadsToTheMenusWhenTheRunHasThem() {
  {
    MenusRig rig(true);
    rig.leaveTitle(ScreenExit::Menus);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::Menus && !rig.flow->hostRunsRace());
    rig.flow->step({});
    CHECK(rig.menus.steps == 1 && rig.menus.lastEntered == ScreenExit::Menus);
  }
  {
    MenusRig rig(true, true, false);   // no loading screen and so no race screen
    rig.leaveTitle(ScreenExit::Menus);
    CHECK(rig.flow->mode() == Mode::Menus);
  }
  {
    MenusRig rig(true);   // the title's other exits are the attract loop's and do not change (no demo screen: the Attract turn leads to a new title)
    rig.leaveTitle(ScreenExit::Attract);
    CHECK(rig.flow->mode() == Mode::Title && rig.menus.steps == 0);
  }
}

void theMenusEndWithARaceChoiceTheTitleOrTheEnding() {
  {
    MenusRig rig(true);   // a race choice: the wait for the load, then the race
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::RaceChosen);
    CHECK(rig.flow->mode() == Mode::Loading && rig.flow->entered() == ScreenExit::RaceChosen);
    rig.end(rig.loading, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Race && rig.flow->entered() == ScreenExit::Next);
    CHECK(rig.loading.lastEntered == ScreenExit::RaceChosen);
  }
  {
    MenusRig rig(true, true, false);   // no loading screen: the race follows the choice at once, and the host's loop runs it
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::RaceChosen);
    CHECK(rig.flow->mode() == Mode::Race && rig.flow->hostRunsRace());
  }
  {
    MenusRig rig(true);   // Back: the title, as a new one
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::Back);
    CHECK(rig.flow->mode() == Mode::Title && rig.flow->ticksInMode() == 0);
  }
  {
    MenusRig rig(true);   // an exit that names nothing (the default `Next`) does not start a load: the menus go on
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Menus);
  }
  {
    MenusRig rig(true);   // the ending: its end leads back to the menus, told it came from the ending
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::Ending);
    CHECK(rig.flow->mode() == Mode::Ending && rig.flow->entered() == ScreenExit::Ending);
    rig.end(rig.ending, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Menus && rig.menus.steps == 1 && rig.ending.steps == 1 && rig.flow->entered() == ScreenExit::Ending);   // told it is back from the ending
    rig.flow->step({});
    CHECK(rig.menus.steps == 2);
  }
  {
    MenusRig rig(true, false);   // a run with no ending screen skips it: the menus again
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::Ending);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::Ending);
  }
  {
    MenusRig rig(true);   // the options' music player: its end (the preview's fade) leads back to the menus, told they come from it
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::MusicPlayer);
    CHECK(rig.flow->mode() == Mode::MusicPlayer && rig.flow->entered() == ScreenExit::MusicPlayer);
    rig.end(rig.musicPlayer, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Menus && rig.musicPlayer.steps == 1 && rig.flow->entered() == ScreenExit::MusicPlayer);
  }
  {
    MenusRig rig(true, false);   // a run with no music player screen stays in the menus
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::MusicPlayer);
    CHECK(rig.flow->mode() == Mode::Menus);
  }
}

void theRacesExitsLeadBackToTheMenus() {
  const auto toRace = [](MenusRig& rig) {
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::RaceChosen);
    rig.end(rig.loading, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Race);
  };
  {
    MenusRig rig(true);   // the pause menu's quit
    toRace(rig);
    rig.end(rig.race, ScreenExit::Left);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::Left);
  }
  {
    MenusRig rig(true);   // a race that ran to its end: the menus (the results are the host's race side with menus, decision 9, not a mode)
    toRace(rig);
    rig.end(rig.race, ScreenExit::Finished);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::Finished);
  }
  {
    MenusRig rig(true);   // a round of the Grand Prix: the menus with the result, not the results
    toRace(rig);
    rig.end(rig.race, ScreenExit::RoundFinished);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::RoundFinished);
  }
  {
    MenusRig rig(true);   // a restart reloads as it did, and the wait leads to the race again
    toRace(rig);
    rig.end(rig.race, ScreenExit::Restart);
    CHECK(rig.flow->mode() == Mode::Loading && rig.flow->entered() == ScreenExit::Restart);
    rig.end(rig.loading, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Race);
  }
  {
    MenusRig rig(true, true, true, true, true);   // K8 H4: the game's results after a race that ran to its end; RETRY is the wait and the race; NEXT and QUIT GP the menus, told `Next`
    toRace(rig);
    rig.end(rig.race, ScreenExit::Finished);
    CHECK(rig.flow->mode() == Mode::Results && rig.flow->entered() == ScreenExit::Finished);
    rig.end(rig.results, ScreenExit::Replay);   // the analysis replay before the results, and back
    CHECK(rig.flow->mode() == Mode::Replay);
    rig.end(rig.replay, ScreenExit::Replay);
    CHECK(rig.flow->mode() == Mode::Results && rig.flow->entered() == ScreenExit::Replay);
    rig.end(rig.results, ScreenExit::Restart);
    CHECK(rig.flow->mode() == Mode::Loading && rig.flow->entered() == ScreenExit::Restart);
    rig.end(rig.loading, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Race);
    rig.end(rig.race, ScreenExit::Finished);
    rig.end(rig.results, ScreenExit::Next);
    CHECK(rig.flow->mode() == Mode::Menus && rig.flow->entered() == ScreenExit::Next);
  }
  {
    MenusRig rig(true);   // a wait for the player's race that the player cancelled leads back to the menus; the attract's waits still lead to the title
    rig.leaveTitle(ScreenExit::Menus);
    rig.end(rig.menus, ScreenExit::RaceChosen);
    rig.end(rig.loading, ScreenExit::Back);
    CHECK(rig.flow->mode() == Mode::Menus);
  }
}

// A run with no menus screen has no race side: a race, results or replay screen is refused, and with no race screen the title's Start leads to the race the host's loop runs.
void aRunWithNoMenusScreenHasNoRaceSide() {
  ScriptedScreen logo(1), title(1), loading(1), race(1), results(1), replay(1);
  flow::Screens screens{.logo = logo, .title = title};
  screens.loading = &loading;
  CHECK(flow::checkScreens(screens).ok());
  screens.race = &race;
  const core::Status refused = flow::checkScreens(screens);
  CHECK(!refused.ok() && refused.error.find("no menus") != std::string::npos);
  screens.race = nullptr;
  screens.results = &results;
  CHECK(!flow::checkScreens(screens).ok());
  screens.results = nullptr;
  screens.replay = &replay;
  CHECK(!flow::checkScreens(screens).ok());
  {
    // No loading screen and no menus: the title's Start leads to the race the host's loop runs.
    MenusRig rig(false, false, false);
    rig.leaveTitle(ScreenExit::Menus);
    CHECK(rig.flow->mode() == Mode::Race && rig.flow->hostRunsRace());
  }
}

void anEndingNeedsTheMenus() {
  ScriptedScreen logo(1), title(1), ending(1);
  flow::Screens screens{.logo = logo, .title = title};
  screens.ending = &ending;
  CHECK(!flow::checkScreens(screens).ok());
  ScriptedScreen menus(1);
  screens.menus = &menus;
  CHECK(flow::checkScreens(screens).ok());
  ScriptedScreen results(1);
  screens.results = &results;
  CHECK(flow::checkScreens(screens).ok());   // the menus may have results (the game's, K8 H4)
  CHECK(flow::waitsForPlayersRace(ScreenExit::RaceChosen) && flow::waitsForPlayersRace(ScreenExit::Restart) && !flow::waitsForPlayersRace(ScreenExit::Menus) && !flow::waitsForPlayersRace(ScreenExit::Attract));
  static_assert(flow::kModeCount == static_cast<std::size_t>(Mode::MusicPlayer) + 1 && static_cast<std::size_t>(Mode::Ending) < flow::kModeCount, "a list indexed by mode covers the menus, the ending and the music player");
  ScriptedScreen player(1);
  flow::Screens alone{.logo = logo, .title = title};
  alone.musicPlayer = &player;
  CHECK(!flow::checkScreens(alone).ok());   // the music player is entered from the options: no menus, no player
}

}  // namespace

int main() {
  thePadWordsOfBothPortsReachTheScreenInFront();
  theTitlesStartLeadsToTheMenusWhenTheRunHasThem();
  theMenusEndWithARaceChoiceTheTitleOrTheEnding();
  theRacesExitsLeadBackToTheMenus();
  aRunWithNoMenusScreenHasNoRaceSide();
  anEndingNeedsTheMenus();
  theRaceIsAScreenWithItsOwnExits();
  theResultsLeadToTheReplayAndBack();
  theModesRunInOrderAndChangeOnTheTickAfterDone();
  theRandomStreamIsOneStateAcrossTheScreens();
  theInputReachesTheScreenInFront();
  theStandInsHoldAndEnd();
  theDemoIsAModeBetweenTheTitleAndItself();
  theAttractLoopRunsUntilStart();
  aStartThatEndedTheDemoIsNotTheTitlesOwn();
  withoutADemoScreenTheOldTurnsHold();
  theTitlesExitDecidesTheNextMode();
  theLoadingScreenIsAModeBetweenTheTitlesDemoTurnAndTheDemo();
  return g_failures == 0 ? 0 : 1;
}
