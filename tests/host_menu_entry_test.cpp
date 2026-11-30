// The menus' entry from the title (fast boot C, host/menu_entry_flow_screen.h) over a fake arrival and a fake menus screen, with no disc: the game's 94 ticks (92 drawn with the counter 1 to 92, then two
// black), the library's reseed at the entry's tick 31 with the game's tick number, the menus asked for at tick 92 (polled in a run played by hand, which holds the animation while they are not there; waited
// for otherwise), the forwarding to the menus after the entry, an entry from a race that goes to the menus at once, a later entry from the title that runs the ticks again without a second attach, and a
// failed setup said through the run's failure.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <variant>

#include "check.h"
#include "core/library_random.h"
#include "flow/screen.h"
#include "host/loading_constants.h"
#include "host/menu_entry_flow_screen.h"
#include "host/menu_loader.h"

int g_failures = 0;

namespace {

using namespace kamata;

// Stands for the menus' parts: the entry hands the pointer on to `attach` and never reads it.
alignas(host::MenuParts) unsigned char g_partsStorage[sizeof(host::MenuParts)];
const host::MenuParts* fakeParts() { return reinterpret_cast<const host::MenuParts*>(g_partsStorage); }

class FakeArrival final : public host::MenuArrival {
 public:
  int pollsUntilReady = 0;   // polls that answer "not yet" before the parts
  std::string error;         // a failed setup
  int polls = 0, finishes = 0, begins = 0;
  void begin() override { ++begins; }
  core::Outcome<const host::MenuParts*> poll() override {
    ++polls;
    if (!error.empty()) return core::Outcome<const host::MenuParts*>::failure(error);
    if (polls <= pollsUntilReady) return core::Outcome<const host::MenuParts*>::success(nullptr);
    return core::Outcome<const host::MenuParts*>::success(fakeParts());
  }
  core::Outcome<const host::MenuParts*> finish() override {
    ++finishes;
    if (!error.empty()) return core::Outcome<const host::MenuParts*>::failure(error);
    return core::Outcome<const host::MenuParts*>::success(fakeParts());
  }
};

// The menus' screen: counts its steps, ends with the exit it is told, and has a picture of its own.
class FakeMenus final : public flow::Screen, public host::ScreenPictureSource {
 public:
  int steps = 0;
  std::uint64_t lastTick = 0;
  flow::ScreenExit lastEntered = flow::ScreenExit::Next;
  flow::ScreenExit exitWith = flow::ScreenExit::Next;
  view::TitleFrame frame;
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext& context) override {
    ++steps;
    lastTick = context.tick;
    lastEntered = context.entered;
    return exitWith == flow::ScreenExit::Next ? flow::ScreenStatus::Running : flow::ScreenStatus::Done;
  }
  flow::ScreenExit exit() const override { return exitWith; }
  host::ScreenPicture picture() const override { return &frame; }
};

struct Run {
  FakeArrival arrival;
  FakeMenus menus;
  bool attachFails = false;
  host::RaceFailure failure;
  ui::LoadingConstants constants{};
  int attaches = 0;
  std::uint64_t attachedAtTick = 0;
  std::uint64_t tick = 100;   // the flow's tick of the entry's first
  core::LibraryRandomStream random{7};
  std::unique_ptr<host::MenuEntryFlowScreen> screen;

  explicit Run(bool hold) {
    screen = std::make_unique<host::MenuEntryFlowScreen>(host::MenuEntryFlowScreen::Parts{
        .arrival = arrival,
        .attach = [this](const host::MenuParts& parts) {
          ++attaches;
          attachedAtTick = tick;
          CHECK(&parts == fakeParts());
          if (attachFails) return core::Outcome<host::MenuEntryFlowScreen::Menus>::failure("no menus");
          return core::Outcome<host::MenuEntryFlowScreen::Menus>::success({.screen = &menus, .picture = &menus});
        },
        .loading = &constants,
        .sound = nullptr,
        .holdLateLoad = hold,
        .failure = &failure});
  }
  // One tick of a stay entered by `entered` (the title's Start: Menus).
  flow::ScreenStatus step(flow::ScreenExit entered = flow::ScreenExit::Menus) {
    flow::ScreenContext context{random};
    context.entered = entered;
    context.tick = tick;
    const flow::ScreenStatus status = screen->step({}, context);
    ++tick;
    return status;
  }
  bool showsLoading() const { return std::holds_alternative<const view::LoadingFrame*>(screen->picture()); }
  const view::LoadingFrame& loading() const { return *std::get<const view::LoadingFrame*>(screen->picture()); }
};

