#pragma once
// 0x214788: a car's lap and the section of the lap it is in (K3 S2, docs/behaviour/rules.md 2). The lap counts up when the car's key (its place along the course
// in key-ring units) reaches `lap x keyRing`; the section counts up when the car passes the next of the two gate nodes of the start-line block, going the way
// the course runs, and is cleared when the lap counts up. Returns the lap before the call, which the callers compare the lap with. Assumed roles from the arithmetic.
#include <array>
#include <cstdint>

#include "sim/car_record.h"
#include "sim/node_crossing.h"

namespace kamata::sim {

struct CheckpointWorld {
  std::int32_t keyRing = 0;     // the ring the keys lap in: positive (the original divides by it)
  std::int32_t nodeCount = 0;   // the course's nodes: positive
  bool reverse = false;        // the course's direction word is nonzero
  std::array<std::int32_t, 2> gates{};  // the two nodes the sections are counted at
};

inline constexpr std::uint32_t kSectionsBeforeLap = 2;  // the section counts 0 and 1 are gated; 2 waits for the lap

inline std::uint32_t stepCheckpoint(Car& car, const CheckpointWorld& world) {
  const auto lap = static_cast<std::int32_t>(car.lap);
  const std::int32_t next = static_cast<std::int32_t>(static_cast<std::uint32_t>(lap) * static_cast<std::uint32_t>(world.keyRing));
  const auto key = static_cast<std::int32_t>(car.segmentKey);
  car.otherStanding = car.standing;
  car.previousLap = car.lap;
  if (next <= key) {
    car.standing = 0;
    car.lap += 1;
  }
  const std::int32_t completed = key / world.keyRing;
  car.finishedLaps = static_cast<std::uint32_t>(completed);
  if (car.standing >= kSectionsBeforeLap) return car.previousLap;
  if (static_cast<std::int32_t>(car.lap) - 1 != completed) return car.previousLap;
  if (car.segmentChanged != 0 && crossedNode(world.gates[car.standing], static_cast<std::int32_t>(car.previousNode), static_cast<std::int32_t>(car.node), world.reverse, world.nodeCount))
    car.standing += 1;
  return car.previousLap;
}

}  // namespace kamata::sim
