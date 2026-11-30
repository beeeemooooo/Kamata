#pragma once
// The field map of the spark table (docs/behaviour/fields-spark.md, simstate.md 4 and 7): where each member of SparkSlot sits in the game's
// slot, built on the offsets of spark_fields.h. Every field is presentation, so Output. The slots are read lazily, a call at a time, by
// SparkSlots, which is what the stages take as `slotAt`. The game's constants are a few floats of the data section, read here until the race
// globals become a record kind (simstate.md 7.6).
#include <array>

#include "field_map.h"
#include "lazy_records.h"
#include "library_record.h"
#include "record_io.h"
#include "spark_slots.h"
#include "spark_fields.h"

namespace kamata::v1 {

inline constexpr auto kSparkSlotMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(SparkSlot, inUse, spark::kInUse, Output),
    KAMATA_FIELD(SparkSlot, clearedOne, spark::kClearedOne, Output),
    KAMATA_FIELD(SparkSlot, launched, spark::kLaunched, Output),
    KAMATA_FIELD(SparkSlot, clearedThree, spark::kClearedThree, Output),
    KAMATA_FIELD(SparkSlot, life, spark::kLife, Output),
    KAMATA_FIELD(SparkSlot, pathFar, spark::kPathFar, Output),
    KAMATA_FIELD(SparkSlot, pathNear, spark::kPathNear, Output),
    KAMATA_FIELD(SparkSlot, position, spark::kPosition, Output),
    KAMATA_FIELD(SparkSlot, velocity, spark::kVelocity, Output),
    KAMATA_FIELD(SparkSlot, launchedFlag, spark::kLaunchedFlag, Output),
});
static_assert(validMap<spark::kSlotStride>(kSparkSlotMap, sizeof(SparkSlot), alignof(SparkSlot)));

// The slots of the table as a stage reaches them: slot n is read from guest memory the first time it is asked for, and `flush` stores the
// fields of the slots that were read and changed. A call looks at few slots (the first free one), and a slot is 6 KiB.
class SparkSlots {
 public:
  explicit SparkSlots(Call& call) : guard_(call), slots_(call, guard_) {}

  SparkSlot& operator()(std::int32_t slot) { return slots_.at(spark::slotAddress(static_cast<std::uint32_t>(slot))); }
  void flush() { slots_.flush(); }

 private:
  AliasGuard guard_;
  LazyRecords<SparkSlot, kSparkSlotMap> slots_;
};

inline view::SparkConstants readSparkConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  return {call.readFloat(gp - spark::kSidewaysDivisorFromGp), call.readFloat(gp - spark::kVerticalDivisorFromGp),
          call.readFloat(gp - spark::kVerticalOffsetFromGp)};
}

// Whether a vector of the caller's lies on the spark table or on the C library's random state word: the stages see those bytes as separate
// copies, and the game never passes such a vector (simstate.md 7.5).
inline bool sparkVectorAliases(Call& call, std::uint32_t vectorAt) {
  constexpr std::uint32_t kVectorBytes = 16;
  return rangesOverlap(vectorAt, kVectorBytes, spark::kTable, spark::kTableBytes) ||
         rangesOverlap(vectorAt, kVectorBytes, library_record::stateAddress(call), sizeof(std::uint32_t));
}

// Whether the C library's random state word lies on the spark table.
inline bool sparkLibraryStateInTable(Call& call) {
  return rangesOverlap(library_record::stateAddress(call), sizeof(std::uint32_t), spark::kTable, spark::kTableBytes);
}

}  // namespace kamata::v1
