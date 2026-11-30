#include "car_map.h"
#include "lazy_records.h"
#include "race_map.h"
#include "record_io.h"
#include "sim/race_setup.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1 {

// The clutch of every car of the race is fully engaged (sim::engageAllClutches over the hub's list of cars). The cars are read through their map when the
// stage asks for them (the hub's refs are guest pointers in V1) and the changed fields are stored at the end.
void thunk_2042f0(Call& call) {
  const sim::Race race = readRecord<sim::Race>(call, world::kCourse, kRaceMap);
  AliasGuard guard(call);
  LazyRecords<sim::Car, kCarMap> cars(call, guard);
  if (!sim::engageAllClutches(race, [&cars](std::uint32_t address) -> sim::Car& { return cars.at(address); }))
    call.trap("the hub's count of cars is beyond its list");
  cars.flush();
}

}  // namespace kamata::v1
