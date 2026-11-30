#include "atan_table_record.h"
#include "sim/attitude.h"

namespace kamata::v1 {

// aimAngles for the two directions at a0 and a1 (both normalised in place) and the angles written at a2: (pitch, yaw, roll, 1). The original also leaves
// the turn matrix at +0x130 .. +0x160 of its work record and the second direction through it at +0xE0, which nothing reads and the port does not keep
// (behaviour/scratch-census.md); the V0 case leaves those words out of the comparison.
void thunk_207438(Call& call) {
  const sim::AimAngles out = sim::aimAngles(call.readVec4(call.argument(0)), call.readVec4(call.argument(1)), atanTable(call));
  call.writeVec4(call.argument(0), out.first);
  call.writeVec4(call.argument(1), out.second);
  call.writeVec4(call.argument(2), {out.pitch, out.yaw, out.roll, 1.0f});  // the original writes this last; a0, a1 and a2 do not overlap
}

}  // namespace kamata::v1
