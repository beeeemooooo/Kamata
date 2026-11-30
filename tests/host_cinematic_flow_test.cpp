// The opening cinematic in the flow (docs/behaviour/flow.md 5.7, cinematic.md 3.4; register D870, D871): the host's adapter over `ui::CinematicScreen` and the machine's order over a made-up plan. The loop of the attract
// is the point: logo, cinematic, title, demo, title, cinematic, title, demo. Start skips the cinematic to the title in the tick it is held; the stream's events reach the seam in the order of the game's. The real timeline (the
// tick the title starts at, 3516) is host_attract_timeline over the disc's plan, and Start at every tick of that plan is
// host_cinematic_skip_sweep_disc; the cinematic's own numbers are in ui_cinematic_test.
#include <cstdio>
#include <vector>

#include "check.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "cinematic_test_plan.h"
#include "flow_test_constants.h"
#include "host/cinematic_flow_screen.h"
#include "host/lead_in.h"
#include "host/title_flow_screen.h"

int g_failures = 0;

namespace {

using namespace kamata;
using tests::makePlan;

using tests::flowTestTitleConstants;

class Recorder final : public host::CinematicStreamSink {
 public:
  void onStream(view::CinematicSound event) override { events.push_back(event); }
  std::vector<view::CinematicSound> events;
};

// The modes in the order the machine enters them, over 2 logo ticks, the cinematic, the title (932 ticks to its time-out and the fade it leaves by), a demo of 3 ticks and so on: the title's toggle gives the demo first and
// the cinematic on its second turn.
void theLoopIsLogoCinematicTitleDemoTitleCinematicTitleDemo() {
  const ui::CinematicPlan plan = makePlan();
  flow::HoldScreen logo = flow::HoldScreen::forTicks(2);
  host::CinematicFlowScreen cinematic(plan);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title, .demo = &demo}, 1);
  std::vector<flow::Mode> order{flow.mode()};
  std::vector<std::uint64_t> lengths;
  std::uint64_t inMode = 0;
  for (int tick = 0; tick < 4000 && order.size() < 9; ++tick) {
    flow.step({});
    ++inMode;
    if (flow.mode() != order.back()) {
      order.push_back(flow.mode());
      lengths.push_back(inMode);
      inMode = 0;
    }
  }
  using flow::Mode;
  const std::vector<Mode> want{Mode::Logo, Mode::Cinematic, Mode::Title, Mode::Demo, Mode::Title, Mode::Cinematic, Mode::Title, Mode::Demo, Mode::Title};
  CHECK(order == want);
  // 6 set-up ticks, 3 + 4 + 4 script ticks and the End step's: 18 ticks, each time the mode is entered (the screen starts again from its set-up).
  CHECK(lengths.size() >= 6 && lengths[0] == 2 && lengths[1] == 18 && lengths[5] == 18);
}

// Start held from a chosen tick of the script ends the cinematic in that tick: the title is in front from the next, with no gap. Start in the set-up is not read (cinematic.md 2.3).
void startSkipsToTheTitleInTheSameTick() {
  const ui::CinematicPlan plan = makePlan();
  for (const int at : {7, 12, 16}) {   // the script's first tick is the 7th of the screen
    flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
    host::CinematicFlowScreen cinematic(plan);
    host::TitleFlowScreen title(flowTestTitleConstants());
    flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
    flow.step({});   // the logo
    CHECK(flow.mode() == flow::Mode::Cinematic);
    for (int tick = 1; tick < at; ++tick) flow.step({});
    CHECK(flow.mode() == flow::Mode::Cinematic);
    flow.step({.start = true});   // the screen's tick `at`
    CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0);
    CHECK(cinematic.frame().phase == view::CinematicPhase::Ended && cinematic.frame().tick == static_cast<std::uint32_t>(at - 1));
  }
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::CinematicFlowScreen cinematic(plan);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
  flow.step({});
  for (int tick = 0; tick < 6; ++tick) flow.step({.start = true});   // Start held through the whole set-up
  CHECK(flow.mode() == flow::Mode::Cinematic);
  flow.step({.start = true});   // the script's first tick reads it
  CHECK(flow.mode() == flow::Mode::Title);
}

