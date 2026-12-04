// The attract's demos one after the other over the user's disc (docs/behaviour/demo-selector.md 6, src/host/demo_stage.h; D812): the second demo's race is prepared from its plan (its group, sub, ramp, cars, seed and
// frame word are the plan's), runs 300 ticks with a hash chain; the stage that puts it in place of the first one's, in the same session and frame-builder objects, runs the same 300 ticks to the same hash; the
// fourth demo has its 12 cars. Skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER (exit code 77). No window and no device.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <stdexcept>
#include <string>

#include "check.h"
#include "core/clock.h"
#include "host/demo_race.h"
#include "host/demo_stage.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "load/disc_game.h"
#include "sanitizer_budget.h"

int g_failures = 0;

using namespace kamata;

namespace {

// The chains are compared with each other (the stage's demo against the direct one), never with a stored hash, so 60 ticks under ASan prove the same equality.
constexpr std::uint32_t kTicks = test::forSanitized<std::uint32_t>(300, 60);

// The GPU side of the stage with no device: it counts what the stage asks of it, and the staged scenes alive (made on the loader's thread, destroyed wherever the stage frees them).
class FakeGpu final : public host::SceneGpu {
 public:
  struct Counted final : host::PreparedScene {
    explicit Counted(std::atomic<int>& alive) : live(alive) { ++live; }
    ~Counted() override { --live; }
    std::atomic<int>& live;
  };
  std::unique_ptr<host::PreparedScene> prepare(const host::FrameBuilder&) override {
    ++prepared;
    if (throwPrepare) throw std::runtime_error("prepare");
    return std::make_unique<Counted>(live);
  }
  bool upload(host::PreparedScene&, std::uint32_t slices) override {   // a GPU whose copies are all submitted at once and never finish: nothing here says so to the stage
    if (throwUpload) throw std::runtime_error("upload");
    ++uploads;
    lastSlices = slices;
    return true;
  }
  void commit(host::PreparedScene&) override {
    if (throwCommit) throw std::runtime_error("commit");
    ++committed;
  }
  void retire() override { ++retired; }
  int retired = 0;
  std::atomic<int> prepared{0}, live{0};
  int uploads = 0, committed = 0;
  std::uint32_t lastSlices = 0;
  bool throwPrepare = false, throwUpload = false, throwCommit = false;
};

bool g_hudShown = false;   // any tick of any demo run here drew a HUD (the demo's HUD pass keeps the first demo's map, so none may)

std::uint64_t chainOf(host::RaceSession& session, std::uint32_t frameWord) {
  host::HashChain chain;
  for (std::uint32_t tick = 0; tick < kTicks; ++tick) {
    const auto stepped = session.stepDemo(host::demoTickInput(tick, frameWord), false);
    CHECK(stepped.ok());
    if (!stepped.ok()) break;
    g_hudShown = g_hudShown || session.current().views[0].hud.shown;
    const host::TickHashes hashes = session.hashes();   // (the step makes none)
    chain.add(hashes.state);
    chain.add(hashes.events);
  }
  return chain.value();
}

}  // namespace

