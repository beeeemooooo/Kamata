#pragma once
// The loop of a race that is drawn (K3 plan 3.5; register D78): one iteration a picture. The presenter decides the picture (a tick or not, how far between ticks), a tick steps the
// session over the source's input, the frame builder makes the picture's command stream, a sink records it into the presenter's target, the presenter hands it over and the frame
// log gets its row. The windowed run and the deterministic run (`--deterministic`, `--shot`) are this one loop with different parts behind four interfaces, and the loop names no
// window, no device and no graphics API, so a CPU test runs it with fakes (tests/host_race_loop_test.cpp).
#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "core/clock.h"
#include "core/outcome.h"
#include "host/control_state.h"
#include "host/hash_chain.h"
#include "host/run_hold.h"
#include "host/frame_builder.h"
#include "host/overlay_picture.h"
#include "host/race_command.h"
#include "host/race_stage.h"
#include "host/race_sound.h"
#include "host/race_source.h"
#include "host/race_picture.h"
#include "host/tick_observer.h"
#include "host/screen_picture.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/frame_views.h"
#include "render/present/plan/frame_log.h"
#include "render/present/frame_pacer.h"

namespace kamata::host {

class FlowMusic;
class LeadIn;

// What a run counted.
struct LoopTotals {
  std::uint64_t pictures = 0, blank = 0, ticks = 0, dropped = 0, resizes = 0;
  bool lastBlank = false;        // the last picture was a picture of nothing (a tick with no camera)
  core::Nanoseconds cpuNs = 0;   // the loop body's CPU time over all pictures
  HashChain replay;
  RaceVerdict verdict;           // how the run ended
};

// Records a picture into the presenter's target (the sink holds the presenter) and submits it.
class FrameSink {
 public:
  virtual ~FrameSink() = default;
  // Draws `stream`, built over the scene `scene` (a picture of nothing when it is null: a tick with no camera). Returns the fence value the GPU reaches after the picture.
  virtual core::Outcome<std::uint64_t> draw(const render::CommandStream* stream, SceneId scene) = 0;
  // Draws the views of a frame (K6 H1a): none is a picture of nothing, one is `draw`'s, and a sink that draws more (the recorder's) says so by overriding this; the default refuses a split frame.
  virtual core::Outcome<std::uint64_t> drawViews(const render::FrameViews& views, SceneId scene) {
    if (views.count > 1) return core::Outcome<std::uint64_t>::failure("this sink draws one view of a frame");
    return draw(views.count == 0 ? nullptr : views.stream[0], scene);
  }
  // Draws the picture of the screen in front (the screen's last tick as plain data). `newTick` says the screen has been stepped since the last picture: a screen whose picture reads the one before it
  // (the Namco logo's glow) draws a new field only then and shows the last one again between ticks. Returns the fence value the GPU reaches after the picture.
  virtual core::Outcome<std::uint64_t> drawScreen(const ScreenPicture& picture, bool newTick) = 0;
  // Draws the settings menu's page over what the target holds (`OverlayPicture`, ours): after the picture of a screen, a race or the demo, on every path. Returns the fence value the GPU reaches after it. A sink that
  // draws no menu says so by failing; the loop asks for an overlay only when it was given a source.
  virtual core::Outcome<std::uint64_t> drawOverlay(const OverlayPicture& picture) {
    (void)picture;
    return core::Outcome<std::uint64_t>::failure("this sink draws no settings menu");
  }
  // The CPU time of each pass of the last picture (the frame log's columns).
  virtual const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const = 0;
  // The fence of the first list of the last picture, when it was recorded in several (K10 deck pacing); 0 when it was one list or the sink does not know (then the picture's lists are its last one alone).
  virtual std::uint64_t firstFence() const { return 0; }
};

enum class SizeKind : std::uint8_t { Unchanged, Resized, Minimised };
struct SizeFollow {
  SizeKind kind = SizeKind::Unchanged;
  std::uint32_t width = 0, height = 0;   // the picture's size after a resize
};

// What surrounds the loop: a window (its events, size and controls) or nothing at all.
class LoopHost {
 public:
  virtual ~LoopHost() = default;
  // Handles what is pending before picture number `pictures`; false once the user ended the run.
  // `escapeQuits` says whether the Escape key ends the run now (the logo, the cinematic, the title and the demo: yes; a race and the results use it themselves, register D1051).
  virtual bool pump(std::uint64_t pictures, bool escapeQuits) = 0;
  // Brings what the picture is drawn into to the window's size. `Resized` says the new size (the sink and the presenter have it already); `Minimised` has nothing to draw.
  virtual core::Outcome<SizeFollow> follow() = 0;
  // Waits a little while the window is minimised.
  virtual void idle() = 0;
  // Whether the run is suspended (ours, race-flow-host.md 5): a window played by hand that has no input focus. While it is, the loop steps no tick, times no picture and records nothing (it idles as it does for a minimised window); the
  // host has the controller quiet and the sound device paused, and the race is as it was on refocus: not paused, not advanced. A run that is not played by a window (a test, a hidden window) is never suspended.
  virtual bool suspended() { return false; }
  // The run is held or let go (`RunHold`; called when the state changes, before the picture it applies to): the host stops its sound and quiets the controller while the run is held, and has them as before when it is let go.
  virtual void hold(bool held) { (void)held; }
  // What the player does now.
  virtual ControlState controls() = 0;
};

// Takes the frame log's row of each picture, with the fence the GPU reaches when it is done.
class FrameLogger {
 public:
  virtual ~FrameLogger() = default;
  virtual void submitted(const render::FrameLogRecord& row, std::uint64_t fence) = 0;
};

// What the loop runs over: the race's parts, the presenter's timing and the four interfaces above. `limit` is the number of race ticks to run (the pictures of the last tick are
// drawn); `playedByHand` samples the host's controls once a tick (a run that must be reproducible does not). `lead`, when given, runs the screens before the race (lead_in.h):
// their ticks are timed like the race's and their pictures are of nothing unless the screen draws (`FrameSink::drawScreen`), or, for a race in front (a `RacePicture`: the demo's, the player's), a frame of that race's own builder drawn in its scene, with the pause menu over it when the picture has one. Null: the race alone.
// `race` is the race the loop runs itself (`--race`, the tools, the tests): its stage steps the ticks, hashes them (`LoopTotals::replay`), records them and drives the motors. With a race as a screen of the machine
// (`flow::Screens::race`) the loop has none (null): the races are the screen's and are replaced at run time, the race's ticks are counted by the lead-in (`LeadIn::raceTicks`) and `limit` ends the run at that many of them.
struct RaceLoop {
  RaceStage* race = nullptr;
  render::FramePacer& pacer;
  FrameSink& sink;
  LoopHost& host;
  FrameLogger& log;
  const core::Clock& clock;
  std::uint64_t limit = 0;
  bool playedByHand = false;
  LeadIn* lead = nullptr;
  FlowMusic* flowMusic = nullptr;       // the screens' music, stepped with each screen tick (null: the screens are silent)
  // The hold (`run_hold.h`; null: the run is never held): while `hold` says so no tick is stepped and no input is read, and each picture is the last one's scene again (its tick, its interpolation); on release the pacer
  // is re-based (`FramePacer::resume`). The loop only reads it, once a picture, after `LoopHost::pump`: whoever holds the run (the settings menu, the developer's `--settings-hold` script) does it from the host's pump.
  RunHold* hold = nullptr;
  // The settings menu's page (`overlay_picture.h`; null: the run has none): asked for once a picture, after the picture is drawn by any path (a screen, a race in front, the loop's own race), and drawn over it.
  OverlaySource* overlay = nullptr;
  // The flow's ticks to run (`--play-flow`: the recording's, or up to the last picture asked for); none: the run is ended by `limit`, the user or the flow. As the limit, the pictures of the last tick are drawn.
  std::optional<std::uint64_t> flowLimit;
};

// Runs until `limit` ticks have run, the user ends the run, or the simulation refuses a tick. Fails for an input the source cannot give, a frame the builder refuses, a size the host
// cannot follow or a sink failure.
core::Outcome<LoopTotals> runRaceLoop(const RaceLoop& loop);

}  // namespace kamata::host
