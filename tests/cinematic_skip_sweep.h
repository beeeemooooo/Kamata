#pragma once
// Start pressed at every tick of the cinematic (docs/behaviour/cinematic.md 2.3a). The original reads Start (`0x3683A0 & 0x800`, a level) at the top of every tick of its script handler `0x23E3C8`, before the
// step's state is looked at, and not at all in the set-up `0x23DF50`: so a press at any script tick ends the cinematic in that tick, with nothing drawn and the title next, and a press in the set-up waits for the first script tick.
// The sweep proves that for each tick of a plan: it runs the cinematic once, copies the screen before each tick (the plan is built once; a copy is a few kilobytes of state, so the sweep relies on `CinematicFlowScreen`
// being copyable, asserted below) and presses Start in the copy.
//
// What each skip is checked for: the mode leaves to the title in that very tick; the screen's last picture draws nothing (no scene, bars, flash, cars, card, rings, particles, chains) and says the stop event once; the stream's three
// events over the whole run are one each (prepared, started, stopped); the library's random stream is where an unskipped run has it before that tick (a skip draws nothing); the screen starts again from its set-up if the flow enters
// it again; the title's first tick is a fresh title's, and the title runs to its time-out as a fresh one does and the loop goes on to the next screen. Shared by the made-up plan's test and the disc plan's.
#include <cstdint>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "flow_test_constants.h"
#include "host/cinematic_flow_screen.h"
#include "host/title_flow_screen.h"

namespace kamata::tests {

static_assert(std::is_copy_constructible_v<host::CinematicFlowScreen>, "the sweep copies the screen before each tick");

constexpr std::uint32_t kSetupTicks = 6;   // `0x23DF50`'s six cases: Start is not read in them

// The facts the renderer would draw: none of them may be set on a tick that has ended.
inline bool drawsNothing(const view::CinematicFrame& f) {
  return !f.scene && !f.letterbox && !f.preroll && f.flashStrength == 0 && f.cars == 0 && !f.carRigs[0].drawn && !f.carRigs[1].drawn && f.cardPrimitives.empty() && f.rings.empty() &&
         f.ringFlashAlpha == 0 && f.particles.empty() && f.flare.empty() && f.chains.empty() && f.bannerAlpha == 0 && !f.character.present && f.depthOfField.roundTrips == 0;
}

// The facts two frames of a new screen's first tick share (no `operator==` on the frame: the ones a leak would show in).
inline bool sameFirstFrame(const view::CinematicFrame& a, const view::CinematicFrame& b) {
  return a.phase == b.phase && a.tick == b.tick && a.shot == b.shot && a.shotKind == b.shotKind && a.flags == b.flags && a.view == b.view && a.sounds == b.sounds && a.chains == b.chains && a.exit == b.exit &&
         drawsNothing(a) == drawsNothing(b);
}

inline bool sameTitleFrame(const view::TitleFrame& a, const view::TitleFrame& b) {
  return a.tick == b.tick && a.counter == b.counter && a.drawn == b.drawn && a.sceneDrawn == b.sceneDrawn && a.clearAlpha == b.clearAlpha && a.gridPhase == b.gridPhase && a.gridShift == b.gridShift &&
         a.sprites.size() == b.sprites.size() && a.fading == b.fading && a.fadeAlpha == b.fadeAlpha && a.sounds == b.sounds && a.exit == b.exit;
}

struct SweepSummary {
  std::uint32_t ticks = 0;         // the unskipped run's ticks, the End step's included
  std::uint32_t skipsChecked = 0;
  std::uint32_t fullTitleRuns = 0;
};

// One failed expectation of the sweep: the tick it was found at, and what.
class SweepReport {
 public:
  void expect(bool ok, std::uint32_t tick, const char* what) {
    if (ok) return;
    ++g_failures;
    if (++shown_ <= 25) std::printf("FAIL skip at tick %u: %s\n", tick, what);
  }

