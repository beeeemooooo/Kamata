#include "spark_slots.h"
#include "spark_map.h"

namespace kamata::v1 {

// The first of the eight spark slots that is not in use (findFreeSparkSlot over the slots, read as it looks at them: spark_map.h); -1 when
// all are.
void thunk_2a2ca0(Call& call) {
  SparkSlots slots(call);
  const std::optional<std::int32_t> slot = findFreeSparkSlot(slots);
  call.setResult(slot ? *slot : -1);
}

}  // namespace kamata::v1