// The view keys of the pad (L1 back, R1 on) reach the machine as levels (cinematic.md 2.4; the ui test has the machine's own checks): the picture's view changes on a main tick of a 3D shot, both together cancel, a key held
// on a tick that is not a main tick of a 3D shot is not read, and the next entry's set-up starts the view at 0 again (the original's `0x233158` stores it).
void theViewKeysReachTheMachine() {
  const ui::CinematicPlan plan = makePlan();
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::CinematicFlowScreen cinematic(plan);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
  flow.step({});
  for (int tick = 0; tick < 6; ++tick) flow.step({.r1 = true});   // a key in the set-up is not read
  CHECK(cinematic.frame().view == 0);
  flow.step({});                                                             // the script's first tick: the shot of 3 rows, a main tick
  CHECK(cinematic.frame().view == 0 && cinematic.frame().scene);
  flow.step({.r1 = true});   // R1: 0 -> 1
  CHECK(cinematic.frame().view == 1 && cinematic.frame().scene);
  flow.step({.l1 = true, .r1 = true});    // both: no change
  CHECK(cinematic.frame().view == 1);
  while (flow.mode() == flow::Mode::Cinematic && cinematic.frame().shotKind != view::CinematicShot::Card) flow.step({});
  flow.step({.l1 = true});   // a card's tick: L1 is not read
  CHECK(cinematic.frame().view == 1 && cinematic.frame().shotKind == view::CinematicShot::Card);
  while (flow.mode() == flow::Mode::Cinematic && !cinematic.frame().scene) flow.step({.l1 = true});   // the next shot's first main tick: L1, 1 -> 0
  CHECK(cinematic.frame().view == 0 && cinematic.frame().scene);
  flow.step({.l1 = true});   // L1 again: 0 -> 3
  CHECK(cinematic.frame().view == 3);
  flow.step({.start = true});                 // skip
  CHECK(flow.mode() == flow::Mode::Title);
}

// The lead-in hands the player's L1 and R1 to the screen in front and presses none of them in a scripted run (the scripted press is Start alone).
void theLeadInHandsTheViewKeysOver() {
  const ui::CinematicPlan plan = makePlan();
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::CinematicFlowScreen cinematic(plan);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
  host::LeadIn lead(flow, std::nullopt);
  lead.step(std::nullopt);   // the logo
  for (int tick = 0; tick < 7; ++tick) lead.step(std::nullopt);   // the set-up and the script's first tick
  host::ControlState keys;
  keys.r1 = true;
  lead.step(keys);                   // the shot's second row: R1 reaches the machine
  CHECK(cinematic.frame().view == 1);
  lead.step(std::nullopt);           // its third row, with no controls: no shoulder button is pressed, the view stays
  CHECK(cinematic.frame().view == 1 && cinematic.frame().scene);
  host::LeadIn scripted(flow, 0);   // a scripted Start with no controls: it skips, and no view key is pressed
  scripted.step(std::nullopt);
  CHECK(flow.mode() == flow::Mode::Title);
}

// The seam: the set-up prepares the stream (case 4), starts it in the tick it is ready (case 5), and the End step (or the skip) stops it.
void theStreamEventsReachTheSink() {
  const ui::CinematicPlan plan = makePlan();
  for (const bool skip : {false, true}) {
    Recorder sink;
    flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
    host::CinematicFlowScreen cinematic(plan, &sink);
    host::TitleFlowScreen title(flowTestTitleConstants());
    flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title}, 1);
    flow.step({});
    for (int tick = 0; tick < 5; ++tick) flow.step({});
    CHECK(sink.events == std::vector<view::CinematicSound>{view::CinematicSound::PrepareStream});   // after case 4
    while (flow.mode() == flow::Mode::Cinematic) flow.step({skip});
    const std::vector<view::CinematicSound> want{view::CinematicSound::PrepareStream, view::CinematicSound::StartStream, view::CinematicSound::StopStream};
    CHECK(sink.events == want);
  }
}

// A run with no cinematic screen is as it was: the logo leads to the title.
void withoutTheScreenTheLogoLeadsToTheTitle() {
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::Flow flow({.logo = logo, .title = title}, 1);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title);
}

}  // namespace

int main() {
  theLoopIsLogoCinematicTitleDemoTitleCinematicTitleDemo();
  startSkipsToTheTitleInTheSameTick();
  theViewKeysReachTheMachine();
  theLeadInHandsTheViewKeysOver();
  theStreamEventsReachTheSink();
  withoutTheScreenTheLogoLeadsToTheTitle();
  if (g_failures == 0) std::printf("host_cinematic_flow: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
