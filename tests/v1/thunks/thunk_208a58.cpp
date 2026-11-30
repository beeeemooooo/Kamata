#include "sim/wheel_stage.h"
#include "thunk.h"
#include "wheel_body_map.h"
#include "wheel_map.h"

namespace kamata::v1 {

// sim::stepSpringDamper on the wheel record in a1 (a0 is not used).
void thunk_208a58(Call& call) {
  const std::uint32_t record = call.argument(1);
  const sim::Wheel before = readWheel(call, record);
  const sim::WheelBody body = readWheelBody(call, record);
  sim::Wheel wheel = before;
  sim::stepSpringDamper(wheel, body);
  writeChanges(call, record, before, wheel, kWheelMap);
}

}  // namespace kamata::v1
