// Which of the attract's scenes is dropped, and when (docs/status/k8/memory.md P3, P4, P5b; `host::AttractScenes` driven by the title, `host::TitleFlowScreen`): each title entry tells the attract which turn its
// time-out is (the toggle, title-screen.md 2.5), and the attract drops the other turn's scene; the title's Start drops both. It loads nothing: the demo loads when its wait begins and the cinematic's city when its wait
// begins (owner 2026-11-24: load when the original game does it; `host_loading_flow`). Over fakes that count the calls: no disc, no device.
#include <cstdio>

#include "check.h"
#include "core/library_random.h"
#include "host/attract_scenes.h"
#include "host/title_flow_screen.h"

int g_failures = 0;

namespace {

using namespace kamata;

struct FakeDemo final : host::DemoSource {
  const host::DemoPlan& beginNext() override {
    ++begins;
    return plan_;
  }
  void release() override { ++releases; }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  void setFrameWord(std::uint32_t) override {}
  const host::DemoPlan& plan() const override { return plan_; }
  host::RaceSession& session() override { throw 0; }
  host::FrameBuilder& frames() override { throw 0; }
  int begins = 0, releases = 0;

 private:
  host::DemoPlan plan_{};
};

struct FakeCinematic final : host::CinematicSource {
  void load() override { ++loads; }
  void release() override { ++releases; }
  bool poll(bool) override {
    ++polls;
    return true;
  }
  core::Status finish() override { return core::done(); }
  int loads = 0, releases = 0, polls = 0;
};

ui::TitleConstants constants() {
  ui::TitleConstants c;
  c.spriteDelay = {180, 210, 240, 300};
  return c;
}

// One title entry stepped to its end; Start pressed from the entry's tick `startAt` (none: the time-out). Returns the exit and counts the ticks.
flow::ScreenExit runEntry(host::TitleFlowScreen& title, int startAt, int& ticks) {
  core::LibraryRandomStream random{};
  flow::ScreenContext context{random};
  ticks = 0;
  for (int i = 0; i < 5000; ++i) {
    ++ticks;
    if (title.step({.start = startAt >= 0 && i >= startAt}, context) == flow::ScreenStatus::Done) return title.exit();
  }
  return flow::ScreenExit::Next;
}

void theTitleMovesTheScenes() {
  FakeDemo demo;
  FakeCinematic cinematic;
  host::AttractScenes attract(demo, &cinematic);
  host::TitleFlowScreen title(constants());
  title.useAttract(&attract);
  int ticks = 0;

  // The first entry (after the boot's cinematic): its time-out is the demo's turn. The cinematic is dropped; nothing loads behind the title.
  CHECK(runEntry(title, -1, ticks) == flow::ScreenExit::Demo);
  CHECK(demo.begins == 0 && demo.releases == 0 && cinematic.releases == 1 && cinematic.loads == 0 && cinematic.polls == 0 && ticks > 0);

  // The next entry (after the demo): the cinematic's turn. The demo is dropped; the cinematic's load is its wait's.
  CHECK(runEntry(title, -1, ticks) == flow::ScreenExit::Attract);
  CHECK(demo.begins == 0 && demo.releases == 1 && cinematic.loads == 0 && cinematic.releases == 1);

  // The third: the demo's turn again, left by Start (the menus): both are dropped at its end.
  CHECK(runEntry(title, 60, ticks) == flow::ScreenExit::Menus);
  CHECK(demo.begins == 0 && demo.releases == 2 && cinematic.releases == 3 && cinematic.loads == 0);
}

void withNoCinematicEitherTurnIsTheDemos() {
  FakeDemo demo;
  host::AttractScenes attract(demo, nullptr);
  attract.titleBegins(false);   // the cinematic's turn in a run with no cinematic's scene here: the demo is kept
  CHECK(demo.begins == 0 && demo.releases == 0);
  attract.leave();
  CHECK(demo.releases == 1);
}

}  // namespace

int main() {
  theTitleMovesTheScenes();
  withNoCinematicEitherTurnIsTheDemos();
  if (g_failures == 0) std::printf("host_attract_scenes: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
