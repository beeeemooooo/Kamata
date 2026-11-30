// The "Now Loading" screen in the flow (docs/behaviour/loading-screen.md 1, 4, 5; demo-selector.md 5, 6): the host's adapter over `ui::LoadingScreen` with a fake `DemoSource`, and the machine's order logo, title,
// loading, demo. The tick alignment is the point: the title's last tick, the 144 counters, the black set-up tick and the demo's first tick are the oracle's records 4456, 4457 to 4600, 4601 and 4602. A cancelled wait
// does not wait for the load, a load that failed ends in Back, the load's `srand` is made at its counter. The loading screen's own numbers are in ui_loading_test; the made-up words here are not the game's.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>

#include "check.h"
#include "core/library_random.h"
#include "core/memory_failure.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "host/demo_source.h"
#include "host/lead_in.h"
#include "host/loading_constants.h"
#include "host/loading_flow_screen.h"
#include "host/race_failure.h"
#include "host/title_flow_screen.h"

int g_failures = 0;

namespace {

using namespace kamata;

ui::TitleConstants titleConstants() {
  ui::TitleConstants c;
  c.spriteDelay = {180, 210, 240, 300};
  return c;
}

assets::LoadingWords words() {
  assets::LoadingWords w;
  for (std::uint32_t i = 0; i < assets::kLoadingPieces; ++i) w.pieces[i] = {.u = static_cast<std::int16_t>(16 * i), .v = 0, .width = 480, .height = 352, .anchorX = 240, .anchorY = 192, .centreX = 0x8000, .centreY = 0x8010, .threshold = static_cast<std::int16_t>(2 * i)};
  w.curve = {{{0.25f, 8.0f, 0.0f, 0.0f}, {0.5f, 4.0f, 12.0f, 12.0f}, {3.0f, 2.0f, 4.0f, 16.0f}, {1.0f, 0.5f, 4.0f, 20.0f}}};
  w.scaleStep = 0.01f, w.scaleBase = 0.5f, w.growStep = 0.02f;
  return w;
}

// A source that holds no race: it counts the calls the screen makes, gives the wait the plan the test set and fails the `finish` the test says. The first demo's wait of the oracle: 144 counters, Start up to 76, the
// load's `srand` at the counter 78.
class FakeSource final : public host::DemoSource {
 public:
  FakeSource() {
    plan_.wait = {.loadTicks = 144, .cancelUntil = 76};
    plan_.reseedAt = 78;
  }
  void setFrameWord(std::uint32_t word) override { frameWord = word; }
  const host::DemoPlan& beginNext() override {
    ++begins;
    return plan_;
  }
  bool poll() override {
    ++polls;
    return polls > lateBy;   // a load that is not ready for the first `lateBy` polls
  }
  core::Status finish() override {
    ++finishes;
    return failFinish ? core::failed("the demo's scene could not be made") : core::done();
  }
  const host::DemoPlan& plan() const override { return plan_; }
  host::RaceSession& session() override { std::abort(); }
  host::FrameBuilder& frames() override { std::abort(); }

  std::uint32_t frameWord = 0;
  int begins = 0, finishes = 0, polls = 0, lateBy = 0;
  bool failFinish = false;

