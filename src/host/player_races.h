#pragma once
// The player's races, one in place at a time (race-flow-host.md 3; register D1045): what the screens of the player's race, the menus and the "Now Loading" wait see of it, as the screens of the demo see `DemoSource`. The race in
// place is a `RaceStage`; the menus' race choice or the pause menu's retire asks for another (`RaceLoads`: the wait polls its load and swaps it in), and a race that ended or was left is told to the implementation (`ended`), which keeps its
// recording. The implementation is `host::PlayerStage`, which loads on another thread; `SingleRace` is the one race of a tool or a test that loads nothing.
#include "core/status.h"
#include "flow/screen.h"
#include "host/race_loads.h"
#include "host/race_stage.h"
#include "host/race_start.h"

namespace kamata::host {

class PlayerRaces : public RaceLoads {
 public:
  // The race in place: the one the race screen steps, the pictures show and the results read. Valid until `finish` swaps another in.
  virtual RaceStage& stage() = 0;
  // The race in place has ended or was left (`Finished`, `Restart` or `Left`) and its stage is closed: what it recorded is written, and what it left sounding is stopped.
  virtual void ended(flow::ScreenExit exit) = 0;
};

// The one race of a run that loads nothing (the tools, the tests of the screens): `load` has nothing to load and the wait is at once ready; `reload` fails, so a retire ends the run with a message instead of repeating a race that has left.
class SingleRace final : public PlayerRaces {
 public:
  explicit SingleRace(RaceStage& stage) : stage_(stage) {}
  RaceStage& stage() override { return stage_; }
  void load(const RaceStart&) override {}
  core::Status reload() override { return core::failed("this run has one race and cannot load another: a retire needs the player's races"); }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  void ended(flow::ScreenExit) override {}

 private:
  RaceStage& stage_;
};

}  // namespace kamata::host
