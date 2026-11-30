#include "library_record.h"
#include "spark_slots.h"
#include "spark_map.h"

namespace kamata::v1 {

// One spark: a0 = slot, a1 = index, a2 = origin, a3 = direction (vectors). launchIntoSlot writes the spark into the slot's records, counts
// it in the slot and moves the library's random state on. The new count is returned in v0 (not masked to a byte, as the original's).
void thunk_2a3920(Call& call) {
  const std::uint32_t slot = call.argument(0), index = call.argument(1), originAt = call.argument(2), directionAt = call.argument(3);
  if (slot >= static_cast<std::uint32_t>(kSparkSlotCount) || index >= static_cast<std::uint32_t>(kSparkSlotRoom)) {
    call.trap("a spark is launched outside the slot table");  // the game's callers keep both below the table's size
    return;
  }
  if (sparkVectorAliases(call, originAt) || sparkVectorAliases(call, directionAt) || sparkLibraryStateInTable(call)) {
    call.trap("a spark vector lies on the slot table or the random state");
    return;
  }
  const core::Vec4 origin = call.readVec4(originAt);
  const core::Vec4 direction = call.readVec4(directionAt);
  SparkSlots slots(call);
  core::LibraryRandomStream random = library_record::readRandom(call);
  const std::uint32_t count = launchIntoSlot(slots(static_cast<std::int32_t>(slot)), index, origin, direction, readSparkConstants(call), random);
  library_record::writeRandom(call, random);
  slots.flush();
  call.setResult(static_cast<std::int32_t>(count));
}

}  // namespace kamata::v1
