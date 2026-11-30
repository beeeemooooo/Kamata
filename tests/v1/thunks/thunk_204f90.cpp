#include "car_io.h"
#include "course_globals.h"
#include "world_reader.h"
#include "sim/approach_stage.h"

namespace kamata::v1 {

namespace {

// A listed car as the stage reads it, from its block in guest memory (the other cars are not in flight): the position now and last tick, the flag
// word at +0x1B0, the lateral position at +0x1CC and the extents at +0x58 and +0x78 (the z lanes of its first and third footprint points).
sim::ListedCarView readListedCar(Call& call, std::uint32_t car) {
  constexpr std::uint32_t kPosition = KAMATA_GAME_OFFSET(kCarMap, sim::Car, carPosition);
  constexpr std::uint32_t kLastPosition = KAMATA_GAME_OFFSET(kCarMap, sim::Car, positionBefore);
  constexpr std::uint32_t kFlag = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, playerFlag);
  constexpr std::uint32_t kLateral = KAMATA_GAME_OFFSET(kCarMap, sim::Car, lateral);
  constexpr std::uint32_t kForward = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, footprint[0]) + offsetof(core::Vec4, z);
  constexpr std::uint32_t kBackward = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, footprint[2]) + offsetof(core::Vec4, z);
  return {{call.readFloat(car + kForward), call.readFloat(car + kBackward)},
          call.readVec4(car + kPosition),
          call.readVec4(car + kLastPosition),
          call.readU32(car + kFlag) != 0,
          call.readFloat(car + kLateral)};
}

}  // namespace

// sim::stepCarApproach on the car in a0 (the field map: car_map.h): the list of up to seven cars beside it at +0xD98 (null ends it), their weights
// at +0xDB4, the lead at +0xE58 and the two soonest values and their count at +0xE5C, +0xE60 and +0xE64 written. The globals are course_globals.h's.
// Returns 1 when the list was not empty, else 0.
void thunk_204f90(Call& call) {
  CarInFlight car(call, call.argument(0));
  const sim::ApproachOutcome outcome =
      sim::stepCarApproach(car.car(), car.body(), globals::approachConstants(call), globals::gameWorld(call), [&](std::uint32_t listed) { return readListedCar(call, listed); });
  if (outcome == sim::ApproachOutcome::Trapped) {
    call.trap("approach: more than two soonest values are kept (the sort of the original would read past them)");
    return;
  }
  car.flush();
  call.setResult(outcome == sim::ApproachOutcome::HadCars ? 1 : 0);
}

}  // namespace kamata::v1
