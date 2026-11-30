#include "world_reader.h"
#include <cstddef>
#include <optional>

#include "atan_table_record.h"
#include "body_forces_globals.h"
#include "car_io.h"

namespace kamata::v1 {

namespace {

// Static and world words.
constexpr std::uint32_t kPadRecords = 0x1E36810, kPadStride = 0x90, kPadFirst = 0x5E, kPadOthers = 0x17E;
constexpr std::uint32_t kFirstListCar0 = world::kCourse + 0x38, kFirstListCar1 = world::kCourse + 0x3C;

// The race's other cars as the forces read them (the view of sim/forces_stage.h): in guest memory, by their addresses.
class OtherCars {
 public:
  explicit OtherCars(Call& call) : call_(call) {}

  std::optional<sim::OtherCar> carAhead(std::uint32_t car) {
    if (car == 0) return std::nullopt;  // the guest's null: the end of the list of cars ahead
    constexpr std::uint32_t kPosition = KAMATA_GAME_OFFSET(kCarMap, sim::Car, carPosition);
    constexpr std::uint32_t kSpeed = KAMATA_GAME_OFFSET(kCarMap, sim::Car, speed);
    constexpr std::uint32_t kHeading = KAMATA_GAME_OFFSET(kCarMap, sim::Car, heading);
    return sim::OtherCar{call_.readVec4(car + kPosition), call_.readFloat(car + kSpeed), call_.readFloat(car + kHeading)};
  }
  // The word at +0x1F4 of the two cars the course lists first (`trackKey` in the table: the car's key).
  std::uint32_t playerKey(int index) {
    constexpr std::uint32_t kKey = KAMATA_GAME_OFFSET(kCarMap, sim::Car, trackKey);
    return call_.readU32(call_.readU32(index == 0 ? kFirstListCar0 : kFirstListCar1) + kKey);
  }

 private:
  Call& call_;
};

}  // namespace

// sim::stepBodyForces on the car in a0 (the field map: car_map.h); with a1 not zero the car's pull is left
// out. The pad byte a landing sets is written after the car is stored (the pad records are disjoint from both records). Globals:
// body_forces_globals.h. The original also leaves the pieces of the first sums, the vectors it gathers the acceleration in, and its work words
// +0x10, +0x20 and +0x30 on the way to their last values; only the last are written here (each is written over unconditionally later, and
// nothing reads them in between).
void thunk_202708(Call& call) {
  CarInFlight f(call, call.argument(0));
  OtherCars others(call);
  const std::optional<sim::PadRequest> pad = sim::stepBodyForces(
      f.car(), f.body(), call.argument(1) != 0, globals::bodyForcesConstants(call), globals::gameWorld(call), atanTable(call),
      [&](std::int32_t index) { return call.readFloat(globals::kKindTable + 4 * static_cast<std::uint32_t>(index)); }, others);
  f.flush();
  if (pad) call.writeU8(kPadRecords + kPadStride * pad->player + (pad->first ? kPadFirst : kPadOthers), pad->value);
}

}  // namespace kamata::v1
