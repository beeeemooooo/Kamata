#include "render/frontend/material_labels.h"

namespace kamata::render::detail {

namespace {

using C = MaterialClass;

// scripts/gen_material_labels.py writes the rows (sorted by course and key).
constexpr LabelRow kRows[] = {
#include "render/frontend/material_labels.inc"
};

// scripts/gen_material_labels.py writes these too.
constexpr DrivableRow kDrivable[] = {
#include "render/frontend/material_drivable.inc"
};

}  // namespace

std::span<const LabelRow> labelRows() { return kRows; }
std::span<const DrivableRow> drivableRows() { return kDrivable; }

}  // namespace kamata::render::detail