void timelineReseedAndForwarding() {
  Run run(false);
  for (std::uint32_t i = 0; i < host::kMenuEntryDrawnTicks; ++i) {
    CHECK(run.step() == flow::ScreenStatus::Running);
    CHECK(run.arrival.begins == 1);   // the build starts with the entry's first tick (the game's loader), long before the ask at tick 92
    CHECK(run.loading().drawn && run.loading().counter == i + 1);   // the handler's first tick falls through into the loader, which draws counter 1
    if (i == host::kMenuEntryReseedTick) CHECK(run.random.state == 100 + host::kMenuEntryReseedTick + host::kGameTicksBeforeFlow);   // `0x299718`'s srand: the game's tick number
    if (i < host::kMenuEntryReseedTick) CHECK(run.random.state == 7);
  }
  CHECK(run.arrival.polls == 0 && run.arrival.finishes == 0);
  run.step();   // the loader's last state: the menus are waited for here (a run not played by hand), nothing is drawn
  CHECK(run.arrival.finishes == 1 && run.arrival.polls == 0 && run.attaches == 1 && run.attachedAtTick == 100 + host::kMenuEntryDrawnTicks);
  CHECK(!run.loading().drawn && run.screen->attached() && run.screen->entering());
  run.step();   // the handler's state 2: black, the last of the entry
  CHECK(!run.loading().drawn && !run.screen->entering() && run.menus.steps == 0 && run.screen->exit() == flow::ScreenExit::Next);
  // From here the menus: their steps, their picture, their exit.
  CHECK(run.step() == flow::ScreenStatus::Running && run.menus.steps == 1 && run.menus.lastTick == 100 + host::kMenuEntryTicks && !run.showsLoading());
  run.menus.exitWith = flow::ScreenExit::RaceChosen;
  CHECK(run.step() == flow::ScreenStatus::Done && run.screen->exit() == flow::ScreenExit::RaceChosen && run.menus.steps == 2);
  // Back from a race (a gap in the ticks, entered Finished): the menus at once, no entry.
  run.menus.exitWith = flow::ScreenExit::Next;
  run.tick += 300;
  CHECK(run.step(flow::ScreenExit::Finished) == flow::ScreenStatus::Running && run.menus.steps == 3 && run.menus.lastEntered == flow::ScreenExit::Finished && !run.screen->entering());
  // Back to the title and Start again: the 94 ticks again (the counter from 1), with no second ask and no second attach.
  run.tick += 500;
  const std::uint64_t again = run.tick;
  run.step();
  CHECK(run.screen->entering() && run.loading().counter == 1 && run.menus.steps == 3);
  for (std::uint32_t i = 1; i < host::kMenuEntryTicks; ++i) run.step();
  CHECK(!run.screen->entering() && run.attaches == 1 && run.arrival.finishes == 1 && run.arrival.begins == 1 && run.random.state == again + host::kMenuEntryReseedTick + host::kGameTicksBeforeFlow);
  run.step();
  CHECK(run.menus.steps == 4);
}

void lateMenusHoldTheAnimation() {
  Run run(true);
  run.arrival.pollsUntilReady = 5;
  for (std::uint32_t i = 0; i < host::kMenuEntryDrawnTicks; ++i) run.step();
  for (int held = 0; held < 5; ++held) {   // not there yet: the loader's wait goes on drawing, the counter goes on
    run.step();
    CHECK(run.loading().drawn && run.loading().counter == host::kMenuEntryDrawnTicks + 1 + static_cast<std::uint32_t>(held));
    CHECK(run.attaches == 0);
  }
  run.step();   // there: attached, and the loader's last state draws nothing
  CHECK(run.arrival.polls == 6 && run.arrival.finishes == 0 && run.attaches == 1 && run.attachedAtTick == 100 + host::kMenuEntryDrawnTicks + 5);
  CHECK(!run.loading().drawn);
  run.step();
  run.step();
  CHECK(run.menus.steps == 1 && run.menus.lastTick == 100 + host::kMenuEntryTicks + 5);   // the held ticks moved the menus' first
}

void failures() {
  {
    Run run(true);   // the setup failed: said once, the entry holds black
    run.arrival.error = "the menus' disc: gone";
    for (std::uint32_t i = 0; i <= host::kMenuEntryDrawnTicks; ++i) run.step();
    CHECK(run.attaches == 0 && run.failure.message() == "the menus cannot be loaded: the menus' disc: gone");
    run.step();
    CHECK(run.arrival.polls == 1 && !run.loading().drawn && run.screen->entering());
  }
  {
    Run run(false);   // the screens could not be made
    run.attachFails = true;
    for (std::uint32_t i = 0; i <= host::kMenuEntryDrawnTicks; ++i) run.step();
    CHECK(run.attaches == 1 && run.failure.message() == "the menus cannot be loaded: no menus" && !run.screen->attached());
  }
}

// The menus' worker starts with the entry (owner 2026-11-24), not with the loader: the constructor starts nothing, `begin` starts it once, and a caller that never says it has begun still gets it from its first ask.
void theLoaderStartsOnlyWhenAsked() {
  const host::RaceOptions options;
  const auto gpuParts = [](host::MenuSetup&) { return core::Outcome<const host::MenuCarGate*>::success(nullptr); };
  {
    host::MenuLoader loader(options, "", "", nullptr, gpuParts);   // no disc: the worker, once started, fails at once
    CHECK(!loader.started());
    loader.begin();
    loader.begin();
    CHECK(loader.started());
  }
  {
    host::MenuLoader loader(options, "", "", nullptr, gpuParts);
    CHECK(!loader.started());
    CHECK(!loader.finish().ok() && loader.started());   // the first ask starts it (and its failure is the setup's)
  }
}

}  // namespace

int main() {
  theLoaderStartsOnlyWhenAsked();
  timelineReseedAndForwarding();
  lateMenusHoldTheAnimation();
  failures();
  if (g_failures == 0) std::printf("host_menu_entry: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
