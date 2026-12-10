#pragma once
// The controls of a whole flow run, by flow tick (ours, `--record-flow` and `--play-flow`): what a run played by hand fed to the flow, kept so that a hidden run can feed the same again and reach the same screens on the same
// ticks. The one source of the flow's controls is `LeadIn::step` (the screens, the menus, the pause and the player's race all read the controls it hands out), so this records and replays there and nowhere else.
// A track is the changes of the controls (a tick's controls are those of the last change at or before it), the checkpoints at which the replay proves it has not drifted (the flow's tick, mode and the library's random
// state at every change of mode), and what the replay needs besides the controls: the career the run started from, the one setting that reaches the game's own state (the extra chase camera), and the reason the run could
// not be reproduced, when it could not. Header-only (the lead-in, which every screen test includes, reads it); the file's bytes are `flow_track_file.h`. Pure: no clock, no device, no file.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "host/control_state.h"

namespace kamata::host {

// The flow's state at a change of mode: the tick that ended the mode's predecessor (the flow's tick count after it), the mode now in front (`flow::Mode`) and the library's random state.
struct FlowCheckpoint {
  std::uint64_t tick = 0;
  std::uint8_t mode = 0;
  std::uint32_t random = 0;
  bool operator==(const FlowCheckpoint&) const = default;
};

struct FlowControlChange {
  std::uint64_t tick = 0;   // the flow tick the controls are in force from
  ControlState controls;
  bool operator==(const FlowControlChange&) const = default;
};

struct FlowTrack {
  std::string version;              // the program's version that recorded it (a note, not a gate: the checkpoints are the gate)
  std::uint64_t endTick = 0;        // the flow's ticks when the run ended: the replay has controls for no more
  bool extraChaseCamera = false;    // the player's extra chase camera at the start (it changes the race's own state; kamata.ini's value in a played run)
  bool hasStore = false;            // the menus had a career file to save to at all (a run played by hand does; a hidden one does not)
  bool hasCareer = false;           // the career file existed at the start
  std::vector<std::uint8_t> career; // its bytes at the start (the replay's own copy is the career the menus load and save)
  std::string refusal;              // not empty: the run cannot be reproduced, and why (the replay refuses it with this)
  std::vector<FlowControlChange> changes;   // by tick, rising; the first is the first tick at which any control is held
  std::vector<FlowCheckpoint> checkpoints;  // by tick, rising

  // The controls in force at flow tick `tick`: all released before the first change.
  ControlState at(std::uint64_t tick) const {
    const auto next = std::upper_bound(changes.begin(), changes.end(), tick, [](std::uint64_t t, const FlowControlChange& change) { return t < change.tick; });
    return next == changes.begin() ? ControlState{} : std::prev(next)->controls;
  }
  bool operator==(const FlowTrack&) const = default;
};

// Builds a track while a run is played: the controls of every tick, from `LeadIn::step`, and the reasons the run cannot be reproduced (the first one is kept).
class FlowTrackWriter {
 public:
  // The controls the flow was given at `tick`: kept when they differ from the tick before's (the first tick's differ from none held).
  void sample(std::uint64_t tick, const ControlState& controls) {
    if (controls == last_) return;
    last_ = controls;
    track_.changes.push_back({tick, controls});
  }
  void checkpoint(const FlowCheckpoint& checkpoint) { track_.checkpoints.push_back(checkpoint); }
  // Says the run cannot be reproduced; the first reason stays.
  void refuse(std::string reason) {
    if (track_.refusal.empty()) track_.refusal = std::move(reason);
  }
  FlowTrack& track() { return track_; }
  const FlowTrack& track() const { return track_; }

 private:
  FlowTrack track_;
  ControlState last_;
};

}  // namespace kamata::host