 private:
  int shown_ = 0;
};

// The stream's events counted so far.
struct StreamCounts {
  std::uint32_t prepared = 0, started = 0, stopped = 0;
  void add(const view::CinematicFrame& f) {
    for (const view::CinematicSound e : f.sounds) {
      prepared += e == view::CinematicSound::PrepareStream;
      started += e == view::CinematicSound::StartStream;
      stopped += e == view::CinematicSound::StopStream;
    }
  }
};

// What the sweep compares against: a fresh title's first tick and length, and a fresh screen's first frame.
struct SweepReference {
  view::TitleFrame titleFirst;
  std::uint32_t titleTicks = 0;
  view::CinematicFrame screenFirst;
};

// The unskipped run, once: its length, and that the End step ends it with the three stream events (prepare, start, stop). Returns 0 when it does not end.
inline std::uint32_t unskippedRun(const ui::CinematicPlan& plan, SweepReport& report) {
  host::CinematicFlowScreen screen(plan);
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};
  StreamCounts counts;
  std::uint32_t total = 0;
  for (;;) {
    const flow::ScreenStatus status = screen.step({}, context);
    counts.add(screen.frame());
    ++total;
    if (status == flow::ScreenStatus::Done) break;
    if (total > 100000) {
      report.expect(false, total, "the unskipped cinematic does not end");
      return 0;
    }
  }
  report.expect(screen.frame().phase == view::CinematicPhase::Ended && screen.frame().exit == view::CinematicExit::Title && drawsNothing(screen.frame()), total - 1, "the End step's tick");
  report.expect(counts.prepared == 1 && counts.started == 1 && counts.stopped == 1, total - 1, "the unskipped run's stream events are not one prepare, one start, one stop");
  return total;
}

// A fresh title and a fresh screen, stepped with a made-up context: the first tick of each, and the title's length to its time-out.
inline SweepReference freshReference(const ui::CinematicPlan& plan) {
  SweepReference ref;
  host::TitleFlowScreen title(flowTestTitleConstants());
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};
  for (;;) {
    const flow::ScreenStatus status = title.step({}, context);
    if (ref.titleTicks++ == 0) ref.titleFirst = title.frame();
    if (status == flow::ScreenStatus::Done) break;
  }
  host::CinematicFlowScreen fresh(plan);
  core::LibraryRandomStream screenRandom{1};
  flow::ScreenContext screenContext{screenRandom};
  fresh.step({}, screenContext);
  ref.screenFirst = fresh.frame();
  return ref;
}

// Start pressed at script tick `n` in a copy of the screen the unskipped run (`master`) has reached: a flow of a one-tick logo, the copy, a title and a demo. `masterRandom` and `before` are the unskipped run's random
// state and stream events before the tick. `fullTitle`: run the title to its time-out and the demo's end too.
inline void checkSkipAt(const host::CinematicFlowScreen& master, const core::LibraryRandomStream& masterRandom, const StreamCounts& before, std::uint32_t n, bool fullTitle, const SweepReference& ref,
                        SweepReport& report, SweepSummary& summary) {
  ++summary.skipsChecked;
  host::CinematicFlowScreen copy = master;
  flow::HoldScreen logo = flow::HoldScreen::forTicks(1);
  host::TitleFlowScreen title(flowTestTitleConstants());
  flow::HoldScreen demo = flow::HoldScreen::forTicks(3);
  flow::Flow flow({.logo = logo, .cinematic = &copy, .title = title, .demo = &demo}, masterRandom.state);
  flow.step({});
  report.expect(flow.mode() == flow::Mode::Cinematic, n, "the logo does not lead to the cinematic");
  flow.step({.start = true});
  const view::CinematicFrame& f = copy.frame();
  report.expect(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0, n, "the mode does not leave to the title in the tick");
  report.expect(f.phase == view::CinematicPhase::Ended && f.exit == view::CinematicExit::Title && f.tick == n, n, "the skip's frame is not the ended one of this tick");
  report.expect(f.sounds == std::vector<view::CinematicSound>{view::CinematicSound::StopStream}, n, "the stop event is not sent exactly once");
  report.expect(drawsNothing(f), n, "the skip's tick still has draw facts");
  report.expect(before.prepared == 1 && before.started == 1 && before.stopped == 0, n, "the stream's events before the skip are not one prepare and one start");
  report.expect(flow.libraryRandom() == masterRandom.state, n, "the skip drew from the library's random stream");
  flow.step({});   // the title's first tick is a fresh title's
  report.expect(flow.mode() == flow::Mode::Title && sameTitleFrame(title.frame(), ref.titleFirst), n, "the title's first tick is not a fresh title's");
  core::LibraryRandomStream again{masterRandom.state};   // the screen starts again from its set-up when the flow enters it again
  flow::ScreenContext againContext{again};
  copy.step({.start = true}, againContext);
  report.expect(sameFirstFrame(copy.frame(), ref.screenFirst), n, "the screen does not start again from its set-up");
  if (!fullTitle) return;
  ++summary.fullTitleRuns;
  std::uint32_t ticks = 1;
  while (flow.mode() == flow::Mode::Title && ticks < 100000) {
    flow.step({});
    ++ticks;
  }
  report.expect(ticks == ref.titleTicks && flow.mode() == flow::Mode::Demo, n, "the title does not run its time-out to the demo");
  while (flow.mode() == flow::Mode::Demo) flow.step({});
  report.expect(flow.mode() == flow::Mode::Title && flow.ticksInMode() == 0, n, "the demo's end does not lead to a new title");
}

