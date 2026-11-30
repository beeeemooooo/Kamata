#pragma once
// Which of the attract's scenes is on the GPU (docs/status/k8/memory.md P3, P4, P5b): the game's own points, kept. The game holds one of them at a time: the title's time-out loads the demo race
// (`0x24EBB8` state 3, the race loader `0x217678`) or the cinematic's pack (state 2, `0x23DC98`, set up by `0x23DF50`) into the memory the other used, and its Start leads to the menus, whose race load
// (`0x217678` again) and boot chain (`0x24C838`) reuse it all (docs/behaviour/title-screen.md 2.4, menus/runner_grand_prix.md). Ours loads at the same points, each behind its own "Now Loading" wait (owner
// 2026-11-24: "load when the original game does it"; before, the loads started when the title began, about 15.5 s early, so that they were done by the wait): the demo when the demo's wait begins
// (`DemoSource::beginNext`), the cinematic's city when the cinematic's wait begins (`CinematicSource::load`, `LoadingFlowScreen`). What is left here is the dropping. The title knows which turn its time-out is
// (the toggle `gp - 0x695C`, title-screen.md 2.5): the title before the demo's turn drops the cinematic's city; the title before the cinematic's turn drops the demo; the title's Start (the menus,
// a race) drops both. So at most one of the two scenes is in place, and none is loading while the title shows.
//
// The demos are `DemoSource`'s; the cinematic's scene is `CinematicSource`'s, which the window implements (`live::CinematicStage`). A run with no cinematic source (the tests, the tools: no cinematic's scene on
// a GPU) moves only the demo.
#include "host/cinematic_source.h"
#include "host/demo_source.h"

namespace kamata::host {

class AttractScenes {
 public:
  // `cinematic` null: a run with no cinematic's scene to move (the demo's turn is the only one handled). Both outlive this object.
  AttractScenes(DemoSource& demo, CinematicSource* cinematic) : demo_(demo), cinematic_(cinematic) {}

  // The title's first tick of an entry: its time-out shows the demo (`demoNext`) or the cinematic. The scene of the other turn is dropped.
  void titleBegins(bool demoNext);
  // The title's Start: the menus or a race follow, which draw neither.
  void leave();

 private:
  DemoSource& demo_;
  CinematicSource* cinematic_;
};

}  // namespace kamata::host
