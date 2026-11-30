// The title in the flow (docs/behaviour/flow.md 2.2, title-screen.md 7): the host's adapter over `ui::TitleScreen`, and the flow's rule for how the title ended: Start and the demo's time-out lead to the race (the menus are not a mode, and this test's machine has
// no demo screen), the attract script's time-out leads to a new title (the cinematic is skipped). The title's own numbers are in ui_title_test.
#include <cstdio>

#include "check.h"
#include "core/library_random.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "host/title_flow_screen.h"

int g_failures = 0;

namespace {

using namespace kamata;

ui::TitleConstants constants() {
  ui::TitleConstants c;
  c.spriteDelay = {180, 210, 240, 300};
  return c;
}

// One flow tick at a time until the mode changes or `limit` ticks passed; the number of ticks stepped.
int stepsUntilModeChanges(flow::Flow& flow, bool start, int limit) {
  const flow::Mode before = flow.mode();
  const std::uint64_t entered = flow.ticksInMode();
  for (int i = 1; i <= limit; ++i) {
    flow.step({start});
    if (flow.mode() != before || flow.ticksInMode() < entered + static_cast<std::uint64_t>(i)) return i;
  }
  return -1;
}

void timeOutsAlternate() {
  flow::HoldScreen logo = flow::HoldScreen::forTicks(2);
  host::TitleFlowScreen title(constants());
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({});
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title);
  // The first time-out is the demo's turn: 940 ticks (the title's, see ui_title_test), then the race (this machine has no demo screen).
  CHECK(stepsUntilModeChanges(flow, false, 2000) == 940);
  CHECK(flow.mode() == flow::Mode::Race && flow.hostRunsRace());
}

// The adapter's exits, driven by hand: the first time-out is the demo's, the second the attract script's, the third the demo's again; Start is the menus.
void exitsOfTheScreen() {
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};
  host::TitleFlowScreen title(constants());
  const flow::ScreenExit expected[3] = {flow::ScreenExit::Demo, flow::ScreenExit::Attract, flow::ScreenExit::Demo};
  for (const flow::ScreenExit want : expected) {
    int steps = 0;
    while (title.step({}, context) == flow::ScreenStatus::Running && ++steps < 2000) {}
    CHECK(steps == 939);
    CHECK(title.exit() == want);
    CHECK(title.frame().done());
  }
  for (int i = 0; i < 120; ++i) title.step({}, context);
  CHECK(title.step({true}, context) == flow::ScreenStatus::Running);
  int steps = 1;
  while (title.step({}, context) == flow::ScreenStatus::Running && ++steps < 100) {}
  CHECK(steps == 31 && title.exit() == flow::ScreenExit::Menus);   // the press and 30 more running ticks, then the 32nd call of the fade ends it
  CHECK(random.state == 1);   // the title draws no random number
}

}  // namespace

int main() {
  timeOutsAlternate();
  exitsOfTheScreen();
  if (g_failures == 0) std::printf("host_title_flow: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
