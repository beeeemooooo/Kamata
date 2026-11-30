#pragma once
// Where a screen of the flow reads the player's controls (race-flow-host.md 2): the lead-in's sample of the tick, so that the pads never pass through `flow` (whose `ScreenInput` holds Start and the shoulders only).
#include <optional>

#include "host/control_state.h"

namespace kamata::host {

// The controls of the tick being stepped: none in a run that must be reproducible and has no script (idle pads).
class RaceControls {
 public:
  virtual ~RaceControls() = default;
  virtual const std::optional<ControlState>& controls() const = 0;
};

}  // namespace kamata::host
