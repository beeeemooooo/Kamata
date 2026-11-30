#pragma once
// What the files that define `BoundTree` share (bound_tree*.cpp): not a public header. The refusal of a function, the checked read of a table, the views the
// stages ask for over the state and the course, and the callee adapters of the stages whose callees take no car.
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>

#include "sim/aim_stage.h"
#include "sim/car_particles.h"
#include "sim/cars_by_ref.h"
#include "sim/course_data.h"
#include "sim/forces_stage.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "sim/bound_tree.h"

namespace kamata::sim::bound {

[[noreturn]] inline void fail(const char* function, const char* what) { throw SimFault(std::string(function) + ": " + what); }

// An entry of a table of `SimData` (or of `SimState`): an index outside it is a refusal, not a read of whatever follows.
template <class Table>
[[nodiscard]] const typename Table::value_type& entry(const Table& table, std::size_t index, const char* function, const char* what) {
  if (index >= std::size(table)) fail(function, what);
  return table[index];
}

// The car a ref names.
[[nodiscard]] inline Car& poolCar(SimState& state, std::uint32_t ref) {
  if (ref == 0 || ref > state.cars.size()) fail("a ref", "names no car of the pool");
  return state.cars[poolIndexOfRef(ref)];
}
[[nodiscard]] inline const Car& poolCar(const SimState& state, std::uint32_t ref) {
  if (ref == 0 || ref > state.cars.size()) fail("a ref", "names no car of the pool");
  return state.cars[poolIndexOfRef(ref)];
}

// The body of the car a ref names: the same slot of the data as of the pool (`SimData::carBodies`).
[[nodiscard]] inline const CarBody& poolBody(const SimData& data, std::uint32_t ref) {
  if (ref == 0 || ref > data.carBodies.size()) fail("a ref", "names no body of the pool");
  return data.carBodies[poolIndexOfRef(ref)];
}

// What the aim asks of the course (aim_stage.h), over the course's views.
class AimCourseView {
 public:
  explicit AimCourseView(const CourseView& course) : course_(course) {}
  core::Vec4 point(std::int32_t node) const {
    core::Vec4 start = course_.start(node);
    start.w = 0.0f;
    return start;
  }
  SegmentRecord segment(std::int32_t node) const { return course_.segmentRecord(node); }
  LaneShift laneShift(std::int32_t node) const { return course_.laneShift(node); }
  NodeRoom laneRoom(std::int32_t node) const { return course_.laneRoom(node); }

 private:
  const CourseView& course_;
};

// The race's other cars as the forces read them (forces_stage.h): by ref, and the key of one of the two players' cars.
class RaceCars {
 public:
  explicit RaceCars(const SimState& state) : state_(state) {}
  std::optional<OtherCar> carAhead(std::uint32_t ref) const {
    if (ref == 0) return std::nullopt;  // the end of the list of cars ahead
    const Car& car = poolCar(state_, ref);
    return OtherCar{car.carPosition, car.speed, car.heading};
  }
  std::uint32_t playerKey(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= std::size(state_.race.playerList)) fail("bodyForces", "asks for a player the race does not list");
    return poolCar(state_, state_.race.playerList[static_cast<std::size_t>(index)]).trackKey;
  }

 private:
  const SimState& state_;
};

// The callees of the lane planning (lane_plan_stage.h) take no car: they are the planners of the one the stage works on.
struct LanePlanners {
  BoundTree& tree;
  std::uint32_t car;
  void avoidance() { tree.avoidance(car); }
  void approachingCars() { tree.approachingCars(car); }
  std::optional<float> gapPlanner() { return tree.gapPlanner(car); }
  void setUpPulse(std::int32_t kind) { tree.setUpPulse(car, kind); }
  void chase() { tree.chase(car); }
  void catchUp() { tree.catchUp(car); }
  void pulseTarget() { tree.pulseTarget(car); }
};

// The callees of the car's body step (body_stage.h) take no car either (the change of angle the first one needs is the stage's argument).
struct BodyCallees {
  BoundTree& tree;
  std::uint32_t car;
  void orientationStep(const core::Vec4& change) { tree.orientationStep(car, change); }
  void wheelsOnGround() { tree.wheelsOnGround(car); }
  void attitude() { tree.attitude(car); }
  void segmentChange() { tree.segmentChange(car); }
  void wheelAngles() { tree.wheelAngles(car); }
  void steeringTuning() { tree.steeringTuning(car); }
};

// A stage that ends in a particle: it gets the car's particle sink and the state's first random stream, which goes back to the state afterwards.
template <class Stage>
void withFirstRandom(SimState& state, const SimData& data, std::uint32_t ref, Car& car, Stage&& stage) {
  CarParticles particles(car, poolBody(data, ref), ref, state.words.frameWord, data.constants.particles, state.particles);
  RandomStream random{state.words.randomFirst, data.constants.streamDrawDivisor};
  stage(particles, random);
  state.words.randomFirst = random.state;
}

}  // namespace kamata::sim::bound
