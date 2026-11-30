#pragma once
// Creating the cars of a race (docs/behaviour/setup-and-seed.md 6.1 and 6.2, batch S4): 0x219FF8 makes a human player's car and 0x21A150 a computer-driven
// one. Each is the sequence of the pieces batch S2 and S3b ported (the geometry and the wheels, the physics, the placement on the grid) and a few stores of its
// own: the course's flags under the car, the pulse that starts a computer driver's lane planning, the first angle of its excursion, the threshold of its revs
// and the first of its own random draws. What is the car's body (its class, its refs to the specification, its gearbox choice, its roles, the wheels' constants
// and the lowering of the wheels of one model) is made by the loader (car_body.h) and read here. The colours (0x219EC8, 0x22BC28: `Car::tint` is the one word of them the tree reads, and it comes with the snapshot) and the words the update tree never reads (the
// computer driver's words at +0xE24 and +0xE70) are not kept. The roles of the words are assumed (setup-and-seed.md 11.3).
//
// The stages take the specification tables through `SimData` and the two things that need the course (the placement, the flags under the car) as
// callables, which `sim::setup` binds to the tree (setup.cpp). A car is built into the record it is given: the original first clears the whole block, so does this.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/angle.h"
#include "core/race_mode.h"
#include "sim/car_body_record.h"
#include "sim/car_build.h"
#include "sim/car_model_record.h"
#include "sim/car_physics.h"
#include "sim/car_record.h"
#include "sim/creation_constants.h"
#include "sim/node_state.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/random.h"
#include "sim/sim_data.h"

namespace kamata::sim {

// One car to build. `index` is the car's number in the pool (the key of its model and of its body), `slot` its place on the grid. The car's class, the refs to
// its specification and its gearbox choice are its body (`SimData::carBodies`, made by the loader: car_body.h), which the creation reads.
struct CarOrder {
  std::int32_t index;
  std::int32_t slot;
};

namespace car_creation_detail {

// The first half both creations share: the cleared record, the geometry's state words and the physics' state half (the wheels' starting travel, which is the
// model's, and the car's own stream seeded from `stream`: 0x219538 with 0x2199E0). The words the body holds (the wheels' mounts, lift, springs, the lowered model's
// lift) were made by the loader.
template <class Stream>
void buildCarRecord(Car& car, const CarOrder& order, const CarModel& model, Stream& stream) {
  car = Car{};
  const BuiltCar built = buildCarGeometry(model, kGameCarBuildConstants, order.index);
  applyBuiltCar(car, built);
  setCarPhysics(car, modelTravel(built), stream);
}

}  // namespace car_creation_detail

// 0x219FF8 (it ends in a call of 0x2DC640 with zero, a cache flush the simulation has no use for). `streamA` is the game's first stream, from which the car's own
// stream is seeded. `place(car, slot)` is the placement (0x219C18, which also takes the car's body; false when it refuses) and `nodeBits(node)` the flags the course gives the car's segment
// (0x20DF30 with mode 0). Returns false, with the car as far as it got, when the placement refuses (ours).
template <class Place, class NodeBits>
[[nodiscard]] bool createPlayerCar(Car& car, const CarOrder& order, const CarBody& body, const CarModel& model, RandomStream& streamA, Place&& place,
                                   NodeBits&& nodeBits) {
  car_creation_detail::buildCarRecord(car, order, model, streamA);
  if (!place(car, body, order.slot)) return false;
  car.nodeBits = nodeBits(static_cast<std::int32_t>(car.node));
  car.padWord = static_cast<std::uint32_t>(order.index);
  car.progressBoost = 1.0f;
  return true;
}

// 0x21A150. `streamB` is the game's second stream (the car's own stream is seeded from it), `race` the record the mode of the race comes from. The same
// callables as for a player. The excursion's first angle is the heading plus a bias brought back by one turn: the original's four words for that
// (gp - 0x7944 .. - 0x7938) are pi, 2 pi, -pi and 2 pi in every snapshot, the values of `core::wrapOnce`. The float of the specification the car keeps
// (`launchRemaining`) is read through the body's ref.
template <class Place, class NodeBits>
[[nodiscard]] bool createComputerCar(Car& car, const CarOrder& order, const CarBody& body, const CarModel& model, const SimData& data, const Race& race,
                                     const CreationConstants& constants, RandomStream& streamB, Place&& place, NodeBits&& nodeBits) {
  constexpr float kPulseSpread = 3.0f, kPulseBase = 5.0f;        // the cooldown of the first pulse: a draw times 3, plus 5
  constexpr float kSlotSpread = 10.0f, kSlotDivisor = 14.0f;      // and slot * 10 / 14 more on a late slot of mode 0
  constexpr std::int32_t kFirstSpreadSlot = 6;
  car_creation_detail::buildCarRecord(car, order, model, streamB);
  startLaunch(car, specOf(data, body.launchTuning));
  if (!place(car, body, order.slot)) return false;
  car.pulseMode = 1;
  car.pulseSecondTarget = car.laneFraction;
  car.pulseSecondValue = car.laneFraction;
  car.excursionTotal = core::wrapOnce(car.angles.y + constants.headingBias);
  car.nodeBits = nodeBits(static_cast<std::int32_t>(car.node));
  RandomStream own{car.randomState, streamB.divisor};  // the car's own stream draws with the game's stream divisor, as the stream it was seeded from
  float cooldown = own.fraction() * kPulseSpread + kPulseBase;
  if (raceModeOf(race) == core::RaceMode::GrandPrix && order.slot >= kFirstSpreadSlot) cooldown = cooldown + static_cast<float>(order.slot) * kSlotSpread / kSlotDivisor;
  car.pulseCooldown = cooldown;
  car.revThreshold = engineOf(data, body.engineData).idle + own.fraction() * constants.revSpread;
  car.randomState = own.state;
  car.progressBoost = 1.0f;
  return true;
}

}  // namespace kamata::sim
