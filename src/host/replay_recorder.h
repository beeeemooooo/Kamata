#pragma once
// The host's recorder of a race (docs/formats/REPLAY.md, plan 7.1): the pad samples each tick consumed, taken at the simulation's input boundary (after the host's mapping of the keyboard and
// the gamepad, so an analog stick replays exactly), with the words the race started from, in the file's existing format and through its one writer (`core::encodeReplay`). A replay of the file
// (`kamata --race file --headless --expect <hash>`) reaches the run's own replay hash: the proof that a race played by hand can be reproduced. No file I/O here (`writeFileBytes`, file_bytes.h, writes what `encode` gives).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/live_sound_steps.h"
#include "core/outcome.h"
#include "host/race_start.h"
#include "sim/pad_sample.h"
#include "sim/pad_setup.h"
#include "sim/pause_choice.h"

namespace kamata::host {

class ReplayRecorder {
 public:
  // `start` and `setups` are the race's: what its source gave the session. `start.introTicks` is set by the recorder from the tick whose clock ended the flyover (the check of
  // `introEndMismatch`), whatever the caller put there.
  ReplayRecorder(const RaceStart& start, const sim::PadSetups& setups);

  // One call a race tick, in order, with the samples the tick consumed (`TickResult::pads`), the pause choice the tick was given (`TickResult::pause`: the menu's, or K5-A's from the pads; it is the tick's record, written
  // before the pad records and authoritative on replay, replay.h `tick_record_size`) and whether the tick's clock ended the flyover (`TickResult::introEnded`).
  // `steps`: the options' volume steps the tick put in force (the pause's sound page, applied at the tick: `TickResult::soundSteps`), none for a tick that changed nothing.
  void add(const sim::PadSamples& pads, sim::PauseInput pause, bool introEnded, std::optional<core::LiveSoundSteps> steps = std::nullopt);
  std::size_t ticks() const { return ticks_; }

  // The file's bytes for the ticks added so far; fails, saying why, for a header the file cannot hold.
  core::Outcome<std::vector<std::uint8_t>> encode() const;

 private:
  RaceStart start_;
  sim::PadSetups setups_;
  std::vector<std::uint8_t> inputs_;
  std::vector<core::LiveSoundSteps> steps_;   // the steps in force at each tick (the start block's until a change)
  bool stepsChanged_ = false;                 // a tick put other steps in force: the file's tick record then holds them (version 4)
  std::size_t ticks_ = 0;
  bool introEnded_ = false;
};

}  // namespace kamata::host
