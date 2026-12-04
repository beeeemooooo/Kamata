#pragma once
// 0x211778 over the car record: the step of one car and its player (player_step.h has the decisions). The pad input comes first (the autopilot from the
// game mode 5 on, the pad source below it), the pad word is cleared in a game mode of zero or less, then the car's functions run in the original's order:
// the over-rev countdown, the engine, the gearbox, the throttle and the brake; while the car is driven the clutch's torque joins the engine's
// (`sideForce.z`, the total the brake also adds to); the force limit and the steering follow, and the pad feedback ends it when the mode and the
// suppression flag say. The functions are the stage's callees (simstate 7.3.1), a member each named after the original, in the order called: they take the
// car the stage holds, and the pad word they read is the one the player's pad slot names, which the object that owns the slot (the thunk's adapters in V1, `BoundTree`) resolves. The game mode and the
// suppression flag are read at entry: no ported function writes either (no thunk stores to 0x01DC0140 or 0x01DC0BD8). The fields are named in
// docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/autopilot_stage.h"
#include "sim/car_record.h"
#include "sim/pad_word.h"
#include "sim/player_step.h"

namespace kamata::sim {

// The game's words: the game mode and the pad vibration's suppression flag.
struct PlayerStepWorld {
  std::int32_t gameMode;
  bool vibrationSuppressed;
  // Test and developer only (K6 M1b, the oracle's RRV_ORACLE_AUTODRIVE; the host's --autodrive for footage): while the race runs (game modes 2 to 4) the player's car is driven by the autopilot with full throttle instead of the pad
  // source, which a recording whose pad stream completes no lap needs to cross a section. Never set by a race the player plays or records.
  bool autodrive = false;
};
// The game modes the oracle's autodrive drives in: the race's start, run and end, not the flyover and the countdown (below 2) nor the autopilot's own (5 on).
inline constexpr std::int32_t kAutodriveFirstMode = 2;

// `Callees` has: `autopilot(player)`, `padSource(player)`, `clearPad(player)`, `overRev()`, `engine()`, `gearbox()`, `throttle()`, `brakeForce()`,
// `forceLimit()`, `steering()` and `padFeedback(player)` (the last, a jump in the original, ends the step).
template <class Callees>
void stepCarAndPlayer(Car& car, std::uint32_t player, const PlayerStepWorld& world, Callees&& callees) {
  if (autopilotSteers(world.gameMode)) callees.autopilot(player);
  else if (world.autodrive && world.gameMode >= kAutodriveFirstMode) {
    callees.autopilot(player);
    setAutopilotPadWord(car, static_cast<std::uint16_t>(autopilotPadWord(car) | kThrottleBits));   // the oracle's overlay ors the full throttle into the car's own pad word
  } else callees.padSource(player);
  if (clearsPadWord(world.gameMode)) callees.clearPad(player);
  callees.overRev();
  callees.engine();
  callees.gearbox();
  callees.throttle();
  callees.brakeForce();
  if (car.driven != 0) car.sideForce.z = withClutchTorque(car.sideForce.z, car.clutchTorque);
  callees.forceLimit();
  callees.steering();
  if (runsPadFeedback(world.vibrationSuppressed, world.gameMode)) callees.padFeedback(player);
}

}  // namespace kamata::sim
