#include "globals_fields.h"
#include "sim/wheel_stage.h"
#include "thunk.h"
#include "wheel_body_map.h"
#include "wheel_map.h"

namespace kamata::v1 {

// sim::stepWheelTravel on the wheel record in a1 of the car in a0 (the field maps: wheel_map.h for its state, wheel_body_map.h for its constants, which it reads).
void thunk_2084d0(Call& call) {
  const std::uint32_t car = call.argument(0), record = call.argument(1);
  if (rangesOverlap(record, wheel::kWheelStride, car + wheel::kCarFloorHits, sizeof(sim::CarWheelCounts))) {
    call.trap("the wheel record and the car's counts overlap: the stage would see two copies of the same bytes");
    return;
  }
  const sim::Wheel before = readWheel(call, record);
  const sim::CarWheelCounts countsBefore = readCarWheelCounts(call, car);
  const sim::WheelBody body = readWheelBody(call, record);
  sim::Wheel wheel = before;
  sim::CarWheelCounts counts = countsBefore;
  sim::stepWheelTravel(wheel, body, counts, call.readMat4(car + wheel::kCarMatrix), globals::timeStep(call));
  writeChanges(call, record, before, wheel, kWheelMap);
  writeChanges(call, car, countsBefore, counts, kCarWheelCountsMap);
}

}  // namespace kamata::v1
