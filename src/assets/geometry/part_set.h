#pragma once
// A part set (docs/formats/CAR_MODEL.md, 1): a count, then (source, word) records, each source a pointer relative to the start of the
// set at a part (car_part.h). A car model holds two (its body's and its wheels'); a course's props file holds one.
#include <cstddef>
#include <vector>

#include "assets/geometry/car_part.h"
#include "assets/geometry/file_view.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

// Lifts the part set at `setAt` of `file`. Fails for a count of zero or above 128 (a misread: a set has 15 to about 75 parts).
core::Outcome<std::vector<CarPart>> liftPartSet(const FileView& file, std::size_t setAt);

}  // namespace kamata::assets::geometry
