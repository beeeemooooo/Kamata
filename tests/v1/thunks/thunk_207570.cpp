#include "step_globals.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "orientation_call.h"
#include "sim/orientation_stage.h"

namespace kamata::v1 {

// sim::stepOrientation (sim/orientation_stage.h) for the car whose angles are at a0 (and written back to a1, the same address) with the change
// at a2, the work record's (the field map: car_map.h; orientation_call.h). The only caller in the update tree, 0x203560, passes
// exactly that; any other address would be a different record, and two callers outside the tree (0x201540, which calls it twice, once with a1
// different from a0, and 0x201028 for the aim) are not ported. Globals: gp - 0x7C18 and gp - 0x7C14 the two limits. The symbol also holds a
// loop at 0x207890 (the wheels' ride values without the car's bias, then a jump into 0x2DC640): nothing calls it and the generated function has
// no entry there, so it is not ported (docs/behaviour/fields-car.md). The aim of 0x207438 is in the kernel (orientation_step.h).
void thunk_207570(Call& call) {
  if (call.argument(1) != call.argument(0)) {
    call.trap("0x207570: a1 is not a0, but the stage writes the angles in place");
    return;
  }
  if (call.argument(2) != globals::scratchAddress(call) + kChangeInWork) {
    call.trap("0x207570: a2 is not the work record's change");
    return;
  }
  CarInFlight f(call, call.argument(0) - kAnglesInCar);
  sim::stepOrientation(f.car(), call.readVec4(call.argument(2)), globals::orientationLimits(call), atanTable(call));
  f.flush();
}

}  // namespace kamata::v1
