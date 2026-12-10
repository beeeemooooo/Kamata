#include "host/race_loop.h"

#include <cstdio>
#include <utility>

#include "core/profile.h"
#include "host/flow_music.h"
#include "host/lead_in.h"
#include "host/tick_step.h"

namespace kamata::host {

namespace {

// One run of the loop, in the phases of an iteration: the window (events, focus, size), the picture's timing, the tick (a screen's or the race's), the picture and its row in the frame log. A phase that cannot go on says why in
// `error_` (a failure of the run) or ends the run in `totals_.verdict` (an end that is the run's result: the user, the limit, the race's end or a refusal).
class Loop {
 public:
  explicit Loop(const RaceLoop& loop) : loop_(loop) {}

  core::Outcome<LoopTotals> run() {
    using Result = core::Outcome<LoopTotals>;
    // The race's stage is closed on every way out of the loop (the controller stops vibrating); the chain of its ticks is the run's.
    struct CloseRace {
      RaceStage* race;
      LoopTotals& totals;
      ~CloseRace() {
        if (race == nullptr) return;
        try {
          race->close();   // (joins the last tick's tail: a failure of it is thrown here only when nothing joined it before; the run is ending by another cause then, and a destructor cannot say it)
          totals.replay = race->replay();
        } catch (...) {
        }
      }
    } closeRace{loop_.race, totals_};
    bool idled = false;   // a stretch of no focus or a minimised window has passed since the last picture
    while (true) {
      const Beat window = readWindow();
      if (window == Beat::Failed) return Result::failure(error_);
      if (window == Beat::Idle) {
        idled = true;
        continue;
      }
      if (idled) loop_.pacer.resume();   // the pause is not the pacer's time: the first picture after it steps one tick, no more
      idled = false;
      if (window == Beat::Ended) break;
      const bool held = updateHold();
      render::FrameTiming timing;
      {
        KAMATA_ZONE("wait for the picture");
        timing = loop_.pacer.beginFrame();
      }
      holdTiming(held, timing);
      const core::Nanoseconds begin = loop_.clock.now();
      const Beat stepped = stepTicks(timing.ticks);
      if (stepped == Beat::Failed) return Result::failure(error_);
      if (stepped == Beat::Ended) break;
      const core::Outcome<Picture> drawn = drawPicture(timing);
      if (!drawn.ok()) return Result::failure(drawn.error);
      {
        KAMATA_ZONE("present");
        loop_.pacer.endFrame();
      }
      record(timing, begin, loop_.clock.now() - begin, drawn.value);
    }
    if (loop_.race != nullptr) {   // closed here for the result that is returned; the guard closes it on the other ways out
      loop_.race->close();
      totals_.replay = loop_.race->replay();
      closeRace.race = nullptr;   // the result is made: the guard must not close again nor write into it once it has been moved
    }
    totals_.verdict.ticks = totals_.ticks;
    totals_.verdict.replayHash = totals_.replay.value();
    return Result::success(std::move(totals_));
  }

 private:
  // How a phase left the iteration: it goes on, the picture is skipped (idle), the run ended with its result in the verdict, or the run failed (`error_`).
  enum class Beat : std::uint8_t { Go, Idle, Ended, Failed };

  // What a picture drew: the fence the GPU reaches after it, whether it was a screen's, and whether it was a picture of nothing (a tick with no camera).
  struct Picture {
    std::uint64_t fence = 0;
    bool screen = false;
    bool blank = false;
  };

  Beat fail(std::string message) {
    error_ = std::move(message);
    return Beat::Failed;
  }

  // The window's events, its focus (no input focus: nothing is stepped, timed or recorded, race-flow-host.md 5) and its size (a minimised window has nothing to draw, and no picture is timed).
  Beat readWindow() {
    {
      KAMATA_ZONE("window events");
      if (!loop_.host.pump(totals_.pictures, loop_.lead == nullptr || loop_.lead->escapeQuits())) {
        totals_.verdict.stoppedByUser = true;
        return Beat::Ended;
      }
    }
    if (loop_.host.suspended()) {
      loop_.host.idle();
      return Beat::Idle;
    }
    const auto size = loop_.host.follow();
    if (!size.ok()) return fail(size.error);
    if (size.value.kind == SizeKind::Minimised) {
      loop_.host.idle();
      return Beat::Idle;
    }
    if (size.value.kind == SizeKind::Resized) {
      renderWidth_ = size.value.width;
      renderHeight_ = size.value.height;
      ++totals_.resizes;
    }
    return Beat::Go;
  }

