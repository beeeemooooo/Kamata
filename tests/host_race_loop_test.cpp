// The race loop (src/host/race_loop.h, register D78) with fakes for everything that is not the race: a pacer that follows the pacer's decisions at 4 pictures to a tick, a sink that
// counts, a host that is scripted (a resize, a minimised stretch, the user ending the run) and a log that counts. It needs the user's disc for the race itself (the designed default
// race, a few dozen ticks) and is skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER (exit code 77). No window and no device.
#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "check.h"
#include "fixed_demo_source.h"
#include "flow/flow.h"
#include "hold_screen.h"
#include "host/demo_flow_screen.h"
#include "host/hold_script.h"
#include "host/lead_in.h"
#include "host/screen_picture.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/race_failure.h"
#include "host/race_loop.h"
#include "render/present/plan/pacer.h"

int g_failures = 0;

using namespace kamata;

namespace {

// Decides pictures as the pacer does at 4 to a tick on a clock it advances itself.
class FakePacer final : public render::FramePacer {
 public:
  render::FrameTiming beginFrame() override {
    const render::PacerStep step = render::advancePacer(pacing_, state_, clock_.now());
    state_ = step.next;
    clock_.advance(pacing_.framePeriod);
    render::FrameTiming timing = step.timing;
    timing.ticks *= ticksOwed;   // a pacing that catches up: the picture of a tick steps several (1: as the pacer says)
    return timing;
  }
  void endFrame() override { ++shown; }
  void resume() override {
    ++resumes;
    if (rebases) state_ = render::rebasePacer(state_);   // as the real pacer does: the next picture starts a tick
  }
  bool rebases = false;
  unsigned shown = 0, resumes = 0;
  std::uint32_t ticksOwed = 1;

 private:
  render::Pacing pacing_ = render::fixedPacing(4);
  core::CounterClock clock_;
  render::PacerState state_;
};

class CountingSink final : public host::FrameSink {
 public:
  core::Outcome<std::uint64_t> draw(const render::CommandStream* stream, host::SceneId scene) override {
    ++draws;
    if (scene == host::SceneId::Demo) ++(stream == nullptr ? demoBlanks : demoPictures);
    if (stream == nullptr) ++blanks;
    else lastWidth = stream->frame.renderWidth;
    return core::Outcome<std::uint64_t>::success(draws);
  }
  core::Outcome<std::uint64_t> drawScreen(const host::ScreenPicture& picture, bool newTick) override {
    ++draws;
    if (const view::LogoFrame* const* logo = std::get_if<const view::LogoFrame*>(&picture)) {
      if (newTick) ++logoFields, lastLogoTick = (*logo)->tick;
      else ++logoRepeats;
    } else if (const view::TitleFrame* const* title = std::get_if<const view::TitleFrame*>(&picture)) {
      ++titlePictures;
      lastTitleTick = (*title)->tick;
    }
    return core::Outcome<std::uint64_t>::success(draws);
  }
  const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const override { return times_; }
  unsigned draws = 0, blanks = 0, logoFields = 0, logoRepeats = 0;   // the logo's: a new field, and the last one again
  unsigned titlePictures = 0;                                        // the title's: every picture is drawn whole
  unsigned demoPictures = 0, demoBlanks = 0;                         // the demo race's scene: pictures with a camera, and of nothing (before its first tick)
  std::uint32_t lastLogoTick = 0, lastTitleTick = 0;
  std::uint32_t lastWidth = 0;   // the render width of the last stream drawn

