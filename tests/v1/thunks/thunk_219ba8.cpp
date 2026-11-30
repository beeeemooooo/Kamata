#include "car_body_map.h"
#include "car_build_record.h"
#include "race_map.h"
#include "sim/car_body.h"
#include "sim/car_physics.h"
#include "sim/race_mode_rules.h"
#include "spec_layout.h"

namespace kamata::v1 {

// A computer-driven car keeps its specification (sim::keepAiSpec: the body's launch tuning ref and, in the races of mode 1 and 5, its line-up limits) and
// the float of it (the state's `launchRemaining`): a0 the car, a1 the index. The specification table and the line-up table are the hub's pointers
// (spec_layout.h); both are SimData in Kamata.
void thunk_219ba8(Call& call) {
  using namespace spec_layout;
  const std::uint32_t car = call.argument(0);
  const auto index = static_cast<std::int32_t>(call.argument(1));
  const sim::Race race = readRecord<sim::Race>(call, world::kCourse, kRaceMap);
  const sim::Car carBefore = readRecord<sim::Car>(call, car, kCarMap);
  sim::Car carAfter = carBefore;
  const sim::CarBody bodyBefore = readRecord<sim::CarBody>(call, car, kCarBodyMap);
  sim::CarBody bodyAfter = bodyBefore;
  const std::uint32_t ref = call.readU32(kClassTablePointer) + static_cast<std::uint32_t>(index) * kRecordStride + kDataOffset;
  sim::keepAiSpec(bodyAfter, ref, sim::raceModeOf(race), [&call, index] {
    const std::uint32_t entry = call.readU32(kLineUpTablePointer) + static_cast<std::uint32_t>(index) * kLineUpEntryBytes;
    return sim::LineUpLimits{call.readS32(entry), call.readS32(entry + 4)};
  });
  sim::startLaunch(carAfter, readRecord<sim::CarSpec>(call, ref, kCarSpecMap));
  writeChanges(call, car, carBefore, carAfter, kCarMap);
  writeChanges(call, car, bodyBefore, bodyAfter, kCarBodyMap);
}

}  // namespace kamata::v1
