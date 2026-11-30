#include "sim/car_draw_frames.h"

#include <array>
#include <cstddef>
#include <string>

#include "sim/car_build.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

namespace {
constexpr std::size_t kAtanTableSize = 16384;   // the game's arctangent table `0x207570`'s aim and the shadow's frame read
}

CarDrawFrames carDrawFrames(const SimState& state, const SimData& data, std::uint64_t previousSerial) {
  if (data.atanTable.size() != kAtanTableSize) throw SimFault("car draw frames: the arctangent table has " + std::to_string(data.atanTable.size()) + " entries, not " + std::to_string(kAtanTableSize));
  const auto atan = [&data](std::int32_t index) { return data.atanTable[static_cast<std::size_t>(index)]; };   // the aim clamps its index to the table
  CarDrawFrames frames;
  frames.serial = previousSerial + 1;
  for (std::size_t i = 0; i < frames.cars.size(); ++i) {
    const Car& car = state.cars[i];
    const CarBody& body = data.carBodies[i];
    std::array<float, kWheelCount> rideValues{};
    for (std::size_t w = 0; w < rideValues.size(); ++w) rideValues[w] = car.wheels[w].rideValue;
    CarDrawFrame& frame = frames.cars[i];
    frame = carDrawFrame(car.angles, car.bodyPosition, buildCarGeometry(data.carModels[i], kGameCarBuildConstants, static_cast<std::int32_t>(i)), rideValues);
    for (std::size_t w = 0; w < frame.aims.size(); ++w) {
      frame.aims[w] = wheelAim(data.constants.wheelAim, data.constants.orientation, body.carClass, w, car.wheels[w].steeringAngleWrapped, atan);
    }
    frame.shadow = shadowFrame(car.wheels, body.wheels, body.carClass, car.groundHeight, data.constants.shadowFrame, data.constants.positionScale, atan);
    frame.player = body.player;
  }
  return frames;
}

}  // namespace kamata::sim
