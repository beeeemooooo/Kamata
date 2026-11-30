#include "sim/wheel_stage.h"
#include "thunk.h"
#include "wheel_body_map.h"
#include "wheel_map.h"

namespace kamata::v1 {

// sim::stepCarSpringDampers on the four wheels of the car in a0.
void thunk_208ac8(Call& call) {
  const std::uint32_t car = call.argument(0);
  sim::Wheels before{};
  sim::WheelBodies bodies{};
  for (int i = 0; i < sim::kWheelCount; ++i) {
    before[static_cast<std::size_t>(i)] = readWheel(call, wheelRecordOf(car, i));
    bodies[static_cast<std::size_t>(i)] = readWheelBody(call, wheelRecordOf(car, i));
  }
  sim::Wheels wheels = before;
  sim::stepCarSpringDampers(wheels, bodies);
  for (int i = 0; i < sim::kWheelCount; ++i)
    writeChanges(call, wheelRecordOf(car, i), before[static_cast<std::size_t>(i)], wheels[static_cast<std::size_t>(i)], kWheelMap);
}

}  // namespace kamata::v1
