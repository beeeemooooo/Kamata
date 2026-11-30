// The assembled attract loop over the user's disc against the oracle's handler word (docs/behaviour/flow.md 5.2, 5.7; demo-selector.md 5, 7): the real logo, title, cinematic and "Now Loading" screens under one `flow::Flow`,
// the demo a stand-in of 7,200 ticks (its own timeline is `demo_camera_lockstep`'s) and the demo source a fake that gives the selector's plans. The oracle's mode boundaries are the writes of the word `0x334E04` in the
// trace `sd-demos-stock` (records 1 to 49,100); a mode's first tick in Kamata is the record after the write. The flow's first tick (the logo's) is the record 28, so a flow tick is the record less 28.
// Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD. No window and no device.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "flow/flow.h"
#include "host/cinematic_flow_screen.h"
#include "host/cinematic_plan.h"
#include "host/demo_source.h"
#include "host/loading_constants.h"
#include "host/loading_flow_screen.h"
#include "host/race_failure.h"
#include "host/logo_flow_screen.h"
#include "host/title_constants.h"
#include "host/title_flow_screen.h"
#include "load/disc_game.h"

int g_failures = 0;

namespace {

using namespace kamata;

constexpr std::uint64_t kRecordOfFlowTickZero = 28;   // the logo's first tick (333 ticks end at the record 360, where the cinematic's set-up is written)

// The plans of the selector, as the program makes them; no race is held.
class PlanSource final : public host::DemoSource {
 public:
  PlanSource(const std::array<std::int32_t, sim::kDemoRampGroups * sim::kDemoSubs>& ramps, const host::DemoCars& cars) : planner_(ramps, cars), plan_(planner_.next()) {}
  const host::DemoPlan& beginNext() override {
    if (shown_) plan_ = planner_.next();   // the first wait is for the demo in place
    shown_ = true;
    return plan_;
  }
  void setFrameWord(std::uint32_t word) override { frameWords.push_back(word); }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  const host::DemoPlan& plan() const override { return plan_; }
  host::RaceSession& session() override { std::abort(); }
  host::FrameBuilder& frames() override { std::abort(); }

 std::vector<std::uint32_t> frameWords;   // what each wait said the demo's first frame word is

 private:
  host::DemoPlanner planner_;
  host::DemoPlan plan_;
  bool shown_ = false;
};

// The demo's stand-in: 7,200 ticks, then done, again at the next demo (the real screen is `DemoFlowScreen`; its length is the clock's).
class DemoStandIn final : public flow::Screen {
 public:
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override {
    if (++stepped_ < 7200) return flow::ScreenStatus::Running;
    stepped_ = 0;
    return flow::ScreenStatus::Done;
  }