 private:
  std::array<std::int64_t, render::kLoggedPassCount> times_{};
};

class CountingLog final : public host::FrameLogger {
 public:
  void submitted(const render::FrameLogRecord&, std::uint64_t) override { ++rows; }
  unsigned rows = 0;
};

// A host that is scripted by the number of calls to `follow`: minimised for calls [minimiseFrom, minimiseTo), a resize at call `resizeAt`; the user ends the run at the pump of
// picture `endAt` (never when 0).
struct ScriptedHost final : host::LoopHost {
  bool pump(std::uint64_t pictures, bool) override {
    if (afterPump) afterPump();   // what holds the run does it here, as the live host's pump does (race_loop.h)
    return endAt == 0 || pictures < endAt;
  }
  std::function<void()> afterPump;
  core::Outcome<host::SizeFollow> follow() override {
    const unsigned call = calls++;
    if (call >= minimiseFrom && call < minimiseTo) return core::Outcome<host::SizeFollow>::success({host::SizeKind::Minimised, 0, 0});
    if (call == resizeAt) return core::Outcome<host::SizeFollow>::success({host::SizeKind::Resized, 800, 600});
    return core::Outcome<host::SizeFollow>::success({});
  }
  void idle() override { ++idles; }
  void hold(bool held) override { holdChanges.push_back(held); }
  bool suspended() override {   // no input focus for the calls [suspendFrom, suspendTo) of this question, which the loop asks once an iteration
    const unsigned call = suspendCalls++;
    return call >= suspendFrom && call < suspendTo;
  }
  host::ControlState controls() override {
    ++controlSamples;
    return {};
  }
  unsigned calls = 0, idles = 0, controlSamples = 0, minimiseFrom = 0, minimiseTo = 0, resizeAt = UINT32_MAX, suspendCalls = 0, suspendFrom = 0, suspendTo = 0;
  std::uint64_t endAt = 0;
  std::vector<bool> holdChanges;   // each change of the run's hold the loop told the host of, in order
};

constexpr std::uint64_t kTicks = 40;

// One run of the loop over a fresh race. The race is freed when the run is done (a prepared race is over a gigabyte: a dozen kept to the end of the test peaked at 16.5 GB, BASELINES), so what the checks read of it is kept here.
struct Run {
  std::uint64_t soundTicks = 0;   // the blocks the race's sound rendered
  ScriptedHost host;
  CountingSink sink;
  CountingLog log;
  FakePacer pacer;
  std::optional<host::HoldPlan> holdPlan;   // the run is held as `--settings-hold` does (host/hold_script.h)
  core::Outcome<host::LoopTotals> totals = core::Outcome<host::LoopTotals>::failure("not run");
};

bool run(Run& r, bool playedByHand, host::LeadIn* lead = nullptr) {
  host::RunHold hold;
  std::optional<host::HoldScript> holdScript;
  if (r.holdPlan) holdScript.emplace(hold, *r.holdPlan);
  host::RaceOptions options;
  options.threads = 8;
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return false;
  host::RaceStage stage(std::move(prepared.value), nullptr, false);   // freed when the run is done
  if (holdScript) r.host.afterPump = [&] { holdScript->advance(lead != nullptr ? lead->ticks() : stage.ticks()); };
  const host::RaceLoop loop{.race = &stage, .pacer = r.pacer, .sink = r.sink, .host = r.host, .log = r.log, .clock = clock, .limit = kTicks,
                            .playedByHand = playedByHand, .lead = lead, .hold = &hold};
  r.totals = host::runRaceLoop(loop);
  CHECK(r.totals.ok());
  r.soundTicks = stage.sound() != nullptr ? stage.sound()->ticks() : 0;
  return r.totals.ok();
}

// Draws from the library's random stream on its first tick and is done on its second.
class DrawingScreen final : public flow::Screen {
 public:
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext& context) override {
    context.random.value();
    return ++steps >= 2 ? flow::ScreenStatus::Done : flow::ScreenStatus::Running;
  }
  unsigned steps = 0;
};

// A logo that shows a build-up frame whose tick is the number of steps it has had, and is done on its fifth tick.
class StubLogo final : public flow::Screen, public host::ScreenPictureSource {
 public:
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override {
    frame_.phase = view::LogoPhase::BuildUp;
    frame_.tick = ++steps;
    return steps >= 5 ? flow::ScreenStatus::Done : flow::ScreenStatus::Running;
  }
  host::ScreenPicture picture() const override { return &frame_; }
  unsigned steps = 0;

