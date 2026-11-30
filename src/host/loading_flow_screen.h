#pragma once
// The "Now Loading" screen as a screen of the flow (docs/behaviour/loading-screen.md 5.3, register D804): `ui::LoadingScreen` behind `flow::Screen`. The flow knows the pad's Start and the end of a screen; the ui
// layer knows the loading animation; this host-side adapter is the one place that knows both, as `TitleFlowScreen` is for the title. The picture of the last tick is kept for the renderer to read (`picture()`).
#include "flow/screen.h"
#include "host/cinematic_source.h"
#include "host/demo_source.h"
#include "host/problem_sink.h"
#include "host/race_failure.h"
#include "host/race_loads.h"
#include "host/screen_picture.h"
#include "ui/loading/loading_screen.h"
#include "view/loading_frame.h"

namespace kamata::host {

class LoadingFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  // Each wait asks `source` for the next demo when it begins (`DemoSource::beginNext`) and takes that demo's timeline; its end has the demo's race in place (`finish`). A load that failed ends the wait as Start would,
  // in a new title (the load's `srand` has been done by then: the library's stream is the plan's, which the next demo's own `srand` replaces). Start while the load runs cancels the wait and does not wait for it: the
  // source goes on loading and the next wait takes the same demo. `source` outlives the screen.
  // `races`, when given, makes the screen the wait for the player's race too (ours, D1045): entered from the menus' race choice or the pause menu's retire it waits for the load of `RaceLoads` for `kPlayerWaitTicks`, Start does not cancel it, and
  // its end puts that race in place; a load that failed ends the wait in the title **and is a failure of the run** (`failure`, race-flow-host.md 3: the cause is printed and the exit code is 1).
  // `cinematic`, when given, is the cinematic's scene: the cinematic's wait starts its load when it begins (the game's own point, owner 2026-11-24: load when the original game does it), polls it each tick and puts it in place at its end; a late load holds the wait's last
  // picture (a run played by hand) or is joined (a reproducible run). A scene that cannot be loaded ends the wait in a new title.
  // `problems`, when given, is told of a player's race that could not be loaded because the memory ran out (`core::Outcome::outOfMemory`): that load is given up and the wait ends as a failed one does (`Back`: the menus again,
  // the title after a retire) with the run going on, where any other load failure ends the run (`failure`). Without it the memory failure ends the run like the others.
  LoadingFlowScreen(const ui::LoadingConstants& constants, DemoSource& source, RaceLoads* races = nullptr, RaceFailure* failure = nullptr, CinematicSource* cinematic = nullptr, ProblemSink* problems = nullptr)
      : constants_(constants), loading_(constants, {}), source_(source), races_(races), failure_(failure), cinematic_(cinematic), problems_(problems) {}
  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override;

  const view::LoadingFrame& frame() const { return frame_; }
  ScreenPicture picture() const override { return &frame_; }

 private:
  ui::LoadingConstants constants_;
  ui::LoadingScreen loading_;
  DemoSource& source_;
  RaceLoads* races_;
  RaceFailure* failure_;   // where a failed load of the player's race is said, which ends the run (null: the wait only goes back to the title)
  CinematicSource* cinematic_;   // the cinematic's scene (null: nothing to wait for)
  ProblemSink* problems_;        // told of a race given up for want of memory (null: that ends the run)
  DemoPlan plan_;          // the demo the wait is for; empty (zero) in the cinematic's wait, which takes nothing from the source
  flow::ScreenStatus stepDemo(const flow::ScreenInput& input, flow::ScreenContext& context);
  flow::ScreenStatus stepCinematic();
  flow::ScreenStatus stepPlayer();

  enum class Kind : std::uint8_t { Demo, Cinematic, Player };   // the three waits (the player's: the menus' race choice, the pause menu's retire)
  bool waiting_ = false;   // a wait has begun and not ended
  bool failed_ = false;    // its demo could not be loaded
  Kind kind_ = Kind::Demo;      // what the wait in progress is for
  bool holding_ = false;   // the wait is over and the demo is not ready: the last picture is held
  view::LoadingFrame frame_;
};

}  // namespace kamata::host
