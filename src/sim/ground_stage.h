#pragma once
// The wheels meeting the ground, over the records: a wheel placed on the course (0x208308) and the four wheels of a car (0x2086A0). The
// arithmetic is in wheel_placement.h and car_ground.h; what they call (the course look-up of 0x20AD90, the placing of a wheel, the spring code
// of 0x2084D0) is a parameter named after the original's function, so that `sim::step` passes the ported stage and a test passes an adapter
// that runs the original's (behaviour/simstate.md 7.3).
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/car_ground.h"
#include "sim/constants/body.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/wheel_placement.h"
#include "sim/world.h"

namespace kamata::sim {

// What 0x208308 asks of the course look-up (the original puts it in the search record of its work record, at +0x280): the point to look the segment up
// for, the car's up direction and the car's segment.
struct CourseQuery {
  core::Vec4 position, direction;
  std::uint32_t segment;
};

// What the look-up gives back: the height (the wheel's travel limit), the course's position (its surface normal) and the contact.
struct CourseHit {
  float height;
  core::Vec4 position;
  std::uint32_t contact;
};

// 0x208308: wheel `index` of `car` is placed on the course. `courseLookUp(query)` is 0x20AD90 on the query: it returns the height (the wheel's travel limit),
// the course's position and the contact. That position seen in the car's frame gives the wheel's slope, its bearing and incline, and its two frames.
template <class Table, class CourseLookUp>
void placeWheelOnCourse(Car& car, const CarBody& body, std::size_t index, Table table, CourseLookUp&& courseLookUp) {
  const CourseQuery query{wheelLookupPoint(car.carMatrix, body.wheels[index].mount, body.wheels[index].lift), car.upCopy, car.node};
  const CourseHit hit = courseLookUp(query);
  Wheel& wheel = car.wheels[index];
  wheel.suspension.travelLimit = hit.height;
  wheel.contact = static_cast<std::int32_t>(hit.contact);
  wheel.point = hit.position;
  const WheelOnCourse onCourse = wheelOnCourse(car.frameRotation, hit.position, table);
  wheel.bearing = onCourse.slope.angles.bearing;
  wheel.incline = onCourse.slope.angles.incline;
  wheel.frameTo = onCourse.frames.to;
  wheel.frameFrom = onCourse.frames.from;
}

// 0x2086A0: the wheels of `car` meet the ground. The car's two counts are cleared and each wheel is placed (`placeWheel(index)` is 0x208308);
// above a speed the wheels in contact are roughened from the car's random stream; each wheel gets its push, runs the spring code
// (`wheelTravel(index)` is 0x2084D0) and keeps its ride value; the ground's frame is made from the four mounts.
template <class Table, class PlaceWheel, class WheelTravel>
void stepWheelsOnGround(Car& car, const CarBody& body, const WheelsGroundConstants& setup, const World& world, Table table, PlaceWheel&& placeWheel, WheelTravel&& wheelTravel) {
  car.wheelCounts.floorHits = 0;
  car.wheelCounts.wheelsDown = 0;
  for (std::size_t index = 0; index < car.wheels.size(); ++index) placeWheel(index);
  if (wheelsRoughen(car.speed, setup.roughenSpeed)) {
    RandomStream random{car.randomState, world.carDrawDivisor};
    for (Wheel& wheel : car.wheels) {
      const RoughWheel rough = roughenWheel({.touching = wheel.atLimit != 0,
                                             .kind = wheel.contact,
                                             .surface = static_cast<std::int32_t>(world.surfaceWord),
                                             .height = wheel.suspension.travelLimit,
                                             .random = random,
                                             .roughness = setup.roughness});
      random = rough.random;
      if (rough.lowered) wheel.suspension.travelLimit = rough.height;
    }
    car.randomState = random.state;
  }
  for (std::size_t index = 0; index < car.wheels.size(); ++index) {
    const core::Vec4& mount = body.wheels[index].mount;
    const WheelPush push = wheelPush(car.localVelocity.y, car.angularRate.x, mount.z, car.angularRate.z, mount.x, world.timeStep);
    car.wheels[index].suspension.raiseValue = push.scaled;
    wheelTravel(index);
    car.wheels[index].rideValue = wheelRideValue(body.wheels[index].mount.y, car.wheels[index].suspension.travel, body.rideBias, body.rideScale);
  }
  std::array<core::Vec4, kWheelCount> mounts{};
  std::array<float, kWheelCount> heights{};
  for (std::size_t index = 0; index < car.wheels.size(); ++index) {
    mounts[index] = body.wheels[index].mount;
    heights[index] = car.wheels[index].suspension.travelLimit;
  }
  const GroundFrame ground = groundFrame(mounts, heights, car.angles.z, car.angles.x, table);
  car.groundNormal = ground.normal;
  car.groundNormalInCar = ground.carNormal;
  car.groundCleared = 0;
  car.groundClearedToo = 0;
  car.groundBearing = ground.slope.angles.bearing;
  car.groundIncline = ground.slope.angles.incline;
}

}  // namespace kamata::sim
