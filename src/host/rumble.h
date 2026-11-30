#pragma once
// The controller's vibration (docs/behaviour/pads.md 4.4 and 4.6, host-race.md 4a): what the simulation's pad record asks of the two motors after a tick, and the interface that carries it to the
// controller. The original's actuator write (0x20F478, Ghidra 2026-11-12) sends a DualShock two bytes of the player's pad record, `channelSmall` (+0x3A) and `channelPeak` (+0x3B), when the pad can
// vibrate (the record's capability byte +0x39, which the host stands in for) and its mode is not the wheel's (6, which sends the +0x68 block); the envelope (`sim::stepPadEnvelope`)
// has already made both zero for a digital pad and for a player who turned the vibration off, so a keyboard never vibrates. The protocol of the controller is the platform's: nothing of it is here.
#include <cstdint>

#include "sim/pad_record.h"

namespace kamata::host {

// The two motors as the original's actuator call takes them: the small one (the original's is on or off) and the large one (0 to 255).
struct RumbleLevels {
  std::uint8_t small = 0, large = 0;
  friend bool operator==(const RumbleLevels&, const RumbleLevels&) = default;
};

// What a pad record asks of the motors: the small motor's level and the large one's, from `channelSmall` and `channelPeak`.
RumbleLevels rumbleOf(const sim::Pad& pad);

// Where the levels go: the controller of the first player (a window's gamepad, or a test's fake). `set` is called after every race tick with that tick's levels, and with none when the run
// stops; an implementation hands them on (the window's to the rumble sender, which decides what changed and makes the platform call off the tick).
class RumbleSink {
 public:
  virtual ~RumbleSink() = default;
  virtual void set(const RumbleLevels& levels) = 0;
};

}  // namespace kamata::host
