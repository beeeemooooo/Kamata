#pragma once
// 0x203A80 over the records: how a car lies on the road under it (road_alignment.h has the arithmetic and the roles), then the height of the
// road under it. The road's angle is the course's (the node table), so the stage takes it as a callable; the height is 0x20AD40's.
#include <cstdint>

#include "sim/car_record.h"
#include "sim/road_alignment.h"

namespace kamata::sim {

// `roadAngleAt(node)` is the angle of the road at a node (`float(std::int32_t)`). `heightUnder()` is 0x20AD40 on the car's position and node: it
// reads them from the car and *writes the search record at the start of the work record* (the arena: simstate.md 7.3.1 d, ARCHITECTURE.md
// debt), so it is a callee that works on the car and the work record of its caller, not a look-up; it returns the height of the road under the
// car. Read: the car's node, position, angle about y (`angles.y`), velocity, `localVelocityInCar` (x and z: the heading) and `toCar`; written: the
// heading and the travel of the velocity, the two flags and, last, the height.
template <class Table, class RoadAngleAt, class HeightUnder>
void stepRoadAlignment(Car& car, const RoadAlignmentConstants& constants, Table table, RoadAngleAt&& roadAngleAt, HeightUnder&& heightUnder) {
  const RoadAlignment out = roadAlignment({.directionFirst = car.localVelocityInCar.x,
                                           .directionSecond = car.localVelocityInCar.z,
                                           .velocity = car.velocity,
                                           .toFrame = car.toCar,
                                           .roadAngle = roadAngleAt(static_cast<std::int32_t>(car.node)),
                                           .carAngle = car.angles.y,
                                           .constants = constants},
                                          table);
  car.localVelocityAngle = out.heading;
  car.travelAngle = out.travel;
  car.movingAlong = out.movingAlong ? std::uint16_t{1} : std::uint16_t{0};
  car.facingAlong = out.facingAlong ? 1u : 0u;
  car.groundHeight = heightUnder();
}

}  // namespace kamata::sim