 private:
  view::LogoFrame frame_;
};

// A title that shows a frame whose tick is the number of steps it has had, until Start is held.
class StubTitle final : public flow::Screen, public host::ScreenPictureSource {
 public:
  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext&) override {
    frame_.tick = ++steps;
    return input.start ? flow::ScreenStatus::Done : flow::ScreenStatus::Running;
  }
  host::ScreenPicture picture() const override { return &frame_; }
  unsigned steps = 0;

 private:
  view::TitleFrame frame_;
};

// A title that is done on every second tick with the demo's turn, and on a tick that sees Start with the menus'.
class DemoTurnTitle final : public flow::Screen {
 public:
  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext&) override {
    ++steps;
    ++sinceEntry;
    if (input.start) {
      ++startsSeen;
      return finish(flow::ScreenExit::Menus);
    }
    return sinceEntry == 2 ? finish(flow::ScreenExit::Demo) : flow::ScreenStatus::Running;
  }
  flow::ScreenExit exit() const override { return exit_; }
  unsigned steps = 0, startsSeen = 0;

 private:
  flow::ScreenStatus finish(flow::ScreenExit exit) {
    exit_ = exit;
    sinceEntry = 0;
    return flow::ScreenStatus::Done;
  }
  unsigned sinceEntry = 0;
  flow::ScreenExit exit_ = flow::ScreenExit::Demo;
};