  // The hold's state for this picture (`RunHold`), as the host's pump left it: the host is told when it changes, and a release re-bases the pacer as a pause does (the time held is not the pacer's: the
  // first picture after it steps one tick, no more).
  bool updateHold() {
    const bool held = loop_.hold != nullptr && loop_.hold->held();
    if (held == wasHeld_) return held;
    wasHeld_ = held;
    loop_.host.hold(held);
    if (!held) loop_.pacer.resume();
    return held;
  }

  // A held picture steps no tick (the pacer's ticks are dropped, and the re-base on release forgets them) and is the last picture's scene again, at the interpolation that picture had; any other picture's timing is kept
  // for the held ones after it.
  void holdTiming(bool held, render::FrameTiming& timing) {
    if (held) {
      timing.ticks = 0;
      timing.alpha = lastAlpha_;
    } else {
      lastAlpha_ = timing.alpha;
    }
  }

  // The ticks of this picture, when it has some (one, or more only for a pacing that catches up the ticks of pictures the display could not show): each the screen in front's, or the race's, decided afresh since
  // a tick can change the screen in front. A tick that would pass the run's limit is not stepped and ends the run (`Beat::Ended` with no verdict of its own): the pictures of the last tick are drawn, the next
  // tick's are not.
  Beat stepTicks(std::uint32_t ticks) {
    for (std::uint32_t k = 0; k < ticks; ++k) {
      if (loop_.flowLimit && loop_.lead != nullptr && loop_.lead->ticks() >= *loop_.flowLimit) return Beat::Ended;
      const bool screenTick = loop_.lead != nullptr && loop_.lead->stepping();
      const bool racing = !screenTick || loop_.lead->raceInFront();   // a tick of the race: the loop's own, or the race screen's
      const std::uint64_t raced = totals_.ticks + (loop_.lead != nullptr ? loop_.lead->raceTicks() : 0);
      if (racing && raced == loop_.limit) return Beat::Ended;
      const Beat stepped = step(screenTick);
      if (stepped != Beat::Go) return stepped;
    }
    return Beat::Go;
  }

  // One tick: the screen in front's, or the race's. The controls are sampled once a tick, where the tick is decided; not at all in a run that must be reproducible (hidden, or with a hash
  // expected): its inputs are not recorded.
  Beat step(bool screenTick) {
    const std::optional<ControlState> controls = loop_.playedByHand ? std::optional<ControlState>(loop_.host.controls()) : std::nullopt;
    return screenTick ? stepScreen(controls) : stepRace(controls);
  }

  Beat stepScreen(const std::optional<ControlState>& controls) {
    KAMATA_ZONE("screen tick");
    const bool inRaceScreen = loop_.lead->raceInFront();   // the race's sound writes the ring in its ticks: the screens' music keeps to the other screens'
    const bool ownSound = loop_.lead->screenRendersSound();   // so does a screen with its own sound: the menus, the logo and the title when given a `ScreenSound`, and the demo's race (read before the step: the tick's screen is the one in front at its start)
    loop_.lead->step(controls);
    if (loop_.lead->failed()) {   // a race of the flow failed: the run ends with the cause, as a refused tick of the loop's own race does
      totals_.verdict.refusal = loop_.lead->failure();
      return Beat::Ended;
    }
    if (loop_.flowMusic != nullptr && !inRaceScreen && !ownSound) loop_.flowMusic->step();
    return Beat::Go;
  }

  Beat stepRace(const std::optional<ControlState>& controls) {
    KAMATA_ZONE("tick");
    if (loop_.race == nullptr) return fail("the loop has no race to step");
    if (loop_.lead != nullptr && totals_.ticks == 0) {
      const core::Status handed = loop_.lead->handOver(loop_.race->session());
      if (!handed.ok()) return fail(handed.error);
    }
    const TickResult stepped = loop_.race->tick(controls, std::nullopt);
    switch (stepped.kind) {
      case TickKind::BadInput: return fail(stepped.message);
      case TickKind::Ended:
        totals_.verdict.outcome = stepped.outcome;
        return Beat::Ended;
      case TickKind::Refused:
        totals_.verdict.refusal = stepped.message;
        return Beat::Ended;
      case TickKind::Stepped: break;
    }
    ++totals_.ticks;
    return Beat::Go;
  }