// Start inside the set-up: a press that is let go again is not seen (the cinematic goes on to the script), a press held to the first script tick skips it there.
inline void checkSetupPresses(const ui::CinematicPlan& plan, SweepReport& report, SweepSummary& summary) {
  for (std::uint32_t n = 0; n < kSetupTicks; ++n) {
    host::CinematicFlowScreen pulse(plan), held(plan);
    core::LibraryRandomStream r1{1}, r2{1};
    flow::ScreenContext c1{r1}, c2{r2};
    for (std::uint32_t t = 0; t < kSetupTicks; ++t) {
      report.expect(pulse.step({.start = t == n}, c1) == flow::ScreenStatus::Running && pulse.frame().phase == view::CinematicPhase::Setup, n, "a press in the set-up ended it");
      report.expect(held.step({.start = t >= n}, c2) == flow::ScreenStatus::Running && held.frame().phase == view::CinematicPhase::Setup, n, "a press held in the set-up ended it");
    }
    report.expect(pulse.step({}, c1) == flow::ScreenStatus::Running && pulse.frame().phase == view::CinematicPhase::Script && pulse.frame().tick == kSetupTicks, n, "a let-go press in the set-up changed the script's first tick");
    report.expect(held.step({.start = true}, c2) == flow::ScreenStatus::Done && held.frame().tick == kSetupTicks && drawsNothing(held.frame()), n, "a press held through the set-up did not skip at the first script tick");
    ++summary.skipsChecked;
  }
}

// `fullTitleStride`: the title runs to its time-out after the skip at every stride-th script tick (and at the first script tick and the End step); the first tick of the title is compared at every script tick.
inline SweepSummary sweepSkips(const ui::CinematicPlan& plan, std::uint32_t fullTitleStride) {
  SweepReport report;
  SweepSummary summary;
  summary.ticks = unskippedRun(plan, report);
  if (summary.ticks == 0) return summary;
  const SweepReference ref = freshReference(plan);
  host::CinematicFlowScreen master(plan);
  core::LibraryRandomStream masterRandom{1};
  StreamCounts counts;
  for (std::uint32_t n = 0; n < summary.ticks; ++n) {
    if (n >= kSetupTicks) {
      const bool full = fullTitleStride != 0 && (n % fullTitleStride == 0 || n == kSetupTicks || n == summary.ticks - 1);
      checkSkipAt(master, masterRandom, counts, n, full, ref, report, summary);
    }
    flow::ScreenContext context{masterRandom};
    const flow::ScreenStatus status = master.step({}, context);
    counts.add(master.frame());
    report.expect((status == flow::ScreenStatus::Done) == (n + 1 == summary.ticks), n, "the unskipped run ends at a different tick on the second pass");
  }
  checkSetupPresses(plan, report, summary);
  return summary;
}

}  // namespace kamata::tests
