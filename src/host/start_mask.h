#pragma once
// Start masked at the entry into a race (ours, race-flow-host.md 5): the press that left the title, the menus, the pause menu's restart or the results is still down when the race's first tick runs, and
// the flyover (and the pause) read a press as an edge. While armed, Start and the menu's confirm (which share keys) read as not held until both have been let go once. Applied to the controls before the pad sample
// is made, so the recorder never sees the entering press. A scripted run has no controls and is not masked. The mechanism is `flow::HeldMask`, the one `Flow` uses for the Start that ends the demo.
#include "flow/held_mask.h"
#include "host/control_state.h"

namespace kamata::host {

class StartMask {
 public:
  void arm() { mask_.arm(); }
  bool armed() const { return mask_.armed(); }
  ControlState apply(ControlState controls) {
    if (mask_.apply(controls.start || controls.confirm)) return controls;
    controls.start = controls.confirm = false;
    return controls;
  }

 private:
  flow::HeldMask mask_;   // the flow's own mechanism (the demo's end), over Start and the menu's confirm together
};

}  // namespace kamata::host
