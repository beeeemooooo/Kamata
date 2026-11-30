// The functions on a car's body, wheels and frames, and on the players' records (docs/behaviour/simstate.md 8.9).
#include <cstddef>
#include <optional>

#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/car_frame_stage.h"
#include "sim/cornering_push_stage.h"
#include "sim/forces_stage.h"
#include "sim/lateral_push_stage.h"
#include "sim/node_stage.h"
#include "sim/node_state.h"
#include "sim/player_status_stage.h"
#include "sim/wheel_stage.h"

namespace kamata::sim {

using bound::fail;

void BoundTree::spreadOverWheels(std::uint32_t car) {
  stepSpreadOverWheels(carAt(car), bodyAt(car), table());
}

void BoundTree::springDampers(std::uint32_t car) { stepCarSpringDampers(carAt(car).wheels, bodyAt(car).wheels); }

void BoundTree::corneringPush(std::uint32_t car) {
  stepCarCorneringPush(
      carAt(car), bodyAt(car), data_.constants.cornering,
      [this](std::uint32_t ref) {
        const CarSpec& spec = specAt(ref);
        return CorneringTuning{spec.corneringLimit, spec.corneringPush, spec.corneringSlide};
      },
      table());
}

void BoundTree::lateralPush(std::uint32_t car) {
  stepLateralPush(carAt(car), bodyAt(car), data_.constants.lateralPush, table());
}

void BoundTree::slopeFrames(std::uint32_t car) {
  const bool done = stepCarFrames(
      carAt(car), bodyAt(car), data_.constants.track, world(), table(), [this](std::uint32_t ref) { return specAt(ref).steeringMode; },
      [this](std::int32_t node) { return course_.start(node); }, [this](std::int32_t node) { return course_.segmentRecord(node); });
  if (!done) fail("slopeFrames", "the key by a ring of no nodes");
}

void BoundTree::nodeState(std::uint32_t car) {
  stepCarDetour(
      carAt(car), bodyAt(car), data_.constants.detour, world(), [this](std::int32_t node) { return course_.flagWord(node); },
      [this](std::int32_t node, std::int32_t second) {
        return nodeBits(1, node, second, 0, [this](std::int32_t at) { return course_.flagWord(at); },
                        [this](std::int32_t first, std::int32_t next, std::uint32_t bit) { return flaggedNode(first, next, bit); });
      });
}

void BoundTree::bodyForces(std::uint32_t car) {
  constexpr bool kWithPull = false;  // the car update calls the forces with their second argument zero
  bound::RaceCars others(state_);
  const std::optional<PadRequest> pad = stepBodyForces(
      carAt(car), bodyAt(car), kWithPull, data_.constants.bodyForces, world(), table(),
      [this](std::int32_t kind) { return bound::entry(data_.constants.surfaceKinds, static_cast<std::size_t>(kind), "bodyForces", "a surface outside the table"); }, others);
  if (!pad) return;
  // The byte is in the sound record of the player (the first car) or of the computer-driven car after the human players.
  const std::size_t record = pad->first ? pad->player : pad->player + kFirstComputerRecord;
  if (record >= state_.playerSounds.size()) fail("bodyForces", "asks for a player's record beyond the table");
  state_.playerSounds[record].surface = pad->value;
}

void BoundTree::playerFlags(std::uint32_t car) {
  Car& c = carAt(car);
  const std::uint32_t player = bodyAt(car).player;
  if (player >= state_.status.size()) fail("playerFlags", "the car's player is beyond the status table");
  stepCarPlayerFlags(c, state_.status[player], state_.race.courseSub, data_.constants.playerFlags);
}

}  // namespace kamata::sim
