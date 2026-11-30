#include "host/demo_flow_screen.h"

#include <cstdio>

#include "host/demo_race.h"

namespace kamata::host {

flow::ScreenStatus DemoFlowScreen::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  if (restartFailed_) {   // the race cannot start over (said once): the demo has no turn and the title follows
    exit_ = flow::ScreenExit::Next;
    return flow::ScreenStatus::Done;
  }
  if (ticks_ == 0) {
    if (context.shake != nullptr) source_.session().carryShake(*context.shake);
    const core::Status carried = source_.session().carryLibraryRandom(context.random.state);   // the session was made or restarted: no tick has run
    if (!carried.ok()) {
      std::fprintf(stderr, "kamata: the demo ends: %s\n", carried.error.c_str());
      return finish(flow::ScreenExit::Next);
    }
  }
  const auto stepped = stepHeardDemo(source_.session(), source_.sound(), ticks_, source_.plan().frameWord, input.start);
  if (!stepped.ok()) {   // a refusal (a view or a shake that is not ported, demo-camera.md 7) ends the demo, and the title follows
    std::fprintf(stderr, "kamata: the demo ends at its tick %u: %s\n", ticks_, stepped.error.c_str());
    return finish(flow::ScreenExit::Next);
  }
  ++ticks_;
  context.random.state = source_.session().libraryRandom();
  if (context.shake != nullptr) *context.shake = source_.session().shake();
  if (!stepped.value) return flow::ScreenStatus::Running;
  return finish(input.start ? flow::ScreenExit::Menus : flow::ScreenExit::Next);
}

// The demo is over: the race starts over from its start state, so that the next entry begins at its first tick, and the picture in front before it is a picture of nothing. Its sound starts over with it (`RaceSound::restart`:
// the engines would sound on over the title and the menus, since the race's restart does not stop its voices, and the next entry must read back what the first did); what was written to the ring plays out.
flow::ScreenStatus DemoFlowScreen::finish(flow::ScreenExit exit) {
  exit_ = exit;
  ticks_ = 0;
  if (RaceSound* sound = source_.sound()) sound->restart();
  if (const core::Status restarted = source_.session().restart(); !restarted.ok()) {
    std::fprintf(stderr, "kamata: the demo cannot start over, so it is skipped from now on: %s\n", restarted.error.c_str());
    restartFailed_ = true;
  }
  return flow::ScreenStatus::Done;   // (the next demo is loaded behind its wait: `LoadingFlowScreen`)
}

}  // namespace kamata::host
