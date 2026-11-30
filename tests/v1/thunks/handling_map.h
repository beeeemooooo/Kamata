#pragma once
// The field map of the handling data (sim/handling_record.h) in the original's block, which the car points at by its `handling` word. The block is
// 0x1C bytes with its first word unmapped (no function of the tree reads it); every member is Data (read by the tree, written by nothing in it).
// The table is docs/behaviour/fields-handling.md.
#include <array>

#include "car_body_map.h"
#include "car_map.h"
#include "field_map.h"
#include "handling_fields.h"
#include "record_io.h"
#include "sim/car_record.h"
#include "sim/handling_record.h"

namespace kamata::v1 {

inline constexpr auto kHandlingMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::Handling, speedCap, handling::kSpeedCap, Data),
    KAMATA_FIELD(sim::Handling, base, handling::kBase, Data),
    KAMATA_FIELD(sim::Handling, response, handling::kResponse, Data),
    KAMATA_FIELD(sim::Handling, timeConstant, handling::kTimeConstant, Data),
    KAMATA_FIELD(sim::Handling, limitFactor, handling::kLimitFactor, Data),
    KAMATA_FIELD(sim::Handling, lateralGain, handling::kLateralGain, Data),
});
static_assert(validMap<handling::kBlockBytes>(kHandlingMap, sizeof(sim::Handling), alignof(sim::Handling)));

// The handling data the car points at, read once (never stored back); a block that shares a byte with the car traps (simstate.md 7.5).
inline sim::Handling readHandling(Call& call, std::uint32_t carAddress, const sim::CarBody& body) {
  if (rangesOverlap(carAddress, kCarBlockBytes, body.handling, handling::kBlockBytes))
    call.trap("the car and its handling data overlap: a stage would see two copies of the same bytes");
  return readRecord<sim::Handling>(call, body.handling, kHandlingMap);
}

}  // namespace kamata::v1
