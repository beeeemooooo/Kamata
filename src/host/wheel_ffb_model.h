#pragma once
// The steering wheel's torque model (RRV-arcade/FFB-IMPLEMENTATION-PLAN.md sections 8.2 and Phase 3): self-aligning
// torque, damping, friction, a centring spring on the hand wheel, road texture, impacts, engine and understeer, as
// pure functions of one FfbState and the player's tuning. Tested without a device; the sender
// (host/wheel_ffb_sender.h) filters and applies it.
#include "host/wheel_ffb.h"

namespace kamata::host {

// The components of one instant's torque, in Nm at the rim. `total` is the constant force the sender applies
// (after the master gain and the torque cap); `scrub` is the understeer vibration trigger (0..1) that the sender
// turns into a short texture burst, and `engine` is the periodic engine magnitude in Nm; both are raw here and
// budgeted by the sender. The rest are the constant parts and the debug overlay's values.
//
// The road's own texture is not here: it needs the suspension's change from one tick to the next, so the sender
// derives it (host/wheel_ffb_sender.h) and the model only supplies the persistent cues (kerb and scrub).
struct FfbTorque {
  float sat = 0.0f;             // Nm
  float damping = 0.0f;         // Nm
  float friction = 0.0f;        // Nm
  float spring = 0.0f;          // Nm
  float scrub = 0.0f;           // the understeer scrub trigger 0..1 (silent when the texture or understeer knob is 0)
  float impact = 0.0f;          // Nm peak of a new hit's shake (never a constant bias)
  float engine = 0.0f;          // Nm peak of the firing sine
  float engineHz = 30.0f;
  float understeer = 0.0f;
  float total = 0.0f;           // Nm
};

// The torque of `state` with `handRate` (the hand wheel's rate, radians a second at the rim, computed by the sender
// from two snapshots and the base's rotation). A zero
// torque for an inactive or paused state. The constant part is SAT, damping, friction and the hand-wheel spring; the
// scrub is a trigger the sender merges with the road's jerk and the kerb, and the engine is its firing sine's
// magnitude. Both periodic values are raw (0..1); the sender owns their budget against the constant.
FfbTorque wheelFfbTorque(const FfbState& state, const FfbTuning& tuning, float handRate);

// The tuning from the environment (`KAMATA_FFB_GAIN`, `KAMATA_FFB_MAX`, and the per-component `KAMATA_FFB_*`
// percentages), applied over `base`: the ini's values are the base and a variable that is set wins for this run. An
// unset variable keeps `base`; `KAMATA_FFB=off` is handled by the caller (it never creates the sender).
FfbTuning wheelFfbTuningFromEnvironment(const FfbTuning& base);
FfbTuning wheelFfbTuningFromEnvironment();

}  // namespace kamata::host