  // The size the frames are built for once the window has been resized. Each builder is told lazily, just before it builds (a builder is replaced at run time: the demo, the player's race), and only when it differs (a new size
  // drops its history).
  void followRenderSize(FrameBuilder& frames) const {
    if (renderWidth_ != 0 && (frames.settings().renderWidth != renderWidth_ || frames.settings().renderHeight != renderHeight_)) frames.setRenderSize(renderWidth_, renderHeight_);
  }

  // The picture of the iteration: the screen in front's own (no scene, no HUD), a race in front (the demo's, the player's: a frame of its own scene, in its own builder), or the loop's own race.
  core::Outcome<Picture> drawPicture(const render::FrameTiming& timing) {
    core::Outcome<Picture> drawn = drawScene(timing);
    if (!drawn.ok() || loop_.overlay == nullptr) return drawn;
    const std::optional<OverlayPicture> page = loop_.overlay->overlay();   // the settings menu, over whichever path drew the picture
    if (!page) return drawn;
    KAMATA_ZONE("draw the settings menu");
    const core::Outcome<std::uint64_t> fence = loop_.sink.drawOverlay(*page);
    if (!fence.ok()) return core::Outcome<Picture>::failure(fence.error);
    drawn.value.fence = fence.value;
    return drawn;
  }

  core::Outcome<Picture> drawScene(const render::FrameTiming& timing) {
    if (const std::optional<ScreenPicture> screen = loop_.lead != nullptr ? loop_.lead->picture() : std::nullopt) return drawScreenPicture(*screen, timing);
    if (const std::optional<RacePicture> race = loop_.lead != nullptr ? loop_.lead->race() : std::nullopt) return drawRaceInFront(*race, timing);
    return drawOwnRace(timing);
  }

  core::Outcome<Picture> drawScreenPicture(const ScreenPicture& screen, const render::FrameTiming& timing) {
    KAMATA_ZONE("draw the screen");
    return pictureOf(loop_.sink.drawScreen(screen, timing.ticks > 0), /*screen=*/true, /*blank=*/false);
  }

  core::Outcome<Picture> drawRaceInFront(const RacePicture& race, const render::FrameTiming& timing) {
    core::Outcome<render::FrameViews> views = core::Outcome<render::FrameViews>::success({});
    {
      KAMATA_ZONE("build the frame");
      followRenderSize(*race.frames);
      views = race.frames->buildViews(*race.previous, *race.current, timing.alpha);   // no camera before its first tick: a picture of nothing
    }
    if (!views.ok()) return core::Outcome<Picture>::failure(views.error);
    core::Outcome<std::uint64_t> fence = loop_.sink.drawViews(views.value, race.scene);
    if (fence.ok() && race.gameOverlay != nullptr) {   // a race-side screen of the game: the pause over the frozen race, the replay's overlay over the replay
      KAMATA_ZONE("draw the game's race-side screen");
      fence = loop_.sink.drawScreen(ScreenPicture(race.gameOverlay), timing.ticks > 0);
    }
    return pictureOf(fence, /*screen=*/false, views.value.count == 0);
  }

  core::Outcome<Picture> drawOwnRace(const render::FrameTiming& timing) {
    core::Outcome<render::FrameViews> views = core::Outcome<render::FrameViews>::success({});
    {
      KAMATA_ZONE("build the frame");
      // Before the race's first tick there are no facts to draw: the screens before it draw nothing yet.
      if (loop_.race == nullptr) return core::Outcome<Picture>::failure("the loop has no race to draw");
      if (loop_.lead == nullptr || !loop_.lead->blank(totals_.ticks)) {
        followRenderSize(loop_.race->frames());
        views = loop_.race->frames().buildViews(loop_.race->observed().previous(), loop_.race->observed().current(), timing.alpha);
      }
    }
    if (!views.ok()) return core::Outcome<Picture>::failure(views.error);
    return pictureOf(loop_.sink.drawViews(views.value, SceneId::Race), /*screen=*/false, views.value.count == 0);
  }

