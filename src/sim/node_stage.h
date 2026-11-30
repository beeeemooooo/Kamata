#pragma once
// 0x204338 over the car record: a car follows the words the course gives about its node (node_state.h has the arithmetic). The fields it
// reads and writes are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/constants/course.h"
#include "sim/node_state.h"
#include "sim/world.h"

namespace kamata::sim {

// The halfword `landingState` is the detour's phase here (1 while a detour runs); 0x202708 uses the same halfword as its landing state, and which
// role it is is unresolved (car-fields.tsv). `searchWord` runs 0x20DF30 mode 1, which reads course data only, so it needs no flush and reload (7.3).
// Only a car whose segment changed (`segmentChanged`, set by 0x20C358) is looked at. `flagWordOf(node)` is the course's flag word of a node and
// `searchWord(node, second)` the second word of 0x20DF30 (the two flagged-node searches); both are asked only when the original asks.
template <class FlagWordOf, class SearchWord>
void stepCarDetour(Car& car, const CarBody& body, const DetourConstants& constants, const World& world, FlagWordOf flagWordOf, SearchWord searchWord) {
  if (car.segmentChanged == 0) return;
  DetourInputs in{};
  in.bits = car.nodeBits;
  in.hold = car.bitsHold;
  in.across = car.lateral;
  in.carClass = static_cast<std::int32_t>(body.carClass);
  in.speed = car.speed;
  in.speedFloor = constants.speedFloor;
  in.movingAlong = static_cast<std::int16_t>(car.movingAlong);
  in.phase = static_cast<std::int16_t>(car.landingState);
  in.anchor = static_cast<std::int32_t>(car.detourAnchor);
  in.node = static_cast<std::int32_t>(car.node);
  in.courseSub = world.courseSub;
  in.flagWord = flagWordOf(in.node);
  in.nodeCount = world.nodeCount;
  const std::int32_t second = static_cast<std::int32_t>(car.previousNode);
  const DetourResult out = stepDetour(in, [&] { return searchWord(in.node, second); });
  car.nodeBits = out.bits;
  car.bitsHold = out.hold;
  car.detourAnchor = static_cast<std::uint32_t>(out.anchor);
  car.landingState = static_cast<std::uint16_t>(out.phase);
}

}  // namespace kamata::sim