// The demo race in front of the race (docs/behaviour/flow.md 5): a flow of a logo, a title whose turn is the demo, and the real demo race (the second race of `prepareRace` for the flow's options).
// Without a Start: the demo's first four pictures are of nothing, then every picture has a camera, until the user ends the run. With the run's Start pressed from flow tick 15 (inside the demo): it ends the demo
// on its 11th tick, the press is let go for a tick (the lead-in's press-and-release), the next title sees it and leaves for the race, which then runs.
bool demoInFront() {
  host::RaceOptions options;
  options.threads = 8;
  options.flow = true;
  const core::CounterClock clock;
  auto prepared = host::prepareFlowRun(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return false;
  auto demoLoad = host::prepareDemoRace(options, host::discPath(options), clock, prepared.value.firstPlan);   // (a flow loads no demo at the start: P3)
  CHECK(demoLoad.ok());
  if (!demoLoad.ok()) return false;
  host::PreparedRace& demoRace = demoLoad.value;
  const auto lead = [&](std::optional<std::uint64_t> startAt, std::uint64_t endAt, std::uint64_t raceTicks, DemoTurnTitle& title, flow::Mode& modeAtEnd, std::uint64_t& flowTicks, unsigned& demoBlanks,
                        unsigned& demoPictures, std::uint64_t& demoTicks, std::uint64_t& ran) {
    auto player = host::prepareRace(options, host::discPath(options), clock);   // the default race (a flow loads no player's race: docs/status/k8/memory.md P2); a stage of its own for each run: the loop closes it, and a closed stage is not ticked again
    CHECK(player.ok());
    if (!player.ok()) return;
    host::RaceStage race(std::move(player.value), nullptr, false);
    CHECK(demoRace.session->restart().ok());
    flow::HoldScreen logo = flow::HoldScreen::forTicks(3);
    test::FixedDemo demoSource(*demoRace.session, prepared.value.firstPlan, demoRace.frames.get());
    host::DemoFlowScreen demo(demoSource);
    flow::Flow modes({.logo = logo, .title = title, .demo = &demo}, 1);
    host::LeadRaces races{};
    races[static_cast<std::size_t>(flow::Mode::Demo)] = &demo;
    host::LeadIn leadIn(modes, startAt, {}, races);
    ScriptedHost host;
    host.endAt = endAt;
    CountingSink sink;
    CountingLog log;
    FakePacer pacer;
    const host::RaceLoop loop{.race = &race, .pacer = pacer, .sink = sink, .host = host, .log = log, .clock = clock, .limit = raceTicks,
                              .lead = &leadIn};
    const auto totals = host::runRaceLoop(loop);
    CHECK(totals.ok());
    if (!totals.ok()) return;
    modeAtEnd = modes.mode();
    flowTicks = leadIn.ticks();
    demoBlanks = sink.demoBlanks;
    demoPictures = sink.demoPictures;
    demoTicks = demoRace.session->ticks();
    ran = totals.value.ticks;
  };
  flow::Mode mode = flow::Mode::Logo;
  std::uint64_t flowTicks = 0, demoTicks = 0, ran = 0;
  unsigned blanks = 0, pictures = 0;
  DemoTurnTitle plain;
  lead(std::nullopt, 4 * (5 + 30), kTicks, plain, mode, flowTicks, blanks, pictures, demoTicks, ran);
  CHECK(mode == flow::Mode::Demo && ran == 0 && demoTicks == 30 && flowTicks == 5 + 30 && blanks == 4 && pictures > 4 * 25);
  DemoTurnTitle pressed;
  lead(15, 0, 3, pressed, mode, flowTicks, blanks, pictures, demoTicks, ran);
  CHECK(mode == flow::Mode::Race && ran == 3 && pressed.startsSeen == 1 && pressed.steps == 2 + 2);   // the title's first two ticks, and the next title's: a tick released, a tick pressed
  CHECK(flowTicks == 3 + 2 + 11 + 2 && demoTicks == 0);                                                // the demo ended on its 11th tick and the race starts over for the next entry
  return true;
}

// A screen that is done on its first tick with the exit it is given.
class ExitsAt final : public flow::Screen {
 public:
  explicit ExitsAt(flow::ScreenExit exit) : exit_(exit) {}
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override { return flow::ScreenStatus::Done; }
  flow::ScreenExit exit() const override { return exit_; }

 private:
  flow::ScreenExit exit_;
};

// A race screen that fails on its first tick, as `PlayerRaceFlowScreen` does for a tick the simulation refused: it leaves as `Left` and says why in the `RaceFailure`.
class FailingRace final : public flow::Screen {
 public:
  explicit FailingRace(host::RaceFailure& failure) : failure_(failure) {}
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override {
    failure_.set("the race ended: a tick refused for the test");
    return flow::ScreenStatus::Done;
  }
  flow::ScreenExit exit() const override { return flow::ScreenExit::Left; }

 private:
  host::RaceFailure& failure_;
};

// A picture of nothing for every mode of the test's flow (the loop wants a picture of each screen in front).
class BlankPicture final : public host::ScreenPictureSource {
 public:
  host::ScreenPicture picture() const override { return &frame_; }

 private:
  view::LoadingFrame frame_;
};

// A race of the flow that failed ends the run with its cause as the verdict's refusal (printed, exit code 1: `raceExitCode`), not as a race the player left. No race and no disc: the lead-in's screens only.
void aFailedRaceEndsTheRunWithItsCause() {
  host::RaceFailure failure;
  ExitsAt logo(flow::ScreenExit::Next), title(flow::ScreenExit::Menus), menus(flow::ScreenExit::RaceChosen);
  flow::HoldScreen wait = flow::HoldScreen::forTicks(1);
  FailingRace race(failure);
  flow::Flow modes({.logo = logo, .title = title, .loading = &wait, .race = &race, .menus = &menus}, 1);
  BlankPicture blank;
  host::LeadPictures pictures;
  pictures.fill(&blank);
  host::LeadIn lead(modes, std::nullopt, pictures, {}, {}, &failure);
  ScriptedHost host;
  CountingSink sink;
  CountingLog log;
  FakePacer pacer;
  const core::CounterClock clock;
  const host::RaceLoop loop{.pacer = pacer, .sink = sink, .host = host, .log = log, .clock = clock, .limit = 1000, .lead = &lead};
  const auto totals = host::runRaceLoop(loop);
  CHECK(totals.ok());
  if (!totals.ok()) return;
  CHECK(totals.value.verdict.refusal.find("a tick refused for the test") != std::string::npos && !totals.value.verdict.stoppedByUser && modes.mode() == flow::Mode::Menus);
  CHECK(host::raceExitCode(totals.value.verdict, "") == host::kRaceExitDifferent);
}

}  // namespace

