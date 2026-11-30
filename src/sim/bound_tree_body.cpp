// The car's body step and what it calls, the wheels on the ground, and the contact with the course's edge (docs/behaviour/simstate.md 8.9, 9.6).
#include <cstddef>
#include <optional>

#include "sim/attitude_stage.h"
#include "sim/body_stage.h"
#include "sim/boundary_stage.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/ground_stage.h"
#include "sim/orientation_stage.h"
#include "sim/road_record.h"
#include "sim/segment_frame_stage.h"
#include "sim/segment_stage.h"
#include "sim/spin_stage.h"
#include "sim/steering_tuning_stage.h"
#include "sim/wheel_stage.h"

namespace kamata::sim {

using bound::fail;

void BoundTree::carBody(std::uint32_t car) {
  bound::BodyCallees callees{*this, car};
  stepCarBody(carAt(car), data_.constants.bodyStep, world(), table(), callees);
}

void BoundTree::orientationStep(std::uint32_t car, const core::Vec4& change) { stepOrientation(carAt(car), change, data_.constants.orientation, table()); }

void BoundTree::wheelsOnGround(std::uint32_t car) {
  stepWheelsOnGround(
      carAt(car), bodyAt(car), data_.constants.wheelsGround, world(), table(), [this, car](std::size_t wheel) { wheelPoint(car, wheel); },
      [this, car](std::size_t wheel) { wheelTravel(car, wheel); });
}

void BoundTree::attitude(std::uint32_t car) { stepCarAttitude(carAt(car), table()); }

void BoundTree::segmentChange(std::uint32_t car) {
  Car& c = carAt(car);
  const SegmentChangeWorld world{course_.count(), state_.race.reverse != 0, course_.ring()};
  SearchRecord search{};  // the search names its point and segment before it looks (behaviour/scratch-census.md: nothing of an earlier search is read)
  const bool done = stepCarSegment(c, search, world, [this](std::int32_t node) { return course_.lengthWord(node); }, [&] { return segmentSearch(search); });
  if (!done) fail("segmentChange", "no segment found, or the one found is not on the ring from the previous one");
}

void BoundTree::wheelAngles(std::uint32_t car) {
  Car& c = carAt(car);
  stepWheelAngles(
      c, bodyAt(car), specAt(bodyAt(car).spec).steeringMode, data_.constants.timeStep, data_.constants.wheelSpin, data_.constants.steeringAngle,
      [this](std::uint32_t carClass) { return bound::entry(data_.constants.classUnits, carClass, "wheelAngles", "a class outside the table"); });
}

void BoundTree::steeringTuning(std::uint32_t car) {
  Car& c = carAt(car);
  const std::uint32_t handling = bodyAt(car).handling;
  if (!isSpecRef(handling)) fail("steeringTuning", "the car's handling names no specification");
  stepCarSteeringTuning(c, handlingOf(data_, handling), data_.constants.timeStep);
}

void BoundTree::wheelPoint(std::uint32_t car, std::size_t wheel) {
  if (wheel >= kWheelCount) fail("wheelPoint", "a wheel the car does not have");
  placeWheelOnCourse(carAt(car), bodyAt(car), wheel, table(), [this](const CourseQuery& query) {
    // 0x20AD90 on the search and road records the query makes (the original's are at +0x280 of its work record).
    RoadRecord road{};
    SearchRecord search{};
    search.point = query.position;
    road.direction = query.direction;
    search.segment = static_cast<std::int32_t>(query.segment);
    const float height = courseLookUp(road, search);
    return CourseHit{height, road.surfaceNormal, road.surface};
  });
}

void BoundTree::wheelTravel(std::uint32_t car, std::size_t wheel) {
  if (wheel >= kWheelCount) fail("wheelTravel", "a wheel the car does not have");
  Car& c = carAt(car);
  stepWheelTravel(c.wheels[wheel], bodyAt(car).wheels[wheel], c.wheelCounts, c.carMatrix, data_.constants.timeStep);
}

void BoundTree::edgeContact(std::uint32_t car) {
  Car& c = carAt(car);
  SegmentFrameRecord frame{};
  SearchRecord search{};
  const FrameWorld world{course_.count(), data_.constants.frameQuadScale};
  const bool done = stepBoundaryContact(c, bodyAt(car), frame, data_.constants.edgeDamping, table(), [&] {
    return stepSegmentFrame(frame, search, world, course_, [&] { return segmentSearch(search); }, table());
  });
  if (!done) fail("edgeContact", "the point is in no segment");
}

}  // namespace kamata::sim