 private:
  host::DemoPlan plan_;
};

// The constants that cross from the assets layer's words to the ui layer's are the same numbers.
void theWordsCrossAsTheyAre() {
  const ui::LoadingConstants c = host::loadingConstantsOf(words());
  CHECK(c.pieces[3].u == 48 && c.pieces[9].threshold == 18 && c.pieces[0].centreY == 0x8010 && c.curve[2][3] == 16.0f && c.scaleBase == 0.5f && c.growStep == 0.02f);
}

// The oracle's records: the title's first tick is 3517 and its last 4456, so the loading screen's first tick is 4457 and its last (the black set-up tick) 4601, and the demo's first tick is record 4602.
void theTicksAlignWithTheOraclesRecords() {
  FakeSource source;
  flow::HoldScreen logo = flow::HoldScreen::forTicks(2);
  host::TitleFlowScreen title(titleConstants());
  host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
  flow.step({});
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Title);
  const std::uint64_t titleFirst = flow.ticks();   // the flow's tick count before the title's first tick
  int titleTicks = 0;
  while (flow.mode() == flow::Mode::Title && titleTicks < 2000) flow.step({}), ++titleTicks;
  CHECK(titleTicks == 940 && flow.mode() == flow::Mode::Loading && flow.ticksInMode() == 0);   // records 3517 to 4456
  CHECK(source.begins == 0);                                                                   // the wait has not begun: its first step asks
  int loadingTicks = 0;
  const view::LoadingFrame* last = nullptr;
  while (flow.mode() == flow::Mode::Loading && loadingTicks < 1000) {
    flow.step({});
    ++loadingTicks;
    last = &loading.frame();
    if (loadingTicks <= 144) CHECK(last->drawn && last->counter == static_cast<std::uint32_t>(loadingTicks));   // records 4457 to 4600: the counters 1 to 144
    if (loadingTicks == 77) CHECK(flow.libraryRandom() == 1);                                                       // before the load's `srand`
    if (loadingTicks == 78) CHECK(flow.libraryRandom() == titleFirst + 940 + 77 + 28 && source.frameWord == flow.libraryRandom() + (144 - 78) + 2);   // the counter 78: the flow's tick plus the boot's, and the frame word that follows
  }
  CHECK(loadingTicks == 145 && last != nullptr && !last->drawn && last->layers.empty());   // record 4601: the black set-up tick
  CHECK(flow.mode() == flow::Mode::Demo && flow.ticksInMode() == 0);
  CHECK(flow.ticks() - titleFirst == 940 + 145);   // the demo's first tick is the next one: record 3517 + 940 + 145 = 4602
  CHECK(source.begins == 1 && source.finishes == 1);
  CHECK(std::holds_alternative<const view::LoadingFrame*>(loading.picture()));
  CHECK(flow.libraryRandom() == titleFirst + 940 + 77 + 28);   // the animation draws none after it
}

// Start at the counters 1, 40 and 76 cancels the load without waiting for it (`finish` is not called): the picture of the tick is the loading picture, the next tick is a new title's first (its build), and Start is
// not masked there. Start at 77 does nothing. The next wait takes the same source again (`beginNext` is the source's to answer).
void startCancelsTheLoadEarly() {
  for (const int at : {1, 40, 76}) {
    FakeSource source;
    flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
    host::TitleFlowScreen title(titleConstants());
    host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
    flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
    flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
    while (flow.mode() != flow::Mode::Loading) flow.step({});
    for (int counter = 1; counter < at; ++counter) flow.step({});
    flow.step({true});
    CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0 && loading.frame().counter == static_cast<std::uint32_t>(at) && loading.frame().drawn);
    CHECK(source.begins == 1 && source.finishes == 0);   // the load is left to the source: the screen did not wait for it
    flow.step({true});   // the title's first tick of the new entry: Start is held and is not masked, but the title is building
    CHECK(!title.frame().drawn && title.frame().phase == view::TitlePhase::Loading);
  }
  FakeSource source;
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(titleConstants());
  host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
  while (flow.mode() != flow::Mode::Loading) flow.step({});
  for (int counter = 1; counter < 77; ++counter) flow.step({});
  flow.step({true});
  CHECK(flow.mode() == flow::Mode::Loading && loading.frame().counter == 77);
}

// A load that failed (the demo's race or its scene) ends the wait in a new title, as Start does; the load's `srand` was made at its counter before the failure was known (documented: demo-selector.md 5).
void aFailedLoadEndsInBack() {
  FakeSource source;
  source.failFinish = true;
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(titleConstants());
  host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
  while (flow.mode() != flow::Mode::Loading) flow.step({});
  for (int tick = 0; tick < 145; ++tick) flow.step({});
  CHECK(source.finishes == 1);
  CHECK(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0);   // not the demo: a new title
  CHECK(flow.libraryRandom() != 1);
}

// A load that is late at the end of the wait holds the black set-up tick (no picture stalls, the demo comes later); `finish` is called once, when the source says it is ready.
void aLateLoadHoldsTheLastPicture() {
  FakeSource source;
  source.lateBy = 144 + 1 + 10;   // not ready at the wait's last tick and ten ticks after it
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(titleConstants());
  host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .title = title, .loading = &loading, .demo = &demo}, 1);
  while (flow.mode() != flow::Mode::Loading) flow.step({});
  for (int tick = 0; tick < 145; ++tick) flow.step({});
  CHECK(flow.mode() == flow::Mode::Loading && source.finishes == 0 && !loading.frame().drawn);   // held on the black tick
  for (int tick = 0; tick < 10; ++tick) flow.step({});
  CHECK(flow.mode() == flow::Mode::Loading && source.finishes == 0);
  flow.step({});
  CHECK(flow.mode() == flow::Mode::Demo && source.finishes == 1 && source.begins == 1);
}