int main() {
  aFailedRaceEndsTheRunWithItsCause();
  if (host::discPath({}).empty()) {
    std::printf("no disc: skipped\n");
    return g_failures == 0 ? 77 : 1;
  }
  // The pictures a run draws are the pictures to a tick times the ticks, one row each, and every one has a camera: the race-start flyover's from its first tick. The controls are not sampled in a run that must be
  // reproducible.
  Run steady;
  if (!run(steady, false)) return 1;
  const host::LoopTotals& s = steady.totals.value;
  CHECK(s.ticks == kTicks && s.pictures == 4 * kTicks && steady.sink.draws == 4 * kTicks && steady.log.rows == 4 * kTicks && steady.pacer.shown == 4 * kTicks);
  CHECK(steady.soundTicks == kTicks);   // the race's sound renders one block for each race tick the loop ran
  CHECK(steady.sink.blanks == s.blank && s.blank == 0 && !s.lastBlank);
  CHECK(s.resizes == 0 && !s.verdict.stoppedByUser && s.verdict.refusal.empty() && steady.host.controlSamples == 0);

  // A picture that owes several ticks (a pacing that catches up the ticks of dropped pictures) steps them all before it is drawn, each the race's: the same 40 ticks, the same replay hash and the same sound
  // blocks as the steady run, in fewer pictures, and the limit that falls inside a picture's ticks ends the run there (the 40th tick is stepped, the 41st is not, that picture is not drawn).
  Run caught;
  caught.pacer.ticksOwed = 3;
  if (!run(caught, false)) return 1;
  const host::LoopTotals& c = caught.totals.value;
  CHECK(c.ticks == kTicks && c.replay.value() == s.replay.value() && caught.soundTicks == kTicks && c.pictures < s.pictures && c.pictures == caught.pacer.shown && c.pictures >= 4 * 13);

  // A resize, and a stretch with the window minimised (nothing drawn, the pacer not asked, no tick lost): the same ticks, the same replay hash, the same pictures, one resize; the
  // builder is told the new size, so the frames after it are drawn at it. A run played by hand samples the controls once a tick.
  Run varied;
  varied.host.minimiseFrom = 10;
  varied.host.minimiseTo = 25;
  varied.host.resizeAt = 30;
  if (!run(varied, true)) return 1;
  const host::LoopTotals& v = varied.totals.value;
  CHECK(varied.pacer.resumes == 1 && steady.pacer.resumes == 0);   // the minimised stretch is told to the pacer once, when the loop goes on (a pause is not the pacer's time)
  CHECK(varied.host.idles == 15 && v.resizes == 1 && v.pictures == s.pictures && v.replay.value() == s.replay.value());
  CHECK(varied.sink.lastWidth == 800 && steady.sink.lastWidth != 800);
  CHECK(varied.host.controlSamples == kTicks);

  // No input focus (ours, race-flow-host.md 5): for 15 iterations nothing is stepped, drawn or timed and the controls are not sampled, and the run is the steady run: the same ticks, pictures and replay hash.
  Run unfocused;
  unfocused.host.suspendFrom = 10;
  unfocused.host.suspendTo = 25;
  if (!run(unfocused, true)) return 1;
  const host::LoopTotals& u = unfocused.totals.value;
  CHECK(unfocused.host.idles == 15 && u.ticks == kTicks && u.pictures == s.pictures && u.replay.value() == s.replay.value() && unfocused.host.controlSamples == kTicks && unfocused.pacer.shown == s.pictures);

  // The hold (host/run_hold.h, settings plan S1) is invisible to the race: held at tick 20 for 15 pictures, the run steps no tick and samples no control in them, draws the 15 pictures, tells the host once when it is held
  // and once when it is let go, and re-bases the pacer once; the ticks, the replay hash and the sound blocks are the steady run's.
  Run holding;
  holding.holdPlan = host::HoldPlan{20, 15};
  holding.pacer.rebases = true;
  if (!run(holding, true)) return 1;
  const host::LoopTotals& h = holding.totals.value;
  // (The pacer is re-based on release, so the rest of the tick the hold began in is not drawn: a tick's pictures at most fewer than the steady run's and the held ones.)
  CHECK(h.ticks == kTicks && h.replay.value() == s.replay.value() && holding.soundTicks == kTicks && h.pictures + 4 >= s.pictures + 15 && h.pictures <= s.pictures + 15 && holding.sink.draws == h.pictures);
  CHECK(holding.host.holdChanges == std::vector<bool>({true, false}) && holding.pacer.resumes == 1 && holding.host.controlSamples == kTicks && holding.pacer.shown == h.pictures);
  // Each holder has a reason of its own: the developer's script letting go does not release a hold the menu has on, and the other way round.
  host::RunHold reasons;
  reasons.hold(host::RunHold::Reason::Menu);
  reasons.hold(host::RunHold::Reason::Developer);
  reasons.release(host::RunHold::Reason::Developer);
  CHECK(reasons.held() && reasons.held(host::RunHold::Reason::Menu) && !reasons.held(host::RunHold::Reason::Developer));
  reasons.release(host::RunHold::Reason::Menu);
  CHECK(!reasons.held());
  // A hold that is never let go (the window is closed while the menu is up) ends as the user's end does.
  Run heldToTheEnd;
  heldToTheEnd.holdPlan = host::HoldPlan{5, 1000000};
  heldToTheEnd.host.endAt = 100;
  if (!run(heldToTheEnd, true)) return 1;
  CHECK(heldToTheEnd.totals.value.verdict.stoppedByUser && heldToTheEnd.totals.value.ticks < kTicks && heldToTheEnd.host.holdChanges == std::vector<bool>({true}));

  // The user ending the run: the verdict says so, and the pictures drawn before it are the ones counted.
  Run ending;
  ending.host.endAt = 10;
  if (!run(ending, false)) return 1;
  CHECK(ending.totals.value.verdict.stoppedByUser && ending.totals.value.pictures == 10 && ending.sink.draws == 10);

  // The screens before the race (src/flow, host/lead_in.h): their ticks are timed like the race's and their pictures are of nothing, Start (here pressed by the run from screen tick
  // 8: the controls are not read in a run that must be reproducible) ends the title, and the race that follows is the same race: its ticks, pictures and replay hash are the steady run's.
  flow::HoldScreen logo = flow::HoldScreen::forTicks(5);
  flow::HoldScreen title = flow::HoldScreen::untilStart();
  flow::Flow modes({.logo = logo, .title = title}, 1);
  host::LeadIn ledBy(modes, 8);
  Run led;
  if (!run(led, false, &ledBy)) return 1;
  const host::LoopTotals& l = led.totals.value;
  CHECK(ledBy.ticks() == 9 && modes.hostRunsRace() && l.ticks == kTicks && l.replay.value() == s.replay.value());
  CHECK(l.blank == 4 * 9 && l.pictures == 4 * (9 + kTicks) && led.host.controlSamples == 0);
  // A run played by hand reads Start from the controls (the scripted host presses none, so a scripted Start is still what ends this title).
  flow::HoldScreen logoByHand = flow::HoldScreen::forTicks(2);
  flow::HoldScreen titleByHand = flow::HoldScreen::untilStart();
  flow::Flow modesByHand({.logo = logoByHand, .title = titleByHand}, 1);
  host::LeadIn byHand(modesByHand, 5);
  Run played;
  if (!run(played, true, &byHand)) return 1;
  CHECK(byHand.ticks() == 6 && played.host.controlSamples == 6 + kTicks && played.totals.value.ticks == kTicks);

  // The library's random state the screens leave is not the one a race with its sound loader starts from: the original's load reseeds the generator (K4 I, D678), so a screen that draws changes nothing of
  // the race and its hash is the steady run's. (The screens' stream is carried into a race that has no sound tables, and into the demo race: host_demo_race.)
  DrawingScreen drawing, after;
  flow::Flow drawn({.logo = drawing, .title = after}, 1);
  host::LeadIn drawnBy(drawn, std::nullopt);
  Run changed;
  if (!run(changed, false, &drawnBy)) return 1;
  CHECK(changed.totals.value.ticks == kTicks && drawnBy.ticks() == 4 && changed.totals.value.replay.value() == s.replay.value());

  // A screen that draws has its own picture while it is in front (`FrameSink::drawScreen`). The logo: a new field on each of its ticks that the machine still shows (the tick that ends it is the title's
  // picture) and the last field again for the pictures between ticks. A title with no picture given: its pictures are of nothing. The race that follows is the steady run's.
  StubLogo shownLogo;
  flow::HoldScreen shownTitle = flow::HoldScreen::untilStart();
  flow::Flow shownModes({.logo = shownLogo, .title = shownTitle}, 1);
  host::LeadIn shownBy(shownModes, 8, {&shownLogo, nullptr});
  Run shown;
  if (!run(shown, false, &shownBy)) return 1;
  CHECK(shown.sink.logoFields == 4 && shown.sink.logoRepeats == 12 && shown.sink.lastLogoTick == 4 && shown.totals.value.ticks == kTicks && shown.totals.value.replay.value() == s.replay.value());
  CHECK(shown.totals.value.blank == 4 * 9 - 16 && shown.totals.value.pictures == 4 * (9 + kTicks) && shown.sink.titlePictures == 0);

  // The title's picture is drawn whole for every picture, on a tick or between two: the logo's five ticks (four fields shown), then the title from the tick that ended the logo to the tick Start ends
  // it (screen ticks 5 to 8: four ticks, the last of them the picture of the race's first tick), and no picture of nothing but the race's first.
  StubLogo bothLogo;
  StubTitle bothTitle;
  flow::Flow bothModes({.logo = bothLogo, .title = bothTitle}, 1);
  host::LeadIn bothBy(bothModes, 8, {&bothLogo, &bothTitle});
  Run both;
  if (!run(both, false, &bothBy)) return 1;
  CHECK(both.sink.logoFields == 4 && both.sink.logoRepeats == 12 && both.sink.titlePictures == 4 * 4 && both.sink.lastTitleTick == 3);
  CHECK(both.totals.value.blank == 4 && both.totals.value.ticks == kTicks && both.totals.value.replay.value() == s.replay.value());

  // A flow that has not left the title when the user ends the run: no race tick ran.
  flow::HoldScreen logo2 = flow::HoldScreen::forTicks(2);
  flow::HoldScreen title2 = flow::HoldScreen::untilStart();
  flow::Flow stuck({.logo = logo2, .title = title2}, 1);
  host::LeadIn stuckBy(stuck, std::nullopt);
  Run waiting;
  waiting.host.endAt = 40;
  if (!run(waiting, false, &stuckBy)) return 1;
  CHECK(waiting.totals.value.verdict.stoppedByUser && waiting.totals.value.ticks == 0 && stuckBy.ticks() == 10 && waiting.totals.value.blank == 40);
  if (!demoInFront()) return 1;
  return g_failures == 0 ? 0 : 1;
}
