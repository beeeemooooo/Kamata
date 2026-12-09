#pragma once
// The steering wheel's force feedback as the race's tick sees it (RRV-arcade/FFB-IMPLEMENTATION-PLAN.md Phase 2):
// a presentation-only snapshot of the player's car, the tuning the player chose, the one effect the platform is
// asked for, and the sink the race hands the snapshot to. None of it is hashed, recorded or read by the
// simulation: FFB on or off leaves the race bit-for-bit the same.
//
// The arcade's STR board was a servo driven by a small command block (FFB-RESEARCH-AND-PLAN.md 3 and 4). A PC
// wheel has its own servo, so the host synthesizes the torque from the same vehicle state (Phase 3): this header
// is the interface between the tick and that model, not a copy of the arcade's mailbox.
#include <array>
#include <cstdint>

namespace kamata::host {

// One tick of the player's car, for the torque model. `active` is false when nothing should turn the wheel (no
// race, a pause, a menu, the window without focus, the race over): a default FfbState is that. The fields are
// read from `sim::Car` in `stepTickCritical` (tick_step.cpp) and never written back.
struct FfbState {
  bool active = false;
  bool paused = false;
  float steeringAngle = 0.0f;    // car.steeringAngle, radians
  float speed = 0.0f;            // car.speed
  float lateral = 0.0f;          // car.velocityBearing: the lateral value the engine and steering tables read
  float frontForce = 0.0f;       // the front wheels' lateral force (a fallback is the slip angle)
  float load = 0.0f;             // car.load, 0..1
  float revs = 0.0f;             // car.revs
  float slip = 0.0f;             // car.slip
  float slipRate = 0.0f;         // car.slipRate
  std::array<float, 4> travelRate{};   // each wheel's suspension travelRateChange
  bool edge = false;             // car.againstEdge
  bool contact = false;          // car.contacts != 0
  float impact = 0.0f;           // car.impact / 255, 0..1
  std::uint32_t wheelsDown = 0;  // car.wheelCounts.wheelsDown: 0 while the car is airborne
  float verticalSpeed = 0.0f;    // car.lastVelocity.y: the fall speed at the tick a landing starts
};

// The torque model's constants (ours; Phase 3 tunes them on the wheel). A gain of 0 is FFB off. `maxTorque` and
// `gain` are fractions of the device's full authority and are clamped in the sender as well.
struct FfbTuning {
  float gain = 0.35f;
  float sat = 1.0f;
  float damping = 0.6f;
  float friction = 0.3f;
  float spring = 0.4f;
  float texture = 0.5f;
  float impactStrength = 0.8f;
  float landingStrength = 0.8f;
  float engine = 0.1f;
  float understeer = 0.6f;
  float maxTorque = 0.35f;
  // The suspension jerk (the mean change of the four wheels' travel rate from one tick to the next) under which the
  // road is silent, so smooth tarmac gives no texture. Presentation-only; `KAMATA_FFB_TEXTURE_THRESHOLD` overrides it.
  float textureThreshold = 0.15f;
  // A landing is felt only above `landingMin` (game units a second) and is at full strength at `landingFull`; both are
  // presentation-only and `KAMATA_FFB_LANDING_MIN` / `KAMATA_FFB_LANDING_FULL` override them.
  float landingMin = 2.0f;
  float landingFull = 8.0f;
};

// What the platform is asked for this instant: a constant force (-1..1), and the two periodic channels the model
// separates so that the road texture and the engine can have their own frequencies (both magnitudes 0..1). The
// device's side scales them: the SDL layer multiplies by 32767 and the wheel's own sign.
struct FfbOutput {
  float constant = 0.0f;
  float texture = 0.0f;      // the road/kerb texture and the understeer scrub, a sine magnitude
  float textureHz = 42.0f;
  float engine = 0.0f;       // the engine's firing order, a faint sine magnitude
  float engineHz = 30.0f;
};

// Where a tick's snapshot goes: the window's wheel backend (or a test's fake). `set` is called after every race
// tick and with a default FfbState when the race stops, pauses or the run is held; the implementation decides
// whether the wheel actually turns (focus, a working haptic device, a paused race).
class FfbSink {
 public:
  virtual ~FfbSink() = default;
  virtual void set(const FfbState& state) = 0;
};

}  // namespace kamata::host