// The title's second turn (Attract) waits 19 ticks, the counters 1 to 19 of the same animation with no demo load and no black tick, and then the cinematic: the oracle's records 12742 to 12760 and 12761 (the cinematic's
// first tick). The source is not asked: the first turn (the demo's) is the only one that loads.
void theCinematicHasItsOwnWait() {
  FakeSource source;
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(titleConstants());
  host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source);
  struct Again final : flow::Screen {   // a screen that lasts `ticks` ticks each time it is entered
    flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override {
      if (++stepped < ticks) return flow::ScreenStatus::Running;
      stepped = 0;
      return flow::ScreenStatus::Done;
    }
    std::uint32_t ticks = 3, stepped = 0;
  } demo, cinematic;
  flow::Flow flow({.logo = logo, .cinematic = &cinematic, .title = title, .loading = &loading, .demo = &demo}, 1);
  while (flow.mode() != flow::Mode::Demo) flow.step({});
  CHECK(source.begins == 1 && source.finishes == 1);
  while (flow.mode() != flow::Mode::Title) flow.step({});
  while (flow.mode() == flow::Mode::Title) flow.step({});   // the second time-out: the attract script's turn
  CHECK(flow.mode() == flow::Mode::Loading && flow.ticksInMode() == 0);
  int ticks = 0;
  while (flow.mode() == flow::Mode::Loading && ticks < 100) {
    flow.step({true});   // Start does not cancel it
    ++ticks;
    if (ticks <= 19) CHECK(loading.frame().drawn && loading.frame().counter == static_cast<std::uint32_t>(ticks));
  }
  CHECK(ticks == 19 && flow.mode() == flow::Mode::Cinematic && flow.ticksInMode() == 0);
  CHECK(source.begins == 1 && source.finishes == 1);   // the wait did not touch the demo's source
}

// The cinematic's scene (docs/status/k8/memory.md P4): the wait starts its load when it begins (the game's own point, owner 2026-11-24) and polls it on each tick; one that is late holds the wait's last picture until it is ready, then puts it in place once; one that
// cannot be loaded ends the wait as Back (a new title follows), saying why.
void aLateCinematicHoldsItsWait() {
  struct FakeCinematic final : host::CinematicSource {
    void load() override { ++loads; }
    void release() override {}
    bool poll(bool held) override {
      heldPolls += held ? 1 : 0;
      CHECK(loads == 1);   // the load began with the wait, before the first poll, and only once
      return ++polls > lateBy;
    }
    core::Status finish() override {
      ++finishes;
      return fail ? core::failed("the city could not be read") : core::done();
    }
    int heldPolls = 0, loads = 0, polls = 0, lateBy = 25, finishes = 0;
    bool fail = false;
  };
  for (const bool fail : {false, true}) {
    FakeSource source;
    FakeCinematic cinematic;
    cinematic.fail = fail;
    host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source, nullptr, nullptr, &cinematic);
    core::LibraryRandomStream random{1};
    flow::ScreenContext context{random};
    context.entered = flow::ScreenExit::Attract;
    int ticks = 0;
    while (loading.step({}, context) == flow::ScreenStatus::Running && ticks < 100) ++ticks;
    CHECK(ticks + 1 == 26 && cinematic.finishes == 1 && loading.frame().counter == 19 && cinematic.heldPolls == 8);   // the polls from the 19th (the wait's last picture) on are told it is held: the copies go at once   // the 19 counters, then held until the 26th poll is ready; the last picture is the 19th counter's
    CHECK(loading.exit() == (fail ? flow::ScreenExit::Back : flow::ScreenExit::Attract));
  }
}

// A screen that is done at every tick with the exit it was given: the title's Start, the menus' race choice.
class Exits final : public flow::Screen {
 public:
  explicit Exits(flow::ScreenExit exit) : exit_(exit) {}
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override { return flow::ScreenStatus::Done; }
  flow::ScreenExit exit() const override { return exit_; }

 private:
  flow::ScreenExit exit_;
};