int main() {
  test::announceShortForm("host_demo_cycle", "each demo's hash chain covers 60 ticks instead of 300");
  host::RaceOptions options;
  options.threads = 8;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto game = load::DiscGame::open(disc);
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const auto ramps = game.value->demoRamps();
  const auto demoCars = game.value->demoCars();
  CHECK(ramps.ok() && demoCars.ok());
  if (!ramps.ok() || !demoCars.ok()) return 1;
  CHECK((demoCars.value == std::array<std::int32_t, 8>{10, 10, 12, 10, 12, 12, 12, 0}));   // the disc's class tables' counts (group 7 is never picked)

  // The plans of the selector with the real table: the first demo's sound ramp is 5 (the oracle's), the second's 2 (demos.tsv).
  host::DemoPlanner planner(ramps.value, demoCars.value);
  const host::DemoPlan first = planner.next();
  host::DemoPlanner ahead = planner;
  host::DemoPlan second = ahead.next();
  second.frameWord = 17002;   // the oracle's frame word at demo 2's first tick: in the program the wait sets it from the flow's tick (`host_attract_timeline`)
  CHECK(first.pick.ramp == 5 && first.pick.group == 3 && second.pick.group == 0 && second.pick.sub == 1 && second.pick.ramp == 2 && second.seed == 187);

  // The second demo made directly: its start words are the plan's.
  auto direct = host::prepareDemoRace(options, disc, clock, second);
  CHECK(direct.ok());
  if (!direct.ok()) {
    std::printf("%s\n", direct.error.c_str());
    return 1;
  }
  const host::RaceStart& start = direct.value.source.start();
  CHECK(start.selection.group == 0 && start.selection.courseSub == 1 && start.config.courseSub == 1 && start.config.trackChoice == 2 && start.seed == 187 && start.frameWordStart == 17002);
  CHECK(direct.value.session->state().race.carCount == 10);
  const std::uint64_t expected = chainOf(*direct.value.session, second.frameWord);

  // The stage: no demo in place at the start (docs/status/k8/memory.md P3); the first demo's wait starts its load (`beginNext`, the game's own point since 2026-11-24) and puts it in place; the second puts demo 2 in place of it.
  FakeGpu gpu;
  host::DemoStage stage(first, planner, options, disc, nullptr, clock, gpu, true);
  CHECK(!stage.hasDemo() && stage.plan().pick.group == 3 && gpu.prepared == 0);   // nothing loaded before the attract asks
  CHECK(stage.beginNext().pick.group == 3);   // the wait begins: the load starts
  CHECK(stage.beginNext().pick.group == 3);   // a second call changes nothing
  while (!stage.poll()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK(stage.finish().ok() && gpu.prepared == 1 && gpu.committed == 1 && stage.hasDemo() && stage.plan().pick.group == 3);
  const host::RaceSession* const sessionBefore = &stage.session();

  // The cinematic's turn: the demo is released (its scene retired, its race freed), and the plan after it is not chosen yet. The next demo's wait loads demo 2.
  stage.release();
  CHECK(!stage.hasDemo() && gpu.retired == 1);
  CHECK(stage.beginNext().pick.group == 0);   // the wait's plan is the next demo's
  CHECK(stage.beginNext().pick.group == 0);   // a second call before the wait's end changes nothing
  const int uploadsBefore = gpu.uploads;
  while (!stage.poll()) std::this_thread::sleep_for(std::chrono::milliseconds(100));   // the load runs on its thread; its scene's first slice is submitted when it is done (a poll is a wait's tick: a few, not a spin, so that the wait's slices are not used up)
  CHECK(gpu.uploads == uploadsBefore + 1 && gpu.committed == 1 && gpu.lastSlices == 144 - host::DemoStage::kSliceMargin);   // one slice a poll, over the wait's ticks less the margin
  CHECK(stage.poll() && stage.poll() && gpu.uploads == uploadsBefore + 3);   // the GPU never reports its copies done, and the CPU side is ready all the same: the simulation does not wait for it
  stage.setFrameWord(17002);   // the wait's call at the load's `srand`
  CHECK(stage.finish().ok() && gpu.prepared == 2 && gpu.committed == 2);
  CHECK(stage.hasDemo() && stage.plan().pick.group == 0 && stage.session().state().race.carCount == 10);
  (void)sessionBefore;   // (the old race is freed on a task: its address may be reused)
  CHECK(chainOf(stage.session(), stage.plan().frameWord) == expected);

  // A release while the next demo loads (the title's Start, the menus): the load is dropped with no wait, the plan is kept, and the next wait loads the same demo again (the selector is not stepped twice).
  stage.release();
  stage.beginNext();   // the third demo's load starts
  stage.release();    // and is dropped at once
  CHECK(!stage.hasDemo() && gpu.retired == 2);
  // The third and the fourth: the fourth has 12 cars and its plan's wait and frame word.
  CHECK(stage.beginNext().pick.group == 1 && stage.finish().ok());
  CHECK(stage.beginNext().pick.group == 5 && stage.beginNext().cars == 12 && stage.beginNext().wait.loadTicks == 149);
  stage.setFrameWord(41807);
  CHECK(stage.finish().ok() && gpu.committed == 4);
  CHECK(stage.session().state().race.carCount == 12 && stage.session().state().race.computerCount == 12 && stage.plan().frameWord == 41807);

  // A load that finished during the title and was never polled, then released (the title's Start: the menus): its race and its staged scene are freed with no further beginNext or poll (the review's B1:
  // they stayed until the stage's next use, through the menus and the race), and not on this thread.
  {
    FakeGpu counting;
    host::DemoStage idle(first, planner, options, disc, nullptr, clock, counting, true);
    idle.beginNext();
    for (int i = 0; i < 600 && counting.prepared.load() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));   // the load runs to its staged scene: nobody polls
    for (int i = 0; i < 100 && counting.live.load() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(counting.prepared.load() == 1 && counting.live.load() == 1);
    idle.release();
    for (int i = 0; i < 600 && counting.live.load() != 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));   // freed on a task: no beginNext, no poll
    CHECK(counting.live.load() == 0 && !idle.hasDemo() && counting.committed == 0);
  }

  // A GPU that throws in prepare, in upload or in commit: the wait's `finish` fails and the demo in place is kept whole (its session, its plan), each time.
  {
    FakeGpu broken;
    host::DemoStage failing(first, planner, options, disc, nullptr, clock, broken, true);
    CHECK(failing.beginNext().pick.group == 3 && failing.finish().ok() && failing.hasDemo());   // the first wait loads the first demo
    const host::RaceSession* const kept = &failing.session();
    for (int mode = 0; mode < 3; ++mode) {
      broken.throwPrepare = mode == 0, broken.throwUpload = mode == 1, broken.throwCommit = mode == 2;
      failing.beginNext();
      while (!failing.poll()) {}
      const core::Status status = failing.finish();
      CHECK(!status.ok() && &failing.session() == kept && failing.plan().pick.group == 3);
    }
  }
  chainOf(stage.session(), stage.plan().frameWord);   // demo 4 runs its 300 ticks too
  CHECK(!g_hudShown);   // no demo draws the HUD (mode 8), so the HUD pass kept from the first demo, with its course map, is never drawn for another
  if (g_failures == 0) std::printf("host_demo_cycle: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