  static core::Outcome<Picture> pictureOf(const core::Outcome<std::uint64_t>& fence, bool screen, bool blank) {
    if (!fence.ok()) return core::Outcome<Picture>::failure(fence.error);
    return core::Outcome<Picture>::success({fence.value, screen, blank});
  }

  // What the presenter learned of the compositor (told once, with the picture it applies to).
  static void announce(const render::PacingEvent& event) {
    if (event.kind == render::PacingEventKind::RefreshRejected && event.tookExpectedRate) {
      std::printf("pacing: the compositor reports a refresh period of %lld ns but the pictures are shown every %lld ns (no presentation feedback to settle it): the display mode's %lld a second on the program's own clock instead, as the pictures show\n",
                  static_cast<long long>(event.reported), static_cast<long long>(event.measured), hertz(event.fallbackPeriod));
    } else if (event.kind == render::PacingEventKind::RefreshRejected) {
      std::printf("pacing: the compositor reports a refresh period of %lld ns but the pictures are shown every %lld ns (no presentation feedback to settle it): 60 a second on the program's own clock instead, the ticks of pictures the display cannot show caught up\n",
                  static_cast<long long>(event.reported), static_cast<long long>(event.measured));
    } else if (event.kind == render::PacingEventKind::MultipleBelieved) {
      std::printf("pacing: the pictures are shown every %lld ns, whole periods of the %lld ns the compositor reports: believed (the GPU is the limit, or the compositor reports a multiple of the display's rate)\n",
                  static_cast<long long>(event.measured), static_cast<long long>(event.reported));
    } else if (event.kind == render::PacingEventKind::SteppedDown) {
      std::printf("pacing: the pictures miss flips at %lld a second, stepped to %lld (the game still runs 60 ticks a second; back up when the GPU has room)\n", hertz(event.reported), hertz(event.measured));
    } else if (event.kind == render::PacingEventKind::SteppedUp) {
      std::printf("pacing: the GPU has room at %lld a second again, stepped back up to %lld\n", hertz(event.reported), hertz(event.measured));
    } else if (event.kind == render::PacingEventKind::ProbedUp) {
      std::printf("pacing: trying %lld a second again (from %lld; kept if the pictures hold it, else back down and a longer wait)\n", hertz(event.measured), hertz(event.reported));
    }
  }

  // A picture period in whole pictures a second (rounded).
  static long long hertz(core::Nanoseconds period) { return period > 0 ? static_cast<long long>((render::kNanosecondsPerSecond + period / 2) / period) : 0; }

  // The picture's row in the frame log, and the totals.
  void record(const render::FrameTiming& timing, core::Nanoseconds start, core::Nanoseconds spent, const Picture& picture) {
    KAMATA_FRAME();
    render::FrameLogRecord row;
    row.frame = timing.frame;
    row.ticks = totals_.ticks;
    row.predictedDisplayNs = timing.display;
    row.dropped = timing.dropped;
    row.ticksStepped = timing.ticks;
    row.pacingEvent = static_cast<std::uint32_t>(timing.event.kind);
    row.picturePeriodNs = timing.picturePeriod;
    announce(timing.event);
    row.cpuFrameNs = spent;
    row.cpuPassNs = loop_.sink.passTimes();
    row.firstFence = loop_.sink.firstFence();
    row.pictureStartNs = loop_.clock.readsHostSteadyClock() ? start : 0;   // (the GPU's end is on the host's steady clock: a counter's start is no time to measure from)
    loop_.log.submitted(row, picture.fence);
    ++totals_.pictures;
    totals_.lastBlank = picture.blank;
    if (picture.blank) ++totals_.blank;
    totals_.dropped += timing.dropped;
    totals_.cpuNs += spent;
  }

  const RaceLoop& loop_;
  LoopTotals totals_;
  std::uint32_t renderWidth_ = 0, renderHeight_ = 0;
  bool wasHeld_ = false;       // the hold's state at the last picture (the host is told when it changes)
  float lastAlpha_ = 1.0f;     // the interpolation of the last picture that was not held
  std::string error_;
};

}  // namespace

core::Outcome<LoopTotals> runRaceLoop(const RaceLoop& loop) { return Loop(loop).run(); }

}  // namespace kamata::host
