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
// race, a pause, a menu, the window without focus, the race over): a default FfbState is that. The car's fields are
// read from `sim::Car` and the hand wheel's from `ControlState` in `stepTickCritical` (tick_step.cpp); none are
// written back.
struct FfbState {
  bool active = false;
  bool paused = false;
  float steeringAngle = 0.0f;    // car.steeringAngle, radians
  float wheelPosition = 0.0f;    // the hand wheel itself, -1..1, 0 centre (ControlState::wheelPosition): the spring's source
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

// The torque model's constants, in Nm at the rim (RRV-arcade/FFB-ARCADE-MATCH-PLAN.md). The arcade wheel is a
// ~3.5 Nm servo through a belt; a direct-drive wheel is stiffer and faster, so `devicePeakTorqueNm` says what full
// authority is and `maxTorqueNm` caps the arcade-sized torque. `gain` is a master trim (0..1).
struct FfbTuning {
  float devicePeakTorqueNm = 5.0f;   // full SDL level; measure the wheel (the R5 is sold as 5.5 Nm peak)
  float maxTorqueNm = 3.2f;          // never ask for more than this at the rim

  // The components' peaks, Nm at the rim. The settings' percentages scale these.
  float satNm = 3.0f;                // self-aligning torque in a loaded corner
  float dampingNm = 1.0f;            // opposing the rate the wheel turns at
  float frictionNm = 0.30f;          // Coulomb friction against any steering motion
  float springNm = 1.20f;            // low-speed centring at full lock
  float impactNm = 2.5f;             // a wall, a car, a hard kerb (the sender envelopes it)
  float landingNm = 1.4f;            // a hard landing after a jump
  float engineNm = 0.10f;            // the engine's firing sine

  // The texture knob (0..2) and the peaks it scales: a road bump and a kerb.
  float texture = 1.0f;
  float textureNm = 0.18f;
  float kerbNm = 0.85f;

  float understeer = 0.6f;           // how much the wheel lightens and scrubs when the front slides
  float gain = 1.0f;                 // master trim, applied once at the end

  // Belt-drive emulation. The arcade wheel's belt adds compliance, inertia and friction; a direct-drive base has
  // none of them, so without this a 3.2 Nm cap feels harsh and twitchy. `beltResonanceHz`/`beltDampingRatio` shape
  // the compliance, and the friction terms use the hand wheel's own rate (`wheelRotationDegrees` converts it).
  bool belt = true;
  float beltResonanceHz = 25.0f;
  float beltDampingRatio = 0.8f;
  float beltFrictionNm = 0.30f;
  float beltViscousNmPerRadSec = 0.08f;
  float beltSlewNmPerSec = 50.0f;
  float wheelRotationDegrees = 270.0f;   // the base's lock-to-lock, set in Pit House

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
