#pragma once
// The field map of the engine data (sim/engine_data_record.h) in the original's block, which the car points at by its `engineData` word. The block is
// 0xB4 bytes with its first word unmapped (no function of the tree reads it); every mapped member is Data (read by the tree, written by nothing in it: the loader of K2 builds the block from the disc). The table is
// docs/behaviour/fields-engine-data.md.
#include <array>

#include "car_body_map.h"
#include "car_map.h"
#include "engine_data_fields.h"
#include "field_map.h"
#include "record_io.h"
#include "sim/car_record.h"
#include "sim/engine_data_record.h"

namespace kamata::v1 {

inline constexpr auto kEngineDataMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::EngineData, torqueCurve, engine_data::kTorqueCurve, Data),
    KAMATA_FIELD(sim::EngineData, gearRatios, engine_data::kGearRatios, Data),
    KAMATA_FIELD(sim::EngineData, driveScale, engine_data::kDriveScale, Data),
    KAMATA_FIELD(sim::EngineData, gearCount, engine_data::kGearCount, Data),
    KAMATA_FIELD(sim::EngineData, redline, engine_data::kRedline, Data),
    KAMATA_FIELD(sim::EngineData, idle, engine_data::kIdle, Data),
    KAMATA_FIELD(sim::EngineData, outputScale, engine_data::kOutputScale, Data),
    KAMATA_FIELD(sim::EngineData, inertia, engine_data::kInertia, Data),
    KAMATA_FIELD(sim::EngineData, drag, engine_data::kDrag, Data),
    KAMATA_FIELD(sim::EngineData, shiftRevs, engine_data::kShiftRevs, Data),
    KAMATA_FIELD(sim::EngineData, brakeGain, engine_data::kBrakeGain, Data),
});
static_assert(validMap<engine_data::kBlockBytes>(kEngineDataMap, sizeof(sim::EngineData), alignof(sim::EngineData)));

// The engine data the car points at, read once (it is never stored back: the tree does not write it). The stages read a copy, so a block that
// shares a byte with the car would be two copies of the same bytes (simstate.md 7.5): that traps.
inline sim::EngineData readEngineData(Call& call, std::uint32_t carAddress, const sim::CarBody& body) {
  if (rangesOverlap(carAddress, kCarBlockBytes, body.engineData, engine_data::kBlockBytes))
    call.trap("the car and its engine data overlap: a stage would see two copies of the same bytes");
  return readRecord<sim::EngineData>(call, body.engineData, kEngineDataMap);
}

}  // namespace kamata::v1