// The player's race load the wait follows: counts the calls, is late for the first `lateBy` polls, fails the finish when told.
class FakeLoads final : public host::RaceLoads {
 public:
  void load(const host::RaceStart&) override {}
  core::Status reload() override { return core::done(); }
  bool poll() override { return ++polls > lateBy; }
  core::Status finish() override { return ++finishes > 0 && failFinish ? core::failed(failText, failKind) : core::done(); }
  int polls = 0, finishes = 0, lateBy = 0;
  bool failFinish = false;
  std::string failText = "the race's scene could not be made";
  core::ErrorKind failKind = core::ErrorKind::Failed;
};

// What the run's dialog would be told (K10 H1).
class RecordedProblems final : public host::ProblemSink {
 public:
  void tell(const std::string& what, const std::string& detail) override {
    ++told;
    lastWhat = what;
    lastDetail = detail;
  }
  int told = 0;
  std::string lastWhat, lastDetail;
};

// The wait for the player's race (ours, D1045): entered from the menus' race choice it is `kPlayerWaitTicks` counters and the black tick, Start does not cancel it, the load is polled at every tick and finished once at the end, and the
// source of the demos is not touched; the race follows. A late load holds the black tick; a load that failed ends in the title.
void theWaitForThePlayersRace() {
  for (const int variant : {0, 1, 2, 3}) {   // on time, late, failed, failed for want of memory (given up: the run goes on)
    FakeSource source;
    FakeLoads loads;
    loads.lateBy = variant == 1 ? static_cast<int>(host::kPlayerWaitTicks) + 1 + 7 : 0;
    loads.failFinish = variant >= 2;
    if (variant == 3) loads.failKind = core::ErrorKind::OutOfMemory;
    RecordedProblems problems;
    flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
    Exits title(flow::ScreenExit::Menus), menus(flow::ScreenExit::RaceChosen);
    host::RaceFailure failure;
    host::LoadingFlowScreen loading(host::loadingConstantsOf(words()), source, &loads, &failure, nullptr, &problems);
    flow::HoldScreen race = flow::HoldScreen::forTicks(3);
    flow::Screens screens{.logo = logo, .title = title};
    screens.menus = &menus;
    screens.loading = &loading;
    screens.race = &race;
    flow::Flow flow(screens, 1);
    const host::LeadIn leadIn(flow, std::nullopt, {}, {}, {}, &failure);
    flow.step({});   // the logo
    flow.step({});   // the title: Start
    CHECK(flow.mode() == flow::Mode::Menus);
    flow.step({});   // the choice
    CHECK(flow.mode() == flow::Mode::Loading);
    std::uint32_t ticks = 0;
    while (flow.mode() == flow::Mode::Loading && ticks < 1000) {
      CHECK(!leadIn.escapeQuits());   // nor does Escape close the program: the player chose this race (D1051)
      flow.step({true});   // Start does not cancel this wait
      ++ticks;
      if (ticks <= host::kPlayerWaitTicks) CHECK(loading.frame().drawn && loading.frame().counter == ticks);
    }
    CHECK(source.begins == 0 && source.finishes == 0 && loads.finishes == 1);
    CHECK(ticks == host::kPlayerWaitTicks + 1 + (variant == 1 ? 8 : 0));   // the late load: not ready for the first wait + 8 polls
    CHECK(loads.polls == static_cast<int>(ticks));
    CHECK(flow.mode() == (variant >= 2 ? flow::Mode::Menus : flow::Mode::Race));
    // A load that failed is a failure of the run, not only a way back to the title: the loop ends the run with the cause and exit 1 (host_race_loop).
    CHECK(failure.any() == (variant == 2) && leadIn.failed() == (variant == 2));
    if (variant == 2) CHECK(leadIn.failure().find("scene could not be made") != std::string::npos);
    // A load that ran out of memory is given up and told (the dialog): the run goes on, back at the menus, and the sink hears of it exactly once (K10 H1).
    CHECK(problems.told == (variant == 3 ? 1 : 0));
    if (variant == 3) CHECK(problems.lastDetail.find("scene") != std::string::npos && problems.lastWhat.find("memory") != std::string::npos);
  }
}

}  // namespace

int main() {
  theWordsCrossAsTheyAre();
  theTicksAlignWithTheOraclesRecords();
  startCancelsTheLoadEarly();
  aFailedLoadEndsInBack();
  aLateLoadHoldsTheLastPicture();
  theCinematicHasItsOwnWait();
  aLateCinematicHoldsItsWait();
  theWaitForThePlayersRace();
  if (g_failures == 0) std::printf("host_loading_flow: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
