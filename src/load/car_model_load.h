#pragma once
// A car model's measures from its body file (docs/formats/CAR_MODEL.md 1, section +4): the record the car build reads for the wheel mounts, the body's
// corner height and reach, and the suspension's lift and travel. The body file is archive entry `firstCarEntry + entriesPerCar * model`.
#include <cstdint>
#include <span>

#include "assets/release.h"
#include "core/outcome.h"
#include "sim/car_model_record.h"

namespace kamata::load {

// The record at the offset the file's second word gives (the five section offsets of the file are its words 1 to 5). Fails when the file is too short for its
// own header or the record lies outside it.
// The archive entry of car model `model`'s body file: the release's first car entry plus the entries of each car before it.
inline std::uint32_t bodyEntryOf(const assets::GeometryRelease& cars, std::int32_t model) { return cars.firstCarEntry + static_cast<std::uint32_t>(cars.entriesPerCar) * static_cast<std::uint32_t>(model); }

core::Outcome<sim::CarModel> loadCarModel(std::span<const std::uint8_t> bodyFile);

}  // namespace kamata::load
