#include "host/loading_flow_screen.h"

#include <cassert>
#include <cstdio>

#include "flow/flow.h"
#include "host/loading_constants.h"

namespace kamata::host {

// The wait is told apart by how the screen before it ended (`ScreenContext::entered`). A wait for the player's race (entered from the menus' race choice or the pause menu's retire) has the race loader: `checkFlowParts` refuses a flow
// that has the races and not the loader. The animation draws no random number (loading-screen.md 6).
flow::ScreenStatus LoadingFlowScreen::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  if (!waiting_) {
    const bool forPlayer = flow::waitsForPlayersRace(context.entered);   // a retire, or the menus' typed choice (K8 H0: the one test the flow and this agree on)
    assert(!forPlayer || races_ != nullptr);
    waiting_ = true;
    failed_ = false;
    kind_ = forPlayer ? Kind::Player : (context.entered == flow::ScreenExit::Attract ? Kind::Cinematic : Kind::Demo);
    if (kind_ == Kind::Player) {   // the player's race: a wait of its own that Start does not cancel (the choice is made), and the race's load, not a demo's
      plan_ = DemoPlan{};
      loading_ = ui::LoadingScreen(constants_, {.loadTicks = kPlayerWaitTicks, .cancelUntil = 0, .forCinematic = false});
    } else if (kind_ == Kind::Cinematic) {   // the title's other turn: the cinematic's own load, with no demo in it (loading-screen.md 1.5)
      if (cinematic_ != nullptr) cinematic_->load();   // the game loads the cinematic's pack behind this wait (`0x23DC98`; owner 2026-11-24: load when the original game does it)
      plan_ = DemoPlan{};
      loading_ = ui::LoadingScreen(constants_, {.loadTicks = kCinematicWaitTicks, .cancelUntil = 0, .forCinematic = true});
    } else {
      plan_ = source_.beginNext();
      loading_ = ui::LoadingScreen(constants_, plan_.wait);
    }
  }
  if (!holding_) frame_ = loading_.step(input.start);
  switch (kind_) {
    case Kind::Player: return stepPlayer();
    case Kind::Cinematic: return stepCinematic();
    case Kind::Demo: break;
  }
  return stepDemo(input, context);
}

// The player's race: the load goes on while the wait is shown, and a late one holds the black tick (no picture stalls).
flow::ScreenStatus LoadingFlowScreen::stepPlayer() {
  const bool loaded = races_->poll();
  if (!frame_.done()) return flow::ScreenStatus::Running;
  if (!loaded) {
    holding_ = true;
    return flow::ScreenStatus::Running;
  }
  holding_ = false;
  waiting_ = false;
  const core::Status swapped = races_->finish();
  if (!swapped.ok() && problems_ != nullptr && swapped.outOfMemory()) {   // the memory ran out: the race is given up with the game still running, back at the menus (a retire: the title), not a failure of the run
    std::fprintf(stderr, "kamata: the race cannot be loaded, the screen before it follows: %s\n", swapped.error.c_str());
    problems_->tell("The race could not be loaded because the memory ran out.", swapped.error);
    failed_ = true;
  } else if (!swapped.ok()) {
    if (failure_ != nullptr) failure_->set("the race cannot be loaded: " + swapped.error);   // ends the run with the cause (the lead-in shows it to the loop)
    else std::fprintf(stderr, "kamata: the race cannot be loaded, the screen before it follows: %s\n", swapped.error.c_str());   // the title, or the menus in a run that has them
    failed_ = true;
  }
  return flow::ScreenStatus::Done;
}

// The cinematic's wait: its scene's load, started with the wait, goes on, a late one holds the last picture, and its end puts the scene in place.
flow::ScreenStatus LoadingFlowScreen::stepCinematic() {
  const bool ready = cinematic_ == nullptr || cinematic_->poll(frame_.done());
  if (!frame_.done()) return flow::ScreenStatus::Running;
  if (!ready) {
    holding_ = true;
    return flow::ScreenStatus::Running;
  }
  holding_ = false;
  waiting_ = false;
  if (cinematic_ != nullptr) {
    if (const core::Status placed = cinematic_->finish(); !placed.ok()) {
      std::fprintf(stderr, "kamata: the cinematic cannot be loaded, the title follows: %s\n", placed.error.c_str());
      failed_ = true;
    }
  }
  return flow::ScreenStatus::Done;
}

// The demo's wait: the load (started by `beginNext`) goes on while it is shown, its `srand` is made at its counter, a late load holds the black set-up tick, and its end puts the demo's race in place.
flow::ScreenStatus LoadingFlowScreen::stepDemo(const flow::ScreenInput&, flow::ScreenContext& context) {
  const bool ready = source_.poll();
  if (frame_.drawn && frame_.counter == plan_.reseedAt) {   // the demo load's `srand`, with the game's tick number of the call (demo-selector.md 5)
    context.random.state = static_cast<std::uint32_t>(context.tick) + kGameTicksBeforeFlow;
    source_.setFrameWord(context.random.state + (plan_.wait.loadTicks - plan_.reseedAt) + 2);   // the set-up tick and the demo's first follow the counters
  }
  if (!frame_.done()) return flow::ScreenStatus::Running;
  if (frame_.exit == view::LoadingExit::Demo && !ready) {   // a late load delays the demo: the black set-up tick goes on, no picture stalls
    holding_ = true;
    return flow::ScreenStatus::Running;
  }
  holding_ = false;
  waiting_ = false;
  if (frame_.exit == view::LoadingExit::Demo) {
    const core::Status swapped = source_.finish();
    if (!swapped.ok()) {
      std::fprintf(stderr, "kamata: the demo cannot be loaded, the title follows: %s\n", swapped.error.c_str());
      failed_ = true;
    }
  }
  return flow::ScreenStatus::Done;
}

// Read after a step that returned Done (screen.h): the exit is then Demo or Back.
flow::ScreenExit LoadingFlowScreen::exit() const {
  assert(frame_.done());
  if (failed_) return flow::ScreenExit::Back;
  switch (frame_.exit) {
    case view::LoadingExit::Cinematic: return flow::ScreenExit::Attract;
    case view::LoadingExit::Demo: return flow::ScreenExit::Next;
    case view::LoadingExit::Back: return flow::ScreenExit::Back;
    case view::LoadingExit::None: break;
  }
  return flow::ScreenExit::Next;
}

}  // namespace kamata::host
