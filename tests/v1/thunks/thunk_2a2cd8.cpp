#include "library_record.h"
#include "spark_slots.h"
#include "spark_map.h"

namespace kamata::v1 {

// A burst of sparks: a0 = the origin, a1 = the direction (vectors). burstIntoFreeSparkSlot takes the first free slot (none: nothing happens
// and v0 is 0x18D0; otherwise v0 is 0), normalises the direction (stored back into the caller's vector) and launches the sparks into the slot
// (the field map: spark_map.h). The two vectors may be the same one, as in the original, which reads the origin after normalising.
void thunk_2a2cd8(Call& call) {
  const std::uint32_t originAt = call.argument(0), directionAt = call.argument(1);
  const bool sameVector = originAt == directionAt;
  constexpr std::uint32_t kVectorBytes = 16;
  if (sparkVectorAliases(call, originAt) || sparkVectorAliases(call, directionAt) || sparkLibraryStateInTable(call) ||
      (!sameVector && rangesOverlap(originAt, kVectorBytes, directionAt, kVectorBytes))) {
    call.trap("a spark burst vector lies on the slot table, the random state or the other vector");
    return;
  }
  core::Vec4 direction = call.readVec4(directionAt);
  core::Vec4 origin = sameVector ? direction : call.readVec4(originAt);
  SparkSlots slots(call);
  core::LibraryRandomStream random = library_record::readRandom(call);
  const std::optional<std::int32_t> slot =
      burstIntoFreeSparkSlot(slots, sameVector ? direction : origin, direction, readSparkConstants(call), random);
  if (!slot) {
    call.setResult(static_cast<std::int32_t>(spark::kSlotStride));
    return;
  }
  call.writeVec4(directionAt, direction);
  library_record::writeRandom(call, random);
  slots.flush();
  call.setResult(0);
}

}  // namespace kamata::v1
