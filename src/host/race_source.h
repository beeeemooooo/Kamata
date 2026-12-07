#pragma once
// What a race starts from and where the inputs of its ticks come from: a replay file, or the designed default race with no one at the controllers (default_race.h). The one
// place that chooses between them; the race's run reads the same record either way.
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/outcome.h"
#include "host/control_state.h"
#include "host/race_start.h"
#include "host/replay_input.h"
#include "host/vibration.h"
#include "sim/pad_setup.h"
#include "sim/race_run.h"

namespace kamata::host {

// How many ticks the default race runs (a minute of the race) when the caller asks for no fewer.
inline constexpr std::uint64_t kDefaultRaceTicks = 3600;

class RaceSource {
 public:
  RaceSource() = default;   // an empty source with no ticks (`core::Outcome` holds a default value); `open` makes a real one

  // A source for a race that is neither a replay nor the default race (the demo's): its start block and pad setups, and no ticks to run (the caller steps it).
  static RaceSource designed(const RaceStart& start, const sim::PadSetups& setups);

  // `replayPath` names a replay file (read and decoded: a message names what is wrong with a file that is missing or damaged); empty is the default race, whose pad setups have the vibration
  // `vibration` says (a replay carries its own setups).
  // `designed` is the start of the designed race that runs when there is no replay (default: `defaultRaceStart`); a replay carries its own start and ignores it.
  static core::Outcome<RaceSource> open(const std::string& replayPath, Vibration vibration = Vibration::Off, const std::optional<RaceStart>& designed = std::nullopt);

  const RaceStart& start() const { return start_; }
  const sim::PadSetups& setups() const { return setups_; }
  std::uint64_t ticks() const { return ticks_; }
  bool fromReplay() const { return replay_ != nullptr; }
  std::uint32_t libraryRandom() const { return start_.config.libraryRandom; }   // the state of the C library's `rand` at the race's first tick as the start says

  // The input of tick `tick` (below `ticks()`). A replay gives its record (refused, naming it, when it is not a sample); the default race gives `live`'s controls through the controller's
  // sample (`controllerSamples`), or idle pads when there are none (`std::nullopt`: the headless run, and a run that must be reproducible).
  core::Outcome<sim::TickInput> input(std::uint64_t tick, std::optional<ControlState> live) const;
  // The input of tick `tick` from `live`'s controls whatever the source is (a race that runs from a file has the Replay's pads from the player's hands, not from the file): frame word from the race's start, any tick number.
  sim::TickInput liveInput(std::uint64_t tick, std::optional<ControlState> live) const;

  // The debug cycle of the camera button (ours; `RaceOptions::debugCameraCycle`, from KAMATA_DEBUG_CAMERA_CYCLE): the view button (V, the gamepad's North button) reaches the pad of the live controls with or
  // without it (the game's toggle of the race camera, pads.md 4.6); the option changes only the rule, the cycle through every ported mode, which is the race's: `SessionSetup::debugCameraCycle` from `cameraCycle()`.
  // A source that runs from a replay file ignores it (`cameraCycle()` stays false): such a race behaves the same with and without the option.
  RaceSource withCameraCycle(bool on) const;
  bool cameraCycle() const { return cameraCycle_; }

  // The player's extra chase camera (ours; `RaceOptions::extraChaseCamera`, kamata.ini `extra_chase_camera`): unlike the debug cycle it is part of the race's start (`RaceStart::extraChaseCamera`), so the race's recording holds it
  // and replays with it. A source that runs from a replay file keeps its file's.
  RaceSource withExtraChaseCamera(bool on) const;

  // The view button pressed at the race ticks `ticks` (ours, `--race-press view@T` of `--race`: the host's input path, nothing in the simulation): `input` holds the pad's Triangle down for a few ticks (`kPressTicks`, control_script.h) from each, over the live controls
  // or over the pads of a replay file, so that the game's toggle takes the race camera from the view from the car to the chase camera and back. A source with no presses gives what it always gave.
  RaceSource withViewPresses(std::span<const std::uint64_t> ticks) const;

  // The pause choice the source gives tick `tick` and stands by (a replay that records choices: its byte, a recorded None included), or none: the host derives one from the pads (`stepTick`).
  std::optional<sim::PauseInput> pauseChoice(std::uint64_t tick) const;
  // The volume steps the source puts in force at tick `tick` (a replay that records changes: version 4's tick record), or none: the steps in force stay (the start block's, `start().soundSteps`).
  std::optional<core::LiveSoundSteps> soundSteps(std::uint64_t tick) const;

  // A source that also says what the sound driver replied at each tick (a V4 run fed from the oracle's trace): `reports[t]` is the report tick `t` reads. Ticks past the list have none.
  // Without it the report is the host's mixer's (`stepTick`).
  RaceSource withSoundReports(std::vector<sim::SoundReport> reports) const;
  // The report the source gives tick `tick`, or none: the mixer's is used then.
  std::optional<sim::SoundReport> soundReport(std::uint64_t tick) const;

 private:
  RaceStart start_;
  sim::PadSetups setups_{};
  std::shared_ptr<const PadDriverReplay> replay_;   // null: the default race
  std::uint64_t ticks_ = 0;
  bool cameraCycle_ = false;   // `withCameraCycle`
  std::vector<std::uint64_t> viewPresses_;   // `withViewPresses`
  bool viewHeld(std::uint64_t tick) const;   // a scripted press holds the view button at race tick `tick`
  std::shared_ptr<const std::vector<sim::SoundReport>> reports_;   // null: the mixer's reports
};

}  // namespace kamata::host
