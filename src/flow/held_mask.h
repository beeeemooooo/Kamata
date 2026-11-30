#pragma once
// The one mechanism by which a screen does not see the press that entered it (ours; flow.md 5.4, race-flow-host.md 5): while armed, a button that is held reads as not held, and the mask lifts the first tick the button is let go.
// `Flow` arms it for the Start that ends the demo; `host::StartMask` is the same mask over the controls the race, the Replay and the game's results read.
namespace kamata::flow {

class HeldMask {
 public:
  void arm() { armed_ = true; }
  bool armed() const { return armed_; }
  // The level the screen sees for `held` this tick.
  bool apply(bool held) {
    if (!armed_) return held;
    if (!held) armed_ = false;
    return false;
  }

 private:
  bool armed_ = false;
};

}  // namespace kamata::flow