 private:
  std::uint32_t stepped_ = 0;
};

struct Boundary {
  flow::Mode mode;
  std::uint64_t firstRecord;
};

// The oracle's changes of the handler word (a write at the record R: the new mode's first tick is R + 1) with the waits (the load's own counters: 145 ticks before a demo, 150 before the fourth, 19 before the cinematic).
const Boundary kOracle[] = {
    {flow::Mode::Cinematic, 361},  {flow::Mode::Title, 3517},    {flow::Mode::Loading, 4457},   {flow::Mode::Demo, 4602},     {flow::Mode::Title, 11802},    {flow::Mode::Loading, 12742},
    {flow::Mode::Cinematic, 12761}, {flow::Mode::Title, 15917},   {flow::Mode::Loading, 16857},  {flow::Mode::Demo, 17002},    {flow::Mode::Title, 24202},   {flow::Mode::Loading, 25142},
    {flow::Mode::Cinematic, 25161}, {flow::Mode::Title, 28317},   {flow::Mode::Loading, 29257},  {flow::Mode::Demo, 29402},    {flow::Mode::Title, 36602},   {flow::Mode::Loading, 37542},
    {flow::Mode::Cinematic, 37561}, {flow::Mode::Title, 40717},   {flow::Mode::Loading, 41657},  {flow::Mode::Demo, 41807},    {flow::Mode::Title, 49007},
};

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const char* disc = folder != nullptr ? folder : chd;
  if (disc == nullptr) {
    std::printf("host_attract_timeline: skipped, no KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "%s\n", game.error.c_str());
    return 1;
  }
  auto logoData = game.value->logoData();
  auto titleData = game.value->titleData();
  auto loadingData = game.value->loadingData();
  auto ramps = game.value->demoRamps();
  auto demoCars = game.value->demoCars();
  auto plan = host::cinematicPlanOf(game.value->files());
  if (!logoData.ok() || !titleData.ok() || !loadingData.ok() || !ramps.ok() || !demoCars.ok() || !plan.ok()) {
    std::fprintf(stderr, "the data: %s %s %s %s %s %s\n", logoData.error.c_str(), titleData.error.c_str(), loadingData.error.c_str(), ramps.error.c_str(), demoCars.error.c_str(), plan.error.c_str());
    return 1;
  }
  PlanSource source(ramps.value, demoCars.value);
  host::LogoFlowScreen logo(logoData.value);
  host::TitleFlowScreen title(host::titleConstantsOf(titleData.value.words));
  host::LoadingFlowScreen loading(host::loadingConstantsOf(loadingData.value.words), source);
  host::CinematicFlowScreen cinematic(plan.value);
  DemoStandIn demo;
  flow::Flow modes({.logo = logo, .cinematic = &cinematic, .title = title, .loading = &loading, .demo = &demo}, 1);

  // Every mode change with its record; the library's state at each reseed of the demos' load (the one change the loading screen makes), with the record of the tick that made it.
  std::vector<Boundary> seen;
  struct Reseed {
    std::uint32_t state;
    std::uint64_t record;
  };
  std::vector<Reseed> reseeds;
  flow::Mode last = modes.mode();
  seen.push_back({last, kRecordOfFlowTickZero});
  const std::uint64_t kEndRecord = 49006 + 3 * 12410;   // the oracle's four demos, and three more by the flow's own timeline
  while (kRecordOfFlowTickZero + modes.ticks() <= kEndRecord) {
    const flow::Mode before = modes.mode();
    const std::uint32_t stateBefore = modes.libraryRandom();
    modes.step({});
    const std::uint64_t record = kRecordOfFlowTickZero + modes.ticks() - 1;   // the record of the tick just stepped
    if (before == flow::Mode::Loading && modes.libraryRandom() != stateBefore) reseeds.push_back({modes.libraryRandom(), record});
    if (modes.mode() != last) {
      last = modes.mode();
      seen.push_back({last, record + 1});
    }
  }
  // The logo is the first entry; the oracle's list starts at the cinematic.
  std::size_t compared = 0;
  for (std::size_t i = 1; i < seen.size() && i - 1 < sizeof(kOracle) / sizeof(kOracle[0]); ++i, ++compared) {
    CHECK(seen[i].mode == kOracle[i - 1].mode && seen[i].firstRecord == kOracle[i - 1].firstRecord);
    if (seen[i].firstRecord != kOracle[i - 1].firstRecord) std::printf("first difference: entry %zu: Kamata %llu, oracle %llu\n", i - 1, static_cast<unsigned long long>(seen[i].firstRecord), static_cast<unsigned long long>(kOracle[i - 1].firstRecord));
  }
  CHECK(compared == sizeof(kOracle) / sizeof(kOracle[0]));   // the entries after the oracle's are the flow's own loop
  // The oracle's `srand` of each demo's load is called with the game's tick number of the call (4534, 16934, 29334, 41744) and the demo's first frame word is 4602, 17002, 29402, 41807: the wait takes both from the
  // flow's own tick (`ScreenContext::tick` plus 28), so they equal the oracle's at all four, and the three later demos follow the flow's own loop [measured here; demo-selector.md 5].
  const std::uint32_t oracleSrand[4] = {4534, 16934, 29334, 41744}, oracleFrame[4] = {4602, 17002, 29402, 41807};
  CHECK(reseeds.size() == 7 && source.frameWords.size() == 7);
  for (std::size_t i = 0; i < reseeds.size() && i < 4; ++i) {
    CHECK(reseeds[i].state == oracleSrand[i] && source.frameWords[i] == oracleFrame[i]);
    if (reseeds[i].state != oracleSrand[i]) std::printf("reseed %zu: state %u, the oracle's %u\n", i, reseeds[i].state, oracleSrand[i]);
  }
  // The fifth demo (group 2) has 12 cars, read from its class table (`DiscGame::demoCars`; the old (group, sub) rule gave it 10): its `srand` is at the counter 88 (cancel limit 86 + 2) instead of 78, so the state is
  // the old 54,139 plus 10 [derived: the flow's own loop; the fourth's wait is 150 ticks, so the fifth is 5 short of the old rule's 54,144 before it].
  if (reseeds.size() > 4) CHECK(reseeds[4].state == 54149);
  // The first cinematic's city loads behind the logo (owner 2026-11-24: the game's background load runs during it): the logo polls it each tick, holds its last picture while it is late (a run played by hand), and puts
  // it in place once at its end; a city that cannot be put in place is a failure of the run, said by the logo.
  {
    struct Late final : host::CinematicSource {
      void load() override { ++loads; }
      void release() override {}
      bool poll(bool held) override {
        heldPolls += held ? 1 : 0;
        return ++polls > lateBy;
      }
      core::Status finish() override {
        ++finishes;
        return fail ? core::failed("the city could not be read") : core::done();
      }
      int loads = 0, polls = 0, lateBy = 0, finishes = 0, heldPolls = 0;
      bool fail = false;
    };
    core::LibraryRandomStream random{};
    flow::ScreenContext context{random};
    int plain = 0;
    host::LogoFlowScreen alone(logoData.value);
    while (alone.step({}, context) == flow::ScreenStatus::Running) ++plain;
    for (const bool fail : {false, true}) {
      Late late;
      late.lateBy = plain + 10;
      late.fail = fail;
      host::RaceFailure failure;
      host::LogoFlowScreen held(logoData.value);
      held.useCinematic(&late, failure);
      int ticks = 0;
      while (held.step({}, context) == flow::ScreenStatus::Running) ++ticks;
      CHECK(ticks == plain + 10 && late.polls == plain + 11 && late.finishes == 1 && late.loads == 0 && late.heldPolls == 11);   // held ten ticks after the logo's own last, then put in place once
      CHECK(failure.any() == fail);
    }
    Late ready;   // a city that is there: the logo is not held, and it is put in place at the end
    host::RaceFailure failure;
    host::LogoFlowScreen unheld(logoData.value);
    unheld.useCinematic(&ready, failure);
    int ticks = 0;
    while (unheld.step({}, context) == flow::ScreenStatus::Running) ++ticks;
    CHECK(ticks == plain && ready.finishes == 1 && !failure.any());
  }
  if (g_failures == 0) std::printf("host_attract_timeline: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
